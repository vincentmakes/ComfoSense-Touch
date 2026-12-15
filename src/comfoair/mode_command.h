#ifndef COMFOAIR_MODE_COMMAND_H
#define COMFOAIR_MODE_COMMAND_H

// Operating mode commands (auto / manual), sent in steps and checked against
// the unit. Header-only, no Arduino dependency: host-tested in
// test/host/mode_command_test.cpp.
//
// What the unit does (sources: aiocomfoconnect comfoconnect.py set_mode(),
// docs/PROTOCOL-RMI.md and docs/PROTOCOL-PDO.md):
//   - Manual mode is a timer of the SCHEDULE unit: subunit 08, timer 01.
//       start:  84 15 08 01 00000000 01000000 01
//       cancel: 85 15 08 01
//   - A speed set by hand is the preset timer: subunit 01, timer 01
//     (ventilation_level_N). In auto mode the unit ends it by itself after its
//     default of 2 hours; in manual mode it stays until cancelled.
//   - Back to auto = cancel the manual mode timer, THEN cancel the preset
//     timer (85 15 01 01). Cancelling only the manual mode timer leaves a
//     temporary speed running.
//   - PDO 56 (ventilation_mode) is the manual mode timer: 1 = manual mode,
//     255 = auto mode. THIS is the mode.
//   - PDO 49 (operating_mode) is the active PRESET timer, not the mode:
//       255 = none, the unit follows the schedule
//         1 = a speed set by hand ("limited manual") - in auto mode AND in
//             manual mode. Seen on the owner's unit: "manual" accepted by the
//             unit, PDO 49 still 1.
//         5 = "unlimited manual", only seen in manual mode
//         6 = boost timer, 11 = away timer
//
// Rules:
//   - AUTO: SEND_MANUAL_MODE_OFF, then SEND_SPEED_OVERRIDE_OFF 300 ms later.
//     Nothing here waits for the unit's answer to the first frame, so the gap
//     gives the unit time to handle it.
//     MANUAL: SEND_MANUAL_MODE_ON.
//   - POLL (ask for PDO 49 and PDO 56) 1.5 s after the last frame, once more
//     at 2.25 s if a needed answer is missing and nothing refutes the command
//     yet, decide 3 s after the last frame.
//   - Done (CONFIRMED) as soon as the unit reported, since the last frame:
//       MANUAL: PDO 56 = manual.
//       AUTO:   PDO 56 = auto and PDO 49 = 255.
//     A unit that never reported PDO 56 since boot is judged on PDO 49 alone
//     (MANUAL: 5, AUTO: 255).
//   - RESEND (at most MAX_RESENDS times, then GIVE_UP) only when the unit
//     reported, after the poll, what the command should have changed:
//       MANUAL: PDO 56 = auto.
//       AUTO:   PDO 56 = manual, or PDO 49 = 1 / 5.
//     PDO 49 never refutes MANUAL: 1 is a normal value in manual mode.
//   - AUTO with a boost / away timer or an unknown value on PDO 49 -> BLOCKED,
//     nothing is re-sent. Anything else -> UNCONFIRMED, nothing is re-sent.
//
// Known limit: a mode change made at the unit within those 3 s, when the
// frame showing the wanted mode was missed, looks like "not applied" and the
// command is re-sent.

#include <stdint.h>
#include <string.h>

namespace comfoair {

class ModeCommand {
 public:
  // PDO 49 values (active preset timer)
  static const uint8_t MODE_UNKNOWN = 0;
  static const uint8_t MODE_TEMP_SPEED = 1;   // speed set by hand ("limited_manual")
  static const uint8_t MODE_MANUAL = 5;       // "unlimited_manual", manual mode only
  static const uint8_t MODE_BOOST = 6;
  static const uint8_t MODE_AWAY = 11;
  static const uint8_t MODE_AUTO = 255;       // following the schedule

  // PDO 56 values (manual mode timer)
  static const uint8_t MANUAL_FLAG_ON = 1;
  static const uint8_t MANUAL_FLAG_OFF = 255;

  // Manual mode as reported on PDO 56
  static const int8_t FLAG_UNKNOWN = -1;
  static const int8_t FLAG_AUTO = 0;
  static const int8_t FLAG_MANUAL = 1;

