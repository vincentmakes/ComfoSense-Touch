#ifndef PORTAL_LOGIC_H
#define PORTAL_LOGIC_H

// Setup portal: everything that can be wrong without hardware. Plain C++11,
// header-only, no Arduino: host-tested in test/host/portal_logic_test.cpp.
// portal.cpp feeds it the request (headers, form fields) and sends what it
// returns.
//
//   JsonWriter          every JSON answer (escaping, invalid UTF-8 -> U+FFFD)
//   portalHostAllowed() Host header check (DNS rebinding)
//   portalPostAllowed() X-Requested-With check (cross-site POST)
//   ScanList            Wi-Fi scan result: no duplicates, strongest first
//   applyForm()         POST /api/save -> new settings, wrong fields, restart / join
//   bridgeSwitch()      POST /api/bridge -> bridge box enabled / disabled
//   owedRestartDue()    a restart put off for a join test: when it runs
//   portalRedirect()    a GET under a name that is not the device's: where to

#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include "../config/device_config.h"
#include "../screen/night_window.h"
#include "../screen/brightness_limits.h"

namespace comfoair {
namespace portal {

// ---------------------------------------------------------------------------
// JSON
// ---------------------------------------------------------------------------

// Length of the valid UTF-8 sequence at s (1-4), 0 when the bytes there are
// not one (device_config.h). s[0] must not be 0.
inline size_t utf8SequenceLength(const unsigned char* s) { return configUtf8Length(s); }

// Appends JSON to a fixed buffer. Commas are placed by the writer. When the
// buffer is too small nothing more is written and ok() is false (the answer
// is then not sent: portal.cpp answers 500).
class JsonWriter {
 public:
  JsonWriter(char* buf, size_t cap) : buf_(buf), cap_(cap), len_(0), ok_(cap > 0),
                                      depth_(0), after_key_(false) {
    if (cap_ > 0) buf_[0] = '\0';
    first_[0] = true;
  }

  JsonWriter& beginObject() { open('{'); return *this; }
  JsonWriter& endObject() { close('}'); return *this; }
  JsonWriter& beginArray() { open('['); return *this; }
  JsonWriter& endArray() { close(']'); return *this; }

  JsonWriter& key(const char* k) {
    comma();
    quoted(k);
    put(':');
    after_key_ = true;
    return *this;
  }

  JsonWriter& str(const char* s) { comma(); quoted(s ? s : ""); return *this; }
  JsonWriter& num(long v) {
    comma();
    char t[24];
    snprintf(t, sizeof(t), "%ld", v);
    raw(t);
    return *this;
  }
  JsonWriter& boolean(bool v) { comma(); raw(v ? "true" : "false"); return *this; }

  // key + value
  JsonWriter& field(const char* k, const char* v) { return key(k).str(v); }
  JsonWriter& field(const char* k, long v) { return key(k).num(v); }
  JsonWriter& field(const char* k, int v) { return key(k).num(v); }
  JsonWriter& field(const char* k, unsigned v) { return key(k).num((long)v); }
  JsonWriter& flag(const char* k, bool v) { return key(k).boolean(v); }

  bool ok() const { return ok_ && depth_ == 0; }
  const char* c_str() const { return buf_; }
  size_t length() const { return len_; }

 private:
  static const int MAX_DEPTH = 8;
  char* buf_;
  size_t cap_;
  size_t len_;
  bool ok_;
  int depth_;
  bool first_[MAX_DEPTH + 1];
  bool after_key_;

  void put(char c) {
    if (!ok_) return;
    if (len_ + 1 >= cap_) { ok_ = false; return; }
    buf_[len_++] = c;
    buf_[len_] = '\0';
  }
  void raw(const char* s) { for (; *s; s++) put(*s); }

  // Before a value or a key: a comma unless it is the first in its
  // container or the value of a key
  void comma() {
    if (after_key_) { after_key_ = false; return; }
    if (!first_[depth_]) put(',');
    first_[depth_] = false;
  }
  void open(char c) {
    comma();
    put(c);
    if (depth_ >= MAX_DEPTH) { ok_ = false; return; }
    depth_++;
    first_[depth_] = true;
  }
  void close(char c) {
    if (depth_ == 0) { ok_ = false; return; }
    depth_--;
    put(c);
  }

