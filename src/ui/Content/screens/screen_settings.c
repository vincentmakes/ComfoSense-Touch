#include "../../GUI.h"
#include "../../../screen/night_window.h"
#include "../../../screen/brightness_limits.h"

#include <Arduino.h>
#include <stdio.h>
#include <string.h>

// ============================================================================
// SETTINGS SCREEN - reached by swiping left on the performance screen
//
// From the top: the brightness slider, the night mode panel (switch and the
// times the screen is off, in 30-minute steps) and the device panel (read-only
// values, the language button in its title line). Built once at
// start-up and never deleted.
// ============================================================================

#define OPA_BRIGHTNESS_OFF    178   // 70 %
#define BRIGHTNESS_APPLY_MS   40    // live brightness while dragging, at most this often

static lv_obj_t* brightness_value;
static lv_obj_t* brightness_off_text;
static lv_obj_t* brightness_track;
static lv_obj_t* brightness_track_start;
static lv_obj_t* sun_small;
static lv_obj_t* sun_large;
static char brightness_text[8];
static unsigned long brightness_applied_ms;
static bool brightness_off_shown = false;   // dimming not available: value reads OFF

// Night mode panel
#define NIGHT_PANEL_Y         164
#define NIGHT_PANEL_H         134
#define NIGHT_STEPPER_Y       70
#define NIGHT_BUTTON_SIZE     48
#define NIGHT_HOUR_W          80    // time text between the two buttons ("00:00" is 70 px)
#define NIGHT_GROUP_W         (2 * NIGHT_BUTTON_SIZE + NIGHT_HOUR_W)
#define NIGHT_START_X         20    // first stepper group, inside the panel ...
#define NIGHT_END_X           (462 - 20 - NIGHT_GROUP_W)   // ... second one ends 20 px from the right
#define OPA_NIGHT_DISABLED    102   // 40 %
#define NIGHT_DEBOUNCE_MS     50    // as the main screen's buttons (GUI_Events.c)

enum { NIGHT_START_MINUS, NIGHT_START_PLUS, NIGHT_END_MINUS, NIGHT_END_PLUS, NIGHT_BUTTONS };
static lv_obj_t* night_switch;
static lv_obj_t* night_buttons[NIGHT_BUTTONS];
static lv_obj_t* night_captions[2];
static lv_obj_t* night_hours[2];
static char night_hour_texts[2][12];   // "HH:MM"; room for any int pair
static unsigned long night_last_step_ms;

// Device panel: one row per value
enum { DEVICE_FIRMWARE, DEVICE_IP, DEVICE_WIFI, DEVICE_MQTT, DEVICE_ROWS };
// Captions from the word list; MQTT (the last row) is the same in every language
static const GUI_StringId device_captions[DEVICE_ROWS - 1] = { GUI_STR_FIRMWARE, GUI_STR_IP_ADDRESS, GUI_STR_WIFI };
static lv_obj_t* device_values[DEVICE_ROWS];
static char device_texts[DEVICE_ROWS][32];
static GUI_DeviceInfo_t device_info;   // last values, for a change of language
static bool device_info_known = false;

// Language button in the title line of the device panel: shows the current
// language's own name, a tap goes to the next one
#define LANG_BUTTON_W         150   // NEDERLANDS is 108 px in defaultsmall_1
#define LANG_BUTTON_H         32
#define LANG_BUTTON_Y         7     // centred on the panel title (y 14, 17 px high)
static lv_obj_t* lang_button_label;
static unsigned long lang_last_tap_ms;

// ----------------------------------------------------------------------------
// Sun icon drawn with lines and an arc (no image asset): a ring and 8 rays
// ----------------------------------------------------------------------------

typedef struct {
    int16_t ring_radius;   // outer radius of the ring
    int16_t ray_in;        // ray from this distance from the centre ...
    int16_t ray_out;       // ... to this one
    int16_t width;
    lv_color_t color;
} sun_style_t;

static sun_style_t sun_small_style;
static sun_style_t sun_large_style;

