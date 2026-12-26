#include "config_store.h"
#include "build_defaults.h"
#include <Preferences.h>

#include "../serial_logger.h"
#define Serial LogSerial

namespace comfoair {

static const char* PREFS_NAMESPACE = "comfosense";
static const char* KEY_CFG_OK = "cfg_ok";
static const char* KEY_WIFI_ON = "wifi_on";
static const char* KEY_WIFI_SSID = "wifi_ssid";
static const char* KEY_WIFI_PASS = "wifi_pass";
static const char* KEY_MODE = "mode";            // 0 bridge, 1 remote client
static const char* KEY_MQTT_ON = "mqtt_on";
static const char* KEY_MQTT_HOST = "mqtt_host";
static const char* KEY_MQTT_PORT = "mqtt_port";
static const char* KEY_MQTT_USER = "mqtt_user";
static const char* KEY_MQTT_PASS = "mqtt_pass";
static const char* KEY_MQTT_PREFIX = "mqtt_prefix";
static const char* KEY_TZ = "tz";
static const char* KEY_FILTER_DAYS = "filt_days";
static const char* KEY_NTM_PERM = "ntm_perm";
static const char* KEY_NTM_WAKE = "ntm_wake_s";
static const char* KEY_DIM_ON = "dim_on";
static const char* KEY_DEV_NAME = "dev_name";    // optional name of the device (setup page)
static const char* KEY_BRIDGE_OFF = "br_off";    // bridge box disabled (setup page)

// Not in ALL_KEYS: kept by configErase() (the password printed or noted
// for the device stays the same)
static const char* KEY_AP_PASS = "ap_pass";

static const char* const ALL_KEYS[] = {
  KEY_CFG_OK, KEY_WIFI_ON, KEY_WIFI_SSID, KEY_WIFI_PASS, KEY_MODE, KEY_MQTT_ON,
  KEY_MQTT_HOST, KEY_MQTT_PORT, KEY_MQTT_USER, KEY_MQTT_PASS, KEY_MQTT_PREFIX,
  KEY_TZ, KEY_FILTER_DAYS, KEY_NTM_PERM, KEY_NTM_WAKE, KEY_DIM_ON, KEY_DEV_NAME,
  KEY_BRIDGE_OFF,
};

static DeviceConfig g_config;
static bool g_has_display = false;
static bool g_cfg_ok_stored = false;
static bool g_bridge_off = false;   // as read at boot, see bridgeOff()

const DeviceConfig& config() { return g_config; }

bool bridgeOff() { return g_bridge_off; }

static void buildDefaults(DeviceConfig& c) {
  ConfigDefaults d;
  d.wifi_ssid = WIFI_SSID;
  d.wifi_pass = WIFI_PASS;
  d.client_mode = REMOTE_CLIENT_MODE;
  d.mqtt_on = MQTT_ENABLED;
  d.mqtt_host = MQTT_HOST;
  d.mqtt_port = MQTT_PORT;
  d.mqtt_user = MQTT_USER;
  d.mqtt_pass = MQTT_PASS;
  d.mqtt_prefix = MQTT_PREFIX;
  d.tz = TIMEZONE;
  d.filter_warn_days = WARNING_THRESHOLD_DAYS;
  d.ntm_permanent = NTM_PERMANENT;
  d.ntm_wake_s = NTM_WAKE_DURATION_SEC;
  d.dim_on = DIMMING_ENABLED;
  configFromDefaults(d, c);

  // No silent change of a secrets.h value: say which one was cut (names and
  // lengths only, never a value)
  struct { const char* macro; const char* value; size_t size; } strings[] = {
    { "WIFI_SSID", d.wifi_ssid, sizeof(c.wifi_ssid) },
    { "WIFI_PASS", d.wifi_pass, sizeof(c.wifi_pass) },
    { "MQTT_HOST", d.mqtt_host, sizeof(c.mqtt_host) },
    { "MQTT_USER", d.mqtt_user, sizeof(c.mqtt_user) },
    { "MQTT_PASS", d.mqtt_pass, sizeof(c.mqtt_pass) },
    { "MQTT_PREFIX", d.mqtt_prefix, sizeof(c.mqtt_prefix) },
    { "TIMEZONE", d.tz, sizeof(c.tz) },
  };
  for (size_t i = 0; i < sizeof(strings) / sizeof(strings[0]); i++) {
    if (configIsPlaceholder(strings[i].value)) continue;
    if (strlen(strings[i].value) >= strings[i].size) {
      Serial.printf("[CFG] %s of the build is longer than %u characters - cut\n",
                    strings[i].macro, (unsigned)(strings[i].size - 1));
    }
  }
}

// A build value (not one read from NVS) that configSanitize() replaced
static void logReplaced(const char* macro, bool from_nvs, const char* built, const char* now) {
  if (from_nvs || strcmp(built, now) == 0) return;
  Serial.printf("[CFG] %s of the build is not usable (\"%s\") - using \"%s\"\n",
                macro, built, now[0] ? now : "(none)");
}

// A stored string replaces the field only if it fits (getString() returns 0
// for a value longer than the buffer)
static bool readString(Preferences& prefs, const char* key, char* field, size_t size) {
  if (!prefs.isKey(key)) return false;
  char buf[96];
  if (size > sizeof(buf)) size = sizeof(buf);
  if (prefs.getString(key, buf, size) == 0) return false;
  configCopy(field, size, buf);
  return true;
}

static bool readBool(Preferences& prefs, const char* key, bool& field) {
  if (!prefs.isKey(key)) return false;
  field = prefs.getBool(key, field);
  return true;
}

static bool readUShort(Preferences& prefs, const char* key, uint16_t& field) {
  if (!prefs.isKey(key)) return false;
  field = prefs.getUShort(key, field);
  return true;
}

void configLoad(bool has_display) {
  g_has_display = has_display;
  DeviceConfig c;
  buildDefaults(c);
  const DeviceConfig built = c;
  bool host_stored = false, prefix_stored = false, tz_stored = false;

  int stored = 0;
  Preferences prefs;
  if (prefs.begin(PREFS_NAMESPACE, false)) {
    bool cfg_ok = false;
    if (readBool(prefs, KEY_CFG_OK, cfg_ok)) stored++;
    g_cfg_ok_stored = cfg_ok;
    if (cfg_ok) c.configured = true;

    if (readBool(prefs, KEY_WIFI_ON, c.wifi_on)) stored++;
    if (readString(prefs, KEY_WIFI_SSID, c.wifi_ssid, sizeof(c.wifi_ssid))) stored++;
    if (readString(prefs, KEY_WIFI_PASS, c.wifi_pass, sizeof(c.wifi_pass))) stored++;
    if (prefs.isKey(KEY_MODE)) {
      c.client_mode = prefs.getUChar(KEY_MODE, c.client_mode ? 1 : 0) == 1;
      stored++;
    }
    if (readBool(prefs, KEY_MQTT_ON, c.mqtt_on)) stored++;
    if ((host_stored = readString(prefs, KEY_MQTT_HOST, c.mqtt_host, sizeof(c.mqtt_host)))) stored++;
    if (readUShort(prefs, KEY_MQTT_PORT, c.mqtt_port)) stored++;
    if (readString(prefs, KEY_MQTT_USER, c.mqtt_user, sizeof(c.mqtt_user))) stored++;
    if (readString(prefs, KEY_MQTT_PASS, c.mqtt_pass, sizeof(c.mqtt_pass))) stored++;
    if ((prefix_stored = readString(prefs, KEY_MQTT_PREFIX, c.mqtt_prefix, sizeof(c.mqtt_prefix)))) stored++;
    if ((tz_stored = readString(prefs, KEY_TZ, c.tz, sizeof(c.tz)))) stored++;
    if (readUShort(prefs, KEY_FILTER_DAYS, c.filter_warn_days)) stored++;
    if (readBool(prefs, KEY_NTM_PERM, c.ntm_permanent)) stored++;
    if (readUShort(prefs, KEY_NTM_WAKE, c.ntm_wake_s)) stored++;
    if (readBool(prefs, KEY_DIM_ON, c.dim_on)) stored++;
    if (readString(prefs, KEY_DEV_NAME, c.dev_name, sizeof(c.dev_name))) stored++;
    if (readBool(prefs, KEY_BRIDGE_OFF, c.bridge_off)) stored++;
    prefs.end();
  } else {
    Serial.println("[CFG] Could not open NVS - using the build's settings");
  }

  configSanitize(c, has_display);
  g_config = c;
  g_bridge_off = c.bridge_off;
  logReplaced("MQTT_HOST", host_stored, built.mqtt_host, c.mqtt_host);
  logReplaced("MQTT_PREFIX", prefix_stored, built.mqtt_prefix, c.mqtt_prefix);
  logReplaced("TIMEZONE", tz_stored, built.tz, c.tz);

  // One summary; passwords only as set / not set
  const char* defaults_from = BUILD_HAS_SECRETS_H ? "secrets.h" : "built-in defaults";
  Serial.printf("[CFG] %s, Wi-Fi %s \"%s\" (password %s), MQTT %s %s:%u (user %s, password %s), "
                "prefix %s, from %s + %d saved values%s\n",
                c.client_mode ? "remote client" : c.bridge_off ? "bridge (disabled)" : "bridge",
                c.wifi_on ? "on" : "off", c.wifi_ssid, c.wifi_pass[0] ? "set" : "not set",
                c.mqtt_on ? "on" : "off", c.mqtt_host[0] ? c.mqtt_host : "(none)",
                (unsigned)c.mqtt_port, c.mqtt_user[0] ? "set" : "not set",
                c.mqtt_pass[0] ? "set" : "not set", c.mqtt_prefix,
                defaults_from, stored, c.configured ? "" : ", not configured");
}

// Writes the bool / number / string only when it differs from what
// configLoad() would read back, or a write is forced (missing key)
static bool saveBool(Preferences& prefs, const char* key, bool value, bool current) {
  if (prefs.isKey(key) && value == current) return true;
  return prefs.putBool(key, value) == 1;
}

static bool saveUShort(Preferences& prefs, const char* key, uint16_t value, uint16_t current) {
  if (prefs.isKey(key) && value == current) return true;
  return prefs.putUShort(key, value) == 2;
}

static bool saveString(Preferences& prefs, const char* key, const char* value, const char* current) {
  if (prefs.isKey(key) && strcmp(value, current) == 0) return true;
  return prefs.putString(key, value) == strlen(value);
}

bool configSave(const DeviceConfig& cfg) {
  DeviceConfig c = cfg;
  configSanitize(c, g_has_display);
  c.configured = true;

  Preferences prefs;
  if (!prefs.begin(PREFS_NAMESPACE, false)) {
    Serial.println("[CFG] Could not open NVS - settings not saved");
    return false;
  }

  // Every key is written once (missing key), then only on change. A value
  // equal to the build default is stored too: the portal's choice must not
  // change when a later firmware has other defaults.
  const DeviceConfig& o = g_config;
  bool ok = true;
  ok &= saveBool(prefs, KEY_WIFI_ON, c.wifi_on, o.wifi_on);
  ok &= saveString(prefs, KEY_WIFI_SSID, c.wifi_ssid, o.wifi_ssid);
  ok &= saveString(prefs, KEY_WIFI_PASS, c.wifi_pass, o.wifi_pass);
  if (!prefs.isKey(KEY_MODE) || c.client_mode != o.client_mode) {
    ok &= prefs.putUChar(KEY_MODE, c.client_mode ? 1 : 0) == 1;
  }
  ok &= saveBool(prefs, KEY_MQTT_ON, c.mqtt_on, o.mqtt_on);
  ok &= saveString(prefs, KEY_MQTT_HOST, c.mqtt_host, o.mqtt_host);
  ok &= saveUShort(prefs, KEY_MQTT_PORT, c.mqtt_port, o.mqtt_port);
  ok &= saveString(prefs, KEY_MQTT_USER, c.mqtt_user, o.mqtt_user);
  ok &= saveString(prefs, KEY_MQTT_PASS, c.mqtt_pass, o.mqtt_pass);
  ok &= saveString(prefs, KEY_MQTT_PREFIX, c.mqtt_prefix, o.mqtt_prefix);
  ok &= saveString(prefs, KEY_TZ, c.tz, o.tz);
  ok &= saveUShort(prefs, KEY_FILTER_DAYS, c.filter_warn_days, o.filter_warn_days);
  ok &= saveBool(prefs, KEY_NTM_PERM, c.ntm_permanent, o.ntm_permanent);
  ok &= saveUShort(prefs, KEY_NTM_WAKE, c.ntm_wake_s, o.ntm_wake_s);
  ok &= saveBool(prefs, KEY_DIM_ON, c.dim_on, o.dim_on);
  ok &= saveString(prefs, KEY_DEV_NAME, c.dev_name, o.dev_name);
  ok &= saveBool(prefs, KEY_BRIDGE_OFF, c.bridge_off, o.bridge_off);
  // Last: a save cut short by a failed write leaves the device unconfigured
  if (ok && !g_cfg_ok_stored) {
    ok = prefs.putBool(KEY_CFG_OK, true) == 1;
    if (ok) g_cfg_ok_stored = true;
  }
  prefs.end();

  g_config = c;
  Serial.printf("[CFG] Settings %s\n", ok ? "saved" : "NOT saved (NVS write failed)");
  return ok;
}

bool configSaveBridgeOff(bool off) {
  Preferences prefs;
  if (!prefs.begin(PREFS_NAMESPACE, false)) {
    Serial.println("[CFG] Could not open NVS - bridge switch not saved");
    return false;
  }
  bool ok = prefs.putBool(KEY_BRIDGE_OFF, off) == 1;
  prefs.end();
  if (ok) g_config.bridge_off = off;
  Serial.printf("[CFG] Bridge switch %s\n", ok ? "saved" : "NOT saved (NVS write failed)");
  return ok;
}

void configErase() {
  Preferences prefs;
  if (!prefs.begin(PREFS_NAMESPACE, false)) {
    Serial.println("[CFG] Could not open NVS - settings not erased");
    return;
  }
  for (size_t i = 0; i < sizeof(ALL_KEYS) / sizeof(ALL_KEYS[0]); i++) {
    if (prefs.isKey(ALL_KEYS[i])) prefs.remove(ALL_KEYS[i]);
  }
  prefs.end();
  g_cfg_ok_stored = false;
  Serial.println("[CFG] Saved settings erased (back to the build's settings after a restart)");
}

// Keys of the namespace that config_store does not own, removed by
// configEraseAll() only:
//   "brightness"                         ScreenManager (screen_manager.cpp)
//   "ntm_on", "ntm_start_m", "ntm_end_m" ScreenManager, night mode
//   "ntm_start", "ntm_end"               early 1.8.0 builds (hours), no longer read
//   "lang"                               main.cpp, screen language
static const char* const SCREEN_KEYS[] = {
  "brightness", "ntm_on", "ntm_start_m", "ntm_end_m", "ntm_start", "ntm_end", "lang",
};

void configEraseAll() {
  configErase();
  Preferences prefs;
  if (!prefs.begin(PREFS_NAMESPACE, false)) {
    Serial.println("[CFG] Could not open NVS - screen settings not erased");
    return;
  }
  for (size_t i = 0; i < sizeof(SCREEN_KEYS) / sizeof(SCREEN_KEYS[0]); i++) {
    if (prefs.isKey(SCREEN_KEYS[i])) prefs.remove(SCREEN_KEYS[i]);
  }
  prefs.end();
  Serial.println("[CFG] Screen settings erased (brightness, language, night mode)");
}

bool apPassLoad(char* buf, size_t size) {
  if (!buf || size == 0) return false;
  buf[0] = '\0';
  Preferences prefs;
  if (!prefs.begin(PREFS_NAMESPACE, true)) return false;
  bool ok = prefs.isKey(KEY_AP_PASS) && prefs.getString(KEY_AP_PASS, buf, size) > 0;
  prefs.end();
  if (!ok) buf[0] = '\0';
  return ok;
}

bool apPassSave(const char* pass) {
  Preferences prefs;
  if (!pass || !prefs.begin(PREFS_NAMESPACE, false)) return false;
  bool ok = prefs.putString(KEY_AP_PASS, pass) == strlen(pass);
  prefs.end();
  return ok;
}

} // namespace comfoair
