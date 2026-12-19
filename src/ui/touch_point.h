#ifndef TOUCH_POINT_H
#define TOUCH_POINT_H

#include "lvgl.h"

// ============================================================================
// The point in the coordinates LVGL's widgets use.
//
// The point the touch read callback returns is not yet the one the widgets
// see: after the callback, LVGL 9.1 transforms it by the display rotation
// (indev_pointer_proc() in lv_indev.c). On Rev 4 (LV_DISPLAY_ROTATION_180)
// this mirrors the already mirrored GT911 point again. The swipe detector and
// the swipe-blocked hit test (GUI_swipe_blocked_at()) must work in the
// widgets' coordinates, else on Rev 4 swipes go the wrong way and the hit
// test looks at the opposite corner of the screen. This applies the same
// transform as LVGL, keyed off the display's own rotation.
//
// Called inside the read callback, not after lv_indev_read() in loop():
// LVGL also reads from its indev timer inside lv_timer_handler(), and
// lv_indev_wait_release() must be set before LVGL processes the sample that
// completes a swipe (every object has PRESS_LOCK, so a release would click).
// ============================================================================

static inline lv_point_t lvgl_widget_point(lv_indev_t* indev, const lv_point_t& p) {
  lv_display_t* disp = lv_indev_get_display(indev);
  lv_display_rotation_t rot = lv_display_get_rotation(disp);
  bool swapped = (rot == LV_DISPLAY_ROTATION_90 || rot == LV_DISPLAY_ROTATION_270);
  // LVGL uses the unrotated resolution here (disp->hor_res / ver_res)
  int32_t hor_res = swapped ? lv_display_get_vertical_resolution(disp) : lv_display_get_horizontal_resolution(disp);
  int32_t ver_res = swapped ? lv_display_get_horizontal_resolution(disp) : lv_display_get_vertical_resolution(disp);
  lv_point_t q = p;
  if (rot == LV_DISPLAY_ROTATION_180 || rot == LV_DISPLAY_ROTATION_270) {
    q.x = hor_res - q.x - 1;
    q.y = ver_res - q.y - 1;
  }
  if (swapped) {
    int32_t tmp = q.y;
    q.y = q.x;
    q.x = ver_res - tmp - 1;
  }
  return q;
}

#endif  // TOUCH_POINT_H
