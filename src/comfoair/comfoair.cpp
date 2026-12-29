#include "comfoair.h"
#include "commands.h"
#include "sensor_data.h"
#include "filter_data.h"
#include "control_manager.h"
#include "error_data.h" 
#include "fan_data.h"
#include "../time/time_manager.h"
#include "../mqtt/mqtt.h"
#include "../mqtt/topic.h"
#include "../config/build_defaults.h"
#include "../config/config_store.h"

#include "../serial_logger.h"
#define Serial LogSerial 

// CAN driver: started by setup() in bridge mode only (never in client mode)
#include "twai_wrapper.h"

// ============================================================================
// MQTT command subscriptions
// subscribe(): plain commands, forwarded to the MVHR. Mode commands (auto,
// manual, boost_*) take the sendModeCommand() path, see dispatchCommand():
// auto and manual are sent in steps and checked against the unit.
// subscribeSpeed(): fan speed commands - echo check + verified send, see
// ComfoAir::handleFanSpeedRequest().
// ============================================================================
#define subscribe(cmd) if (mqtt) { char t[topic::SIZE]; mqtt->subscribeTo(topic::command(t, sizeof(t), cmd), [this](char const * _1,uint8_t const * _2, int _3) { \
    Serial.print("Received: "); \
    Serial.println(cmd); \
    Serial.printf("  Sending command to MVHR\n"); \
    this->dispatchCommand(cmd); \
  }); }

#define subscribeSpeed(speed) if (mqtt) { char t[topic::SIZE]; mqtt->subscribeTo(topic::command(t, sizeof(t), "ventilation_level_" #speed), [this](char const * _1,uint8_t const * _2, int _3) { \
    Serial.println("Received: ventilation_level_" #speed); \
    this->handleFanSpeedRequest(speed); \
  }); }

extern comfoair::MQTT *mqtt;
// Topic "<prefix>/<name>" and payload of a decoded value. The topic buffer
// takes the longest prefix (32) and DecodedMessage name (39, e.g.
// "remaining_days_filter_replacement"), the value buffer a value up to 19,
// both with headroom. They were 30 bytes each once: every topic of 30
// characters or more ran past the end (into neighbouring statics).
char mqttTopicMsgBuf[comfoair::topic::SIZE];
static_assert(sizeof(((comfoair::DecodedMessage*)0)->name) - 1 <= comfoair::topic::NAME_LEN,
              "a decoded name fits in a topic buffer");
char mqttTopicValBuf[sizeof(((comfoair::DecodedMessage*)0)->val) + 12];

// Track last published MQTT values - only publish on change to reduce broker load
// Zero heap allocation: fixed arrays with strcmp (no std::map/std::string)
#define MAX_PUBLISHED_TOPICS 24
struct LastPublishedEntry {
  char name[40];
  char value[30];
};
static LastPublishedEntry lastPublished[MAX_PUBLISHED_TOPICS];
static uint8_t lastPublishedCount = 0;
static unsigned long lastHeartbeatTime = 0;
static const unsigned long HEARTBEAT_INTERVAL_MS = 10000;  // Force-republish all values every 10s


namespace comfoair {
  ComfoAir::ComfoAir() : 
    sensorManager(nullptr), 
    filterManager(nullptr), 
    controlManager(nullptr),
    timeManager(nullptr),
    errorManager(nullptr),
    fanDataManager(nullptr) {}

  void ComfoAir::setSensorDataManager(SensorDataManager* manager) {
    sensorManager = manager;
    Serial.println("ComfoAir: SensorDataManager linked ");
  }

  void ComfoAir::setFilterDataManager(FilterDataManager* manager) {
    filterManager = manager;
    Serial.println("ComfoAir: FilterDataManager linked ");
  }

  void ComfoAir::setControlManager(ControlManager* manager) {
    controlManager = manager;
    Serial.println("ComfoAir: ControlManager linked ");
  }

  void ComfoAir::setTimeManager(TimeManager* manager) {
    timeManager = manager;
    Serial.println("ComfoAir: TimeManager linked ");
  }

  // ============================================================================
  // Link the error data manager
  // ============================================================================
  void ComfoAir::setErrorDataManager(ErrorDataManager* manager) {
    errorManager = manager;
    Serial.println("ComfoAir: ErrorDataManager linked ");
  }

  void ComfoAir::setFanDataManager(FanDataManager* manager) {
    fanDataManager = manager;
    Serial.println("ComfoAir: FanDataManager linked ");
  }
  // ============================================================================

  bool ComfoAir::sendCommand(const char* command) {
    if (clientMode()) {
      Serial.println("ComfoAir: sendCommand() called in Remote Client Mode - command ignored");
      return false;
    }
      // Speed commands go through the verified path (also tracks the command
      // time for echo detection - prevents HA echoes)
      if (strncmp(command, "ventilation_level_", 18) == 0) {
        uint8_t speed = command[18] - '0';
        if (speed <= 3 && command[19] == '\0') {
          return issueFanSpeedCommand(speed);
        }
      }
      return dispatchCommand(command);
  }

  // ============================================================================
  // MODE COMMANDS (auto, manual, boost_*)
  // ============================================================================

  static bool isModeCommand(const char* command) {
    return strcmp(command, "auto") == 0 ||
           strcmp(command, "manual") == 0 ||
           strncmp(command, "boost_", 6) == 0;
  }

  // Every non-speed command (MQTT and touch) goes through here.
  bool ComfoAir::dispatchCommand(const char* command) {
    if (clientMode()) {
      return false;
    }
      if (isModeCommand(command)) return sendModeCommand(command);
      bool ok = comfoMessage.sendCommand(command);
      if (strncmp(command, "temp_profile_", 13) == 0) {
        // The unit sends PDO 67 only on change: ask for it shortly after
        profile_command_sent = true;
        profile_command_at = millis();
        profile_poll_pending = true;
        profile_poll_due_at = profile_command_at + PROFILE_POLL_AFTER_MS;
      }
      return ok;
  }

