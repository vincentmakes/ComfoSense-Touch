#include "../../GUI.h"

#include <stdio.h>
#include <string.h>

// ============================================================================
// Wi-Fi icon: a dot and three arcs around a common centre, drawn with the
// geometry of the former 100 x 100 image shown at scale 150/256 (same place
// and size on screen). Lit = full white, dim = 30 %.
// ============================================================================

#define WIFI_ICON_W        52      // object, in the top panel
#define WIFI_ICON_H        40
#define WIFI_ARC_CX        26      // arc centre, from the object's top left
#define WIFI_ARC_CY        37
#define WIFI_ARC_WIDTH     4
#define WIFI_ARC_START     228     // degrees, 0 = right, clockwise: 270 = up
#define WIFI_ARC_END       312
#define WIFI_DOT_X         22      // dot: 8 x 8 circle at this top left
#define WIFI_DOT_Y         31
#define WIFI_DOT_SIZE      8
#define WIFI_OPA_DIM       77      // 30 %

static const uint16_t wifi_arc_radius[3] = { 15, 25, 35 };   // outer radius, inner to outer arc
static int wifi_level = -1;       // -1 not connected, 0-3 arcs lit

static void wifi_icon_draw_cb( lv_event_t* e ) {
    lv_obj_t* obj = lv_event_get_target_obj( e );
    lv_layer_t* layer = lv_event_get_layer( e );
    lv_area_t a;
    lv_obj_get_coords( obj, &a );

    lv_draw_rect_dsc_t dot;
    lv_draw_rect_dsc_init( &dot );
    dot.bg_color = lv_color_white();
    dot.bg_opa = wifi_level >= 0 ? LV_OPA_COVER : WIFI_OPA_DIM;
    dot.radius = LV_RADIUS_CIRCLE;
    lv_area_t d;
    d.x1 = a.x1 + WIFI_DOT_X;
    d.y1 = a.y1 + WIFI_DOT_Y;
    d.x2 = d.x1 + WIFI_DOT_SIZE - 1;
    d.y2 = d.y1 + WIFI_DOT_SIZE - 1;
    lv_draw_rect( layer, &dot, &d );

    lv_draw_arc_dsc_t arc;
    lv_draw_arc_dsc_init( &arc );
    arc.color = lv_color_white();
    arc.width = WIFI_ARC_WIDTH;
    arc.rounded = 1;
    arc.center.x = a.x1 + WIFI_ARC_CX;
    arc.center.y = a.y1 + WIFI_ARC_CY;
    arc.start_angle = WIFI_ARC_START;
    arc.end_angle = WIFI_ARC_END;
    for ( int i = 0; i < 3; i++ ) {
        arc.radius = wifi_arc_radius[i];
        arc.opa = wifi_level > i ? LV_OPA_COVER : WIFI_OPA_DIM;
        lv_draw_arc( layer, &arc );
    }
}

void GUI_init_wifi_icon( lv_obj_t* obj ) {
    lv_obj_remove_style_all( obj );                 // no background, border or padding
    lv_obj_remove_flag( obj, LV_OBJ_FLAG_CLICKABLE );
    lv_obj_remove_flag( obj, LV_OBJ_FLAG_SCROLLABLE );
    lv_obj_set_align( obj, LV_ALIGN_CENTER );
    lv_obj_set_pos( obj, -60, -2 );               // x 153-204, y 21-60 on screen
    lv_obj_set_size( obj, WIFI_ICON_W, WIFI_ICON_H );
    lv_obj_add_event_cb( obj, wifi_icon_draw_cb, LV_EVENT_DRAW_MAIN, NULL );
}

bool GUI_set_wifi_level( int level ) {
    if ( level < -1 ) level = -1;
    if ( level > 3 ) level = 3;
    if ( level == wifi_level ) return false;
    wifi_level = level;
    if ( GUI_Image__screen__wifi != NULL ) lv_obj_invalidate( GUI_Image__screen__wifi );
    return true;
}

// ============================================================================
// Clock right of the mode button, as on the unit's own display: a speed set by
// hand in auto mode, which the unit ends by itself. A ring and two hands
// (12 and 3 o'clock).
// ============================================================================

#define MODE_CLOCK_X       144     // object, on the screen
#define MODE_CLOCK_Y       97      // centre y 109, as the mode button's
#define MODE_CLOCK_SIZE    24      // even, as the ring LVGL draws (radius 12)
#define MODE_CLOCK_RING    3
#define MODE_CLOCK_HAND    2       // even too: centred in the ring
#define MODE_CLOCK_HAND_V  7       // length from the centre, up
#define MODE_CLOCK_HAND_H  5       // ... to the right

