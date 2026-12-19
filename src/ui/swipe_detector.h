#ifndef SWIPE_DETECTOR_H
#define SWIPE_DETECTOR_H

#include <stdint.h>

// ============================================================================
// SwipeDetector - recognises a horizontal swipe from the touch samples.
//
// Fed with every sample the touch read callback reports (screen coordinates
// after any rotation, pressed or not). Reports LEFT or RIGHT at most once per
// press, as soon as the finger has moved at least MIN_DX horizontally from
// where it went down, at least twice as far horizontally as vertically, within
// MAX_MS of the press. The same movement made after MAX_MS is reported once as
// SLOW_DRAG: it changes no page, but the caller must still cancel the click,
// or a drag that started on a button would press it. A press can be blocked
// (it started on the brightness slider, or while the screen was off): it then
// reports nothing at all. At most one of LEFT / RIGHT / SLOW_DRAG per press.
//
// LVGL's own gesture detection (LV_EVENT_GESTURE) is not used: it restarts its
// sum whenever one read moves less than 3 px, and lvgl_touch_read_cb is polled
// faster than the GT911 delivers new samples, so the same sample is read more
// than once and a slow swipe never adds up.
//
// Header-only and free of Arduino / LVGL dependencies (time is passed in):
// see test/host/swipe_detector_test.cpp
// ============================================================================

namespace comfoair {

class SwipeDetector {
 public:
  static const int16_t MIN_DX = 60;          // px of horizontal travel
  static const unsigned long MAX_MS = 700;   // from press to swipe

  enum Result {
    NONE,
    PRESS_STARTED,  // a new press began at this sample: decide on blockPress()
    SWIPE_LEFT,     // finger moved right to left
    SWIPE_RIGHT,    // finger moved left to right
    SLOW_DRAG       // horizontal drag slower than MAX_MS: no page, but no click
  };

  SwipeDetector() : active_(false), done_(false), start_x_(0), start_y_(0), start_ms_(0) {}

  Result update(bool pressed, int16_t x, int16_t y, unsigned long now_ms) {
    if (!pressed) {
      active_ = false;
      done_ = false;
      return NONE;
    }

    if (!active_) {
      active_ = true;
      done_ = false;
      start_x_ = x;
      start_y_ = y;
      start_ms_ = now_ms;
      return PRESS_STARTED;
    }

    if (done_) return NONE;

    int32_t dx = (int32_t)x - start_x_;
    int32_t dy = (int32_t)y - start_y_;
    int32_t adx = dx < 0 ? -dx : dx;
    int32_t ady = dy < 0 ? -dy : dy;

    if (adx >= MIN_DX && adx >= 2 * ady) {
      done_ = true;
      if (now_ms - start_ms_ > MAX_MS) return SLOW_DRAG;
      return dx < 0 ? SWIPE_LEFT : SWIPE_RIGHT;
    }
    return NONE;
  }

  // The current press must not report a swipe.
  void blockPress() { if (active_) done_ = true; }

  bool pressActive() const { return active_; }

 private:
  bool active_;            // finger down
  bool done_;              // this press reported a swipe or slow drag, or was blocked
  int16_t start_x_;
  int16_t start_y_;
  unsigned long start_ms_;
};

}  // namespace comfoair

#endif  // SWIPE_DETECTOR_H
