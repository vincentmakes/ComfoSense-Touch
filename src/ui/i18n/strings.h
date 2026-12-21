#ifndef GUI_I18N_STRINGS_H
#define GUI_I18N_STRINGS_H

// ============================================================================
// Texts of the touch screen in every language (plain C, no LVGL / Arduino).
//
// One table per language in strings.c, UTF-8. A NULL entry falls back to
// English. The words follow Zehnder's own naming on the unit and the
// ComfoSense C (owner's word list for 1.9.0). MQTT topics, command names and
// the serial log stay English and do not use this table.
//
// Every letter outside ASCII must also be in GUI_FONT_EXTRA_CHARS
// (font_chars.h), from which the companion fonts are generated
// (scripts/fonts/). test/host/strings_test.cpp checks both.
// ============================================================================

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

// In the order the language button steps through them
typedef enum {
    GUI_LANG_EN = 0,
    GUI_LANG_DE,
    GUI_LANG_FR,
    GUI_LANG_IT,
    GUI_LANG_NL,
    GUI_LANG_ES,
    GUI_LANG_COUNT
} GUI_Lang;

typedef enum {
    // Main screen
    GUI_STR_BOOST = 0,
    GUI_STR_AUTO,
    GUI_STR_MANUAL,
    GUI_STR_MODE,              // mode button before the unit reports its mode
    GUI_STR_PROFILE_NORMAL,    // temperature profile dropdown, index 0
    GUI_STR_PROFILE_COOL,      // index 1
    GUI_STR_PROFILE_WARM,      // index 2
    GUI_STR_FILTER_CHANGE,     // filter line, first line
    GUI_STR_FILTER_IN,         // "in" before the number of days
    GUI_STR_DAY,               // exactly 1 day
    GUI_STR_DAYS,
    // Performance screen
    GUI_STR_PERFORMANCE,
    GUI_STR_FAN_SUPPLY,
    GUI_STR_FAN_EXTRACT,
    GUI_STR_POWER,
    GUI_STR_SPECIFIC_POWER,
    GUI_STR_FLOW_BALANCE,
    GUI_STR_BYPASS,
    GUI_STR_UNIT_OPEN,         // "% open", unit of the bypass tile
    GUI_STR_HEAT_RECOVERY,
    GUI_STR_SUPPLY_AIR_TEMP,
    GUI_STR_AVOIDED_HEATING,
    GUI_STR_USED_YEAR,
    GUI_STR_AVOIDED_YEAR,
    // Settings screen
    GUI_STR_SETTINGS,
    GUI_STR_BRIGHTNESS,
    GUI_STR_OFF,               // brightness value while dimming is not available
    GUI_STR_DIMMING_OFF_NOTE,
    GUI_STR_NIGHT_MODE,
    GUI_STR_SCREEN_OFF_FROM,
    GUI_STR_UNTIL,
    GUI_STR_DEVICE,
    GUI_STR_FIRMWARE,
    GUI_STR_IP_ADDRESS,
    GUI_STR_WIFI,
    GUI_STR_CONNECTED,
    GUI_STR_NOT_CONNECTED,     // also the network screen's status row
    // Network screen
    GUI_STR_NETWORK,
    GUI_STR_NET_WIFI,           // panel title
    GUI_STR_NET_NAME,           // row: network name
    GUI_STR_NET_STATUS,         // row; values GUI_STR_CONNECTED / NOT_CONNECTED / NET_WIFI_OFF
    GUI_STR_NET_WIFI_OFF,
    GUI_STR_NET_NOT_SET,        // no network name stored
    GUI_STR_NET_SETUP,          // panel title
    GUI_STR_NET_START,          // setup portal button
    GUI_STR_NET_STOP,
    GUI_STR_NET_SETUP_HINT,
    GUI_STR_NET_SETUP_HINT2,    // format, %s = setup Wi-Fi name (GUI_format_setup_hint())
    GUI_STR_NET_JOIN,
    GUI_STR_NET_PASSWORD,
    GUI_STR_NET_OPEN,
    GUI_STR_NET_CLOSES_IN,      // format, %d = minutes (GUI_format_closes_in())
    GUI_STR_NET_OPERATION,      // panel title
    GUI_STR_NET_MODE_ROW,
    GUI_STR_NET_MODE_BRIDGE,
    GUI_STR_NET_MODE_CLIENT,
    GUI_STR_NET_TIME_ROW,
    GUI_STR_NET_TIME_INTERNET,
    GUI_STR_NET_TIME_UNIT,
    GUI_STR_NET_TIME_NONE,
    GUI_STR_NET_OFF_TITLE,      // message "Turn Wi-Fi off?"
    GUI_STR_NET_OFF_BODY,
    GUI_STR_NET_CANCEL,
    GUI_STR_NET_TURN_OFF,
    GUI_STR_NET_CLIENT_TITLE,   // message "Wi-Fi stays on" (remote client)
    GUI_STR_NET_CLIENT_BODY,
    GUI_STR_NET_OK,
    GUI_STR_COUNT
} GUI_StringId;

