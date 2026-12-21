#include "../../GUI.h"

#include <Arduino.h>
#include <stdio.h>
#include <string.h>

// ============================================================================
// NETWORK SCREEN - reached by swiping left on the settings screen
//
// From the top: the WI-FI panel (switch, network name, status), the SETUP
// panel (setup portal: START / STOP, the setup Wi-Fi and its QR code while it
// is open) and the OPERATION panel (mode, time source). Values come from the
// firmware as a GUI_NetworkView_t (network_view.h); a tap only leaves a
// request (GUI_take_network_request()), the screen never acts itself.
//
// Everything is made once at boot and never deleted: the message over the
// screen ("Turn Wi-Fi off?", "Wi-Fi stays on") is one hidden panel, the QR
// code one lv_qrcode, both shown and hidden with LV_OBJ_FLAG_HIDDEN.
// Geometry, colours and fonts: design/network-setup/screen/build.py.
// ============================================================================

#define PANEL_X               9
#define PANEL_W               462
#define WIFI_PANEL_Y          52
#define WIFI_PANEL_H          108
#define SETUP_PANEL_Y         173
#define SETUP_PANEL_H         174
#define OPERATION_PANEL_Y     360
#define OPERATION_PANEL_H     111

#define TITLE_X               20
#define TITLE_Y               14
#define ROW_Y                 44     // first row, inside the panel
#define ROW_PITCH             26
#define VALUE_X               150
#define VALUE_W               (PANEL_W - 20 - VALUE_X)   // a long network name is cut there

#define OPA_LOCKED            102    // 40 %: remote client, Wi-Fi stays on
#define TAP_DEBOUNCE_MS       50     // as the main screen's buttons (GUI_Events.c)

// SETUP panel
#define SETUP_BUTTON_W        150
#define SETUP_BUTTON_H        32
#define SETUP_BUTTON_Y        7      // centred on the panel title, as the language button
#define HINT_Y                52
#define HINT_W                422
#define HINT_LINE_SPACE       2      // 19 px from line to line
#define HINT_GAP              10     // between the two hints
#define STEP_X                20     // "1", "2"
#define STEP_TEXT_X           42
#define CAPTION_VALUE_GAP     8      // "Password  7KQ4-MXWP"
#define QR_X                  322
#define QR_Y                  44
#define QR_BOX                120    // white square with round corners ...
#define QR_RADIUS             6
#define QR_QUIET              16     // ... the code inside it, 3 px modules for 29 x 29
#define QR_SIZE               (QR_BOX - 2 * QR_QUIET)

// Message over the screen
#define MSG_X                 30
#define MSG_Y                 100
#define MSG_W                 420
#define MSG_H                 280
#define MSG_BORDER            2
#define MSG_TEXT_X            22
#define MSG_TITLE_Y           20
#define MSG_BODY_Y            58     // the mock's 56 with its 22 px line box (LVGL has no leading above the first line)
#define MSG_BODY_W            372
#define MSG_BODY_LINE_SPACE   5      // 22 px from line to line
#define MSG_BUTTON_Y          208
#define MSG_BUTTON_W          178
#define MSG_BUTTON_H          48
#define MSG_BUTTON_LEFT_X     22
#define MSG_BUTTON_RIGHT_X    216
#define MSG_BUTTON_ONE_X      ((MSG_W - 2 * MSG_BORDER - MSG_BUTTON_W) / 2)   // 119: OK alone
#define OPA_SHADE             153    // 60 % black over the page

typedef enum { MSG_NONE, MSG_WIFI_OFF, MSG_CLIENT } message_t;

static GUI_NetworkView_t view;             // last view from the firmware (zero until then)
static GUI_NetRequest_t request = GUI_NET_REQ_NONE;
static unsigned long last_tap_ms;

// WI-FI panel
static lv_obj_t* wifi_switch;
static lv_obj_t* ssid_value;
static lv_obj_t* status_value;
static char ssid_text[sizeof(view.ssid)];

