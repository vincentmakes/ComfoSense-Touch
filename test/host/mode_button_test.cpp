// Host-side test for the mode button rules in ModeButton.
//
// Build and run from the repository root (no PlatformIO needed):
//   g++ -std=c++11 -Wall -Wextra -o /tmp/mode_button_test test/host/mode_button_test.cpp && /tmp/mode_button_test

#include <cstdio>
#include "../../src/comfoair/mode_button.h"

using comfoair::ModeButton;
using comfoair::ModeCommand;
typedef ModeButton B;
typedef ModeCommand M;

static int failures = 0;
static int checks = 0;

#define CHECK(cond) do { \
    checks++; \
    if (!(cond)) { failures++; printf("  FAIL line %d: %s\n", __LINE__, #cond); } \
  } while (0)

#define TEST(name) printf("%s\n", name)

static const unsigned long HOLD = 4000;

// A unit that reports both values (the normal case), at t = 0
static B button(bool manual, uint8_t timer) {
  B b;
  b.onManualFlag(manual, 0);
  b.onTimerMode(timer, 0);
  return b;
}

int main() {
  CHECK(B::MODE_HOLD_MS == HOLD);
  CHECK(B::SPEED_HOLD_MS == HOLD);

  TEST("nothing reported: MODE, a press sends auto, a speed press shows no clock");
  {
    B b;
    CHECK(b.look() == B::LOOK_UNKNOWN);
    CHECK(b.pressSendsAuto());
    CHECK(!b.unitModeKnown());
    CHECK(!b.reconcile(100));
    CHECK(!b.onSpeedCommand(200));
    CHECK(b.look() == B::LOOK_UNKNOWN);
    CHECK(b.onModeCommand(true, 300));
    CHECK(b.look() == B::LOOK_AUTO);
  }

  TEST("mode auto: AUTO for the schedule, the unit's own boost / away and unknown timers");
  {
    const uint8_t timers[] = { M::MODE_AUTO, M::MODE_BOOST, M::MODE_AWAY, M::MODE_MANUAL, M::MODE_UNKNOWN };
    for (unsigned i = 0; i < sizeof(timers); i++) {
      B b = button(false, timers[i]);
      CHECK(b.look() == B::LOOK_AUTO);
      CHECK(!b.pressSendsAuto());
      CHECK(!b.manualShown());
      CHECK(b.unitOnSchedule() == (timers[i] == M::MODE_AUTO));
    }
  }

  TEST("mode auto + limited_manual: MANUAL with a clock, a press sends auto; either report first");
  {
    B b = button(false, M::MODE_TEMP_SPEED);
    CHECK(b.look() == B::LOOK_TEMP);
    CHECK(b.pressSendsAuto());
    CHECK(!b.manualShown());
    CHECK(!b.unitOnSchedule());

    B c;
    CHECK(c.onTimerMode(M::MODE_TEMP_SPEED, 0));
    CHECK(c.look() == B::LOOK_AUTO);  // PDO 56 not known yet
    CHECK(c.onManualFlag(false, 10));
    CHECK(c.look() == B::LOOK_TEMP);
  }

  TEST("mode manual: MANUAL without a clock, whatever the timer; a press sends auto");
  {
    const uint8_t timers[] = { M::MODE_TEMP_SPEED, M::MODE_MANUAL, M::MODE_AUTO, M::MODE_BOOST };
    for (unsigned i = 0; i < sizeof(timers); i++) {
      B b = button(true, timers[i]);
      CHECK(b.look() == B::LOOK_MANUAL);
      CHECK(b.pressSendsAuto());
      CHECK(b.manualShown());
      CHECK(!b.onSpeedCommand(100));
      CHECK(b.look() == B::LOOK_MANUAL);
    }
  }

  TEST("a speed set elsewhere and its end are shown at once; events return only real changes");
  {
    B b = button(false, M::MODE_AUTO);
    CHECK(!b.onTimerMode(M::MODE_AUTO, 100));
    CHECK(b.onTimerMode(M::MODE_TEMP_SPEED, 200));
    CHECK(b.look() == B::LOOK_TEMP);
    CHECK(!b.onTimerMode(M::MODE_TEMP_SPEED, 300));
    CHECK(!b.onManualFlag(false, 310));
    CHECK(!b.reconcile(320));
    CHECK(b.onTimerMode(M::MODE_AUTO, 400));
    CHECK(b.look() == B::LOOK_AUTO);
    CHECK(b.onManualFlag(true, 500));
    CHECK(b.look() == B::LOOK_MANUAL);
    CHECK(b.onManualFlag(false, 600));
    CHECK(b.look() == B::LOOK_AUTO);
  }

  TEST("speed press in AUTO: clock at once; a stale auto report is held; the unit went limited_manual");
  {
    B b = button(false, M::MODE_AUTO);
    CHECK(b.unitOnSchedule());
    CHECK(b.onSpeedCommand(1000));
    CHECK(b.look() == B::LOOK_TEMP);
    CHECK(!b.unitOnSchedule());
    CHECK(!b.onTimerMode(M::MODE_AUTO, 1500));
    CHECK(b.look() == B::LOOK_TEMP);
    CHECK(!b.onTimerMode(M::MODE_TEMP_SPEED, 2500));
    CHECK(!b.reconcile(1000 + HOLD));
    CHECK(b.look() == B::LOOK_TEMP);
    CHECK(b.onTimerMode(M::MODE_AUTO, 1000 + HOLD + 1));  // ended at the unit: at once
    CHECK(b.look() == B::LOOK_AUTO);
  }

  TEST("speed press in AUTO, command dropped: back to AUTO when the hold ends");
  {
    B b = button(false, M::MODE_AUTO);
    b.onSpeedCommand(1000);
    b.onTimerMode(M::MODE_AUTO, 2500);
    CHECK(!b.reconcile(1000 + HOLD - 1));
    CHECK(b.look() == B::LOOK_TEMP);
    CHECK(b.reconcile(1000 + HOLD));
    CHECK(b.look() == B::LOOK_AUTO);

    // the same when the unit reported nothing at all after the press
    b.onSpeedCommand(10000);
    CHECK(b.reconcile(10000 + HOLD));
    CHECK(b.look() == B::LOOK_AUTO);
  }

  TEST("client mode: the hold lasts while the command waits and restarts when it is sent");
  {
    B b = button(false, M::MODE_AUTO);
    b.onSpeedCommand(1000);
    for (unsigned long t = 1000; t <= 7000; t += 100) {
      b.keepSpeedHold(t);
      CHECK(!b.reconcile(t));
    }
    CHECK(b.look() == B::LOOK_TEMP);
    CHECK(!b.onSpeedCommand(7050));  // sent
    CHECK(!b.reconcile(7050 + HOLD - 1));
    CHECK(b.reconcile(7050 + HOLD));
    CHECK(b.look() == B::LOOK_AUTO);

    b.keepSpeedHold(20000);  // no hold: starts none
    b.onTimerMode(M::MODE_TEMP_SPEED, 20001);
    CHECK(b.onTimerMode(M::MODE_AUTO, 20002));
  }

  TEST("the mode changes at the unit during the speed hold: shown at once");
  {
    B b = button(false, M::MODE_AUTO);
    b.onSpeedCommand(1000);
    CHECK(b.onManualFlag(true, 1200));
    CHECK(b.look() == B::LOOK_MANUAL);
    CHECK(b.onManualFlag(false, 1300));
    CHECK(b.look() == B::LOOK_AUTO);  // last timer report: auto
  }

  TEST("press in TEMP: auto, clock gone at once; stale limited_manual held; the unit went auto");
  {
    B b = button(false, M::MODE_TEMP_SPEED);
    CHECK(b.pressSendsAuto());
    CHECK(b.onModeCommand(true, 1000));
    CHECK(b.look() == B::LOOK_AUTO);
    CHECK(!b.onTimerMode(M::MODE_TEMP_SPEED, 1200));
    CHECK(!b.onManualFlag(false, 1210));
    CHECK(!b.reconcile(1220));
    CHECK(b.look() == B::LOOK_AUTO);
    CHECK(!b.onTimerMode(M::MODE_AUTO, 3000));
    CHECK(!b.reconcile(1000 + HOLD));
    CHECK(b.look() == B::LOOK_AUTO);
  }

  TEST("press in TEMP, command lost: the clock comes back when the hold ends");
  {
    B b = button(false, M::MODE_TEMP_SPEED);
    b.onModeCommand(true, 1000);
    CHECK(!b.reconcile(1000 + HOLD - 1));
    CHECK(b.reconcile(1000 + HOLD));
    CHECK(b.look() == B::LOOK_TEMP);
  }

  TEST("press right after a speed press: the speed hold ends, an auto report counts");
  {
    B b = button(false, M::MODE_AUTO);
    b.onSpeedCommand(1000);
    CHECK(b.onModeCommand(true, 1500));
    CHECK(b.look() == B::LOOK_AUTO);
    CHECK(!b.onTimerMode(M::MODE_AUTO, 2000));
    CHECK(!b.reconcile(9000));
    CHECK(b.look() == B::LOOK_AUTO);
  }

  TEST("speed press right after auto: clock at once, although the mode hold runs");
  {
    B b = button(true, M::MODE_TEMP_SPEED);
    b.onModeCommand(true, 1000);
    CHECK(b.look() == B::LOOK_AUTO);
    CHECK(b.onSpeedCommand(1500));
    CHECK(b.look() == B::LOOK_TEMP);
    CHECK(!b.onManualFlag(true, 1600));   // from before the press
    CHECK(!b.onTimerMode(M::MODE_AUTO, 1700));
    CHECK(b.look() == B::LOOK_TEMP);
    b.onManualFlag(false, 2500);
    b.onTimerMode(M::MODE_TEMP_SPEED, 3000);
    CHECK(!b.reconcile(9000));
    CHECK(b.look() == B::LOOK_TEMP);
  }

  TEST("lasting manual from TEMP: no clock; dropped by the unit: both reports decide");
  {
    B b = button(false, M::MODE_TEMP_SPEED);
    CHECK(b.onModeCommand(false, 1000));
    CHECK(b.look() == B::LOOK_MANUAL);
    CHECK(!b.onManualFlag(false, 1500));
    CHECK(!b.onTimerMode(M::MODE_TEMP_SPEED, 1510));
    CHECK(b.look() == B::LOOK_MANUAL);
    CHECK(b.reconcile(1000 + HOLD));
    CHECK(b.look() == B::LOOK_TEMP);
  }

  TEST("mode hold: a contradicting report is held, then the last report decides");
  {
    B b = button(false, M::MODE_AUTO);
    CHECK(b.onModeCommand(false, 1000));
    CHECK(b.modeHoldActive(1000));
    CHECK(b.modeHoldActive(1000 + HOLD - 1));
    CHECK(!b.modeHoldActive(1000 + HOLD));
    CHECK(!b.onManualFlag(false, 1100));
    CHECK(b.look() == B::LOOK_MANUAL);
    CHECK(!b.onManualFlag(true, 3000));
    CHECK(!b.reconcile(1000 + HOLD));
    CHECK(b.look() == B::LOOK_MANUAL);

    // refused: the last report stays auto
    b.onModeCommand(true, 10000);
    b.onManualFlag(false, 11000);
    b.onModeCommand(false, 20000);
    CHECK(!b.reconcile(20000 + HOLD - 1));
    CHECK(b.reconcile(20000 + HOLD));
    CHECK(b.look() == B::LOOK_AUTO);
    // after the hold a report is shown at once
    CHECK(b.onManualFlag(true, 20000 + HOLD + 1));
    CHECK(b.look() == B::LOOK_MANUAL);
  }

  TEST("press before any report: kept until the unit reports");
  {
    B b;
    b.onModeCommand(false, 1000);
    CHECK(!b.reconcile(9000));
    CHECK(b.look() == B::LOOK_MANUAL);
    CHECK(b.onManualFlag(false, 9100));
    CHECK(b.look() == B::LOOK_AUTO);
  }

  TEST("PDO 56 never reported: PDO 49 decides, never a clock");
  {
    B b;
    CHECK(!b.onTimerMode(M::MODE_BOOST, 0));
    CHECK(b.look() == B::LOOK_UNKNOWN);
    CHECK(!b.unitModeKnown());
    CHECK(b.onTimerMode(M::MODE_TEMP_SPEED, 10));
    CHECK(b.look() == B::LOOK_AUTO);
    CHECK(b.unitModeKnown());
    CHECK(!b.pressSendsAuto());
    CHECK(!b.onTimerMode(M::MODE_AUTO, 20));
    CHECK(b.look() == B::LOOK_AUTO);
    CHECK(!b.onSpeedCommand(30));
    CHECK(b.look() == B::LOOK_AUTO);
    CHECK(!b.onTimerMode(M::MODE_TEMP_SPEED, 40));
    CHECK(!b.reconcile(9000));
    CHECK(b.look() == B::LOOK_AUTO);
    CHECK(b.onTimerMode(M::MODE_MANUAL, 9010));
    CHECK(b.look() == B::LOOK_MANUAL);
    CHECK(!b.onTimerMode(M::MODE_BOOST, 9020));
    CHECK(!b.onTimerMode(M::MODE_AWAY, 9030));
    CHECK(!b.onTimerMode(M::MODE_UNKNOWN, 9040));
    CHECK(b.look() == B::LOOK_MANUAL);
    CHECK(b.onModeCommand(true, 10000));
    CHECK(!b.onTimerMode(M::MODE_MANUAL, 10100));  // held
    CHECK(b.reconcile(10000 + HOLD));
    CHECK(b.look() == B::LOOK_MANUAL);
  }

  TEST("millis() wrap: both holds");
  {
    unsigned long t = 0UL - 1000UL;
    B b = button(false, M::MODE_AUTO);
    b.onSpeedCommand(t);
    CHECK(!b.reconcile(t + HOLD - 1));
    CHECK(b.look() == B::LOOK_TEMP);
    CHECK(b.reconcile(t + HOLD));
    CHECK(b.look() == B::LOOK_AUTO);

    b.onModeCommand(false, t);
    CHECK(!b.reconcile(t + HOLD - 1));
    CHECK(b.look() == B::LOOK_MANUAL);
    CHECK(b.reconcile(t + HOLD));
    CHECK(b.look() == B::LOOK_AUTO);
    CHECK(!b.modeHoldActive(t + 100));  // a finished hold does not start again after a wrap
  }

  printf("\n%d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