  // auto / manual: ModeCommand sends the frames, asks the unit for its mode and
  // re-sends when the unit says the mode did not change.
  // auto and boost_* hand the fan speed to the unit (schedule or boost timer):
  // a speed command still waiting for its confirmation is dropped first, so a
  // re-send of that older command cannot undo them.
  bool ComfoAir::sendModeCommand(const char* command) {
    if (clientMode()) {
      return false;
    }
      bool to_auto = strcmp(command, "auto") == 0;
      bool to_manual = strcmp(command, "manual") == 0;

      // auto and boost_* hand the speed to the unit. "manual" keeps the speed,
      // so a speed command still being verified stays valid.
      if (!to_manual) {
        if (speedArbiter.verificationPending()) {
          Serial.printf("ComfoAir: '%s' replaces the pending speed %d command - no re-send\n",
                        command, speedArbiter.target());
        }
        speedArbiter.cancelVerification();
      }

      if (to_auto || to_manual) {
        Serial.printf("ComfoAir: Switching MVHR to %s mode\n", command);
        modeCommand.start(to_auto ? ModeCommand::TARGET_AUTO : ModeCommand::TARGET_MANUAL);
        processModeCommand();  // the first frame goes out now
        return true;
      }

      // boost_*: a timer at the unit now decides the mode
      modeCommand.cancel();
      bool ok = comfoMessage.sendCommand(command);
      scheduleModePoll(true);
      return ok;
  }

  static const char* modeLabel(uint8_t mode, char* buf, size_t len) {
    const char* name = ModeCommand::modeName(mode);
    if (name) return name;
    snprintf(buf, len, "mode_%d", mode);
    return buf;
  }

  // Called from loop(): run the auto / manual command (see mode_command.h).
  void ComfoAir::processModeCommand() {
    if (clientMode()) return;
      const char* wanted = modeCommand.target() == ModeCommand::TARGET_AUTO ? "auto" : "manual";
      const char* ventilationModeLabel = lastVentilationMode[0] ? lastVentilationMode : "unknown";
      char buf[12];

      switch (modeCommand.tick(millis())) {
        case ModeCommand::NONE:
          break;

        case ModeCommand::SEND_MANUAL_MODE_OFF:
          comfoMessage.cancelManualMode();
          break;

        case ModeCommand::SEND_SPEED_OVERRIDE_OFF:
          comfoMessage.cancelSpeedOverride();
          break;

        case ModeCommand::SEND_MANUAL_MODE_ON:
          comfoMessage.sendCommand("manual");
          break;

        case ModeCommand::POLL:
          requestOperatingMode();
          if (modeCommand.target() == ModeCommand::TARGET_AUTO) {
            publishFanSpeed();   // an unchanged speed would not be published again
            requestFanSpeed();   // a changed one arrives as a normal fan_speed frame
          }
          break;

        case ModeCommand::RESEND:
          Serial.printf("ComfoAir: MVHR still reports mode %s, speed timer %s - expected %s, re-sending (%d/%d)\n",
                        ventilationModeLabel, modeLabel(lastUnitMode, buf, sizeof(buf)), wanted,
                        modeCommand.resends(), ModeCommand::MAX_RESENDS);
          break;

        case ModeCommand::GIVE_UP:
          Serial.printf("ComfoAir: MVHR still reports mode %s, speed timer %s after %d re-sends of %s - giving up\n",
                        ventilationModeLabel, modeLabel(lastUnitMode, buf, sizeof(buf)),
                        ModeCommand::MAX_RESENDS, wanted);
          break;

        case ModeCommand::UNCONFIRMED:
          Serial.printf("ComfoAir: MVHR did not report its mode after the %s command - not re-sending%s\n", wanted,
                        modeCommand.manualPdoSeen() ? "" : " (this unit never reported its ventilation mode, PDO 56)");
          break;

        case ModeCommand::BLOCKED:
          Serial.printf("ComfoAir: MVHR reports speed timer %s after the %s command (a timer is running at the unit) - not re-sending\n",
                        modeLabel(lastUnitMode, buf, sizeof(buf)), wanted);
          break;
      }
  }

  // The unit reported its operating mode (PDO 49 data frame): the active
  // preset timer. It is not the auto / manual mode, that is PDO 56.
  void ComfoAir::onOperatingModeFrame(const char* mode_name) {
    uint8_t mode = ModeCommand::modeFromName(mode_name);

    if (mode != lastUnitMode) {
      Serial.printf("ComfoAir: MVHR operating mode -> %s\n", mode_name);
      lastUnitMode = mode;
      // Something changed at the unit (ComfoSense C, schedule, timer end):
      // the auto / manual mode may have changed with it
      scheduleModePoll(false);
    }

    const char* wanted = modeCommand.target() == ModeCommand::TARGET_AUTO ? "Auto" : "Manual";
    if (modeCommand.onUnitMode(mode) == ModeCommand::CONFIRMED) {
      Serial.printf("ComfoAir: %s mode confirmed by MVHR\n", wanted);
    }
  }

  // The unit reported its ventilation mode (PDO 56 data frame): auto / manual.
  void ComfoAir::onManualModeFrame(const char* mode_name) {
    if (strcmp(mode_name, lastVentilationMode) != 0) {
      Serial.printf("ComfoAir: MVHR ventilation mode -> %s\n", mode_name);
      strncpy(lastVentilationMode, mode_name, sizeof(lastVentilationMode) - 1);
      lastVentilationMode[sizeof(lastVentilationMode) - 1] = '\0';
    }

    int8_t flag = ModeCommand::manualFlagFromName(mode_name);
    if (flag == ModeCommand::FLAG_UNKNOWN) return;  // a value the sources do not describe
    bool manual = (flag == ModeCommand::FLAG_MANUAL);

    const char* wanted = modeCommand.target() == ModeCommand::TARGET_AUTO ? "Auto" : "Manual";
    if (modeCommand.onManualMode(manual) == ModeCommand::CONFIRMED) {
      Serial.printf("ComfoAir: %s mode confirmed by MVHR\n", wanted);
    }

    if (controlManager) controlManager->updateManualModeFromCAN(manual);
  }

