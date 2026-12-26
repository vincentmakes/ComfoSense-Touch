#ifndef CONFIG_STORE_H
#define CONFIG_STORE_H

// Device settings: secrets.h / built-in values (build_defaults.h), overridden
// by what was saved in NVS (namespace "comfosense"; the brightness, language
// and night window keys there belong to ScreenManager and main.cpp).

#include "device_config.h"

namespace comfoair {

// Once in setup(), after board detection, before any subsystem is created
void configLoad(bool has_display);

// The loaded settings. Static storage: pointers into it stay valid.
const DeviceConfig& config();

// Sanitizes, writes the keys that differ (flash wear), marks the device as
// configured and updates config(). False if a write failed.
bool configSave(const DeviceConfig& cfg);

// Writes the one key of bridge_off and, unlike configSave(), updates config()
// only when the write succeeded: false = the old choice stays, in config() and
// for every later save. The caller has checked it with bridgeSwitch().
bool configSaveBridgeOff(bool off);

// Removes the saved settings (not brightness, language or night window).
// config() keeps the loaded values until the next restart.
void configErase();

// "Erase settings" of the setup portal: configErase() plus the screen keys
// of the same namespace that other code owns (brightness, language, night
// window, see config_store.cpp). The access point password stays. Restart
// right after it: the owners still hold the old values in RAM.
void configEraseAll();

// Password of the setup access point of a board with a display (key
// "ap_pass", same namespace; made once by WiFi, kept by configErase()).
// False when none is stored or it does not fit in size.
bool apPassLoad(char* buf, size_t size);
bool apPassSave(const char* pass);

// The operating mode: true = remote client (MQTT only, no CAN), false = bridge.
// Fixed while running (a change restarts the device): safe to read anywhere
// after configLoad().
inline bool clientMode() { return config().client_mode; }

// Bridge box disabled on the setup page: neither CAN nor MQTT runs, Wi-Fi and
// the web server do. The value configLoad() read: fixed while running, also
// between a save (config().bridge_off) and the restart that follows it.
// Always false with a display and in remote client mode.
bool bridgeOff();

} // namespace comfoair

#endif