// Buffer sizes for the formatters (bytes, with the terminating zero)
#define GUI_FILTER_LINE_MAX   48
#define GUI_DATE_MAX          32
#define GUI_SETUP_HINT_MAX    96    // with a 32-byte Wi-Fi name
#define GUI_CLOSES_IN_MAX     32

// Language codes: en de fr it nl es. Unknown or NULL: English.
GUI_Lang GUI_lang_from_code(const char* code);
const char* GUI_lang_code(GUI_Lang lang);
// The language's own name in capitals (ENGLISH, DEUTSCH, ...)
const char* GUI_lang_name(GUI_Lang lang);
// Next language in GUI_Lang order, back to English after the last one
GUI_Lang GUI_lang_next(GUI_Lang lang);

// Language of GUI_tr() and the formatters
void GUI_set_lang(GUI_Lang lang);
GUI_Lang GUI_get_lang(void);

// Text in the current language (English if the entry is missing). Never NULL;
// the pointer stays valid (string literal), so it may be given to
// lv_label_set_text_static().
const char* GUI_tr(GUI_StringId id);
// Same for a given language
const char* GUI_tr_lang(GUI_Lang lang, GUI_StringId id);
// The table entry itself, NULL if the language has none (host test)
const char* GUI_tr_entry(GUI_Lang lang, GUI_StringId id);

// Abbreviated month name, month 1-12 ("Dec.", "Dez.", "déc.", ...); "" if out of range
const char* GUI_month_abbr(GUI_Lang lang, int month);

// Filter line, two lines: "Filter change\nin 45 days" (singular for 1 day).
// Return value as snprintf(): the length the text needs.
int GUI_format_filter_line(char* buf, size_t n, int days);
int GUI_format_filter_line_lang(GUI_Lang lang, char* buf, size_t n, int days);

// Date under the time: "20 Dec. 2026", "20. Dez. 2026", ... The day has two
// digits, as strftime("%d") printed it before.
int GUI_format_date(char* buf, size_t n, int day, int month_1_12, int year);
int GUI_format_date_lang(GUI_Lang lang, char* buf, size_t n, int day, int month_1_12, int year);

// Network screen: "START opens the Wi-Fi ComfoSense-A1B2 for 10 minutes."
// and "Closes in 9 min"
int GUI_format_setup_hint(char* buf, size_t n, const char* ap_name);
int GUI_format_setup_hint_lang(GUI_Lang lang, char* buf, size_t n, const char* ap_name);
int GUI_format_closes_in(char* buf, size_t n, int minutes);
int GUI_format_closes_in_lang(GUI_Lang lang, char* buf, size_t n, int minutes);

#ifdef __cplusplus
}
#endif

#endif
