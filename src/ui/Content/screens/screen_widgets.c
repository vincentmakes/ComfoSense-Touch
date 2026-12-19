#include "../../GUI.h"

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

void GUI_create_header(lv_obj_t* screen, const char* title, int page) {
    lv_obj_t* label = GUI_create_label(screen, &largebold_1, GUI_COLOR_WHITE, title);
    lv_obj_set_pos(label, 20, 16);
    // Right-aligned: the last dot ends at x 460
    GUI_create_page_dots(screen, 460 - GUI_PAGE_DOTS_WIDTH, 22, page);
}
