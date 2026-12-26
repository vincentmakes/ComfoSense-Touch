#ifndef COMFOAIR_MODE_BUTTON_H
#define COMFOAIR_MODE_BUTTON_H

// What the mode button shows and what a press of it sends. Header-only, no
// Arduino dependency: host-tested in test/host/mode_button_test.cpp.
//
// The unit reports two values (see mode_command.h):
//   PDO 56 (ventilation_mode): auto or manual. THIS is the mode.
//   PDO 49 (operating_mode): the active speed timer. 1 (limited_manual) = a
//     speed set by hand; in auto mode it is temporary, the unit ends it by itself.
//
//   Look         Unit reports                              A press sends
//   LOOK_AUTO    mode auto, PDO 49 not 1                   manual
//   LOOK_TEMP    mode auto, PDO 49 = 1 (MANUAL + clock)    auto
//   LOOK_MANUAL  mode manual, whatever PDO 49 says         auto
//   LOOK_UNKNOWN nothing reported or pressed yet (MODE)    auto
//
// Rules:
//   - The unit is the authority. Every report is stored; the two holds only
//     delay showing it, and reconcile() shows the last one when they are over.
//   - A mode press is shown at once and takes the clock away. For MODE_HOLD_MS
//     a report of the other mode and a limited_manual are not shown: they are
//     most likely from before the press.
//   - A speed press (minus, plus, BOOST) in LOOK_AUTO shows LOOK_TEMP at once.
//     For SPEED_HOLD_MS a report that would take the clock away is not shown.
//     A command the bridge dropped therefore falls back to AUTO.
//   - The newest press wins: a mode press ends the speed hold, a speed press
//     shows the clock also while the mode hold runs.
//   - A unit that never reported PDO 56 (older bridge) is judged on PDO 49:
//     auto, limited_manual -> AUTO, unlimited_manual -> MANUAL, boost / away /
//     unknown keep the look. Never a clock.

#include <stdint.h>
#include "mode_command.h"

namespace comfoair {

class ModeButton {
 public:
  enum Look { LOOK_UNKNOWN, LOOK_AUTO, LOOK_TEMP, LOOK_MANUAL };

  static const unsigned long MODE_HOLD_MS = 4000;   // send -> bridge poll (1.5 s) -> report
  static const unsigned long SPEED_HOLD_MS = 4000;  // the same for a speed command

  ModeButton()
      : shown_(false), manual_(false), temporary_(false),
        unit_mode_known_(false), manual_flag_known_(false), unit_manual_(false),
        timer_(ModeCommand::MODE_UNKNOWN), on_schedule_(false),
        mode_hold_(false), mode_hold_start_(0),
        speed_hold_(false), speed_hold_start_(0) {}

  Look look() const {
    if (!shown_) return LOOK_UNKNOWN;
    if (manual_) return LOOK_MANUAL;
    return temporary_ ? LOOK_TEMP : LOOK_AUTO;
  }

  // The other mode; from the clock back to the schedule.
  bool pressSendsAuto() const { return look() != LOOK_AUTO; }

  // Every event returns true when the look changed.

  // The unit reported its mode (PDO 56).
  bool onManualFlag(bool manual, unsigned long now) {
    manual_flag_known_ = true;
    unit_mode_known_ = true;
    unit_manual_ = manual;
    return follow(now);
  }

  // The unit reported its active speed timer (PDO 49, ModeCommand::MODE_*).
  bool onTimerMode(uint8_t timer, unsigned long now) {
    timer_ = timer;
    on_schedule_ = (timer == ModeCommand::MODE_AUTO);
    if (!manual_flag_known_) {
      if (timer == ModeCommand::MODE_AUTO || timer == ModeCommand::MODE_TEMP_SPEED) {
        unit_manual_ = false;
      } else if (timer == ModeCommand::MODE_MANUAL) {
        unit_manual_ = true;
      } else {
        return false;  // a boost / away timer does not say auto or manual
      }
      unit_mode_known_ = true;
    }
    return follow(now);
  }

  // A speed command of this screen: call it on the press and again when the
  // command is sent (client mode sends it later), which restarts the hold.
  bool onSpeedCommand(unsigned long now) {
    Look before = look();
    on_schedule_ = false;  // a speed set by hand is now active at the unit
    speed_hold_ = true;
    speed_hold_start_ = now;
    if (manual_flag_known_ && shown_ && !manual_) temporary_ = true;
    return look() != before;
  }

  // The speed command still waits to be sent: the hold must not run out before.
  void keepSpeedHold(unsigned long now) {
    if (speed_hold_) speed_hold_start_ = now;
  }

  // "auto" or "manual" is sent: a press, or the return to the schedule.
  bool onModeCommand(bool to_auto, unsigned long now) {
    Look before = look();
    mode_hold_ = true;
    mode_hold_start_ = now;
    speed_hold_ = false;
    shown_ = true;
    manual_ = !to_auto;
    temporary_ = false;
    return look() != before;
  }

  // Call regularly: shows the unit's last report once a hold is over, also
  // when a command was lost and the unit therefore never reported a change.
  bool reconcile(unsigned long now) {
    if (!modeHoldActive(now)) mode_hold_ = false;
    if (!speedHoldActive(now)) speed_hold_ = false;
    return follow(now);
  }

  bool modeHoldActive(unsigned long now) const {
    return mode_hold_ && now - mode_hold_start_ < MODE_HOLD_MS;
  }

  bool manualShown() const { return manual_; }       // the unit's lasting manual mode, not the clock
  bool unitModeKnown() const { return unit_mode_known_; }
  bool unitOnSchedule() const { return on_schedule_; }  // last PDO 49 was auto, no speed set here since

 private:
  bool speedHoldActive(unsigned long now) const {
    return speed_hold_ && now - speed_hold_start_ < SPEED_HOLD_MS;
  }

  // Shows the unit's last reports, except what a hold keeps back.
  bool follow(unsigned long now) {
    Look before = look();
    if (unit_mode_known_ && !modeHoldActive(now)) {
      manual_ = unit_manual_;
      shown_ = true;
    }
    bool clock = manual_flag_known_ && !manual_ && timer_ == ModeCommand::MODE_TEMP_SPEED;
    if (manual_) {
      temporary_ = false;
    } else if (clock ? !modeHoldActive(now) : !speedHoldActive(now)) {
      temporary_ = clock;
    }
    return look() != before;
  }

  bool shown_;               // false until the first report or press
  bool manual_;              // the word shown: manual mode
  bool temporary_;           // the clock shown: auto mode, speed set by hand
  bool unit_mode_known_;     // the unit reported auto or manual at least once
  bool manual_flag_known_;   // ... on PDO 56, which then decides alone
  bool unit_manual_;         // last mode reported
  uint8_t timer_;            // last PDO 49 reported
  bool on_schedule_;
  bool mode_hold_;           // a mode command was sent recently
  unsigned long mode_hold_start_;
  bool speed_hold_;          // a speed command waits or was sent recently
  unsigned long speed_hold_start_;
};

}  // namespace comfoair

#endif
