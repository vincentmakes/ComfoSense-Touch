/* PC ("host") renderer for the ComfoSense-Touch LVGL screens.
 *
 * Builds the firmware's own UI (every .c under src/ui) with LVGL 9.1.0 and the
 * repository's include/lv_conf.h, drives it from a script and writes 480 x 480
 * screenshots. It made the screen pictures of the documentation and the
 * website. See README.md for the script language.
 *
 * KEPT BY HAND: shim.cpp is a port of lvgl_touch_read_cb() in src/main.cpp,
 * loop_once() follows loop() there, and the stand-ins below (control_manager_*,
 * screen_*, GUI_update_*_from_cpp, GUI_update_boost_timer_display) follow the
 * firmware's C++ side (src/main.cpp, src/comfoair/control_manager.cpp,
 * src/screen/screen_manager.cpp); net_view below stands for the network
 * view main.cpp fills (GUI_update_network_view(), GUI_take_network_request()). The compiler cannot check them against it:
 * when that code changes, change them too.
 *
 * Time is simulated: each main-loop pass is 1 ms. As in the firmware, the
 * harness never advances the LVGL tick; only drive_slide() in
 * GUI_Navigation.c does, while a page slide runs. A pass runs
 *     lv_timer_handler(); GUI_process_navigation(); GUI_process_display_refresh();
 *     every 5 ms: lv_indev_read(indev);
 * The indev read callback is harness_touch_read_cb() (shim.cpp), which calls
 * harness_touch_read_state() below, a model of touch_read_state() (GT911,
 * 20 ms release delay).
 *
 * Script: one command per line, "<t_ms> command args", t is absolute
 * simulated time; '#' starts a comment line.
 */
#include "lvgl.h"
#include "GUI.h"
#include "i18n/strings.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void harness_touch_read_cb(lv_indev_t* indev, lv_indev_data_t* data);
extern int harness_swipe_results[8];

/* ---- clock ---- */
static unsigned long now_ms = 1000;
unsigned long millis(void) { return now_ms; }
unsigned long micros(void) { return now_ms * 1000; }
void delay(unsigned long ms) { now_ms += ms; }

/* ---- firmware callbacks (control_manager.cpp C wrappers): logged only ---- */
static int stub_calls = 0;
#define CM_STUB(name, args) void name args { stub_calls++; printf("[stub] t=%lu %s\n", now_ms, #name); }
CM_STUB(control_manager_increase_fan_speed, (void))
CM_STUB(control_manager_decrease_fan_speed, (void))
CM_STUB(control_manager_activate_boost, (void))
CM_STUB(control_manager_toggle_mode, (void))
void control_manager_set_temp_profile(uint8_t p) {
    stub_calls++;
    printf("[stub] t=%lu control_manager_set_temp_profile(%u)\n", now_ms, p);
}

/* ---- screen (main.cpp -> ScreenManager) ---- */
static uint8_t bri = 60;
static bool dim = true, pwm = false, scr_on = true;
static int bri_sets = 0, bri_saves = 0, bri_min_set = 1000;
uint8_t screen_get_brightness(void) { return bri; }
void screen_set_brightness(uint8_t b) { bri = b; bri_sets++; if (b < bri_min_set) bri_min_set = b; printf("[stub] t=%lu screen_set_brightness(%u)\n", now_ms, b); }
void screen_save_brightness(void) { bri_saves++; printf("[stub] t=%lu screen_save_brightness (value %u)\n", now_ms, bri); }
bool screen_dimming_available(void) { return dim; }
bool screen_uses_software_pwm(void) { return pwm; }
bool screen_is_on(void) { return scr_on; }

/* night mode, window in minutes of the day (0-1439) */
static bool ntm_on = true, ntm_perm = false;
static uint16_t ntm_start = 22 * 60, ntm_end = 6 * 60;
static int ntm_enable_calls = 0, ntm_window_calls = 0;
bool screen_night_mode_enabled(void) { return ntm_on; }
bool screen_night_mode_permanent(void) { return ntm_perm; }
uint16_t screen_night_start_minute(void) { return ntm_start; }
uint16_t screen_night_end_minute(void) { return ntm_end; }
void screen_set_night_mode_enabled(bool on) {
    ntm_enable_calls++; ntm_on = on;
    printf("[stub] t=%lu screen_set_night_mode_enabled(%d)\n", now_ms, on);
}
void screen_set_night_window(uint16_t s, uint16_t e) {
    ntm_window_calls++; ntm_start = s % 1440; ntm_end = e % 1440;
    printf("[stub] t=%lu screen_set_night_window(%u, %u) = %02u:%02u to %02u:%02u\n", now_ms, s, e,
           s / 60, s % 60, e / 60, e % 60);
}
/* "HH:MM" -> minutes, -1 if not a time */
static int parse_hm(const char* t) {
    int h, m; char extra;
    if (sscanf(t, "%d:%d%c", &h, &m, &extra) != 2) return -1;
    return h * 60 + m;
}

/* page hook (main.cpp: the remote client switches the performance topics with it) */
static int page_hook_calls = 0, page_hook_last = -1;
void screen_page_changed(int page) {
    page_hook_calls++; page_hook_last = page;
    printf("[stub] t=%lu screen_page_changed(%d)\n", now_ms, page);
}
static int lang_change_calls = 0;
void screen_language_changed(void) { lang_change_calls++; printf("[stub] t=%lu screen_language_changed (%s)\n", now_ms, GUI_lang_code(GUI_get_lang())); }

/* ---- control_manager.cpp: the C wrappers that draw the main screen ---- */
void GUI_update_fan_speed_display_from_cpp(uint8_t speed, bool boost) {
    lv_obj_t* img[4] = { GUI_Image__screen__fanspeed0, GUI_Image__screen__fanspeed1,
                         GUI_Image__screen__fanspeed2, GUI_Image__screen__fanspeed3 };
    for (int i = 0; i < 4; i++) lv_obj_set_style_opa(img[i], LV_OPA_0, 0);
    lv_obj_set_style_opa(GUI_Image__screen__fanspeedboost, LV_OPA_0, 0);
    lv_obj_t* active = boost ? GUI_Image__screen__fanspeedboost : speed <= 3 ? img[speed] : NULL;
    if (active) lv_obj_set_style_opa(active, LV_OPA_COVER, 0);
    GUI_request_display_refresh();
    lv_obj_t* parent = lv_obj_get_parent(GUI_Image__screen__fanspeed0);
    if (parent) lv_obj_invalidate(parent);
    if (active) lv_obj_invalidate(active);
}

void GUI_update_temp_profile_display_from_cpp(uint8_t profile) {
    if (profile > 2) return;
    lv_dropdown_set_selected(GUI_Dropdown__screen__modedropdown, profile);
    GUI_request_display_refresh();
    lv_obj_invalidate(GUI_Dropdown__screen__modedropdown);
}

