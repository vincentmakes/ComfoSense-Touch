// Host-side test for the clock source rules and the unit's clock format
// (time_source.h).
//
// Build and run from the repository root (no PlatformIO needed):
//   g++ -std=c++11 -Wall -Wextra -o /tmp/time_source_test test/host/time_source_test.cpp && /tmp/time_source_test

#include <cstdint>
#include <cstdio>
#include "../../src/time/time_source.h"

using namespace comfoair::timesrc;

static int failures = 0;
static int checks = 0;

#define CHECK(cond) do { \
    checks++; \
    if (!(cond)) { failures++; printf("  FAIL line %d: %s\n", __LINE__, #cond); } \
  } while (0)

#define TEST(name) printf("%s\n", name)

int main() {
  TEST("pick(): the four rules, every combination");
  {
    for (int i = 0; i < 16; i++) {
      bool wifi_on = i & 1, ntp = i & 2, bridge = i & 4, unit = i & 8;
      Source expected = (wifi_on && ntp) ? NET : (bridge && unit) ? UNIT : ntp ? NET : NONE;
      CHECK(pick(wifi_on, ntp, bridge, unit) == expected);
    }
    CHECK(pick(true, true, true, true) == NET);      // (1) the internet wins
    CHECK(pick(false, true, true, true) == UNIT);    // (2) Wi-Fi off: the unit
    CHECK(pick(true, false, true, true) == UNIT);    // (2) no sync yet
    CHECK(pick(false, true, false, false) == NET);   // (3) runs on from the last sync
    CHECK(pick(false, true, true, false) == NET);    // (3) unit not known
    CHECK(pick(true, false, false, true) == NONE);   // client: never the unit
    CHECK(pick(false, false, true, false) == NONE);  // (4)
  }

  TEST("unit clock: UTC, seconds since 2000-01-01, both ways in one place");
  {
    CHECK(UNIT_CLOCK_IS_UTC);
    CHECK(unitToUnix(0, 0) == 946684800);
    CHECK(unitToUnix(0, 3600) == 946684800);         // offset ignored for a UTC clock
    // 2026-12-21 12:00:00 UTC = 1797854400
    CHECK(unitToUnix(1797854400u - 946684800u, 7200) == 1797854400);
    CHECK(unixToUnit(1797854400, 7200) == 1797854400u - 946684800u);
    // what the firmware has always written: unix_utc - 946684800
    for (int64_t t = 946684800; t < 4000000000ll; t += 123456789) {
      CHECK(unixToUnit(t, -18000) == (uint32_t)(t - 946684800));
      CHECK(unitToUnix(unixToUnit(t, 3600), 3600) == t);
    }
    CHECK(unixToUnit(100, 0) == 0);                  // before 2000: clamped
  }

  TEST("unit clock: a reading before 2020-01-01 is not known");
  {
    CHECK(!unitReadingKnown(unitToUnix(0, 0)));                       // 2000-01-01
    CHECK(!unitReadingKnown(1577836799));                             // 2019-12-31 23:59:59
    CHECK(unitReadingKnown(1577836800));                              // 2020-01-01
    CHECK(unitReadingKnown(unitToUnix(1797854400u - 946684800u, 0)));
  }

  TEST("unitAskDue(): 10 s after start, every 30 s until answered, then hourly");
  {
    uint32_t start = 5000;
    CHECK(!unitAskDue(start + 9999, start, false, false));
    CHECK(unitAskDue(start + 10000, start, false, false));
    uint32_t ask = start + 10000;
    CHECK(!unitAskDue(ask + 29999, ask, true, false));
    CHECK(unitAskDue(ask + 30000, ask, true, false));
    CHECK(!unitAskDue(ask + 3599999, ask, true, true));
    CHECK(unitAskDue(ask + 3600000, ask, true, true));
    // across the wrap of millis()
    uint32_t late = 0xFFFFFFFFu - 1000;
    CHECK(!unitAskDue(late + 29000, late, true, false));
    CHECK(unitAskDue(late + 30000, late, true, false));
    CHECK(!unitAskDue(late + 3599999u, late, true, true));
    CHECK(unitAskDue(late + 3600000u, late, true, true));
  }

  TEST("utcOffset(): local minus UTC from the broken-down local time");
  {
    // 2026-12-21 12:00:00 UTC; CET 13:00, New York 07:00, same day
    CHECK(utcOffset(2026, 12, 21, 13, 0, 0, 1797854400) == 3600);
    CHECK(utcOffset(2026, 12, 21, 7, 0, 0, 1797854400) == -18000);
    CHECK(utcOffset(2026, 12, 21, 12, 0, 0, 1797854400) == 0);
    // across midnight and a year: 1970-01-01 00:00 UTC in UTC-8
    CHECK(utcOffset(1969, 12, 31, 16, 0, 0, 0) == -28800);
    CHECK(daysFromCivil(1970, 1, 1) == 0);
    CHECK(daysFromCivil(2000, 1, 1) * 86400 == 946684800);
    CHECK(daysFromCivil(2020, 1, 1) * 86400 == 1577836800);
    CHECK(daysFromCivil(2024, 3, 1) - daysFromCivil(2024, 2, 28) == 2);   // leap day
  }

  printf("\n%d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