static void mode_clock_draw_cb( lv_event_t* e ) {
    lv_obj_t* obj = lv_event_get_target_obj( e );
    lv_layer_t* layer = lv_event_get_layer( e );
    lv_area_t a;
    lv_obj_get_coords( obj, &a );
    int32_t cx = a.x1 + MODE_CLOCK_SIZE / 2;
    int32_t cy = a.y1 + MODE_CLOCK_SIZE / 2;

    lv_draw_arc_dsc_t ring;
    lv_draw_arc_dsc_init( &ring );
    ring.color = lv_color_white();
    ring.width = MODE_CLOCK_RING;
    ring.center.x = cx;
    ring.center.y = cy;
    ring.radius = MODE_CLOCK_SIZE / 2;
    ring.start_angle = 0;
    ring.end_angle = 360;
    lv_draw_arc( layer, &ring );

    lv_draw_line_dsc_t hand;
    lv_draw_line_dsc_init( &hand );
    hand.color = lv_color_white();
    hand.width = MODE_CLOCK_HAND;
    hand.round_start = 1;
    hand.round_end = 1;
    hand.p1.x = cx;
    hand.p1.y = cy;
    hand.p2.x = cx;
    hand.p2.y = cy - MODE_CLOCK_HAND_V;
    lv_draw_line( layer, &hand );
    hand.p2.x = cx + MODE_CLOCK_HAND_H;
    hand.p2.y = cy;
    lv_draw_line( layer, &hand );
}

static void init_mode_clock( lv_obj_t* obj ) {
    lv_obj_remove_style_all( obj );                 // no background, border or padding
    lv_obj_remove_flag( obj, LV_OBJ_FLAG_CLICKABLE );
    lv_obj_remove_flag( obj, LV_OBJ_FLAG_SCROLLABLE );
    lv_obj_add_flag( obj, LV_OBJ_FLAG_HIDDEN );
    lv_obj_set_pos( obj, MODE_CLOCK_X, MODE_CLOCK_Y );
    lv_obj_set_size( obj, MODE_CLOCK_SIZE, MODE_CLOCK_SIZE );
    lv_obj_add_event_cb( obj, mode_clock_draw_cb, LV_EVENT_DRAW_MAIN, NULL );
}

bool GUI_set_mode_clock( bool on ) {
    lv_obj_t* obj = GUI_Clock__screen__mode;
    if ( obj == NULL || on != lv_obj_has_flag( obj, LV_OBJ_FLAG_HIDDEN ) ) return false;
    // Both invalidate the clock's area
    if ( on ) lv_obj_remove_flag( obj, LV_OBJ_FLAG_HIDDEN );
    else lv_obj_add_flag( obj, LV_OBJ_FLAG_HIDDEN );
    return true;
}