  static const unsigned long FRAME_GAP_MS = 300;
  static const unsigned long POLL_AFTER_MS = 1500;
  static const unsigned long REPOLL_AFTER_MS = 2250;  // ask once more if the first poll got no answer
  static const unsigned long DEADLINE_MS = 3000;
  static const uint8_t MAX_RESENDS = 2;

  enum Target { TARGET_AUTO, TARGET_MANUAL };

  enum Action {
    NONE,
    SEND_MANUAL_MODE_OFF,     // 85 15 08 01
    SEND_SPEED_OVERRIDE_OFF,  // 85 15 01 01
    SEND_MANUAL_MODE_ON,      // 84 15 08 01 ...
    POLL,                     // request PDO 49 and PDO 56
    RESEND,                   // not applied: the frames follow on the next ticks
    GIVE_UP,                  // still not applied after MAX_RESENDS
    UNCONFIRMED,              // the unit did not report what is needed to judge
    BLOCKED                   // auto: the unit reports a boost / away timer or an unknown value
  };

  enum UnitEvent { NO_EVENT, CONFIRMED };

  ModeCommand()
      : pending_(false), target_(TARGET_AUTO), step_(0), last_frame_at_(0),
        polled_(false), repolled_(false), manual_pdo_seen_(false),
        preset_now_(MODE_UNKNOWN), manual_now_(FLAG_UNKNOWN),
        have_preset_(false), have_manual_(false), resends_(0) {}

  // A mode command was requested. Replaces one that is still in progress.
  void start(Target target) {
    pending_ = true;
    target_ = target;
    resends_ = 0;
    restart();
  }

  // A newer command took over (e.g. a speed command after "auto").
  void cancel() { pending_ = false; }

  // The unit reported its active preset timer (PDO 49 data frame).
  UnitEvent onUnitMode(uint8_t mode) {
    if (!pending_ || step_ < frames()) return NO_EVENT;  // not everything sent yet
    preset_now_ = mode;
    if (polled_) have_preset_ = true;
    return check();
  }

  // The unit reported its manual mode timer (PDO 56 data frame).
  UnitEvent onManualMode(bool manual) {
    manual_pdo_seen_ = true;
    if (!pending_ || step_ < frames()) return NO_EVENT;  // not everything sent yet
    manual_now_ = manual ? FLAG_MANUAL : FLAG_AUTO;
    if (polled_) have_manual_ = true;
    return check();
  }

  // Call regularly. Returns what to do now.
  Action tick(unsigned long now) {
    if (!pending_) return NONE;

    if (step_ < frames()) {
      if (step_ > 0 && now - last_frame_at_ < FRAME_GAP_MS) return NONE;
      Action a = frameAction(step_);
      step_++;
      last_frame_at_ = now;
      return a;
    }

    unsigned long elapsed = now - last_frame_at_;
    if (!polled_ && elapsed >= POLL_AFTER_MS) {
      polled_ = true;
      return POLL;
    }
    // Frames are sent single-shot: a poll that lost arbitration is simply gone.
    if (polled_ && !repolled_ && !refuted() && answerMissing() && elapsed >= REPOLL_AFTER_MS) {
      repolled_ = true;
      return POLL;
    }
    if (elapsed < DEADLINE_MS) return NONE;

    if (refuted()) {
      if (resends_ >= MAX_RESENDS) {
        pending_ = false;
        return GIVE_UP;
      }
      resends_++;
      restart();
      return RESEND;
    }
    pending_ = false;
    return blocked() ? BLOCKED : UNCONFIRMED;
  }

  bool pending() const { return pending_; }
  Target target() const { return target_; }
  uint8_t resends() const { return resends_; }
  // What the unit reported after the poll of the current attempt.
  uint8_t lastReport() const { return have_preset_ ? preset_now_ : MODE_UNKNOWN; }    // PDO 49
  int8_t manualReport() const { return have_manual_ ? manual_now_ : FLAG_UNKNOWN; }   // PDO 56
  bool manualPdoSeen() const { return manual_pdo_seen_; }

