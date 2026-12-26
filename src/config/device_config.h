#ifndef DEVICE_CONFIG_H
#define DEVICE_CONFIG_H

// Device settings kept in NVS (config_store.h) and their rules. Plain C++11,
// no Arduino: host-tested in test/host/device_config_test.cpp. The header
// never sees a secrets.h macro; config_store.cpp passes them in.

#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace comfoair {

struct DeviceConfig {
  bool configured;          // settings were saved once, or a secrets.h gives a Wi-Fi name
  bool wifi_on;
  char wifi_ssid[33];
  char wifi_pass[65];       // passphrase (8-63) or 64-hex-digit PSK
  bool client_mode;         // stored now, used from the run-time mode on
  bool mqtt_on;
  char mqtt_host[64];
  uint16_t mqtt_port;
  char mqtt_user[64];
  char mqtt_pass[64];
  char mqtt_prefix[33];
  char tz[48];              // POSIX TZ text
  uint16_t filter_warn_days;
  bool ntm_permanent;
  uint16_t ntm_wake_s;
  bool dim_on;
  char dev_name[25];        // optional name of this device ("" = none), UTF-8, at most 24 bytes
  bool bridge_off;          // bridge box only: disabled on the setup page, no CAN and no MQTT
};

// Compile-time values handed to configFromDefaults()
struct ConfigDefaults {
  const char* wifi_ssid;
  const char* wifi_pass;
  bool client_mode;
  bool mqtt_on;
  const char* mqtt_host;
  long mqtt_port;
  const char* mqtt_user;
  const char* mqtt_pass;
  const char* mqtt_prefix;
  const char* tz;
  long filter_warn_days;
  bool ntm_permanent;
  long ntm_wake_s;
  bool dim_on;
};

static const char CONFIG_DEFAULT_PREFIX[] = "comfoair";
static const char CONFIG_DEFAULT_TZ[] = "CET-1CEST,M3.5.0,M10.5.0/3";
static const uint16_t CONFIG_DEFAULT_PORT = 1883;
static const uint16_t CONFIG_WAKE_MIN_S = 5;
static const uint16_t CONFIG_WAKE_MAX_S = 3600;
static const uint16_t CONFIG_FILTER_DAYS_MAX = 365;
static const size_t CONFIG_NAME_MAX = 24;   // bytes of the device name

// Copies src (NULL = "") into dst and always terminates it. False when src
// had to be cut.
inline bool configCopy(char* dst, size_t size, const char* src) {
  if (!dst || size == 0) return false;
  if (!src) src = "";
  size_t len = strlen(src);
  bool fits = len < size;
  if (!fits) len = size - 1;
  memcpy(dst, src, len);
  dst[len] = '\0';
  return fits;
}

// A value of secrets_template.h left as it is ("*****"): not a real setting
inline bool configIsPlaceholder(const char* s) {
  if (!s || !*s) return false;
  for (; *s; s++) {
    if (*s != '*') return false;
  }
  return true;
}

inline bool validSsid(const char* s) {
  if (!s) return false;
  size_t len = strlen(s);
  return len >= 1 && len <= 32;
}

// Empty (open network), a WPA passphrase of 8-63 characters, or the
// 64-hex-digit PSK itself (WiFi.begin() takes both)
inline bool validWifiPass(const char* s) {
  if (!s) return false;
  size_t len = strlen(s);
  if (len == 0 || (len >= 8 && len <= 63)) return true;
  if (len != 64) return false;
  for (; *s; s++) {
    char c = *s;
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) return false;
  }
  return true;
}

// 1-63 printable ASCII characters (0x21-0x7E): a name with other bytes
// cannot be resolved (no IDN support), the setup page refuses it too
inline bool validHost(const char* s) {
  if (!s) return false;
  size_t len = strlen(s);
  if (len < 1 || len > 63) return false;
  for (; *s; s++) {
    unsigned char c = (unsigned char)*s;
    if (c < 0x21 || c > 0x7e) return false;
  }
  return true;
}