void GUI_initScreen__screen () {
    GUI_Screen__screen = lv_obj_create( NULL );
    lv_obj_remove_flag( GUI_Screen__screen, LV_OBJ_FLAG_SCROLLABLE );
     GUI_Panel__screen__panel = lv_obj_create( GUI_Screen__screen );
     lv_obj_remove_flag( GUI_Panel__screen__panel, LV_OBJ_FLAG_SCROLLABLE );
     lv_obj_set_align( GUI_Panel__screen__panel, LV_ALIGN_CENTER );
     lv_obj_set_pos( GUI_Panel__screen__panel, -1, -197 );
     lv_obj_set_size( GUI_Panel__screen__panel, 465, 66 );

      GUI_Label__screen__time = lv_label_create( GUI_Panel__screen__panel );
      lv_obj_set_align( GUI_Label__screen__time, LV_ALIGN_CENTER );
      lv_obj_set_pos( GUI_Label__screen__time, -157, -13 );
      lv_obj_set_size( GUI_Label__screen__time, LV_SIZE_CONTENT, LV_SIZE_CONTENT );

      GUI_Label__screen__date = lv_label_create( GUI_Panel__screen__panel );
      lv_obj_set_align( GUI_Label__screen__date, LV_ALIGN_CENTER );
      lv_obj_set_pos( GUI_Label__screen__date, -158, 13 );
      lv_obj_set_size( GUI_Label__screen__date, LV_SIZE_CONTENT, LV_SIZE_CONTENT );

      GUI_Label__screen__filter = lv_label_create( GUI_Panel__screen__panel );
      lv_obj_set_align( GUI_Label__screen__filter, LV_ALIGN_CENTER );
      lv_obj_set_pos( GUI_Label__screen__filter, 151, 1 );
      lv_obj_set_size( GUI_Label__screen__filter, LV_SIZE_CONTENT, LV_SIZE_CONTENT );

      GUI_Image__screen__image = lv_img_create( GUI_Panel__screen__panel );
      lv_obj_add_flag( GUI_Image__screen__image, LV_OBJ_FLAG_ADV_HITTEST );
      lv_obj_remove_flag( GUI_Image__screen__image, LV_OBJ_FLAG_SCROLLABLE );
      lv_obj_set_align( GUI_Image__screen__image, LV_ALIGN_CENTER );
      lv_obj_set_pos( GUI_Image__screen__image, 62, -3 );
      lv_obj_set_size( GUI_Image__screen__image, LV_SIZE_CONTENT, LV_SIZE_CONTENT );

      // Wi-Fi icon, drawn in code: dot and three arcs, each lit or dim by
      // GUI_set_wifi_level() (starts not connected: all dim)
      GUI_Image__screen__wifi = lv_obj_create( GUI_Panel__screen__panel );
      GUI_init_wifi_icon( GUI_Image__screen__wifi );

     GUI_Panel__screen__panel_1 = lv_obj_create( GUI_Screen__screen );
     lv_obj_remove_flag( GUI_Panel__screen__panel_1, LV_OBJ_FLAG_SCROLLABLE );
     lv_obj_set_align( GUI_Panel__screen__panel_1, LV_ALIGN_BOTTOM_LEFT );
     lv_obj_set_pos( GUI_Panel__screen__panel_1, 9, -9 );
     lv_obj_set_size( GUI_Panel__screen__panel_1, 462, 77 );

      GUI_Button__screen__BSpeedMinus = lv_button_create( GUI_Panel__screen__panel_1 );
      lv_obj_set_align( GUI_Button__screen__BSpeedMinus, LV_ALIGN_CENTER );
      lv_obj_set_pos( GUI_Button__screen__BSpeedMinus, 20, 20 );
      lv_obj_set_size( GUI_Button__screen__BSpeedMinus, 150, 66 );
      lv_obj_add_event_cb( GUI_Button__screen__BSpeedMinus, GUI_event__Button__screen__BSpeedMinus__Clicked, LV_EVENT_CLICKED, NULL );

       GUI_Image__screen__minus = lv_img_create( GUI_Button__screen__BSpeedMinus );
       lv_obj_add_flag( GUI_Image__screen__minus, LV_OBJ_FLAG_ADV_HITTEST );
       lv_obj_remove_flag( GUI_Image__screen__minus, LV_OBJ_FLAG_SCROLLABLE );
       lv_obj_set_align( GUI_Image__screen__minus, LV_ALIGN_CENTER );
       lv_obj_set_size( GUI_Image__screen__minus, LV_SIZE_CONTENT, LV_SIZE_CONTENT );

      GUI_Button__screen__BSpeedPlus = lv_button_create( GUI_Panel__screen__panel_1 );
      lv_obj_set_align( GUI_Button__screen__BSpeedPlus, LV_ALIGN_CENTER );
      lv_obj_set_pos( GUI_Button__screen__BSpeedPlus, 40, 40 );
      lv_obj_set_size( GUI_Button__screen__BSpeedPlus, 150, 65 );
      lv_obj_add_event_cb( GUI_Button__screen__BSpeedPlus, GUI_event__Button__screen__BSpeedPlus__Clicked, LV_EVENT_CLICKED, NULL );

       GUI_Image__screen__plus = lv_img_create( GUI_Button__screen__BSpeedPlus );
       lv_obj_add_flag( GUI_Image__screen__plus, LV_OBJ_FLAG_ADV_HITTEST );
       lv_obj_remove_flag( GUI_Image__screen__plus, LV_OBJ_FLAG_SCROLLABLE );
       lv_obj_set_align( GUI_Image__screen__plus, LV_ALIGN_CENTER );
       lv_obj_set_size( GUI_Image__screen__plus, LV_SIZE_CONTENT, LV_SIZE_CONTENT );

      GUI_Button__screen__buttonspeedboost = lv_button_create( GUI_Panel__screen__panel_1 );
      lv_obj_set_align( GUI_Button__screen__buttonspeedboost, LV_ALIGN_CENTER );
      lv_obj_set_size( GUI_Button__screen__buttonspeedboost, 77, 65 );
      lv_obj_add_event_cb( GUI_Button__screen__buttonspeedboost, GUI_event__Button__screen__buttonspeedboost__Clicked, LV_EVENT_CLICKED, NULL );

       GUI_Label__screen__labelboost = lv_label_create( GUI_Button__screen__buttonspeedboost );
       lv_obj_set_align( GUI_Label__screen__labelboost, LV_ALIGN_CENTER );
       lv_obj_set_size( GUI_Label__screen__labelboost, LV_SIZE_CONTENT, LV_SIZE_CONTENT );

     GUI_Label__screen__insideTemp = lv_label_create( GUI_Screen__screen );
     lv_obj_set_align( GUI_Label__screen__insideTemp, LV_ALIGN_CENTER );
     lv_obj_set_pos( GUI_Label__screen__insideTemp, 32, 5 );
     lv_obj_set_size( GUI_Label__screen__insideTemp, LV_SIZE_CONTENT, LV_SIZE_CONTENT );

     GUI_Label__screen__outsideTemp = lv_label_create( GUI_Screen__screen );
     lv_obj_set_align( GUI_Label__screen__outsideTemp, LV_ALIGN_CENTER );
     lv_obj_set_pos( GUI_Label__screen__outsideTemp, -198, 2 );
     lv_obj_set_size( GUI_Label__screen__outsideTemp, LV_SIZE_CONTENT, LV_SIZE_CONTENT );

     GUI_Label__screen__insideHum = lv_label_create( GUI_Screen__screen );
     lv_obj_set_align( GUI_Label__screen__insideHum, LV_ALIGN_CENTER );
     lv_obj_set_pos( GUI_Label__screen__insideHum, 34, 36 );
     lv_obj_set_size( GUI_Label__screen__insideHum, LV_SIZE_CONTENT, LV_SIZE_CONTENT );

     GUI_Label__screen__outsideHum = lv_label_create( GUI_Screen__screen );
     lv_obj_set_align( GUI_Label__screen__outsideHum, LV_ALIGN_CENTER );
     lv_obj_set_pos( GUI_Label__screen__outsideHum, -197, 33 );
     lv_obj_set_size( GUI_Label__screen__outsideHum, LV_SIZE_CONTENT, LV_SIZE_CONTENT );

     GUI_Image__screen__fanspeed0 = lv_img_create( GUI_Screen__screen );
     lv_obj_add_flag( GUI_Image__screen__fanspeed0, LV_OBJ_FLAG_ADV_HITTEST );
     lv_obj_remove_flag( GUI_Image__screen__fanspeed0, LV_OBJ_FLAG_SCROLLABLE );
     lv_obj_set_align( GUI_Image__screen__fanspeed0, LV_ALIGN_CENTER );
     lv_obj_set_pos( GUI_Image__screen__fanspeed0, -17, 2 );
     lv_obj_set_size( GUI_Image__screen__fanspeed0, LV_SIZE_CONTENT, LV_SIZE_CONTENT );

     GUI_Image__screen__fanspeed1 = lv_img_create( GUI_Screen__screen );
     lv_obj_add_flag( GUI_Image__screen__fanspeed1, LV_OBJ_FLAG_ADV_HITTEST );
     lv_obj_remove_flag( GUI_Image__screen__fanspeed1, LV_OBJ_FLAG_SCROLLABLE );
     lv_obj_set_align( GUI_Image__screen__fanspeed1, LV_ALIGN_CENTER );
     lv_obj_set_pos( GUI_Image__screen__fanspeed1, -17, 2 );
     lv_obj_set_size( GUI_Image__screen__fanspeed1, LV_SIZE_CONTENT, LV_SIZE_CONTENT );

     GUI_Image__screen__fanspeed2 = lv_img_create( GUI_Screen__screen );
     lv_obj_add_flag( GUI_Image__screen__fanspeed2, LV_OBJ_FLAG_ADV_HITTEST );
     lv_obj_remove_flag( GUI_Image__screen__fanspeed2, LV_OBJ_FLAG_SCROLLABLE );
     lv_obj_set_align( GUI_Image__screen__fanspeed2, LV_ALIGN_CENTER );
     lv_obj_set_pos( GUI_Image__screen__fanspeed2, -17, 2 );
     lv_obj_set_size( GUI_Image__screen__fanspeed2, LV_SIZE_CONTENT, LV_SIZE_CONTENT );

     GUI_Image__screen__fanspeed3 = lv_img_create( GUI_Screen__screen );
     lv_obj_add_flag( GUI_Image__screen__fanspeed3, LV_OBJ_FLAG_ADV_HITTEST );
     lv_obj_remove_flag( GUI_Image__screen__fanspeed3, LV_OBJ_FLAG_SCROLLABLE );
     lv_obj_set_align( GUI_Image__screen__fanspeed3, LV_ALIGN_CENTER );
     lv_obj_set_pos( GUI_Image__screen__fanspeed3, -17, 2 );
     lv_obj_set_size( GUI_Image__screen__fanspeed3, LV_SIZE_CONTENT, LV_SIZE_CONTENT );

     GUI_Image__screen__fanspeedboost = lv_img_create( GUI_Screen__screen );
     lv_obj_add_flag( GUI_Image__screen__fanspeedboost, LV_OBJ_FLAG_ADV_HITTEST );
     lv_obj_remove_flag( GUI_Image__screen__fanspeedboost, LV_OBJ_FLAG_SCROLLABLE );
     lv_obj_set_align( GUI_Image__screen__fanspeedboost, LV_ALIGN_CENTER );
     lv_obj_set_pos( GUI_Image__screen__fanspeedboost, -17, 2 );
     lv_obj_set_size( GUI_Image__screen__fanspeedboost, LV_SIZE_CONTENT, LV_SIZE_CONTENT );

     // AUTO / MANUAL mode button: top-left, mirrors the temperature profile
     // dropdown (159,-131). Created after the fan images, like the dropdown, so
     // it is drawn on top of the corner of the 300x239 fan image. Text and
     // colours are set by GUI_update_mode_button_from_cpp() from the operating
     // mode the unit reports.
     GUI_Button__screen__autobutton = lv_button_create( GUI_Screen__screen );
     lv_obj_set_align( GUI_Button__screen__autobutton, LV_ALIGN_CENTER );
     lv_obj_set_pos( GUI_Button__screen__autobutton, -159, -131 );
     lv_obj_set_size( GUI_Button__screen__autobutton, 110, 39 );
     lv_obj_add_event_cb( GUI_Button__screen__autobutton, GUI_event__Button__screen__autobutton__Clicked, LV_EVENT_CLICKED, NULL );

      GUI_Label__screen__autolabel = lv_label_create( GUI_Button__screen__autobutton );
      lv_obj_set_align( GUI_Label__screen__autolabel, LV_ALIGN_CENTER );
      lv_obj_set_size( GUI_Label__screen__autolabel, LV_SIZE_CONTENT, LV_SIZE_CONTENT );

     GUI_Clock__screen__mode = lv_obj_create( GUI_Screen__screen );
     init_mode_clock( GUI_Clock__screen__mode );

     GUI_Dropdown__screen__modedropdown = lv_dropdown_create( GUI_Screen__screen );
     lv_obj_add_flag( GUI_Dropdown__screen__modedropdown, LV_OBJ_FLAG_SCROLL_ON_FOCUS );
     // Its text overflows by 1 px, so a vertical drag scrolled it, and the
     // snap back is an animation that the stopped LVGL tick never ran (the
     // text stayed shifted). The option list is a separate object and scrolls.
     lv_obj_remove_flag( GUI_Dropdown__screen__modedropdown, LV_OBJ_FLAG_SCROLLABLE );
     lv_dropdown_set_selected_highlight( GUI_Dropdown__screen__modedropdown, true );
     // No down symbol (it was never visible): LVGL then centres the text in
     // the whole button, which leaves room for NORMALE / NORMAAL (102 px)
     lv_dropdown_set_symbol( GUI_Dropdown__screen__modedropdown, NULL );
     lv_obj_set_align( GUI_Dropdown__screen__modedropdown, LV_ALIGN_CENTER );
     lv_obj_set_pos( GUI_Dropdown__screen__modedropdown, 159, -131 );
     lv_obj_set_size( GUI_Dropdown__screen__modedropdown, 110, 39 );
     lv_obj_add_event_cb( GUI_Dropdown__screen__modedropdown, GUI_event__Dropdown__screen__modedropdown__Value_Changed, LV_EVENT_VALUE_CHANGED, NULL );
     lv_obj_add_event_cb(GUI_Dropdown__screen__modedropdown,GUI_event__Dropdown__screen__modedropdown__Ready,LV_EVENT_READY,NULL);
     GUI_Button__screen__centerfan = lv_button_create( GUI_Screen__screen );
     lv_obj_set_align( GUI_Button__screen__centerfan, LV_ALIGN_CENTER );
     lv_obj_set_pos( GUI_Button__screen__centerfan, -91, 11 );
     lv_obj_set_size( GUI_Button__screen__centerfan, 30, 30 );

      // Boost timer label centered on centerfan button
      GUI_Label__screen__boosttimer = lv_label_create( GUI_Button__screen__centerfan );
      lv_obj_set_align( GUI_Label__screen__boosttimer, LV_ALIGN_CENTER );
      lv_obj_set_size( GUI_Label__screen__boosttimer, LV_SIZE_CONTENT, LV_SIZE_CONTENT );
      lv_label_set_text( GUI_Label__screen__boosttimer, "00" );
      lv_obj_set_style_text_color( GUI_Label__screen__boosttimer, lv_color_hex(0xFFFFFF), LV_PART_MAIN );
      lv_obj_set_style_text_font( GUI_Label__screen__boosttimer, &defaultsmall_1, LV_PART_MAIN );
      lv_obj_add_flag( GUI_Label__screen__boosttimer, LV_OBJ_FLAG_HIDDEN );  // Hidden by default

     // Page dots between the fan and the bottom panel, centred: this is the first page
     GUI_create_page_dots( GUI_Screen__screen, 240 - GUI_PAGE_DOTS_WIDTH / 2, 374, GUI_PAGE_MAIN );

    GUI_initScreenStyles__screen();
    GUI_initScreenTexts__screen();
}


