// Host-side test for the web app's logic (src/portal/app_logic.h): the JSON
// of GET /api/live, the fields of POST /api/app/press and the mode press.
//
// Build and run from the repository root (no PlatformIO needed):
//   g++ -std=c++11 -Wall -Wextra -o /tmp/app_logic_test test/host/app_logic_test.cpp && /tmp/app_logic_test

#include <climits>
#include <cstdio>
#include <cstring>
#include <string>
#include "../../src/portal/app_logic.h"
#include "../../src/comfoair/unit_errors.h"

using namespace comfoair;

static int failures = 0;
static int checks = 0;

#define CHECK(cond) do { \
    checks++; \
    if (!(cond)) { failures++; printf("  FAIL line %d: %s\n", __LINE__, #cond); } \
  } while (0)

#define TEST(name) printf("%s\n", name)

static void checkJson(int line, const std::string& got, const char* want) {
  checks++;
  if (got != want) {
    failures++;
    printf("  FAIL line %d:\n    got  %s\n    want %s\n", line, got.c_str(), want);
  }
}
#define CHECK_JSON(got, want) checkJson(__LINE__, got, want)

static std::string json(const AppLive& s) {
  char buf[APP_LIVE_JSON_CAP];
  JsonWriter w(buf, sizeof(buf));
  writeLiveJson(w, s);
  CHECK(w.ok());
  return std::string(buf, w.length());
}

static bool hasText(const std::string& s, const char* part) { return s.find(part) != std::string::npos; }

static const uint32_t ALL_BITS = (GUI_FAN_HEAT_SAVED_YTD << 1) - 1;

// Unit heard but none of these values yet, no time, no Wi-Fi
static AppLive unknownState() {
  AppLive s;
  memset(&s, 0, sizeof(s));
  s.fw = "2.2.0";
  s.name = "";
  s.lang = "en";
  s.filter_line = "";
  s.error_line = "";
  s.time = "";
  s.date = "";
  s.filter_threshold = 14;
  s.screen = true;
  s.unit = true;
  return s;
}

// The example of the contract
static AppLive fullState() {
  AppLive s = unknownState();
  s.speed = 2;
  s.mode = APP_MODE_AUTO;
  s.has_in_temp = s.has_in_hum = s.has_out_temp = s.has_out_hum = true;
  s.in_temp = 21.5f; s.in_hum = 45.0f; s.out_temp = 8.3f; s.out_hum = 62.0f;
  s.has_filter_days = true;
  s.filter_days = 87;
  s.filter_line = "Filter change\nin 87 days";
  s.time = "14:32";
  s.date = "19 Dec. 2026";
  s.wifi = 3;
  s.perf.valid = ALL_BITS;
  s.perf.supply_duty = 42;    s.perf.exhaust_duty = 39;
  s.perf.supply_flow = 204;   s.perf.exhaust_flow = 198;
  s.perf.supply_rpm = 1920;   s.perf.exhaust_rpm = 2030;
  s.perf.power = 38;
  s.perf.specific_power = 0.1891f;
  s.perf.flow_balance = 3;
  s.perf.bypass_open = 0;
  s.perf.heat_recovery = 87;
  s.perf.supply_air_temp = 19.4f;
  s.perf.heat_saved = 412;
  s.perf.energy_used_ytd = 186;
  s.perf.heat_saved_ytd = 2140;
  return s;
}

static void testFull() {
  TEST("live JSON: everything known, keys and order of the contract");
  CHECK_JSON(json(fullState()),
    "{\"fw\":\"2.2.0\",\"name\":\"\",\"lang\":\"en\",\"speed\":2,\"boost\":false,\"boost_min\":0,"
    "\"mode\":\"auto\",\"mode_temp\":false,\"profile\":0,\"in_temp_x10\":215,\"in_hum\":45,\"out_temp_x10\":83,"
    "\"out_hum\":62,\"filter_days\":87,\"filter_line\":\"Filter change\\nin 87 days\","
    "\"filter_warn\":false,\"error\":false,\"time\":\"14:32\",\"date\":\"19 Dec. 2026\",\"wifi\":3,"
    "\"screen\":true,\"unit\":true,"
    "\"perf\":{\"supply_duty\":42,\"exhaust_duty\":39,\"supply_flow\":204,\"exhaust_flow\":198,"
    "\"supply_rpm\":1920,\"exhaust_rpm\":2030,\"power\":38,\"specific_power_x100\":19,"
    "\"flow_balance\":3,\"bypass_open\":0,\"heat_recovery\":87,\"supply_air_temp_x10\":194,"
    "\"heat_saved\":412,\"energy_used_ytd\":186,\"heat_saved_ytd\":2140}}");
}

static void testUnknown() {
  TEST("live JSON: nothing known, the keys are absent");
  AppLive s = unknownState();
  static const char* const NOTHING =
    "{\"fw\":\"2.2.0\",\"name\":\"\",\"lang\":\"en\",\"speed\":0,\"boost\":false,\"boost_min\":0,"
    "\"mode\":\"\",\"mode_temp\":false,\"profile\":0,\"filter_warn\":false,\"error\":false,\"time\":\"\",\"date\":\"\","
    "\"wifi\":0,\"screen\":true,\"unit\":true,\"perf\":{}}";
  CHECK_JSON(json(s), NOTHING);
  // whatever stands in a field that is not known does not show
  s.in_temp = 23.0f; s.in_hum = 45.0f; s.out_temp = 20.5f; s.out_hum = 50.0f;
  s.filter_days = 5; s.filter_line = "x";
  s.perf = fullState().perf;
  s.perf.valid = 0;
  CHECK_JSON(json(s), NOTHING);
}

static void testUnitSilent() {
  TEST("live JSON: unit silent, every value known -> the short form");
  AppLive s = fullState();
  s.unit = false;
  s.screen = false;
  s.speed = 3; s.boost = true; s.boost_min = 20; s.mode = APP_MODE_MANUAL; s.profile = 1; s.error = true;
  s.filter_days = 5;   // would warn
  CHECK_JSON(json(s),
    "{\"fw\":\"2.2.0\",\"name\":\"\",\"lang\":\"en\",\"speed\":3,\"boost\":true,\"boost_min\":20,"
    "\"mode\":\"manual\",\"mode_temp\":false,\"profile\":1,\"filter_warn\":false,\"error\":false,\"time\":\"14:32\","
    "\"date\":\"19 Dec. 2026\",\"wifi\":3,\"screen\":false,\"unit\":false,\"perf\":{}}");
  s.unit = true;       // heard again: everything is back
  CHECK(hasText(json(s), "\"filter_days\":5,") && hasText(json(s), "\"filter_warn\":true"));
  CHECK(hasText(json(s), "\"screen\":false,\"unit\":true,\"perf\":{\"supply_duty\":42,"));
}

static void testParts() {
  TEST("live JSON: each value alone, boost, mode, profile, error");
  static const char* const KEYS[] = { "\"in_temp_x10\":", "\"in_hum\":", "\"out_temp_x10\":", "\"out_hum\":",
                                      "\"filter_days\":" };
  for (int i = 0; i < 5; i++) {
    AppLive s = unknownState();
    s.has_in_temp = i == 0; s.has_in_hum = i == 1; s.has_out_temp = i == 2; s.has_out_hum = i == 3;
    s.has_filter_days = i == 4;
    std::string j = json(s);
    for (int k = 0; k < 5; k++) CHECK(hasText(j, KEYS[k]) == (k == i));
    CHECK(hasText(j, "\"filter_line\":") == (i == 4));
  }
  static const char* const PERF[] = {
    "supply_duty", "exhaust_duty", "supply_flow", "exhaust_flow", "supply_rpm", "exhaust_rpm", "power",
    "specific_power_x100", "flow_balance", "bypass_open", "heat_recovery", "supply_air_temp_x10",
    "heat_saved", "energy_used_ytd", "heat_saved_ytd" };
  for (int i = 0; i < 15; i++) {   // the order of the GUI_FAN_* bits
    AppLive s = unknownState();
    s.perf.valid = 1u << i;
    std::string want = std::string("\"perf\":{\"") + PERF[i] + "\":0}}";
    CHECK(hasText(json(s), want.c_str()));
  }
  AppLive s = unknownState();
  s.speed = 3; s.boost = true; s.boost_min = 20; s.mode = APP_MODE_MANUAL; s.profile = 2; s.error = true;
  std::string j = json(s);
  CHECK(hasText(j, "\"speed\":3,\"boost\":true,\"boost_min\":20,\"mode\":\"manual\",\"mode_temp\":false,\"profile\":2,"));
  CHECK(hasText(j, "\"error\":true,"));
  s.mode_temp = true;   // MANUAL with the clock
  CHECK(hasText(json(s), "\"mode\":\"manual\",\"mode_temp\":true,\"profile\":2,"));
  s.unit = false;       // the look stays, as the button does
  CHECK(hasText(json(s), "\"mode\":\"manual\",\"mode_temp\":true,\"profile\":2,"));
}

static void testErrorLine() {
  TEST("error_line: only with a fault and a text, right after error");
  AppLive s = unknownState();
  s.error = true;
  s.error_line = "SENSOR_ODA\nERROR";
  CHECK(hasText(json(s), "\"error\":true,\"error_line\":\"SENSOR_ODA\\nERROR\",\"time\":"));
  s.error_line = "";
  CHECK(!hasText(json(s), "error_line"));
  s.error_line = NULL;
  CHECK(!hasText(json(s), "error_line"));
  s.error = false;
  s.error_line = "SENSOR_ODA\nERROR";
  CHECK(!hasText(json(s), "error_line"));

  TEST("error: none while the unit is not heard, back when it is");
  s.error = true;
  s.unit = false;
  CHECK(hasText(json(s), "\"error\":false,\"time\":"));
  CHECK(!hasText(json(s), "error_line"));
  s.unit = true;
  CHECK(hasText(json(s), "\"error\":true,\"error_line\":\"SENSOR_ODA\\nERROR\","));
}

static std::string inTemp(float v) {
  AppLive s = unknownState();
  s.has_in_temp = true;
  s.in_temp = v;
  std::string j = json(s);
  size_t a = j.find("\"in_temp_x10\":") + 14;
  return j.substr(a, j.find(',', a) - a);
}

static void testRounding() {
  TEST("rounding: nearest, negative values too");
  CHECK(inTemp(21.5f) == "215");
  CHECK(inTemp(21.44f) == "214");
  CHECK(inTemp(21.46f) == "215");
  CHECK(inTemp(0.0f) == "0");
  CHECK(inTemp(-0.1f) == "-1");
  CHECK(inTemp(-0.04f) == "0");
  CHECK(inTemp(-0.06f) == "-1");
  CHECK(inTemp(-9.5f) == "-95");
  CHECK(inTemp(-33.34f) == "-333");
  CHECK(inTemp(-33.36f) == "-334");
  CHECK(inTemp(1e30f) == "32767");
  CHECK(inTemp(-1e30f) == "-32768");
  // every value the unit can send ("%.1f" of 16 bits of tenths)
  int wrong = 0;
  for (int t = -32768; t <= 32767; t++) {
    char text[16];
    snprintf(text, sizeof(text), "%.1f", t / 10.0);
    if (appTenths(strtof(text, NULL)) != t) wrong++;
  }
  CHECK(wrong == 0);

  AppLive s = unknownState();
  s.has_out_temp = true; s.out_temp = -12.3f;
  s.has_in_hum = true;   s.in_hum = 44.5f;
  s.has_out_hum = true;  s.out_hum = 61.4f;
  s.perf.valid = GUI_FAN_SPECIFIC_POWER | GUI_FAN_FLOW_BALANCE | GUI_FAN_SUPPLY_TEMP;
  s.perf.specific_power = 0.196f;
  s.perf.flow_balance = -7;
  s.perf.supply_air_temp = -2.5f;
  std::string j = json(s);
  CHECK(hasText(j, "\"in_hum\":45,\"out_temp_x10\":-123,\"out_hum\":61,"));
  CHECK(hasText(j, "\"perf\":{\"specific_power_x100\":20,\"flow_balance\":-7,\"supply_air_temp_x10\":-25}"));
}

static void testFilterWarn() {
  TEST("filter_warn: known and at or below the threshold");
  AppLive s = unknownState();
  s.filter_threshold = 14;
  s.has_filter_days = true;
  s.filter_days = 15; CHECK(hasText(json(s), "\"filter_warn\":false"));
  s.filter_days = 14; CHECK(hasText(json(s), "\"filter_warn\":true"));
  s.filter_days = 0;  CHECK(hasText(json(s), "\"filter_days\":0,\"filter_line\":\"\",\"filter_warn\":true"));
  s.has_filter_days = false; CHECK(hasText(json(s), "\"filter_warn\":false"));
  s.has_filter_days = true;
  s.filter_threshold = 0; CHECK(hasText(json(s), "\"filter_warn\":true"));
  s.filter_days = 1;      CHECK(hasText(json(s), "\"filter_warn\":false"));
}

static void testEscaping() {
  TEST("texts are escaped by JsonWriter");
  AppLive s = unknownState();
  s.name = "Vent \"1\" \\ \xC3\xA9 \xFF\x01";
  CHECK(hasText(json(s), "\"name\":\"Vent \\\"1\\\" \\\\ \xC3\xA9 \\ufffd\\u0001\",\"lang\""));
  s.name = NULL;   // a missing text is an empty one
  CHECK(hasText(json(s), "\"name\":\"\",\"lang\""));
}

static void testSize() {
  TEST("worst-case size fits APP_LIVE_JSON_CAP");
  // every byte becomes \ufffd, 6 characters
  const std::string fw(15, '\xFF'), name(CONFIG_NAME_MAX, '\xFF'), lang(2, '\xFF'),
      line(APP_FILTER_LINE_LEN - 1, '\xFF'), time(5, '\xFF'), date(APP_DATE_LEN - 1, '\xFF'),
      error(ErrorSet::LINES_MAX_LEN, '\xFF');
  AppLive s = unknownState();
  s.fw = fw.c_str(); s.name = name.c_str(); s.lang = lang.c_str();
  s.filter_line = line.c_str(); s.time = time.c_str(); s.date = date.c_str();
  s.speed = s.boost_min = s.profile = s.filter_days = s.wifi = INT_MIN;
  s.mode = APP_MODE_MANUAL;
  s.has_in_temp = s.has_in_hum = s.has_out_temp = s.has_out_hum = s.has_filter_days = true;
  s.in_temp = s.out_temp = -1e30f;
  s.in_hum = s.out_hum = 1e30f;
  s.perf.valid = ALL_BITS;
  s.perf.supply_duty = s.perf.exhaust_duty = s.perf.supply_flow = s.perf.exhaust_flow = INT32_MIN;
  s.perf.supply_rpm = s.perf.exhaust_rpm = s.perf.power = s.perf.flow_balance = INT32_MIN;
  s.perf.bypass_open = s.perf.heat_recovery = s.perf.heat_saved = INT32_MIN;
  s.perf.energy_used_ytd = s.perf.heat_saved_ytd = INT32_MIN;
  s.perf.specific_power = 1e30f;
  s.perf.supply_air_temp = -1e30f;
  s.boost = s.mode_temp = s.screen = false;   // longer than "true"
  s.error = true; s.error_line = error.c_str();   // with its line
  // unit stays true: false leaves the values out
  // filter_warn: INT_MIN days are below every threshold, so "true" here; + 1 for "false"
  size_t worst = json(s).size() + 1;
  printf("  %u characters + '\\0'\n", (unsigned)worst);
  CHECK(worst == 1777);   // the figure in app_logic.h
  CHECK(worst + 1 <= APP_LIVE_JSON_CAP);

  TEST("a buffer that is too small: ok() is false, nothing past its end");
  AppLive f = fullState();
  size_t need = json(f).size() + 1;
  char buf[APP_LIVE_JSON_CAP];
  memset(buf, '#', sizeof(buf));
  JsonWriter exact(buf, need);
  writeLiveJson(exact, f);
  CHECK(exact.ok() && buf[need] == '#');
  memset(buf, '#', sizeof(buf));
  JsonWriter small(buf, need - 1);
  writeLiveJson(small, f);
  CHECK(!small.ok() && buf[need - 1] == '#');
}

static bool press(const char* b, const char* v, AppButton button, int value) {
  AppPress p;
  p.button = button == APP_MINUS ? APP_PLUS : APP_MINUS;
  p.value = 99;
  return parseAppPress(b, v, &p) && p.button == button && p.value == value;
}

static bool refused(const char* b, const char* v) {
  AppPress p;
  p.button = APP_BOOST;
  p.value = 99;
  return !parseAppPress(b, v, &p) && p.button == APP_BOOST && p.value == 99;   // unchanged
}

static void testPress() {
  TEST("press: every button");
  CHECK(press("minus", NULL, APP_MINUS, 0));
  CHECK(press("plus", NULL, APP_PLUS, 0));
  CHECK(press("boost", NULL, APP_BOOST, 0));
  CHECK(press("minus", "", APP_MINUS, 0));
  CHECK(press("plus", "7", APP_PLUS, 0));   // takes no v: ignored
  CHECK(press("mode", "auto", APP_MODE, 0));
  CHECK(press("mode", "manual", APP_MODE, 1));
  CHECK(press("profile", "0", APP_PROFILE, 0));
  CHECK(press("profile", "1", APP_PROFILE, 1));
  CHECK(press("profile", "2", APP_PROFILE, 2));

  TEST("press: bad b, missing or bad v");
  static const char* const BAD_B[] = { "", "Minus", "minus ", " plus", "boos", "boost1", "auto", "3" };
  for (size_t i = 0; i < sizeof(BAD_B) / sizeof(BAD_B[0]); i++) CHECK(refused(BAD_B[i], "1"));
  CHECK(refused(NULL, "1"));
  CHECK(refused(NULL, NULL));
  static const char* const BAD_MODE[] = { "", "AUTO", "auto ", "0", "1", "manua", "manuals" };
  for (size_t i = 0; i < sizeof(BAD_MODE) / sizeof(BAD_MODE[0]); i++) CHECK(refused("mode", BAD_MODE[i]));
  CHECK(refused("mode", NULL));
  static const char* const BAD_PROFILE[] = { "", "3", "-1", "9", "00", "01", "1 ", " 1", "1.0", "x", "/" };
  for (size_t i = 0; i < sizeof(BAD_PROFILE) / sizeof(BAD_PROFILE[0]); i++) CHECK(refused("profile", BAD_PROFILE[i]));
  CHECK(refused("profile", NULL));
  CHECK(!parseAppPress("plus", NULL, NULL));
}

static void testModeToggle() {
  TEST("mode press: sent only when the wanted mode is not shown, in all four looks");
  // MODE, nothing known yet
  CHECK(appModeToggleNeeded(APP_MODE_UNKNOWN, false, 0));
  CHECK(appModeToggleNeeded(APP_MODE_UNKNOWN, false, 1));
  // AUTO
  CHECK(!appModeToggleNeeded(APP_MODE_AUTO, false, 0));
  CHECK(appModeToggleNeeded(APP_MODE_AUTO, false, 1));
  // MANUAL with the clock: back to the schedule, or lasting manual
  CHECK(appModeToggleNeeded(APP_MODE_MANUAL, true, 0));
  CHECK(appModeToggleNeeded(APP_MODE_MANUAL, true, 1));
  // MANUAL
  CHECK(appModeToggleNeeded(APP_MODE_MANUAL, false, 0));
  CHECK(!appModeToggleNeeded(APP_MODE_MANUAL, false, 1));
}

int main() {
  testFull();
  testUnknown();
  testUnitSilent();
  testParts();
  testErrorLine();
  testRounding();
  testFilterWarn();
  testEscaping();
  testSize();
  testPress();
  testModeToggle();
  printf("\n%d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