  void quoted(const char* s) {
    static const char HEX_DIGITS[] = "0123456789abcdef";
    put('"');
    const unsigned char* p = (const unsigned char*)s;
    while (*p) {
      unsigned char c = *p;
      if (c == '"') { raw("\\\""); p++; }
      else if (c == '\\') { raw("\\\\"); p++; }
      else if (c < 0x20) {
        switch (c) {
          case '\n': raw("\\n"); break;
          case '\r': raw("\\r"); break;
          case '\t': raw("\\t"); break;
          case '\b': raw("\\b"); break;
          case '\f': raw("\\f"); break;
          default: raw("\\u00"); put(HEX_DIGITS[c >> 4]); put(HEX_DIGITS[c & 0x0F]); break;
        }
        p++;
      } else if (c < 0x80) {
        put((char)c);
        p++;
      } else {
        size_t n = utf8SequenceLength(p);
        if (n == 0) {
          raw("\\ufffd");   // one replacement per byte that is not UTF-8
          p++;
        } else {
          for (size_t i = 0; i < n; i++) put((char)p[i]);
          p += n;
        }
      }
    }
    put('"');
  }
};

// ---------------------------------------------------------------------------
// Who may call (the device has no login)
// ---------------------------------------------------------------------------

// The mDNS name of every device before 2.1.0; since then the bridge still
// answers it (OTA::setup()), every device accepts it
static const char PORTAL_MDNS_HOST[] = "comfoesp32.local";

inline char asciiLower(char c) { return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c; }

// host (len bytes) equals name, letters in any case, optionally followed by ":80"
inline bool hostIs(const char* host, size_t len, const char* name) {
  if (!name || !name[0]) return false;
  size_t n = strlen(name);
  if (len == n + 3 && memcmp(host + n, ":80", 3) == 0) len = n;
  if (len != n) return false;
  for (size_t i = 0; i < n; i++) {
    if (asciiLower(host[i]) != asciiLower(name[i])) return false;
  }
  return true;
}

// The Host header names the device: its station address, its access point
// address (each "" while not up), its own mDNS name (own_host, e.g.
// "comfosense-bridge.local"; NULL or "" = none) or the old name
// comfoesp32.local, with or without ":80", letters in any case. Anything
// else (another name that resolves to the device: DNS rebinding, a name the
// captive DNS answered, another device's comfosense-....local) is refused.
// Spaces around the value are ignored (the core does not trim it for a GET).
inline bool portalHostAllowed(const char* host, const char* sta_ip, const char* ap_ip,
                              const char* own_host = NULL) {
  if (!host) return false;
  while (*host == ' ' || *host == '\t') host++;
  size_t len = strlen(host);
  while (len > 0 && (host[len - 1] == ' ' || host[len - 1] == '\t')) len--;
  if (len == 0) return false;
  return hostIs(host, len, sta_ip) || hostIs(host, len, ap_ip) || hostIs(host, len, own_host) ||
         hostIs(host, len, PORTAL_MDNS_HOST);
}

// A POST must carry "X-Requested-With: ComfoSense": a page of another
// website cannot send that header without a CORS preflight, which the
// device never answers
inline bool portalPostAllowed(const char* requested_with) {
  if (!requested_with) return false;
  while (*requested_with == ' ' || *requested_with == '\t') requested_with++;
  size_t len = strlen(requested_with);
  while (len > 0 && (requested_with[len - 1] == ' ' || requested_with[len - 1] == '\t')) len--;
  return len == 10 && memcmp(requested_with, "ComfoSense", 10) == 0;
}

// ---------------------------------------------------------------------------
// Wi-Fi scan list
// ---------------------------------------------------------------------------

struct ScanNet {
  char ssid[33];
  int8_t rssi;
  bool locked;     // needs a password
};

// Fixed list: hidden names dropped, one entry per name (the strongest),
// strongest first, at most MAX entries (the weakest fall off)
class ScanList {
 public:
  static const int MAX = 20;
  ScanList() : count_(0) {}
  void clear() { count_ = 0; }
  int count() const { return count_; }
  const ScanNet& at(int i) const { return nets_[i]; }

  void add(const char* ssid, int rssi, bool locked) {
    if (!ssid || !ssid[0]) return;
    size_t len = strlen(ssid);
    if (len > 32) return;
    if (rssi < -128) rssi = -128;
    if (rssi > 127) rssi = 127;
    for (int i = 0; i < count_; i++) {
      if (strcmp(nets_[i].ssid, ssid) == 0) {
        if (rssi <= nets_[i].rssi) return;
        remove(i);   // stronger one of the same name: placed again below
        break;
      }
    }
    int pos = count_;
    while (pos > 0 && nets_[pos - 1].rssi < rssi) pos--;
    if (pos >= MAX) return;
    int last = count_ < MAX ? count_ : MAX - 1;
    for (int i = last; i > pos; i--) nets_[i] = nets_[i - 1];
    memcpy(nets_[pos].ssid, ssid, len + 1);
    nets_[pos].rssi = (int8_t)rssi;
    nets_[pos].locked = locked;
    if (count_ < MAX) count_++;
  }

