#include "../GUI.h"

#include <Arduino.h>

// ============================================================================
// PAGE NAVIGATION - main screen, performance screen, settings screen,
// network screen
//
// The touch callback recognises a swipe (SwipeDetector in main.cpp) and asks
// for the next / previous page with GUI_request_page_step(); the screen is
// loaded here, from loop()
// right after lv_timer_handler(), never from inside the input device read.
//
// LVGL's tick is not driven in this firmware (lv_tick_get() stays put and
// the display is redrawn with lv_refr_now()), so a screen load animation
// would never move. While a slide runs, the tick is advanced here by the
// time that passed (the next lv_timer_handler() moves and redraws the
// screens), and stops again when the slide is done. Nothing else may need
// the tick: theme transitions are off (LV_THEME_DEFAULT_TRANSITION_TIME 0 in
// lv_conf.h), so the slide is the only animation there ever is.
// ============================================================================

#define GUI_NAV_SLIDE_MS          200
#define GUI_NAV_IDLE_RETURN_MS    60000   // back to the main screen without touch

static int requested_page = -1;           // GUI_Page_t, -1 = none
static GUI_Page_t current_page = GUI_PAGE_MAIN;
static unsigned long last_touch_ms = 0;

static bool slide_running = false;
static lv_obj_t* slide_from = NULL;
static lv_obj_t* slide_to = NULL;
static unsigned long slide_tick_ms = 0;

// Screen of each page, in swipe order (GUI_Page_t)
static lv_obj_t** const page_screens[GUI_PAGE_COUNT] = {
    &GUI_Screen__screen,
    &GUI_Screen__advanced,
    &GUI_Screen__settings,
    &GUI_Screen__network,
};

static lv_obj_t* page_screen(GUI_Page_t page) {
    if (page < 0 || page >= GUI_PAGE_COUNT) return NULL;
    return *page_screens[page];
}

static GUI_Page_t pending_page(void) {
    return requested_page >= 0 ? (GUI_Page_t)requested_page : current_page;
}

bool GUI_request_page(GUI_Page_t page) {
    if (page_screen(page) == NULL) return false;
    if (slide_running) return false;  // one slide at a time: a swipe during it is ignored
    if (page == pending_page()) return false;
    requested_page = page;
    return true;
}

bool GUI_request_page_step(int step) {
    int page = (int)pending_page() + step;
    if (page < 0 || page >= GUI_PAGE_COUNT) return false;  // no wrap-around
    return GUI_request_page((GUI_Page_t)page);
}

void GUI_create_page_dots(lv_obj_t* parent, int32_t x, int32_t y, int active) {
    for (int i = 0; i < GUI_PAGE_COUNT; i++) {
        GUI_create_box(parent, x + 16 * i, y, 8, 8, LV_RADIUS_CIRCLE, GUI_COLOR_WHITE,
                       i == active ? LV_OPA_COVER : 89 /* 35 % */);
    }
}

void GUI_navigation_note_touch(void) {
    last_touch_ms = millis();
}

bool GUI_swipe_blocked_at(int32_t x, int32_t y) {
    lv_obj_t* screen = lv_screen_active();
    if (screen == NULL) return false;

    lv_point_t point;
    point.x = x;
    point.y = y;
    for (lv_obj_t* obj = lv_indev_search_obj(screen, &point); obj != NULL; obj = lv_obj_get_parent(obj)) {
        if (lv_obj_has_flag(obj, LV_OBJ_FLAG_USER_1)) return true;
    }
    return false;
}

// Default for builds without the firmware's main.cpp (it defines its own)
__attribute__((weak)) void screen_page_changed(int page) {
    (void)page;
}

static void show_page(GUI_Page_t page, bool animate) {
    lv_obj_t* target = page_screen(page);
    lv_obj_t* active = lv_screen_active();
    // The slide follows the page order: a later page comes in from the right
    bool forward = page > current_page;
    bool changed = page != current_page;
    GUI_Page_t left = current_page;
    current_page = page;
    // Its message never waits on a page that is not shown
    if (changed && left == GUI_PAGE_NETWORK) GUI_network_page_left();
    // Once per page change, at the start of the slide (or the instant change)
    if (changed) screen_page_changed((int)page);
    if (target == NULL || target == active) return;

    // The list of the temperature profile dropdown lives on the top layer:
    // close it, or it would stay over the other page
    if (active == GUI_Screen__screen && GUI_Dropdown__screen__modedropdown != NULL &&
        lv_dropdown_is_open(GUI_Dropdown__screen__modedropdown)) {
        lv_dropdown_close(GUI_Dropdown__screen__modedropdown);
    }

    unsigned long now = millis();
    last_touch_ms = now;  // the idle timer starts when the page is shown

    // Rev 3 dims by software PWM from loop(): a full-screen slide starves it
    // and the backlight flickers, so the page changes at once there
    if (animate && !screen_uses_software_pwm()) {
        lv_screen_load_anim(target,
                            forward ? LV_SCR_LOAD_ANIM_MOVE_LEFT : LV_SCR_LOAD_ANIM_MOVE_RIGHT,
                            GUI_NAV_SLIDE_MS, 0, false);
        slide_running = true;
        slide_from = active;
        slide_to = target;
        slide_tick_ms = now;
    } else {
        lv_screen_load(target);
    }
    GUI_request_display_refresh();
}

static void drive_slide(void) {
    bool done = lv_screen_active() == slide_to &&
                lv_anim_get(slide_to, NULL) == NULL &&
                (slide_from == NULL || lv_anim_get(slide_from, NULL) == NULL);
    if (done) {
        slide_running = false;
        slide_from = NULL;
        slide_to = NULL;
        GUI_request_display_refresh();  // final position
        return;
    }

    unsigned long now = millis();
    lv_tick_inc((uint32_t)(now - slide_tick_ms));
    slide_tick_ms = now;
}

void GUI_process_navigation(void) {
    if (GUI_Screen__screen == NULL) return;  // headless, or before GUI_init()

    // A running slide is finished first (GUI_request_page() refuses meanwhile)
    if (slide_running) {
        drive_slide();
        return;
    }

    // Night mode switched the screen off: be on the main screen when it wakes
    if (!screen_is_on()) {
        requested_page = -1;
        if (current_page != GUI_PAGE_MAIN) show_page(GUI_PAGE_MAIN, false);
        return;
    }

    if (requested_page >= 0) {
        GUI_Page_t page = (GUI_Page_t)requested_page;
        requested_page = -1;
        show_page(page, true);
        return;
    }

    // First start: the setup portal stays shown while it is open; the idle
    // time counts from its end
    if (current_page == GUI_PAGE_NETWORK && GUI_network_holds_page()) {
        last_touch_ms = millis();
        return;
    }

    if (current_page != GUI_PAGE_MAIN && millis() - last_touch_ms >= GUI_NAV_IDLE_RETURN_MS) {
        show_page(GUI_PAGE_MAIN, true);
    }
}