// ============================================================================
// Texts in the current language made from values: filter line, date,
// temperature profile options. Kept here so GUI_apply_language() can redo
// them (static buffers, nothing from the LVGL pool).
// ============================================================================

static int filter_days = 45;       // shown until FilterDataManager reports
static char filter_text[GUI_FILTER_LINE_MAX];
static char unit_error[GUI_UNIT_ERROR_MAX];   // a fault of the unit, "" = none
static bool filter_warning = true;   // the icon is made visible; FilterDataManager decides
static int date_day = 2, date_month = 9, date_year = 2025;   // until the clock is set
static char date_text[GUI_DATE_MAX];
static char profile_options[3 * 24];   // "NORMAL\nCOOL\nWARM", any language

#define UNIT_ERROR_COLOR  lv_color_make( 255, 188, 9 )   // the warning icon's yellow

// The one place that decides what the label right of the icon shows: a fault
// of the unit, else the filter line in the label's own colour and font. The
// smaller font is for the fault names: "CONNECT ERROR" in the filter line's
// font would come closer to the icon than the longest filter line does.
static void show_filter_line( void ) {
    if ( unit_error[0] != '\0' ) {
        lv_obj_set_style_text_color( GUI_Label__screen__filter, UNIT_ERROR_COLOR, LV_PART_MAIN | LV_STATE_DEFAULT );
        lv_obj_set_style_text_font( GUI_Label__screen__filter, &GUI_font_montserrat_14, LV_PART_MAIN | LV_STATE_DEFAULT );
        lv_label_set_text_static( GUI_Label__screen__filter, unit_error );
        return;
    }
    lv_obj_remove_local_style_prop( GUI_Label__screen__filter, LV_STYLE_TEXT_COLOR, LV_PART_MAIN | LV_STATE_DEFAULT );
    lv_obj_remove_local_style_prop( GUI_Label__screen__filter, LV_STYLE_TEXT_FONT, LV_PART_MAIN | LV_STATE_DEFAULT );
    GUI_format_filter_line( filter_text, sizeof( filter_text ), filter_days );
    lv_label_set_text_static( GUI_Label__screen__filter, filter_text );
}