  // ventilation_mode strings published on MQTT <-> PDO 56.
  // Returns 0 for a value that is neither manual nor auto.
  static const char* manualFlagName(uint8_t value) {
    if (value == MANUAL_FLAG_ON) return "manual";
    if (value == MANUAL_FLAG_OFF) return "auto";
    return 0;
  }

  static int8_t manualFlagFromName(const char* name) {
    if (!name) return FLAG_UNKNOWN;
    if (strcmp(name, "manual") == 0) return FLAG_MANUAL;
    if (strcmp(name, "auto") == 0) return FLAG_AUTO;
    return FLAG_UNKNOWN;
  }

  // operating_mode strings published on MQTT <-> PDO 49 values.
  // Accepts the "unlimited_manu" that firmware before 1.6.0 published.
  static uint8_t modeFromName(const char* name) {
    if (!name) return MODE_UNKNOWN;
    if (strcmp(name, "auto") == 0) return MODE_AUTO;
    if (strcmp(name, "limited_manual") == 0) return MODE_TEMP_SPEED;
    if (strncmp(name, "unlimited_manu", 14) == 0) return MODE_MANUAL;
    if (strcmp(name, "boost") == 0) return MODE_BOOST;
    if (strcmp(name, "away") == 0) return MODE_AWAY;
    return MODE_UNKNOWN;
  }

  // Returns 0 for a value without a name.
  static const char* modeName(uint8_t mode) {
    switch (mode) {
      case MODE_AUTO: return "auto";
      case MODE_TEMP_SPEED: return "limited_manual";
      case MODE_MANUAL: return "unlimited_manual";
      case MODE_BOOST: return "boost";
      case MODE_AWAY: return "away";
      default: return 0;
    }
  }

 private:
  void restart() {
    step_ = 0;
    polled_ = false;
    repolled_ = false;
    preset_now_ = MODE_UNKNOWN;
    manual_now_ = FLAG_UNKNOWN;
    have_preset_ = false;
    have_manual_ = false;
  }

  uint8_t frames() const { return target_ == TARGET_AUTO ? 2 : 1; }

  Action frameAction(uint8_t step) const {
    if (target_ == TARGET_MANUAL) return SEND_MANUAL_MODE_ON;
    return step == 0 ? SEND_MANUAL_MODE_OFF : SEND_SPEED_OVERRIDE_OFF;
  }

  UnitEvent check() {
    if (!satisfied()) return NO_EVENT;
    pending_ = false;
    return CONFIRMED;
  }

  // The unit is where the command wanted it, going by the latest reports
  // since the last frame.
  bool satisfied() const {
    if (target_ == TARGET_MANUAL) {
      if (manual_now_ == FLAG_MANUAL) return true;
      return !manual_pdo_seen_ && preset_now_ == MODE_MANUAL;
    }
    if (preset_now_ != MODE_AUTO) return false;
    return manual_now_ == FLAG_AUTO || !manual_pdo_seen_;
  }

  // An answer to the poll that is needed to judge has not arrived.
  bool answerMissing() const {
    if (target_ == TARGET_MANUAL) return !have_manual_;
    return !have_manual_ || !have_preset_;
  }

  // The unit reported, after the poll, what the command should have changed.
  bool refuted() const {
    if (target_ == TARGET_MANUAL) return have_manual_ && manual_now_ == FLAG_AUTO;
    if (have_manual_ && manual_now_ == FLAG_MANUAL) return true;
    return have_preset_ && (preset_now_ == MODE_TEMP_SPEED || preset_now_ == MODE_MANUAL);
  }

  // Auto: a boost / away timer or an unknown preset timer is not ours to cancel.
  bool blocked() const {
    return target_ == TARGET_AUTO && have_preset_ && preset_now_ != MODE_AUTO;
  }

  bool pending_;
  Target target_;
  uint8_t step_;                 // next frame to send
  unsigned long last_frame_at_;
  bool polled_;
  bool repolled_;
  bool manual_pdo_seen_;         // PDO 56 was reported at least once since boot
  uint8_t preset_now_;           // latest PDO 49 since the last frame
  int8_t manual_now_;            // latest PDO 56 since the last frame
  bool have_preset_;             // PDO 49 was reported after the poll
  bool have_manual_;             // PDO 56 was reported after the poll
  uint8_t resends_;
};

}  // namespace comfoair

#endif
