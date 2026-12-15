// Host-side test for the "unit always wins" rules in FanSpeedArbiter.
//
// Build and run from the repository root (no PlatformIO needed):
//   g++ -std=c++11 -Wall -Wextra -o /tmp/arbiter_test test/host/fan_speed_arbiter_test.cpp && /tmp/arbiter_test

#include <cstdio>
#include "../../src/comfoair/fan_speed_arbiter.h"

using comfoair::FanSpeedArbiter;
typedef FanSpeedArbiter A;

static int failures = 0;
static int checks = 0;

#define CHECK(cond) do { \
    checks++; \
    if (!(cond)) { failures++; printf("  FAIL line %d: %s\n", __LINE__, #cond); } \
  } while (0)

#define TEST(name) printf("%s\n", name)

// Runs tick() once per millisecond over [from, to] and reports the single
// action that occurred (NONE if nothing happened). Fails on more than one.
static A::Action runTicks(A &a, unsigned long from, unsigned long to, unsigned long *at = nullptr) {
  A::Action seen = A::NONE;
  for (unsigned long t = from; t <= to; t++) {
    A::Action act = a.tick(t);
    if (act != A::NONE) {
      CHECK(seen == A::NONE);
      seen = act;
      if (at) *at = t;
    }
  }
  return seen;
}

// Unit at `speed`, long enough ago that no window is open at `t0`.
static A settled(uint8_t speed) {
  A a;
  a.onUnitSpeed(speed, 0);
  return a;
}

int main() {
  const unsigned long T0 = 100000;  // "minutes later"

  TEST("first value after boot does not open a unit-wins window");
  {
    A a;
    CHECK(a.currentSpeed() == A::UNKNOWN);
    CHECK(a.onUnitSpeed(1, 10) == A::FIRST_VALUE);
    CHECK(a.currentSpeed() == 1);
    CHECK(a.onRequest(0, 20) == A::SEND);
  }

  TEST("command confirmed by the unit: no re-send");
  {
    A a = settled(1);
    CHECK(a.onRequest(0, T0) == A::SEND);
    a.onCommandSent(0, T0);
    CHECK(a.verificationPending());
    CHECK(a.onUnitSpeed(0, T0 + 200) == A::CONFIRMED);
    CHECK(!a.verificationPending());
    CHECK(runTicks(a, T0 + 200, T0 + 10000) == A::NONE);
    // The confirmation is ours, not a unit-side change: no unit-wins window
    CHECK(a.onRequest(2, T0 + 300) == A::SEND);
  }

  TEST("lost command: poll, unit still at old speed, re-send, confirmed");
  {
    A a = settled(1);
    a.onCommandSent(0, T0);
    unsigned long at = 0;
    CHECK(runTicks(a, T0, T0 + 2000, &at) == A::POLL);
    CHECK(at == T0 + A::POLL_AFTER_MS);
    CHECK(a.onUnitSpeed(1, T0 + 1600) == A::NO_CHANGE);  // poll reply: still 1
    CHECK(runTicks(a, T0 + 2001, T0 + 3000, &at) == A::RESEND);
    CHECK(at == T0 + A::DEADLINE_MS);
    CHECK(a.target() == 0);
    a.onCommandSent(a.target(), at, true);
    CHECK(a.resends() == 1);
    CHECK(a.onUnitSpeed(0, at + 150) == A::CONFIRMED);
    CHECK(runTicks(a, at + 150, at + 10000) == A::NONE);
  }

  TEST("lost command, unit never answers the poll: no re-send");
  {
    A a = settled(1);
    a.onCommandSent(0, T0);
    unsigned long at = 0;
    CHECK(runTicks(a, T0, T0 + 2000, &at) == A::POLL);
    CHECK(at == T0 + A::POLL_AFTER_MS);
    CHECK(runTicks(a, T0 + 2001, T0 + 2999, &at) == A::POLL);  // no answer: asked once more
    CHECK(at == T0 + A::REPOLL_AFTER_MS);
    CHECK(runTicks(a, T0 + 3000, T0 + 3000) == A::UNCONFIRMED);
    CHECK(!a.verificationPending());
    CHECK(runTicks(a, T0 + 3001, T0 + 20000) == A::NONE);
  }

  TEST("first poll lost, unit answers the second one: re-sent on that evidence");
  {
    A a = settled(1);
    a.onCommandSent(0, T0);
    CHECK(runTicks(a, T0, T0 + 2000) == A::POLL);
    CHECK(runTicks(a, T0 + 2001, T0 + 2300) == A::POLL);
    CHECK(a.onUnitSpeed(1, T0 + 2350) == A::NO_CHANGE);  // still at the old speed
    CHECK(runTicks(a, T0 + 2351, T0 + 3000) == A::RESEND);
  }

  TEST("unit answered the first poll: no second poll");
  {
    A a = settled(1);
    a.onCommandSent(0, T0);
    CHECK(runTicks(a, T0, T0 + 1500) == A::POLL);
    CHECK(a.onUnitSpeed(1, T0 + 1600) == A::NO_CHANGE);
    CHECK(runTicks(a, T0 + 1601, T0 + 2999) == A::NONE);
  }

  TEST("old-speed frame BEFORE the poll is not evidence: no re-send");
  {
    A a = settled(1);
    a.onCommandSent(0, T0);
    CHECK(a.onUnitSpeed(1, T0 + 50) == A::NO_CHANGE);  // e.g. reply to a ComfoSense request
    CHECK(runTicks(a, T0, T0 + 2000) == A::POLL);
    CHECK(runTicks(a, T0 + 2001, T0 + 2999) == A::POLL);
    CHECK(runTicks(a, T0 + 3000, T0 + 3000) == A::UNCONFIRMED);
  }

  TEST("unit changed to a third speed during verification: unit wins, no re-send");
  {
    A a = settled(1);
    a.onCommandSent(0, T0);                 // HA asks for 0, command is lost
    CHECK(a.onUnitSpeed(2, T0 + 800) == A::CHANGED_AT_UNIT_ABANDONED);  // ComfoSense -> 2
    CHECK(!a.verificationPending());
    CHECK(a.currentSpeed() == 2);
    CHECK(runTicks(a, T0 + 800, T0 + 20000) == A::NONE);
    // ...and MQTT requests are dropped for the unit-wins window
    CHECK(a.onRequest(0, T0 + 900) == A::IGNORE_UNIT_WINS);
    CHECK(a.onRequest(2, T0 + 900) == A::IGNORE_UNIT_WINS);
    CHECK(a.onRequest(0, T0 + 800 + A::UNIT_WINS_WINDOW_MS) == A::SEND);
  }

  TEST("unit changed to a third speed AFTER the poll showed the old speed: no re-send");
  {
    A a = settled(1);
    a.onCommandSent(0, T0);
    CHECK(runTicks(a, T0, T0 + 1500) == A::POLL);
    CHECK(a.onUnitSpeed(1, T0 + 1600) == A::NO_CHANGE);
    CHECK(a.onUnitSpeed(3, T0 + 2500) == A::CHANGED_AT_UNIT_ABANDONED);
    CHECK(runTicks(a, T0 + 2500, T0 + 20000) == A::NONE);
  }

  TEST("command confirmed, then changed at the unit: no re-send, window opens");
  {
    A a = settled(1);
    a.onCommandSent(0, T0);
    CHECK(a.onUnitSpeed(0, T0 + 200) == A::CONFIRMED);
    CHECK(a.onUnitSpeed(1, T0 + 1000) == A::CHANGED_AT_UNIT);  // back to 1 at the ComfoSense
    CHECK(runTicks(a, T0 + 1000, T0 + 20000) == A::NONE);
    CHECK(a.onRequest(0, T0 + 1100) == A::IGNORE_UNIT_WINS);
    CHECK(a.currentSpeed() == 1);
  }

  TEST("unit-side change with nothing pending: echo and stale echo are dropped");
  {
    A a = settled(1);
    CHECK(a.onUnitSpeed(2, T0) == A::CHANGED_AT_UNIT);       // ComfoSense 1 -> 2
    CHECK(a.onUnitSpeed(3, T0 + 400) == A::CHANGED_AT_UNIT); // ComfoSense 2 -> 3
    CHECK(a.onRequest(2, T0 + 500) == A::IGNORE_UNIT_WINS);  // HA's late echo of 2
    CHECK(a.onRequest(3, T0 + 700) == A::IGNORE_UNIT_WINS);  // HA's echo of 3
    CHECK(a.currentSpeed() == 3);
    // Window is measured from the LAST unit-side change
    CHECK(a.onRequest(2, T0 + 400 + A::UNIT_WINS_WINDOW_MS - 1) == A::IGNORE_UNIT_WINS);
    CHECK(a.onRequest(2, T0 + 400 + A::UNIT_WINS_WINDOW_MS) == A::SEND);
  }

  TEST("repeated identical frames from the unit are not changes");
  {
    A a = settled(2);
    CHECK(a.onUnitSpeed(2, T0) == A::NO_CHANGE);  // e.g. 10-minute poll reply
    CHECK(a.onRequest(1, T0 + 10) == A::SEND);
  }

  TEST("echo of our own command is dropped; other speeds are not");
  {
    A a = settled(1);
    a.onCommandSent(2, T0);
    CHECK(a.onUnitSpeed(2, T0 + 150) == A::CONFIRMED);
    CHECK(a.onRequest(2, T0 + 400) == A::IGNORE_ECHO);
    CHECK(a.onRequest(3, T0 + 400) == A::SEND);
    CHECK(a.onRequest(2, T0 + A::ECHO_WINDOW_MS) == A::SEND);  // window over: genuine request
  }

  TEST("rapid 1->2->1 over MQTT: every command is sent");
  {
    A a = settled(1);
    CHECK(a.onRequest(2, T0) == A::SEND);
    a.onCommandSent(2, T0);
    CHECK(a.onUnitSpeed(2, T0 + 150) == A::CONFIRMED);
    CHECK(a.onRequest(1, T0 + 500) == A::SEND);
    a.onCommandSent(1, T0 + 500);
    CHECK(a.onUnitSpeed(1, T0 + 650) == A::CONFIRMED);
    CHECK(a.onRequest(2, T0 + 900) == A::SEND);
  }

  TEST("new request replaces a pending one and restarts the re-send budget");
  {
    A a = settled(1);
    a.onCommandSent(0, T0);
    CHECK(runTicks(a, T0, T0 + 1500) == A::POLL);
    CHECK(a.onUnitSpeed(1, T0 + 1600) == A::NO_CHANGE);
    a.onCommandSent(3, T0 + 2000);  // user picks 3 before the deadline
    CHECK(a.target() == 3);
    CHECK(a.resends() == 0);
    // Reaching 3 confirms; the earlier evidence for "still 1" was discarded
    CHECK(runTicks(a, T0 + 2000, T0 + 3400) == A::NONE);
    CHECK(a.onUnitSpeed(3, T0 + 3450) == A::CONFIRMED);
  }

  TEST("mode command (auto) after a speed command: the speed is never re-sent");
  {
    A a = settled(1);
    a.onCommandSent(2, T0);          // "+" pressed, command lost
    a.cancelVerification();          // then "auto" sent
    CHECK(!a.verificationPending());
    CHECK(a.onUnitSpeed(1, T0 + 1600) == A::NO_CHANGE);  // unit still at 1, now in auto
    CHECK(runTicks(a, T0, T0 + 20000) == A::NONE);
  }

  TEST("auto changes the speed: counts as a unit-side change, window opens");
  {
    A a = settled(3);
    a.cancelVerification();          // "auto" sent, nothing pending
    CHECK(a.onUnitSpeed(1, T0) == A::CHANGED_AT_UNIT);   // schedule speed
    CHECK(a.onRequest(1, T0 + 300) == A::IGNORE_UNIT_WINS);  // echo cannot re-enter manual
    CHECK(a.onRequest(2, T0 + 3500) == A::SEND);         // screen holds "+" for 3.5 s
  }

  TEST("unit never moves: two re-sends, then give up");
  {
    A a = settled(1);
    unsigned long t = T0;
    a.onCommandSent(0, t);
    for (int i = 0; i < A::MAX_RESENDS; i++) {
      CHECK(runTicks(a, t, t + 1500) == A::POLL);
      CHECK(a.onUnitSpeed(1, t + 1600) == A::NO_CHANGE);
      unsigned long at = 0;
      CHECK(runTicks(a, t + 1601, t + 3000, &at) == A::RESEND);
      a.onCommandSent(a.target(), at, true);
      t = at;
    }
    CHECK(a.resends() == A::MAX_RESENDS);
    CHECK(runTicks(a, t, t + 1500) == A::POLL);
    CHECK(a.onUnitSpeed(1, t + 1600) == A::NO_CHANGE);
    CHECK(runTicks(a, t + 1601, t + 3000) == A::GIVE_UP);
    CHECK(!a.verificationPending());
    CHECK(runTicks(a, t + 3001, t + 30000) == A::NONE);
    CHECK(a.currentSpeed() == 1);
  }

  TEST("command for the speed the unit is already at is confirmed by the poll");
  {
    A a = settled(2);
    CHECK(a.onRequest(2, T0) == A::SEND);  // no recent command: not an echo
    a.onCommandSent(2, T0);
    CHECK(runTicks(a, T0, T0 + 1500) == A::POLL);
    CHECK(a.onUnitSpeed(2, T0 + 1600) == A::CONFIRMED);
    CHECK(runTicks(a, T0 + 1600, T0 + 20000) == A::NONE);
  }

  TEST("command sent before the unit's speed is known");
  {
    A a;
    a.onCommandSent(0, 500);
    CHECK(a.onUnitSpeed(2, 600) == A::FIRST_VALUE);   // becomes the baseline
    CHECK(runTicks(a, 500, 2000) == A::POLL);
    CHECK(a.onUnitSpeed(2, 2100) == A::NO_CHANGE);     // still at baseline after poll
    CHECK(runTicks(a, 2101, 3500) == A::RESEND);
  }

  TEST("millis() wrap-around");
  {
    A a = settled(1);
    const unsigned long near_wrap = 0xFFFFFFFFUL - 500;
    a.onCommandSent(0, near_wrap);
    CHECK(a.tick(near_wrap + 1000) == A::NONE);
    CHECK(a.tick(near_wrap + 1500) == A::POLL);  // wrapped past zero
    CHECK(a.onUnitSpeed(2, near_wrap + 1700) == A::CHANGED_AT_UNIT_ABANDONED);
    CHECK(a.onRequest(0, near_wrap + 1800) == A::IGNORE_UNIT_WINS);
    CHECK(a.onRequest(0, near_wrap + 1700 + A::UNIT_WINS_WINDOW_MS) == A::SEND);
  }

  printf("\n%d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
