#ifndef BUILD_DEFAULTS_H
#define BUILD_DEFAULTS_H

// Compile-time settings: src/secrets.h when there is one, built-in values for
// whatever it does not define. Include this header, never secrets.h itself:
// the firmware builds without a secrets.h (settings then come from NVS, see
// config_store.h).
//
// The built-in values are those of secrets_template.h, except where a
// secrets.h without the line got another value so far (marked below): an
// older secrets.h keeps working as before.

#if __has_include("../secrets.h")
#include "../secrets.h"
#define BUILD_HAS_SECRETS_H 1
#else
#define BUILD_HAS_SECRETS_H 0
#endif

// Wi-Fi (empty name = no Wi-Fi configured)
#ifndef WIFI_SSID
#define WIFI_SSID ""
#endif
#ifndef WIFI_PASS
#define WIFI_PASS ""
#endif

// MQTT
#ifndef MQTT_ENABLED
#define MQTT_ENABLED true
#endif
#ifndef MQTT_HOST
#define MQTT_HOST ""
#endif
#ifndef MQTT_PORT
#define MQTT_PORT 1883
#endif
#ifndef MQTT_USER
#define MQTT_USER ""
#endif
#ifndef MQTT_PASS
#define MQTT_PASS ""
#endif
#ifndef MQTT_PREFIX
#define MQTT_PREFIX "comfoair"
#endif

#ifndef REMOTE_CLIENT_MODE
#define REMOTE_CLIENT_MODE false
#endif

#ifndef TIMEZONE
#define TIMEZONE "CET-1CEST,M3.5.0,M10.5.0/3"
#endif

#ifndef UI_LANGUAGE
#define UI_LANGUAGE "en"
#endif

#ifndef WARNING_THRESHOLD_DAYS
#if BUILD_HAS_SECRETS_H
#define WARNING_THRESHOLD_DAYS 100   // filter_data.h's value for a secrets.h without the line
#else
#define WARNING_THRESHOLD_DAYS 21
#endif
#endif

// Night mode
#ifndef NTM_ENABLED
#define NTM_ENABLED false
#endif
#ifndef NTM_PERMANENT
#define NTM_PERMANENT false
#endif
#ifndef NTM_START_HOUR
#define NTM_START_HOUR 22
#endif
#ifndef NTM_END_HOUR
#define NTM_END_HOUR 6
#endif
#ifndef NTM_WAKE_DURATION_SEC
#define NTM_WAKE_DURATION_SEC 30
#endif

// Dimming
#ifndef DIMMING_ENABLED
#if BUILD_HAS_SECRETS_H
#define DIMMING_ENABLED false   // ScreenManager's value for a secrets.h without the line
#else
#define DIMMING_ENABLED true
#endif
#endif
#ifndef DIMMING_DEFAULT_BRIGHTNESS
#define DIMMING_DEFAULT_BRIGHTNESS 0
#endif

#endif
