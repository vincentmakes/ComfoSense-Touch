// Host-side test for the derived figures on the performance screen.
//
// Build and run from the repository root (no PlatformIO needed):
//   g++ -std=c++11 -Wall -Wextra -o /tmp/fan_stats_test test/host/fan_stats_test.cpp && /tmp/fan_stats_test

#include <cstdio>
#include <cmath>
#include "../../src/comfoair/fan_stats.h"

using comfoair::FanStats;

static int failures = 0;
static int checks = 0;

#define CHECK(cond) do { \
    checks++; \
    if (!(cond)) { failures++; printf("  FAIL line %d: %s\n", __LINE__, #cond); } \
  } while (0)

#define TEST(name) printf("%s\n", name)

static bool near(float a, float b, float tol = 0.001f) {
  return std::fabs(a - b) <= tol;
}

int main() {
  const float UNTOUCHED = -12345.0f;

  TEST("specific power: watts over mean flow");
  {
    float v = UNTOUCHED;
    CHECK(FanStats::specificPower(38.0f, 204.0f, 198.0f, &v));
    CHECK(near(v, 38.0f / 201.0f));
    CHECK(FanStats::specificPower(0.0f, 100.0f, 100.0f, &v));
    CHECK(near(v, 0.0f));
  }

  TEST("specific power: zero and low flow are invalid");
  {
    float v = UNTOUCHED;
    CHECK(!FanStats::specificPower(10.0f, 0.0f, 0.0f, &v));
    CHECK(!FanStats::specificPower(10.0f, 9.0f, 10.0f, &v));   // mean 9.5
    CHECK(near(v, UNTOUCHED));
    CHECK(FanStats::specificPower(10.0f, 10.0f, 10.0f, &v));   // mean exactly at the limit
    CHECK(near(v, 1.0f));
    CHECK(FanStats::specificPower(10.0f, 0.0f, 20.0f, &v));    // one fan stopped, mean 10
    CHECK(near(v, 1.0f));
  }

  TEST("specific power: negative power or NaN is invalid");
  {
    float v = UNTOUCHED;
    CHECK(!FanStats::specificPower(-1.0f, 100.0f, 100.0f, &v));
    CHECK(!FanStats::specificPower(NAN, 100.0f, 100.0f, &v));
    CHECK(!FanStats::specificPower(10.0f, NAN, 100.0f, &v));
    CHECK(near(v, UNTOUCHED));
  }

  TEST("flow balance: positive, negative, zero");
  {
    float v = UNTOUCHED;
    CHECK(FanStats::flowBalance(204.0f, 198.0f, &v));
    CHECK(near(v, 6.0f / 198.0f * 100.0f));
    CHECK(FanStats::flowBalance(180.0f, 200.0f, &v));
    CHECK(near(v, -10.0f));
    CHECK(FanStats::flowBalance(150.0f, 150.0f, &v));
    CHECK(near(v, 0.0f));
  }

  TEST("flow balance: zero and low flow are invalid");
  {
    float v = UNTOUCHED;
    CHECK(!FanStats::flowBalance(0.0f, 0.0f, &v));
    CHECK(!FanStats::flowBalance(100.0f, 0.0f, &v));    // no division by zero
    CHECK(!FanStats::flowBalance(9.9f, 100.0f, &v));
    CHECK(!FanStats::flowBalance(100.0f, 9.9f, &v));
    CHECK(!FanStats::flowBalance(NAN, 100.0f, &v));
    CHECK(near(v, UNTOUCHED));
    CHECK(FanStats::flowBalance(10.0f, 10.0f, &v));
    CHECK(near(v, 0.0f));
  }

  TEST("heat recovery: winter and summer");
  {
    float v = UNTOUCHED;
    // Outdoor 0, extract 21, supply 18.3: 87 %
    CHECK(FanStats::heatRecovery(18.3f, 21.0f, 0.0f, &v));
    CHECK(near(v, 18.3f / 21.0f * 100.0f));
    // Outdoor 30, extract 24, supply 25.2 (cooling recovery): 80 %
    CHECK(FanStats::heatRecovery(25.2f, 24.0f, 30.0f, &v));
    CHECK(near(v, 80.0f, 0.01f));
    // Negative outdoor temperature
    CHECK(FanStats::heatRecovery(17.0f, 21.0f, -9.0f, &v));
    CHECK(near(v, 26.0f / 30.0f * 100.0f));
  }

  TEST("heat recovery: equal or close temperatures are invalid");
  {
    float v = UNTOUCHED;
    CHECK(!FanStats::heatRecovery(20.0f, 20.0f, 20.0f, &v));   // no division by zero
    CHECK(!FanStats::heatRecovery(20.0f, 21.0f, 18.1f, &v));   // 2.9 degrees apart
    CHECK(!FanStats::heatRecovery(20.0f, 18.1f, 21.0f, &v));
    CHECK(!FanStats::heatRecovery(NAN, 21.0f, 0.0f, &v));
    CHECK(!FanStats::heatRecovery(20.0f, NAN, 0.0f, &v));
    CHECK(near(v, UNTOUCHED));
    CHECK(FanStats::heatRecovery(19.5f, 21.0f, 18.0f, &v));    // exactly 3 degrees apart
    CHECK(near(v, 50.0f));
  }

  TEST("heat recovery: clamped to 0-100");
  {
    float v = UNTOUCHED;
    CHECK(FanStats::heatRecovery(23.0f, 21.0f, 0.0f, &v));     // post heater on: above extract
    CHECK(near(v, 100.0f));
    CHECK(FanStats::heatRecovery(-2.0f, 21.0f, 0.0f, &v));     // below outdoor
    CHECK(near(v, 0.0f));
    CHECK(FanStats::heatRecovery(32.0f, 24.0f, 30.0f, &v));    // summer, supply above outdoor
    CHECK(near(v, 0.0f));
  }

  printf("\n%d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