  // A command (RMI) frame from another device on the bus to the unit, e.g. a
  // button pressed on the ComfoSense C: CAN ID 0x1F......, destination node 1,
  // source neither us (0x11) nor the unit. It may have changed the mode
  // without changing the speed or PDO 49, so ask the unit. At most one poll
  // per FOREIGN_POLL_MIN_INTERVAL_MS; a poll that is already waiting is kept.
  void ComfoAir::noteForeignCommand(const CAN_FRAME& frame) {
    uint32_t id = frame.id;
    if (((id >> 24) & 0x1F) != 0x1F) return;       // not an RMI frame
    if (((id >> 6) & 0x3F) != 0x01) return;         // not for the unit
    uint8_t source = id & 0x3F;
    if (source == 0x11 || source == 0x01) return;   // ours, or the unit itself
    if (mode_poll_pending) return;

    unsigned long now = millis();
    if (foreign_poll_at != 0 && now - foreign_poll_at < FOREIGN_POLL_MIN_INTERVAL_MS) return;
    foreign_poll_at = now ? now : 1;

    Serial.printf("ComfoAir: Node 0x%02X sent a command to the MVHR - checking the mode\n", source);
    scheduleModePoll(false);
  }

  // The unit's answer to a command we sent (RMI): CAN ID 0x1F......, from the
  // unit (node 1) to us (node 0x11), request bit clear. Bit 15 is the error
  // flag. Diagnostic only: it shows whether the unit accepted the command.
  void ComfoAir::logCommandReply(const CAN_FRAME& frame) {
    uint32_t id = frame.id;
    if (((id >> 24) & 0x1F) != 0x1F) return;       // not an RMI frame
    if ((id & 0x3F) != 0x01) return;                // not from the unit
    if (((id >> 6) & 0x3F) != 0x11) return;         // not for us
    if ((id >> 16) & 0x1) return;                   // a request, not an answer

    bool error = (id >> 15) & 0x1;
    uint8_t seq = (id >> 17) & 0x3;
    char data[3 * 8 + 1] = "";
    for (uint8_t i = 0; i < frame.length && i < 8; i++) {
      snprintf(data + 3 * i, 4, "%02X ", frame.data.uint8[i]);
    }
    Serial.printf("ComfoAir: MVHR answered command seq=%d: %s (len=%d data=%s)\n",
                  seq, error ? "ERROR" : "ok", frame.length, data);
  }

  // The unit only broadcasts PDO 49 (operating_mode) and PDO 56
  // (ventilation_mode) on change and the bridge cannot rely on catching those
  // frames, so ask for them shortly after anything that can change the mode.
  // with_speed: also refresh the fan speed, for clients that showed an
  // optimistic speed (e.g. the end of a boost).
  void ComfoAir::scheduleModePoll(bool with_speed) {
    mode_poll_pending = true;
    mode_poll_due_at = millis() + MODE_POLL_AFTER_MS;
    if (with_speed) mode_poll_with_speed = true;
  }

  // Called from loop()
  void ComfoAir::processModePoll() {
    if (clientMode()) return;
      if (!mode_poll_pending) return;
      if ((long)(millis() - mode_poll_due_at) < 0) return;

      mode_poll_pending = false;
      requestOperatingMode();

      if (mode_poll_with_speed) {
        mode_poll_with_speed = false;
        publishFanSpeed();   // an unchanged speed would not be published again
        requestFanSpeed();   // a changed one arrives as a normal fan_speed frame
      }
  }

  // ============================================================================
  // FAN SPEED COMMANDS - THE UNIT ALWAYS WINS
  // All rules live in FanSpeedArbiter (fan_speed_arbiter.h, host-tested in
  // test/host/fan_speed_arbiter_test.cpp). These are thin wrappers around it.
  // ============================================================================

  // MQTT entry point for a requested speed (0-3).
  void ComfoAir::handleFanSpeedRequest(uint8_t requested_speed) {
    if (clientMode()) return;
      if (requested_speed > 3) return;

      unsigned long now = millis();
      switch (speedArbiter.onRequest(requested_speed, now)) {
        case FanSpeedArbiter::IGNORE_UNIT_WINS:
          Serial.printf("    Ignored - speed was changed at the unit %lu ms ago, MVHR at %d (unit wins)\n",
                        now - speedArbiter.unitChangeAt(), speedArbiter.currentSpeed());
          publishFanSpeed();  // let optimistic clients fall back to the real speed
          break;

        case FanSpeedArbiter::IGNORE_ECHO:
          Serial.printf("    Echo ignored - MVHR already at speed %d (cmd %lu ms ago)\n",
                        requested_speed, now - speedArbiter.lastCommandAt());
          break;

        case FanSpeedArbiter::SEND:
          Serial.printf("  Sending command to MVHR\n");
          issueFanSpeedCommand(requested_speed);
          break;
      }
  }

  // Sends ventilation_level_<speed> and tells the arbiter, which records the
  // time for echo detection and arms verification. Every speed command must
  // go through here.
  bool ComfoAir::issueFanSpeedCommand(uint8_t speed, bool is_resend) {
    if (clientMode()) {
      return false;
    }
      if (speed > 3) return false;

      // A speed set after "auto" is the newer command: stop checking for auto,
      // or its re-send would cancel this speed again.
      if (modeCommand.pending() && modeCommand.target() == ModeCommand::TARGET_AUTO) {
        Serial.println("ComfoAir: Speed command after 'auto' - auto is no longer checked");
        modeCommand.cancel();
      }

      char command[24];
      snprintf(command, sizeof(command), "ventilation_level_%d", speed);
      bool ok = comfoMessage.sendCommand(command);

      speedArbiter.onCommandSent(speed, millis(), is_resend);
      scheduleModePoll(false);  // a speed command puts the unit in manual
      return ok;
  }

  // Called from loop(): confirm the unit reached the requested speed.
  void ComfoAir::processFanSpeedVerification() {
    if (clientMode()) return;
      switch (speedArbiter.tick(millis())) {
        case FanSpeedArbiter::NONE:
          break;

        case FanSpeedArbiter::POLL:
          // The unit only broadcasts PDO 65 on change, so ask for it.
          requestFanSpeed();
          break;

        case FanSpeedArbiter::RESEND: {
          uint8_t target = speedArbiter.target();
          Serial.printf("ComfoAir: MVHR reports it is still at speed %d, expected %d - re-sending (%d/%d)\n",
                        speedArbiter.currentSpeed(), target,
                        speedArbiter.resends() + 1, FanSpeedArbiter::MAX_RESENDS);
          issueFanSpeedCommand(target, true);
          break;
        }

        case FanSpeedArbiter::GIVE_UP:
          Serial.printf("ComfoAir: MVHR still at speed %d after %d re-sends - giving up\n",
                        speedArbiter.currentSpeed(), FanSpeedArbiter::MAX_RESENDS);
          publishFanSpeed();
          break;

        case FanSpeedArbiter::UNCONFIRMED:
          Serial.println("ComfoAir: MVHR did not report its speed after the command - not re-sending");
          publishFanSpeed();
          break;
      }
  }

