#ifndef FAN_SPEED_ARBITER_H
#define FAN_SPEED_ARBITER_H

#include <stdint.h>

// ============================================================================
// FanSpeedArbiter - decides who gets to set the fan speed.
//
// RULE: THE UNIT ALWAYS WINS.
// "Unit" = the MVHR itself, its display, its own schedule and any ComfoNet
// controller (ComfoSense C). Everything arriving over MQTT (Home Assistant,
// the touch display in client mode) is the other side.
//
//  - A speed command is only re-sent when the unit itself reports, after the
//    command, that it is still at the speed it had before. If it reports any
//    other speed, somebody changed it at the unit: the pending command is
//    dropped. If it reports nothing, we do not know and do not re-send.
//  - For UNIT_WINS_WINDOW_MS after the unit changes speed on its own, every
//    MQTT speed request is dropped. This covers HA echoing the unit's own
//    change back as a command (which would turn a schedule step, "auto" or
//    the end of a boost into a manual override) and stale echoes that would
//    revert a second quick change made at the unit.
//  - Echoes of our own commands are dropped as before: the request equals the
//    confirmed speed within ECHO_WINDOW_MS of our last command.
//
// Header-only and free of Arduino dependencies (time is passed in) so the
// rules can be tested on the host: see test/host/fan_speed_arbiter_test.cpp
// ============================================================================

namespace comfoair {

class FanSpeedArbiter {
 public:
  static const uint8_t UNKNOWN = 255;

  static const unsigned long ECHO_WINDOW_MS = 2000;       // echo of our own command
  static const unsigned long UNIT_WINS_WINDOW_MS = 2000;  // MQTT requests dropped after a unit-side change
  static const unsigned long POLL_AFTER_MS = 1500;        // ask the unit for its speed this long after a command
  static const unsigned long REPOLL_AFTER_MS = 2250;      // ask once more if the first poll got no answer
  static const unsigned long DEADLINE_MS = 3000;          // decide on a re-send this long after a command
  static const uint8_t MAX_RESENDS = 2;

  // What to do with a speed request received over MQTT
  enum Decision {
    SEND,              // forward to the unit
    IGNORE_ECHO,       // echo of our own command
    IGNORE_UNIT_WINS   // the unit just changed speed on its own
  };

  // What loop() must do now
  enum Action {
    NONE,
    POLL,         // send an RTR for PDO 65
    RESEND,       // re-send target(); then call onCommandSent(target(), now, true)
    GIVE_UP,      // unit still at the old speed after MAX_RESENDS re-sends
    UNCONFIRMED   // unit never reported its speed after the command; not re-sending
  };

  // What a fan speed frame from the unit meant
  enum UnitEvent {
    NO_CHANGE,
    FIRST_VALUE,               // first speed seen since boot
    CONFIRMED,                 // unit reached the speed we commanded
    CHANGED_AT_UNIT,           // unit changed on its own; unit-wins window started
    CHANGED_AT_UNIT_ABANDONED  // same, and a pending command of ours was dropped
  };

  // A speed request arrived over MQTT.
  Decision onRequest(uint8_t speed, unsigned long now) const {
    if (has_unit_change_ && now - unit_change_at_ < UNIT_WINS_WINDOW_MS) {
      return IGNORE_UNIT_WINS;
    }
    if (has_command_ && speed == current_ && now - last_command_at_ < ECHO_WINDOW_MS) {
      return IGNORE_ECHO;
    }
    return SEND;
  }

  // We sent a speed command to the unit (MQTT, touch, or a re-send).
  void onCommandSent(uint8_t speed, unsigned long now, bool is_resend = false) {
    has_command_ = true;
    last_command_at_ = now;

    if (is_resend) {
      resends_++;
    } else {
      resends_ = 0;
      baseline_ = current_;  // speed the unit had when this command was issued
    }
    target_ = speed;
    sent_at_ = now;
    polled_ = false;
    repolled_ = false;
    still_at_baseline_ = false;
  }

  // A command that changes the operating mode was sent (auto, manual, boost).
  // The speed is no longer ours to verify: without this, a re-send of an
  // earlier speed command could undo the "auto" that followed it.
  void cancelVerification() { clearVerification(); }

  // A PDO 65 data frame was decoded: the unit reports its speed.
  UnitEvent onUnitSpeed(uint8_t speed, unsigned long now) {
    uint8_t previous = current_;
    current_ = speed;

    if (target_ != UNKNOWN) {
      if (speed == target_) {
        clearVerification();
        return CONFIRMED;
      }
      if (baseline_ == UNKNOWN) {
        baseline_ = speed;  // command was sent before we knew the unit's speed
      }
      if (speed == baseline_) {
        // Only counts as evidence once the command has had time to act
        if (polled_) still_at_baseline_ = true;
        return previous == UNKNOWN ? FIRST_VALUE : NO_CHANGE;
      }
      // Neither what we asked for nor what it was: changed at the unit.
      clearVerification();
      markUnitChange(now);
      return CHANGED_AT_UNIT_ABANDONED;
    }

    if (previous == UNKNOWN) return FIRST_VALUE;
    if (speed == previous) return NO_CHANGE;

    markUnitChange(now);
    return CHANGED_AT_UNIT;
  }

  // Call every loop iteration.
  Action tick(unsigned long now) {
    if (target_ == UNKNOWN) return NONE;

    unsigned long elapsed = now - sent_at_;

    if (!polled_ && elapsed >= POLL_AFTER_MS) {
      polled_ = true;
      return POLL;
    }
    // No answer to the first poll: ask once more. Frames are sent single-shot,
    // so a poll that lost arbitration on a busy bus is simply gone.
    if (polled_ && !repolled_ && !still_at_baseline_ && elapsed >= REPOLL_AFTER_MS) {
      repolled_ = true;
      return POLL;
    }
    if (elapsed < DEADLINE_MS) return NONE;

    if (!still_at_baseline_) {
      // The unit told us nothing after the command. Not knowing is not a
      // reason to push the command again.
      clearVerification();
      return UNCONFIRMED;
    }
    if (resends_ < MAX_RESENDS) {
      return RESEND;
    }
    clearVerification();
    return GIVE_UP;
  }

  uint8_t currentSpeed() const { return current_; }           // last speed reported by the unit
  uint8_t target() const { return target_; }                  // UNKNOWN when nothing is pending
  uint8_t resends() const { return resends_; }
  bool verificationPending() const { return target_ != UNKNOWN; }
  unsigned long lastCommandAt() const { return last_command_at_; }
  unsigned long unitChangeAt() const { return unit_change_at_; }

 private:
  void clearVerification() {
    target_ = UNKNOWN;
    baseline_ = UNKNOWN;
    polled_ = false;
    repolled_ = false;
    still_at_baseline_ = false;
  }

  void markUnitChange(unsigned long now) {
    has_unit_change_ = true;
    unit_change_at_ = now;
  }

  uint8_t current_ = UNKNOWN;

  bool has_command_ = false;
  unsigned long last_command_at_ = 0;

  bool has_unit_change_ = false;
  unsigned long unit_change_at_ = 0;

  // Verification of the last command
  uint8_t target_ = UNKNOWN;
  uint8_t baseline_ = UNKNOWN;
  unsigned long sent_at_ = 0;
  uint8_t resends_ = 0;
  bool polled_ = false;
  bool repolled_ = false;
  bool still_at_baseline_ = false;
};

}  // namespace comfoair

#endif  // FAN_SPEED_ARBITER_H
