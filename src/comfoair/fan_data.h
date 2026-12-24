#ifndef FAN_DATA_H
#define FAN_DATA_H

#include <Arduino.h>
#include "../ui/fan_data_view.h"  // GUI_FanData_t

namespace comfoair {

// Fan, power, bypass, temperature and energy values for the performance screen.
// Fed with every decoded value: from CAN on a wired screen (ComfoAir::loop),
// from the bridge's MQTT topics in client mode. Keeps the last value of each
// and whether it was ever reported; derived figures come from FanStats.
// The display is updated at most once a second, only when something changed,
// and never without a display (headless bridge).
class FanDataManager {
public:
    FanDataManager();

    // name: decoded name (e.g. "supply_fan_flow"), value: its text.
    // Names this screen does not show are ignored.
    void onValue(const char* name, const char* value);

    // Remote client, PERFORMANCE page left: forget the values fed by the
    // performance topics (not received while the page is not shown), so the
    // page never shows old figures. Extract and outdoor temperature come
    // through the main-screen topics and are kept.
    void forgetRemoteValues();

    void loop();

    // Every value known now and the derived figures, as the performance
    // screen shows them; also without a display (web app). Nothing reported:
    // out->valid is 0.
    void snapshot(GUI_FanData_t* out) const;

private:
    enum Field {
        SUPPLY_DUTY,
        EXHAUST_DUTY,
        SUPPLY_FLOW,
        EXHAUST_FLOW,
        SUPPLY_RPM,
        EXHAUST_RPM,
        POWER,
        BYPASS,
        SUPPLY_TEMP,
        EXTRACT_TEMP,
        OUTDOOR_TEMP,
        HEAT_SAVED,        // avoided heating now, W
        ENERGY_YTD,        // power consumption this year, kWh
        HEAT_SAVED_YTD,    // avoided heating this year, kWh
        FIELD_COUNT
    };

    static_assert(FIELD_COUNT <= 16, "seen has one bit per field");

    static const unsigned long DISPLAY_UPDATE_INTERVAL_MS = 1000;

    float values[FIELD_COUNT];
    uint16_t seen;               // bit per Field: reported at least once
    bool changed;                // something new since the last display update
    unsigned long last_display_update;

    static int fieldFor(const char* name);  // Field, or -1
    bool has(Field f) const { return (seen & (1u << f)) != 0; }
    static const uint16_t MAIN_SCREEN_FIELDS = (1u << EXTRACT_TEMP) | (1u << OUTDOOR_TEMP);
    void updateDisplay();
};

} // namespace comfoair

#endif
