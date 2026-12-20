// Host-side test for the bridge's state cache (last decoded value of the
// main-screen values re-published every 60 s and of the 12 performance
// values published on request).
//
// Build and run from the repository root (no PlatformIO needed):
//   g++ -std=c++11 -Wall -Wextra -o /tmp/state_cache_test test/host/state_cache_test.cpp && /tmp/state_cache_test

#include <cstdio>
#include <cstring>
#include "../../src/comfoair/state_cache.h"

using namespace comfoair;

static int failures = 0;
static int checks = 0;

#define CHECK(cond) do { \
    checks++; \
    if (!(cond)) { failures++; printf("  FAIL line %d: %s\n", __LINE__, #cond); } \
  } while (0)

#define TEST(name) printf("%s\n", name)

// The client's performance topics (main.cpp, fan_topics[]) and FanDataManager
static const char* const PERFORMANCE_NAMES[] = {
  "supply_fan_duty", "exhaust_fan_duty", "supply_fan_flow", "exhaust_fan_flow",
  "supply_fan_speed", "exhaust_fan_speed", "power_consumption_current", "bypass_state",
  "post_heater_temp_after", "ah_actual", "power_consumption_ytd", "ah_ytd",
};
// Retained by the bridge's normal publish path (comfoair.cpp)
static bool retainedByBridge(const char* name) {
  return strcmp(name, "bypass_state") == 0 || strcmp(name, "power_consumption_ytd") == 0 ||
         strcmp(name, "ah_ytd") == 0 || strcmp(name, "operating_mode") == 0 ||
         strcmp(name, "ventilation_mode") == 0 || strcmp(name, "temp_profile") == 0 ||
         strcmp(name, "remaining_days_filter_replacement") == 0;
}

static int countKind(StateCache::Kind kind) {
  int n = 0;
  for (int i = 0; i < StateCache::COUNT; i++) if (StateCache::entry(i).kind == kind) n++;
  return n;
}

int main() {
  TEST("the table: 4 main-screen values, the 12 performance topics, retain flags as the bridge");
  {
    CHECK(countKind(StateCache::MAIN) == 4);
    CHECK(countKind(StateCache::PERFORMANCE) == 12);
    for (size_t k = 0; k < sizeof(PERFORMANCE_NAMES) / sizeof(PERFORMANCE_NAMES[0]); k++) {
      int i = StateCache::indexOf(PERFORMANCE_NAMES[k]);
      CHECK(i >= 0);
      if (i >= 0) CHECK(StateCache::entry(i).kind == StateCache::PERFORMANCE);
    }
    const char* main_names[] = { "operating_mode", "ventilation_mode", "temp_profile",
                                 "remaining_days_filter_replacement" };
    for (int k = 0; k < 4; k++) {
      int i = StateCache::indexOf(main_names[k]);
      CHECK(i >= 0);
      if (i >= 0) CHECK(StateCache::entry(i).kind == StateCache::MAIN);
    }
    for (int i = 0; i < StateCache::COUNT; i++) {
      CHECK(StateCache::entry(i).retained == retainedByBridge(StateCache::entry(i).name));
      CHECK(StateCache::indexOf(StateCache::entry(i).name) == i);   // no name twice
    }
    // fan_speed is published from the arbiter, temperatures every few seconds: not kept
    CHECK(StateCache::indexOf("fan_speed") < 0);
    CHECK(StateCache::indexOf("extract_air_temp") < 0);
    CHECK(StateCache::indexOf("") < 0);
    CHECK(StateCache::indexOf(nullptr) < 0);
  }

  TEST("remember: nothing known at start, last value wins, other names ignored");
  {
    StateCache c;
    for (int i = 0; i < StateCache::COUNT; i++) {
      CHECK(!c.known(i));
      CHECK(strcmp(c.value(i), "") == 0);
    }
    int duty = StateCache::indexOf("supply_fan_duty");
    CHECK(c.remember("supply_fan_duty", "42"));
    CHECK(c.known(duty));
    CHECK(strcmp(c.value(duty), "42") == 0);
    CHECK(c.remember("supply_fan_duty", "43"));
    CHECK(strcmp(c.value(duty), "43") == 0);
    CHECK(!c.remember("fan_speed", "2"));
    CHECK(!c.remember("supply_fan_duty", nullptr));
    CHECK(strcmp(c.value(duty), "43") == 0);
    int known = 0;
    for (int i = 0; i < StateCache::COUNT; i++) if (c.known(i)) known++;
    CHECK(known == 1);

    int profile = StateCache::indexOf("temp_profile");
    CHECK(c.remember("temp_profile", "warm"));
    CHECK(strcmp(c.value(profile), "warm") == 0);
    CHECK(c.remember("operating_mode", "limited_manual"));
    CHECK(strcmp(c.value(StateCache::indexOf("operating_mode")), "limited_manual") == 0);

    // out of range
    CHECK(!c.known(-1) && !c.known(StateCache::COUNT));
    CHECK(strcmp(c.value(StateCache::COUNT), "") == 0);
  }

  TEST("a value longer than the slot is cut, never written past it");
  {
    StateCache c;
    char longer[64];
    memset(longer, 'x', sizeof(longer) - 1);
    longer[sizeof(longer) - 1] = '\0';
    CHECK(c.remember("ah_ytd", longer));
    int i = StateCache::indexOf("ah_ytd");
    CHECK(strlen(c.value(i)) == StateCache::VALUE_LEN - 1);
    CHECK(!c.known(StateCache::indexOf("power_consumption_ytd")));   // neighbour untouched
  }

  printf("\n%d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
