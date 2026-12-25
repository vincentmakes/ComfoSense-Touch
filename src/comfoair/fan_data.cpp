#include "fan_data.h"
#include "fan_stats.h"
#include "../ui/fan_data_view.h"  // GUI_FanData_t, GUI_update_fan_data()
#include "../board_config.h"  // For hasDisplay()
#include <math.h>
#include <stdlib.h>
#include <string.h>

namespace comfoair {

namespace {

int32_t roundClamped(float v, int32_t lo, int32_t hi) {
    long r = lroundf(v);
    if (r < lo) return lo;
    if (r > hi) return hi;
    return (int32_t)r;
}

}  // namespace

FanDataManager::FanDataManager()
    : seen(0),
      changed(false),
      last_display_update(0) {
    for (int i = 0; i < FIELD_COUNT; i++) values[i] = 0.0f;
}

void FanDataManager::onValue(const char* name, const char* value) {
    if (!name || !value) return;

    int field = fieldFor(name);
    if (field < 0) return;

    char* end = nullptr;
    float v = strtof(value, &end);
    if (end == value || !isfinite(v)) return;  // not a number

    Field f = (Field)field;
    if (!has(f) || values[f] != v) {
        values[f] = v;
        seen |= (1u << f);
        changed = true;
    }
}

void FanDataManager::forgetRemoteValues() {
    uint16_t kept = seen & MAIN_SCREEN_FIELDS;
    if (kept == seen) return;
    seen = kept;
    changed = true;   // the tiles show "--" at the next display update
}

int FanDataManager::fieldFor(const char* name) {
    // Decoded names (message.cpp) -> field
    static const struct {
        const char* name;
        Field field;
    } NAMES[] = {
        { "supply_fan_duty",           SUPPLY_DUTY },
        { "exhaust_fan_duty",          EXHAUST_DUTY },
        { "supply_fan_flow",           SUPPLY_FLOW },
        { "exhaust_fan_flow",          EXHAUST_FLOW },
        { "supply_fan_speed",          SUPPLY_RPM },
        { "exhaust_fan_speed",         EXHAUST_RPM },
        { "power_consumption_current", POWER },
        { "bypass_state",              BYPASS },
        { "post_heater_temp_after",    SUPPLY_TEMP },  // supply air, after the post heater
        { "extract_air_temp",          EXTRACT_TEMP },
        { "outdoor_air_temp",          OUTDOOR_TEMP },
        { "ah_actual",                 HEAT_SAVED },      // PDO 213, W
        { "power_consumption_ytd",     ENERGY_YTD },      // PDO 129, kWh
        { "ah_ytd",                    HEAT_SAVED_YTD },  // PDO 214, kWh
    };
    for (size_t i = 0; i < sizeof(NAMES) / sizeof(NAMES[0]); i++) {
        if (strcmp(name, NAMES[i].name) == 0) return NAMES[i].field;
    }
    return -1;
}

void FanDataManager::loop() {
    if (!changed) return;
    unsigned long now = millis();
    if (now - last_display_update < DISPLAY_UPDATE_INTERVAL_MS) return;
    last_display_update = now;
    changed = false;
    updateDisplay();
}

void FanDataManager::updateDisplay() {
    if (!hasDisplay()) return;

    GUI_FanData_t d;
    snapshot(&d);
    GUI_update_fan_data(&d);
}

void FanDataManager::snapshot(GUI_FanData_t* out) const {
    GUI_FanData_t& d = *out;
    memset(&d, 0, sizeof(d));

    if (has(SUPPLY_DUTY))  { d.supply_duty  = roundClamped(values[SUPPLY_DUTY], 0, 100);   d.valid |= GUI_FAN_SUPPLY_DUTY; }
    if (has(EXHAUST_DUTY)) { d.exhaust_duty = roundClamped(values[EXHAUST_DUTY], 0, 100);  d.valid |= GUI_FAN_EXHAUST_DUTY; }
    if (has(SUPPLY_FLOW))  { d.supply_flow  = roundClamped(values[SUPPLY_FLOW], 0, 9999);  d.valid |= GUI_FAN_SUPPLY_FLOW; }
    if (has(EXHAUST_FLOW)) { d.exhaust_flow = roundClamped(values[EXHAUST_FLOW], 0, 9999); d.valid |= GUI_FAN_EXHAUST_FLOW; }
    if (has(SUPPLY_RPM))   { d.supply_rpm   = roundClamped(values[SUPPLY_RPM], 0, 99999);  d.valid |= GUI_FAN_SUPPLY_RPM; }
    if (has(EXHAUST_RPM))  { d.exhaust_rpm  = roundClamped(values[EXHAUST_RPM], 0, 99999); d.valid |= GUI_FAN_EXHAUST_RPM; }
    if (has(POWER))        { d.power        = roundClamped(values[POWER], 0, 9999);        d.valid |= GUI_FAN_POWER; }
    if (has(BYPASS))       { d.bypass_open  = roundClamped(values[BYPASS], 0, 100);        d.valid |= GUI_FAN_BYPASS; }
    if (has(SUPPLY_TEMP))  { d.supply_air_temp = values[SUPPLY_TEMP];                      d.valid |= GUI_FAN_SUPPLY_TEMP; }
    if (has(HEAT_SAVED))   { d.heat_saved   = roundClamped(values[HEAT_SAVED], 0, 99999);  d.valid |= GUI_FAN_HEAT_SAVED; }
    if (has(ENERGY_YTD))   { d.energy_used_ytd = roundClamped(values[ENERGY_YTD], 0, 99999);   d.valid |= GUI_FAN_ENERGY_YTD; }
    if (has(HEAT_SAVED_YTD)) { d.heat_saved_ytd = roundClamped(values[HEAT_SAVED_YTD], 0, 99999); d.valid |= GUI_FAN_HEAT_SAVED_YTD; }

    float v;
    if (has(POWER) && has(SUPPLY_FLOW) && has(EXHAUST_FLOW) &&
        FanStats::specificPower(values[POWER], values[SUPPLY_FLOW], values[EXHAUST_FLOW], &v)) {
        d.specific_power = v;
        d.valid |= GUI_FAN_SPECIFIC_POWER;
    }
    if (has(SUPPLY_FLOW) && has(EXHAUST_FLOW) &&
        FanStats::flowBalance(values[SUPPLY_FLOW], values[EXHAUST_FLOW], &v)) {
        d.flow_balance = roundClamped(v, -999, 999);
        d.valid |= GUI_FAN_FLOW_BALANCE;
    }
    if (has(SUPPLY_TEMP) && has(EXTRACT_TEMP) && has(OUTDOOR_TEMP) &&
        FanStats::heatRecovery(values[SUPPLY_TEMP], values[EXTRACT_TEMP], values[OUTDOOR_TEMP], &v)) {
        d.heat_recovery = roundClamped(v, 0, 100);
        d.valid |= GUI_FAN_HEAT_RECOVERY;
    }
}

} // namespace comfoair
