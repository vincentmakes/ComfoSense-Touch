#ifndef APP_LOGIC_H
#define APP_LOGIC_H

// Web app of the bridge (/app): everything that can be wrong without
// hardware. Plain C++11, header-only, no Arduino: host-tested in
// test/host/app_logic_test.cpp.
//
//   writeLiveJson()       GET /api/live, and the answer of a press
//   parseAppPress()       the fields b and v of POST /api/app/press
//   appModeToggleNeeded() "mode" press: is ControlManager::setMode() due

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "portal_logic.h"
#include "../ui/fan_data_view.h"

namespace comfoair {

using portal::JsonWriter;

// The word the mode button shows. A temporary speed in auto mode shows MANUAL
// with a clock (ModeButton::LOOK_TEMP): APP_MODE_MANUAL and mode_temp.
enum { APP_MODE_UNKNOWN = 0, APP_MODE_AUTO = 1, APP_MODE_MANUAL = 2 };

// Buffer for writeLiveJson(), final '\0' included. JsonWriter writes nothing
// more when a buffer is full and its ok() is then false.
// Worst case: 1777 characters + '\0' (app_logic_test.cpp), with every number
// at the widest an int can be, and every text as long as below and made of
// bytes that each become a 6 character escape. fw 15, name CONFIG_NAME_MAX,
// lang 2, time 5, error_line ErrorSet::LINES_MAX_LEN bytes; filter_line and date
// fit the buffers below.
static const size_t APP_LIVE_JSON_CAP = 2048;
static const size_t APP_FILTER_LINE_LEN = 64;   // longest today: 34 bytes (nl, 5 digits)
static const size_t APP_DATE_LEN = 32;          // "19 Dec. 2026"

struct AppLive {            // filled by appFillLive() in main.cpp
  const char* fw;
  const char* name;
  const char* lang;
  int speed;
  bool boost;
  int boost_min;
  int mode;                 // APP_MODE_UNKNOWN / APP_MODE_AUTO / APP_MODE_MANUAL
  bool mode_temp;           // the clock next to MANUAL
  int profile;
  bool has_in_temp, has_in_hum, has_out_temp, has_out_hum;
  float in_temp, in_hum, out_temp, out_hum;
  bool has_filter_days;
  int filter_days;
  int filter_threshold;
  const char* filter_line;  // "" when !has_filter_days
  bool error;               // a fault of the unit is active; sent only while unit is true
  const char* error_line;   // its name in at most two lines, "" = none
  const char* time;         // "" when no time
  const char* date;         // "" when no time
  int wifi;
  bool screen;              // the device has a display
  bool unit;                // the unit was heard lately (LiveState::unitHeard())
  GUI_FanData_t perf;       // src/ui/fan_data_view.h (plain C)
};

// v * scale, rounded to the nearest whole number (halves away from 0) and
// limited to lo..hi before the conversion
inline long appRound(float v, float scale, long lo, long hi) {
  float x = v * scale;
  if (!(x > (float)lo)) return lo;   // also not a number
  if (x >= (float)hi) return hi;
  return lroundf(x);
}

// Temperature in tenths of °C; the unit sends it as 16 bits of tenths
inline long appTenths(float celsius) { return appRound(celsius, 10.0f, -32768, 32767); }

// A value that is not known has no key: the page shows "--". While the unit is
// silent (!s.unit) none of its measured values is known, and no fault is sent.
inline void writeLiveJson(JsonWriter& w, const AppLive& s) {
  const bool filter_known = s.unit && s.has_filter_days;
  const bool fault = s.unit && s.error;
  w.beginObject()
   .field("fw", s.fw)
   .field("name", s.name)
   .field("lang", s.lang)
   .field("speed", s.speed)
   .flag("boost", s.boost)
   .field("boost_min", s.boost_min)
   .field("mode", s.mode == APP_MODE_AUTO ? "auto" : s.mode == APP_MODE_MANUAL ? "manual" : "")
   .flag("mode_temp", s.mode_temp)
   .field("profile", s.profile);
  if (s.unit && s.has_in_temp)  w.field("in_temp_x10", appTenths(s.in_temp));
  if (s.unit && s.has_in_hum)   w.field("in_hum", appRound(s.in_hum, 1.0f, 0, 255));
  if (s.unit && s.has_out_temp) w.field("out_temp_x10", appTenths(s.out_temp));
  if (s.unit && s.has_out_hum)  w.field("out_hum", appRound(s.out_hum, 1.0f, 0, 255));
  if (filter_known) {
    w.field("filter_days", s.filter_days)
     .field("filter_line", s.filter_line);
  }
  w.flag("filter_warn", filter_known && s.filter_days <= s.filter_threshold)
   .flag("error", fault);
  if (fault && s.error_line && s.error_line[0]) w.field("error_line", s.error_line);
  w.field("time", s.time)
   .field("date", s.date)
   .field("wifi", s.wifi)
   .flag("screen", s.screen)
   .flag("unit", s.unit);

  const GUI_FanData_t& p = s.perf;
  const uint32_t valid = s.unit ? p.valid : 0;
  w.key("perf").beginObject();
  if (valid & GUI_FAN_SUPPLY_DUTY)    w.field("supply_duty", (long)p.supply_duty);
  if (valid & GUI_FAN_EXHAUST_DUTY)   w.field("exhaust_duty", (long)p.exhaust_duty);
  if (valid & GUI_FAN_SUPPLY_FLOW)    w.field("supply_flow", (long)p.supply_flow);
  if (valid & GUI_FAN_EXHAUST_FLOW)   w.field("exhaust_flow", (long)p.exhaust_flow);
  if (valid & GUI_FAN_SUPPLY_RPM)     w.field("supply_rpm", (long)p.supply_rpm);
  if (valid & GUI_FAN_EXHAUST_RPM)    w.field("exhaust_rpm", (long)p.exhaust_rpm);
  if (valid & GUI_FAN_POWER)          w.field("power", (long)p.power);
  if (valid & GUI_FAN_SPECIFIC_POWER) w.field("specific_power_x100", appRound(p.specific_power, 100.0f, 0, 9999999));
  if (valid & GUI_FAN_FLOW_BALANCE)   w.field("flow_balance", (long)p.flow_balance);
  if (valid & GUI_FAN_BYPASS)         w.field("bypass_open", (long)p.bypass_open);
  if (valid & GUI_FAN_HEAT_RECOVERY)  w.field("heat_recovery", (long)p.heat_recovery);
  if (valid & GUI_FAN_SUPPLY_TEMP)    w.field("supply_air_temp_x10", appTenths(p.supply_air_temp));
  if (valid & GUI_FAN_HEAT_SAVED)     w.field("heat_saved", (long)p.heat_saved);
  if (valid & GUI_FAN_ENERGY_YTD)     w.field("energy_used_ytd", (long)p.energy_used_ytd);
  if (valid & GUI_FAN_HEAT_SAVED_YTD) w.field("heat_saved_ytd", (long)p.heat_saved_ytd);
  w.endObject();
  w.endObject();
}

enum AppButton { APP_MINUS, APP_PLUS, APP_BOOST, APP_MODE, APP_PROFILE };

struct AppPress {
  AppButton button;
  int value;                // mode: 0 auto / 1 manual; profile: 0..2; else 0
};

// The fields b and v of a press (NULL = not sent). False = 400, *out is then
// unchanged. v is ignored for the buttons that take none.
inline bool parseAppPress(const char* b, const char* v, AppPress* out) {
  if (!b || !out) return false;
  AppPress p;
  p.value = 0;
  if (strcmp(b, "minus") == 0) p.button = APP_MINUS;
  else if (strcmp(b, "plus") == 0) p.button = APP_PLUS;
  else if (strcmp(b, "boost") == 0) p.button = APP_BOOST;
  else if (strcmp(b, "mode") == 0) {
    p.button = APP_MODE;
    if (!v) return false;
    if (strcmp(v, "auto") == 0) p.value = 0;
    else if (strcmp(v, "manual") == 0) p.value = 1;
    else return false;
  } else if (strcmp(b, "profile") == 0) {
    p.button = APP_PROFILE;
    if (!v || v[0] < '0' || v[0] > '2' || v[1] != '\0') return false;
    p.value = v[0] - '0';
  } else {
    return false;
  }
  *out = p;
  return true;
}

// Mode press: the button does not show the wanted mode yet (MODE, not known
// yet, never does). MANUAL with the clock is neither: "auto" goes back to the
// schedule, "manual" becomes the lasting manual mode. Two presses that both
// want the same mode send it only once.
inline bool appModeToggleNeeded(int shown_mode, bool shown_temp, int wanted_manual) {
  if (wanted_manual) return shown_mode != APP_MODE_MANUAL || shown_temp;
  return shown_mode != APP_MODE_AUTO;
}

}  // namespace comfoair

#endif