static void sun_draw_cb(lv_event_t* e) {
    lv_obj_t* obj = lv_event_get_target_obj(e);
    const sun_style_t* style = (const sun_style_t*)lv_event_get_user_data(e);
    lv_layer_t* layer = lv_event_get_layer(e);

    lv_area_t area;
    lv_obj_get_coords(obj, &area);
    int32_t cx = area.x1 + lv_area_get_width(&area) / 2;
    int32_t cy = area.y1 + lv_area_get_height(&area) / 2;

    lv_draw_arc_dsc_t arc;
    lv_draw_arc_dsc_init(&arc);
    arc.color = style->color;
    arc.width = style->width;
    arc.center.x = cx;
    arc.center.y = cy;
    arc.radius = (uint16_t)style->ring_radius;
    arc.start_angle = 0;
    arc.end_angle = 360;
    lv_draw_arc(layer, &arc);

    // Unit directions x256: right, down-right, down, ... (cos 45 = 181/256)
    static const int16_t dir[8][2] = {
        { 256, 0 }, { 181, 181 }, { 0, 256 }, { -181, 181 },
        { -256, 0 }, { -181, -181 }, { 0, -256 }, { 181, -181 }
    };

    lv_draw_line_dsc_t line;
    lv_draw_line_dsc_init(&line);
    line.color = style->color;
    line.width = style->width;
    line.round_start = 1;
    line.round_end = 1;
    for (int i = 0; i < 8; i++) {
        line.p1.x = cx + (dir[i][0] * style->ray_in) / 256;
        line.p1.y = cy + (dir[i][1] * style->ray_in) / 256;
        line.p2.x = cx + (dir[i][0] * style->ray_out) / 256;
        line.p2.y = cy + (dir[i][1] * style->ray_out) / 256;
        lv_draw_line(layer, &line);
    }
}

static lv_obj_t* create_sun(lv_obj_t* parent, int32_t x, int32_t y, int32_t size, sun_style_t* style) {
    lv_obj_t* sun = GUI_create_box(parent, x, y, size, size, 0, GUI_COLOR_PANEL, LV_OPA_TRANSP);
    lv_obj_add_event_cb(sun, sun_draw_cb, LV_EVENT_DRAW_MAIN, style);
    return sun;
}

// ----------------------------------------------------------------------------
// Brightness
// ----------------------------------------------------------------------------

static void show_brightness_value(int32_t value) {
    snprintf(brightness_text, sizeof(brightness_text), "%d %%", (int)value);
    lv_label_set_text_static(brightness_value, brightness_text);
}

static void brightness_slider_event_cb(lv_event_t* e) {
    lv_event_code_t code = lv_event_get_code(e);
    int32_t value = lv_slider_get_value(GUI_Slider__settings__brightness);

    if (code == LV_EVENT_VALUE_CHANGED) {
        show_brightness_value(value);
        unsigned long now = millis();
        if (now - brightness_applied_ms >= BRIGHTNESS_APPLY_MS) {
            brightness_applied_ms = now;
            screen_set_brightness((uint8_t)value);
        }
        GUI_request_display_refresh();
    } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        // Also after a tap that did not move the knob (no VALUE_CHANGED): a
        // secrets.h default below the minimum shown so far becomes the minimum
        show_brightness_value(value);
        screen_set_brightness((uint8_t)value);
        screen_save_brightness();
        GUI_request_display_refresh();
    }
}