static void show_date( void ) {
    char text[GUI_DATE_MAX];
    GUI_format_date( text, sizeof( text ), date_day, date_month, date_year );
    if ( strcmp( text, date_text ) == 0 && lv_label_get_text( GUI_Label__screen__date ) == date_text ) return;
    strcpy( date_text, text );
    lv_label_set_text_static( GUI_Label__screen__date, date_text );
}

void GUI_set_filter_days( int days ) {
    if ( GUI_Label__screen__filter == NULL ) return;
    filter_days = days;
    show_filter_line();
}

// The one owner of the warning icon
static void show_warning_icon( void ) {
    if ( filter_warning || unit_error[0] != '\0' ) {
        lv_obj_remove_flag( GUI_Image__screen__image, LV_OBJ_FLAG_HIDDEN );
    } else {
        lv_obj_add_flag( GUI_Image__screen__image, LV_OBJ_FLAG_HIDDEN );
    }
}

void GUI_set_unit_error( const char* lines ) {
    if ( GUI_Screen__screen == NULL ) return;
    snprintf( unit_error, sizeof( unit_error ), "%s", lines ? lines : "" );
    show_filter_line();
    show_warning_icon();
}

void GUI_set_filter_warning( bool on ) {
    if ( GUI_Screen__screen == NULL ) return;
    filter_warning = on;
    show_warning_icon();
}

