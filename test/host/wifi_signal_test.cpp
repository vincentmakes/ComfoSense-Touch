// Host-side test for the Wi-Fi icon level (signal strength with hysteresis).
//
// Build and run from the repository root (no PlatformIO needed):
//   g++ -std=c++11 -Wall -Wextra -o /tmp/wifi_signal_test test/host/wifi_signal_test.cpp && /tmp/wifi_signal_test

#include <cstdio>
#include "../../src/wifi/wifi_signal.h"

using namespace comfoair;

static int failures = 0;
static int checks = 0;

#define CHECK(cond) do { \
    checks++; \
    if (!(cond)) { failures++; printf("  FAIL line %d: %s\n", __LINE__, #cond); } \
  } while (0)

#define TEST(name) printf("%s\n", name)

// Feeds a sequence of RSSI readings, returns the last level
static int feed(const int* rssi, int n, int level) {
  for (int i = 0; i < n; i++) level = wifiSignalLevel(rssi[i], level);
  return level;
}

int main() {
  TEST("first reading: plain thresholds");
  {
    CHECK(wifiSignalLevel(-40, WIFI_LEVEL_NONE) == 3);
    CHECK(wifiSignalLevel(-60, WIFI_LEVEL_NONE) == 3);
    CHECK(wifiSignalLevel(-61, WIFI_LEVEL_NONE) == 2);
    CHECK(wifiSignalLevel(-70, WIFI_LEVEL_NONE) == 2);
    CHECK(wifiSignalLevel(-71, WIFI_LEVEL_NONE) == 1);
    CHECK(wifiSignalLevel(-80, WIFI_LEVEL_NONE) == 1);
    CHECK(wifiSignalLevel(-81, WIFI_LEVEL_NONE) == 0);
    CHECK(wifiSignalLevel(-100, WIFI_LEVEL_NONE) == 0);
  }

  TEST("going down: only more than 3 dB below the threshold");
  {
    CHECK(wifiSignalLevel(-61, 3) == 3);
    CHECK(wifiSignalLevel(-63, 3) == 3);
    CHECK(wifiSignalLevel(-64, 3) == 2);
    CHECK(wifiSignalLevel(-73, 2) == 2);
    CHECK(wifiSignalLevel(-74, 2) == 1);
    CHECK(wifiSignalLevel(-83, 1) == 1);
    CHECK(wifiSignalLevel(-84, 1) == 0);
  }

  TEST("going up: at the threshold");
  {
    CHECK(wifiSignalLevel(-81, 0) == 0);
    CHECK(wifiSignalLevel(-80, 0) == 1);
    CHECK(wifiSignalLevel(-71, 1) == 1);
    CHECK(wifiSignalLevel(-70, 1) == 2);
    CHECK(wifiSignalLevel(-61, 2) == 2);
    CHECK(wifiSignalLevel(-60, 2) == 3);
  }

  TEST("no flicker around a boundary");
  {
    const int around_60[] = { -59, -61, -60, -62, -61, -63, -60, -62 };
    CHECK(feed(around_60, 8, 3) == 3);
    const int below[] = { -61, -62, -61, -62, -60 };
    CHECK(feed(below, 4, 2) == 2);        // never reached -60
    CHECK(feed(below, 5, 2) == 3);        // reached it
  }

  TEST("jumps over several levels");
  {
    CHECK(wifiSignalLevel(-90, 3) == 0);
    CHECK(wifiSignalLevel(-75, 3) == 1);  // -75 < -73: below level 2 too
    CHECK(wifiSignalLevel(-45, 0) == 3);
    CHECK(wifiSignalLevel(-65, 0) == 2);
  }

  TEST("not connected");
  {
    CHECK(wifiIconLevel(false, -40, 3) == WIFI_LEVEL_NONE);
    CHECK(wifiIconLevel(false, -100, WIFI_LEVEL_NONE) == WIFI_LEVEL_NONE);
    // reconnect: plain thresholds again, no memory of the old level
    CHECK(wifiIconLevel(true, -62, WIFI_LEVEL_NONE) == 2);
    CHECK(wifiIconLevel(true, -62, 3) == 3);
    CHECK(wifiIconLevel(true, -50, 2) == 3);
  }

  TEST("out-of-range previous level is treated as none");
  {
    CHECK(wifiSignalLevel(-62, 7) == 2);
    CHECK(wifiSignalLevel(-62, -5) == 2);
  }

  printf("\n%d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