static void create_brightness_panel(lv_obj_t* screen) {
    lv_obj_t* panel = GUI_create_box(screen, 9, 52, 462, 99, 20, GUI_COLOR_PANEL, LV_OPA_COVER);
    // Clickable so a press on it is found by GUI_swipe_blocked_at(): a drag
    // that starts here never changes page
    lv_obj_add_flag(panel, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(panel, LV_OBJ_FLAG_USER_1);
    GUI_Panel__settings__brightness = panel;

    lv_obj_t* label = GUI_create_label_tr(panel, &defaultsmall_1, GUI_COLOR_WHITE, GUI_STR_BRIGHTNESS);
    lv_obj_set_pos(label, 20, 14);

    strcpy(brightness_text, "--");
    brightness_value = GUI_create_label(panel, &largebold_1, GUI_COLOR_WHITE, brightness_text);
    lv_obj_align(brightness_value, LV_ALIGN_TOP_RIGHT, -20, 13);

    sun_small_style.ring_radius = 4;
    sun_small_style.ray_in = 6;
    sun_small_style.ray_out = 7;
    sun_small_style.width = 2;
    sun_small_style.color = GUI_COLOR_SECONDARY;
    sun_small = create_sun(panel, 20, 53, 20, &sun_small_style);

    sun_large_style.ring_radius = 6;
    sun_large_style.ray_in = 8;
    sun_large_style.ray_out = 11;
    sun_large_style.width = 2;
    sun_large_style.color = GUI_COLOR_WHITE;
    sun_large = create_sun(panel, 414, 49, 28, &sun_large_style);

    // Track x 54-400, 12 px high, centred on y 63. The knob (32 px) stays
    // inside the track: the slider's indicator area is inset by 16 px on
    // both sides, and the cyan start piece fills the inset on the left. The
    // piece reaches 12 px into the indicator (x 54-82, indicator from 70):
    // with 22 px both rounded ends met at x 70-76 and left a notch. Its own
    // rounded end lies under the indicator or, at low values, the knob.
    brightness_track = GUI_create_box(panel, 54, 57, 346, 12, 6, GUI_COLOR_TRACK, LV_OPA_COVER);
    brightness_track_start = GUI_create_box(panel, 54, 57, 28, 12, 6, GUI_COLOR_SUPPLY, LV_OPA_COVER);

    lv_obj_t* slider = lv_slider_create(panel);
    GUI_Slider__settings__brightness = slider;
    lv_obj_set_pos(slider, 54, 57);
    lv_obj_set_size(slider, 346, 12);
    // Never below the minimum: a dark screen by mistake is hard to undo
    lv_slider_set_range(slider, BRIGHTNESS_MIN_PERCENT, 100);
    lv_obj_add_flag(slider, LV_OBJ_FLAG_USER_1);
    lv_obj_set_ext_click_area(slider, 20);

    lv_obj_set_style_bg_opa(slider, LV_OPA_TRANSP, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_left(slider, 16, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_right(slider, 16, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_top(slider, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_bottom(slider, 0, LV_PART_MAIN | LV_STATE_DEFAULT);

    lv_obj_set_style_bg_color(slider, GUI_COLOR_SUPPLY, LV_PART_INDICATOR | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(slider, LV_OPA_COVER, LV_PART_INDICATOR | LV_STATE_DEFAULT);
    lv_obj_set_style_radius(slider, 6, LV_PART_INDICATOR | LV_STATE_DEFAULT);

    // Knob: 12 px (slider height) + 2 x 10 px padding = 32 px
    lv_obj_set_style_bg_color(slider, GUI_COLOR_WHITE, LV_PART_KNOB | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(slider, LV_OPA_COVER, LV_PART_KNOB | LV_STATE_DEFAULT);
    lv_obj_set_style_radius(slider, LV_RADIUS_CIRCLE, LV_PART_KNOB | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_all(slider, 10, LV_PART_KNOB | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(slider, 0, LV_PART_KNOB | LV_STATE_DEFAULT);
    lv_obj_set_style_shadow_width(slider, 0, LV_PART_KNOB | LV_STATE_DEFAULT);
    lv_obj_set_style_transform_width(slider, 0, LV_PART_KNOB | LV_STATE_PRESSED);
    lv_obj_set_style_transform_height(slider, 0, LV_PART_KNOB | LV_STATE_PRESSED);

    lv_obj_add_event_cb(slider, brightness_slider_event_cb, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_add_event_cb(slider, brightness_slider_event_cb, LV_EVENT_RELEASED, NULL);
    lv_obj_add_event_cb(slider, brightness_slider_event_cb, LV_EVENT_PRESS_LOST, NULL);

    brightness_off_text = GUI_create_label_tr(panel, &defaultsmall_1, GUI_COLOR_SECONDARY,
                                              GUI_STR_DIMMING_OFF_NOTE);
    lv_obj_set_pos(brightness_off_text, 20, 54);
    lv_obj_add_flag(brightness_off_text, LV_OBJ_FLAG_HIDDEN);
}

void GUI_settings_init_brightness(void) {
    if (GUI_Screen__settings == NULL) return;

    brightness_off_shown = !screen_dimming_available();
    if (!brightness_off_shown) {
        // A DIMMING_DEFAULT_BRIGHTNESS below the minimum (nothing stored yet)
        // is shown as it is, the knob at the minimum until it is touched
        lv_slider_set_value(GUI_Slider__settings__brightness, screen_get_brightness(), LV_ANIM_OFF);
        show_brightness_value(screen_get_brightness());
        lv_obj_set_style_text_opa(brightness_value, LV_OPA_COVER, LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_obj_remove_flag(GUI_Slider__settings__brightness, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(brightness_track, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(brightness_track_start, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(sun_small, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(sun_large, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(brightness_off_text, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_label_set_text_static(brightness_value, GUI_tr(GUI_STR_OFF));
        lv_obj_set_style_text_opa(brightness_value, OPA_BRIGHTNESS_OFF, LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_obj_add_flag(GUI_Slider__settings__brightness, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(brightness_track, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(brightness_track_start, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(sun_small, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(sun_large, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(brightness_off_text, LV_OBJ_FLAG_HIDDEN);
    }
}

// ----------------------------------------------------------------------------
// Night mode: on/off switch, start and end time (minutes of the day, shown
// as HH:MM, stepped by NIGHT_STEP_MINUTES)
// ----------------------------------------------------------------------------

static void show_night_hours(void) {
    int start = screen_night_start_minute();
    int end = screen_night_end_minute();
    snprintf(night_hour_texts[0], sizeof(night_hour_texts[0]), "%02d:%02d", start / 60, start % 60);
    snprintf(night_hour_texts[1], sizeof(night_hour_texts[1]), "%02d:%02d", end / 60, end % 60);
    lv_label_set_text_static(night_hours[0], night_hour_texts[0]);
    lv_label_set_text_static(night_hours[1], night_hour_texts[1]);
}

// Switch off: captions, times and steppers dimmed, steppers disabled.
// NTM_PERMANENT: the times do not apply, same look, the switch still works.
static void show_night_enabled(void) {
    bool on = screen_night_mode_enabled();
    bool hours_apply = on && !screen_night_mode_permanent();
    lv_opa_t opa = hours_apply ? LV_OPA_COVER : OPA_NIGHT_DISABLED;

    if (on) lv_obj_add_state(night_switch, LV_STATE_CHECKED);
    else lv_obj_remove_state(night_switch, LV_STATE_CHECKED);

    for (int i = 0; i < 2; i++) {
        lv_obj_set_style_opa(night_captions[i], opa, LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_obj_set_style_opa(night_hours[i], opa, LV_PART_MAIN | LV_STATE_DEFAULT);
    }
    for (int i = 0; i < NIGHT_BUTTONS; i++) {
        if (hours_apply) lv_obj_remove_state(night_buttons[i], LV_STATE_DISABLED);
        else lv_obj_add_state(night_buttons[i], LV_STATE_DISABLED);
    }
}

// The switch toggles itself on release (LVGL); a press that became a swipe
// gets no release (lv_indev_wait_release() in the touch callback)
static void night_switch_event_cb(lv_event_t* e) {
    (void)e;
    bool on = lv_obj_has_state(night_switch, LV_STATE_CHECKED);
    screen_set_night_mode_enabled(on);
    show_night_enabled();   // also back to the screen manager's state
    GUI_request_display_refresh();
}

static void night_step_event_cb(lv_event_t* e) {
    lv_obj_t* button = lv_event_get_target_obj(e);
    if (lv_obj_has_state(button, LV_STATE_DISABLED)) return;
    unsigned long now = millis();
    if (now - night_last_step_ms < NIGHT_DEBOUNCE_MS) return;
    night_last_step_ms = now;

    int which = (int)(intptr_t)lv_event_get_user_data(e);
    int delta = (which == NIGHT_START_PLUS || which == NIGHT_END_PLUS) ? 1 : -1;
    int start = screen_night_start_minute();
    int end = screen_night_end_minute();
    // One tap = NIGHT_STEP_MINUTES; a step never makes start equal to end
    // (an empty window)
    if (which == NIGHT_START_MINUS || which == NIGHT_START_PLUS) start = night_step_time(start, delta, end);
    else end = night_step_time(end, delta, start);

    screen_set_night_window((uint16_t)start, (uint16_t)end);
    show_night_hours();
    GUI_request_display_refresh();
}

// Minus or plus sign drawn with boxes, 18 x 4 px (font-independent)
static lv_obj_t* create_night_button(lv_obj_t* panel, int32_t x, int which) {
    lv_obj_t* button = lv_button_create(panel);
    lv_obj_remove_flag(button, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(button, x, NIGHT_STEPPER_Y);
    lv_obj_set_size(button, NIGHT_BUTTON_SIZE, NIGHT_BUTTON_SIZE);
    lv_obj_set_style_radius(button, 12, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(button, GUI_COLOR_TRACK, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(button, LV_OPA_COVER, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_shadow_width(button, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_all(button, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_transform_width(button, 0, LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_set_style_transform_height(button, 0, LV_PART_MAIN | LV_STATE_PRESSED);
    // Disabled: 40 % opacity instead of the theme's grey filter
    lv_obj_set_style_color_filter_opa(button, LV_OPA_TRANSP, LV_PART_MAIN | LV_STATE_DISABLED);
    lv_obj_set_style_opa(button, OPA_NIGHT_DISABLED, LV_PART_MAIN | LV_STATE_DISABLED);
    lv_obj_add_event_cb(button, night_step_event_cb, LV_EVENT_CLICKED, (void*)(intptr_t)which);

    lv_obj_t* bar = GUI_create_box(button, 0, 0, 18, 4, 2, GUI_COLOR_WHITE, LV_OPA_COVER);
    lv_obj_align(bar, LV_ALIGN_CENTER, 0, 0);
    if (which == NIGHT_START_PLUS || which == NIGHT_END_PLUS) {
        bar = GUI_create_box(button, 0, 0, 4, 18, 2, GUI_COLOR_WHITE, LV_OPA_COVER);
        lv_obj_align(bar, LV_ALIGN_CENTER, 0, 0);
    }
    return button;
}

static void create_night_stepper(lv_obj_t* panel, int32_t x, int index, GUI_StringId caption) {
    night_captions[index] = GUI_create_label_tr(panel, &GUI_font_montserrat_14, GUI_COLOR_SECONDARY, caption);
    lv_obj_set_pos(night_captions[index], x, 48);

    night_buttons[index * 2] = create_night_button(panel, x, index * 2);

    strcpy(night_hour_texts[index], "--:--");
    night_hours[index] = GUI_create_label(panel, &font_1, GUI_COLOR_WHITE, night_hour_texts[index]);
    lv_obj_set_width(night_hours[index], NIGHT_HOUR_W);
    lv_obj_set_style_text_align(night_hours[index], LV_TEXT_ALIGN_CENTER, LV_PART_MAIN | LV_STATE_DEFAULT);
    // font_1 line height 26: centred on the 48 px buttons
    lv_obj_set_pos(night_hours[index], x + NIGHT_BUTTON_SIZE, NIGHT_STEPPER_Y + (NIGHT_BUTTON_SIZE - 26) / 2);

    night_buttons[index * 2 + 1] = create_night_button(panel, x + NIGHT_BUTTON_SIZE + NIGHT_HOUR_W, index * 2 + 1);
}

// Not clickable and without LV_OBJ_FLAG_USER_1: a swipe may start anywhere
// here; the touch callback's click-cancel keeps it from toggling or stepping
static void create_night_panel(lv_obj_t* screen) {
    lv_obj_t* panel = GUI_create_box(screen, 9, NIGHT_PANEL_Y, 462, NIGHT_PANEL_H, 20, GUI_COLOR_PANEL, LV_OPA_COVER);

    lv_obj_t* label = GUI_create_label_tr(panel, &defaultsmall_1, GUI_COLOR_WHITE, GUI_STR_NIGHT_MODE);
    lv_obj_set_pos(label, 20, 14);

    night_switch = lv_switch_create(panel);
    lv_obj_set_size(night_switch, 56, 30);
    lv_obj_set_pos(night_switch, 462 - 20 - 56, 9);
    // The theme gives the switch a 120 ms knob animation: nothing drives the
    // LVGL tick here, so it would only play during the next page slide
    lv_obj_set_style_anim_duration(night_switch, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(night_switch, GUI_COLOR_TRACK, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(night_switch, LV_OPA_COVER, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(night_switch, GUI_COLOR_TRACK, LV_PART_INDICATOR | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(night_switch, GUI_COLOR_SUPPLY, LV_PART_INDICATOR | LV_STATE_CHECKED);
    lv_obj_set_style_bg_opa(night_switch, LV_OPA_COVER, LV_PART_INDICATOR | LV_STATE_CHECKED);
    lv_obj_set_style_bg_color(night_switch, GUI_COLOR_WHITE, LV_PART_KNOB | LV_STATE_DEFAULT);
    lv_obj_set_style_outline_width(night_switch, 0, LV_PART_MAIN | LV_STATE_FOCUS_KEY);
    lv_obj_add_event_cb(night_switch, night_switch_event_cb, LV_EVENT_VALUE_CHANGED, NULL);

    create_night_stepper(panel, NIGHT_START_X, 0, GUI_STR_SCREEN_OFF_FROM);
    create_night_stepper(panel, NIGHT_END_X, 1, GUI_STR_UNTIL);
}

void GUI_settings_init_night_mode(void) {
    if (GUI_Screen__settings == NULL) return;
    show_night_hours();
    show_night_enabled();
}

// ----------------------------------------------------------------------------
// Device panel
// ----------------------------------------------------------------------------

#define DEVICE_PANEL_Y      311
#define DEVICE_PANEL_H      160
#define DEVICE_ROW_Y        44     // first row, inside the panel
#define DEVICE_ROW_PITCH    26
#define DEVICE_VALUE_X      150

// A tap: next language on all three screens at once, stored later by main.cpp.
// A press that became a swipe gets no click (click-cancel in the touch callback).
static void lang_button_event_cb(lv_event_t* e) {
    (void)e;
    unsigned long now = millis();
    if (now - lang_last_tap_ms < NIGHT_DEBOUNCE_MS) return;
    lang_last_tap_ms = now;

    GUI_set_lang(GUI_lang_next(GUI_get_lang()));
    GUI_apply_language();   // also this button's text, see GUI_apply_language__settings()
    GUI_request_display_refresh();
    screen_language_changed();
}

// Pill in the track colour, white name, no shadow and no pressed zoom. No
// LV_OBJ_FLAG_USER_1: a swipe may start on it.
static void create_lang_button(lv_obj_t* panel) {
    lv_obj_t* button = lv_button_create(panel);
    lv_obj_remove_flag(button, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(button, LANG_BUTTON_W, LANG_BUTTON_H);
    lv_obj_set_pos(button, 462 - 20 - LANG_BUTTON_W, LANG_BUTTON_Y);
    lv_obj_set_style_radius(button, LANG_BUTTON_H / 2, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(button, GUI_COLOR_TRACK, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(button, LV_OPA_COVER, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_shadow_width(button, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_all(button, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_transform_width(button, 0, LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_set_style_transform_height(button, 0, LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_add_event_cb(button, lang_button_event_cb, LV_EVENT_CLICKED, NULL);

    lang_button_label = GUI_create_label(button, &defaultsmall_1, GUI_COLOR_WHITE, GUI_lang_name(GUI_get_lang()));
    lv_obj_align(lang_button_label, LV_ALIGN_CENTER, 0, 0);
}

// Not clickable and without LV_OBJ_FLAG_USER_1: a swipe may start here
static void create_device_panel(lv_obj_t* screen) {
    lv_obj_t* panel = GUI_create_box(screen, 9, DEVICE_PANEL_Y, 462, DEVICE_PANEL_H, 20, GUI_COLOR_PANEL, LV_OPA_COVER);

    lv_obj_t* label = GUI_create_label_tr(panel, &defaultsmall_1, GUI_COLOR_WHITE, GUI_STR_DEVICE);
    lv_obj_set_pos(label, 20, 14);
    create_lang_button(panel);

    for (int i = 0; i < DEVICE_ROWS; i++) {
        int32_t y = DEVICE_ROW_Y + i * DEVICE_ROW_PITCH;
        if (i == DEVICE_MQTT) label = GUI_create_label(panel, &defaultsmall_1, GUI_COLOR_SECONDARY, "MQTT");
        else label = GUI_create_label_tr(panel, &defaultsmall_1, GUI_COLOR_SECONDARY, device_captions[i]);
        lv_obj_set_pos(label, 20, y);
        strcpy(device_texts[i], "--");
        device_values[i] = GUI_create_label(panel, &defaultsmall_1, GUI_COLOR_WHITE, device_texts[i]);
        lv_obj_set_pos(device_values[i], DEVICE_VALUE_X, y);
    }
}

static bool set_device_text(int row, const char* text) {
    if (strcmp(device_texts[row], text) == 0) return false;
    strncpy(device_texts[row], text, sizeof(device_texts[row]) - 1);
    device_texts[row][sizeof(device_texts[row]) - 1] = '\0';
    lv_label_set_text_static(device_values[row], device_texts[row]);
    return true;
}

// Rows in the current language; true if a text changed
static bool show_device_info(const GUI_DeviceInfo_t* info) {
    char text[32];
    bool changed = set_device_text(DEVICE_FIRMWARE, info->firmware);
    changed |= set_device_text(DEVICE_IP, info->wifi_connected ? info->ip : "--");
    if (info->wifi_connected) snprintf(text, sizeof(text), "%d dBm", info->rssi);
    changed |= set_device_text(DEVICE_WIFI, info->wifi_connected ? text : GUI_tr(GUI_STR_NOT_CONNECTED));
    changed |= set_device_text(DEVICE_MQTT, GUI_tr(info->mqtt_connected ? GUI_STR_CONNECTED : GUI_STR_NOT_CONNECTED));
    return changed;
}

void GUI_update_device_info(const GUI_DeviceInfo_t* info) {
    if (GUI_Screen__settings == NULL || info == NULL) return;

    device_info = *info;
    device_info_known = true;
    if (show_device_info(info) && lv_screen_active() == GUI_Screen__settings) {
        GUI_request_display_refresh();
    }
}

// ----------------------------------------------------------------------------
// Language
// ----------------------------------------------------------------------------

// Texts made from values; the fixed ones are bound (GUI_bind_text)
void GUI_apply_language__settings(void) {
    if (GUI_Screen__settings == NULL) return;
    lv_label_set_text_static(lang_button_label, GUI_lang_name(GUI_get_lang()));
    if (brightness_off_shown) lv_label_set_text_static(brightness_value, GUI_tr(GUI_STR_OFF));
    if (device_info_known) show_device_info(&device_info);
}

// ----------------------------------------------------------------------------
// Screen
// ----------------------------------------------------------------------------

void GUI_initScreen__settings(void) {
    GUI_Screen__settings = lv_obj_create(NULL);
    lv_obj_remove_flag(GUI_Screen__settings, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_style(GUI_Screen__settings, &GUI_Style__class_IjzeXjGNl2hqzr__, LV_PART_MAIN | LV_STATE_DEFAULT);

    GUI_create_header(GUI_Screen__settings, GUI_STR_SETTINGS, GUI_PAGE_SETTINGS);
    create_brightness_panel(GUI_Screen__settings);
    create_night_panel(GUI_Screen__settings);
    create_device_panel(GUI_Screen__settings);
}