/* -1 MODE (no report yet), 0 AUTO, 1 MANUAL (also for a temporary speed, with the clock) */
static int mode_button_shown = -1;
static void show_mode_button_text(void) {
    GUI_StringId id = mode_button_shown < 0 ? GUI_STR_MODE : mode_button_shown ? GUI_STR_MANUAL : GUI_STR_AUTO;
    lv_label_set_text_static(GUI_Label__screen__autolabel, GUI_tr(id));
}
void GUI_update_mode_button_from_cpp(bool is_manual, bool temporary) {
    if (temporary) is_manual = true;
    mode_button_shown = is_manual ? 1 : 0;
    show_mode_button_text();
    GUI_set_mode_clock(temporary);
    lv_obj_set_style_bg_color(GUI_Button__screen__autobutton,
                              is_manual ? lv_color_make(0, 33, 56) : lv_color_make(255, 200, 2),
                              LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_color(GUI_Label__screen__autolabel,
                                is_manual ? lv_color_make(255, 255, 255) : lv_color_make(0, 0, 0),
                                LV_PART_MAIN | LV_STATE_DEFAULT);
    GUI_request_display_refresh();
    lv_obj_invalidate(GUI_Button__screen__autobutton);
}
void GUI_apply_language__mode_button(void) {
    if (GUI_Label__screen__autolabel == NULL) return;
    show_mode_button_text();
    lv_obj_invalidate(GUI_Button__screen__autobutton);
}

void GUI_update_boost_timer_display(int minutes_remaining) {
    if (minutes_remaining > 0) {
        char timer_text[4];
        if (minutes_remaining > 99) minutes_remaining = 99;
        snprintf(timer_text, sizeof(timer_text), "%02d'", minutes_remaining);
        lv_label_set_text(GUI_Label__screen__boosttimer, timer_text);
        lv_obj_set_style_text_font(GUI_Label__screen__boosttimer, &defaultsmall_1, 0);
        lv_obj_set_style_text_color(GUI_Label__screen__boosttimer, lv_color_hex(0xFFFFFF), 0);
        lv_obj_clear_flag(GUI_Label__screen__boosttimer, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(GUI_Label__screen__boosttimer, LV_OBJ_FLAG_HIDDEN);
    }
    lv_obj_invalidate(GUI_Label__screen__boosttimer);
}

/* ---- network view (main.cpp fills it from the Wi-Fi, portal and time code) ---- */
static GUI_NetworkView_t net_view;
static int wifi_icon = -1;   /* last "wifi" action (the icon starts not connected) */
static const char* const net_req_names[] = { "none", "wifi_on", "wifi_off", "start", "stop" };
/* "net key=value ...": changes the given fields of the view and hands it over.
 * Keys: on locked state(0-3) ssid portal stop min ap pass addr client time(0-2);
 * ssid= (nothing after =) is "". "net zero" starts from the zeroed view. */
static bool net_set(const char* args) {
    char buf[256]; snprintf(buf, sizeof buf, "%s", args);
    for (char* tok = strtok(buf, " "); tok; tok = strtok(NULL, " ")) {
        if (!strcmp(tok, "zero")) { memset(&net_view, 0, sizeof net_view); continue; }
        char* eq = strchr(tok, '=');
        if (!eq) return false;
        *eq = 0; const char* v = eq + 1; int n = atoi(v);
        if (!strcmp(tok, "on")) net_view.wifi_on = n != 0;
        else if (!strcmp(tok, "locked")) net_view.wifi_locked = n != 0;
        else if (!strcmp(tok, "state")) net_view.wifi_state = (uint8_t)n;
        else if (!strcmp(tok, "ssid")) snprintf(net_view.ssid, sizeof net_view.ssid, "%s", v);
        else if (!strcmp(tok, "portal")) net_view.portal_open = n != 0;
        else if (!strcmp(tok, "stop")) net_view.portal_can_stop = n != 0;
        else if (!strcmp(tok, "min")) net_view.portal_minutes_left = (uint16_t)n;
        else if (!strcmp(tok, "ap")) snprintf(net_view.ap_name, sizeof net_view.ap_name, "%s", v);
        else if (!strcmp(tok, "pass")) snprintf(net_view.ap_pass, sizeof net_view.ap_pass, "%s", v);
        else if (!strcmp(tok, "addr")) snprintf(net_view.portal_addr, sizeof net_view.portal_addr, "%s", v);
        else if (!strcmp(tok, "client")) net_view.client_mode = n != 0;
        else if (!strcmp(tok, "time")) net_view.time_source = (uint8_t)n;
        else return false;
    }
    GUI_update_network_view(&net_view);
    return true;
}

/* ---- frame buffer ---- */
static uint16_t fb[480 * 480];
static int flushes = 0;
static void flush_cb(lv_display_t* d, const lv_area_t* a, uint8_t* px) {
    int w = a->x2 - a->x1 + 1;
    for (int y = a->y1; y <= a->y2; y++) memcpy(&fb[y * 480 + a->x1], px + (y - a->y1) * w * 2, w * 2);
    flushes++;
    lv_display_flush_ready(d);
}
static void write_ppm(const char* path) {
    FILE* f = fopen(path, "wb");
    if (!f) { perror(path); exit(1); }
    fprintf(f, "P6\n480 480\n255\n");
    for (int i = 0; i < 480 * 480; i++) {
        uint16_t v = fb[i];
        unsigned char rgb[3] = { (unsigned char)(((v >> 11) & 0x1f) * 255 / 31),
                                 (unsigned char)(((v >> 5) & 0x3f) * 255 / 63),
                                 (unsigned char)((v & 0x1f) * 255 / 31) };
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
}

/* ---- touch model (touch_read_state in main.cpp) ---- */
static bool finger = false;
static int fx = 0, fy = 0;
static bool moving = false;
static int mx0, my0, mx1, my1;
static unsigned long mt0, mt1;
static int16_t last_x, last_y;
static bool rot180 = false;   /* --rot180: Rev 4 input path */
static bool touch_active = false;
static unsigned long last_touch_seen = 0;

void harness_touch_read_state(lv_indev_t* indev, lv_indev_data_t* data) {
    (void)indev;
    if (finger) {
        last_touch_seen = now_ms;
        /* Script X Y = raw GT911 point. --rot180: the firmware's V4 flip in
         * touch_read_state() (LVGL then transforms it by the rotation again) */
        last_x = (int16_t)(rot180 ? 479 - fx : fx);
        last_y = (int16_t)(rot180 ? 479 - fy : fy);
        if (!scr_on) { scr_on = true; printf("[screen] t=%lu woken by touch\n", now_ms); }  /* onTouchDetected() */
    }
    unsigned long since = now_ms - last_touch_seen;
    if (finger && !touch_active) {
        touch_active = true;
        data->state = LV_INDEV_STATE_PRESSED;
    } else if (touch_active && since < 20) {
        data->state = LV_INDEV_STATE_PRESSED;
    } else if (touch_active) {
        touch_active = false;
        data->state = LV_INDEV_STATE_RELEASED;
    } else {
        data->state = LV_INDEV_STATE_RELEASED;
    }
    data->point.x = last_x;
    data->point.y = last_y;
}

/* ---- loop ---- */
static lv_indev_t* indev;
static unsigned long last_read = 0;
static bool warned_anim = false;
static unsigned long anim_warnings = 0;
static uint32_t last_tick = 0;
static unsigned long tick_moves = 0;

#define PAGES 4
static lv_obj_t* const* const screens[PAGES] = { &GUI_Screen__screen, &GUI_Screen__advanced, &GUI_Screen__settings, &GUI_Screen__network };
static const char* const page_names[PAGES] = { "main", "performance", "settings", "network" };

static bool slide_anim_running(void) {
    for (int i = 0; i < PAGES; i++) if (*screens[i] && lv_anim_get(*screens[i], NULL)) return true;
    return false;
}

static void loop_once(void) {
    if (moving) {
        if (now_ms >= mt1) { fx = mx1; fy = my1; moving = false; }
        else {
            fx = mx0 + (int)((long)(mx1 - mx0) * (long)(now_ms - mt0) / (long)(mt1 - mt0));
            fy = my0 + (int)((long)(my1 - my0) * (long)(now_ms - mt0) / (long)(mt1 - mt0));
        }
    }
    lv_timer_handler();
    GUI_process_navigation();
    GUI_process_display_refresh();
    if (now_ms - last_read >= 5) { lv_indev_read(indev); last_read = now_ms; }

    uint32_t t = lv_tick_get();
    if (t != last_tick) { tick_moves++; last_tick = t; }
    int n = lv_anim_count_running();
    if (n > 0 && !slide_anim_running()) {
        anim_warnings++;
        if (!warned_anim) { printf("[warn] t=%lu %d animation(s) pending outside a page slide\n", now_ms, n); warned_anim = true; }
    } else {
        warned_anim = false;
    }
    now_ms++;
}

static int page_index(const char* name) {
    for (int i = 0; i < PAGES; i++) if (!strcmp(name, page_names[i])) return i;
    return -1;
}
static const char* page_name(void) {
    lv_obj_t* a = lv_screen_active();
    for (int i = 0; i < PAGES; i++) if (a == *screens[i]) return page_names[i];
    return "?";
}

/* ---- actions ---- */
/* The page at once, without a swipe and without the slide: the firmware's
 * own instant change (as under software PWM dimming, show_page()) */
static bool goto_page(int page) {
    bool was = pwm;
    pwm = true;
    bool ok = GUI_request_page((GUI_Page_t)page);
    GUI_process_navigation();
    pwm = was;
    return ok || lv_screen_active() == *screens[page];
}

static void sample_state(void) {
    GUI_update_boost_timer_display(0);
    GUI_update_fan_speed_display_from_cpp(2, false);
    GUI_update_mode_button_from_cpp(false, false);
    static char a[16], b[16], c[16], d[16];
    snprintf(a, sizeof a, "%.1f°C", 21.5); lv_label_set_text(GUI_Label__screen__insideTemp, a);
    snprintf(b, sizeof b, "%.1f°C", 8.3);  lv_label_set_text(GUI_Label__screen__outsideTemp, b);
    snprintf(c, sizeof c, "%.0f%%", 45.0); lv_label_set_text(GUI_Label__screen__insideHum, c);
    snprintf(d, sizeof d, "%.0f%%", 62.0); lv_label_set_text(GUI_Label__screen__outsideHum, d);
    GUI_set_filter_days(87);                    /* FilterDataManager */
    lv_label_set_text(GUI_Label__screen__time, "14:32");
    GUI_set_date(19, 12, 2026);                 /* TimeManager */
    GUI_request_display_refresh();
}

/* error TEXT, error none: as ErrorDataManager::setErrors(), "\\n" in the script
 * is a line break. The text belongs to ErrorSet::screenLines() (unit_errors.h). */
static void set_unit_error(const char* arg) {
    char lines[256]; size_t k = 0;
    for (const char* p = arg; *p; p++) {
        if (p[0] == '\\' && p[1] == 'n') { lines[k++] = '\n'; p++; }
        else lines[k++] = *p;
    }
    lines[k] = 0;
    GUI_set_unit_error(strcmp(lines, "none") ? lines : NULL);
    GUI_request_display_refresh();
    lv_obj_invalidate(GUI_Label__screen__filter);
    lv_obj_invalidate(GUI_Image__screen__image);
}

/* Fan data as FanDataManager would send it. Heat recovery 87 %:
 * (supply 19.4 - outdoor 3.0) / (extract 21.85 - outdoor 3.0) = 0.87 */
static void fan_data(bool any) {
    GUI_FanData_t fd;
    memset(&fd, 0, sizeof fd);
    if (any) {
        fd.valid = 0xFFFFFFFFu;
        fd.supply_duty = 42; fd.exhaust_duty = 39;
        fd.supply_flow = 204; fd.exhaust_flow = 198;
        fd.supply_rpm = 1920; fd.exhaust_rpm = 2030;
        fd.power = 38;
        fd.specific_power = 38.0f / ((204 + 198) / 2.0f);
        fd.flow_balance = 3;  /* (204 - 198) / 201 */
        fd.bypass_open = 0;
        fd.heat_recovery = 87;
        fd.supply_air_temp = 19.4f;
        fd.heat_saved = 412; fd.energy_used_ytd = 186; fd.heat_saved_ytd = 2140;
    }
    GUI_update_fan_data(&fd);
}

static void device_info(bool connected) {
    GUI_DeviceInfo_t di;
    memset(&di, 0, sizeof di);
    snprintf(di.firmware, sizeof di.firmware, "2.0.0 (bridge)");
    di.wifi_connected = connected;
    if (connected) snprintf(di.ip, sizeof di.ip, "192.168.1.42");
    di.rssi = -55;
    di.mqtt_connected = connected;
    GUI_update_device_info(&di);
}

static void init_brightness(void) { GUI_settings_init_brightness(); }
static void init_night(void) {
    GUI_settings_init_night_mode();
    GUI_request_display_refresh();
}

static void dump_mem(const char* what) {
    lv_mem_monitor_t m;
    lv_mem_monitor(&m);
    printf("[mem] %s (t=%lu): total %zu B, used %zu B (%u%%), max used %zu B, biggest free %zu B, frag %u%%\n",
           what, now_ms, (size_t)m.total_size, (size_t)(m.total_size - m.free_size), m.used_pct,
           (size_t)m.max_used, (size_t)m.free_biggest_size, m.frag_pct);
}

static void scrollcheck_obj(lv_obj_t* o, int depth) {
    if (lv_obj_has_flag(o, LV_OBJ_FLAG_SCROLLABLE)) {
        int32_t st = lv_obj_get_scroll_top(o), sb = lv_obj_get_scroll_bottom(o);
        int32_t sl = lv_obj_get_scroll_left(o), sr = lv_obj_get_scroll_right(o);
        if (st > 0 || sb > 0 || sl > 0 || sr > 0) {
            lv_area_t a; lv_obj_get_coords(o, &a);
            printf("[scroll] depth %d obj %p (%d,%d)-(%d,%d) clickable %d overflow t%d b%d l%d r%d\n", depth, (void*)o,
                   (int)a.x1, (int)a.y1, (int)a.x2, (int)a.y2, lv_obj_has_flag(o, LV_OBJ_FLAG_CLICKABLE),
                   (int)st, (int)sb, (int)sl, (int)sr);
        }
    }
    for (uint32_t i = 0; i < lv_obj_get_child_count(o); i++) scrollcheck_obj(lv_obj_get_child(o, i), depth + 1);
}

/* ---- objects by name (coords, pressed) ---- */
static bool obj_shown(lv_obj_t* o) {
    for (; o; o = lv_obj_get_parent(o)) if (lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN)) return false;
    return true;
}
/* First object of a class in a tree, depth first */
static lv_obj_t* find_class(lv_obj_t* o, const lv_obj_class_t* cls) {
    if (!o) return NULL;
    if (lv_obj_check_type(o, cls)) return o;
    for (uint32_t i = 0; i < lv_obj_get_child_count(o); i++) {
        lv_obj_t* r = find_class(lv_obj_get_child(o, i), cls);
        if (r) return r;
    }
    return NULL;
}
/* The settings objects are static in screen_settings.c; found by the tree:
 * night switch = the screen's lv_switch; its panel holds the four stepper
 * buttons (start -, start +, end -, end +, in creation order) and the two
 * time labels (font_1) */
static lv_obj_t* night_switch_obj(void) { return find_class(GUI_Screen__settings, &lv_switch_class); }
static lv_obj_t* night_child(const lv_obj_class_t* cls, const lv_font_t* font, int n) {
    lv_obj_t* sw = night_switch_obj();
    lv_obj_t* panel = sw ? lv_obj_get_parent(sw) : NULL;
    for (uint32_t i = 0; panel && i < lv_obj_get_child_count(panel); i++) {
        lv_obj_t* o = lv_obj_get_child(panel, i);
        if (!lv_obj_check_type(o, cls)) continue;
        if (font && lv_obj_get_style_text_font(o, LV_PART_MAIN) != font) continue;
        if (n-- == 0) return o;
    }
    return NULL;
}
/* Label of the language button: the settings label whose text is a language name */
static lv_obj_t* find_lang_label(lv_obj_t* o) {
    if (!o) return NULL;
    if (lv_obj_check_type(o, &lv_label_class))
        for (int i = 0; i < GUI_LANG_COUNT; i++) if (lv_label_get_text(o) == GUI_lang_name((GUI_Lang)i)) return o;
    for (uint32_t i = 0; i < lv_obj_get_child_count(o); i++) {
        lv_obj_t* r = find_lang_label(lv_obj_get_child(o, i));
        if (r) return r;
    }
    return NULL;
}
/* Page dot i of a screen: its 8 x 8 children, left to right (GUI_create_page_dots) */
static lv_obj_t* page_dot(lv_obj_t* scr, int n) {
    lv_obj_t* dots[GUI_PAGE_COUNT]; int k = 0;
    if (scr) lv_obj_update_layout(scr);   /* a screen not shown yet has no layout */
    for (uint32_t i = 0; scr && i < lv_obj_get_child_count(scr) && k < GUI_PAGE_COUNT; i++) {
        lv_obj_t* o = lv_obj_get_child(scr, i);
        if (lv_obj_get_child_count(o) == 0 && lv_obj_get_width(o) == 8 && lv_obj_get_height(o) == 8) dots[k++] = o;
    }
    for (int a = 0; a < k; a++) for (int b = a + 1; b < k; b++)
        if (lv_obj_get_x(dots[b]) < lv_obj_get_x(dots[a])) { lv_obj_t* t = dots[a]; dots[a] = dots[b]; dots[b] = t; }
    return n < k ? dots[n] : NULL;
}
/* Network screen objects (static in screen_network.c), found by the tree:
 * the message is the screen's last child (shade > box > title, body, two
 * buttons); the setup button is the screen's first lv_button */
static lv_obj_t* net_shade(void) { return GUI_Screen__network ? lv_obj_get_child(GUI_Screen__network, -1) : NULL; }
static lv_obj_t* net_msg_button(int i) {
    lv_obj_t* sh = net_shade(); lv_obj_t* box = sh ? lv_obj_get_child(sh, 0) : NULL;
    return box ? lv_obj_get_child(box, 2 + i) : NULL;
}
static lv_obj_t* net_qr(void) { return find_class(GUI_Screen__network, &lv_qrcode_class); }
/* none, off (Turn Wi-Fi off?) or client (Wi-Fi stays on) */
static const char* net_msg_kind(void) {
    lv_obj_t* sh = net_shade();
    if (!sh || lv_obj_has_flag(sh, LV_OBJ_FLAG_HIDDEN)) return "none";
    return lv_obj_has_flag(net_msg_button(1), LV_OBJ_FLAG_HIDDEN) ? "client" : "off";
}

static lv_obj_t* open_list(void) {
    lv_obj_t* list = lv_dropdown_is_open(GUI_Dropdown__screen__modedropdown) ? lv_dropdown_get_list(GUI_Dropdown__screen__modedropdown) : NULL;
    return list && obj_shown(list) ? list : NULL;
}

static lv_obj_t* named(const char* n) {
    if (!strcmp(n, "plus")) return GUI_Button__screen__BSpeedPlus;
    if (!strcmp(n, "minus")) return GUI_Button__screen__BSpeedMinus;
    if (!strcmp(n, "boost")) return GUI_Button__screen__buttonspeedboost;
    if (!strcmp(n, "mode")) return GUI_Button__screen__autobutton;
    if (!strcmp(n, "modeclock")) return GUI_Clock__screen__mode;
    if (!strcmp(n, "profile") || !strcmp(n, "dropdown")) return GUI_Dropdown__screen__modedropdown;
    if (!strcmp(n, "list")) return open_list();
    if (!strcmp(n, "wifi")) return GUI_Image__screen__wifi;
    if (!strcmp(n, "filter")) return GUI_Label__screen__filter;
    if (!strcmp(n, "warnicon")) return GUI_Image__screen__image;
    if (!strcmp(n, "toppanel")) return GUI_Panel__screen__panel;
    if (!strcmp(n, "fan")) return GUI_Image__screen__fanspeed0;
    if (!strcmp(n, "hub")) return GUI_Button__screen__centerfan;
    if (!strcmp(n, "timer")) return GUI_Label__screen__boosttimer;
    if (!strcmp(n, "insideTemp")) return GUI_Label__screen__insideTemp;
    if (!strcmp(n, "outsideTemp")) return GUI_Label__screen__outsideTemp;
    if (!strcmp(n, "insideHum")) return GUI_Label__screen__insideHum;
    if (!strcmp(n, "outsideHum")) return GUI_Label__screen__outsideHum;
    if (!strcmp(n, "slider")) return GUI_Slider__settings__brightness;
    if (!strcmp(n, "brightpanel")) return GUI_Panel__settings__brightness;
    if (!strcmp(n, "pct")) return GUI_Panel__settings__brightness ? lv_obj_get_child(GUI_Panel__settings__brightness, 1) : NULL;
    if (!strcmp(n, "switch")) return night_switch_obj();
    if (!strcmp(n, "nightpanel")) { lv_obj_t* s = night_switch_obj(); return s ? lv_obj_get_parent(s) : NULL; }
    if (!strcmp(n, "startMinus")) return night_child(&lv_button_class, NULL, 0);
    if (!strcmp(n, "startPlus")) return night_child(&lv_button_class, NULL, 1);
    if (!strcmp(n, "endMinus")) return night_child(&lv_button_class, NULL, 2);
    if (!strcmp(n, "endPlus")) return night_child(&lv_button_class, NULL, 3);
    if (!strcmp(n, "startTime")) return night_child(&lv_label_class, &font_1, 0);
    if (!strcmp(n, "endTime")) return night_child(&lv_label_class, &font_1, 1);
    if (!strcmp(n, "lang")) { lv_obj_t* l = find_lang_label(GUI_Screen__settings); return l ? lv_obj_get_parent(l) : NULL; }
    if (!strcmp(n, "devicepanel")) {   /* the DEVICE panel: the language button sits on its title line */
        lv_obj_t* l = find_lang_label(GUI_Screen__settings);
        return l ? lv_obj_get_parent(lv_obj_get_parent(l)) : NULL;
    }
    if (!strcmp(n, "langlabel")) return find_lang_label(GUI_Screen__settings);
    if (!strcmp(n, "dimnote")) {   /* the note of the brightness panel while dimming is not available */
        lv_obj_t* p = GUI_Panel__settings__brightness;
        for (uint32_t i = 0; p && i < lv_obj_get_child_count(p); i++) {
            lv_obj_t* o = lv_obj_get_child(p, i);
            if (lv_obj_check_type(o, &lv_label_class) && lv_label_get_text(o) == GUI_tr(GUI_STR_DIMMING_OFF_NOTE)) return o;
        }
        return NULL;
    }
    if (!strcmp(n, "netswitch")) return find_class(GUI_Screen__network, &lv_switch_class);
    if (!strcmp(n, "setupbtn")) return find_class(GUI_Screen__network, &lv_button_class);
    if (!strcmp(n, "qr")) return net_qr();
    if (!strcmp(n, "qrbox")) { lv_obj_t* q = net_qr(); return q ? lv_obj_get_parent(q) : NULL; }
    if (!strcmp(n, "msgshade")) return net_shade();
    if (!strcmp(n, "msgbox")) { lv_obj_t* sh = net_shade(); return sh ? lv_obj_get_child(sh, 0) : NULL; }
    if (!strcmp(n, "msgbtn0")) return net_msg_button(0);
    if (!strcmp(n, "msgbtn1")) return net_msg_button(1);
    /* labels of the network panels, by their place in the tree (screen_network.c):
     * screen: title, 4 dots, WI-FI, SETUP, OPERATION panel, message */
    if (GUI_Screen__network && !strncmp(n, "net", 3)) {
        lv_obj_t* wifi = lv_obj_get_child(GUI_Screen__network, 1 + GUI_PAGE_COUNT);
        lv_obj_t* setup = lv_obj_get_child(GUI_Screen__network, 2 + GUI_PAGE_COUNT);
        lv_obj_t* oper = lv_obj_get_child(GUI_Screen__network, 3 + GUI_PAGE_COUNT);
        if (!strcmp(n, "netwifipanel")) return wifi;
        if (!strcmp(n, "netsetuppanel")) return setup;
        if (!strcmp(n, "netoppanel")) return oper;
        if (!strcmp(n, "netssid")) return lv_obj_get_child(wifi, 3);
        if (!strcmp(n, "netstatus")) return lv_obj_get_child(wifi, 5);
        if (!strcmp(n, "nethint2")) return lv_obj_get_child(lv_obj_get_child(setup, 2), 1);
        if (!strcmp(n, "netapname")) return lv_obj_get_child(lv_obj_get_child(setup, 3), 2);
        if (!strcmp(n, "netcloses")) return lv_obj_get_child(lv_obj_get_child(setup, 3), 8);
        if (!strcmp(n, "netmode")) return lv_obj_get_child(oper, 2);
        if (!strcmp(n, "nettime")) return lv_obj_get_child(oper, 4);
        if (!strcmp(n, "netmsgtitle")) return lv_obj_get_child(lv_obj_get_child(net_shade(), 0), 0);
    }
    /* dotN: page dot N of the shown page; PAGE.dotN: of that page */
    const char* dot = strstr(n, "dot");
    if (dot && dot[3] >= '0' && dot[3] < '0' + GUI_PAGE_COUNT && !dot[4]) {
        if (dot == n) return page_dot(lv_screen_active(), dot[3] - '0');
        char pg[16]; size_t len = (size_t)(dot - n);
        if (len < 2 || len > sizeof pg || n[len - 1] != '.') return NULL;
        memcpy(pg, n, len - 1); pg[len - 1] = 0;
        int p = page_index(pg);
        return p >= 0 ? page_dot(*screens[p], dot[3] - '0') : NULL;
    }
    return NULL;
}

/* Names "coords all" reports, in this order */
static const char* const coord_names[] = {
    "minus", "plus", "boost", "mode", "modeclock", "profile", "list", "item0", "item1", "item2",
    "main.dot0", "main.dot1", "main.dot2", "main.dot3",
    "performance.dot0", "performance.dot1", "performance.dot2", "performance.dot3",
    "settings.dot0", "settings.dot1", "settings.dot2", "settings.dot3",
    "network.dot0", "network.dot1", "network.dot2", "network.dot3",
    "fan", "hub", "timer", "insideTemp", "outsideTemp", "insideHum", "outsideHum", "wifi", "filter", "warnicon", "toppanel",
    "brightpanel", "slider", "pct", "nightpanel", "switch", "startMinus", "startPlus", "endMinus", "endPlus",
    "startTime", "endTime", "lang", "langlabel", "devicepanel",
    "netswitch", "setupbtn", "qrbox", "qr", "msgshade", "msgbox", "msgbtn0", "msgbtn1",
    "netwifipanel", "netsetuppanel", "netoppanel", "netstatus", "netcloses", "nettime",
};

/* [coords] NAME X Y W H EXT: the object's rectangle and its extended click
 * area (LVGL's ext_click_pad, pixels on each side). itemN: option N of the
 * open profile list, the band LVGL's get_id_on_point() maps to it. */
static bool print_coords(const char* n) {
    lv_area_t a; int ext = 0;
    if (!strncmp(n, "item", 4) && n[4] >= '0' && n[4] <= '9' && !n[5]) {
        lv_obj_t* list = open_list();
        uint32_t i = (uint32_t)(n[4] - '0');
        if (!list || i >= lv_dropdown_get_option_count(GUI_Dropdown__screen__modedropdown)) return false;
        lv_obj_t* label = lv_obj_get_child(list, 0);
        lv_obj_update_layout(list);
        lv_area_t la; lv_obj_get_coords(list, &la);
        lv_area_t lb; lv_obj_get_coords(label, &lb);
        int32_t font_h = lv_font_get_line_height(lv_obj_get_style_text_font(label, LV_PART_MAIN));
        int32_t ls = lv_obj_get_style_text_line_space(label, LV_PART_MAIN);
        int32_t h = font_h + ls;
        a.x1 = la.x1; a.x2 = la.x2;
        a.y1 = lb.y1 - ls / 2 + (int32_t)i * h;
        a.y2 = a.y1 + h - 1;
    } else {
        lv_obj_t* o = named(n);
        if (!o) return false;
        lv_obj_update_layout(o);
        lv_obj_get_coords(o, &a);
        lv_area_t c; lv_obj_get_click_area(o, &c);
        ext = (int)(a.x1 - c.x1);
    }
    printf("[coords] %s %d %d %d %d %d\n", n, (int)a.x1, (int)a.y1, (int)(a.x2 - a.x1 + 1), (int)(a.y2 - a.y1 + 1), ext);
    return true;
}

/* ---- language checks: fit and glyphs ---- */
static const char* obj_desc(lv_obj_t* o, char* buf, size_t n) {
    if (lv_obj_check_type(o, &lv_label_class)) snprintf(buf, n, "label '%s'", lv_label_get_text(o));
    else if (lv_obj_check_type(o, &lv_button_class)) snprintf(buf, n, "button");
    else if (lv_obj_check_type(o, &lv_switch_class)) snprintf(buf, n, "switch");
    else if (lv_obj_check_type(o, &lv_slider_class)) snprintf(buf, n, "slider");
    else if (lv_obj_check_type(o, &lv_arc_class)) snprintf(buf, n, "arc");
    else if (lv_obj_check_type(o, &lv_image_class)) snprintf(buf, n, "image");
    else if (lv_obj_check_type(o, &lv_dropdown_class)) snprintf(buf, n, "dropdown");
    else snprintf(buf, n, "obj %dx%d", (int)lv_obj_get_width(o), (int)lv_obj_get_height(o));
    return buf;
}
static void content_area(lv_obj_t* o, lv_area_t* a) {
    lv_obj_get_coords(o, a);
    int32_t b = lv_obj_get_style_border_width(o, 0);
    a->x1 += lv_obj_get_style_pad_left(o, 0) + b;
    a->x2 -= lv_obj_get_style_pad_right(o, 0) + b;
}
static int text_w(const char* t, const lv_font_t* f, int32_t letter_space) {
    lv_point_t sz; lv_text_get_size(&sz, t, f, letter_space, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    return (int)sz.x;
}
static bool is_flex_row(lv_obj_t* o) { return lv_obj_get_style_layout(o, 0) == LV_LAYOUT_FLEX; }

/* A shown label fits when (1) it lies inside the content area of its box (the
 * parent, or for a label in a flex row the row's parent), at least 4 px from a
 * button's edges, and a label placed at x from the left keeps the same margin
 * on the right (at most 20 px); (2) it keeps 4 px from every shown sibling it
 * shares lines with (its own row's siblings and the row's siblings). */
static int fit_label(lv_obj_t* l, const char* screen) {
    if (!obj_shown(l)) return 0;
    const char* t = lv_label_get_text(l);
    if (!t || !t[0]) return 0;
    lv_obj_update_layout(l);
    lv_area_t a; lv_obj_get_coords(l, &a);
    lv_obj_t* p = lv_obj_get_parent(l);
    lv_obj_t* box = p;
    lv_obj_t* self = l;                 /* the object whose siblings are checked */
    if (is_flex_row(p) && lv_obj_get_parent(p)) { box = lv_obj_get_parent(p); self = p; }
    lv_area_t ca; content_area(box, &ca);
    lv_area_t bc; lv_obj_get_coords(box, &bc);
    int x1_min = ca.x1, x2_max = ca.x2;
    /* in a button: at least 4 px from its edges (the buttons have no padding
     * that matters for a centred text) */
    bool button = lv_obj_check_type(box, &lv_button_class);
    if (button) { x1_min = bc.x1 + 4; x2_max = bc.x2 - 4; }
    /* top panel of the main screen: the texts are placed by hand (centred on
     * fixed points), up to 8 px from the panel's edge, between their neighbours */
    if (box == GUI_Panel__screen__panel) { x1_min = bc.x1 + 8; x2_max = bc.x2 - 8; }
    lv_area_t sc; lv_obj_get_coords(self, &sc);
    /* a fixed slot (one line, cut at its end, e.g. a tile caption): the slot
     * may end 4 px before the box edge, the text must fit the slot (below) */
    bool slot = self == l && lv_label_get_long_mode(l) == LV_LABEL_LONG_CLIP &&
                lv_obj_get_style_width(l, 0) != LV_SIZE_CONTENT;
    if (slot) { if (x2_max > bc.x2 - 4) x2_max = bc.x2 - 4; }
    else if (lv_obj_get_style_align(self, 0) == LV_ALIGN_DEFAULT && !button) {
        int inset = (int)(sc.x1 - bc.x1);
        if (inset > 20) inset = 20;
        if (inset > 0 && x2_max > bc.x2 - inset) x2_max = bc.x2 - inset;
    }
    const lv_font_t* f = lv_obj_get_style_text_font(l, 0);
    /* a text that wraps (fixed width): its lines fit the width; it ends 12 px
     * above its box's bottom and 8 px above what lies under it (the mock's
     * limits for the setup hints and the message body) */
    bool wrap = lv_label_get_long_mode(l) == LV_LABEL_LONG_WRAP && lv_obj_get_style_width(l, 0) != LV_SIZE_CONTENT;
    int tw = wrap ? (int)lv_obj_get_content_width(l) : text_w(t, f, lv_obj_get_style_text_letter_space(l, 0));
    bool ok = a.x1 >= x1_min && a.x2 <= x2_max;
    char why[200] = "";
    if (!ok) snprintf(why, sizeof why, "outside its box x %d..%d", x1_min, x2_max);
    /* label narrower than its text (fixed width): would wrap or clip */
    if (!wrap) {
        int32_t cw = lv_obj_get_content_width(l);
        if (cw < tw) { ok = false; snprintf(why + strlen(why), sizeof why - strlen(why), " text %d px > label %d px", tw, (int)cw); }
    } else {
        lv_point_t sz;
        lv_text_get_size(&sz, t, f, lv_obj_get_style_text_letter_space(l, 0), lv_obj_get_style_text_line_space(l, 0),
                         lv_obj_get_content_width(l), LV_TEXT_FLAG_NONE);
        if (sz.y > lv_obj_get_content_height(l)) { ok = false; snprintf(why + strlen(why), sizeof why - strlen(why), " text %d px high > label %d px", (int)sz.y, (int)lv_obj_get_content_height(l)); }
        if (a.y2 > bc.y2 - 12) { ok = false; snprintf(why + strlen(why), sizeof why - strlen(why), " ends at y %d, less than 12 px above its box (%d)", (int)a.y2, (int)bc.y2); }
    }
    lv_obj_t* sp = lv_obj_get_parent(self);
    for (uint32_t i = 0; sp && i < lv_obj_get_child_count(sp); i++) {
        lv_obj_t* o = lv_obj_get_child(sp, i);
        if (o == self || !obj_shown(o)) continue;
        lv_area_t b; lv_obj_get_coords(o, &b);
        /* 8 px from the QR code (mock), 4 px from anything else */
        int gap = lv_obj_get_child_count(o) == 1 && lv_obj_check_type(lv_obj_get_child(o, 0), &lv_qrcode_class) ? 8 : 4;
        bool vert = !(b.y2 < sc.y1 || b.y1 > sc.y2 + (wrap ? 8 : 0));
        bool horiz = !(b.x2 + gap < sc.x1 || b.x1 > sc.x2 + gap);
        /* a full-size background box (same size as the parent) is not a neighbour */
        if (lv_obj_get_width(o) >= lv_obj_get_width(sp) - 1) continue;
        if (vert && horiz) {
            char d[96]; ok = false;
            snprintf(why + strlen(why), sizeof why - strlen(why), " within 4 px of %s (%d..%d)", obj_desc(o, d, sizeof d), (int)b.x1, (int)b.x2);
        }
    }
    char d[96];
    printf("[fit] %s %s: x %d..%d (%d px) %s%s\n", screen, obj_desc(l, d, sizeof d), (int)a.x1, (int)a.x2, tw,
           ok ? "ok" : "FAIL ", why);
    return ok ? 0 : 1;
}
/* Texts that depend on the language: a text of the word list (bound or
 * copied, e.g. "connected"), the filter line, the date, the mode button, the
 * language button. Numbers and units alone are the same everywhere. */
static bool language_text(lv_obj_t* l) {
    if (l == GUI_Label__screen__filter || l == GUI_Label__screen__date || l == GUI_Label__screen__autolabel) return true;
    /* the network screen: every text (word list, composed lines, names) */
    if (GUI_Screen__network && lv_obj_get_screen(l) == GUI_Screen__network) return true;
    const char* t = lv_label_get_text(l);
    /* "--" (no time source) is in the word list, but it is no word: the
     * performance tiles' "--" are not checked */
    if (!strcmp(t, GUI_tr(GUI_STR_NET_TIME_NONE))) return false;
    for (int id = 0; id < GUI_STR_COUNT; id++) if (!strcmp(t, GUI_tr((GUI_StringId)id))) return true;
    for (int i = 0; i < GUI_LANG_COUNT; i++) if (!strcmp(t, GUI_lang_name((GUI_Lang)i))) return true;
    return false;
}
static int fit_tree(lv_obj_t* o, const char* screen) {
    int fails = 0;
    if (lv_obj_check_type(o, &lv_label_class) && language_text(o)) fails += fit_label(o, screen);
    for (uint32_t i = 0; i < lv_obj_get_child_count(o); i++) fails += fit_tree(lv_obj_get_child(o, i), screen);
    return fails;
}
/* Every option of the temperature profile dropdown inside the dropdown's
 * content area, and the open list inside the screen */
static int fit_dropdown(void) {
    lv_obj_t* dd = GUI_Dropdown__screen__modedropdown;
    lv_obj_update_layout(dd);
    lv_area_t ca; content_area(dd, &ca);
    lv_area_t dc; lv_obj_get_coords(dd, &dc);
    ca.x2 = dc.x2 - 4;   /* the down symbol is not drawn: up to 4 px from the edge, as in a button */
    /* without a symbol LVGL centres the text in the whole button: 4 px from both edges */
    if (lv_dropdown_get_symbol(dd) == NULL) ca.x1 = dc.x1 + 4;
    const lv_font_t* f = lv_obj_get_style_text_font(dd, 0);
    int fails = 0;
    char opt[64];
    uint32_t n = lv_dropdown_get_option_count(dd);
    for (uint32_t i = 0; i < n; i++) {
        const char* all = lv_dropdown_get_options(dd);
        /* option i */
        const char* st = all; for (uint32_t k = 0; k < i; k++) st = strchr(st, '\n') + 1;
        const char* en = strchr(st, '\n'); size_t len = en ? (size_t)(en - st) : strlen(st);
        memcpy(opt, st, len); opt[len] = 0;
        int tw = text_w(opt, f, lv_obj_get_style_text_letter_space(dd, 0));
        int room = (int)(ca.x2 - ca.x1 + 1);
        bool ok = tw <= room;
        printf("[fit] main dropdown option '%s': %d px, room %d px %s\n", opt, tw, room, ok ? "ok" : "FAIL");
        if (!ok) fails++;
    }
    lv_obj_t* list = lv_dropdown_get_list(dd);
    if (list && obj_shown(list)) {
        lv_obj_update_layout(list);
        lv_area_t la; lv_obj_get_coords(list, &la);
        bool ok = la.x1 >= 0 && la.x2 <= 479 && la.y2 <= 479;
        printf("[fit] main dropdown list (%d,%d)-(%d,%d) %s\n", (int)la.x1, (int)la.y1, (int)la.x2, (int)la.y2, ok ? "ok" : "FAIL");
        if (!ok) fails++;
    }
    return fails;
}

/* Letters of a text against a font with its fallbacks: every one found, no
 * placeholder (lv_font_get_glyph_dsc, as the label drawing does) */
static int utf8_next(const char** p) {
    const unsigned char* s = (const unsigned char*)*p;
    int c = *s, n = 0;
    if (c < 0x80) n = 0; else if ((c & 0xE0) == 0xC0) { c &= 0x1F; n = 1; } else if ((c & 0xF0) == 0xE0) { c &= 0x0F; n = 2; } else { c &= 0x07; n = 3; }
    s++;
    for (int i = 0; i < n; i++, s++) c = (c << 6) | (*s & 0x3F);
    *p = (const char*)s;
    return c;
}
static int glyphs_ok(const char* text, const lv_font_t* f, const char* where) {
    int missing = 0;
    for (const char* p = text; *p;) {
        int c = utf8_next(&p);
        if (c == '\n') continue;
        lv_font_glyph_dsc_t g; memset(&g, 0, sizeof g);
        bool found = lv_font_get_glyph_dsc(f, &g, (uint32_t)c, 0);
        if (!found || g.is_placeholder) {
            missing++;
            printf("[glyph] FAIL %s: U+%04X missing in '%s'\n", where, c, text);
        }
    }
    return missing;
}
static int glyph_tree(lv_obj_t* o, const char* screen, int* n) {
    int fails = 0;
    if (lv_obj_check_type(o, &lv_label_class)) {
        (*n)++;
        fails += glyphs_ok(lv_label_get_text(o), lv_obj_get_style_text_font(o, 0), screen);
    } else if (lv_obj_check_type(o, &lv_dropdown_class)) {
        (*n)++;
        fails += glyphs_ok(lv_dropdown_get_options(o), lv_obj_get_style_text_font(o, 0), "dropdown");
        lv_obj_t* list = lv_dropdown_get_list(o);
        if (list) fails += glyphs_ok(lv_dropdown_get_options(o), lv_obj_get_style_text_font(list, 0), "dropdown list");
    }
    for (uint32_t i = 0; i < lv_obj_get_child_count(o); i++) fails += glyph_tree(lv_obj_get_child(o, i), screen, n);
    return fails;
}

/* The fault text of the unit in the filter line's place: at most two lines,
 * 8 px from the panel's edges (as fit_label()), as far from the warning icon
 * as the longest filter line (Dutch: 6 px free), every letter in the font, the
 * icon shown */
#define ERROR_ICON_GAP 6
static bool error_fit(void) {
    lv_obj_t* l = GUI_Label__screen__filter; lv_obj_t* icon = GUI_Image__screen__image;
    lv_obj_update_layout(l);
    const char* t = lv_label_get_text(l);
    const lv_font_t* f = lv_obj_get_style_text_font(l, 0);
    int lines = 1; for (const char* p = t; *p; p++) if (*p == '\n') lines++;
    lv_point_t sz; lv_text_get_size(&sz, t, f, lv_obj_get_style_text_letter_space(l, 0), lv_obj_get_style_text_line_space(l, 0), LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    lv_area_t a, i, p; lv_obj_get_coords(l, &a); lv_obj_get_coords(icon, &i); lv_obj_get_coords(GUI_Panel__screen__panel, &p);
    int gap = (int)(a.x1 - i.x2 - 1), right = (int)(p.x2 - a.x2);
    bool ok = obj_shown(l) && obj_shown(icon) && lines <= 2 && sz.x <= lv_obj_get_content_width(l) && sz.y <= lv_obj_get_content_height(l)
              && gap >= ERROR_ICON_GAP && right >= 8 && a.y1 >= p.y1 + 8 && a.y2 <= p.y2 - 8;
    ok = glyphs_ok(t, f, "fault text") == 0 && ok;
    char one[64]; snprintf(one, sizeof one, "%s", t);
    for (char* q = one; *q; q++) if (*q == '\n') *q = '|';
    printf("[check] t=%lu fault text '%s': %d px, %d line(s), y %d..%d, icon %s, %d px from it (at least %d), %d px from the panel's right edge (at least 8): %s\n",
           now_ms, one, (int)sz.x, lines, (int)a.y1, (int)a.y2, obj_shown(icon) ? "shown" : "hidden", gap, ERROR_ICON_GAP, right, ok ? "ok" : "FAIL");
    return ok;
}

static const char* start_lang = "en";   /* --lang=XX: as UI_LANGUAGE / NVS */
static lv_color_t buf[480 * 60];

int main(int argc, char** argv) {
    if (argc < 3) { fprintf(stderr, "usage: %s SCRIPT OUTDIR [--rot180] [--lang=XX]\n", argv[0]); return 2; }
    const char* outdir = argv[2];
    for (int ai = 3; ai < argc; ai++) {
        if (!strcmp(argv[ai], "--rot180")) rot180 = true;
        else if (!strncmp(argv[ai], "--lang=", 7)) start_lang = argv[ai] + 7;
        else { fprintf(stderr, "unknown option %s\n", argv[ai]); return 2; }
    }
    printf("[mode] rotation %s\n", rot180 ? "180 (Rev 4: lv_display_set_rotation 180 + flip in the read)" : "0");

    lv_init();
    lv_display_t* d = lv_display_create(480, 480);
    lv_display_set_flush_cb(d, flush_cb);
    lv_display_set_buffers(d, buf, NULL, sizeof(buf), LV_DISPLAY_RENDER_MODE_PARTIAL);
    if (rot180) lv_display_set_rotation(d, LV_DISPLAY_ROTATION_180);
    indev = lv_indev_create();
    lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(indev, harness_touch_read_cb);
    GUI_init();
    /* main.cpp: loadLanguage(); GUI_apply_language(); right after GUI_init() */
    GUI_set_lang(GUI_lang_from_code(start_lang)); GUI_apply_language(); printf("[mode] language %s\n", start_lang);
    dump_mem("after GUI_init");
    init_brightness();
    init_night();

    FILE* f = fopen(argv[1], "r");
    if (!f) { perror(argv[1]); return 1; }
    char line[512];
    int ln = 0, failures = 0;
    while (fgets(line, sizeof line, f)) {
        ln++;
        unsigned long t; char cmd[32], arg[256] = "";
        if (line[0] == '#' || line[0] == '\n') continue;
        if (sscanf(line, "%lu %31s %255[^\n]", &t, cmd, arg) < 2) continue;
        if (t < now_ms) { fprintf(stderr, "script:%d: time %lu < now %lu\n", ln, t, now_ms); return 1; }
        while (now_ms < t) loop_once();

        if (!strcmp(cmd, "touch")) {
            sscanf(arg, "%d %d", &fx, &fy); finger = true; moving = false;
            printf("[input] t=%lu touch %d,%d\n", now_ms, fx, fy);
        } else if (!strcmp(cmd, "move")) {
            int dur; sscanf(arg, "%d %d %d", &mx1, &my1, &dur);
            mx0 = fx; my0 = fy; mt0 = now_ms; mt1 = now_ms + dur; moving = true;
            printf("[input] t=%lu move %d,%d -> %d,%d in %d ms\n", now_ms, mx0, my0, mx1, my1, dur);
        } else if (!strcmp(cmd, "release")) {
            finger = false; moving = false;
            printf("[input] t=%lu release at %d,%d\n", now_ms, fx, fy);
        } else if (!strcmp(cmd, "shot")) {
            char p[512]; snprintf(p, sizeof p, "%s/%s", outdir, arg);
            write_ppm(p);
            printf("[shot] t=%lu %s page=%s tick=%u anims=%d\n", now_ms, arg, page_name(), (unsigned)lv_tick_get(), lv_anim_count_running());
        } else if (!strcmp(cmd, "call")) {
            printf("[call] t=%lu %s\n", now_ms, arg);
            if (!strcmp(arg, "sample_state")) sample_state();
            else if (!strncmp(arg, "fan", 3) && arg[3] >= '0' && arg[3] <= '3' && !arg[4]) {
                GUI_update_boost_timer_display(0); GUI_update_fan_speed_display_from_cpp((uint8_t)(arg[3] - '0'), false);
            }
            else if (!strcmp(arg, "boost")) GUI_update_fan_speed_display_from_cpp(0, true);
            else if (!strncmp(arg, "boost_min ", 10)) {   /* boost_min N: ControlManager::updateDisplay() in a boost */
                int n = atoi(arg + 10);
                if (n < 1 || n > 99) { fprintf(stderr, "script:%d: boost_min wants 1..99\n", ln); return 1; }
                GUI_update_fan_speed_display_from_cpp(0, true); GUI_update_boost_timer_display(n);
            }
            else if (!strcmp(arg, "auto")) GUI_update_mode_button_from_cpp(false, false);
            else if (!strcmp(arg, "manual")) GUI_update_mode_button_from_cpp(true, false);
            else if (!strcmp(arg, "temp")) GUI_update_mode_button_from_cpp(false, true);
            else if (!strcmp(arg, "mode_unknown")) { mode_button_shown = -1; show_mode_button_text(); GUI_set_mode_clock(false); GUI_request_display_refresh(); }
            else if (!strncmp(arg, "goto ", 5)) {
                int p = page_index(arg + 5);
                if (p < 0) { fprintf(stderr, "script:%d: goto main|performance|settings|network\n", ln); return 1; }
                if (!goto_page(p)) { printf("[check] t=%lu goto %s refused (slide running): FAIL\n", now_ms, arg + 5); failures++; }
            }
            else if (!strcmp(arg, "fan_data")) fan_data(true);
            else if (!strcmp(arg, "fan_data_none")) fan_data(false);
            else if (!strcmp(arg, "device_info")) device_info(true);
            else if (!strcmp(arg, "device_offline")) device_info(false);
            else if (!strcmp(arg, "screen_off")) scr_on = false;
            else if (!strcmp(arg, "screen_on")) scr_on = true;
            else if (!strcmp(arg, "pwm_on")) pwm = true;
            else if (!strcmp(arg, "pwm_off")) pwm = false;
            else if (!strcmp(arg, "dim_off")) { dim = false; init_brightness(); GUI_request_display_refresh(); }
            else if (!strcmp(arg, "dim_on")) { dim = true; init_brightness(); GUI_request_display_refresh(); }
            else if (!strcmp(arg, "refresh")) GUI_request_display_refresh();
            else if (!strncmp(arg, "lang ", 5)) {   /* lang CODE: as loadLanguage() + GUI_apply_language() */
                GUI_set_lang(GUI_lang_from_code(arg + 5)); GUI_apply_language();
            }
            else if (!strncmp(arg, "filter ", 7)) { GUI_set_filter_days(atoi(arg + 7)); GUI_request_display_refresh(); }
            else if (!strcmp(arg, "filter_warn 0") || !strcmp(arg, "filter_warn 1")) { GUI_set_filter_warning(arg[12] == '1'); GUI_request_display_refresh(); }   /* FilterDataManager */
            else if (!strncmp(arg, "error ", 6)) set_unit_error(arg + 6);
            else if (!strncmp(arg, "date ", 5)) { int dd, mm, yy; sscanf(arg + 5, "%d %d %d", &dd, &mm, &yy); GUI_set_date(dd, mm, yy); GUI_request_display_refresh(); }
            else if (!strncmp(arg, "time ", 5)) { static char tt[8]; snprintf(tt, sizeof tt, "%.5s", arg + 5); lv_label_set_text(GUI_Label__screen__time, tt); GUI_request_display_refresh(); }
            else if (!strcmp(arg, "dd_open")) { lv_dropdown_open(GUI_Dropdown__screen__modedropdown); GUI_request_display_refresh(); }
            else if (!strcmp(arg, "dd_close")) { lv_dropdown_close(GUI_Dropdown__screen__modedropdown); GUI_request_display_refresh(); }
            else if (!strncmp(arg, "profile ", 8)) GUI_update_temp_profile_display_from_cpp((uint8_t)atoi(arg + 8));
            else if (!strcmp(arg, "night_on")) { ntm_on = true; init_night(); }
            else if (!strcmp(arg, "night_off")) { ntm_on = false; init_night(); }
            else if (!strcmp(arg, "perm_on")) { ntm_perm = true; init_night(); }
            else if (!strcmp(arg, "perm_off")) { ntm_perm = false; init_night(); }
            else if (!strncmp(arg, "times ", 6)) {   /* times HH:MM HH:MM */
                char a[8], b[8]; sscanf(arg + 6, "%7s %7s", a, b);
                int s = parse_hm(a), e = parse_hm(b);
                if (s < 0 || e < 0 || s >= 1440 || e >= 1440) { fprintf(stderr, "script:%d: times HH:MM HH:MM\n", ln); return 1; }
                ntm_start = (uint16_t)s; ntm_end = (uint16_t)e; init_night();
            }
            else if (!strncmp(arg, "bri ", 4)) { bri = (uint8_t)atoi(arg + 4); init_brightness(); GUI_request_display_refresh(); }
            else if (!strncmp(arg, "net ", 4)) {   /* net key=value ...: the network view (see net_set) */
                if (!net_set(arg + 4)) { fprintf(stderr, "script:%d: net key=value ...\n", ln); return 1; }
            }
            else if (!strncmp(arg, "wifi ", 5)) {   /* wifi -1..3, as WiFi::updateWiFiIcon() would */
                wifi_icon = atoi(arg + 5);
                if (wifi_icon < -1) wifi_icon = -1;
                if (wifi_icon > 3) wifi_icon = 3;
                if (GUI_set_wifi_level(wifi_icon)) GUI_request_display_refresh();
            }
            else { fprintf(stderr, "script:%d: unknown action '%s'\n", ln, arg); return 1; }
        } else if (!strcmp(cmd, "mem")) {
            dump_mem(arg[0] ? arg : "script");
        } else if (!strcmp(cmd, "page")) {
            bool ok = !strcmp(page_name(), arg);
            printf("[check] t=%lu page %s: %s (is %s)\n", now_ms, arg, ok ? "ok" : "FAIL", page_name());
            if (!ok) failures++;
        } else if (!strcmp(cmd, "pagehook")) {   /* pagehook CALLS LAST: screen_page_changed() calls since start, last page */
            int want = -1, last = -2;
            sscanf(arg, "%d %d", &want, &last);
            bool ok = page_hook_calls == want && page_hook_last == last;
            printf("[check] t=%lu page hook calls %d last %d, expected %d last %d: %s\n", now_ms,
                   page_hook_calls, page_hook_last, want, last, ok ? "ok" : "FAIL");
            if (!ok) failures++;
        } else if (!strcmp(cmd, "stubs")) {
            int want = atoi(arg);
            bool ok = stub_calls == want;
            printf("[check] t=%lu control_manager calls %d, expected %d: %s\n", now_ms, stub_calls, want, ok ? "ok" : "FAIL");
            if (!ok) failures++;
        } else if (!strcmp(cmd, "brightness")) {
            printf("[check] t=%lu brightness sets %d saves %d value %u\n", now_ms, bri_sets, bri_saves, bri);
        } else if (!strcmp(cmd, "state")) {   /* state: what the screen shows now (no check) */
            lv_obj_t* img[5] = { GUI_Image__screen__fanspeed0, GUI_Image__screen__fanspeed1, GUI_Image__screen__fanspeed2,
                                 GUI_Image__screen__fanspeed3, GUI_Image__screen__fanspeedboost };
            const char* fan = "none";
            static const char* const fan_names[5] = { "0", "1", "2", "3", "boost" };
            for (int i = 0; i < 5; i++) if (lv_obj_get_style_opa(img[i], LV_PART_MAIN) == LV_OPA_COVER) fan = fan_names[i];
            lv_obj_t* tl = GUI_Label__screen__boosttimer;
            const char* timer = tl && !lv_obj_has_flag(tl, LV_OBJ_FLAG_HIDDEN) ? lv_label_get_text(tl) : "-";
            lv_obj_t* nsw = named("netswitch");
            printf("[state] t=%lu page %s lang %s fan %s timer %s mode %s profile %u list %d bri %u night %d %02u:%02u %02u:%02u"
                   " wifi %d net %d %u portal %d %u msg %s time %u\n",
                   now_ms, page_name(), GUI_lang_code(GUI_get_lang()), fan, timer,
                   mode_button_shown < 0 ? "unknown" : obj_shown(GUI_Clock__screen__mode) ? "temp" : mode_button_shown ? "manual" : "auto",
                   (unsigned)lv_dropdown_get_selected(GUI_Dropdown__screen__modedropdown),
                   lv_dropdown_is_open(GUI_Dropdown__screen__modedropdown), bri, ntm_on,
                   ntm_start / 60, ntm_start % 60, ntm_end / 60, ntm_end % 60,
                   wifi_icon, nsw ? lv_obj_has_state(nsw, LV_STATE_CHECKED) != 0 : -1, (unsigned)net_view.wifi_state,
                   net_view.portal_open, (unsigned)net_view.portal_minutes_left, net_msg_kind(), (unsigned)net_view.time_source);
        } else if (!strcmp(cmd, "night")) {   /* night ON HH:MM HH:MM ENABLE_CALLS WINDOW_CALLS */
            int on, ec, wc; char a[8], b[8];
            sscanf(arg, "%d %7s %7s %d %d", &on, a, b, &ec, &wc);
            int st = parse_hm(a), en = parse_hm(b);
            bool ok = on == ntm_on && st == ntm_start && en == ntm_end && ec == ntm_enable_calls && wc == ntm_window_calls;
            printf("[check] t=%lu night on %d %02u:%02u-%02u:%02u calls %d/%d, expected on %d %s-%s calls %d/%d: %s\n", now_ms,
                   ntm_on, ntm_start / 60, ntm_start % 60, ntm_end / 60, ntm_end % 60, ntm_enable_calls, ntm_window_calls,
                   on, a, b, ec, wc, ok ? "ok" : "FAIL");
            if (!ok) failures++;
        } else if (!strcmp(cmd, "nighttext")) {   /* nighttext HH:MM HH:MM: the two time labels, text inside the slot */
            char a[8], b[8]; sscanf(arg, "%7s %7s", a, b);
            lv_obj_t* labels[2] = { named("startTime"), named("endTime") };
            bool ok = labels[0] && labels[1];
            for (int i = 0; ok && i < 2; i++) {
                lv_obj_update_layout(labels[i]);
                const char* tx = lv_label_get_text(labels[i]);
                const lv_font_t* fnt = lv_obj_get_style_text_font(labels[i], LV_PART_MAIN);
                lv_point_t sz; lv_text_get_size(&sz, tx, fnt, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
                lv_area_t c; lv_obj_get_coords(labels[i], &c);
                int32_t w = lv_obj_get_content_width(labels[i]);
                bool fits = sz.x <= w;
                int left = (int)(w - sz.x) / 2, right = (int)(w - sz.x) - left;
                bool txt_ok = !strcmp(tx, i == 0 ? a : b);
                printf("[check] t=%lu night text %d '%s' (expected '%s'), slot (%d,%d)-(%d,%d) w %d, text %d px, margin %d/%d: %s\n",
                       now_ms, i, tx, i == 0 ? a : b, (int)c.x1, (int)c.y1, (int)c.x2, (int)c.y2, (int)w, (int)sz.x, left, right,
                       txt_ok && fits ? "ok" : "FAIL");
                if (!txt_ok || !fits) ok = false;
            }
            if (!labels[0] || !labels[1]) printf("[check] t=%lu night text: time labels not found: FAIL\n", now_ms);
            if (!ok) failures++;
        } else if (!strcmp(cmd, "bricheck")) {   /* bricheck VALUE SAVES */
            int v, sv;
            sscanf(arg, "%d %d", &v, &sv);
            bool ok = v == bri && sv == bri_saves;
            printf("[check] t=%lu brightness %u saves %d, expected %d saves %d: %s\n", now_ms, bri, bri_saves, v, sv, ok ? "ok" : "FAIL");
            if (!ok) failures++;
        } else if (!strcmp(cmd, "britext")) {   /* britext EXPECTED: value label of the brightness panel */
            lv_obj_t* o = named("pct");
            const char* txt = o ? lv_label_get_text(o) : "?";
            bool ok = !strcmp(txt, arg);
            printf("[check] t=%lu brightness text '%s', expected '%s': %s\n", now_ms, txt, arg, ok ? "ok" : "FAIL");
            if (!ok) failures++;
        } else if (!strcmp(cmd, "brimin")) {   /* every screen_set_brightness() value >= arg */
            printf("[check] t=%lu lowest brightness set %d, expected >= %d: %s\n", now_ms, bri_min_set, atoi(arg),
                   bri_min_set >= atoi(arg) ? "ok" : "FAIL");
            if (bri_min_set < atoi(arg)) failures++;
        } else if (!strcmp(cmd, "reset")) {
            stub_calls = 0; bri_sets = 0; bri_saves = 0; bri_min_set = 1000;
            ntm_enable_calls = 0; ntm_window_calls = 0; lang_change_calls = 0;
            memset(harness_swipe_results, 0, sizeof(int) * 8);
        } else if (!strcmp(cmd, "swipes")) {
            printf("[swipes] t=%lu press %d left %d right %d slow %d\n", now_ms, harness_swipe_results[1],
                   harness_swipe_results[2], harness_swipe_results[3], harness_swipe_results[4]);
        } else if (!strcmp(cmd, "pressed")) {   /* pressed OBJ: LV_STATE_PRESSED of a named object (-1: not found) */
            lv_obj_t* o = named(arg);
            printf("[check] t=%lu %s pressed state: %d\n", now_ms, arg, o ? (lv_obj_get_state(o) & LV_STATE_PRESSED) != 0 : -1);
        } else if (!strcmp(cmd, "measure")) {   /* measure FONT TEXT: m14, small, font1, bold */
            char fname[16]; char txt[200] = "";
            sscanf(arg, "%15s %199[^\n]", fname, txt);
            const lv_font_t* fnt = !strcmp(fname, "m14") ? (const lv_font_t*)&GUI_font_montserrat_14 : !strcmp(fname, "small") ? &defaultsmall_1 :
                                   !strcmp(fname, "font1") ? &font_1 : &largebold_1;
            lv_point_t sz; lv_text_get_size(&sz, txt, fnt, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
            printf("[measure] %s '%s' = %d x %d px\n", fname, txt, (int)sz.x, (int)sz.y);
        } else if (!strcmp(cmd, "coords")) {   /* coords NAME | coords all */
            if (!strcmp(arg, "all")) {
                for (size_t i = 0; i < sizeof coord_names / sizeof coord_names[0]; i++) print_coords(coord_names[i]);
            } else if (!print_coords(arg)) {
                printf("[coords] %s not found\n", arg);
            }
        } else if (!strcmp(cmd, "scrollcheck")) {
            printf("[scrollcheck] t=%lu page %s\n", now_ms, page_name());
            scrollcheck_obj(lv_screen_active(), 0);
            scrollcheck_obj(lv_layer_top(), 0);
        } else if (!strcmp(cmd, "anims")) {
            printf("[anims] t=%lu running %d tick %u tick-moves %lu warnings %lu\n", now_ms, lv_anim_count_running(),
                   (unsigned)lv_tick_get(), tick_moves, anim_warnings);
        } else if (!strcmp(cmd, "fitcheck")) {   /* every shown label of the three screens, the dropdown */
            int fails = 0;
            printf("[fitcheck] t=%lu language %s\n", now_ms, GUI_lang_code(GUI_get_lang()));
            for (int i = 0; i < PAGES; i++) if (*screens[i]) fails += fit_tree(*screens[i], page_names[i]);
            fails += fit_dropdown();
            /* the value texts in every state: mode button, filter line, date */
            int saved_mode = mode_button_shown;
            for (int m = -1; m <= 1; m++) { mode_button_shown = m; show_mode_button_text(); fails += fit_label(GUI_Label__screen__autolabel, "main (mode state)"); }
            mode_button_shown = saved_mode; show_mode_button_text();
            static const int days[] = { 0, 1, 2, 45, 999 };
            for (unsigned i = 0; i < 5; i++) { GUI_set_filter_days(days[i]); fails += fit_label(GUI_Label__screen__filter, "main (filter)"); }
            GUI_set_filter_days(87);
            for (int m = 1; m <= 12; m++) { GUI_set_date(28, m, 2026); fails += fit_label(GUI_Label__screen__date, "main (date)"); }
            GUI_set_date(19, 12, 2026);
            printf("[check] t=%lu fitcheck %s: %d label(s) do not fit: %s\n", now_ms, GUI_lang_code(GUI_get_lang()), fails, fails ? "FAIL" : "ok");
            if (fails) failures++;
        } else if (!strcmp(cmd, "errorfit")) {   /* errorfit: the fault text in the filter line's place */
            if (!error_fit()) failures++;
        } else if (!strcmp(cmd, "glyphcheck")) {   /* glyphcheck: every label, dropdown, all months, all strings */
            int fails = 0, n = 0;
            for (int i = 0; i < PAGES; i++) if (*screens[i]) fails += glyph_tree(*screens[i], page_names[i], &n);
            fails += glyph_tree(lv_layer_top(), "top layer", &n);
            /* each text of the word list against each font that shows translated text */
            const lv_font_t* fonts[3] = { &defaultsmall_1, &largebold_1, &GUI_font_montserrat_14 };
            const char* fn[3] = { "defaultsmall_1", "largebold_1", "GUI_font_montserrat_14" };
            int words = 0;
            for (int l = 0; l < GUI_LANG_COUNT; l++) {
                for (int id = 0; id < GUI_STR_COUNT; id++)
                    for (int k = 0; k < 3; k++) { words++; fails += glyphs_ok(GUI_tr_lang((GUI_Lang)l, (GUI_StringId)id), fonts[k], fn[k]); }
                for (int m = 1; m <= 12; m++) for (int k = 0; k < 3; k++) fails += glyphs_ok(GUI_month_abbr((GUI_Lang)l, m), fonts[k], fn[k]);
                for (int k = 0; k < 3; k++) fails += glyphs_ok(GUI_lang_name((GUI_Lang)l), fonts[k], fn[k]);
            }
            printf("[check] t=%lu glyphcheck %s: %d shown texts, %d word/font pairs, %d missing glyph(s): %s\n", now_ms,
                   GUI_lang_code(GUI_get_lang()), n, words, fails, fails ? "FAIL" : "ok");
            if (fails) failures++;
        } else if (!strcmp(cmd, "langis")) {   /* langis CODE [CHANGE_CALLS] */
            char code[8] = ""; int calls = -1;
            sscanf(arg, "%7s %d", code, &calls);
            bool ok = !strcmp(GUI_lang_code(GUI_get_lang()), code) && (calls < 0 || calls == lang_change_calls);
            printf("[check] t=%lu language %s (changes noted %d), expected %s (%d): %s\n", now_ms, GUI_lang_code(GUI_get_lang()),
                   lang_change_calls, code, calls, ok ? "ok" : "FAIL");
            if (!ok) failures++;
        } else if (!strcmp(cmd, "textis")) {   /* textis OBJ TEXT: mode / boost / timer / filter / date / langbtn / dropdown / ddsel */
            char on[16] = "", want[200] = "";
            sscanf(arg, "%15s %199[^\n]", on, want);
            for (char* q = want; *q; q++) if (*q == '|') *q = '\n';
            lv_obj_t* o = !strcmp(on, "langbtn") ? named("langlabel") : !strcmp(on, "mode") ? GUI_Label__screen__autolabel
                        : !strcmp(on, "boost") ? GUI_Label__screen__labelboost : !strcmp(on, "timer") ? GUI_Label__screen__boosttimer
                        : !strcmp(on, "filter") ? GUI_Label__screen__filter : !strcmp(on, "date") ? GUI_Label__screen__date : NULL;
            if (!o) o = named(on);   /* any named label, or a button's label */
            if (o && lv_obj_check_type(o, &lv_button_class) && lv_obj_get_child_count(o) > 0) o = lv_obj_get_child(o, 0);
            const char* got = o && lv_obj_check_type(o, &lv_label_class) ? lv_label_get_text(o) : "?";
            if (!strcmp(on, "dropdown")) got = lv_dropdown_get_options(GUI_Dropdown__screen__modedropdown);
            if (!strcmp(on, "ddsel")) { static char sel[32]; lv_dropdown_get_selected_str(GUI_Dropdown__screen__modedropdown, sel, sizeof sel); got = sel; }
            bool ok = !strcmp(got, want);
            printf("[check] t=%lu %s text '%s', expected '%s': %s\n", now_ms, on, got, want, ok ? "ok" : "FAIL");
            if (!ok) failures++;
        } else if (!strcmp(cmd, "ddopen")) {   /* ddopen 0/1: list expected closed / open */
            lv_obj_t* list = lv_dropdown_get_list(GUI_Dropdown__screen__modedropdown);
            bool open = lv_dropdown_is_open(GUI_Dropdown__screen__modedropdown);
            bool shown = list && obj_shown(list);
            bool ok = open == (atoi(arg) != 0) && shown == open;
            printf("[check] t=%lu dropdown open %d, list shown %d, expected %d: %s\n", now_ms, open, shown, atoi(arg), ok ? "ok" : "FAIL");
            if (!ok) failures++;
        } else if (!strcmp(cmd, "netreq")) {   /* netreq NAME: takes the screen's request (as loop()), checks it */
            GUI_NetRequest_t r = GUI_take_network_request();
            const char* got = (int)r >= 0 && (int)r < 5 ? net_req_names[r] : "?";
            bool ok = !strcmp(got, arg);
            printf("[check] t=%lu network request %s, expected %s: %s\n", now_ms, got, arg, ok ? "ok" : "FAIL");
            if (!ok) failures++;
        } else if (!strcmp(cmd, "netmsg")) {   /* netmsg none|off|client: the message shown */
            bool ok = !strcmp(net_msg_kind(), arg);
            printf("[check] t=%lu network message %s, expected %s: %s\n", now_ms, net_msg_kind(), arg, ok ? "ok" : "FAIL");
            if (!ok) failures++;
        } else if (!strcmp(cmd, "netswitch")) {   /* netswitch 0|1: the Wi-Fi switch shows off / on */
            lv_obj_t* sw = named("netswitch");
            int on = sw ? lv_obj_has_state(sw, LV_STATE_CHECKED) : -1;
            bool ok = on == atoi(arg);
            printf("[check] t=%lu network switch %d, expected %d: %s\n", now_ms, on, atoi(arg), ok ? "ok" : "FAIL");
            if (!ok) failures++;
        } else if (!strcmp(cmd, "netshown")) {   /* netshown OBJ 0|1: a named object is shown (no hidden parent) */
            char on[16] = ""; int want = -1;
            sscanf(arg, "%15s %d", on, &want);
            lv_obj_t* o = named(on);
            int shown = o ? obj_shown(o) : -1;
            bool ok = shown == want;
            printf("[check] t=%lu %s shown %d, expected %d: %s\n", now_ms, on, shown, want, ok ? "ok" : "FAIL");
            if (!ok) failures++;
        } else if (!strcmp(cmd, "maxlines")) {   /* maxlines OBJ N: a shown label inside its parent, at most N lines */
            char on[16] = ""; int most = 0;
            sscanf(arg, "%15s %d", on, &most);
            lv_obj_t* o = named(on);
            bool ok = o && obj_shown(o) && lv_obj_check_type(o, &lv_label_class);
            int lines = 0, w = 0;
            lv_area_t a = { 0, 0, 0, 0 }, pa = { 0, 0, 0, 0 };
            if (ok) {
                lv_obj_update_layout(o);
                const lv_font_t* fnt = lv_obj_get_style_text_font(o, 0);
                int32_t ls = lv_obj_get_style_text_line_space(o, 0);
                lv_point_t sz;
                lv_text_get_size(&sz, lv_label_get_text(o), fnt, 0, ls, lv_obj_get_content_width(o), LV_TEXT_FLAG_NONE);
                lines = (int)((sz.y + ls) / (lv_font_get_line_height(fnt) + ls));
                w = text_w(lv_label_get_text(o), fnt, 0);
                lv_obj_get_coords(o, &a); lv_obj_get_coords(lv_obj_get_parent(o), &pa);
                ok = lines <= most && a.x1 >= pa.x1 && a.x2 <= pa.x2 && a.y1 >= pa.y1 && a.y2 <= pa.y2;
            }
            printf("[check] t=%lu %s: %d line(s) (one line would be %d px), (%d,%d)-(%d,%d) in (%d,%d)-(%d,%d), at most %d lines inside its panel: %s\n",
                   now_ms, on, lines, w, (int)a.x1, (int)a.y1, (int)a.x2, (int)a.y2, (int)pa.x1, (int)pa.y1, (int)pa.x2, (int)pa.y2, most, ok ? "ok" : "FAIL");
            if (!ok) failures++;
        } else if (!strcmp(cmd, "holds")) {   /* holds 0|1: GUI_network_holds_page() */
            bool ok = GUI_network_holds_page() == (atoi(arg) != 0);
            printf("[check] t=%lu network holds page %d, expected %d: %s\n", now_ms, GUI_network_holds_page(), atoi(arg), ok ? "ok" : "FAIL");
            if (!ok) failures++;
        } else if (!strcmp(cmd, "end")) {
            break;
        } else { fprintf(stderr, "script:%d: unknown command '%s'\n", ln, cmd); return 1; }
        fflush(stdout);
    }
    printf("[end] t=%lu page=%s flushes=%d tick=%u anim-warnings=%lu check-failures=%d\n", now_ms, page_name(), flushes,
           (unsigned)lv_tick_get(), anim_warnings, failures);
    dump_mem("end");
    return failures ? 3 : 0;
}
