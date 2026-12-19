#include "../../GUI.h"

#include <Arduino.h>
#include <stdio.h>
#include <string.h>

// ============================================================================
// PERFORMANCE SCREEN - reached by swiping left on the main screen
//
// Two fan cards (duty arc, flow, rpm), six tiles (power, specific power, flow
// balance, bypass, heat recovery, supply air) and the brightness slider.
// Built once at start-up and never deleted. Values show "--" until reported;
// GUI_update_fan_data() sets them, whether or not this screen is shown.
//
// Fonts: font_1 has digits, upper case, punctuation and the degree sign but
// no lower case; nothing has a superscript 3, hence "m3/h" and "Wh/m3".
// ============================================================================

#define COLOR_PANEL      lv_color_make(0, 33, 56)
#define COLOR_TRACK      lv_color_make(10, 58, 92)
#define COLOR_SUPPLY     lv_color_make(0, 199, 255)
#define COLOR_EXHAUST    lv_color_make(255, 200, 2)
#define COLOR_SECONDARY  lv_color_make(163, 224, 255)
#define COLOR_WHITE      lv_color_make(255, 255, 255)

#define OPA_DOT_INACTIVE      89    // 35 %
#define OPA_BRIGHTNESS_OFF    178   // 70 %

#define BRIGHTNESS_APPLY_MS   40    // live brightness while dragging, at most this often

static const char* const NO_VALUE = "--";

typedef struct {
    lv_obj_t* arc;
    lv_obj_t* flow;
    lv_obj_t* duty;
    lv_obj_t* rpm;
    char flow_text[8];
    char duty_text[8];
    char rpm_text[8];
} fan_card_t;

typedef struct {
    lv_obj_t* value;
    char text[12];
} tile_t;

enum {
    TILE_POWER,
    TILE_SPECIFIC_POWER,
    TILE_FLOW_BALANCE,
    TILE_BYPASS,
    TILE_HEAT_RECOVERY,
    TILE_SUPPLY_AIR,
    TILE_COUNT
};

static fan_card_t supply_card;
static fan_card_t exhaust_card;
static tile_t tiles[TILE_COUNT];

static lv_obj_t* brightness_value;
static lv_obj_t* brightness_off_text;
static lv_obj_t* brightness_track;
static lv_obj_t* brightness_track_start;
static lv_obj_t* sun_small;
static lv_obj_t* sun_large;
static char brightness_text[8];
static unsigned long brightness_applied_ms;

// ----------------------------------------------------------------------------
// Building blocks
// ----------------------------------------------------------------------------

