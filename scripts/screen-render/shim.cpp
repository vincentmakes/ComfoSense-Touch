// The swipe handling of lvgl_touch_read_cb() in src/main.cpp, ported line for
// line, with the repository's real src/ui/swipe_detector.h and touch_point.h.
// KEPT BY HAND: when lvgl_touch_read_cb() changes, change this too.
// touch_read_state() (the GT911 + debounce part) is modelled in harness.c as
// harness_touch_read_state().
#include "lvgl.h"
#include "GUI.h"
#include "swipe_detector.h"
#include "touch_point.h"

extern "C" {
unsigned long millis(void);
void harness_touch_read_state(lv_indev_t* indev, lv_indev_data_t* data);
void harness_touch_read_cb(lv_indev_t* indev, lv_indev_data_t* data);
int harness_swipe_results[8];   // count per SwipeDetector::Result
}

static comfoair::SwipeDetector swipe_detector;
static bool click_cancelled = false;

void harness_touch_read_cb(lv_indev_t* indev, lv_indev_data_t* data) {
  bool screen_was_on = screen_is_on();

  harness_touch_read_state(indev, data);

  bool pressed = (data->state == LV_INDEV_STATE_PRESSED);
  if (pressed) GUI_navigation_note_touch();
  if (!pressed && click_cancelled) {
    click_cancelled = false;
    GUI_request_display_refresh();
  }

  lv_point_t pt = lvgl_widget_point(indev, data->point);   // src/ui/touch_point.h
  comfoair::SwipeDetector::Result r = swipe_detector.update(pressed, pt.x, pt.y, millis());
  if ((int)r < 8) harness_swipe_results[(int)r]++;
  switch (r) {
    case comfoair::SwipeDetector::PRESS_STARTED:
      if (!screen_was_on || GUI_swipe_blocked_at(pt.x, pt.y)) {
        swipe_detector.blockPress();
      }
      return;
    case comfoair::SwipeDetector::SWIPE_LEFT:
      GUI_request_page_step(1);
      break;
    case comfoair::SwipeDetector::SWIPE_RIGHT:
      GUI_request_page_step(-1);
      break;
    case comfoair::SwipeDetector::SLOW_DRAG:
      break;
    default:
      return;
  }
  lv_indev_wait_release(indev);
  click_cancelled = true;
}
