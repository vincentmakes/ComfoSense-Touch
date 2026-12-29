#ifndef SCREEN_ALERT_WAKE_H
#define SCREEN_ALERT_WAKE_H

// A new fault of the unit turns the screen on at night and holds it on until
// somebody touches it. Header-only, no Arduino dependency: host-tested in
// test/host/alert_wake_test.cpp. Used by ScreenManager, which owns the
// backlight and the night window; the faults come from unit_errors.h.
//
// Rules:
//   - A fault that was not active before starts the hold (WAKE): the screen
//     goes on and shows the main page. Also during a hold: another new fault
//     is a WAKE again.
//   - A touch ends the hold. The screen then stays on for its normal time
//     after a touch. A fault that is still active starts no new hold, only a
//     newly gained one does.
//   - No fault left ends the hold too (RELEASE): back to the night rule.

namespace comfoair {

class AlertWake {
 public:
  enum Action {
    NONE,
    WAKE,     // turn the screen on, show the main page
    RELEASE   // the hold is over without a touch: back to the night rule
  };

  AlertWake() : holding_(false) {}

  // The known faults were updated. gained_fault: one is new (see
  // ErrorSet::gainedWakingFault()); any_fault: at least one is active
  // (ErrorSet::anyWakingFault()).
  Action onFaults(bool gained_fault, bool any_fault) {
    if (!any_fault) {
      if (!holding_) return NONE;
      holding_ = false;
      return RELEASE;
    }
    if (!gained_fault) return NONE;
    holding_ = true;
    return WAKE;
  }

  // True: this touch ended a hold, start the normal time after a touch.
  bool onTouch() {
    bool ended = holding_;
    holding_ = false;
    return ended;
  }

  // While true the night rule must not turn the screen off.
  bool holding() const { return holding_; }

 private:
  bool holding_;
};

}  // namespace comfoair

#endif
