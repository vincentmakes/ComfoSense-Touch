// Host-side test for the web app's state (src/comfoair/live_state.h): the
// main-screen values with "ever reported", whether the unit is heard, and the unit's errors with the
// rule of ErrorDataManager.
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

static const uint32_t HOUR = LiveState::ERROR_TIMEOUT_MS;

static bool near(float a, float b) { return a - b < 0.001f && b - a < 0.001f; }

static bool nothingSeen(const LiveState& s) {
  return !s.hasInTemp() && !s.hasInHum() && !s.hasOutTemp() && !s.hasOutHum() && !s.hasFilterDays();
}

// The error names as ComfoAir::loop() routes them, written out here on
// purpose, with the "active" and "not active" texts of message.cpp
static const struct { const char* name; const char* on; const char* off; } ERRORS[] = {
  { "error_overheating",       "ACTIVE",  "clear" },
  { "error_temp_sensor_p_oda", "ACTIVE",  "clear" },
  { "error_preheat_location",  "ACTIVE",  "clear" },
  { "error_ext_pressure_eha",  "ACTIVE",  "clear" },
  { "error_ext_pressure_sup",  "ACTIVE",  "clear" },
  { "error_tempcontrol_p_oda", "ACTIVE",  "clear" },
  { "error_tempcontrol_sup",   "ACTIVE",  "clear" },
  { "alarm_filter",            "REPLACE", "ok" },
  { "warning_system",          "WARNING", "ok" },
};
static const int ERRORS_N = sizeof(ERRORS) / sizeof(ERRORS[0]);

int main() {
  TEST("nothing reported: nothing seen, no error");
  {
    LiveState s;
    CHECK(nothingSeen(s));
    CHECK(!s.anyError(0));
    CHECK(!s.anyError(5 * HOUR));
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
    s.onValue("error_overheating", NULL, 1);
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

  TEST("errors: each name alone, on and off");
  {
    CHECK(ERRORS_N == LiveState::ERROR_COUNT);
    for (int i = 0; i < ERRORS_N; i++) {
      LiveState s;
      s.onValue(ERRORS[i].name, ERRORS[i].off, 1);
      CHECK(!s.anyError(1));
      s.onValue(ERRORS[i].name, ERRORS[i].on, 2);
      CHECK(s.anyError(2));
      s.onValue(ERRORS[i].name, ERRORS[i].off, 3);
      CHECK(!s.anyError(3));
      CHECK(nothingSeen(s));
    }
  }

  TEST("errors: the active texts, for every name (routing block of ComfoAir::loop())");
  {
    static const struct { const char* v; bool on; } VALUES[] = {
      { "ACTIVE", true }, { "REPLACE", true }, { "WARNING", true },
      { "active", false }, { "clear", false }, { "ok", false }, { "1", false }, { "", false },
    };
    for (size_t i = 0; i < sizeof(VALUES) / sizeof(VALUES[0]); i++) {
      LiveState s;
      s.onValue("alarm_filter", VALUES[i].v, 1);
      CHECK(s.anyError(1) == VALUES[i].on);
    }
  }

  TEST("errors: one cleared, the other still active");
  {
    LiveState s;
    s.onValue("error_overheating", "ACTIVE", 1);
    s.onValue("alarm_filter", "REPLACE", 1);
    s.onValue("error_overheating", "clear", 2);
    CHECK(s.anyError(2));
    s.onValue("alarm_filter", "ok", 3);
    CHECK(!s.anyError(3));
  }

  TEST("errors: forgotten more than an hour after the last change");
  {
    LiveState s;
    s.onValue("error_overheating", "ACTIVE", 1000);
    CHECK(s.anyError(1000 + HOUR));
    CHECK(!s.anyError(1000 + HOUR + 1));
    CHECK(!s.anyError(1000));   // forgotten for good, not hidden

    // a change of any error restarts the time for all
    LiveState t;
    t.onValue("error_overheating", "ACTIVE", 1000);
    t.onValue("warning_system", "WARNING", 1000 + HOUR / 2);
    t.onValue("warning_system", "ok", 1000 + HOUR);
    CHECK(t.anyError(1000 + 2 * HOUR));
    CHECK(!t.anyError(1001 + 2 * HOUR));

    // the same report again does not, as in ErrorDataManager; the first one
    // after the hour makes it active again
    LiveState u;
    u.onValue("error_overheating", "ACTIVE", 1000);
    u.onValue("error_overheating", "ACTIVE", 1000 + HOUR / 2);
    CHECK(!u.anyError(1001 + HOUR));
    u.onValue("error_overheating", "ACTIVE", 2000 + HOUR);
    CHECK(u.anyError(2000 + HOUR));
    CHECK(u.anyError(2000 + 2 * HOUR));

    // without a question in between: the report itself finds the hour over
    LiveState v;
    v.onValue("error_overheating", "ACTIVE", 1000);
    v.onValue("error_overheating", "ACTIVE", 2000 + HOUR);
    CHECK(v.anyError(2000 + 2 * HOUR));
    // any other value lets the time run too
    LiveState w;
    w.onValue("error_overheating", "ACTIVE", 1000);
    w.onValue("fan_speed", "2", 1001 + HOUR);
    CHECK(!w.anyError(1000));

    // the other values are not forgotten
    LiveState x;
    x.onValue("extract_air_temp", "21.5", 1);
    x.onValue("error_overheating", "ACTIVE", 1);
    CHECK(!x.anyError(2 * HOUR) && x.hasInTemp());
  }

  TEST("errors: millis() rolls over");
  {
    LiveState s;
    uint32_t start = 0xFFFFFFFFu - 1000;
    s.onValue("error_overheating", "ACTIVE", start);
    CHECK(s.anyError(5));
    CHECK(s.anyError((uint32_t)(start + HOUR)));
    CHECK(!s.anyError((uint32_t)(start + HOUR + 1)));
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
