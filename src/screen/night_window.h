#ifndef NIGHT_WINDOW_H
#define NIGHT_WINDOW_H

// ============================================================================
// Night mode window: the hours during which the screen is off (a touch wakes
// it for the wake duration).
//
// The window runs from start_hour (inclusive) to end_hour (exclusive), both
// 0-23. If start is after end it crosses midnight: 22 -> 6 covers 22:00 to
// 05:59. start == end is an empty window (the screen never goes off), as it
// always was in ScreenManager.
//
// Plain C (static inline), so the C settings screen and the C++ screen manager
// use the same functions. No Arduino dependency: see test/host/night_window_test.cpp
// ============================================================================

#ifdef __cplusplus
extern "C" {
#endif

// True if `hour` (0-23) lies inside the window start_hour -> end_hour
static inline int night_in_window(int hour, int start_hour, int end_hour) {
  if (start_hour <= end_hour) {
    return hour >= start_hour && hour < end_hour;
  }
  return hour >= start_hour || hour < end_hour;
}

// One step of an hour stepper on the settings screen: `value` + `delta`
// (+1 / -1), wrapping 23 -> 0 and 0 -> 23. A result equal to `other` (the
// other end of the window) is skipped, so a step never makes the window empty.
static inline int night_step_hour(int value, int delta, int other) {
  int next = ((value + delta) % 24 + 24) % 24;
  if (next == other) next = ((next + delta) % 24 + 24) % 24;
  return next;
}

// A stored window can be used: both hours 0-23 and not equal
static inline int night_window_valid(int start_hour, int end_hour) {
  return start_hour >= 0 && start_hour <= 23 && end_hour >= 0 && end_hour <= 23 &&
         start_hour != end_hour;
}

#ifdef __cplusplus
}  // extern "C"
#endif

#endif  // NIGHT_WINDOW_H
