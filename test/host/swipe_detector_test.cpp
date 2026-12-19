// Host-side test for the swipe recognition used to change screen page.
//
// Build and run from the repository root (no PlatformIO needed):
//   g++ -std=c++11 -Wall -Wextra -o /tmp/swipe_test test/host/swipe_detector_test.cpp && /tmp/swipe_test

#include <cstdio>
#include "../../src/ui/swipe_detector.h"

using comfoair::SwipeDetector;
typedef SwipeDetector S;

static int failures = 0;
static int checks = 0;

#define CHECK(cond) do { \
    checks++; \
    if (!(cond)) { failures++; printf("  FAIL line %d: %s\n", __LINE__, #cond); } \
  } while (0)

#define TEST(name) printf("%s\n", name)

// Moves the finger in a straight line from (x0,y0) to (x1,y1) over
// [t0, t1], one sample every 5 ms, each sample read twice (as the firmware
// polls faster than the GT911 delivers). Returns the first swipe or slow drag
// reported, NONE if there was none; fails if more than one was reported.
static S::Result drag(S &s, int x0, int y0, int x1, int y1, unsigned long t0, unsigned long t1) {
  S::Result seen = S::NONE;
  unsigned long steps = (t1 - t0) / 5;
  if (steps == 0) steps = 1;
  for (unsigned long i = 0; i <= steps; i++) {
    int16_t x = (int16_t)(x0 + (long)(x1 - x0) * (long)i / (long)steps);
    int16_t y = (int16_t)(y0 + (long)(y1 - y0) * (long)i / (long)steps);
    unsigned long t = t0 + i * 5;
    for (int rep = 0; rep < 2; rep++) {
      S::Result r = s.update(true, x, y, t);
      if (r == S::SWIPE_LEFT || r == S::SWIPE_RIGHT || r == S::SLOW_DRAG) {
        CHECK(seen == S::NONE);
        seen = r;
      }
    }
  }
  return seen;
}

static S pressedAt(int x, int y, unsigned long t) {
  S s;
  CHECK(s.update(true, (int16_t)x, (int16_t)y, t) == S::PRESS_STARTED);
  return s;
}

int main() {
  TEST("press start is reported once, release ends the press");
  {
    S s;
    CHECK(!s.pressActive());
    CHECK(s.update(false, 10, 10, 0) == S::NONE);
    CHECK(s.update(true, 100, 200, 10) == S::PRESS_STARTED);
    CHECK(s.pressActive());
    CHECK(s.update(true, 100, 200, 15) == S::NONE);
    CHECK(s.update(false, 100, 200, 20) == S::NONE);
    CHECK(!s.pressActive());
    CHECK(s.update(true, 100, 200, 25) == S::PRESS_STARTED);
  }

  TEST("swipe left and right");
  {
    S s = pressedAt(400, 240, 1000);
    CHECK(drag(s, 400, 240, 200, 245, 1000, 1200) == S::SWIPE_LEFT);
    S r = pressedAt(80, 240, 1000);
    CHECK(drag(r, 80, 240, 300, 235, 1000, 1200) == S::SWIPE_RIGHT);
  }

  TEST("swipe reported as soon as the distance is reached");
  {
    S s = pressedAt(300, 100, 0);
    CHECK(s.update(true, 241, 100, 50) == S::NONE);        // 59 px
    CHECK(s.update(true, 240, 100, 55) == S::SWIPE_LEFT);  // 60 px
  }

  TEST("too short: no swipe");
  {
    S s = pressedAt(300, 240, 0);
    CHECK(drag(s, 300, 240, 245, 240, 0, 300) == S::NONE);
  }

  TEST("vertical drag: no swipe");
  {
    S s = pressedAt(240, 50, 0);
    CHECK(drag(s, 240, 50, 250, 400, 0, 400) == S::NONE);
  }

  TEST("diagonal drag: no swipe");
  {
    S s = pressedAt(100, 100, 0);
    CHECK(drag(s, 100, 100, 300, 300, 0, 300) == S::NONE);
    S t = pressedAt(100, 100, 0);
    CHECK(t.update(true, 170, 136, 100) == S::NONE);   // dx 70 < 2 * dy 36
    CHECK(t.update(true, 172, 135, 105) == S::SWIPE_RIGHT);  // dx 72 >= 2 * 35
  }

  TEST("too slow: reported once as a slow drag, nothing else in that press");
  {
    S s = pressedAt(400, 240, 0);
    CHECK(s.update(true, 380, 240, 650) == S::NONE);
    CHECK(s.update(true, 330, 240, 701) == S::SLOW_DRAG);  // 70 px, but after 700 ms
    CHECK(s.update(true, 330, 240, 702) == S::NONE);       // same sample read again
    CHECK(s.update(true, 100, 240, 900) == S::NONE);
    CHECK(s.update(true, 500, 240, 950) == S::NONE);       // and back: still nothing
    CHECK(s.update(false, 500, 240, 955) == S::NONE);
    CHECK(s.update(true, 400, 240, 1000) == S::PRESS_STARTED);
    CHECK(s.update(true, 300, 240, 1100) == S::SWIPE_LEFT);
  }

  TEST("slow drag in either direction, reached only after the time limit");
  {
    S s = pressedAt(100, 240, 0);
    CHECK(drag(s, 100, 240, 170, 240, 0, 1000) == S::SLOW_DRAG);  // 70 px in 1 s: 60 px at 857 ms
    S t = pressedAt(400, 240, 0);
    CHECK(drag(t, 400, 240, 330, 245, 0, 1000) == S::SLOW_DRAG);  // the same to the left
  }

  TEST("held still, then a quick horizontal move: slow drag");
  {
    S s = pressedAt(275, 432, 0);
    CHECK(s.update(true, 275, 432, 800) == S::NONE);
    CHECK(s.update(true, 200, 432, 850) == S::SLOW_DRAG);
  }

  TEST("slow vertical or diagonal drag, slow short drag, long still press: nothing");
  {
    S s = pressedAt(240, 50, 0);
    CHECK(drag(s, 240, 50, 260, 400, 0, 1500) == S::NONE);       // dropdown list scrolling
    S t = pressedAt(100, 100, 0);
    CHECK(drag(t, 100, 100, 300, 300, 0, 1500) == S::NONE);
    S u = pressedAt(300, 240, 0);
    CHECK(drag(u, 300, 240, 245, 250, 0, 1500) == S::NONE);       // 55 px: a sloppy tap
    S v = pressedAt(300, 240, 0);
    CHECK(drag(v, 300, 240, 302, 241, 0, 3000) == S::NONE);       // long press
  }

  TEST("blocked press: no slow drag either");
  {
    S s = pressedAt(100, 100, 0);
    s.blockPress();
    CHECK(drag(s, 100, 100, 400, 100, 0, 1500) == S::NONE);
  }

  TEST("exactly at the time limit still counts");
  {
    S s = pressedAt(400, 240, 0);
    CHECK(s.update(true, 300, 240, S::MAX_MS) == S::SWIPE_LEFT);
  }

  TEST("one swipe per press, even when the finger goes back");
  {
    S s = pressedAt(400, 240, 0);
    CHECK(s.update(true, 300, 240, 100) == S::SWIPE_LEFT);
    CHECK(s.update(true, 450, 240, 200) == S::NONE);
    CHECK(s.update(true, 200, 240, 300) == S::NONE);
  }

  TEST("release and press again: a new swipe is possible");
  {
    S s = pressedAt(400, 240, 0);
    CHECK(s.update(true, 300, 240, 100) == S::SWIPE_LEFT);
    CHECK(s.update(false, 300, 240, 150) == S::NONE);
    CHECK(s.update(true, 100, 240, 400) == S::PRESS_STARTED);
    CHECK(s.update(true, 200, 240, 500) == S::SWIPE_RIGHT);
  }

  TEST("blocked press never reports a swipe");
  {
    S s = pressedAt(100, 420, 0);
    s.blockPress();
    CHECK(drag(s, 100, 420, 400, 420, 0, 200) == S::NONE);
    CHECK(s.pressActive());
    CHECK(s.update(false, 400, 420, 300) == S::NONE);
    CHECK(s.update(true, 400, 240, 400) == S::PRESS_STARTED);   // block lifted
    CHECK(s.update(true, 300, 240, 450) == S::SWIPE_LEFT);
  }

  TEST("blockPress() without a press does nothing");
  {
    S s;
    s.blockPress();
    CHECK(s.update(true, 400, 240, 0) == S::PRESS_STARTED);
    CHECK(s.update(true, 300, 240, 50) == S::SWIPE_LEFT);
  }

  TEST("millis() wrap-around");
  {
    const unsigned long near_wrap = 0xFFFFFFFFUL - 100;
    S s = pressedAt(400, 240, near_wrap);
    CHECK(s.update(true, 300, 240, near_wrap + 300) == S::SWIPE_LEFT);  // wrapped past zero
  }

  printf("\n%d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