// Length of the valid UTF-8 sequence at s (1-4), 0 when the bytes there are
// not one (stray continuation byte, overlong form, surrogate, above
// U+10FFFF, cut short). s[0] must not be 0.
inline size_t configUtf8Length(const unsigned char* s) {
  unsigned char c = s[0];
  if (c < 0x80) return 1;
  size_t n;
  uint32_t cp;
  if (c >= 0xC2 && c <= 0xDF) { n = 2; cp = c & 0x1F; }
  else if (c >= 0xE0 && c <= 0xEF) { n = 3; cp = c & 0x0F; }
  else if (c >= 0xF0 && c <= 0xF4) { n = 4; cp = c & 0x07; }
  else return 0;
  for (size_t i = 1; i < n; i++) {
    if ((s[i] & 0xC0) != 0x80) return 0;   // also stops at the terminator
    cp = (cp << 6) | (s[i] & 0x3F);
  }
  if (n == 3 && cp < 0x800) return 0;                 // overlong
  if (n == 3 && cp >= 0xD800 && cp <= 0xDFFF) return 0;  // surrogate
  if (n == 4 && (cp < 0x10000 || cp > 0x10FFFF)) return 0;
  return n;
}

// Name of the device (setup page, list of devices): empty, or at most 24
// bytes of valid UTF-8 without control characters (C0, DEL, C1) and without
// a space at either end (applyForm() removes those first)
inline bool validDeviceName(const char* s) {
  if (!s) return false;
  size_t len = strlen(s);
  if (len == 0) return true;
  if (len > CONFIG_NAME_MAX || s[0] == ' ' || s[len - 1] == ' ') return false;
  const unsigned char* p = (const unsigned char*)s;
  while (*p) {
    size_t n = configUtf8Length(p);
    if (n == 0) return false;
    if (n == 1 && (*p < 0x20 || *p == 0x7F)) return false;
    if (n == 2 && p[0] == 0xC2 && p[1] < 0xA0) return false;   // U+0080-U+009F
    p += n;
  }
  return true;
}

inline bool validPort(long port) { return port >= 1 && port <= 65535; }

// 1-32 printable ASCII characters except the MQTT wildcards '+' and '#'.
// Anything else MQTT allows stays allowed (dots, '@', empty levels, a
// leading or trailing '/'): a prefix that worked in secrets.h keeps working.
inline bool validPrefix(const char* s) {
  if (!s) return false;
  size_t len = strlen(s);
  if (len < 1 || len > 32) return false;
  for (; *s; s++) {
    unsigned char c = (unsigned char)*s;
    if (c < 0x21 || c > 0x7e || c == '+' || c == '#') return false;
  }
  return true;
}

// POSIX TZ text: printable ASCII without spaces
inline bool validTz(const char* s) {
  if (!s) return false;
  size_t len = strlen(s);
  if (len < 1 || len > 47) return false;
  for (; *s; s++) {
    unsigned char c = (unsigned char)*s;
    if (c <= ' ' || c > '~') return false;
  }
  return true;
}

inline bool validWakeSeconds(long s) { return s >= CONFIG_WAKE_MIN_S && s <= CONFIG_WAKE_MAX_S; }
inline bool validFilterDays(long d) { return d >= 0 && d <= CONFIG_FILTER_DAYS_MAX; }

// Template placeholders count as empty
inline void configCopyDefault(char* dst, size_t size, const char* src) {
  configCopy(dst, size, configIsPlaceholder(src) ? "" : src);
}

inline uint16_t configClamp(long v, long lo, long hi) {
  if (v < lo) v = lo;
  if (v > hi) v = hi;
  return (uint16_t)v;
}

