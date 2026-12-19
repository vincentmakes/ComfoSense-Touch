// Host-side test for the night mode window and the hour steppers.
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
  TEST("same result as the old expression for every hour, start and end");
  {
    int mismatches = 0;
    for (int h = 0; h < 24; h++) {
      for (int s = 0; s < 24; s++) {
        for (int e = 0; e < 24; e++) {
          bool now = night_in_window(h, s, e) != 0;
          if (now != old_window((uint8_t)h, (uint8_t)s, (uint8_t)e)) mismatches++;
        }
      }
    }
    CHECK(mismatches == 0);
    printf("  24 x 24 x 24 = %d combinations, %d mismatches\n", 24 * 24 * 24, mismatches);
  }

  TEST("22 -> 6 crosses midnight");
  {
    CHECK(!night_in_window(21, 22, 6));
    CHECK(night_in_window(22, 22, 6));
    CHECK(night_in_window(23, 22, 6));
    CHECK(night_in_window(0, 22, 6));
    CHECK(night_in_window(5, 22, 6));
    CHECK(!night_in_window(6, 22, 6));
    CHECK(!night_in_window(12, 22, 6));
  }

  TEST("1 -> 5 within one day");
  {
    CHECK(!night_in_window(0, 1, 5));
    CHECK(night_in_window(1, 1, 5));
    CHECK(night_in_window(4, 1, 5));
    CHECK(!night_in_window(5, 1, 5));
    CHECK(!night_in_window(23, 1, 5));
  }

  TEST("start == end is an empty window");
  {
    for (int h = 0; h < 24; h++) {
      CHECK(!night_in_window(h, 0, 0));
      CHECK(!night_in_window(h, 22, 22));
    }
  }

  TEST("0 -> 23 and 23 -> 0");
  {
    CHECK(night_in_window(0, 0, 23));
    CHECK(night_in_window(22, 0, 23));
    CHECK(!night_in_window(23, 0, 23));
    CHECK(night_in_window(23, 23, 0));
    CHECK(!night_in_window(0, 23, 0));
    CHECK(!night_in_window(12, 23, 0));
  }

  TEST("stepHour: one hour up and down");
  {
    CHECK(night_step_hour(22, 1, 6) == 23);
    CHECK(night_step_hour(22, -1, 6) == 21);
    CHECK(night_step_hour(6, 1, 22) == 7);
    CHECK(night_step_hour(6, -1, 22) == 5);
  }

  TEST("stepHour: wraps both ways");
  {
    CHECK(night_step_hour(23, 1, 6) == 0);
    CHECK(night_step_hour(0, -1, 6) == 23);
    CHECK(night_step_hour(0, 1, 6) == 1);
    CHECK(night_step_hour(23, -1, 6) == 22);
  }

  TEST("stepHour: skips the other end of the window");
  {
    CHECK(night_step_hour(5, 1, 6) == 7);      // in the middle, up
    CHECK(night_step_hour(7, -1, 6) == 5);     // in the middle, down
    CHECK(night_step_hour(22, 1, 23) == 0);    // skip 23, then wrap
    CHECK(night_step_hour(23, 1, 0) == 1);     // wrap onto 0, skipped
    CHECK(night_step_hour(1, -1, 0) == 23);    // skip 0, then wrap
    CHECK(night_step_hour(0, -1, 23) == 22);   // wrap onto 23, skipped
  }

  TEST("stepHour: never yields the other value, always 0-23");
  {
    int bad = 0;
    for (int v = 0; v < 24; v++) {
      for (int o = 0; o < 24; o++) {
        if (v == o) continue;
        for (int d = -1; d <= 1; d += 2) {
          int n = night_step_hour(v, d, o);
          if (n == o || n < 0 || n > 23 || n == v) bad++;
        }
      }
    }
    CHECK(bad == 0);
  }

  TEST("24 steps up visit every hour except the other end, back to the start");
  {
    int v = 22;
    int seen[24] = { 0 };
    for (int i = 0; i < 23; i++) { v = night_step_hour(v, 1, 6); seen[v]++; }
    CHECK(v == 22);
    for (int h = 0; h < 24; h++) CHECK(seen[h] == (h == 6 ? 0 : 1));
  }

  TEST("stored window validation");
  {
    CHECK(night_window_valid(22, 6));
    CHECK(night_window_valid(0, 23));
    CHECK(!night_window_valid(6, 6));
    CHECK(!night_window_valid(24, 6));
    CHECK(!night_window_valid(22, 255));
    CHECK(!night_window_valid(-1, 6));
  }

  printf("\n%d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