// SETUP panel
static lv_obj_t* setup_button;
static lv_obj_t* setup_button_label;
static lv_obj_t* idle_group;               // the two hints (portal closed)
static lv_obj_t* hint_second;
static char hint_text[GUI_SETUP_HINT_MAX];
static lv_obj_t* portal_group;             // steps and QR code (portal open)
static lv_obj_t* ap_name_value;
static lv_obj_t* pass_caption;
static lv_obj_t* pass_value;
static lv_obj_t* open_caption;
static lv_obj_t* addr_value;
static lv_obj_t* closes_line;
static char ap_name_text[sizeof(view.ap_name)];
static char pass_text[sizeof(view.ap_pass)];
static char addr_text[sizeof(view.portal_addr)];
static char closes_text[GUI_CLOSES_IN_MAX];
static lv_obj_t* qr_box;
static lv_obj_t* qr_code;
static char qr_name[sizeof(view.ap_name)];  // what the QR code holds now
static char qr_pass[sizeof(view.ap_pass)];

// OPERATION panel
static lv_obj_t* mode_value;
static lv_obj_t* time_value;

// Message
static lv_obj_t* msg_shade;
static lv_obj_t* msg_title;
static lv_obj_t* msg_body;
static lv_obj_t* msg_buttons[2];           // CANCEL or OK, TURN OFF (hidden for OK)
static lv_obj_t* msg_button_labels[2];
static message_t msg_shown = MSG_NONE;

// ----------------------------------------------------------------------------
// Small helpers: each returns true if it changed something
// ----------------------------------------------------------------------------

// A text of the word list (string literal: a new pointer after a change of language)
static bool set_static_text(lv_obj_t* label, const char* text) {
    if (lv_label_get_text(label) == text) return false;
    lv_label_set_text_static(label, text);
    return true;
}

// A text made from values, kept in the label's own buffer
static bool set_buffer_text(lv_obj_t* label, char* buf, size_t n, const char* text) {
    if (strcmp(buf, text) == 0 && lv_label_get_text(label) == buf) return false;
    snprintf(buf, n, "%s", text);
    lv_label_set_text_static(label, buf);
    return true;
}

static bool set_hidden(lv_obj_t* obj, bool hidden) {
    if (lv_obj_has_flag(obj, LV_OBJ_FLAG_HIDDEN) == hidden) return false;
    if (hidden) lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_remove_flag(obj, LV_OBJ_FLAG_HIDDEN);
    return true;
}

static bool set_x(lv_obj_t* obj, int32_t x) {
    if (lv_obj_get_style_x(obj, LV_PART_MAIN) == x) return false;
    lv_obj_set_x(obj, x);
    return true;
}

static bool set_y(lv_obj_t* obj, int32_t y) {
    if (lv_obj_get_style_y(obj, LV_PART_MAIN) == y) return false;
    lv_obj_set_y(obj, y);
    return true;
}

// Size of a text in a label's font and line spacing, wrapped at max_w
static lv_point_t text_size(lv_obj_t* label, const char* text, int32_t max_w) {
    lv_point_t size;
    lv_text_get_size(&size, text, lv_obj_get_style_text_font(label, LV_PART_MAIN),
                     lv_obj_get_style_text_letter_space(label, LV_PART_MAIN),
                     lv_obj_get_style_text_line_space(label, LV_PART_MAIN), max_w, LV_TEXT_FLAG_NONE);
    return size;
}

static bool tap_allowed(void) {
    unsigned long now = millis();
    if (now - last_tap_ms < TAP_DEBOUNCE_MS) return false;
    last_tap_ms = now;
    return true;
}

static void set_switch(bool on) {
    if (on) lv_obj_add_state(wifi_switch, LV_STATE_CHECKED);
    else lv_obj_remove_state(wifi_switch, LV_STATE_CHECKED);
}

// ----------------------------------------------------------------------------
// Message over the screen
// ----------------------------------------------------------------------------

static void show_message_texts(void) {
    bool off = msg_shown == MSG_WIFI_OFF;
    set_static_text(msg_title, GUI_tr(off ? GUI_STR_NET_OFF_TITLE : GUI_STR_NET_CLIENT_TITLE));
    set_static_text(msg_body, GUI_tr(off ? GUI_STR_NET_OFF_BODY : GUI_STR_NET_CLIENT_BODY));
    set_static_text(msg_button_labels[0], GUI_tr(off ? GUI_STR_NET_CANCEL : GUI_STR_NET_OK));
    set_static_text(msg_button_labels[1], GUI_tr(GUI_STR_NET_TURN_OFF));
}

