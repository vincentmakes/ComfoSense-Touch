#ifndef GUI_FAN_DATA_VIEW_H
#define GUI_FAN_DATA_VIEW_H

// What the performance screen shows, as FanDataManager (C++) hands it over.
// Plain C without LVGL, so fan_data.cpp can be tested on the host
// (test/host/fan_data_test.cpp). Included by GUI.h.

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Values for the performance screen, filled by FanDataManager (C++).
// A value is only shown when its GUI_FAN_* bit is set in `valid`.
enum {
    GUI_FAN_SUPPLY_DUTY    = 1 << 0,
    GUI_FAN_EXHAUST_DUTY   = 1 << 1,
    GUI_FAN_SUPPLY_FLOW    = 1 << 2,
    GUI_FAN_EXHAUST_FLOW   = 1 << 3,
    GUI_FAN_SUPPLY_RPM     = 1 << 4,
    GUI_FAN_EXHAUST_RPM    = 1 << 5,
    GUI_FAN_POWER          = 1 << 6,
    GUI_FAN_SPECIFIC_POWER = 1 << 7,
    GUI_FAN_FLOW_BALANCE   = 1 << 8,
    GUI_FAN_BYPASS         = 1 << 9,
    GUI_FAN_HEAT_RECOVERY  = 1 << 10,
    GUI_FAN_SUPPLY_TEMP    = 1 << 11,
    GUI_FAN_HEAT_SAVED     = 1 << 12,
    GUI_FAN_ENERGY_YTD     = 1 << 13,
    GUI_FAN_HEAT_SAVED_YTD = 1 << 14
};

typedef struct {
    uint32_t valid;            // GUI_FAN_* bits
    int32_t  supply_duty;      // %
    int32_t  exhaust_duty;     // %
    int32_t  supply_flow;      // m3/h
    int32_t  exhaust_flow;     // m3/h
    int32_t  supply_rpm;
    int32_t  exhaust_rpm;
    int32_t  power;            // W
    float    specific_power;   // Wh/m3
    int32_t  flow_balance;     // %, negative when more air is extracted
    int32_t  bypass_open;      // %
    int32_t  heat_recovery;    // %
    float    supply_air_temp;  // °C
    int32_t  heat_saved;       // W, avoided heating now (PDO 213)
    int32_t  energy_used_ytd;  // kWh, power consumption this year (PDO 129)
    int32_t  heat_saved_ytd;   // kWh, avoided heating this year (PDO 214)
} GUI_FanData_t;

// Performance screen: shows the values (any time; redrawn only while shown)
void GUI_update_fan_data(const GUI_FanData_t* data);

#ifdef __cplusplus
}
#endif

#endif