// Makes any struct safe to run with (also one read from NVS or sent by the
// portal): every string terminated, values in range, modes consistent.
inline void configSanitize(DeviceConfig& c, bool has_display) {
  c.wifi_ssid[sizeof(c.wifi_ssid) - 1] = '\0';
  c.wifi_pass[sizeof(c.wifi_pass) - 1] = '\0';
  c.mqtt_host[sizeof(c.mqtt_host) - 1] = '\0';
  c.mqtt_user[sizeof(c.mqtt_user) - 1] = '\0';
  c.mqtt_pass[sizeof(c.mqtt_pass) - 1] = '\0';
  c.mqtt_prefix[sizeof(c.mqtt_prefix) - 1] = '\0';
  c.tz[sizeof(c.tz) - 1] = '\0';
  c.dev_name[sizeof(c.dev_name) - 1] = '\0';
  if (!validDeviceName(c.dev_name)) c.dev_name[0] = '\0';

  // A host with spaces or control characters cannot be resolved: none
  if (c.mqtt_host[0] && !validHost(c.mqtt_host)) c.mqtt_host[0] = '\0';
  if (!validPrefix(c.mqtt_prefix)) configCopy(c.mqtt_prefix, sizeof(c.mqtt_prefix), CONFIG_DEFAULT_PREFIX);
  if (c.mqtt_port == 0) c.mqtt_port = CONFIG_DEFAULT_PORT;
  if (!validTz(c.tz)) configCopy(c.tz, sizeof(c.tz), CONFIG_DEFAULT_TZ);
  c.ntm_wake_s = configClamp(c.ntm_wake_s, CONFIG_WAKE_MIN_S, CONFIG_WAKE_MAX_S);
  c.filter_warn_days = configClamp(c.filter_warn_days, 0, CONFIG_FILTER_DAYS_MAX);

  // A remote client needs a screen, and gets everything over Wi-Fi + MQTT.
  // A board without a screen can only be reached over Wi-Fi: always on.
  if (!has_display) {
    c.client_mode = false;
    c.wifi_on = true;
  }
  if (c.client_mode) {
    c.wifi_on = true;
    c.mqtt_on = true;
  }

  // Only a box without a screen can be disabled (POST /api/bridge)
  if (has_display || c.client_mode) c.bridge_off = false;
}

// Fills c from compile-time values. Not sanitized: configLoad() does that
// after the stored values are applied.
inline void configFromDefaults(const ConfigDefaults& d, DeviceConfig& c) {
  memset(&c, 0, sizeof(c));
  c.wifi_on = true;
  configCopyDefault(c.wifi_ssid, sizeof(c.wifi_ssid), d.wifi_ssid);
  configCopyDefault(c.wifi_pass, sizeof(c.wifi_pass), d.wifi_pass);
  c.client_mode = d.client_mode;
  c.mqtt_on = d.mqtt_on;
  configCopyDefault(c.mqtt_host, sizeof(c.mqtt_host), d.mqtt_host);
  c.mqtt_port = validPort(d.mqtt_port) ? (uint16_t)d.mqtt_port : CONFIG_DEFAULT_PORT;
  configCopyDefault(c.mqtt_user, sizeof(c.mqtt_user), d.mqtt_user);
  configCopyDefault(c.mqtt_pass, sizeof(c.mqtt_pass), d.mqtt_pass);
  configCopyDefault(c.mqtt_prefix, sizeof(c.mqtt_prefix), d.mqtt_prefix);
  configCopyDefault(c.tz, sizeof(c.tz), d.tz);
  c.filter_warn_days = configClamp(d.filter_warn_days, 0, CONFIG_FILTER_DAYS_MAX);
  c.ntm_permanent = d.ntm_permanent;
  c.ntm_wake_s = configClamp(d.ntm_wake_s, CONFIG_WAKE_MIN_S, CONFIG_WAKE_MAX_S);
  c.dim_on = d.dim_on;
  c.configured = c.wifi_ssid[0] != '\0';
}

// Settings only read at boot: a change needs a restart. Wi-Fi, time zone,
// filter days and night values can be applied while running.
inline bool configNeedsRestart(const DeviceConfig& old_cfg, const DeviceConfig& now) {
  return old_cfg.client_mode != now.client_mode ||
         old_cfg.mqtt_on != now.mqtt_on ||
         strcmp(old_cfg.mqtt_host, now.mqtt_host) != 0 ||
         old_cfg.mqtt_port != now.mqtt_port ||
         strcmp(old_cfg.mqtt_user, now.mqtt_user) != 0 ||
         strcmp(old_cfg.mqtt_pass, now.mqtt_pass) != 0 ||
         strcmp(old_cfg.mqtt_prefix, now.mqtt_prefix) != 0 ||
         old_cfg.dim_on != now.dim_on ||
         old_cfg.bridge_off != now.bridge_off;
}

} // namespace comfoair

#endif
