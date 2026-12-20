#include "../../GUI.h"

#include <stdio.h>

// ============================================================================
// Building blocks shared by the performance and settings screens
// ============================================================================

lv_obj_t* GUI_create_box(lv_obj_t* parent, int32_t x, int32_t y, int32_t w, int32_t h,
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

lv_obj_t* GUI_create_label(lv_obj_t* parent, const lv_font_t* font, lv_color_t color, const char* text) {
    lv_obj_t* label = lv_label_create(parent);
    lv_obj_set_style_text_font(label, font, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_color(label, color, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_label_set_text_static(label, text);
    return label;
}

lv_obj_t* GUI_create_row(lv_obj_t* parent, int32_t gap, lv_flex_align_t cross) {
    lv_obj_t* row = GUI_create_box(parent, 0, 0, LV_SIZE_CONTENT, LV_SIZE_CONTENT, 0, GUI_COLOR_PANEL, LV_OPA_TRANSP);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, cross, cross);
    lv_obj_set_style_pad_column(row, gap, LV_PART_MAIN | LV_STATE_DEFAULT);
    return row;
}

lv_obj_t* GUI_create_label_tr(lv_obj_t* parent, const lv_font_t* font, lv_color_t color, GUI_StringId id) {
    lv_obj_t* label = GUI_create_label(parent, font, color, GUI_tr(id));
    GUI_bind_text(label, id);
    return label;
}

void GUI_create_header(lv_obj_t* screen, GUI_StringId title, int page) {
    lv_obj_t* label = GUI_create_label_tr(screen, &largebold_1, GUI_COLOR_WHITE, title);
    lv_obj_set_pos(label, 20, 16);
    // Right-aligned: the last dot ends at x 460
    GUI_create_page_dots(screen, 460 - GUI_PAGE_DOTS_WIDTH, 22, page);
}


// ============================================================================
// Language: labels with a fixed text are registered once at boot and get the
// text of the current language from GUI_apply_language(). Texts made from
// values (filter line, date, mode button, device rows, ...) are redone by
// their owners. No widget is created or deleted; the texts are string
// literals (lv_label_set_text_static, nothing from the LVGL pool).
// ============================================================================

#define GUI_BOUND_TEXTS_MAX   40

typedef struct {
    lv_obj_t* label;
    GUI_StringId id;
} bound_text_t;

static bound_text_t bound_texts[GUI_BOUND_TEXTS_MAX];
static int bound_text_count = 0;

void GUI_bind_text(lv_obj_t* label, GUI_StringId id) {
    if (label == NULL) return;
    lv_label_set_text_static(label, GUI_tr(id));
    if (bound_text_count >= GUI_BOUND_TEXTS_MAX) {
        printf("GUI_bind_text: table full (%d), text %d stays in this language\n", GUI_BOUND_TEXTS_MAX, (int)id);
        return;
    }
    bound_texts[bound_text_count].label = label;
    bound_texts[bound_text_count].id = id;
    bound_text_count++;
}

void GUI_apply_language(void) {
    if (GUI_Screen__screen == NULL) return;  // headless, or before GUI_init()

    for (int i = 0; i < bound_text_count; i++) {
        lv_label_set_text_static(bound_texts[i].label, GUI_tr(bound_texts[i].id));
    }
    GUI_apply_language__screen();
    GUI_apply_language__settings();
    GUI_apply_language__mode_button();
    GUI_request_display_refresh();
}
