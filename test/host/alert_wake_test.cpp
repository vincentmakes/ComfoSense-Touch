// Host-side test for the rule "a new fault turns the screen on at night" in
// AlertWake.
//
// Build and run from the repository root (no PlatformIO needed):
//   g++ -std=c++11 -Wall -Wextra -o /tmp/alert_wake_test test/host/alert_wake_test.cpp && /tmp/alert_wake_test

#include <cstdio>
#include "../../src/screen/alert_wake.h"

typedef comfoair::AlertWake A;

static int failures = 0;
static int checks = 0;

#define CHECK(cond) do { \
    checks++; \
    if (!(cond)) { failures++; printf("  FAIL line %d: %s\n", __LINE__, #cond); } \
  } while (0)

#define TEST(name) printf("%s\n", name)

int main() {
  TEST("not holding: only a gained fault does something");
  {
    A a;
    CHECK(!a.holding());
    CHECK(!a.onTouch());
    CHECK(a.onFaults(false, false) == A::NONE);
    CHECK(a.onFaults(false, true) == A::NONE);
    CHECK(!a.holding());
    CHECK(a.onFaults(true, true) == A::WAKE);
    CHECK(a.holding());
  }

  TEST("holding: an unchanged fault keeps it, another new fault wakes again");
  {
    A a;
    a.onFaults(true, true);
    CHECK(a.onFaults(false, true) == A::NONE);
    CHECK(a.holding());
    CHECK(a.onFaults(true, true) == A::WAKE);
    CHECK(a.holding());
  }

  TEST("holding: the last fault goes, released once");
  {
    A a;
    a.onFaults(true, true);
    CHECK(a.onFaults(false, false) == A::RELEASE);
    CHECK(!a.holding());
    CHECK(a.onFaults(false, false) == A::NONE);
    CHECK(!a.onTouch());
  }

  TEST("touch ends the hold; the same fault starts no new one, a new fault does");
  {
    A a;
    a.onFaults(true, true);
    CHECK(a.onTouch());
    CHECK(!a.holding());
    CHECK(!a.onTouch());
    CHECK(a.onFaults(false, true) == A::NONE);
    CHECK(!a.holding());
    CHECK(a.onFaults(true, true) == A::WAKE);
    CHECK(a.holding());
  }

  TEST("touched, then the fault goes: nothing to release; it comes back: wake");
  {
    A a;
    a.onFaults(true, true);
    a.onTouch();
    CHECK(a.onFaults(false, false) == A::NONE);
    CHECK(a.onFaults(true, true) == A::WAKE);
  }

  TEST("gained without any fault cannot be: treated as no fault");
  {
    A a;
    CHECK(a.onFaults(true, false) == A::NONE);
    CHECK(!a.holding());
    a.onFaults(true, true);
    CHECK(a.onFaults(true, false) == A::RELEASE);
    CHECK(!a.holding());
  }

  printf("\n%d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