static void show_message(message_t which) {
    msg_shown = which;
    if (which == MSG_NONE) {
        set_hidden(msg_shade, true);
        return;
    }
    bool off = which == MSG_WIFI_OFF;
    show_message_texts();
    // Two buttons (CANCEL, TURN OFF) or the first one alone in the middle (OK)
    lv_obj_set_x(msg_buttons[0], off ? MSG_BUTTON_LEFT_X : MSG_BUTTON_ONE_X);
    lv_obj_set_style_bg_color(msg_buttons[0], off ? GUI_COLOR_TRACK : GUI_COLOR_SUPPLY, LV_PART_MAIN | LV_STATE_DEFAULT);
    set_hidden(msg_buttons[1], !off);
    set_hidden(msg_shade, false);
}

void GUI_network_page_left(void) {
    if (GUI_Screen__network == NULL) return;
    show_message(MSG_NONE);
}

// CANCEL / OK: only closes. TURN OFF: the request, the switch shows it.
static void msg_button_event_cb(lv_event_t* e) {
    if (!tap_allowed()) return;
    int which = (int)(intptr_t)lv_event_get_user_data(e);
    if (which == 1 && msg_shown == MSG_WIFI_OFF) {
        request = GUI_NET_REQ_WIFI_OFF;
        set_switch(false);
    }
    show_message(MSG_NONE);
    GUI_request_display_refresh();
}