 private:
  ScanNet nets_[MAX];
  int count_;
  void remove(int i) {
    for (int j = i; j < count_ - 1; j++) nets_[j] = nets_[j + 1];
    count_--;
  }
};

// ---------------------------------------------------------------------------
// POST /api/save
// ---------------------------------------------------------------------------

// The fields of the request (name -> value); missing = NULL. Pointers into
// the caller's storage. First of a repeated name wins.
class FormFields {
 public:
  static const int MAX = 32;
  FormFields() : count_(0) {}
  bool add(const char* name, const char* value) {
    if (count_ >= MAX || !name || !value) return false;
    names_[count_] = name;
    values_[count_] = value;
    count_++;
    return true;
  }
  const char* get(const char* name) const {
    for (int i = 0; i < count_; i++) {
      if (strcmp(names_[i], name) == 0) return values_[i];
    }
    return NULL;
  }
 private:
  const char* names_[MAX];
  const char* values_[MAX];
  int count_;
};

// Screen settings that are not in DeviceConfig (owners: ScreenManager for
// brightness and night mode, main.cpp for the language)
struct ScreenSettings {
  char lang[3];          // en de fr it nl es
  uint8_t brightness;
  bool night_on;
  uint16_t night_start;  // minutes of the day
  uint16_t night_end;
};

static const char* const PORTAL_LANGS[] = { "en", "de", "fr", "it", "nl", "es" };

inline bool validLang(const char* s) {
  if (!s) return false;
  for (size_t i = 0; i < sizeof(PORTAL_LANGS) / sizeof(PORTAL_LANGS[0]); i++) {
    if (strcmp(s, PORTAL_LANGS[i]) == 0) return true;
  }
  return false;
}

// A whole number written with digits only (no sign, no space), lo-hi
inline bool parseWhole(const char* s, long lo, long hi, long& out) {
  if (!s || !*s) return false;
  long v = 0;
  for (size_t i = 0; s[i]; i++) {
    if (s[i] < '0' || s[i] > '9' || i >= 7) return false;
    v = v * 10 + (s[i] - '0');
  }
  if (v < lo || v > hi) return false;
  out = v;
  return true;
}

// Field names in the order the page sends them (also the order of errors)
static const char* const FORM_FIELDS[] = {
  "wifi_on", "ssid", "wifi_pass", "mode", "mqtt_on", "mqtt_host", "mqtt_port",
  "mqtt_user", "mqtt_pass", "mqtt_prefix", "tz", "lang", "dim_on", "brightness",
  "night_on", "night_start", "night_end", "night_always", "wake_s", "filter_days", "name",
};
static const int FORM_FIELD_COUNT = (int)(sizeof(FORM_FIELDS) / sizeof(FORM_FIELDS[0]));

static const size_t MQTT_TEXT_MAX = 63;   // user and password, bytes

struct FormResult {
  bool ok;                 // no error: save cfg / screen
  DeviceConfig cfg;
  ScreenSettings screen;
  const char* errors[FORM_FIELD_COUNT];   // field names, no repeats
  int error_count;
  bool restart;            // configNeedsRestart(old, cfg)
  bool join;               // the station tries the Wi-Fi (also when a restart is needed)
  bool wifi_pass_sent;     // a non-empty Wi-Fi password was sent
  // The answer: a join test comes first, a restart that is needed (now or
  // owed by an earlier save) is then put off until after it
  bool answer_join;        // = join
  bool answer_restart;     // restart now: (restart || restart_owed) && !join
  bool owe_restart;        // restart after the join test: (restart || restart_owed) && join

