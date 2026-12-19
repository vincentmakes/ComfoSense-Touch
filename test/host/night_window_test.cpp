// Host-side test for the night mode window and the time steppers.
// All times are minutes of the day (0-1439).
//
// Build and run from the repository root (no PlatformIO needed):
//   g++ -std=c++11 -Wall -Wextra -o /tmp/night_window_test test/host/night_window_test.cpp && /tmp/night_window_test

#include <cstdint>
#include <cstdio>
#include "../../src/screen/night_window.h"

static int failures = 0;
static int checks = 0;

#define CHECK(cond) do { \
    checks++; \
    if (!(cond)) { failures++; printf("  FAIL line %d: %s\n", __LINE__, #cond); } \
  } while (0)

#define TEST(name) printf("%s\n", name)

// Minutes of the day from hours and minutes
static int hm(int h, int m) { return h * 60 + m; }

// Literal copy of the expression in ScreenManager::isInNightTimeWindow()
// before 1.8.0 (uint8_t hours, as there)
static bool old_window(uint8_t current_hour, uint8_t ntm_start_hour, uint8_t ntm_end_hour) {
  if (ntm_start_hour <= ntm_end_hour) {
    return (current_hour >= ntm_start_hour && current_hour < ntm_end_hour);
  } else {
    return (current_hour >= ntm_start_hour || current_hour < ntm_end_hour);
  }
}

int main() {
  TEST("whole-hour windows: same result as the old hour expression for every minute");
  {
    int mismatches = 0;
    for (int s = 0; s < 24; s++) {
      for (int e = 0; e < 24; e++) {
        for (int m = 0; m < 1440; m++) {
          bool now = night_in_window(m, s * 60, e * 60) != 0;
          if (now != old_window((uint8_t)(m / 60), (uint8_t)s, (uint8_t)e)) mismatches++;
        }
      }
    }
    CHECK(mismatches == 0);
    printf("  24 x 24 x 1440 = %d combinations, %d mismatches\n", 24 * 24 * 1440, mismatches);
  }

  TEST("22:00 -> 06:00 crosses midnight");
  {
    CHECK(!night_in_window(hm(21, 59), hm(22, 0), hm(6, 0)));
    CHECK(night_in_window(hm(22, 0), hm(22, 0), hm(6, 0)));
    CHECK(night_in_window(hm(23, 59), hm(22, 0), hm(6, 0)));
    CHECK(night_in_window(hm(0, 0), hm(22, 0), hm(6, 0)));
    CHECK(night_in_window(hm(5, 59), hm(22, 0), hm(6, 0)));
    CHECK(!night_in_window(hm(6, 0), hm(22, 0), hm(6, 0)));
    CHECK(!night_in_window(hm(12, 0), hm(22, 0), hm(6, 0)));
  }

  TEST("22:30 -> 06:30: the edges are at the half hour");
  {
    CHECK(!night_in_window(hm(22, 0), hm(22, 30), hm(6, 30)));
    CHECK(!night_in_window(hm(22, 29), hm(22, 30), hm(6, 30)));
    CHECK(night_in_window(hm(22, 30), hm(22, 30), hm(6, 30)));
    CHECK(night_in_window(hm(0, 0), hm(22, 30), hm(6, 30)));
    CHECK(night_in_window(hm(6, 0), hm(22, 30), hm(6, 30)));
    CHECK(night_in_window(hm(6, 29), hm(22, 30), hm(6, 30)));
    CHECK(!night_in_window(hm(6, 30), hm(22, 30), hm(6, 30)));
    CHECK(!night_in_window(hm(12, 0), hm(22, 30), hm(6, 30)));
  }

  TEST("01:30 -> 05:00 within one day");
  {
    CHECK(!night_in_window(hm(1, 0), hm(1, 30), hm(5, 0)));
    CHECK(!night_in_window(hm(1, 29), hm(1, 30), hm(5, 0)));
    CHECK(night_in_window(hm(1, 30), hm(1, 30), hm(5, 0)));
    CHECK(night_in_window(hm(4, 59), hm(1, 30), hm(5, 0)));
    CHECK(!night_in_window(hm(5, 0), hm(1, 30), hm(5, 0)));
    CHECK(!night_in_window(hm(23, 0), hm(1, 30), hm(5, 0)));
  }

  TEST("start == end is an empty window");
  {
    int inside = 0;
    for (int m = 0; m < 1440; m++) {
      if (night_in_window(m, 0, 0)) inside++;
      if (night_in_window(m, hm(22, 30), hm(22, 30))) inside++;
    }
    CHECK(inside == 0);
  }

  TEST("00:00 -> 23:30 and 23:30 -> 00:00");
  {
    CHECK(night_in_window(hm(0, 0), 0, hm(23, 30)));
    CHECK(night_in_window(hm(23, 29), 0, hm(23, 30)));
    CHECK(!night_in_window(hm(23, 30), 0, hm(23, 30)));
    CHECK(night_in_window(hm(23, 30), hm(23, 30), 0));
    CHECK(night_in_window(hm(23, 59), hm(23, 30), 0));
    CHECK(!night_in_window(hm(0, 0), hm(23, 30), 0));
    CHECK(!night_in_window(hm(12, 0), hm(23, 30), 0));
  }

  TEST("stepTime: 30 minutes up and down");
  {
    CHECK(night_step_time(hm(22, 0), 1, hm(6, 0)) == hm(22, 30));
    CHECK(night_step_time(hm(22, 30), 1, hm(6, 0)) == hm(23, 0));
    CHECK(night_step_time(hm(22, 0), -1, hm(6, 0)) == hm(21, 30));
    CHECK(night_step_time(hm(21, 30), -1, hm(6, 0)) == hm(21, 0));
    CHECK(night_step_time(hm(6, 0), 1, hm(22, 0)) == hm(6, 30));
    CHECK(night_step_time(hm(6, 30), -1, hm(22, 0)) == hm(6, 0));
  }

  TEST("stepTime: wraps both ways");
  {
    CHECK(night_step_time(hm(23, 30), 1, hm(6, 0)) == 0);
    CHECK(night_step_time(0, -1, hm(6, 0)) == hm(23, 30));
    CHECK(night_step_time(0, 1, hm(6, 0)) == hm(0, 30));
    CHECK(night_step_time(hm(23, 30), -1, hm(6, 0)) == hm(23, 0));
  }

  TEST("stepTime: skips the other end of the window");
  {
    CHECK(night_step_time(hm(5, 30), 1, hm(6, 0)) == hm(6, 30));    // in the middle, up
    CHECK(night_step_time(hm(6, 30), -1, hm(6, 0)) == hm(5, 30));   // in the middle, down
    CHECK(night_step_time(hm(23, 0), 1, hm(23, 30)) == 0);          // skip 23:30, then wrap
    CHECK(night_step_time(hm(23, 30), 1, 0) == hm(0, 30));          // wrap onto 00:00, skipped
    CHECK(night_step_time(hm(0, 30), -1, 0) == hm(23, 30));         // skip 00:00, then wrap
    CHECK(night_step_time(0, -1, hm(23, 30)) == hm(23, 0));         // wrap onto 23:30, skipped
  }

  TEST("stepTime: never yields the other value, always a 30-minute time 0-1439");
  {
    int bad = 0;
    for (int v = 0; v < 1440; v += NIGHT_STEP_MINUTES) {
      for (int o = 0; o < 1440; o += NIGHT_STEP_MINUTES) {
        if (v == o) continue;
        for (int d = -1; d <= 1; d += 2) {
          int n = night_step_time(v, d, o);
          if (n == o || n < 0 || n > 1439 || n == v || n % NIGHT_STEP_MINUTES != 0) bad++;
        }
      }
    }
    CHECK(bad == 0);
  }

  TEST("48 steps up visit every half hour except the other end, back to the start");
  {
    int v = hm(22, 0);
    int seen[48] = { 0 };
    for (int i = 0; i < 47; i++) { v = night_step_time(v, 1, hm(6, 0)); seen[v / 30]++; }
    CHECK(v == hm(22, 0));
    int wrong = 0;
    for (int i = 0; i < 48; i++) if (seen[i] != (i == hm(6, 0) / 30 ? 0 : 1)) wrong++;
    CHECK(wrong == 0);
  }

  TEST("stored window validation");
  {
    CHECK(night_window_valid(hm(22, 0), hm(6, 0)));
    CHECK(night_window_valid(hm(22, 30), hm(6, 30)));
    CHECK(night_window_valid(0, hm(23, 30)));
    CHECK(!night_window_valid(hm(6, 0), hm(6, 0)));       // equal
    CHECK(!night_window_valid(hm(6, 30), hm(6, 30)));     // equal
    CHECK(!night_window_valid(1440, hm(6, 0)));           // out of range
    CHECK(!night_window_valid(hm(22, 0), 1440));
    CHECK(!night_window_valid(hm(22, 0), 65535));
    CHECK(!night_window_valid(-30, hm(6, 0)));
    CHECK(!night_window_valid(hm(22, 15), hm(6, 0)));     // not a multiple of 30
    CHECK(!night_window_valid(hm(22, 0), hm(6, 1)));
    CHECK(!night_window_valid(22, 6));                    // hours read as minutes
  }

  printf("\n%d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