void GUI_set_date( int day, int month_1_12, int year ) {
    if ( GUI_Label__screen__date == NULL ) return;
    date_day = day;
    date_month = month_1_12;
    date_year = year;
    show_date();
}

// Options in the order of the unit's profiles: 0 normal, 1 cool, 2 warm.
// The selected one stays; an open list is closed first (it lives on the top
// layer and would keep the old texts).
static void show_profile_options( void ) {
    lv_obj_t* dropdown = GUI_Dropdown__screen__modedropdown;
    if ( lv_dropdown_is_open( dropdown ) ) lv_dropdown_close( dropdown );
    uint32_t selected = lv_dropdown_get_selected( dropdown );
    snprintf( profile_options, sizeof( profile_options ), "%s\n%s\n%s",
              GUI_tr( GUI_STR_PROFILE_NORMAL ), GUI_tr( GUI_STR_PROFILE_COOL ), GUI_tr( GUI_STR_PROFILE_WARM ) );
    lv_dropdown_set_options_static( dropdown, profile_options );
    lv_dropdown_set_selected( dropdown, selected );
}

void GUI_apply_language__screen( void ) {
    if ( GUI_Screen__screen == NULL ) return;
    show_filter_line();
    show_date();
    show_profile_options();
}


void GUI_initScreenTexts__screen () {
      lv_label_set_text( GUI_Label__screen__time, "14:15" );
      show_date();
      show_filter_line();
       GUI_bind_text( GUI_Label__screen__labelboost, GUI_STR_BOOST );
     lv_label_set_text( GUI_Label__screen__insideTemp, "22°C" );
     lv_label_set_text( GUI_Label__screen__outsideTemp, "16°C" );
     lv_label_set_text( GUI_Label__screen__insideHum, "45%" );
     lv_label_set_text( GUI_Label__screen__outsideHum, "85%" );
      // MODE until the unit reports its mode; the mode button's text belongs to
      // the control manager (GUI_update_mode_button_from_cpp)
      lv_label_set_text_static( GUI_Label__screen__autolabel, GUI_tr( GUI_STR_MODE ) );
     show_profile_options();
}


