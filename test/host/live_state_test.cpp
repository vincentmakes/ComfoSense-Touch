// Host-side test for the web app's state (src/comfoair/live_state.h): the
// main-screen values with "ever reported", whether the unit is heard, and the
// unit's errors as they were handed over.
//
// Build and run from the repository root (no PlatformIO needed):
//   g++ -std=c++11 -Wall -Wextra -o /tmp/live_state_test test/host/live_state_test.cpp && /tmp/live_state_test

#include <cstdio>
#include <cstring>
#include "../../src/comfoair/live_state.h"

using namespace comfoair;

static int failures = 0;
static int checks = 0;

#define CHECK(cond) do { \
    checks++; \
    if (!(cond)) { failures++; printf("  FAIL line %d: %s\n", __LINE__, #cond); } \
  } while (0)

#define TEST(name) printf("%s\n", name)

static bool near(float a, float b) { return a - b < 0.001f && b - a < 0.001f; }

static bool nothingSeen(const LiveState& s) {
  return !s.hasInTemp() && !s.hasInHum() && !s.hasOutTemp() && !s.hasOutHum() && !s.hasFilterDays();
}

static ErrorSet setOf(uint8_t a, uint8_t b = 0) {
  ErrorSet s;
  s.add(a);
  s.add(b);
  return s;
}

int main() {
  TEST("nothing reported: nothing seen, no error");
  {
    LiveState s;
    CHECK(nothingSeen(s));
    CHECK(!s.anyError(0));
  }

  TEST("every kept name sets its own value only");
  {
    LiveState s;
    s.onValue("extract_air_temp", "21.5", 1);
    CHECK(s.hasInTemp() && near(s.inTemp(), 21.5f));
    CHECK(!s.hasOutTemp() && !s.hasInHum() && !s.hasOutHum() && !s.hasFilterDays());
    s.onValue("outdoor_air_temp", "-9.5", 1);
    CHECK(s.hasOutTemp() && near(s.outTemp(), -9.5f));
    CHECK(!s.hasInHum() && !s.hasOutHum() && !s.hasFilterDays());
    s.onValue("extract_air_humidity", "45", 1);
    CHECK(s.hasInHum() && near(s.inHum(), 45.0f));
    CHECK(!s.hasOutHum() && !s.hasFilterDays());
    s.onValue("outdoor_air_humidity", "62", 1);
    CHECK(s.hasOutHum() && near(s.outHum(), 62.0f));
    CHECK(!s.hasFilterDays());
    s.onValue("remaining_days_filter_replacement", "87", 1);
    CHECK(s.hasFilterDays() && s.filterDays() == 87);
    CHECK(near(s.inTemp(), 21.5f) && near(s.outTemp(), -9.5f));
    s.onValue("extract_air_temp", "22.0", 2);   // the newest counts
    CHECK(near(s.inTemp(), 22.0f));
    CHECK(!s.anyError(2));
  }

  TEST("0 is a reported value");
  {
    LiveState s;
    s.onValue("outdoor_air_temp", "0.0", 1);
    s.onValue("remaining_days_filter_replacement", "0", 1);
    CHECK(s.hasOutTemp() && near(s.outTemp(), 0.0f));
    CHECK(s.hasFilterDays() && s.filterDays() == 0);
  }

  TEST("other names, NULL: ignored");
  {
    LiveState s;
    s.onValue("exhaust_air_temp", "5.5", 1);
    s.onValue("supply_fan_duty", "42", 1);
    s.onValue("extract_air_tem", "5.5", 1);
    s.onValue("extract_air_temp_", "5.5", 1);
    s.onValue("error_unknown", "ACTIVE", 1);
    s.onValue("", "ACTIVE", 1);
    s.onValue(NULL, "5.5", 1);
    s.onValue("extract_air_temp", NULL, 1);
    s.onValue("alarm_flag", "1", 1);
    CHECK(nothingSeen(s));
    CHECK(!s.anyError(1));
  }

  TEST("not a number: not seen, and a known value stays");
  {
    static const char* const BAD[] = { "", "abc", "--", "nan", "inf", "-inf", "1e99" };
    static const char* const NAMES[] = { "extract_air_temp", "outdoor_air_temp",
                                         "extract_air_humidity", "outdoor_air_humidity" };
    LiveState s;
    for (size_t b = 0; b < sizeof(BAD) / sizeof(BAD[0]); b++) {
      for (size_t n = 0; n < 4; n++) s.onValue(NAMES[n], BAD[b], 1);
    }
    s.onValue("remaining_days_filter_replacement", "", 1);
    s.onValue("remaining_days_filter_replacement", "soon", 1);
    CHECK(nothingSeen(s));
    s.onValue("extract_air_temp", "21.5", 1);
    s.onValue("extract_air_temp", "abc", 1);
    CHECK(s.hasInTemp() && near(s.inTemp(), 21.5f));
    s.onValue("remaining_days_filter_replacement", "87", 1);
    s.onValue("remaining_days_filter_replacement", "x", 1);
    CHECK(s.hasFilterDays() && s.filterDays() == 87);
  }

  TEST("errors: known and a fault");
  {
    LiveState s;
    CHECK(!s.errorsKnown() && s.errors().empty() && s.shownFault() == 0);
    s.setErrors(ErrorSet(), true);          // answered: none
    CHECK(s.errorsKnown() && !s.anyError(1) && s.shownFault() == 0);
    s.setErrors(setOf(43, 27), true);
    CHECK(s.anyError(2) && s.shownFault() == 27);   // the lowest
    CHECK(s.errors() == setOf(27, 43));
    CHECK(s.anyError(0xFFFFFFFFu));         // no time limit here
    s.setErrors(setOf(43), true);
    CHECK(s.anyError(3) && s.shownFault() == 43);
    s.setErrors(ErrorSet(), true);
    CHECK(s.errorsKnown() && !s.anyError(4) && s.shownFault() == 0);
  }

  TEST("errors: a state is no fault");
  {
    LiveState s;
    s.setErrors(setOf(77), true);           // filter change now
    CHECK(s.errorsKnown() && !s.anyError(1) && s.shownFault() == 0);
    CHECK(s.errors() == setOf(77));
    s.setErrors(setOf(77, 78), true);
    CHECK(s.anyError(1) && s.shownFault() == 78);
  }

  TEST("errors: not known (any more), whatever the set says");
  {
    LiveState s;
    s.setErrors(setOf(27), false);
    CHECK(!s.errorsKnown() && !s.anyError(1) && s.shownFault() == 0 && s.errors().empty());
    s.setErrors(setOf(27), true);
    CHECK(s.anyError(1));
    s.setErrors(setOf(27), false);
    CHECK(!s.errorsKnown() && !s.anyError(1) && s.shownFault() == 0 && s.errors().empty());
  }

  TEST("errors: apart from the decoded values");
  {
    LiveState s;
    s.setErrors(setOf(27), true);
    CHECK(nothingSeen(s) && !s.unitHeard(1));
    s.onValue("alarm_flag", "0", 1);
    s.onValue("extract_air_temp", "21.5", 1);
    CHECK(s.anyError(1) && s.shownFault() == 27);
    s.setErrors(ErrorSet(), false);
    CHECK(s.hasInTemp() && near(s.inTemp(), 21.5f));
  }

  TEST("unitHeard(): 15 minutes from the last decoded value of any name");
  {
    const uint32_t SILENT = 15u * 60u * 1000u;
    CHECK(LiveState::UNIT_SILENT_MS == SILENT);
    LiveState s;
    CHECK(!s.unitHeard(0));                 // never
    CHECK(!s.unitHeard(SILENT * 3));
    s.onValue(NULL, "1", 5);                // nothing decoded
    s.onValue("fan_speed", NULL, 5);
    CHECK(!s.unitHeard(5));
    s.onValue("extract_air_temp", "21.5", 1000);
    CHECK(s.unitHeard(1000));
    CHECK(s.unitHeard(1000 + SILENT));
    CHECK(!s.unitHeard(1000 + SILENT + 1));
    CHECK(s.hasInTemp());                   // the value itself is kept
    s.onValue("some_other_value", "x", 2000 + SILENT);   // a name it does not keep
    CHECK(s.unitHeard(2000 + SILENT));
    CHECK(s.unitHeard(2000 + 2 * SILENT));
    CHECK(!s.unitHeard(2001 + 2 * SILENT));

    LiveState z;                            // heard at time 0
    z.onValue("fan_speed", "2", 0);
    CHECK(z.unitHeard(0) && z.unitHeard(SILENT) && !z.unitHeard(SILENT + 1));

    LiveState r;                            // millis() rolls over
    uint32_t start = 0xFFFFFFFFu - 1000;
    r.onValue("fan_speed", "2", start);
    CHECK(r.unitHeard(5));
    CHECK(r.unitHeard((uint32_t)(start + SILENT)));
    CHECK(!r.unitHeard((uint32_t)(start + SILENT + 1)));
  }

  printf("\n%d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
