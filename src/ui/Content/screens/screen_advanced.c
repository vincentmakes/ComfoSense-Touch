#include "../../GUI.h"

#include <stdio.h>
#include <string.h>

// ============================================================================
// PERFORMANCE SCREEN - reached by swiping left on the main screen
//
// Two fan cards (duty arc, flow, rpm) and a grid of tiles (power, specific
// power, flow balance, bypass, heat recovery, supply air; heat saved now,
// energy used and heat saved this year). Built once at
// start-up and never deleted. Values show "--" until reported;
// GUI_update_fan_data() sets them, whether or not this screen is shown.
//
// Layout: positions and sizes from the constants below, tiles from
// tile_defs[] (reading order). Another row of tiles = TILE_ROWS + 1 and its
// three entries in the table.
//
// Fonts: font_1 has digits, upper case, punctuation and the degree sign but
// no lower case; nothing has a superscript 3, hence "m3/h" and "Wh/m3".
// ============================================================================

// Fan cards, side by side below the header
#define CARD_Y          52
#define CARD_W          225
#define CARD_H          196
#define CARD_RADIUS     20
static const int32_t card_x[2] = { 9, 246 };   // supply, exhaust
// Inside a card: offsets from its top
#define CARD_ARC_Y      30
#define CARD_FLOW_Y     68
#define CARD_UNIT_Y     108
#define CARD_DUTY_Y     138
#define CARD_RPM_Y      170

// Tiles, TILE_ROWS rows of three below the cards
#define TILE_ROWS       3
#define TILE_W          148
#define TILE_H          66
#define TILE_RADIUS     14
#define TILE_Y0         256     // top of the first row (rows at 256, 330, 404)
#define TILE_PITCH_Y    74      // row to row
#define TILE_LABEL_Y    8       // inside a tile
#define TILE_VALUE_Y    30
#define TILE_INNER_W    (TILE_W - 2 * 10)   // value + unit clip here (unit first)
#define TILE_CAPTION_W  (TILE_W - 10 - 4)   // caption: 10 px from the left, may end 4 px before the right edge (134 px)
static const int32_t tile_x[3] = { 9, 166, 323 };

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

// Tiles in reading order: left to right, then top to bottom
enum {
    TILE_POWER,
    TILE_SPECIFIC_POWER,
    TILE_FLOW_BALANCE,
    TILE_BYPASS,
    TILE_HEAT_RECOVERY,
    TILE_SUPPLY_AIR,
    TILE_HEAT_SAVED,
    TILE_ENERGY_YTD,
    TILE_HEAT_SAVED_YTD,
    TILE_COUNT
};

typedef struct {
    GUI_StringId caption;
    const char* unit;       // NULL: the value text carries its unit
    bool unit_translated;   // the unit is a text of the word list: unit_id
    GUI_StringId unit_id;
} tile_def_t;

static const tile_def_t tile_defs[TILE_COUNT] = {
    [TILE_POWER]          = { GUI_STR_POWER,           "W",     false, 0 },
    [TILE_SPECIFIC_POWER] = { GUI_STR_SPECIFIC_POWER,  "Wh/m3", false, 0 },
    [TILE_FLOW_BALANCE]   = { GUI_STR_FLOW_BALANCE,    "%",     false, 0 },
    [TILE_BYPASS]         = { GUI_STR_BYPASS,          NULL,    true,  GUI_STR_UNIT_OPEN },
    [TILE_HEAT_RECOVERY]  = { GUI_STR_HEAT_RECOVERY,   "%",     false, 0 },
    [TILE_SUPPLY_AIR]     = { GUI_STR_SUPPLY_AIR_TEMP, NULL,    false, 0 },
    [TILE_HEAT_SAVED]     = { GUI_STR_AVOIDED_HEATING, "W",     false, 0 },
    [TILE_ENERGY_YTD]     = { GUI_STR_USED_YEAR,       "kWh",   false, 0 },
    [TILE_HEAT_SAVED_YTD] = { GUI_STR_AVOIDED_YEAR,    "kWh",   false, 0 },
};