void GUI_initScreenStyles__screen () {
    lv_obj_add_style( GUI_Screen__screen, &GUI_Style__class_IjzeXjGNl2hqzr__, LV_PART_MAIN | LV_STATE_DEFAULT );

     lv_obj_add_style( GUI_Panel__screen__panel, &GUI_Style__class_YGYDXpOgt1PZ82__, LV_PART_MAIN | LV_STATE_DEFAULT );

      lv_obj_add_style( GUI_Label__screen__time, &GUI_Style__class_Togbz3UaTq5x9x__, LV_PART_MAIN | LV_STATE_DEFAULT );

      lv_obj_add_style( GUI_Label__screen__date, &GUI_Style__class_cGz9MAbjN4QZbT__, LV_PART_MAIN | LV_STATE_DEFAULT );

      lv_obj_add_style( GUI_Label__screen__filter, &GUI_Style__class_x3c54mLQde9cTS__, LV_PART_MAIN | LV_STATE_DEFAULT );

      lv_img_set_src( GUI_Image__screen__image, &upload_warningoutline_2343dccdd2da484cab2db0b1a6f4ab6b_png );

      lv_obj_add_style( GUI_Image__screen__image, &GUI_Style__class_2QBFIVRjDIrU4g__, LV_PART_MAIN | LV_STATE_DEFAULT );


     lv_obj_add_style( GUI_Panel__screen__panel_1, &GUI_Style__class_1v6NR7CCKSOY1p__, LV_PART_MAIN | LV_STATE_DEFAULT );

      lv_obj_add_style( GUI_Button__screen__BSpeedMinus, &GUI_Style__class_ZQFNgZyvWmNGIo__, LV_PART_MAIN | LV_STATE_DEFAULT );

       lv_img_set_src( GUI_Image__screen__minus, &upload_minus_22b4150ed8454f4f8d0531614cfc727c_png );

      lv_obj_add_style( GUI_Button__screen__BSpeedPlus, &GUI_Style__class_qitjx2mC7B2BMR__, LV_PART_MAIN | LV_STATE_DEFAULT );

       lv_img_set_src( GUI_Image__screen__plus, &upload_plus_68d2c2cb30b349e2b7f71cb50dfbe8b8_png );

      lv_obj_add_style( GUI_Button__screen__buttonspeedboost, &GUI_Style__class_MeHq32ICIpTQi8__, LV_PART_MAIN | LV_STATE_DEFAULT );

       lv_obj_add_style( GUI_Label__screen__labelboost, &GUI_Style__class_fP8ERHUGv3DkcB__, LV_PART_MAIN | LV_STATE_DEFAULT );

     lv_obj_add_style( GUI_Label__screen__insideTemp, &GUI_Style__class_LoaGBPa9UrG7CJ__, LV_PART_MAIN | LV_STATE_DEFAULT );

     lv_obj_add_style( GUI_Label__screen__outsideTemp, &GUI_Style__class_xEEcgMbVy8vNcO__, LV_PART_MAIN | LV_STATE_DEFAULT );

     lv_obj_add_style( GUI_Label__screen__insideHum, &GUI_Style__class_bAPqNI9bRId5Fl__, LV_PART_MAIN | LV_STATE_DEFAULT );

     lv_obj_add_style( GUI_Label__screen__outsideHum, &GUI_Style__class_UtNSkp6cFAlBRt__, LV_PART_MAIN | LV_STATE_DEFAULT );

     // Mode button: pill shape like the dropdown. Starts dark with the text
     // MODE until the unit reports its mode.
     lv_obj_set_style_radius( GUI_Button__screen__autobutton, 20, LV_PART_MAIN | LV_STATE_DEFAULT );
     lv_obj_set_style_bg_opa( GUI_Button__screen__autobutton, 255, LV_PART_MAIN | LV_STATE_DEFAULT );
     lv_obj_set_style_bg_color( GUI_Button__screen__autobutton, lv_color_make(0,33,56), LV_PART_MAIN | LV_STATE_DEFAULT );
     lv_obj_set_style_border_width( GUI_Button__screen__autobutton, 0, LV_PART_MAIN | LV_STATE_DEFAULT );
     lv_obj_set_style_shadow_width( GUI_Button__screen__autobutton, 0, LV_PART_MAIN | LV_STATE_DEFAULT );
     // No padding: "MANUAL" is 85 px wide in largebold_1, the button 110 px
     lv_obj_set_style_pad_all( GUI_Button__screen__autobutton, 0, LV_PART_MAIN | LV_STATE_DEFAULT );

      lv_obj_set_style_text_font( GUI_Label__screen__autolabel, &largebold_1, LV_PART_MAIN | LV_STATE_DEFAULT );
      lv_obj_set_style_text_color( GUI_Label__screen__autolabel, lv_color_make(255,255,255), LV_PART_MAIN | LV_STATE_DEFAULT );

     lv_img_set_src( GUI_Image__screen__fanspeed0, &upload_fan0_4bd7cbea47ab4747a7ba1a8e654304d3_png );

     lv_img_set_src( GUI_Image__screen__fanspeed1, &upload_fan1_5f7d42737550431ebd8adb45b281d499_png );

     lv_img_set_src( GUI_Image__screen__fanspeed2, &upload_fan2_4980bc102f3943d19cdcd71981ffdd64_png );

     lv_img_set_src( GUI_Image__screen__fanspeed3, &upload_fan3_84f063b5abbd4a2eb99f1df624dad654_png );

     lv_img_set_src( GUI_Image__screen__fanspeedboost, &upload_fanboost_09b958c807d44065830a9fbfb5e59bb8_png );

     lv_obj_add_style( GUI_Dropdown__screen__modedropdown, &GUI_Style__class_i65QyXalE1u3QM__, LV_PART_MAIN | LV_STATE_DEFAULT );
     lv_obj_add_style( GUI_Dropdown__screen__modedropdown, &GUI_Style__class_5qfkyxJclqQGgq__, LV_PART_MAIN | LV_STATE_DEFAULT );
     lv_obj_add_style( GUI_Dropdown__screen__modedropdown, &GUI_Style__class_e43nEdwxt3dT0L__, LV_PART_SELECTED | LV_STATE_DEFAULT );
     lv_obj_add_style( GUI_Dropdown__screen__modedropdown, &GUI_Style__class_kr8vNLKWRCqnOJ__, LV_PART_INDICATOR | LV_STATE_DEFAULT );

     lv_obj_add_style( GUI_Button__screen__centerfan, &GUI_Style__class_V1ohqLxZAM4F0a__, LV_PART_MAIN | LV_STATE_DEFAULT );

}