  // The unit reported its fan speed (PDO 65 data frame).
  void ComfoAir::onFanSpeedFrame(uint8_t speed) {
    uint8_t previous = speedArbiter.currentSpeed();
    FanSpeedArbiter::UnitEvent event = speedArbiter.onUnitSpeed(speed, millis());

    if (speed != previous) {
      Serial.printf("ComfoAir: MVHR fan speed %d -> %d (id=0x%08X len=%d data0=0x%02X)\n",
                    previous, speed, (unsigned int)this->canMessage.id,
                    this->canMessage.length, this->canMessage.data.uint8[0]);
      // Schedule step, auto, boost end, ComfoSense C: the mode may have changed too
      scheduleModePoll(false);
    }

    switch (event) {
      case FanSpeedArbiter::CONFIRMED:
        Serial.printf("ComfoAir: Speed %d confirmed by MVHR\n", speed);
        break;
      case FanSpeedArbiter::CHANGED_AT_UNIT_ABANDONED:
        Serial.printf("ComfoAir: Speed changed at the unit to %d - unit wins, pending command dropped\n", speed);
        break;
      case FanSpeedArbiter::CHANGED_AT_UNIT:
        Serial.printf("ComfoAir: Speed changed at the unit to %d - MQTT speed commands ignored for %lu ms\n",
                      speed, (unsigned long)FanSpeedArbiter::UNIT_WINS_WINDOW_MS);
        break;
      default:
        break;
    }
  }

  // Re-publish the unit's real speed. Used when a request was dropped or a
  // command could not be confirmed: the value did not change, so the normal
  // publish-on-change path would stay silent and an optimistic client (touch
  // display in client mode) would keep showing the speed it asked for.
  void ComfoAir::publishFanSpeed() {
    uint8_t speed = speedArbiter.currentSpeed();
    if (!mqtt || speed == FanSpeedArbiter::UNKNOWN) return;

    char value[4];
    snprintf(value, sizeof(value), "%d", speed);
    char t[topic::SIZE];
    mqtt->writeToTopic(topic::state(t, sizeof(t), "fan_speed"), value, true);
  }

  static_assert(sizeof(((DecodedMessage*)0)->val) <= StateCache::VALUE_LEN,
                "a decoded value fits in the state cache");

  // After every MQTT (re)connect and every MAIN_STATE_INTERVAL_MS. Only
  // publishes state the unit reported; never sends a command.
  void ComfoAir::processMainState() {
    if (!mqtt || !mqtt->isConnected()) return;
    unsigned long now = millis();
    uint32_t connects = mqtt->connectCount();
    if (connects == mainStateConnects && now - mainStateAt < MAIN_STATE_INTERVAL_MS) return;
    mainStateConnects = connects;
    mainStateAt = now;
    publishMainState();
  }

  void ComfoAir::publishMainState() {
    if (!mqtt) return;
    unsigned long now = millis();
    // Right after a profile command the last decoded profile may be the one
    // from before it (the unit's answer comes with the poll)
    bool profile_quiet = profile_command_sent && now - profile_command_at < MAIN_STATE_QUIET_MS;
    char t[topic::SIZE];
    for (int i = 0; i < StateCache::COUNT; i++) {
      const StateCache::Entry& e = StateCache::entry(i);
      if (e.kind != StateCache::MAIN || !stateCache.known(i)) continue;
      if (profile_quiet && strcmp(e.name, "temp_profile") == 0) continue;
      mqtt->writeToTopic(topic::state(t, sizeof(t), e.name), stateCache.value(i), true);
    }
    // Not while a speed command is checked or was just sent: the confirmed
    // speed may be the one from before the command
    if (!speedArbiter.verificationPending() &&
        now - speedArbiter.lastCommandAt() >= MAIN_STATE_QUIET_MS) {
      publishFanSpeed();
    }
    // The known set, or "unknown" once the unit left enough requests without
    // an answer (it replaces a fault the broker kept from before a restart).
    // Until then nothing
    if (errorPoll.state() != ErrorPoll::NOT_KNOWN_YET) publishErrors();
  }

  // ============================================================================
  // ACTIVE ERRORS OF THE UNIT (rules in unit_errors.h)
  // ============================================================================

  bool ComfoAir::takeErrorReply(const CAN_FRAME& frame) {
    unsigned long now = millis();
    if ((frame.id & 0x3F) == ErrorReply::NODE_UNIT) errorPoll.onUnitHeard(now);

    // Before the frame is read: it may answer a later command of ours that has
    // the same sequence number as the request
    if (errorReply.sequenceReused(comfoMessage.sentCount())) onErrorReplyMissed(now);

    switch (errorReply.onFrame(frame.id, frame.data.uint8, frame.length, frame.rtr, now)) {
      case ErrorReply::IGNORED:
        return false;

      case ErrorReply::PARTIAL:
        break;

      case ErrorReply::COMPLETE:
        if (errorPoll.onAnswer(ErrorSet(errorReply.bytes()), now)) onErrorsChanged();
        break;

      case ErrorReply::REFUSED: {
        bool changed = errorPoll.onRefused(now);
        if (errorPoll.refusals() == 1) {   // once per row of refusals
          char received[ErrorReply::RECEIVED_TEXT_MAX + 1];
          char line[240];
          errorReply.formatReceived(received, sizeof(received));
          snprintf(line, sizeof(line), "ComfoAir: MVHR refused the request for its errors (%s)", received);
          Serial.println(line);
        }
        if (changed) onErrorsChanged();
        break;
      }

      case ErrorReply::BROKEN:
        onErrorReplyMissed(now);
        break;
    }
    return true;
  }