_Static_assert(TILE_COUNT == 3 * TILE_ROWS, "tile_defs[] must fill TILE_ROWS rows of three");

static fan_card_t supply_card;
static fan_card_t exhaust_card;
static tile_t tiles[TILE_COUNT];

// ----------------------------------------------------------------------------
// Building blocks
// ----------------------------------------------------------------------------

// Fan card: title, duty arc, flow, m3/h, duty %, rpm
static void create_fan_card(fan_card_t* card, int32_t x, GUI_StringId title, lv_color_t color) {
    lv_obj_t* panel = GUI_create_box(GUI_Screen__advanced, x, CARD_Y, CARD_W, CARD_H, CARD_RADIUS,
                                     GUI_COLOR_PANEL, LV_OPA_COVER);

    lv_obj_t* label = GUI_create_label_tr(panel, &defaultsmall_1, color, title);
    lv_obj_set_pos(label, 16, 12);

    card->arc = lv_arc_create(panel);
    lv_obj_set_pos(card->arc, 44, CARD_ARC_Y);
    lv_obj_set_size(card->arc, 136, 136);
    lv_obj_remove_style(card->arc, NULL, LV_PART_KNOB);
    lv_obj_remove_flag(card->arc, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(card->arc, LV_OBJ_FLAG_SCROLLABLE);
    lv_arc_set_rotation(card->arc, 0);
    lv_arc_set_bg_angles(card->arc, 135, 45);
    lv_arc_set_range(card->arc, 0, 100);
    lv_arc_set_value(card->arc, 0);
    lv_obj_set_style_pad_all(card->arc, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_arc_width(card->arc, 12, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_arc_color(card->arc, GUI_COLOR_TRACK, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_arc_rounded(card->arc, true, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_all(card->arc, 0, LV_PART_INDICATOR | LV_STATE_DEFAULT);
    lv_obj_set_style_arc_width(card->arc, 12, LV_PART_INDICATOR | LV_STATE_DEFAULT);
    lv_obj_set_style_arc_color(card->arc, color, LV_PART_INDICATOR | LV_STATE_DEFAULT);
    lv_obj_set_style_arc_rounded(card->arc, true, LV_PART_INDICATOR | LV_STATE_DEFAULT);

    strcpy(card->flow_text, NO_VALUE);
    card->flow = GUI_create_label(panel, &lv_font_montserrat_36, GUI_COLOR_WHITE, card->flow_text);
    lv_obj_align(card->flow, LV_ALIGN_TOP_MID, 0, CARD_FLOW_Y);

    label = GUI_create_label(panel, &defaultsmall_1, GUI_COLOR_SECONDARY, "m3/h");
    lv_obj_align(label, LV_ALIGN_TOP_MID, 0, CARD_UNIT_Y);

    strcpy(card->duty_text, NO_VALUE);
    card->duty = GUI_create_label(panel, &defaultsmall_1, color, card->duty_text);
    lv_obj_align(card->duty, LV_ALIGN_TOP_MID, 0, CARD_DUTY_Y);

    lv_obj_t* row = GUI_create_row(panel, 4, LV_FLEX_ALIGN_START);
    lv_obj_align(row, LV_ALIGN_TOP_MID, 0, CARD_RPM_Y);
    strcpy(card->rpm_text, NO_VALUE);
    card->rpm = GUI_create_label(row, &defaultsmall_1, GUI_COLOR_WHITE, card->rpm_text);
    GUI_create_label(row, &defaultsmall_1, GUI_COLOR_SECONDARY, "rpm");
}

// Tile: caption, value in font_1, unit on the value's baseline
static void create_tile(tile_t* tile, int32_t x, int32_t y, const tile_def_t* def) {
    lv_obj_t* panel = GUI_create_box(GUI_Screen__advanced, x, y, TILE_W, TILE_H, TILE_RADIUS,
                                     GUI_COLOR_PANEL, LV_OPA_COVER);

    lv_obj_t* label = GUI_create_label_tr(panel, &GUI_font_montserrat_14, GUI_COLOR_SECONDARY, def->caption);
    lv_obj_set_pos(label, 10, TILE_LABEL_Y);
    // Fixed slot: one line, a text longer than the slot is cut at its end and
    // never draws outside the tile (the renderer's fit check keeps them shorter)
    lv_label_set_long_mode(label, LV_LABEL_LONG_CLIP);
    lv_obj_set_width(label, TILE_CAPTION_W);

    // Bottoms aligned; the unit's 2 px bottom padding puts both on one
    // baseline (font_1: 5 px below the baseline, defaultsmall_1: 3 px)
    // Never wider than the tile's inner width: a long value pushes the unit
    // out, where the row clips it; the number comes first and stays whole
    lv_obj_t* row = GUI_create_row(panel, 5, LV_FLEX_ALIGN_END);
    lv_obj_set_pos(row, 10, TILE_VALUE_Y);
    lv_obj_set_style_max_width(row, TILE_INNER_W, LV_PART_MAIN | LV_STATE_DEFAULT);
    strcpy(tile->text, NO_VALUE);
    tile->value = GUI_create_label(row, &font_1, GUI_COLOR_WHITE, tile->text);
    if (def->unit != NULL || def->unit_translated) {
        if (def->unit_translated) label = GUI_create_label_tr(row, &defaultsmall_1, GUI_COLOR_SECONDARY, def->unit_id);
        else label = GUI_create_label(row, &defaultsmall_1, GUI_COLOR_SECONDARY, def->unit);
        lv_obj_set_style_pad_bottom(label, 2, LV_PART_MAIN | LV_STATE_DEFAULT);
    }
}

// ----------------------------------------------------------------------------
// Screen
// ----------------------------------------------------------------------------

void GUI_initScreen__advanced(void) {
    GUI_Screen__advanced = lv_obj_create(NULL);
    lv_obj_remove_flag(GUI_Screen__advanced, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_style(GUI_Screen__advanced, &GUI_Style__class_IjzeXjGNl2hqzr__, LV_PART_MAIN | LV_STATE_DEFAULT);

    GUI_create_header(GUI_Screen__advanced, GUI_STR_PERFORMANCE, GUI_PAGE_ADVANCED);

    create_fan_card(&supply_card, card_x[0], GUI_STR_FAN_SUPPLY, GUI_COLOR_SUPPLY);
    create_fan_card(&exhaust_card, card_x[1], GUI_STR_FAN_EXTRACT, GUI_COLOR_EXHAUST);

    for (int i = 0; i < TILE_COUNT; i++) {
        create_tile(&tiles[i], tile_x[i % 3], TILE_Y0 + (i / 3) * TILE_PITCH_Y, &tile_defs[i]);
    }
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

    snprintf(text, sizeof(text), "%d", (int)d->heat_saved);
    changed |= update_tile(TILE_HEAT_SAVED, (d->valid & GUI_FAN_HEAT_SAVED) != 0, text);

    snprintf(text, sizeof(text), "%d", (int)d->energy_used_ytd);
    changed |= update_tile(TILE_ENERGY_YTD, (d->valid & GUI_FAN_ENERGY_YTD) != 0, text);

    snprintf(text, sizeof(text), "%d", (int)d->heat_saved_ytd);
    changed |= update_tile(TILE_HEAT_SAVED_YTD, (d->valid & GUI_FAN_HEAT_SAVED_YTD) != 0, text);

    // Widgets of a hidden screen are drawn when it is loaded
    if (changed && lv_screen_active() == GUI_Screen__advanced) {
        GUI_request_display_refresh();
    }
}
