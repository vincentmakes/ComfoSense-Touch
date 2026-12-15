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
//   - PDO 49 (operating_mode) reports the active preset timer:
//       255 = auto (following the schedule)
//         1 = auto mode with a temporary speed ("limited manual")
//         5 = manual mode ("unlimited manual")
//         6 = boost timer, 11 = away timer
//
// Rules:
//   - AUTO: SEND_MANUAL_MODE_OFF, then SEND_SPEED_OVERRIDE_OFF 300 ms later.
//     Nothing here waits for the unit's answer to the first frame, so the gap
//     gives the unit time to handle it.
//     MANUAL: SEND_MANUAL_MODE_ON.
//   - POLL (ask for PDO 49) 1.5 s after the last frame, once more at 2.25 s
//     if there was no answer, decide 3 s after the last frame.
//   - The unit reported the wanted mode since the last frame -> done.
//   - The unit reported, after the poll, a mode the command should have
//     changed -> RESEND, at most MAX_RESENDS times, then GIVE_UP.
//   - The unit reported a boost / away timer or an unknown mode -> BLOCKED,
//     nothing is re-sent. No report -> UNCONFIRMED, nothing is re-sent.
//
// Known limit: a mode change made at the unit within those 3 s, when the
// frame showing the wanted mode was missed, looks like "not applied" and the
// command is re-sent.

#include <stdint.h>
#include <string.h>

namespace comfoair {

class ModeCommand {
 public:
  // PDO 49 values
  static const uint8_t MODE_UNKNOWN = 0;
  static const uint8_t MODE_TEMP_SPEED = 1;   // auto mode, temporary speed ("limited_manual")
  static const uint8_t MODE_MANUAL = 5;       // manual mode ("unlimited_manual")
  static const uint8_t MODE_BOOST = 6;
  static const uint8_t MODE_AWAY = 11;
  static const uint8_t MODE_AUTO = 255;       // following the schedule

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
    POLL,                     // request PDO 49
    RESEND,                   // not applied: the frames follow on the next ticks
    GIVE_UP,                  // still not applied after MAX_RESENDS
    UNCONFIRMED,              // the unit did not report its mode
    BLOCKED                   // the unit reports a boost / away timer or an unknown mode
  };

  enum UnitEvent { NO_EVENT, CONFIRMED };

  ModeCommand()
      : pending_(false), target_(TARGET_AUTO), step_(0), last_frame_at_(0),
        polled_(false), repolled_(false), have_report_(false), last_report_(MODE_UNKNOWN), resends_(0) {}

  // A mode command was requested. Replaces one that is still in progress.
  void start(Target target) {
    pending_ = true;
    target_ = target;
    resends_ = 0;
    restart();
  }

  // A newer command took over (e.g. a speed command after "auto").
  void cancel() { pending_ = false; }

  // The unit reported its mode (PDO 49 data frame).
  UnitEvent onUnitMode(uint8_t mode) {
    if (!pending_ || step_ < frames()) return NO_EVENT;  // not everything sent yet
    if (mode == wanted()) {
      pending_ = false;
      return CONFIRMED;
    }
    if (polled_) {
      have_report_ = true;
      last_report_ = mode;
    }
    return NO_EVENT;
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
    if (polled_ && !repolled_ && !have_report_ && elapsed >= REPOLL_AFTER_MS) {
      repolled_ = true;
      return POLL;
    }
    if (elapsed < DEADLINE_MS) return NONE;

    if (!have_report_) {
      pending_ = false;
      return UNCONFIRMED;
    }
    if (!shouldHaveChanged(last_report_)) {
      pending_ = false;
      return BLOCKED;
    }
    if (resends_ >= MAX_RESENDS) {
      pending_ = false;
      return GIVE_UP;
    }
    resends_++;
    restart();
    return RESEND;
  }

  bool pending() const { return pending_; }
  Target target() const { return target_; }
  uint8_t resends() const { return resends_; }
  uint8_t lastReport() const { return last_report_; }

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
    have_report_ = false;
    last_report_ = MODE_UNKNOWN;
  }

  uint8_t frames() const { return target_ == TARGET_AUTO ? 2 : 1; }

  Action frameAction(uint8_t step) const {
    if (target_ == TARGET_MANUAL) return SEND_MANUAL_MODE_ON;
    return step == 0 ? SEND_MANUAL_MODE_OFF : SEND_SPEED_OVERRIDE_OFF;
  }

  uint8_t wanted() const { return target_ == TARGET_AUTO ? MODE_AUTO : MODE_MANUAL; }

  // Modes the command acts on. A boost or away timer is not ours to cancel.
  bool shouldHaveChanged(uint8_t mode) const {
    if (target_ == TARGET_AUTO) return mode == MODE_TEMP_SPEED || mode == MODE_MANUAL;
    return mode == MODE_AUTO || mode == MODE_TEMP_SPEED;
  }

  bool pending_;
  Target target_;
  uint8_t step_;                 // next frame to send
  unsigned long last_frame_at_;
  bool polled_;
  bool repolled_;
  bool have_report_;             // a report arrived after the poll
  uint8_t last_report_;
  uint8_t resends_;
};

}  // namespace comfoair

#endif
