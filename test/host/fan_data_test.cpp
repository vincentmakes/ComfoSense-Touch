// Host-side test for FanDataManager (src/comfoair/fan_data.cpp): values in,
// what the performance screen is given out, snapshot() (the same without a
// display, for the web app), and forgetRemoteValues() (remote
// client: the PERFORMANCE page was left, its topics are no longer received).
//
// Build and run from the repository root (no PlatformIO needed):
//   g++ -std=c++11 -Wall -Wextra -I test/host/stubs -o /tmp/fan_data_test test/host/fan_data_test.cpp && /tmp/fan_data_test

#include <cstdio>
#include <cstring>

// fan_data.cpp includes board_config.h for hasDisplay(); that header needs
// the ESP32 core. Stand-in: a display is present unless a test says no.
#define BOARD_CONFIG_H
static bool display_present = true;
inline bool hasDisplay() { return display_present; }

static unsigned long now_ms = 1000;
unsigned long millis() { return now_ms; }

#include "../../src/ui/fan_data_view.h"

static GUI_FanData_t shown;
static int updates = 0;
extern "C" void GUI_update_fan_data(const GUI_FanData_t* data) {
  shown = *data;
  updates++;
}

#include "../../src/comfoair/fan_data.cpp"

using namespace comfoair;

static int failures = 0;
static int checks = 0;

