#ifndef NIGHT_WINDOW_H
#define NIGHT_WINDOW_H

// ============================================================================
// Night mode window: the time during which the screen is off (a touch wakes
// it for the wake duration).
//
// All times are minutes of the day (0-1439, 22:30 = 1350). The window runs
// from start_min (inclusive) to end_min (exclusive). If start is after end it
// crosses midnight: 22:30 -> 06:30 covers 22:30 to 06:29. start == end is an
// empty window (the screen never goes off), as it always was in ScreenManager.
// A window on whole hours (start and end multiples of 60) behaves exactly as
// the old window in hours did.
//
// The steppers on the settings screen move the times in steps of
// NIGHT_STEP_MINUTES.
//
// Plain C (static inline), so the C settings screen and the C++ screen manager
// use the same functions. No Arduino dependency: see test/host/night_window_test.cpp
// ============================================================================

#ifdef __cplusplus
extern "C" {
#endif

#define NIGHT_MINUTES_PER_DAY 1440
#define NIGHT_STEP_MINUTES 30

// True if `minute` (0-1439) lies inside the window start_min -> end_min
static inline int night_in_window(int minute, int start_min, int end_min) {
  if (start_min <= end_min) {
    return minute >= start_min && minute < end_min;
  }
  return minute >= start_min || minute < end_min;
}

// One step of a time stepper on the settings screen: `value_min` + `delta`
// (+1 / -1) steps of NIGHT_STEP_MINUTES, wrapping 23:30 -> 00:00 and
// 00:00 -> 23:30. A result equal to `other_min` (the other end of the window)
// is skipped by one more step, so a step never makes the window empty.
static inline int night_step_time(int value_min, int delta, int other_min) {
  int step = delta * NIGHT_STEP_MINUTES;
  int next = ((value_min + step) % NIGHT_MINUTES_PER_DAY + NIGHT_MINUTES_PER_DAY) %
             NIGHT_MINUTES_PER_DAY;
  if (next == other_min) {
    next = ((next + step) % NIGHT_MINUTES_PER_DAY + NIGHT_MINUTES_PER_DAY) %
           NIGHT_MINUTES_PER_DAY;
  }
  return next;
}

// Old hour stepper, kept only until the settings screen uses
// night_step_time() (next commit), so every commit builds
static inline int night_step_hour(int value, int delta, int other) {
  int next = ((value + delta) % 24 + 24) % 24;
  if (next == other) next = ((next + delta) % 24 + 24) % 24;
  return next;
}

// A stored window can be used: both times 0-1439, both multiples of
// NIGHT_STEP_MINUTES, and not equal
static inline int night_window_valid(int start_min, int end_min) {
  return start_min >= 0 && start_min < NIGHT_MINUTES_PER_DAY &&
         end_min >= 0 && end_min < NIGHT_MINUTES_PER_DAY &&
         start_min % NIGHT_STEP_MINUTES == 0 && end_min % NIGHT_STEP_MINUTES == 0 &&
         start_min != end_min;
}

#ifdef __cplusplus
}  // extern "C"
#endif

#endif  // NIGHT_WINDOW_H