// One full-screen panel, hidden: shade, box, title, body, two buttons. The
// shade is clickable and flagged LV_OBJ_FLAG_USER_1: while it is shown it
// takes every press (nothing under it can be pressed) and no press on it is
// a swipe (GUI_swipe_blocked_at()).
static void create_message(lv_obj_t* screen) {
    msg_shade = GUI_create_box(screen, 0, 0, 480, 480, 0, lv_color_black(), OPA_SHADE);
    lv_obj_add_flag(msg_shade, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(msg_shade, LV_OBJ_FLAG_USER_1);
    lv_obj_add_flag(msg_shade, LV_OBJ_FLAG_HIDDEN);

    lv_obj_t* box = GUI_create_box(msg_shade, MSG_X, MSG_Y, MSG_W, MSG_H, 20, GUI_COLOR_PANEL, LV_OPA_COVER);
    lv_obj_set_style_border_width(box, MSG_BORDER, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_color(box, GUI_COLOR_TRACK, LV_PART_MAIN | LV_STATE_DEFAULT);

    msg_title = GUI_create_label(box, &largebold_1, GUI_COLOR_WHITE, GUI_tr(GUI_STR_NET_OFF_TITLE));
    lv_obj_set_pos(msg_title, MSG_TEXT_X, MSG_TITLE_Y);

    msg_body = GUI_create_label(box, &defaultsmall_1, GUI_COLOR_WHITE, GUI_tr(GUI_STR_NET_OFF_BODY));
    lv_obj_set_pos(msg_body, MSG_TEXT_X, MSG_BODY_Y);
    lv_obj_set_width(msg_body, MSG_BODY_W);
    lv_label_set_long_mode(msg_body, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_line_space(msg_body, MSG_BODY_LINE_SPACE, LV_PART_MAIN | LV_STATE_DEFAULT);

    static const int32_t x[2] = { MSG_BUTTON_LEFT_X, MSG_BUTTON_RIGHT_X };
    for (int i = 0; i < 2; i++) {
        msg_buttons[i] = GUI_create_pill_button(box, x[i], MSG_BUTTON_Y, MSG_BUTTON_W, MSG_BUTTON_H,
                                                i == 0 ? GUI_COLOR_TRACK : GUI_COLOR_SUPPLY);
        lv_obj_add_event_cb(msg_buttons[i], msg_button_event_cb, LV_EVENT_CLICKED, (void*)(intptr_t)i);
        msg_button_labels[i] = GUI_create_label(msg_buttons[i], &largebold_1, GUI_COLOR_WHITE,
                                                GUI_tr(i == 0 ? GUI_STR_NET_CANCEL : GUI_STR_NET_TURN_OFF));
        lv_obj_align(msg_button_labels[i], LV_ALIGN_CENTER, 0, 0);
    }
}

// ----------------------------------------------------------------------------
// WI-FI panel
// ----------------------------------------------------------------------------

// Not checkable: a tap never moves the switch by itself. On -> off asks
// first; off -> on is asked for at once; a remote client only explains.
// A press that became a swipe gets no click (click-cancel in the touch callback).
static void wifi_switch_event_cb(lv_event_t* e) {
    (void)e;
    if (!tap_allowed()) return;
    if (view.wifi_locked) {
        show_message(MSG_CLIENT);
    } else if (lv_obj_has_state(wifi_switch, LV_STATE_CHECKED)) {
        show_message(MSG_WIFI_OFF);
    } else {
        request = GUI_NET_REQ_WIFI_ON;
        set_switch(true);
    }
    GUI_request_display_refresh();
}

static lv_obj_t* create_row(lv_obj_t* panel, int row, GUI_StringId caption, const char* value) {
    int32_t y = ROW_Y + row * ROW_PITCH;
    lv_obj_t* label = GUI_create_label_tr(panel, &defaultsmall_1, GUI_COLOR_SECONDARY, caption);
    lv_obj_set_pos(label, TITLE_X, y);
    lv_obj_t* v = GUI_create_label(panel, &defaultsmall_1, GUI_COLOR_WHITE, value);
    lv_obj_set_pos(v, VALUE_X, y);
    return v;
}

static lv_obj_t* create_panel(lv_obj_t* screen, int32_t y, int32_t h, GUI_StringId title) {
    lv_obj_t* panel = GUI_create_box(screen, PANEL_X, y, PANEL_W, h, 20, GUI_COLOR_PANEL, LV_OPA_COVER);
    lv_obj_t* label = GUI_create_label_tr(panel, &defaultsmall_1, GUI_COLOR_WHITE, title);
    lv_obj_set_pos(label, TITLE_X, TITLE_Y);
    return panel;
}

// Not clickable and without LV_OBJ_FLAG_USER_1: a swipe may start anywhere
// on the page (click-cancel keeps it from toggling or pressing)
static void create_wifi_panel(lv_obj_t* screen) {
    lv_obj_t* panel = create_panel(screen, WIFI_PANEL_Y, WIFI_PANEL_H, GUI_STR_NET_WIFI);

    wifi_switch = GUI_create_switch(panel, PANEL_W - 20 - GUI_SWITCH_W, 9);
    lv_obj_remove_flag(wifi_switch, LV_OBJ_FLAG_CHECKABLE);
    lv_obj_add_event_cb(wifi_switch, wifi_switch_event_cb, LV_EVENT_CLICKED, NULL);

    ssid_value = create_row(panel, 0, GUI_STR_NET_NAME, GUI_tr(GUI_STR_NET_NOT_SET));
    // Cut, not "...": LV_LABEL_LONG_DOT writes the dots into the text, which
    // is static here (a string literal or ssid_text)
    lv_obj_set_width(ssid_value, VALUE_W);
    lv_label_set_long_mode(ssid_value, LV_LABEL_LONG_CLIP);
    status_value = create_row(panel, 1, GUI_STR_NET_STATUS, GUI_tr(GUI_STR_NET_WIFI_OFF));
}

// ----------------------------------------------------------------------------
// SETUP panel
// ----------------------------------------------------------------------------

static void setup_button_event_cb(lv_event_t* e) {
    (void)e;
    if (!tap_allowed()) return;
    request = view.portal_open ? GUI_NET_REQ_PORTAL_STOP : GUI_NET_REQ_PORTAL_START;
    GUI_request_display_refresh();
}

static lv_obj_t* create_text(lv_obj_t* parent, const lv_font_t* font, lv_color_t color,
                             const char* text, int32_t x, int32_t y) {
    lv_obj_t* label = GUI_create_label(parent, font, color, text);
    lv_obj_set_pos(label, x, y);
    return label;
}

static void create_setup_panel(lv_obj_t* screen) {
    lv_obj_t* panel = create_panel(screen, SETUP_PANEL_Y, SETUP_PANEL_H, GUI_STR_NET_SETUP);

    setup_button = GUI_create_pill_button(panel, PANEL_W - 20 - SETUP_BUTTON_W, SETUP_BUTTON_Y,
                                          SETUP_BUTTON_W, SETUP_BUTTON_H, GUI_COLOR_TRACK);
    lv_obj_add_event_cb(setup_button, setup_button_event_cb, LV_EVENT_CLICKED, NULL);
    setup_button_label = GUI_create_label(setup_button, &defaultsmall_1, GUI_COLOR_WHITE, GUI_tr(GUI_STR_NET_START));
    lv_obj_align(setup_button_label, LV_ALIGN_CENTER, 0, 0);

    // Portal closed: what it is for, and how to open it
    idle_group = GUI_create_box(panel, 0, 0, PANEL_W, SETUP_PANEL_H, 0, GUI_COLOR_PANEL, LV_OPA_TRANSP);
    lv_obj_t* hint = GUI_create_label_tr(idle_group, &defaultsmall_1, GUI_COLOR_WHITE, GUI_STR_NET_SETUP_HINT);
    lv_obj_set_pos(hint, TITLE_X, HINT_Y);
    lv_obj_set_width(hint, HINT_W);
    lv_label_set_long_mode(hint, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_line_space(hint, HINT_LINE_SPACE, LV_PART_MAIN | LV_STATE_DEFAULT);
    hint_second = create_text(idle_group, &defaultsmall_1, GUI_COLOR_SECONDARY, "", TITLE_X, HINT_Y);
    lv_obj_set_width(hint_second, HINT_W);
    lv_label_set_long_mode(hint_second, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_line_space(hint_second, HINT_LINE_SPACE, LV_PART_MAIN | LV_STATE_DEFAULT);

    // Portal open: 1 join the setup Wi-Fi (name, password, QR code), 2 open
    // the page. A caption on the line of a bold text (18 px) sits 2 px lower,
    // so both share the baseline (the mock's 1 px is the browser's metrics)
    portal_group = GUI_create_box(panel, 0, 0, PANEL_W, SETUP_PANEL_H, 0, GUI_COLOR_PANEL, LV_OPA_TRANSP);
    lv_obj_add_flag(portal_group, LV_OBJ_FLAG_HIDDEN);
    create_text(portal_group, &largebold_1, GUI_COLOR_WHITE, "1", STEP_X, 46);
    lv_obj_t* join = GUI_create_label_tr(portal_group, &defaultsmall_1, GUI_COLOR_SECONDARY, GUI_STR_NET_JOIN);
    lv_obj_set_pos(join, STEP_TEXT_X, 48);
    ap_name_value = create_text(portal_group, &largebold_1, GUI_COLOR_WHITE, "", STEP_TEXT_X, 70);
    pass_caption = GUI_create_label_tr(portal_group, &defaultsmall_1, GUI_COLOR_SECONDARY, GUI_STR_NET_PASSWORD);
    lv_obj_set_pos(pass_caption, STEP_TEXT_X, 98);
    pass_value = create_text(portal_group, &largebold_1, GUI_COLOR_WHITE, "", STEP_TEXT_X, 96);
    create_text(portal_group, &largebold_1, GUI_COLOR_WHITE, "2", STEP_X, 122);
    open_caption = GUI_create_label_tr(portal_group, &defaultsmall_1, GUI_COLOR_SECONDARY, GUI_STR_NET_OPEN);
    lv_obj_set_pos(open_caption, STEP_TEXT_X, 124);
    addr_value = create_text(portal_group, &largebold_1, GUI_COLOR_WHITE, "", STEP_TEXT_X, 122);
    closes_line = create_text(portal_group, &defaultsmall_1, GUI_COLOR_SECONDARY, "", STEP_TEXT_X, 148);

    // The QR code: made once with its final size (lv_qrcode_set_size()
    // allocates a new buffer each time), filled by lv_qrcode_update() only
    // when the name or the password changes
    qr_box = GUI_create_box(portal_group, QR_X, QR_Y, QR_BOX, QR_BOX, QR_RADIUS, GUI_COLOR_WHITE, LV_OPA_COVER);
    qr_code = lv_qrcode_create(qr_box);
    lv_qrcode_set_size(qr_code, QR_SIZE);
    lv_qrcode_set_dark_color(qr_code, lv_color_black());
    lv_qrcode_set_light_color(qr_code, lv_color_white());
    lv_obj_remove_flag(qr_code, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(qr_code, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(qr_code, QR_QUIET, QR_QUIET);
}

// "WIFI:T:WPA;S:<name>;P:<password>;;", with \ ; , : " escaped as the format wants
static size_t qr_escape(char* out, size_t n, size_t at, const char* text) {
    for (const char* p = text; *p && at + 2 < n; p++) {
        if (strchr("\\;,:\"", *p)) out[at++] = '\\';
        out[at++] = *p;
    }
    out[at] = '\0';
    return at;
}

static bool show_qr_code(void) {
    if (view.ap_name[0] == '\0' || view.ap_pass[0] == '\0') return false;
    if (strcmp(qr_name, view.ap_name) == 0 && strcmp(qr_pass, view.ap_pass) == 0) return false;
    snprintf(qr_name, sizeof(qr_name), "%s", view.ap_name);
    snprintf(qr_pass, sizeof(qr_pass), "%s", view.ap_pass);

    char text[16 + 2 * sizeof(qr_name) + 2 * sizeof(qr_pass)];
    size_t at = (size_t)snprintf(text, sizeof(text), "WIFI:T:WPA;S:");
    at = qr_escape(text, sizeof(text), at, qr_name);
    at += (size_t)snprintf(text + at, sizeof(text) - at, ";P:");
    at = qr_escape(text, sizeof(text), at, qr_pass);
    at += (size_t)snprintf(text + at, sizeof(text) - at, ";;");
    lv_qrcode_update(qr_code, text, (uint32_t)at);
    return true;
}

// ----------------------------------------------------------------------------
// OPERATION panel
// ----------------------------------------------------------------------------

static void create_operation_panel(lv_obj_t* screen) {
    lv_obj_t* panel = create_panel(screen, OPERATION_PANEL_Y, OPERATION_PANEL_H, GUI_STR_NET_OPERATION);
    mode_value = create_row(panel, 0, GUI_STR_NET_MODE_ROW, GUI_tr(GUI_STR_NET_MODE_BRIDGE));
    time_value = create_row(panel, 1, GUI_STR_NET_TIME_ROW, GUI_tr(GUI_STR_NET_TIME_NONE));
}

// ----------------------------------------------------------------------------
// The view
// ----------------------------------------------------------------------------

static GUI_StringId status_id(void) {
    switch (view.wifi_state) {
        case GUI_NET_WIFI_OFF:       return GUI_STR_NET_WIFI_OFF;
        case GUI_NET_WIFI_CONNECTED: return GUI_STR_CONNECTED;
        default:                     return GUI_STR_NOT_CONNECTED;
    }
}

static GUI_StringId time_id(void) {
    switch (view.time_source) {
        case GUI_NET_TIME_INTERNET: return GUI_STR_NET_TIME_INTERNET;
        case GUI_NET_TIME_UNIT:     return GUI_STR_NET_TIME_UNIT;
        default:                    return GUI_STR_NET_TIME_NONE;
    }
}

// Every text and visibility from `view`, in the current language
static bool show_view(void) {
    bool changed = false;

    // WI-FI
    if (view.ssid[0] == '\0') changed |= set_static_text(ssid_value, GUI_tr(GUI_STR_NET_NOT_SET));
    else changed |= set_buffer_text(ssid_value, ssid_text, sizeof(ssid_text), view.ssid);
    changed |= set_static_text(status_value, GUI_tr(status_id()));
    lv_opa_t opa = view.wifi_locked ? OPA_LOCKED : LV_OPA_COVER;
    if (lv_obj_get_style_opa(wifi_switch, LV_PART_MAIN) != opa) {
        lv_obj_set_style_opa(wifi_switch, opa, LV_PART_MAIN | LV_STATE_DEFAULT);
        changed = true;
    }

    // SETUP: nothing to stop before the first setup is done
    changed |= set_hidden(setup_button, view.portal_open && !view.portal_can_stop);
    changed |= set_static_text(setup_button_label, GUI_tr(view.portal_open ? GUI_STR_NET_STOP : GUI_STR_NET_START));
    changed |= set_hidden(idle_group, view.portal_open);
    changed |= set_hidden(portal_group, !view.portal_open);

    // The second hint names the setup Wi-Fi: none while the name is unknown
    char text[GUI_SETUP_HINT_MAX];
    GUI_format_setup_hint(text, sizeof(text), view.ap_name);
    changed |= set_buffer_text(hint_second, hint_text, sizeof(hint_text), text);
    changed |= set_hidden(hint_second, view.ap_name[0] == '\0');
    lv_obj_t* hint_first = lv_obj_get_child(idle_group, 0);
    int32_t first_h = text_size(hint_first, lv_label_get_text(hint_first), HINT_W).y;
    // 19 px per line as in the mock: the line space under the last line too
    changed |= set_y(hint_second, HINT_Y + first_h + HINT_LINE_SPACE + HINT_GAP);

    changed |= set_buffer_text(ap_name_value, ap_name_text, sizeof(ap_name_text), view.ap_name);
    changed |= set_buffer_text(pass_value, pass_text, sizeof(pass_text), view.ap_pass);
    changed |= set_buffer_text(addr_value, addr_text, sizeof(addr_text), view.portal_addr);
    // The value starts 8 px after its caption
    changed |= set_x(pass_value, STEP_TEXT_X + text_size(pass_caption, lv_label_get_text(pass_caption), LV_COORD_MAX).x + CAPTION_VALUE_GAP);
    changed |= set_x(addr_value, STEP_TEXT_X + text_size(open_caption, lv_label_get_text(open_caption), LV_COORD_MAX).x + CAPTION_VALUE_GAP);
    bool closes = view.portal_can_stop && view.portal_minutes_left > 0;
    if (closes) {
        GUI_format_closes_in(text, sizeof(text), view.portal_minutes_left);
        changed |= set_buffer_text(closes_line, closes_text, sizeof(closes_text), text);
    }
    changed |= set_hidden(closes_line, !closes);
    changed |= show_qr_code();

    // OPERATION
    changed |= set_static_text(mode_value, GUI_tr(view.client_mode ? GUI_STR_NET_MODE_CLIENT : GUI_STR_NET_MODE_BRIDGE));
    changed |= set_static_text(time_value, GUI_tr(time_id()));

    if (msg_shown != MSG_NONE) show_message_texts();
    return changed;
}

void GUI_update_network_view(const GUI_NetworkView_t* v) {
    if (GUI_Screen__network == NULL || v == NULL) return;

    view = *v;
    view.ssid[sizeof(view.ssid) - 1] = '\0';
    view.ap_name[sizeof(view.ap_name) - 1] = '\0';
    view.ap_pass[sizeof(view.ap_pass) - 1] = '\0';
    view.portal_addr[sizeof(view.portal_addr) - 1] = '\0';

    bool changed = show_view();
    // The switch shows the firmware's state again (after a request too)
    if (lv_obj_has_state(wifi_switch, LV_STATE_CHECKED) != view.wifi_on) {
        set_switch(view.wifi_on);
        changed = true;
    }
    // A question that no longer applies is closed
    if ((msg_shown == MSG_WIFI_OFF && (!view.wifi_on || view.wifi_locked)) ||
        (msg_shown == MSG_CLIENT && !view.wifi_locked)) {
        show_message(MSG_NONE);
        changed = true;
    }
    if (changed && lv_screen_active() == GUI_Screen__network) GUI_request_display_refresh();
}

GUI_NetRequest_t GUI_take_network_request(void) {
    GUI_NetRequest_t r = request;
    request = GUI_NET_REQ_NONE;
    return r;
}

bool GUI_network_holds_page(void) {
    if (GUI_Screen__network == NULL) return false;
    return view.portal_open && !view.portal_can_stop;
}

// Texts made from values; the fixed ones are bound (GUI_bind_text)
void GUI_apply_language__network(void) {
    if (GUI_Screen__network == NULL) return;
    show_view();
}

// ----------------------------------------------------------------------------
// Screen
// ----------------------------------------------------------------------------

void GUI_initScreen__network(void) {
    GUI_Screen__network = lv_obj_create(NULL);
    lv_obj_remove_flag(GUI_Screen__network, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_style(GUI_Screen__network, &GUI_Style__class_IjzeXjGNl2hqzr__, LV_PART_MAIN | LV_STATE_DEFAULT);

    GUI_create_header(GUI_Screen__network, GUI_STR_NETWORK, GUI_PAGE_NETWORK);
    create_wifi_panel(GUI_Screen__network);
    create_setup_panel(GUI_Screen__network);
    create_operation_panel(GUI_Screen__network);
    create_message(GUI_Screen__network);   // last: over everything
    show_view();                           // the zero view: Wi-Fi off, not set, portal closed
}