#define CHECK(cond) do { \
    checks++; \
    if (!(cond)) { failures++; printf("  FAIL line %d: %s\n", __LINE__, #cond); } \
  } while (0)

#define TEST(name) printf("%s\n", name)

// Every value the performance screen shows, as the bridge publishes them
static void feedAll(FanDataManager& m) {
  m.onValue("supply_fan_duty", "42");
  m.onValue("exhaust_fan_duty", "39");
  m.onValue("supply_fan_flow", "204");
  m.onValue("exhaust_fan_flow", "198");
  m.onValue("supply_fan_speed", "1920");
  m.onValue("exhaust_fan_speed", "2030");
  m.onValue("power_consumption_current", "38");
  m.onValue("bypass_state", "0");
  m.onValue("post_heater_temp_after", "19.4");
  m.onValue("extract_air_temp", "21.85");
  m.onValue("outdoor_air_temp", "3.0");
  m.onValue("ah_actual", "412");
  m.onValue("power_consumption_ytd", "186");
  m.onValue("ah_ytd", "2140");
}

// One display update (FanDataManager::loop() at most once a second)
static bool step(FanDataManager& m) {
  int before = updates;
  now_ms += 1000;
  m.loop();
  return updates != before;
}

static const uint32_t ALL_BITS =
    GUI_FAN_SUPPLY_DUTY | GUI_FAN_EXHAUST_DUTY | GUI_FAN_SUPPLY_FLOW | GUI_FAN_EXHAUST_FLOW |
    GUI_FAN_SUPPLY_RPM | GUI_FAN_EXHAUST_RPM | GUI_FAN_POWER | GUI_FAN_SPECIFIC_POWER |
    GUI_FAN_FLOW_BALANCE | GUI_FAN_BYPASS | GUI_FAN_HEAT_RECOVERY | GUI_FAN_SUPPLY_TEMP |
    GUI_FAN_HEAT_SAVED | GUI_FAN_ENERGY_YTD | GUI_FAN_HEAT_SAVED_YTD;

int main() {
  TEST("nothing reported: no display update, then every value once all are in");
  {
    FanDataManager m;
    CHECK(!step(m));
    feedAll(m);
    CHECK(step(m));
    CHECK(shown.valid == ALL_BITS);
    CHECK(shown.supply_duty == 42 && shown.exhaust_duty == 39);
    CHECK(shown.supply_flow == 204 && shown.exhaust_flow == 198);
    CHECK(shown.supply_rpm == 1920 && shown.exhaust_rpm == 2030);
    CHECK(shown.power == 38);
    CHECK(shown.heat_recovery == 87);   // (19.4 - 3.0) / (21.85 - 3.0)
    CHECK(shown.flow_balance == 3);
    CHECK(shown.energy_used_ytd == 186 && shown.heat_saved_ytd == 2140);
    CHECK(!step(m));   // unchanged: no redraw
    m.onValue("supply_fan_duty", "42");
    CHECK(!step(m));   // same value again: no redraw
    m.onValue("supply_fan_duty", "not a number");
    m.onValue("unknown_topic", "5");
    CHECK(!step(m));
  }

  TEST("forgetRemoteValues(): every performance value goes, the two temperatures stay");
  {
    FanDataManager m;
    feedAll(m);
    CHECK(step(m));
    m.forgetRemoteValues();
    CHECK(step(m));       // the tiles are redrawn with "--"
    CHECK(shown.valid == 0);   // heat recovery needs the supply air temperature too
    CHECK(!step(m));
    m.forgetRemoteValues();   // nothing more to forget: no redraw
    CHECK(!step(m));

    // page opened again: the values fill in as they arrive
    m.onValue("bypass_state", "35");   // retained, at once
    CHECK(step(m));
    CHECK(shown.valid == GUI_FAN_BYPASS);
    CHECK(shown.bypass_open == 35);
    // supply air temperature alone is enough for heat recovery: the extract
    // and outdoor temperatures were kept
    m.onValue("post_heater_temp_after", "19.4");
    CHECK(step(m));
    CHECK(shown.valid == (GUI_FAN_BYPASS | GUI_FAN_SUPPLY_TEMP | GUI_FAN_HEAT_RECOVERY));
    CHECK(shown.heat_recovery == 87);
    // the same value as before the page was left is shown again
    m.onValue("supply_fan_duty", "42");
    CHECK(step(m));
    CHECK((shown.valid & GUI_FAN_SUPPLY_DUTY) != 0 && shown.supply_duty == 42);
    feedAll(m);
    CHECK(step(m));
    CHECK(shown.valid == ALL_BITS);
  }

  TEST("forgetRemoteValues() with only the main-screen temperatures: nothing changes");
  {
    FanDataManager m;
    m.onValue("extract_air_temp", "21.0");
    m.onValue("outdoor_air_temp", "4.0");
    CHECK(step(m));
    CHECK(shown.valid == 0);   // no tile for these two alone
    m.forgetRemoteValues();
    CHECK(!step(m));
    m.onValue("post_heater_temp_after", "18.0");
    CHECK(step(m));
    CHECK((shown.valid & GUI_FAN_HEAT_RECOVERY) != 0);
  }

  TEST("snapshot(): the same struct the screen received, valid == 0 with nothing reported");
  {
    FanDataManager m;
    GUI_FanData_t s, zero;
    memset(&zero, 0, sizeof(zero));
    memset(&s, 0xFF, sizeof(s));
    m.snapshot(&s);
    CHECK(s.valid == 0);
    CHECK(memcmp(&s, &zero, sizeof(s)) == 0);

    feedAll(m);
    m.snapshot(&s);           // at once, before any display update
    CHECK(s.valid == ALL_BITS);
    CHECK(step(m));           // a snapshot does not use up the display update
    CHECK(memcmp(&s, &shown, sizeof(s)) == 0);

    m.forgetRemoteValues();
    m.onValue("bypass_state", "35");
    CHECK(step(m));
    m.snapshot(&s);
    CHECK(s.valid == GUI_FAN_BYPASS);
    CHECK(memcmp(&s, &shown, sizeof(s)) == 0);
  }

  TEST("no display: nothing goes to the screen, snapshot() still works");
  {
    display_present = false;
    FanDataManager m;
    feedAll(m);
    CHECK(!step(m));
    GUI_FanData_t s;
    m.snapshot(&s);
    CHECK(s.valid == ALL_BITS);
    CHECK(s.supply_duty == 42 && s.heat_recovery == 87 && s.heat_saved_ytd == 2140);
    display_present = true;
  }

  printf("\n%d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
