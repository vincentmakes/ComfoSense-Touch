#ifndef _GUI_HEADER_INCLUDED
#define _GUI_HEADER_INCLUDED

#ifdef __cplusplus
extern "C" {
#endif


#include "lvgl.h"
#include "ui_helpers.h"
#include "i18n/strings.h"

extern lv_obj_t* GUI_Screen__screen;
extern lv_obj_t*  GUI_Panel__screen__panel;
LV_FONT_DECLARE( font_1 );
extern lv_obj_t*   GUI_Label__screen__time;
LV_FONT_DECLARE( defaultsmall_1 );
extern lv_obj_t*   GUI_Label__screen__date;
extern lv_obj_t*   GUI_Label__screen__filter;
extern lv_obj_t*   GUI_Image__screen__image;
extern lv_obj_t*   GUI_Image__screen__wifi;  // Wi-Fi icon, drawn in code (screen.c)
extern lv_obj_t*  GUI_Panel__screen__panel_1;
extern lv_obj_t*   GUI_Button__screen__BSpeedMinus;
extern lv_obj_t*    GUI_Image__screen__minus;
extern lv_obj_t*   GUI_Button__screen__BSpeedPlus;
extern lv_obj_t*    GUI_Image__screen__plus;
extern lv_obj_t*   GUI_Button__screen__buttonspeedboost;
LV_FONT_DECLARE( largebold_1 );
// Companion fonts with the letters outside ASCII (scripts/fonts/), fallback
// of defaultsmall_1, largebold_1 and GUI_font_montserrat_14
LV_FONT_DECLARE( defaultsmall_1_extra );
LV_FONT_DECLARE( largebold_1_extra );
LV_FONT_DECLARE( lv_font_montserrat_14_extra );
// lv_font_montserrat_14 with lv_font_montserrat_14_extra as fallback (GUI.c):
// use it instead of lv_font_montserrat_14 for any translated text
extern lv_font_t GUI_font_montserrat_14;
extern lv_obj_t*    GUI_Label__screen__labelboost;
extern lv_obj_t*  GUI_Label__screen__insideTemp;
extern lv_obj_t*  GUI_Label__screen__outsideTemp;
extern lv_obj_t*  GUI_Label__screen__insideHum;
extern lv_obj_t*  GUI_Label__screen__outsideHum;
extern lv_obj_t*  GUI_Button__screen__autobutton;  // AUTO / MANUAL mode button
extern lv_obj_t*   GUI_Label__screen__autolabel;
extern lv_obj_t*  GUI_Clock__screen__mode;  // clock next to it: a temporary speed, drawn in code (screen.c)
extern lv_obj_t*  GUI_Image__screen__fanspeed0;
extern lv_obj_t*  GUI_Image__screen__fanspeed1;
extern lv_obj_t*  GUI_Image__screen__fanspeed2;
extern lv_obj_t*  GUI_Image__screen__fanspeed3;
extern lv_obj_t*  GUI_Image__screen__fanspeedboost;
extern lv_obj_t*  GUI_Dropdown__screen__modedropdown;
extern lv_obj_t*  GUI_Button__screen__centerfan;
extern lv_obj_t*  GUI_Label__screen__boosttimer;  // Label for boost timer display

// Performance screen (swipe left from the main screen)
extern lv_obj_t* GUI_Screen__advanced;

// Settings screen (swipe left from the performance screen)
extern lv_obj_t* GUI_Screen__settings;
extern lv_obj_t*  GUI_Panel__settings__brightness;    // a drag starting here never changes page
extern lv_obj_t*   GUI_Slider__settings__brightness;

// Network screen (swipe left from the settings screen)
extern lv_obj_t* GUI_Screen__network;


// Screen-specific function declarations
void GUI_initScreen__screen ();
void GUI_initScreenTexts__screen ();
void GUI_initScreenStyles__screen ();
void GUI_initScreen__advanced (void);
void GUI_initScreen__settings (void);
void GUI_initScreen__network (void);

// Colours of the performance, settings and network screens
#define GUI_COLOR_PANEL      lv_color_make(0, 33, 56)
#define GUI_COLOR_TRACK      lv_color_make(10, 58, 92)
#define GUI_COLOR_SUPPLY     lv_color_make(0, 199, 255)
#define GUI_COLOR_EXHAUST    lv_color_make(255, 200, 2)
#define GUI_COLOR_SECONDARY  lv_color_make(163, 224, 255)
#define GUI_COLOR_WHITE      lv_color_make(255, 255, 255)

// Building blocks (Content/screens/screen_widgets.c)
// Plain rectangle: not clickable, not scrollable, no theme padding/border/shadow
lv_obj_t* GUI_create_box(lv_obj_t* parent, int32_t x, int32_t y, int32_t w, int32_t h,
                         int32_t radius, lv_color_t color, lv_opa_t opa);
// Label with a static text
lv_obj_t* GUI_create_label(lv_obj_t* parent, const lv_font_t* font, lv_color_t color, const char* text);
// Transparent row that sizes to its children, laid out left to right
lv_obj_t* GUI_create_row(lv_obj_t* parent, int32_t gap, lv_flex_align_t cross);
// Label with a text of the word list, registered with GUI_bind_text()
lv_obj_t* GUI_create_label_tr(lv_obj_t* parent, const lv_font_t* font, lv_color_t color, GUI_StringId id);
// Header of the performance, settings and network screens: title at (20, 16), page dots
void GUI_create_header(lv_obj_t* screen, GUI_StringId title, int page);
// On/off switch, GUI_SWITCH_W x GUI_SWITCH_H, in the panel colours, without
// the theme's knob animation (no LVGL tick)
#define GUI_SWITCH_W  56
#define GUI_SWITCH_H  30
lv_obj_t* GUI_create_switch(lv_obj_t* parent, int32_t x, int32_t y);
// Button with round ends (radius h / 2) in one colour: no shadow, no padding,
// no pressed zoom. The caller adds the label and the event.
lv_obj_t* GUI_create_pill_button(lv_obj_t* parent, int32_t x, int32_t y, int32_t w, int32_t h, lv_color_t color);

// Language (strings in i18n/strings.c). GUI_bind_text() sets the label to the
// text and registers it (once, at boot; fixed table); GUI_apply_language()
// gives every registered label and every text made from values the current
// language (GUI_set_lang()) and asks for a redraw. Call it after GUI_init()
// and after each change of language; it does nothing without a display.
void GUI_bind_text(lv_obj_t* label, GUI_StringId id);
void GUI_apply_language(void);
// Parts of GUI_apply_language(): main screen (screen.c), settings screen
// (screen_settings.c), network screen (screen_network.c), mode button
// (control_manager.cpp, which owns its state)
void GUI_apply_language__screen(void);
void GUI_apply_language__settings(void);
void GUI_apply_language__network(void);
void GUI_apply_language__mode_button(void);
// Main screen texts made from values, in the current language (screen.c).
// They set the label only; the caller asks for the redraw.
void GUI_set_filter_days(int days);                  // "Filter change\nin N days"
void GUI_set_date(int day, int month_1_12, int year); // date under the time
// A fault of the unit, at most two lines ("SENSOR_ODA\nERROR"): shown in the
// place of the filter line, in the warning icon's yellow, with the icon. NULL
// or "" = no fault, the filter line is back.
#define GUI_UNIT_ERROR_MAX  27   // buffer size: ErrorSet::LINES_MAX_LEN (unit_errors.h) + 1
void GUI_set_unit_error(const char* lines);
// The filter is due: the warning icon is shown for this or for a fault
void GUI_set_filter_warning(bool on);

// Page indicator: one 8 px dot per page, 16 px apart, the first one's left
// edge at x; dot `active` (a GUI_Page_t) white, the others at 35 %
#define GUI_PAGE_DOTS_WIDTH  (8 + 16 * (GUI_PAGE_COUNT - 1))
void GUI_create_page_dots(lv_obj_t* parent, int32_t x, int32_t y, int active);

extern lv_style_t GUI_Style__class_IjzeXjGNl2hqzr__;
extern lv_style_t GUI_Style__class_YGYDXpOgt1PZ82__;
extern lv_style_t GUI_Style__class_Togbz3UaTq5x9x__;
extern lv_style_t GUI_Style__class_cGz9MAbjN4QZbT__;
extern lv_style_t GUI_Style__class_x3c54mLQde9cTS__;
extern lv_style_t GUI_Style__class_2QBFIVRjDIrU4g__;
extern lv_style_t GUI_Style__class_5up8hpXSh7ZNGY__;
extern lv_style_t GUI_Style__class_1v6NR7CCKSOY1p__;
extern lv_style_t GUI_Style__class_ZQFNgZyvWmNGIo__;
extern lv_style_t GUI_Style__class_qitjx2mC7B2BMR__;
extern lv_style_t GUI_Style__class_MeHq32ICIpTQi8__;
extern lv_style_t GUI_Style__class_fP8ERHUGv3DkcB__;
extern lv_style_t GUI_Style__class_LoaGBPa9UrG7CJ__;
extern lv_style_t GUI_Style__class_xEEcgMbVy8vNcO__;
extern lv_style_t GUI_Style__class_bAPqNI9bRId5Fl__;
extern lv_style_t GUI_Style__class_UtNSkp6cFAlBRt__;
extern lv_style_t GUI_Style__class_8RAAmaM7qkaMFY__;
extern lv_style_t GUI_Style__class_i65QyXalE1u3QM__;
extern lv_style_t GUI_Style__class_5qfkyxJclqQGgq__;
extern lv_style_t GUI_Style__class_e43nEdwxt3dT0L__;
extern lv_style_t GUI_Style__class_kr8vNLKWRCqnOJ__;
extern lv_style_t GUI_Style__class_V1ohqLxZAM4F0a__;


void GUI_load ();

void GUI_init ();

void GUI_refresh ();


void GUI_initHAL ();
void HAL_init ();

void GUI_initFramework ();

void GUI_loadContent ();


void GUI_initContent ();


void GUI_initTheme ();


void GUI_initScreens ();


void GUI_loadFirstScreen ();


void GUI_initScreenContents ();

void GUI_initScreenTexts ();

void GUI_initScreenStyles ();


void GUI_initGlobalStyles ();


void GUI_initAnimations ();


void GUI_event__Button__screen__BSpeedMinus__Clicked (lv_event_t* event);
void GUI_event__Button__screen__BSpeedPlus__Clicked (lv_event_t* event);
void GUI_event__Button__screen__buttonspeedboost__Clicked (lv_event_t* event);
void GUI_event__Button__screen__autobutton__Clicked (lv_event_t* event);
void GUI_event__Dropdown__screen__modedropdown__Value_Changed (lv_event_t* event);
void GUI_event__Dropdown__screen__modedropdown__Ready(lv_event_t* e);

// Custom initialization functions
void GUI_init_fan_speed_display(void);
void GUI_init_dropdown_styling(void);

// Display refresh functions (for Strategy 5 pattern)
void GUI_request_display_refresh(void);
void GUI_process_display_refresh(void);

// Values for the performance screen (GUI_FanData_t, GUI_update_fan_data())
#include "fan_data_view.h"

// Network screen: view from the firmware, requests back (GUI_NetworkView_t,
// GUI_update_network_view(), GUI_take_network_request())
#include "network_view.h"

// Brightness slider from the screen manager; call after ScreenManager::begin()
void GUI_settings_init_brightness(void);
// Night mode switch and hours from the screen manager; after ScreenManager::begin()
void GUI_settings_init_night_mode(void);

// Device panel of the settings screen, filled from main.cpp (read-only)
typedef struct {
    char firmware[32];         // e.g. "1.7.0 (bridge)"
    char ip[16];               // dotted quad; ignored while not connected
    bool wifi_connected;
    int  rssi;                 // dBm, while connected
    bool mqtt_connected;
} GUI_DeviceInfo_t;
// Rewrites only the labels whose text changed; asks for a redraw only while
// the settings screen is shown and something changed
void GUI_update_device_info(const GUI_DeviceInfo_t* info);

// Wi-Fi icon on the main screen (screen.c): -1 not connected (all dim), 0-3
// arcs lit by signal strength. True if the level changed (icon invalidated).
bool GUI_set_wifi_level(int level);
void GUI_init_wifi_icon(lv_obj_t* obj);

// Clock right of the mode button (screen.c): a speed set by hand in auto mode.
// True if it changed.
bool GUI_set_mode_clock(bool on);

// Page navigation (Behaviour/GUI_Navigation.c). Pages in swipe order: swipe
// left = next page, swipe right = previous page, no wrap-around.
typedef enum {
    GUI_PAGE_MAIN = 0,
    GUI_PAGE_ADVANCED = 1,   // performance screen
    GUI_PAGE_SETTINGS = 2,
    GUI_PAGE_NETWORK = 3,
    GUI_PAGE_COUNT
} GUI_Page_t;
// Ask for a page. False if it is already shown or asked for, or while a slide
// runs. The screen is loaded by GUI_process_navigation(), as after a swipe
// (the firmware shows NETWORK with it at the first start).
bool GUI_request_page(GUI_Page_t page);
// From the touch callback: the page `step` (+1 next, -1 previous) away from
// the shown (or already asked for) page. False if there is none.
bool GUI_request_page_step(int step);
// From loop(), right after lv_timer_handler()
void GUI_process_navigation(void);
// The network page was left (GUI_Navigation.c): its message is hidden
void GUI_network_page_left(void);
// A press at (x, y) on the active screen hits an object flagged
// LV_OBJ_FLAG_USER_1 (brightness panel and slider): no swipe for that press
bool GUI_swipe_blocked_at(int32_t x, int32_t y);
// From the touch callback while a finger is down (idle return timer)
void GUI_navigation_note_touch(void);

// Screen backlight, provided by main.cpp (ScreenManager). Brightness 0-100.
uint8_t screen_get_brightness(void);
void screen_set_brightness(uint8_t brightness);   // applied, not saved
void screen_save_brightness(void);                // stored in NVS if it changed
bool screen_dimming_available(void);
bool screen_uses_software_pwm(void);              // Rev 3: PWM driven from loop()
bool screen_is_on(void);
// Night mode (screen off from the start to the end time, in minutes of the
// day 0-1439): applied at once, stored in NVS by the screen manager 3 s after
// the last change
bool screen_night_mode_enabled(void);
void screen_set_night_mode_enabled(bool enabled);
uint16_t screen_night_start_minute(void);
uint16_t screen_night_end_minute(void);
void screen_set_night_window(uint16_t start_min, uint16_t end_min);
bool screen_night_mode_permanent(void);   // NTM_PERMANENT: the times do not apply
// Language chosen on the settings screen (GUI_set_lang() already called):
// stored in NVS 3 s after the last change, by main.cpp
void screen_language_changed(void);
// A page (GUI_Page_t) is now shown: swipe, idle / night return to the main
// page. Called from GUI_process_navigation() (loop()), never from an LVGL
// event. main.cpp switches the remote client's performance topics with it.
void screen_page_changed(int page);

#ifdef __cplusplus
} //extern "C"
#endif

#endif //_GUI_HEADER_INCLUDED

LV_IMG_DECLARE( upload_minus_22b4150ed8454f4f8d0531614cfc727c_png );
LV_IMG_DECLARE( upload_warningoutline_2343dccdd2da484cab2db0b1a6f4ab6b_png );
LV_IMG_DECLARE( upload_plus_68d2c2cb30b349e2b7f71cb50dfbe8b8_png );
LV_IMG_DECLARE( upload_wifioutline_1922d60a08324fb58b6286008444cc13_png );
LV_IMG_DECLARE( upload_fan0_4bd7cbea47ab4747a7ba1a8e654304d3_png );
LV_IMG_DECLARE( upload_fan2_4980bc102f3943d19cdcd71981ffdd64_png );
LV_IMG_DECLARE( upload_fan1_5f7d42737550431ebd8adb45b281d499_png );
LV_IMG_DECLARE( upload_fan3_84f063b5abbd4a2eb99f1df624dad654_png );
LV_IMG_DECLARE( upload_fanboost_09b958c807d44065830a9fbfb5e59bb8_png );