  void ComfoAir::processErrorPoll() {
    unsigned long now = millis();
    if (errorReply.poll(now)) onErrorReplyMissed(now);

    if (!errorPoll.due(now) || commandBeingChecked()) return;
    // A request that could not be queued ends in the timeout, like a lost one
    comfoMessage.requestActiveErrors();
    errorReply.expect(comfoMessage.lastSequence(), now, comfoMessage.sentCount());
    errorPoll.onSent(now);
  }

  void ComfoAir::onErrorReplyMissed(unsigned long now) {
    // Only the first ones of a row: a unit that never answers must not fill
    // the log. Read before onNoAnswer(), which counts this one
    if (errorPoll.misses() < ErrorPoll::MAX_MISSES) {
      char received[ErrorReply::RECEIVED_TEXT_MAX + 1];
      char line[240];   // with its time in front, the web log cuts at 255
      errorReply.formatReceived(received, sizeof(received));
      snprintf(line, sizeof(line), "ComfoAir: MVHR errors: no answer (%s, %s)",
               errorReply.missReasonName(), received);
      Serial.println(line);
    }
    if (errorPoll.onNoAnswer(now)) onErrorsChanged();
  }

  void ComfoAir::onErrorsChanged() {
    const ErrorSet& set = errorPoll.current();   // empty while unknown
    bool known = errorPoll.known();
    if (known) {
      char text[200];   // the web log cuts a line at 255
      set.formatLog(text, sizeof(text));
      Serial.printf("ComfoAir: MVHR errors: %s\n", text);
    } else {
      Serial.println("ComfoAir: MVHR errors: unknown (no answer)");
    }
    publishErrors();
    liveValues.setErrors(set, known);
    if (errorManager) errorManager->setErrors(set, known);
  }

  void ComfoAir::publishErrors() {
    if (!mqtt || !mqtt->isConnected()) return;
    char t[topic::SIZE];
    if (!errorPoll.known()) {
      mqtt->writeToTopic(topic::state(t, sizeof(t), "errors"), "unknown", true);
      mqtt->writeToTopic(topic::state(t, sizeof(t), "error_text"), "unknown", true);
      return;
    }

    char ids[300];   // the MQTT buffer (512) also holds the topic
    if (errorPoll.current().formatIds(ids, sizeof(ids))) {
      mqtt->writeToTopic(topic::state(t, sizeof(t), "errors"), ids, true);
    } else {
      Serial.println("ComfoAir: MVHR errors: too many to publish");
    }
    char text[ErrorSet::TEXT_PAYLOAD_MAX + 1];
    if (errorPoll.current().formatText(text, sizeof(text))) {
      mqtt->writeToTopic(topic::state(t, sizeof(t), "error_text"), text, true);
    }
  }

  void ComfoAir::publishPerformance() {
    if (!mqtt) return;
    char t[topic::SIZE];
    int count = 0;
    for (int i = 0; i < StateCache::COUNT; i++) {
      const StateCache::Entry& e = StateCache::entry(i);
      if (e.kind != StateCache::PERFORMANCE || !stateCache.known(i)) continue;
      mqtt->writeToTopic(topic::state(t, sizeof(t), e.name), stateCache.value(i), e.retained);
      count++;
    }
    Serial.printf("ComfoAir: published %d performance values on request\n", count);
  }

  // Called from loop(): PDO 67 asked for after a temp_profile_* command
  void ComfoAir::processProfilePoll() {
    if (clientMode()) return;
      if (!profile_poll_pending) return;
      if ((long)(millis() - profile_poll_due_at) < 0) return;
      profile_poll_pending = false;
      requestTempProfile();
  }

  void ComfoAir::requestDeviceTime() {
    if (clientMode()) {
      Serial.println("ComfoAir: requestDeviceTime() not supported in Remote Client Mode");
      return;
    }
      Serial.println("ComfoAir: Requesting device time via CAN...");
      comfoMessage.requestTime();
  }

  void ComfoAir::setDeviceTime(uint32_t device_seconds) {
    if (clientMode()) {
      Serial.println("ComfoAir: setDeviceTime() not supported in Remote Client Mode");
      return;
    }
      Serial.printf("ComfoAir: Setting device time to %u seconds since 2000-01-01\n", 
                    device_seconds);
      comfoMessage.setTime(device_seconds);
  }

  void ComfoAir::handleDeviceTimeResponse(uint32_t device_seconds) {
    if (clientMode()) {
      Serial.println("ComfoAir: handleDeviceTimeResponse() not used in Remote Client Mode");
      return;
    }
      if (timeManager) {
        timeManager->onDeviceTimeReceived(device_seconds);
      } else {
        Serial.println("ComfoAir: Received device time but TimeManager not linked!");
      }
  }

  // ============================================================================
  // Request operating mode
  // ============================================================================
  void ComfoAir::requestOperatingMode() {
    if (clientMode()) {
      Serial.println("ComfoAir: requestOperatingMode() not supported in Remote Client Mode");
      return;
    }
      Serial.println("ComfoAir: Requesting operating mode via CAN...");
      comfoMessage.requestOperatingMode();  // PDO 49: active preset timer
      comfoMessage.requestManualMode();     // PDO 56: auto / manual mode
  }

  void ComfoAir::requestTempProfile() {
    if (clientMode()) {
      Serial.println("ComfoAir: requestTempProfile() not supported in Remote Client Mode");
      return;
    }
      Serial.println("ComfoAir: Requesting temp profile via CAN...");
      comfoMessage.requestTempProfile();
  }

  void ComfoAir::requestFanSpeed() {
    if (clientMode()) {
      Serial.println("ComfoAir: requestFanSpeed() not supported in Remote Client Mode");
      return;
    }
      comfoMessage.requestFanSpeed();
  }

  void ComfoAir::requestPdo(uint16_t pdo, const char* what) {
    if (clientMode()) {
      Serial.println("ComfoAir: requestPdo() not supported in Remote Client Mode");
      return;
    }
    comfoMessage.requestPdo(pdo, what);
  }