  void error(const char* field) {
    for (int i = 0; i < error_count; i++) {
      if (strcmp(errors[i], field) == 0) return;
    }
    if (error_count < FORM_FIELD_COUNT) errors[error_count++] = field;
  }
  bool hasError(const char* field) const {
    for (int i = 0; i < error_count; i++) {
      if (strcmp(errors[i], field) == 0) return true;
    }
    return false;
  }
};

namespace detail {

// A 0 / 1 switch; missing keeps `current`; anything else is an error
inline void readBool(const FormFields& f, const char* name, bool& value, FormResult& r) {
  const char* v = f.get(name);
  if (!v) return;
  if (strcmp(v, "1") == 0) value = true;
  else if (strcmp(v, "0") == 0) value = false;
  else r.error(name);
}

// A text field of a group: checked (error) while the group is on; while it
// is off the value is stored if it is valid, else the old one kept
template <size_t N>
inline void readText(const FormFields& f, const char* name, char (&field)[N], bool checked,
                     bool (*valid)(const char*), FormResult& r) {
  const char* v = f.get(name);
  if (v && valid(v) && strlen(v) < N) {
    configCopy(field, N, v);
  } else if (v && checked) {
    r.error(name);
  }
}

// Same for a whole number lo-hi
inline void readWhole(const FormFields& f, const char* name, long lo, long hi, long& value,
                      bool checked, FormResult& r) {
  const char* v = f.get(name);
  if (!v) return;
  long n;
  if (parseWhole(v, lo, hi, n)) value = n;
  else if (checked) r.error(name);
}

inline bool mqttText(const char* s) { return s && strlen(s) <= MQTT_TEXT_MAX; }
inline bool wifiPassNonEmpty(const char* s) { return s && s[0] && validWifiPass(s); }

}  // namespace detail

// The new settings from a POST /api/save. A missing field keeps the old
// value (an older or foreign client must not wipe settings). Any error:
// ok false, nothing is to be saved. Rules: see CLAUDE.md "Setup portal".
// restart_owed: an earlier save needed a restart that waits for its join
// test (a second save after a failed test may change nothing that needs one).
inline FormResult applyForm(const FormFields& f, const DeviceConfig& old_cfg,
                            const ScreenSettings& old_screen, bool has_display,
                            bool sta_connected, bool restart_owed) {
  using namespace detail;
  FormResult r;
  memset(&r, 0, sizeof(r));
  r.cfg = old_cfg;
  r.screen = old_screen;
  DeviceConfig& c = r.cfg;

  // Mode (screen board only; a bridge box is always a bridge)
  const char* mode = f.get("mode");
  if (mode) {
    if (strcmp(mode, "bridge") == 0) c.client_mode = false;
    else if (strcmp(mode, "client") == 0 && has_display) c.client_mode = true;
    else r.error("mode");
  }
  if (!has_display) c.client_mode = false;

  // Wi-Fi switch: always on without a display and in client mode
  if (has_display) readBool(f, "wifi_on", c.wifi_on, r);
  if (!has_display || c.client_mode) c.wifi_on = true;

  // Wi-Fi name: needed while Wi-Fi is on; with Wi-Fi off stored if valid
  const char* ssid = f.get("ssid");
  if (ssid && validSsid(ssid)) {
    configCopy(c.wifi_ssid, sizeof(c.wifi_ssid), ssid);
  } else if (c.wifi_on && (ssid || !validSsid(c.wifi_ssid))) {
    r.error("ssid");
  }

  // Wi-Fi password: empty + same name = keep, empty + other name = open
  // network; a wrong one is an error while Wi-Fi is on (with Wi-Fi off it
  // is dropped like a wrong name)
  const char* pass = f.get("wifi_pass");
  bool same_ssid = strcmp(c.wifi_ssid, old_cfg.wifi_ssid) == 0;
  if (pass && pass[0]) {
    if (wifiPassNonEmpty(pass)) {
      configCopy(c.wifi_pass, sizeof(c.wifi_pass), pass);
      r.wifi_pass_sent = true;
    } else if (c.wifi_on) {
      r.error("wifi_pass");
    } else if (!same_ssid) {
      c.wifi_pass[0] = '\0';
    }
  } else if (pass && !same_ssid) {
    c.wifi_pass[0] = '\0';
  }

  // MQTT: always on in client mode; its fields are checked only while on
  readBool(f, "mqtt_on", c.mqtt_on, r);
  if (c.client_mode) c.mqtt_on = true;
  bool mq = c.mqtt_on;
  readText(f, "mqtt_host", c.mqtt_host, mq, validHost, r);
  if (mq && !r.hasError("mqtt_host") && !validHost(c.mqtt_host)) r.error("mqtt_host");
  long port = c.mqtt_port;
  readWhole(f, "mqtt_port", 1, 65535, port, mq, r);
  c.mqtt_port = (uint16_t)port;
  readText(f, "mqtt_user", c.mqtt_user, mq, mqttText, r);
  const char* mpass = f.get("mqtt_pass");
  if (!c.mqtt_user[0]) {
    c.mqtt_pass[0] = '\0';            // no user = no login
  } else if (mpass && mpass[0]) {
    if (mqttText(mpass)) configCopy(c.mqtt_pass, sizeof(c.mqtt_pass), mpass);
    else if (mq) r.error("mqtt_pass");
  }                                   // empty: the stored one stays
  readText(f, "mqtt_prefix", c.mqtt_prefix, mq, validPrefix, r);

  // Time zone
  const char* tz = f.get("tz");
  if (tz) {
    if (validTz(tz)) configCopy(c.tz, sizeof(c.tz), tz);
    else r.error("tz");
  }

  // Screen (ignored without a display)
  if (has_display) {
    ScreenSettings& s = r.screen;
    const char* lang = f.get("lang");
    if (lang) {
      if (validLang(lang)) configCopy(s.lang, sizeof(s.lang), lang);
      else r.error("lang");
    }
    readBool(f, "dim_on", c.dim_on, r);
    long bright = s.brightness;
    readWhole(f, "brightness", BRIGHTNESS_MIN_PERCENT, 100, bright, c.dim_on, r);
    s.brightness = (uint8_t)bright;

    readBool(f, "night_on", s.night_on, r);
    readBool(f, "night_always", c.ntm_permanent, r);
    bool night = s.night_on;
    // Times: 0-1439, multiples of 30; start == end only allowed when the
    // times do not apply (night mode off, or always), and then not stored
    long start = s.night_start, end = s.night_end;
    bool start_ok = true, end_ok = true;
    const char* vs = f.get("night_start");
    const char* ve = f.get("night_end");
    if (vs && !(parseWhole(vs, 0, NIGHT_MINUTES_PER_DAY - 1, start) && start % NIGHT_STEP_MINUTES == 0)) {
      start_ok = false;
      start = s.night_start;
      if (night) r.error("night_start");
    }
    if (ve && !(parseWhole(ve, 0, NIGHT_MINUTES_PER_DAY - 1, end) && end % NIGHT_STEP_MINUTES == 0)) {
      end_ok = false;
      end = s.night_end;
      if (night) r.error("night_end");
    }
    if (start_ok && end_ok && (vs || ve)) {
      if (night_window_valid((int)start, (int)end)) {
        s.night_start = (uint16_t)start;
        s.night_end = (uint16_t)end;
      } else if (night && !c.ntm_permanent) {
        r.error("night_start");
        r.error("night_end");
      }
    }
    long wake = c.ntm_wake_s;
    readWhole(f, "wake_s", CONFIG_WAKE_MIN_S, CONFIG_WAKE_MAX_S, wake, night, r);
    c.ntm_wake_s = (uint16_t)wake;
    long days = c.filter_warn_days;
    readWhole(f, "filter_days", 0, CONFIG_FILTER_DAYS_MAX, days, true, r);
    c.filter_warn_days = (uint16_t)days;
  }

  // Name of the device: spaces at both ends removed; too long (bytes),
  // control characters or bytes that are not UTF-8 = error
  const char* name = f.get("name");
  if (name) {
    while (*name == ' ') name++;
    size_t len = strlen(name);
    while (len > 0 && name[len - 1] == ' ') len--;
    char trimmed[CONFIG_NAME_MAX + 1];
    if (len <= CONFIG_NAME_MAX) {
      memcpy(trimmed, name, len);
      trimmed[len] = '\0';
    }
    if (len <= CONFIG_NAME_MAX && validDeviceName(trimmed)) configCopy(c.dev_name, sizeof(c.dev_name), trimmed);
    else r.error("name");
  }

  // Errors in page order
  if (r.error_count > 1) {
    const char* sorted[FORM_FIELD_COUNT];
    int n = 0;
    for (int i = 0; i < FORM_FIELD_COUNT; i++) {
      if (r.hasError(FORM_FIELDS[i])) sorted[n++] = FORM_FIELDS[i];
    }
    for (int i = 0; i < n; i++) r.errors[i] = sorted[i];
    r.error_count = n;
  }

  r.ok = r.error_count == 0;
  if (!r.ok) {
    r.cfg = old_cfg;
    r.screen = old_screen;
    return r;
  }
  configSanitize(c, has_display);
  r.restart = configNeedsRestart(old_cfg, c);
  r.join = c.wifi_on && c.wifi_ssid[0] != '\0' &&
           (strcmp(c.wifi_ssid, old_cfg.wifi_ssid) != 0 || r.wifi_pass_sent || !sta_connected);
  bool restart_needed = r.restart || restart_owed;
  r.answer_join = r.join;
  r.answer_restart = restart_needed && !r.join;
  r.owe_restart = restart_needed && r.join;
  return r;
}

// ---------------------------------------------------------------------------
// Bridge box enabled / disabled (POST /api/bridge)
// ---------------------------------------------------------------------------

// on_value: the form field "on", "1" = bridge enabled, "0" = disabled (no
// CAN, no MQTT, see DeviceConfig::bridge_off), NULL = not sent. True: out is
// cfg with the new switch, to be saved. False (out untouched, nothing to
// save): any other value, a device with a display, a remote client, or a
// box that was never set up (saving would mark it as configured).
// The switch is no field of POST /api/save: applyForm() keeps the old value.
inline bool bridgeSwitch(bool has_display, const DeviceConfig& cfg, const char* on_value,
                         DeviceConfig& out) {
  if (has_display || cfg.client_mode || !cfg.configured || !on_value) return false;
  bool on = strcmp(on_value, "1") == 0;
  if (!on && strcmp(on_value, "0") != 0) return false;
  out = cfg;
  out.bridge_off = !on;
  return true;
}

// ---------------------------------------------------------------------------
// Owed restart (a save that needs a restart and a join test: test first)
// ---------------------------------------------------------------------------

enum JoinPhase { JOIN_PHASE_IDLE, JOIN_PHASE_TRYING, JOIN_PHASE_OK, JOIN_PHASE_FAILED };

// Time the page gets after a join OK to ask /api/join (once a second) and
// show the address before the device restarts
static const uint32_t OWED_RESTART_AFTER_OK_MS = 5000;

// Whether the owed restart runs now. ms_since_ok: since the first moment
// the join test was seen OK (only read in JOIN_PHASE_OK).
//   OK                      -> 5 s after OK was first seen
//   trying                  -> wait
//   failed / idle, AP open  -> wait for a corrected save (failed); idle
//                              with the AP open waits too
//   failed / idle, AP shut  -> now: nothing can reach the device to correct
//                              it, the saved settings must apply
inline bool owedRestartDue(JoinPhase phase, uint32_t ms_since_ok, bool portal_open) {
  switch (phase) {
    case JOIN_PHASE_OK: return ms_since_ok >= OWED_RESTART_AFTER_OK_MS;
    case JOIN_PHASE_TRYING: return false;
    default: return !portal_open;
  }
}

// ---------------------------------------------------------------------------
// GET under a name that is not the device's (portalHostAllowed() false)
// ---------------------------------------------------------------------------

// Path to redirect to on the device's own address, or NULL (serve / 404).
//   /setup, /      -> the same page on the device's address (a router name
//                     such as comfoair-bridge.fritz.box would load a page
//                     whose /api calls get 403); "/" goes to /setup while
//                     the access point is open (captive probes)
//   anything else  -> /setup while the access point is open (phones'
//                     captive portal probes), else none (404)
//   /app           -> /app on the device's address, access point open or not
//                     (as /setup: a page asked for by name, never a captive
//                     probe); only where the page exists (has_app, bridge),
//                     else it is "anything else"
// Allowed name: only "/" reached on the access point's own address while it
// is open, without the query argument "log", -> /setup (the NETWORK screen
// shows that address; "/?log=1" is the web log page). On the home network
// "/" stays the web log page.
//   on_ap      the connection's local address is the access point's address
//   wants_log  the request has the query argument "log"
//   has_app    this device serves the web app (a bridge that is not disabled)
inline const char* portalRedirect(const char* path, bool host_allowed, bool portal_open,
                                  bool on_ap = false, bool wants_log = false,
                                  bool has_app = false) {
  if (!path) return NULL;
  if (host_allowed)
    return (on_ap && portal_open && !wants_log && strcmp(path, "/") == 0) ? "/setup" : NULL;
  if (strcmp(path, "/setup") == 0) return "/setup";
  if (has_app && strcmp(path, "/app") == 0) return "/app";
  if (strcmp(path, "/") == 0) return portal_open ? "/setup" : "/";
  return portal_open ? "/setup" : NULL;
}

}  // namespace portal
}  // namespace comfoair

#endif