// Plain rectangle without the theme's card padding, border and shadow
static lv_obj_t* create_box(lv_obj_t* parent, int32_t x, int32_t y, int32_t w, int32_t h,
                            int32_t radius, lv_color_t color, lv_opa_t opa) {
    lv_obj_t* obj = lv_obj_create(parent);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_size(obj, w, h);
    lv_obj_set_style_radius(obj, radius, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(obj, color, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(obj, opa, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(obj, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_shadow_width(obj, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_outline_width(obj, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_all(obj, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    return obj;
}

static lv_obj_t* create_label(lv_obj_t* parent, const lv_font_t* font, lv_color_t color, const char* text) {
    lv_obj_t* label = lv_label_create(parent);
    lv_obj_set_style_text_font(label, font, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_color(label, color, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_label_set_text_static(label, text);
    return label;
}

// Transparent row that sizes to its children, laid out left to right
static lv_obj_t* create_row(lv_obj_t* parent, int32_t gap, lv_flex_align_t cross) {
    lv_obj_t* row = create_box(parent, 0, 0, LV_SIZE_CONTENT, LV_SIZE_CONTENT, 0, COLOR_PANEL, LV_OPA_TRANSP);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, cross, cross);
    lv_obj_set_style_pad_column(row, gap, LV_PART_MAIN | LV_STATE_DEFAULT);
    return row;
}

// Page indicator: two 8 px dots, `active` (0 or 1) at full opacity
void GUI_create_page_dots(lv_obj_t* parent, int32_t x, int32_t y, int active) {
    for (int i = 0; i < 2; i++) {
        create_box(parent, x + 16 * i, y, 8, 8, LV_RADIUS_CIRCLE, COLOR_WHITE,
                   i == active ? LV_OPA_COVER : OPA_DOT_INACTIVE);
    }
}

// Sun icon drawn with lines and an arc (no image asset): a ring and 8 rays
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
    lv_obj_t* sun = create_box(parent, x, y, size, size, 0, COLOR_PANEL, LV_OPA_TRANSP);
    lv_obj_add_event_cb(sun, sun_draw_cb, LV_EVENT_DRAW_MAIN, style);
    return sun;
}

// Fan card: title, duty arc, flow, m3/h, duty %, rpm
static void create_fan_card(fan_card_t* card, int32_t x, const char* title, lv_color_t color) {
    lv_obj_t* panel = create_box(GUI_Screen__advanced, x, 52, 225, 188, 20, COLOR_PANEL, LV_OPA_COVER);

    lv_obj_t* label = create_label(panel, &defaultsmall_1, color, title);
    lv_obj_set_pos(label, 16, 12);

    card->arc = lv_arc_create(panel);
    lv_obj_set_pos(card->arc, 44, 26);
    lv_obj_set_size(card->arc, 136, 136);
    lv_obj_remove_style(card->arc, NULL, LV_PART_KNOB);
    lv_obj_remove_flag(card->arc, LV_OBJ_FLAG_CLICKABLE);
    lv_arc_set_rotation(card->arc, 0);
    lv_arc_set_bg_angles(card->arc, 135, 45);
    lv_arc_set_range(card->arc, 0, 100);
    lv_arc_set_value(card->arc, 0);
    lv_obj_set_style_pad_all(card->arc, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_arc_width(card->arc, 12, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_arc_color(card->arc, COLOR_TRACK, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_arc_rounded(card->arc, true, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_all(card->arc, 0, LV_PART_INDICATOR | LV_STATE_DEFAULT);
    lv_obj_set_style_arc_width(card->arc, 12, LV_PART_INDICATOR | LV_STATE_DEFAULT);
    lv_obj_set_style_arc_color(card->arc, color, LV_PART_INDICATOR | LV_STATE_DEFAULT);
    lv_obj_set_style_arc_rounded(card->arc, true, LV_PART_INDICATOR | LV_STATE_DEFAULT);

    strcpy(card->flow_text, NO_VALUE);
    card->flow = create_label(panel, &lv_font_montserrat_36, COLOR_WHITE, card->flow_text);
    lv_obj_align(card->flow, LV_ALIGN_TOP_MID, 0, 64);

    label = create_label(panel, &defaultsmall_1, COLOR_SECONDARY, "m3/h");
    lv_obj_align(label, LV_ALIGN_TOP_MID, 0, 104);

    strcpy(card->duty_text, NO_VALUE);
    card->duty = create_label(panel, &defaultsmall_1, color, card->duty_text);
    lv_obj_align(card->duty, LV_ALIGN_TOP_MID, 0, 134);

    lv_obj_t* row = create_row(panel, 4, LV_FLEX_ALIGN_START);
    lv_obj_align(row, LV_ALIGN_TOP_MID, 0, 164);
    strcpy(card->rpm_text, NO_VALUE);
    card->rpm = create_label(row, &defaultsmall_1, COLOR_WHITE, card->rpm_text);
    create_label(row, &defaultsmall_1, COLOR_SECONDARY, "rpm");
}

// Tile: caption, value in font_1, unit on the value's baseline
static void create_tile(tile_t* tile, int32_t x, int32_t y, const char* caption, const char* unit) {
    lv_obj_t* panel = create_box(GUI_Screen__advanced, x, y, 148, 54, 14, COLOR_PANEL, LV_OPA_COVER);

    lv_obj_t* label = create_label(panel, &lv_font_montserrat_14, COLOR_SECONDARY, caption);
    lv_obj_set_pos(label, 10, 6);

    // Bottoms aligned; the unit's 2 px bottom padding puts both on one
    // baseline (font_1: 5 px below the baseline, defaultsmall_1: 3 px)
    lv_obj_t* row = create_row(panel, 5, LV_FLEX_ALIGN_END);
    lv_obj_set_pos(row, 10, 23);
    strcpy(tile->text, NO_VALUE);
    tile->value = create_label(row, &font_1, COLOR_WHITE, tile->text);
    if (unit != NULL) {
        label = create_label(row, &defaultsmall_1, COLOR_SECONDARY, unit);
        lv_obj_set_style_pad_bottom(label, 2, LV_PART_MAIN | LV_STATE_DEFAULT);
    }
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
    int32_t value = lv_slider_get_value(GUI_Slider__advanced__brightness);

    if (code == LV_EVENT_VALUE_CHANGED) {
        show_brightness_value(value);
        unsigned long now = millis();
        if (now - brightness_applied_ms >= BRIGHTNESS_APPLY_MS) {
            brightness_applied_ms = now;
            screen_set_brightness((uint8_t)value);
        }
        GUI_request_display_refresh();
    } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        screen_set_brightness((uint8_t)value);
        screen_save_brightness();
        GUI_request_display_refresh();
    }
}

static void create_brightness_panel(void) {
    lv_obj_t* panel = create_box(GUI_Screen__advanced, 9, 372, 462, 99, 20, COLOR_PANEL, LV_OPA_COVER);
    // Clickable so a press on it is found by GUI_swipe_blocked_at(): a drag
    // that starts here never changes page
    lv_obj_add_flag(panel, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(panel, LV_OBJ_FLAG_USER_1);
    GUI_Panel__advanced__brightness = panel;

    lv_obj_t* label = create_label(panel, &defaultsmall_1, COLOR_WHITE, "BRIGHTNESS");
    lv_obj_set_pos(label, 20, 14);

    strcpy(brightness_text, NO_VALUE);
    brightness_value = create_label(panel, &largebold_1, COLOR_WHITE, brightness_text);
    lv_obj_align(brightness_value, LV_ALIGN_TOP_RIGHT, -20, 13);

    sun_small_style.ring_radius = 4;
    sun_small_style.ray_in = 6;
    sun_small_style.ray_out = 7;
    sun_small_style.width = 2;
    sun_small_style.color = COLOR_SECONDARY;
    sun_small = create_sun(panel, 20, 53, 20, &sun_small_style);

    sun_large_style.ring_radius = 6;
    sun_large_style.ray_in = 8;
    sun_large_style.ray_out = 11;
    sun_large_style.width = 2;
    sun_large_style.color = COLOR_WHITE;
    sun_large = create_sun(panel, 414, 49, 28, &sun_large_style);

    // Track x 54-400, 12 px high, centred on y 63. The knob (32 px) stays
    // inside the track: the slider's indicator area is inset by 16 px on
    // both sides, and the cyan start piece fills the inset on the left.
    brightness_track = create_box(panel, 54, 57, 346, 12, 6, COLOR_TRACK, LV_OPA_COVER);
    brightness_track_start = create_box(panel, 54, 57, 22, 12, 6, COLOR_SUPPLY, LV_OPA_COVER);

    lv_obj_t* slider = lv_slider_create(panel);
    GUI_Slider__advanced__brightness = slider;
    lv_obj_set_pos(slider, 54, 57);
    lv_obj_set_size(slider, 346, 12);
    lv_slider_set_range(slider, 0, 100);
    lv_obj_add_flag(slider, LV_OBJ_FLAG_USER_1);
    lv_obj_set_ext_click_area(slider, 20);

    lv_obj_set_style_bg_opa(slider, LV_OPA_TRANSP, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_left(slider, 16, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_right(slider, 16, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_top(slider, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_bottom(slider, 0, LV_PART_MAIN | LV_STATE_DEFAULT);

    lv_obj_set_style_bg_color(slider, COLOR_SUPPLY, LV_PART_INDICATOR | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(slider, LV_OPA_COVER, LV_PART_INDICATOR | LV_STATE_DEFAULT);
    lv_obj_set_style_radius(slider, 6, LV_PART_INDICATOR | LV_STATE_DEFAULT);

    // Knob: 12 px (slider height) + 2 x 10 px padding = 32 px
    lv_obj_set_style_bg_color(slider, COLOR_WHITE, LV_PART_KNOB | LV_STATE_DEFAULT);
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

    brightness_off_text = create_label(panel, &defaultsmall_1, COLOR_SECONDARY,
                                       "Dimming is switched off in secrets.h");
    lv_obj_set_pos(brightness_off_text, 20, 54);
    lv_obj_add_flag(brightness_off_text, LV_OBJ_FLAG_HIDDEN);
}

void GUI_advanced_init_brightness(void) {
    if (GUI_Screen__advanced == NULL) return;

    if (screen_dimming_available()) {
        lv_slider_set_value(GUI_Slider__advanced__brightness, screen_get_brightness(), LV_ANIM_OFF);
        show_brightness_value(lv_slider_get_value(GUI_Slider__advanced__brightness));
        lv_obj_set_style_text_opa(brightness_value, LV_OPA_COVER, LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_obj_remove_flag(GUI_Slider__advanced__brightness, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(brightness_track, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(brightness_track_start, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(sun_small, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(sun_large, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(brightness_off_text, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_label_set_text_static(brightness_value, "OFF");
        lv_obj_set_style_text_opa(brightness_value, OPA_BRIGHTNESS_OFF, LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_obj_add_flag(GUI_Slider__advanced__brightness, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(brightness_track, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(brightness_track_start, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(sun_small, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(sun_large, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(brightness_off_text, LV_OBJ_FLAG_HIDDEN);
    }
}

// ----------------------------------------------------------------------------
// Screen
// ----------------------------------------------------------------------------

void GUI_initScreen__advanced(void) {
    GUI_Screen__advanced = lv_obj_create(NULL);
    lv_obj_remove_flag(GUI_Screen__advanced, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_style(GUI_Screen__advanced, &GUI_Style__class_IjzeXjGNl2hqzr__, LV_PART_MAIN | LV_STATE_DEFAULT);

    lv_obj_t* title = create_label(GUI_Screen__advanced, &largebold_1, COLOR_WHITE, "PERFORMANCE");
    lv_obj_set_pos(title, 20, 16);
    GUI_create_page_dots(GUI_Screen__advanced, 436, 22, 1);

    create_fan_card(&supply_card, 9, "SUPPLY", COLOR_SUPPLY);
    create_fan_card(&exhaust_card, 246, "EXHAUST", COLOR_EXHAUST);

    create_tile(&tiles[TILE_POWER],          9,   248, "POWER",          "W");
    create_tile(&tiles[TILE_SPECIFIC_POWER], 166, 248, "SPECIFIC POWER", "Wh/m3");
    create_tile(&tiles[TILE_FLOW_BALANCE],   323, 248, "FLOW BALANCE",   "%");
    create_tile(&tiles[TILE_BYPASS],         9,   310, "BYPASS",         "% open");
    create_tile(&tiles[TILE_HEAT_RECOVERY],  166, 310, "HEAT RECOVERY",  "%");
    create_tile(&tiles[TILE_SUPPLY_AIR],     323, 310, "SUPPLY AIR",     NULL);

    create_brightness_panel();
}

// ----------------------------------------------------------------------------
// Values
// ----------------------------------------------------------------------------

// Sets the label to `text` (kept in `buf`) only if it changed
static bool set_text(lv_obj_t* label, char* buf, size_t size, const char* text) {
    if (strcmp(buf, text) == 0) return false;
    strncpy(buf, text, size - 1);
    buf[size - 1] = '\0';
    lv_label_set_text_static(label, buf);
    return true;
}

static bool update_card(fan_card_t* card, bool duty_ok, int32_t duty,
                        bool flow_ok, int32_t flow, bool rpm_ok, int32_t rpm) {
    char text[12];
    bool changed = false;

    int32_t arc_value = duty_ok ? duty : 0;
    if (lv_arc_get_value(card->arc) != arc_value) {
        lv_arc_set_value(card->arc, arc_value);
        changed = true;
    }

    if (flow_ok) snprintf(text, sizeof(text), "%d", (int)flow);
    changed |= set_text(card->flow, card->flow_text, sizeof(card->flow_text), flow_ok ? text : NO_VALUE);

    if (duty_ok) snprintf(text, sizeof(text), "%d %%", (int)duty);
    changed |= set_text(card->duty, card->duty_text, sizeof(card->duty_text), duty_ok ? text : NO_VALUE);

    if (rpm_ok) snprintf(text, sizeof(text), "%d", (int)rpm);
    changed |= set_text(card->rpm, card->rpm_text, sizeof(card->rpm_text), rpm_ok ? text : NO_VALUE);

    return changed;
}

static bool update_tile(int tile, bool ok, const char* text) {
    return set_text(tiles[tile].value, tiles[tile].text, sizeof(tiles[tile].text), ok ? text : NO_VALUE);
}

void GUI_update_fan_data(const GUI_FanData_t* d) {
    if (GUI_Screen__advanced == NULL || d == NULL) return;

    char text[16];
    bool changed = false;

    changed |= update_card(&supply_card,
                           (d->valid & GUI_FAN_SUPPLY_DUTY) != 0, d->supply_duty,
                           (d->valid & GUI_FAN_SUPPLY_FLOW) != 0, d->supply_flow,
                           (d->valid & GUI_FAN_SUPPLY_RPM) != 0, d->supply_rpm);
    changed |= update_card(&exhaust_card,
                           (d->valid & GUI_FAN_EXHAUST_DUTY) != 0, d->exhaust_duty,
                           (d->valid & GUI_FAN_EXHAUST_FLOW) != 0, d->exhaust_flow,
                           (d->valid & GUI_FAN_EXHAUST_RPM) != 0, d->exhaust_rpm);

    snprintf(text, sizeof(text), "%d", (int)d->power);
    changed |= update_tile(TILE_POWER, (d->valid & GUI_FAN_POWER) != 0, text);

    snprintf(text, sizeof(text), "%.2f", (double)d->specific_power);
    changed |= update_tile(TILE_SPECIFIC_POWER, (d->valid & GUI_FAN_SPECIFIC_POWER) != 0, text);

    if (d->flow_balance == 0) snprintf(text, sizeof(text), "0");
    else snprintf(text, sizeof(text), "%+d", (int)d->flow_balance);
    changed |= update_tile(TILE_FLOW_BALANCE, (d->valid & GUI_FAN_FLOW_BALANCE) != 0, text);

    snprintf(text, sizeof(text), "%d", (int)d->bypass_open);
    changed |= update_tile(TILE_BYPASS, (d->valid & GUI_FAN_BYPASS) != 0, text);

    snprintf(text, sizeof(text), "%d", (int)d->heat_recovery);
    changed |= update_tile(TILE_HEAT_RECOVERY, (d->valid & GUI_FAN_HEAT_RECOVERY) != 0, text);

    float temp = d->supply_air_temp;
    if (temp > -0.05f && temp < 0.05f) temp = 0.0f;  // no "-0.0"
    snprintf(text, sizeof(text), "%.1f°C", (double)temp);
    changed |= update_tile(TILE_SUPPLY_AIR, (d->valid & GUI_FAN_SUPPLY_TEMP) != 0, text);

    // Widgets of a hidden screen are drawn when it is loaded
    if (changed && lv_screen_active() == GUI_Screen__advanced) {
        GUI_request_display_refresh();
    }
}