  void ComfoAir::setup() {

    
    if (clientMode()) {
      // ========================================================================
      // REMOTE CLIENT MODE - NO CAN INITIALIZATION
      // ========================================================================
      Serial.println("\n=== Remote Client Mode - CAN Bus DISABLED ===");
      Serial.println("All communication via MQTT");
      Serial.println("Waiting for MQTT data from bridge device...");
      Serial.println("=== Remote Client Ready ===\n");
      
      return;
    }
      // ========================================================================
      // NORMAL MODE - INITIALIZE CAN BUS
      // ========================================================================
      Serial.println("\n=== CAN Bus Initialization ===");
      Serial.printf("Board: %s\n", getBoardName());
      Serial.println("Using native TWAI driver");
      
      // CAN pins depend on the detected board (getCAN_TX()/getCAN_RX() in board_config.h)
      if (!CAN0.begin(50000)) {
        Serial.println("CAN init FAILED!");
        return;
      }
      CAN0.watchFor();
      
      Serial.println("CAN initialized at 50 kbps");
      Serial.println("=== CAN Bus Ready ===\n");

      // Ask for the operating mode and fan speed right away (the unit only
      // broadcasts them on change), so the screen shows them within seconds
      scheduleModePoll(true);
      
      // Subscribe to MQTT commands (only if MQTT is enabled)
      if (mqtt) {
          // Subscribe to MQTT commands
          char t[topic::SIZE];   // topic of the subscriptions below, copied by subscribeTo()
          subscribeSpeed(0);
          subscribeSpeed(1);
          subscribeSpeed(2);
          subscribeSpeed(3);
          subscribe("boost_10_min");
          subscribe("boost_20_min");
          subscribe("boost_30_min");
          subscribe("boost_60_min");
          subscribe("boost_end");
          subscribe("auto");
          subscribe("manual");
          subscribe("bypass_activate_1h");
          subscribe("bypass_deactivate_1h");
          subscribe("bypass_auto");
          subscribe("ventilation_supply_only");
          subscribe("ventilation_supply_only_reset");
          subscribe("ventilation_extract_only");
          subscribe("ventilation_extract_only_reset");
          subscribe("temp_profile_normal");
          subscribe("temp_profile_cool");
          subscribe("temp_profile_warm");

          mqtt->subscribeTo(topic::command(t, sizeof(t), "ventilation_level"), [this](char const * _1,uint8_t const * _2, int _3) {
            Serial.print("Received: ");
            Serial.println(_1);

            if (_3 < 1 || _2[0] < '0' || _2[0] > '3') {
              Serial.println("  Ignored - payload must be 0, 1, 2 or 3");
              return;
            }
            this->handleFanSpeedRequest(_2[0] - '0');
          });
          
          mqtt->subscribeTo(topic::command(t, sizeof(t), "set_mode"), [this](char const * _1,uint8_t const * _2, int _3) {
            Serial.print("Received: ");
            Serial.println(_1);
            if (strcmp((const char*)_2, "auto") == 0) {
              this->sendModeCommand("auto");
            } else if (strcmp((const char*)_2, "manual") == 0) {
              this->sendModeCommand("manual");
            } else {
              Serial.println("  Ignored - payload must be auto or manual");
            }
          });
          // A client opened its PERFORMANCE page: the values it shows, at
          // once (state only, nothing is sent to the unit)
          mqtt->subscribeTo(topic::command(t, sizeof(t), "publish_performance"), [this](char const * _1,uint8_t const * _2, int _3) {
            this->publishPerformance();
          });
             Serial.println("MQTT subscriptions complete");

      } else {
        Serial.println(" MQTT disabled - skipping subscriptions");
      }
      
      // Slow-changing data will be requested non-blocking after 8 seconds
      // (handled by state machine in loop())
      Serial.println("ComfoAir: Slow-changing data will be requested ~8s after boot (non-blocking)");

  }
  
  struct SlowDataPdo {
    uint16_t pdo;
    const char* what;
  };

  // One PDO per 2 s slot in the slow-changing cycle. PDO 49 and PDO 56 are
  // separate entries here; requestOperatingMode() sends both for mode checks.
  // Power consumption (128) and avoided heating (213) are here although they
  // usually change often: the unit sends a value only when it changes, so a
  // steady one (constant speed; no heat recovered in summer) would leave its
  // PERFORMANCE tile at "--" after a restart until it changes.
  static const SlowDataPdo slow_data_pdos[] = {
    {192, "Filter days"},  // remaining days until filter replacement
    {212, "Target temperature"},
    {66, "Bypass status"},  // bypass activation mode
    {49, "Operating mode"},
    {56, "Ventilation mode"},  // auto / manual
    {67, "Temperature profile"},
    {65, "Fan speed"},
    {17, "Alarm flag"},  // a change asks for the errors, see processErrorPoll()
    {227, "Bypass state"},  // opening (%)
    {128, "Power consumption"},  // W, now
    {129, "Power consumption YTD"},
    {130, "Power consumption total"},
    {213, "Avoided heating actual"},  // W, now
    {214, "Avoided heating YTD"},
    {215, "Avoided heating total"},
    {216, "Avoided cooling actual"},
    {217, "Avoided cooling YTD"},
    {218, "Avoided cooling total"},
    {221, "Supply air temperature"},  // after the post heater
    {274, "Extract air temperature"},
    {275, "Exhaust air temperature"},
    {276, "Outdoor air temperature"},
    {277, "Pre-heater temperature after"},
    {278, "Post-heater temperature before"},
    {290, "Extract air humidity"},
    {291, "Exhaust air humidity"},
    {292, "Outdoor air humidity"},
    {293, "Pre-heater humidity after"},
    {294, "Supply air humidity"},
  };
  static const uint8_t slow_data_pdo_count = sizeof(slow_data_pdos) / sizeof(slow_data_pdos[0]);

  // A speed or mode command of ours is being checked against the unit
  // (FanSpeedArbiter / ModeCommand: poll at +1.5 s, decision at +3 s, then
  // maybe a re-send), or the poll that follows a command or a change at the
  // unit is still due (mode poll, profile poll).
  bool ComfoAir::commandBeingChecked() const {
    return speedArbiter.verificationPending() || modeCommand.pending() ||
           mode_poll_pending || profile_poll_pending;
  }

  // A request of the slow cycle is due: may it be sent now? Not while a
  // command is being checked. The cycle's frames and the unit's answers then
  // stay off the bus until the command is settled, and the cycle's own fan
  // speed and mode requests never fall into a verification. The cycle only
  // waits, no request is skipped. At most SLOW_DATA_MAX_HOLD_MS per request,
  // so commands that keep coming cannot stop the cycle for good.
  bool ComfoAir::slowDataMayPoll(unsigned long now_ms) {
    if (!commandBeingChecked()) {
      slow_data_holding = false;
      return true;
    }
    if (!slow_data_holding) {
      slow_data_holding = true;
      slow_data_hold_since = now_ms;
      Serial.println("ComfoAir: Slow data request waits, a command is being checked");
    }
    if (now_ms - slow_data_hold_since < SLOW_DATA_MAX_HOLD_MS) return false;
    slow_data_holding = false;  // waited long enough, go on
    return true;
  }

  void ComfoAir::loop() {
    if (clientMode()) {
      // In remote client mode, do nothing - all data comes from MQTT
      return;
      
    }
      // ========================================================================
      // NORMAL MODE - PROCESS CAN BUS MESSAGES
      // ========================================================================
      static bool first_message = true;
      static unsigned long last_can_rx_report = 0;
      static int can_rx_count = 0;
      
      // Request slow-changing data periodically (every 10 minutes): control and
      // energy values, the current power and avoided heating, all temperature
      // and humidity sensors, and total energy counters. The first cycle starts
      // ~8 s after boot, one PDO every 2 s.
      static unsigned long last_slow_data_request = 0;
      static bool slow_data_request_initialized = false;
      
      // Initialize: schedule first slow data request ~8s after boot
      if (!slow_data_request_initialized) {
        last_slow_data_request = millis() - 600000 + 8000;  // Trigger in ~8s, then every 10 min
        slow_data_request_initialized = true;
      }

      // Non-blocking slow data requests: one PDO every 2 s via state machine.
      // slow_data_step is the index of the next PDO; zero means idle. A request
      // that is due waits while a command is being checked (slowDataMayPoll()).
      {
        unsigned long now_ms = millis();
        if (slow_data_step > 0) {
          // State machine in progress - send next request after 2s gap
          if (now_ms - last_slow_data_step_time >= 2000 && slowDataMayPoll(now_ms)) {
            if (slow_data_step < slow_data_pdo_count) {
              const SlowDataPdo& entry = slow_data_pdos[slow_data_step];
              requestPdo(entry.pdo, entry.what);
              slow_data_step++;
            }
            last_slow_data_step_time = now_ms;
            if (slow_data_step >= slow_data_pdo_count) {
              slow_data_step = 0;  // Cycle complete
              last_slow_data_request = now_ms;
              Serial.println("ComfoAir: Slow data request cycle complete");
            }
          }
        } else if (slow_data_request_initialized && now_ms - last_slow_data_request >= 600000 &&  // 10 min
                   slowDataMayPoll(now_ms)) {
          // Time to start a new cycle
          Serial.println("ComfoAir: Starting slow data request cycle (non-blocking)...");
          const SlowDataPdo& entry = slow_data_pdos[0];
          requestPdo(entry.pdo, entry.what);
          last_slow_data_step_time = now_ms;
          slow_data_step = 1;
        }
      }
      
      // Confirm / re-send the last fan speed command
      processFanSpeedVerification();

      // Ask the unit for its operating mode after a command or a speed change
      processModePoll();

      // auto / manual: next frame, poll, re-send
      processModeCommand();

      // Temperature profile asked for after a profile command
      processProfilePoll();

      // Main-screen values after a reconnect and every 60 s (state only)
      processMainState();

      CAN_FRAME incoming;
      while (CAN0.read(incoming)) {
        can_rx_count++;

        // Report CAN RX rate every 10 seconds
        if (millis() - last_can_rx_report >= 10000) {
          Serial.printf("[CAN] rx=%d in 10s (%.1f/sec)\n", can_rx_count, can_rx_count / 10.0);
          can_rx_count = 0;
          last_can_rx_report = millis();
        }
        
        this->canMessage = incoming;
        
        if (first_message) {
          Serial.println("\nFIRST CAN FRAME RECEIVED! ");
          first_message = false;
        }
        
        // The five frames of an error answer are not logged one by one
        if (!takeErrorReply(this->canMessage)) logCommandReply(this->canMessage);
        noteForeignCommand(this->canMessage);
        
        // CRITICAL: Zero out the decoded message structure before decoding
        memset(&this->decodedMessage, 0, sizeof(DecodedMessage));
        
        if (this->comfoMessage.decode(&this->canMessage, &this->decodedMessage)) {
          // Make local copies IMMEDIATELY after decode to prevent corruption
          char decoded_name[40];
          char decoded_val[sizeof(this->decodedMessage.val)];
          strncpy(decoded_name, this->decodedMessage.name, 39);
          decoded_name[39] = '\0';
          strncpy(decoded_val, this->decodedMessage.val, sizeof(decoded_val) - 1);
          decoded_val[sizeof(decoded_val) - 1] = '\0';
          
          // Check for device time response
          if (strcmp(decoded_name, "device_time") == 0) {
            uint32_t device_seconds = strtoul(decoded_val, NULL, 10);
            Serial.printf(" Device time: %u seconds since 2000\n", device_seconds);
            handleDeviceTimeResponse(device_seconds);
          }
          
          // Last value of the on-change-only main-screen topics and the
          // performance values, see publishMainState() / publishPerformance()
          stateCache.remember(decoded_name, decoded_val);

          // Publish to MQTT - only when value CHANGES (reduces broker load ~95%)
          // Uses fixed arrays (zero heap allocation) to avoid ESP32 malloc fragmentation
          // that was causing TWAI RX queue overflow and dropped CAN frames.
          // Heartbeat: reset count every 10s to force-republish ALL values.
          if (mqtt) {
            unsigned long now_pub = millis();
            if (now_pub - lastHeartbeatTime >= HEARTBEAT_INTERVAL_MS) {
              lastHeartbeatTime = now_pub;
              lastPublishedCount = 0;  // Reset -> forces republish of all values
            }

            // Linear scan of fixed array (MAX_PUBLISHED_TOPICS entries); a value
            // that finds no free place is published every time
            bool found = false;
            bool changed = true;
            for (uint8_t i = 0; i < lastPublishedCount; i++) {
              if (strcmp(lastPublished[i].name, decoded_name) == 0) {
                found = true;
                if (strcmp(lastPublished[i].value, decoded_val) == 0) {
                  changed = false;  // Same value - skip publish
                } else {
                  strncpy(lastPublished[i].value, decoded_val, sizeof(lastPublished[i].value) - 1);
                  lastPublished[i].value[sizeof(lastPublished[i].value) - 1] = '\0';
                }
                break;
              }
            }
            if (!found && lastPublishedCount < MAX_PUBLISHED_TOPICS) {
              strncpy(lastPublished[lastPublishedCount].name, decoded_name, sizeof(lastPublished[0].name) - 1);
              lastPublished[lastPublishedCount].name[sizeof(lastPublished[0].name) - 1] = '\0';
              strncpy(lastPublished[lastPublishedCount].value, decoded_val, sizeof(lastPublished[0].value) - 1);
              lastPublished[lastPublishedCount].value[sizeof(lastPublished[0].value) - 1] = '\0';
              lastPublishedCount++;
            }

            if (changed) {
              topic::state(mqttTopicMsgBuf, sizeof(mqttTopicMsgBuf), decoded_name);
              snprintf(mqttTopicValBuf, sizeof(mqttTopicValBuf), "%s", decoded_val);
              bool retain = (strcmp(decoded_name, "fan_speed") == 0 ||
                             strcmp(decoded_name, "extract_air_temp") == 0 ||
                             strcmp(decoded_name, "outdoor_air_temp") == 0 ||
                             strcmp(decoded_name, "extract_air_humidity") == 0 ||
                             strcmp(decoded_name, "outdoor_air_humidity") == 0 ||
                             strcmp(decoded_name, "temp_profile") == 0 ||
                             strcmp(decoded_name, "operating_mode") == 0 ||
                             strcmp(decoded_name, "ventilation_mode") == 0 ||
                             strcmp(decoded_name, "bypass_state") == 0 ||
                             strcmp(decoded_name, "power_consumption_ytd") == 0 ||
                             strcmp(decoded_name, "ah_ytd") == 0 ||
                             strcmp(decoded_name, "remaining_days_filter_replacement") == 0);
              mqtt->writeToTopic(mqttTopicMsgBuf, mqttTopicValBuf, retain);
            }
          }
          
          // Route sensor data
          if (sensorManager) {
            if (strcmp(decoded_name, "extract_air_temp") == 0) {
              Serial.println(" MATCH: extract_air_temp - calling updateInsideTemp()");
              sensorManager->updateInsideTemp(atof(decoded_val));
            }
            else if (strcmp(decoded_name, "outdoor_air_temp") == 0) {
              Serial.println("  MATCH: outdoor_air_temp - calling updateOutsideTemp()");
              sensorManager->updateOutsideTemp(atof(decoded_val));
            }
            else if (strcmp(decoded_name, "extract_air_humidity") == 0) {
              Serial.println("  MATCH: extract_air_humidity - calling updateInsideHumidity()");
              sensorManager->updateInsideHumidity(atof(decoded_val));
            }
            else if (strcmp(decoded_name, "outdoor_air_humidity") == 0) {
              Serial.println("  MATCH: outdoor_air_humidity - calling updateOutsideHumidity()");
              sensorManager->updateOutsideHumidity(atof(decoded_val));
            }
          } else {
            // Note: sensorManager is NULL in bridge mode (headless) - this is expected
          }
          
          // Fan, power, bypass and temperature values for the performance screen
          if (fanDataManager) {
            fanDataManager->onValue(decoded_name, decoded_val);
          }

          // Main-screen values for the web app (/app)
          liveValues.onValue(decoded_name, decoded_val, millis());

          // Route filter data
          if (filterManager) {
            if (strcmp(decoded_name, "remaining_days_filter_replacement") == 0) {
              Serial.println("  MATCH: remaining_days_filter_replacement - calling updateFilterDays()");
              filterManager->updateFilterDays(atoi(decoded_val));
            }
          }
          
          // Fan speed: echo detection, command verification, unit-wins rule.
          // Must run before the control feedback below and must not depend on
          // a ControlManager being linked.
          if (strcmp(decoded_name, "fan_speed") == 0) {
            onFanSpeedFrame((uint8_t)atoi(decoded_val));
          }

          // Operating mode (preset timer) and ventilation mode (auto / manual):
          // confirm or refute a pending auto / manual command. The ventilation
          // mode also drives the mode button of a wired screen.
          if (strcmp(decoded_name, "operating_mode") == 0) {
            onOperatingModeFrame(decoded_val);
          }
          if (strcmp(decoded_name, "ventilation_mode") == 0) {
            onManualModeFrame(decoded_val);
          }

          // Route control feedback
          if (controlManager) {
            if (strcmp(decoded_name, "fan_speed") == 0) {
              Serial.println("  MATCH: fan_speed - calling updateFanSpeedFromCAN()");
              
              controlManager->updateFanSpeedFromCAN(speedArbiter.currentSpeed());
            }
            else if (strcmp(decoded_name, "temp_profile") == 0) {
              Serial.println(" MATCH: temp_profile - calling updateTempProfileFromCAN()");
              uint8_t profile = 0;
              if (strcmp(decoded_val, "cold") == 0) profile = 1;
              else if (strcmp(decoded_val, "warm") == 0) profile = 2;
              controlManager->updateTempProfileFromCAN(profile);
            }
            else if (strcmp(decoded_name, "operating_mode") == 0) {
              controlManager->updateOperatingModeFromCAN(ModeCommand::modeFromName(decoded_val));
            }
          }
          
          // The unit's alarm flag changed: ask for the errors sooner
          if (strcmp(decoded_name, "alarm_flag") == 0) {
            bool flag = strcmp(decoded_val, "0") != 0;
            if (flag != alarmFlag) {
              alarmFlag = flag;
              errorPoll.onAlarmFlagChanged(millis());
            }
          }
        }
      }

      // Only now: an answer that waited in the receive queue still counts
      processErrorPoll();
  }
}