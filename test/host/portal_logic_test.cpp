// Host-side test for the setup portal's logic (src/portal/portal_logic.h):
// JSON writer and escaping, Host / X-Requested-With checks, scan list, and
// the rules of POST /api/save (applyForm()).
//
// Build and run from the repository root (no PlatformIO needed):
//   g++ -std=c++11 -Wall -Wextra -o /tmp/portal_logic_test test/host/portal_logic_test.cpp && /tmp/portal_logic_test

#include <cstdio>
#include <cstring>
#include <string>
#include "../../src/portal/portal_logic.h"

using namespace comfoair;
using namespace comfoair::portal;

static int failures = 0;
static int checks = 0;

#define CHECK(cond) do { \
    checks++; \
    if (!(cond)) { failures++; printf("  FAIL line %d: %s\n", __LINE__, #cond); } \
  } while (0)

#define TEST(name) printf("%s\n", name)

// ---------------------------------------------------------------------------
// A small JSON syntax checker (RFC 8259): the answer must parse, strings
// must be valid UTF-8 with valid escapes
// ---------------------------------------------------------------------------
struct JsonCheck {
  const unsigned char* p;
  bool ws() { while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++; return true; }
  bool lit(const char* s) { size_t n = strlen(s); if (memcmp(p, s, n) != 0) return false; p += n; return true; }
  bool hex4() {
    for (int i = 0; i < 4; i++) {
      unsigned char c = p[i];
      if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) return false;
    }
    p += 4;
    return true;
  }
  bool str() {
    if (*p != '"') return false;
    p++;
    for (;;) {
      unsigned char c = *p;
      if (c == 0 || c < 0x20) return false;
      if (c == '"') { p++; return true; }
      if (c == '\\') {
        p++;
        if (*p == 'u') { p++; if (!hex4()) return false; continue; }
        if (!strchr("\"\\/bfnrt", *p) || *p == 0) return false;
        p++;
        continue;
      }
      if (c < 0x80) { p++; continue; }
      size_t n = utf8SequenceLength(p);
      if (n == 0) return false;
      p += n;
    }
  }
  bool number() {
    const unsigned char* s = p;
    if (*p == '-') p++;
    if (*p == '0') p++;
    else if (*p >= '1' && *p <= '9') { while (*p >= '0' && *p <= '9') p++; }
    else return false;
    if (*p == '.') { p++; if (!(*p >= '0' && *p <= '9')) return false; while (*p >= '0' && *p <= '9') p++; }
    return p > s;
  }
  bool value(int depth) {
    if (depth > 32) return false;
    ws();
    if (*p == '{') {
      p++; ws();
      if (*p == '}') { p++; return true; }
      for (;;) {
        ws();
        if (!str()) return false;
        ws();
        if (*p != ':') return false;
        p++;
        if (!value(depth + 1)) return false;
        ws();
        if (*p == ',') { p++; continue; }
        if (*p == '}') { p++; return true; }
        return false;
      }
    }
    if (*p == '[') {
      p++; ws();
      if (*p == ']') { p++; return true; }
      for (;;) {
        if (!value(depth + 1)) return false;
        ws();
        if (*p == ',') { p++; continue; }
        if (*p == ']') { p++; return true; }
        return false;
      }
    }
    if (*p == '"') return str();
    if (*p == 't') return lit("true");
    if (*p == 'f') return lit("false");
    if (*p == 'n') return lit("null");
    return number();
  }
};

static bool parses(const char* json) {
  JsonCheck j;
  j.p = (const unsigned char*)json;
  if (!j.value(0)) return false;
  j.ws();
  return *j.p == 0;
}

// The text of one string value written by the writer
static std::string jsonOf(const char* s) {
  char buf[512];
  JsonWriter w(buf, sizeof(buf));
  w.str(s);
  return std::string(w.c_str());
}

static void testJsonChecker() {
  TEST("JSON checker itself");
  CHECK(parses("{\"a\":1,\"b\":[true,false,null,\"x\"],\"c\":{}}"));
  CHECK(parses("[]"));
  CHECK(!parses("{\"a\":1,}"));
  CHECK(!parses("{\"a\" 1}"));
  CHECK(!parses("\"\x01\""));
  CHECK(!parses("\"\\x\""));
  CHECK(!parses("\"\xff\""));
  CHECK(!parses("[1] x"));
}

static void testJsonWriter() {
  TEST("JSON writer: commas, nesting, types");
  char buf[256];
  JsonWriter w(buf, sizeof(buf));
  w.beginObject().field("fw", "1.9.0").flag("screen", true).field("rssi", -55)
   .key("c").beginObject().field("port", 1883).flag("on", false).endObject()
   .key("nets").beginArray()
     .beginArray().str("A").num(-50).boolean(true).endArray()
     .beginArray().str("B").num(-60).boolean(false).endArray()
   .endArray()
   .key("empty").beginArray().endArray()
   .endObject();
  CHECK(w.ok());
  CHECK(strcmp(w.c_str(), "{\"fw\":\"1.9.0\",\"screen\":true,\"rssi\":-55,\"c\":{\"port\":1883,\"on\":false},"
                          "\"nets\":[[\"A\",-50,true],[\"B\",-60,false]],\"empty\":[]}") == 0);
  CHECK(parses(w.c_str()));
  CHECK(w.length() == strlen(w.c_str()));

  TEST("JSON writer: too small a buffer = not ok, still terminated");
  char small[10];
  JsonWriter s(small, sizeof(small));
  s.beginObject().field("long_name", "long value").endObject();
  CHECK(!s.ok());
  CHECK(strlen(small) < sizeof(small));

  TEST("JSON writer: unclosed object = not ok");
  JsonWriter u(buf, sizeof(buf));
  u.beginObject().field("a", 1);
  CHECK(!u.ok());
}

static void testEscaping() {
  TEST("Escaping: quotes, backslash, control characters");
  CHECK(jsonOf("My \"Home\"") == "\"My \\\"Home\\\"\"");
  CHECK(jsonOf("a\\b") == "\"a\\\\b\"");
  CHECK(jsonOf("tab\there") == "\"tab\\there\"");
  CHECK(jsonOf("nl\ncr\r") == "\"nl\\ncr\\r\"");
  CHECK(jsonOf("\x01\x1f") == "\"\\u0001\\u001f\"");
  CHECK(jsonOf("\b\f") == "\"\\b\\f\"");
  CHECK(jsonOf("") == "\"\"");
  CHECK(jsonOf("/</script>") == "\"/</script>\"");

  TEST("Escaping: valid UTF-8 kept as it is");
  CHECK(jsonOf("Caf\xc3\xa9") == "\"Caf\xc3\xa9\"");                 // é
  CHECK(jsonOf("\xe2\x82\xac") == "\"\xe2\x82\xac\"");               // €
  CHECK(jsonOf("\xf0\x9f\x93\xb6") == "\"\xf0\x9f\x93\xb6\"");       // 📶

  TEST("Escaping: bytes that are not UTF-8 become \\ufffd, one per byte");
  CHECK(jsonOf("a\xff" "b") == "\"a\\ufffdb\"");
  CHECK(jsonOf("\x80") == "\"\\ufffd\"");                            // stray continuation
  CHECK(jsonOf("\xc3") == "\"\\ufffd\"");                            // cut short at the end
  CHECK(jsonOf("\xc3(") == "\"\\ufffd(\"");                          // cut short
  CHECK(jsonOf("\xc0\xaf") == "\"\\ufffd\\ufffd\"");                 // overlong '/'
  CHECK(jsonOf("\xe0\x80\xaf") == "\"\\ufffd\\ufffd\\ufffd\"");      // overlong, 3 bytes
  CHECK(jsonOf("\xed\xa0\x80") == "\"\\ufffd\\ufffd\\ufffd\"");      // surrogate D800
  CHECK(jsonOf("\xf4\x90\x80\x80") == "\"\\ufffd\\ufffd\\ufffd\\ufffd\"");  // above U+10FFFF
  CHECK(jsonOf("\xe2\x82") == "\"\\ufffd\\ufffd\"");                 // 3-byte cut short

  TEST("Escaping: a nasty Wi-Fi name still parses");
  const char nasty[] = "\"Home\\Net\"\x01\xff\xc3\xa9\x7f\t";
  char buf[512];
  JsonWriter w(buf, sizeof(buf));
  w.beginObject().key("nets").beginArray().beginArray().str(nasty).num(-40).boolean(true)
   .endArray().endArray().endObject();
  CHECK(w.ok());
  CHECK(parses(w.c_str()));

  TEST("Escaping: every single byte value parses");
  for (int b = 1; b < 256; b++) {
    char s[4] = { (char)b, 'x', (char)b, 0 };
    char out[64];
    JsonWriter one(out, sizeof(out));
    one.beginArray().str(s).endArray();
    CHECK(one.ok() && parses(out));
  }
  TEST("Escaping: every two-byte combination parses");
  int bad = 0;
  for (int a = 1; a < 256; a++) {
    for (int b = 1; b < 256; b++) {
      char s[3] = { (char)a, (char)b, 0 };
      char out[64];
      JsonWriter two(out, sizeof(out));
      two.beginArray().str(s).endArray();
      if (!two.ok() || !parses(out)) bad++;
    }
  }
  CHECK(bad == 0);

  TEST("Escaping: worst case 32-byte name fits 6 bytes per byte");
  char worst[33];
  memset(worst, 0x01, 32);
  worst[32] = 0;
  std::string j = jsonOf(worst);
  CHECK(j.size() == 2 + 32 * 6);
}

static void testHost() {
  TEST("Host: allowed forms");
  const char* sta = "192.168.1.42";
  const char* ap = "192.168.4.1";
  CHECK(portalHostAllowed("192.168.1.42", sta, ap));
  CHECK(portalHostAllowed("192.168.1.42:80", sta, ap));
  CHECK(portalHostAllowed("192.168.4.1", sta, ap));
  CHECK(portalHostAllowed("192.168.4.1:80", sta, ap));
  CHECK(portalHostAllowed("comfoesp32.local", sta, ap));
  CHECK(portalHostAllowed("comfoesp32.local:80", sta, ap));
  CHECK(portalHostAllowed("ComfoESP32.LOCAL", sta, ap));
  CHECK(portalHostAllowed(" 192.168.4.1 ", sta, ap));   // GET: the core does not trim

  TEST("Host: refused forms");
  CHECK(!portalHostAllowed(NULL, sta, ap));
  CHECK(!portalHostAllowed("", sta, ap));
  CHECK(!portalHostAllowed("   ", sta, ap));
  CHECK(!portalHostAllowed("evil.example", sta, ap));
  CHECK(!portalHostAllowed("192.168.1.42.evil.example", sta, ap));
  CHECK(!portalHostAllowed("192.168.1.4", sta, ap));
  CHECK(!portalHostAllowed("192.168.1.420", sta, ap));
  CHECK(!portalHostAllowed("192.168.1.42:8080", sta, ap));
  CHECK(!portalHostAllowed("192.168.1.42:", sta, ap));
  CHECK(!portalHostAllowed("192.168.1.42:80:80", sta, ap));
  CHECK(!portalHostAllowed("comfoesp32", sta, ap));
  CHECK(!portalHostAllowed("comfoesp32.local.", sta, ap));
  CHECK(!portalHostAllowed("xcomfoesp32.local", sta, ap));
  CHECK(!portalHostAllowed("connectivitycheck.gstatic.com", sta, ap));
  CHECK(!portalHostAllowed("captive.apple.com", sta, ap));
  CHECK(!portalHostAllowed(":80", sta, ap));

  TEST("Host: an address that is not up is not allowed");
  CHECK(!portalHostAllowed("192.168.4.1", sta, ""));
  CHECK(!portalHostAllowed("192.168.1.42", "", ap));
  CHECK(!portalHostAllowed("", "", ""));
  CHECK(portalHostAllowed("comfoesp32.local", "", ""));

  TEST("Host: the device's own mDNS name (2.1.0), the old name still accepted");
  const char* own = "comfosense-bridge.local";
  CHECK(portalHostAllowed("comfosense-bridge.local", sta, ap, own));
  CHECK(portalHostAllowed("comfosense-bridge.local:80", sta, ap, own));
  CHECK(portalHostAllowed("ComfoSense-Bridge.LOCAL", sta, ap, own));
  CHECK(portalHostAllowed("comfoesp32.local", sta, ap, own));
  CHECK(portalHostAllowed("192.168.1.42", sta, ap, own));
  CHECK(!portalHostAllowed("comfosense-bridge.local:8080", sta, ap, own));
  CHECK(!portalHostAllowed("comfosense-bridge", sta, ap, own));
  CHECK(!portalHostAllowed("comfosense-a1b2.local", sta, ap, own));   // another device's name
  CHECK(!portalHostAllowed("comfosense-bridge.local", sta, ap));      // no own name given
  CHECK(!portalHostAllowed("comfosense-bridge.local", sta, ap, ""));
  const char* client = "comfosense-a1b2.local";
  CHECK(portalHostAllowed("comfosense-a1b2.local", sta, ap, client));
  CHECK(portalHostAllowed("COMFOSENSE-A1B2.local:80", sta, ap, client));
  CHECK(!portalHostAllowed("comfosense-a1b3.local", sta, ap, client));
  CHECK(!portalHostAllowed("comfosense-bridge.local", sta, ap, client));
  CHECK(portalHostAllowed("comfoesp32.local", "", "", client));

  TEST("X-Requested-With");
  CHECK(portalPostAllowed("ComfoSense"));
  CHECK(portalPostAllowed(" ComfoSense "));
  CHECK(!portalPostAllowed(NULL));
  CHECK(!portalPostAllowed(""));
  CHECK(!portalPostAllowed("comfosense"));
  CHECK(!portalPostAllowed("XMLHttpRequest"));
  CHECK(!portalPostAllowed("ComfoSense2"));
  CHECK(!portalPostAllowed("ComfoSens"));
}

static void testScanList() {
  TEST("Scan list: strongest first, duplicates keep the strongest, hidden dropped");
  ScanList l;
  l.add("B", -70, true);
  l.add("A", -50, true);
  l.add("", -30, false);           // hidden
  l.add("B", -60, false);          // stronger B: replaces, moves up
  l.add("A", -80, false);          // weaker A: ignored
  l.add("C", -90, false);
  CHECK(l.count() == 3);
  CHECK(strcmp(l.at(0).ssid, "A") == 0 && l.at(0).rssi == -50 && l.at(0).locked);
  CHECK(strcmp(l.at(1).ssid, "B") == 0 && l.at(1).rssi == -60 && !l.at(1).locked);
  CHECK(strcmp(l.at(2).ssid, "C") == 0);

  TEST("Scan list: at most 20, the weakest fall off");
  ScanList m;
  char name[8];
  for (int i = 0; i < 30; i++) {
    snprintf(name, sizeof(name), "n%d", i);
    m.add(name, -100 + i, true);   // stronger and stronger
  }
  CHECK(m.count() == ScanList::MAX);
  CHECK(strcmp(m.at(0).ssid, "n29") == 0);
  CHECK(strcmp(m.at(19).ssid, "n10") == 0);
  for (int i = 1; i < m.count(); i++) CHECK(m.at(i - 1).rssi >= m.at(i).rssi);
  m.add("weak", -101, true);
  CHECK(m.count() == ScanList::MAX && strcmp(m.at(19).ssid, "n10") == 0);
  m.add("n10", -50, true);          // a duplicate in a full list moves up
  CHECK(m.count() == ScanList::MAX && strcmp(m.at(19).ssid, "n11") == 0);
  CHECK(strcmp(m.at(0).ssid, "n10") == 0 && m.at(0).rssi == -50);
  m.add("toolong-toolong-toolong-toolong-x", -10, true);   // 33 bytes: not a Wi-Fi name
  CHECK(strcmp(m.at(0).ssid, "n10") == 0);
  m.clear();
  CHECK(m.count() == 0);
}

// ---------------------------------------------------------------------------
// applyForm()
// ---------------------------------------------------------------------------

// Configured device on the home network (the mock's "home" scenario)
static DeviceConfig homeCfg() {
  DeviceConfig c;
  memset(&c, 0, sizeof(c));
  c.configured = true;
  c.wifi_on = true;
  configCopy(c.wifi_ssid, sizeof(c.wifi_ssid), "MyHome");
  configCopy(c.wifi_pass, sizeof(c.wifi_pass), "home-secret-1");
  c.client_mode = false;
  c.mqtt_on = true;
  configCopy(c.mqtt_host, sizeof(c.mqtt_host), "192.168.1.10");
  c.mqtt_port = 1883;
  configCopy(c.mqtt_user, sizeof(c.mqtt_user), "ha");
  configCopy(c.mqtt_pass, sizeof(c.mqtt_pass), "mqtt-secret-1");
  configCopy(c.mqtt_prefix, sizeof(c.mqtt_prefix), "comfoair");
  configCopy(c.tz, sizeof(c.tz), "CET-1CEST,M3.5.0,M10.5.0/3");
  c.filter_warn_days = 21;
  c.ntm_permanent = false;
  c.ntm_wake_s = 30;
  c.dim_on = true;
  return c;
}

// First start: nothing set
static DeviceConfig freshCfg() {
  DeviceConfig c = homeCfg();
  c.configured = false;
  c.wifi_ssid[0] = 0;
  c.wifi_pass[0] = 0;
  c.mqtt_host[0] = 0;
  c.mqtt_user[0] = 0;
  c.mqtt_pass[0] = 0;
  return c;
}

static ScreenSettings homeScreen() {
  ScreenSettings s;
  memset(&s, 0, sizeof(s));
  configCopy(s.lang, sizeof(s.lang), "de");
  s.brightness = 60;
  s.night_on = true;
  s.night_start = 1320;
  s.night_end = 360;
  return s;
}

// A form as the page sends it (all fields), built from key=value pairs
struct Form {
  std::string names[FormFields::MAX];
  std::string values[FormFields::MAX];
  int n;
  Form() : n(0) {}
  Form& set(const char* k, const char* v) {
    for (int i = 0; i < n; i++) {
      if (names[i] == k) { values[i] = v; return *this; }
    }
    names[n] = k; values[n] = v; n++;
    return *this;
  }
  Form& drop(const char* k) {
    for (int i = 0; i < n; i++) {
      if (names[i] == k) {
        for (int j = i; j < n - 1; j++) { names[j] = names[j + 1]; values[j] = values[j + 1]; }
        n--;
        return *this;
      }
    }
    return *this;
  }
  FormFields fields() const {
    FormFields f;
    for (int i = 0; i < n; i++) f.add(names[i].c_str(), values[i].c_str());
    return f;
  }
};

// The page's body for the home device, nothing changed
static Form homeForm() {
  Form f;
  f.set("wifi_on", "1").set("ssid", "MyHome").set("wifi_pass", "").set("mode", "bridge")
   .set("mqtt_on", "1").set("mqtt_host", "192.168.1.10").set("mqtt_port", "1883")
   .set("mqtt_user", "ha").set("mqtt_pass", "").set("mqtt_prefix", "comfoair")
   .set("tz", "CET-1CEST,M3.5.0,M10.5.0/3").set("lang", "de").set("dim_on", "1")
   .set("brightness", "60").set("night_on", "1").set("night_start", "1320")
   .set("night_end", "360").set("night_always", "0").set("wake_s", "30").set("filter_days", "21");
  return f;
}

static FormResult run(const Form& f, const DeviceConfig& c, const ScreenSettings& s,
                      bool display = true, bool sta = true, bool owed = false) {
  return applyForm(f.fields(), c, s, display, sta, owed);
}

static bool onlyError(const FormResult& r, const char* field) {
  return !r.ok && r.error_count == 1 && strcmp(r.errors[0], field) == 0;
}

static void testFormUnchanged() {
  TEST("Save: nothing changed = ok, no restart, no join (connected)");
  FormResult r = run(homeForm(), homeCfg(), homeScreen());
  CHECK(r.ok && r.error_count == 0);
  CHECK(!r.restart && !r.join);
  CHECK(strcmp(r.cfg.wifi_pass, "home-secret-1") == 0);   // empty = kept
  CHECK(strcmp(r.cfg.mqtt_pass, "mqtt-secret-1") == 0);   // empty + user = kept
  CHECK(strcmp(r.screen.lang, "de") == 0 && r.screen.brightness == 60);

  TEST("Save: nothing changed, station not connected = join");
  r = run(homeForm(), homeCfg(), homeScreen(), true, false);
  CHECK(r.ok && !r.restart && r.join);

  TEST("Save: the same password sent again = join (a password was sent)");
  Form f = homeForm();
  f.set("wifi_pass", "home-secret-1");
  r = run(f, homeCfg(), homeScreen());
  CHECK(r.ok && r.join && r.wifi_pass_sent);

  TEST("Save: unchanged prefix with a dot and levels (home.vent/comfoair)");
  DeviceConfig c = homeCfg();
  configCopy(c.mqtt_prefix, sizeof(c.mqtt_prefix), "home.vent/comfoair");
  f = homeForm();
  f.set("mqtt_prefix", "home.vent/comfoair");
  r = run(f, c, homeScreen());
  CHECK(r.ok && !r.restart && !r.join);
  CHECK(strcmp(r.cfg.mqtt_prefix, "home.vent/comfoair") == 0);
}

static void testFormMissing() {
  TEST("Save: an empty form keeps everything");
  Form none;
  FormResult r = run(none, homeCfg(), homeScreen());
  CHECK(r.ok && !r.restart && !r.join);
  CHECK(strcmp(r.cfg.wifi_ssid, "MyHome") == 0 && strcmp(r.cfg.wifi_pass, "home-secret-1") == 0);
  DeviceConfig h = homeCfg();
  CHECK(strcmp(r.cfg.mqtt_host, h.mqtt_host) == 0 && r.cfg.mqtt_port == h.mqtt_port &&
        strcmp(r.cfg.mqtt_user, h.mqtt_user) == 0 && strcmp(r.cfg.mqtt_pass, h.mqtt_pass) == 0 &&
        strcmp(r.cfg.tz, h.tz) == 0 && r.cfg.filter_warn_days == h.filter_warn_days &&
        r.cfg.ntm_wake_s == h.ntm_wake_s && r.cfg.dim_on == h.dim_on && r.cfg.wifi_on == h.wifi_on);
  CHECK(r.screen.night_on && r.screen.night_start == 1320 && r.screen.night_end == 360);

  TEST("Save: every single field missing keeps its old value");
  for (int i = 0; i < FORM_FIELD_COUNT; i++) {
    Form f = homeForm();
    f.drop(FORM_FIELDS[i]);
    r = run(f, homeCfg(), homeScreen());
    CHECK(r.ok && !r.restart && !r.join);
    CHECK(strcmp(r.cfg.wifi_ssid, "MyHome") == 0 && strcmp(r.cfg.wifi_pass, "home-secret-1") == 0);
    CHECK(strcmp(r.cfg.mqtt_pass, "mqtt-secret-1") == 0 && strcmp(r.screen.lang, "de") == 0);
  }

  TEST("Save: a missing field keeps a non-default old value");
  DeviceConfig c = homeCfg();
  c.mqtt_port = 8883;
  c.filter_warn_days = 7;
  c.ntm_permanent = true;
  Form f = homeForm();
  f.drop("mqtt_port").drop("filter_days").drop("night_always");
  r = run(f, c, homeScreen());
  CHECK(r.ok && r.cfg.mqtt_port == 8883 && r.cfg.filter_warn_days == 7 && r.cfg.ntm_permanent);
}

static void testFormFirstStart() {
  TEST("Save: first start (the page's body after choosing a network)");
  Form f;
  f.set("wifi_on", "1").set("ssid", "MyHome").set("wifi_pass", "home-secret-1").set("mode", "bridge")
   .set("mqtt_on", "1").set("mqtt_host", "192.168.1.10").set("mqtt_port", "1883")
   .set("mqtt_user", "").set("mqtt_pass", "").set("mqtt_prefix", "comfoair")
   .set("tz", "CET-1CEST,M3.5.0,M10.5.0/3").set("lang", "en").set("dim_on", "1")
   .set("brightness", "60").set("night_on", "0").set("night_start", "1320")
   .set("night_end", "360").set("night_always", "0").set("wake_s", "30").set("filter_days", "21");
  ScreenSettings s = homeScreen();
  configCopy(s.lang, sizeof(s.lang), "en");
  s.night_on = false;
  FormResult r = run(f, freshCfg(), s, true, false);
  CHECK(r.ok);
  CHECK(r.restart);   // MQTT host set for the first time: read at boot
  CHECK(r.join);      // ... but the join test comes first
  CHECK(r.answer_join && !r.answer_restart && r.owe_restart);
  CHECK(strcmp(r.cfg.wifi_ssid, "MyHome") == 0 && strcmp(r.cfg.wifi_pass, "home-secret-1") == 0);

  TEST("Save: first start without MQTT = join, no restart");
  f.set("mqtt_on", "0").set("mqtt_host", "");
  DeviceConfig fresh = freshCfg();
  fresh.mqtt_on = false;
  r = run(f, fresh, s, true, false);
  CHECK(r.ok && !r.restart && r.join);
  CHECK(r.cfg.mqtt_host[0] == 0);   // empty host with MQTT off: old one kept (none)

  TEST("Save: first start, MQTT on but no server = error mqtt_host");
  f.set("mqtt_on", "1");
  r = run(f, fresh, s, true, false);
  CHECK(onlyError(r, "mqtt_host"));
}

static void testFormWifi() {
  TEST("Wi-Fi: name needed while Wi-Fi is on");
  Form f = homeForm();
  f.set("ssid", "");
  FormResult r = run(f, homeCfg(), homeScreen());
  CHECK(onlyError(r, "ssid"));
  CHECK(strcmp(r.cfg.wifi_ssid, "MyHome") == 0);   // nothing saved
  f.set("ssid", "123456789012345678901234567890123");   // 33 bytes
  r = run(f, homeCfg(), homeScreen());
  CHECK(onlyError(r, "ssid"));
  f.set("ssid", "12345678901234567890123456789012");    // 32 bytes
  f.set("wifi_pass", "");
  r = run(f, homeCfg(), homeScreen());
  CHECK(r.ok && r.join && r.cfg.wifi_pass[0] == 0);   // other name, empty = open network

  TEST("Wi-Fi: name missing and none stored = error ssid");
  f = homeForm();
  f.drop("ssid");
  r = run(f, freshCfg(), homeScreen());
  CHECK(!r.ok && r.hasError("ssid"));

  TEST("Wi-Fi: other name + empty password = open network");
  f = homeForm();
  f.set("ssid", "Cafe open").set("wifi_pass", "");
  r = run(f, homeCfg(), homeScreen());
  CHECK(r.ok && r.cfg.wifi_pass[0] == 0 && r.join && !r.restart);

  TEST("Wi-Fi: same name + empty password = stored one kept");
  f = homeForm();
  r = run(f, homeCfg(), homeScreen(), true, false);
  CHECK(r.ok && strcmp(r.cfg.wifi_pass, "home-secret-1") == 0);

  TEST("Wi-Fi: password rules");
  f = homeForm();
  f.set("wifi_pass", "short");
  r = run(f, homeCfg(), homeScreen());
  CHECK(onlyError(r, "wifi_pass"));
  f.set("wifi_pass", "1234567");
  CHECK(onlyError(run(f, homeCfg(), homeScreen()), "wifi_pass"));
  f.set("wifi_pass", "12345678");
  r = run(f, homeCfg(), homeScreen());
  CHECK(r.ok && r.join && strcmp(r.cfg.wifi_pass, "12345678") == 0);
  std::string p63(63, 'x'), p64(64, 'x'), hex64(64, 'a');
  f.set("wifi_pass", p63.c_str());
  CHECK(run(f, homeCfg(), homeScreen()).ok);
  f.set("wifi_pass", p64.c_str());
  CHECK(onlyError(run(f, homeCfg(), homeScreen()), "wifi_pass"));
  f.set("wifi_pass", hex64.c_str());
  r = run(f, homeCfg(), homeScreen());
  CHECK(r.ok && strlen(r.cfg.wifi_pass) == 64);
  f.set("wifi_pass", (std::string(63, 'a') + "g").c_str());   // 64, not hex
  CHECK(onlyError(run(f, homeCfg(), homeScreen()), "wifi_pass"));

  TEST("Wi-Fi off (screen board): name and password not needed, nothing is an error");
  f = homeForm();
  f.set("wifi_on", "0").set("ssid", "").set("wifi_pass", "short");
  r = run(f, homeCfg(), homeScreen());
  CHECK(r.ok && !r.cfg.wifi_on);
  CHECK(strcmp(r.cfg.wifi_ssid, "MyHome") == 0);              // invalid: old kept
  CHECK(strcmp(r.cfg.wifi_pass, "home-secret-1") == 0);
  CHECK(!r.join && !r.restart);   // Wi-Fi on / off is applied while running
  TEST("Wi-Fi off: a valid name is stored, with its password");
  f.set("ssid", "Other").set("wifi_pass", "other-pass");
  r = run(f, homeCfg(), homeScreen());
  CHECK(r.ok && strcmp(r.cfg.wifi_ssid, "Other") == 0 && strcmp(r.cfg.wifi_pass, "other-pass") == 0);
  CHECK(!r.join);
  TEST("Wi-Fi off from first start: ok");
  f = homeForm();
  f.set("wifi_on", "0").set("ssid", "").set("mqtt_on", "0").set("mqtt_host", "").set("mqtt_user", "");
  DeviceConfig fresh = freshCfg();
  fresh.mqtt_on = false;
  r = run(f, fresh, homeScreen(), true, false);
  CHECK(r.ok && !r.cfg.wifi_on && !r.join && !r.restart);

  TEST("Wi-Fi back on from off: join (not connected)");
  DeviceConfig off = homeCfg();
  off.wifi_on = false;
  r = run(homeForm(), off, homeScreen(), true, false);
  CHECK(r.ok && r.cfg.wifi_on && r.join && !r.restart);

  TEST("Wi-Fi: wrong switch value = error wifi_on");
  f = homeForm();
  f.set("wifi_on", "yes");
  CHECK(onlyError(run(f, homeCfg(), homeScreen()), "wifi_on"));
}

static void testFormMode() {
  TEST("Mode: client forces Wi-Fi and MQTT on, needs ssid and mqtt_host, restarts");
  Form f = homeForm();
  f.set("mode", "client").set("wifi_on", "0").set("mqtt_on", "0");
  FormResult r = run(f, homeCfg(), homeScreen());
  CHECK(r.ok && r.cfg.client_mode && r.cfg.wifi_on && r.cfg.mqtt_on && r.restart && !r.join);
  f.set("ssid", "").set("mqtt_host", "");
  r = run(f, homeCfg(), homeScreen());
  CHECK(!r.ok && r.error_count == 2 && strcmp(r.errors[0], "ssid") == 0 &&
        strcmp(r.errors[1], "mqtt_host") == 0);

  TEST("Mode: remote client from first start");
  f = homeForm();
  f.set("mode", "client").set("wifi_pass", "home-secret-1").set("mqtt_user", "").set("night_on", "0");
  r = run(f, freshCfg(), homeScreen(), true, false);
  CHECK(r.ok && r.restart && r.cfg.client_mode);

  TEST("Mode: client without a display = error mode");
  f = homeForm();
  f.set("mode", "client");
  CHECK(onlyError(run(f, homeCfg(), homeScreen(), false), "mode"));
  TEST("Mode: unknown value = error mode");
  f.set("mode", "Bridge");
  CHECK(onlyError(run(f, homeCfg(), homeScreen()), "mode"));

  TEST("Mode: back to bridge restarts");
  DeviceConfig client = homeCfg();
  client.client_mode = true;
  r = run(homeForm(), client, homeScreen());
  CHECK(r.ok && !r.cfg.client_mode && r.restart);

  TEST("Mode: client stays client when the mode field is missing; wifi_on 0 ignored");
  f = homeForm();
  f.drop("mode").set("wifi_on", "0").set("mqtt_on", "0");
  r = run(f, client, homeScreen());
  CHECK(r.ok && r.cfg.client_mode && r.cfg.wifi_on && r.cfg.mqtt_on && !r.restart);
}

static void testFormBox() {
  TEST("Bridge box: no wifi_on, mode or screen fields; Wi-Fi forced on");
  Form f = homeForm();
  f.drop("wifi_on").drop("mode").drop("lang").drop("dim_on").drop("brightness").drop("night_on")
   .drop("night_start").drop("night_end").drop("night_always").drop("wake_s").drop("filter_days");
  DeviceConfig box = homeCfg();
  box.dim_on = false;
  ScreenSettings s = homeScreen();
  FormResult r = run(f, box, s, false);
  CHECK(r.ok && !r.restart && !r.join && r.cfg.wifi_on && !r.cfg.client_mode);
  TEST("Bridge box: screen fields sent anyway are ignored, even wrong ones");
  f.set("wifi_on", "0").set("lang", "xx").set("brightness", "0").set("dim_on", "1")
   .set("filter_days", "999").set("wake_s", "1");
  r = run(f, box, s, false);
  CHECK(r.ok && r.cfg.wifi_on && !r.cfg.dim_on && r.cfg.filter_warn_days == 21 && r.cfg.ntm_wake_s == 30);
  CHECK(strcmp(r.screen.lang, "de") == 0 && r.screen.brightness == 60);
  TEST("Bridge box: Wi-Fi name needed");
  f.set("ssid", "");
  CHECK(onlyError(run(f, box, s, false), "ssid"));
  TEST("Bridge box: first start");
  Form g;
  g.set("ssid", "MyHome").set("wifi_pass", "home-secret-1").set("mqtt_on", "1")
   .set("mqtt_host", "192.168.1.10").set("mqtt_port", "1883").set("mqtt_user", "")
   .set("mqtt_pass", "").set("mqtt_prefix", "comfoair").set("tz", "CET-1CEST,M3.5.0,M10.5.0/3");
  DeviceConfig fbox = freshCfg();
  fbox.dim_on = false;
  r = run(g, fbox, s, false, false);
  CHECK(r.ok && r.restart && strcmp(r.cfg.mqtt_host, "192.168.1.10") == 0);
}

static void testFormMqtt() {
  TEST("MQTT: host");
  Form f = homeForm();
  f.set("mqtt_host", "my broker");
  CHECK(onlyError(run(f, homeCfg(), homeScreen()), "mqtt_host"));
  f.set("mqtt_host", std::string(64, 'h').c_str());
  CHECK(onlyError(run(f, homeCfg(), homeScreen()), "mqtt_host"));
  f.set("mqtt_host", "broker.lan");
  FormResult r = run(f, homeCfg(), homeScreen());
  CHECK(r.ok && r.restart && strcmp(r.cfg.mqtt_host, "broker.lan") == 0);

  TEST("MQTT: port");
  const char* bad_ports[] = { "", "0", "65536", "-1", "18 83", "1883x", "+1883", "99999999", "1.5" };
  for (size_t i = 0; i < sizeof(bad_ports) / sizeof(bad_ports[0]); i++) {
    f = homeForm();
    f.set("mqtt_port", bad_ports[i]);
    CHECK(onlyError(run(f, homeCfg(), homeScreen()), "mqtt_port"));
  }
  f.set("mqtt_port", "1");
  CHECK(run(f, homeCfg(), homeScreen()).cfg.mqtt_port == 1);
  f.set("mqtt_port", "65535");
  r = run(f, homeCfg(), homeScreen());
  CHECK(r.ok && r.cfg.mqtt_port == 65535 && r.restart);
  f.set("mqtt_port", "01883");
  r = run(f, homeCfg(), homeScreen());
  CHECK(r.ok && r.cfg.mqtt_port == 1883 && !r.restart);

  TEST("MQTT: prefix");
  std::string p33(33, 'p');
  const char* bad_prefixes[] = { "", "a b", "a+b", "a#", p33.c_str() };
  for (size_t i = 0; i < sizeof(bad_prefixes) / sizeof(bad_prefixes[0]); i++) {
    f = homeForm();
    f.set("mqtt_prefix", bad_prefixes[i]);
    CHECK(onlyError(run(f, homeCfg(), homeScreen()), "mqtt_prefix"));
  }
  f.set("mqtt_prefix", "home/vent");
  r = run(f, homeCfg(), homeScreen());
  CHECK(r.ok && r.restart);

  TEST("MQTT: user and password");
  f = homeForm();
  f.set("mqtt_user", std::string(64, 'u').c_str());
  CHECK(onlyError(run(f, homeCfg(), homeScreen()), "mqtt_user"));
  f.set("mqtt_user", std::string(63, 'u').c_str());
  CHECK(run(f, homeCfg(), homeScreen()).ok);
  f = homeForm();
  f.set("mqtt_pass", std::string(64, 'p').c_str());
  CHECK(onlyError(run(f, homeCfg(), homeScreen()), "mqtt_pass"));
  f.set("mqtt_pass", "new-pass");
  r = run(f, homeCfg(), homeScreen());
  CHECK(r.ok && r.restart && strcmp(r.cfg.mqtt_pass, "new-pass") == 0);
  TEST("MQTT: empty user = no login, password cleared (also one sent)");
  f = homeForm();
  f.set("mqtt_user", "").set("mqtt_pass", "ignored");
  r = run(f, homeCfg(), homeScreen());
  CHECK(r.ok && r.cfg.mqtt_user[0] == 0 && r.cfg.mqtt_pass[0] == 0 && r.restart);
  TEST("MQTT: user set + empty password = stored one kept, also for a new user");
  f = homeForm();
  f.set("mqtt_user", "other");
  r = run(f, homeCfg(), homeScreen());
  CHECK(r.ok && strcmp(r.cfg.mqtt_pass, "mqtt-secret-1") == 0);

  TEST("MQTT off: fields not checked; valid ones stored, wrong ones keep the old value");
  f = homeForm();
  f.set("mqtt_on", "0").set("mqtt_host", "").set("mqtt_port", "abc").set("mqtt_prefix", "a#")
   .set("mqtt_user", std::string(70, 'u').c_str());
  r = run(f, homeCfg(), homeScreen());
  CHECK(r.ok && !r.cfg.mqtt_on && r.restart);
  CHECK(strcmp(r.cfg.mqtt_host, "192.168.1.10") == 0 && r.cfg.mqtt_port == 1883 &&
        strcmp(r.cfg.mqtt_prefix, "comfoair") == 0 && strcmp(r.cfg.mqtt_user, "ha") == 0);
  f.set("mqtt_host", "new.host").set("mqtt_port", "1884");
  r = run(f, homeCfg(), homeScreen());
  CHECK(r.ok && strcmp(r.cfg.mqtt_host, "new.host") == 0 && r.cfg.mqtt_port == 1884);

  TEST("MQTT: wrong switch value = error mqtt_on");
  f = homeForm();
  f.set("mqtt_on", "true");
  CHECK(onlyError(run(f, homeCfg(), homeScreen()), "mqtt_on"));
}

static void testFormTz() {
  TEST("Time zone");
  Form f = homeForm();
  const char* bad[] = { "", "CET -1", "\x01", "CET-1CEST,M3.5.0,M10.5.0/3-and-a-lot-more-text-xx" };
  for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
    f.set("tz", bad[i]);
    CHECK(onlyError(run(f, homeCfg(), homeScreen()), "tz"));
  }
  f.set("tz", "GMT0BST,M3.5.0/1,M10.5.0");
  FormResult r = run(f, homeCfg(), homeScreen());
  CHECK(r.ok && !r.restart && strcmp(r.cfg.tz, "GMT0BST,M3.5.0/1,M10.5.0") == 0);
}

static void testFormScreen() {
  TEST("Screen: language");
  Form f = homeForm();
  const char* langs[] = { "en", "de", "fr", "it", "nl", "es" };
  for (int i = 0; i < 6; i++) {
    f.set("lang", langs[i]);
    FormResult r = run(f, homeCfg(), homeScreen());
    CHECK(r.ok && strcmp(r.screen.lang, langs[i]) == 0 && !r.restart);
  }
  const char* bad_langs[] = { "", "EN", "pt", "english", "e" };
  for (size_t i = 0; i < sizeof(bad_langs) / sizeof(bad_langs[0]); i++) {
    f.set("lang", bad_langs[i]);
    CHECK(onlyError(run(f, homeCfg(), homeScreen()), "lang"));
  }

  TEST("Screen: brightness 5-100 while dimming is on");
  f = homeForm();
  const char* bad_b[] = { "4", "0", "101", "", "50%" };
  for (size_t i = 0; i < sizeof(bad_b) / sizeof(bad_b[0]); i++) {
    f.set("brightness", bad_b[i]);
    CHECK(onlyError(run(f, homeCfg(), homeScreen()), "brightness"));
  }
  f.set("brightness", "5");
  CHECK(run(f, homeCfg(), homeScreen()).screen.brightness == 5);
  f.set("brightness", "100");
  CHECK(run(f, homeCfg(), homeScreen()).screen.brightness == 100);
  TEST("Screen: dimming off: wrong brightness keeps the old one; dim_on change restarts");
  f.set("dim_on", "0").set("brightness", "0");
  FormResult r = run(f, homeCfg(), homeScreen());
  CHECK(r.ok && r.screen.brightness == 60 && !r.cfg.dim_on && r.restart);
  f.set("dim_on", "2").set("brightness", "60");
  CHECK(onlyError(run(f, homeCfg(), homeScreen()), "dim_on"));

  TEST("Screen: night window");
  f = homeForm();
  f.set("night_start", "1350").set("night_end", "390");
  r = run(f, homeCfg(), homeScreen());
  CHECK(r.ok && r.screen.night_start == 1350 && r.screen.night_end == 390 && !r.restart);
  f.set("night_start", "1345");
  CHECK(onlyError(run(f, homeCfg(), homeScreen()), "night_start"));
  f.set("night_start", "1440");
  CHECK(onlyError(run(f, homeCfg(), homeScreen()), "night_start"));
  f.set("night_start", "1350").set("night_end", "x");
  CHECK(onlyError(run(f, homeCfg(), homeScreen()), "night_end"));
  TEST("Screen: start == end is wrong while night mode is on and not always");
  f.set("night_start", "600").set("night_end", "600");
  r = run(f, homeCfg(), homeScreen());
  CHECK(!r.ok && r.error_count == 2 && r.hasError("night_start") && r.hasError("night_end"));
  TEST("Screen: start == end with 'always' or night mode off: ok, window not stored");
  f.set("night_always", "1");
  r = run(f, homeCfg(), homeScreen());
  CHECK(r.ok && r.cfg.ntm_permanent && r.screen.night_start == 1320 && r.screen.night_end == 360);
  f.set("night_always", "0").set("night_on", "0");
  r = run(f, homeCfg(), homeScreen());
  CHECK(r.ok && !r.screen.night_on && r.screen.night_start == 1320);
  TEST("Screen: night mode off: wrong times and wake seconds keep the old ones");
  f.set("night_start", "7").set("night_end", "99999").set("wake_s", "");
  r = run(f, homeCfg(), homeScreen());
  CHECK(r.ok && r.screen.night_start == 1320 && r.screen.night_end == 360 && r.cfg.ntm_wake_s == 30);
  TEST("Screen: night mode on: wake seconds 5-3600");
  f = homeForm();
  const char* bad_w[] = { "4", "3601", "", "1e3" };
  for (size_t i = 0; i < sizeof(bad_w) / sizeof(bad_w[0]); i++) {
    f.set("wake_s", bad_w[i]);
    CHECK(onlyError(run(f, homeCfg(), homeScreen()), "wake_s"));
  }
  f.set("wake_s", "5");
  CHECK(run(f, homeCfg(), homeScreen()).cfg.ntm_wake_s == 5);
  f.set("wake_s", "3600");
  r = run(f, homeCfg(), homeScreen());
  CHECK(r.ok && r.cfg.ntm_wake_s == 3600 && !r.restart);
  TEST("Screen: night switches");
  f = homeForm();
  f.set("night_on", "x");
  CHECK(onlyError(run(f, homeCfg(), homeScreen()), "night_on"));
  f = homeForm();
  f.set("night_always", "");
  CHECK(onlyError(run(f, homeCfg(), homeScreen()), "night_always"));

  TEST("Screen: filter days 0-365");
  f = homeForm();
  const char* bad_d[] = { "366", "-1", "", "ten" };
  for (size_t i = 0; i < sizeof(bad_d) / sizeof(bad_d[0]); i++) {
    f.set("filter_days", bad_d[i]);
    CHECK(onlyError(run(f, homeCfg(), homeScreen()), "filter_days"));
  }
  f.set("filter_days", "0");
  CHECK(run(f, homeCfg(), homeScreen()).cfg.filter_warn_days == 0);
  f.set("filter_days", "365");
  r = run(f, homeCfg(), homeScreen());
  CHECK(r.ok && r.cfg.filter_warn_days == 365 && !r.restart);
}

static void testFormName() {
  TEST("Save: name missing = kept");
  DeviceConfig c = homeCfg();
  configCopy(c.dev_name, sizeof(c.dev_name), "Hall");
  FormResult r = run(homeForm(), c, homeScreen());
  CHECK(r.ok && strcmp(r.cfg.dev_name, "Hall") == 0);

  TEST("Save: name set, trimmed, emptied; no restart, no join");
  Form f = homeForm();
  f.set("name", "Living room");
  r = run(f, homeCfg(), homeScreen());
  CHECK(r.ok && strcmp(r.cfg.dev_name, "Living room") == 0 && !r.restart && !r.join);
  f.set("name", "   Kitchen  ");
  r = run(f, homeCfg(), homeScreen());
  CHECK(r.ok && strcmp(r.cfg.dev_name, "Kitchen") == 0);
  f.set("name", "");
  r = run(f, c, homeScreen());
  CHECK(r.ok && r.cfg.dev_name[0] == '\0');
  f.set("name", "   ");
  r = run(f, c, homeScreen());
  CHECK(r.ok && r.cfg.dev_name[0] == '\0');
  f.set("name", "K\xC3\xBC" "che");
  r = run(f, homeCfg(), homeScreen());
  CHECK(r.ok && strcmp(r.cfg.dev_name, "K\xC3\xBC" "che") == 0);
  f.set("name", " 012345678901234567890123 ");   // 24 bytes after the trim
  r = run(f, homeCfg(), homeScreen());
  CHECK(r.ok && strlen(r.cfg.dev_name) == 24);

  TEST("Save: name too long in bytes, control character, not UTF-8 = error, nothing saved");
  const char* bad[] = {
    "0123456789012345678901234",
    "\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9",   // 13 letters, 26 bytes
    "a\tb", "a\nb", "a\x7f", "a\xFF", "x\xC2\x80",
  };
  for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
    f = homeForm();
    f.set("name", bad[i]).set("lang", "fr");
    r = run(f, c, homeScreen());
    CHECK(onlyError(r, "name"));
    CHECK(strcmp(r.cfg.dev_name, "Hall") == 0 && strcmp(r.screen.lang, "de") == 0);
  }

  TEST("Save: name also on a bridge box, last in the error list");
  f = homeForm();
  f.set("name", "Box").drop("mode").drop("wifi_on");
  r = run(f, homeCfg(), homeScreen(), false);
  CHECK(r.ok && strcmp(r.cfg.dev_name, "Box") == 0);
  f = homeForm();
  f.set("name", "0123456789012345678901234").set("mqtt_port", "0");
  r = run(f, homeCfg(), homeScreen());
  CHECK(!r.ok && r.error_count == 2 && strcmp(r.errors[0], "mqtt_port") == 0 && strcmp(r.errors[1], "name") == 0);
}

static void testFormErrors() {
  TEST("Errors: several, in page order, no repeats; nothing saved");
  Form f = homeForm();
  f.set("filter_days", "x").set("tz", "").set("ssid", "").set("mqtt_port", "0").set("lang", "xx");
  FormResult r = run(f, homeCfg(), homeScreen());
  CHECK(!r.ok && r.error_count == 5);
  CHECK(strcmp(r.errors[0], "ssid") == 0 && strcmp(r.errors[1], "mqtt_port") == 0 &&
        strcmp(r.errors[2], "tz") == 0 && strcmp(r.errors[3], "lang") == 0 &&
        strcmp(r.errors[4], "filter_days") == 0);
  CHECK(!r.restart && !r.join);
  CHECK(r.cfg.filter_warn_days == 21 && strcmp(r.cfg.wifi_ssid, "MyHome") == 0);

  TEST("Errors: every error name is a field name of the page");
  for (int i = 0; i < r.error_count; i++) {
    bool known = false;
    for (int k = 0; k < FORM_FIELD_COUNT; k++) known = known || strcmp(r.errors[i], FORM_FIELDS[k]) == 0;
    CHECK(known);
  }

  TEST("Errors: a valid save also of a wrong value elsewhere is not partly applied");
  f = homeForm();
  f.set("lang", "fr").set("brightness", "3");
  r = run(f, homeCfg(), homeScreen());
  CHECK(onlyError(r, "brightness") && strcmp(r.screen.lang, "de") == 0);
}

static void testFormJoinRestart() {
  TEST("Join / restart answers");
  Form f = homeForm();
  f.set("tz", "GMT0").set("filter_days", "10").set("lang", "en").set("wake_s", "60");
  FormResult r = run(f, homeCfg(), homeScreen());
  CHECK(r.ok && !r.restart && !r.join);   // all applied while running
  f.set("ssid", "Other").set("wifi_pass", "other-pass");
  r = run(f, homeCfg(), homeScreen());
  CHECK(r.ok && !r.restart && r.join);
  f.set("mqtt_port", "1884");
  r = run(f, homeCfg(), homeScreen());
  CHECK(r.ok && r.restart && r.join);     // other network + MQTT change: test first
  CHECK(r.answer_join && !r.answer_restart && r.owe_restart);
  f = homeForm();
  f.set("wifi_on", "0");
  r = run(f, homeCfg(), homeScreen(), true, false);
  CHECK(r.ok && !r.join && !r.answer_join);   // Wi-Fi off: nothing to join

  TEST("Owed restart: first start, network + broker -> join, no restart in the answer, owed");
  Form first = homeForm();
  first.set("wifi_pass", "home-secret-1").set("mqtt_user", "").set("night_on", "0");
  r = run(first, freshCfg(), homeScreen(), true, false, false);
  CHECK(r.ok && r.restart && r.answer_join && !r.answer_restart && r.owe_restart);

  TEST("Owed restart: second save after a failed test (only the password) -> join again, still owed");
  DeviceConfig saved = r.cfg;   // what the first save stored
  Form second = first;
  second.set("wifi_pass", "corrected-pass");
  r = run(second, saved, homeScreen(), true, false, true);
  CHECK(r.ok && !r.restart);    // nothing new that needs a restart ...
  CHECK(r.answer_join && !r.answer_restart && r.owe_restart);   // ... but it is still owed

  TEST("Owed restart: a save without a join while owed -> answer restart");
  Form third = first;
  third.set("wifi_pass", "");
  r = run(third, saved, homeScreen(), true, true, true);   // station connected, same name
  CHECK(r.ok && !r.restart && !r.join);
  CHECK(!r.answer_join && r.answer_restart && !r.owe_restart);

  TEST("Owed restart: not owed and nothing needs one -> no restart");
  r = run(third, saved, homeScreen(), true, true, false);
  CHECK(r.ok && !r.answer_join && !r.answer_restart && !r.owe_restart);

  TEST("Home network, connected, only the MQTT password -> restart, no join");
  f = homeForm();
  f.set("mqtt_pass", "new-secret");
  r = run(f, homeCfg(), homeScreen(), true, true, false);
  CHECK(r.ok && r.restart && !r.join && r.answer_restart && !r.answer_join && !r.owe_restart);

  TEST("Errors: no answer flags");
  f.set("mqtt_port", "0");
  r = run(f, homeCfg(), homeScreen(), true, false, true);
  CHECK(!r.ok && !r.answer_join && !r.answer_restart && !r.owe_restart);
}

static void testBridgeSwitch() {
  DeviceConfig box = homeCfg();
  box.dim_on = false;
  const DeviceConfig marker = freshCfg();
  DeviceConfig out;

  TEST("bridgeSwitch(): box, \"0\" = disabled, \"1\" = enabled, nothing else changed");
  out = marker;
  CHECK(bridgeSwitch(false, box, "0", out));
  CHECK(out.bridge_off);
  DeviceConfig off = box;
  off.bridge_off = true;
  CHECK(memcmp(&out, &off, sizeof(out)) == 0);
  CHECK(bridgeSwitch(false, off, "0", out) && out.bridge_off);   // again
  CHECK(bridgeSwitch(false, off, "1", out) && !out.bridge_off);
  CHECK(memcmp(&out, &box, sizeof(out)) == 0);
  CHECK(bridgeSwitch(false, box, "1", out) && !out.bridge_off);

  TEST("bridgeSwitch(): refused, out untouched");
  const char* bad[] = { "", "2", "on", "00", "01", "1 ", " 0", "true", NULL };
  for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
    out = marker;
    CHECK(!bridgeSwitch(false, box, bad[i], out));
    CHECK(memcmp(&out, &marker, sizeof(out)) == 0);
  }
  CHECK(!bridgeSwitch(true, box, "0", out));     // a display
  DeviceConfig client = box;
  client.client_mode = true;
  CHECK(!bridgeSwitch(false, client, "0", out));
  CHECK(!bridgeSwitch(true, client, "0", out));
  CHECK(!bridgeSwitch(false, freshCfg(), "0", out));   // never set up
  CHECK(!bridgeSwitch(false, freshCfg(), "1", out));
  CHECK(memcmp(&out, &marker, sizeof(out)) == 0);

  TEST("Save: never changes bridge_off, no restart because of it");
  Form f = homeForm();
  FormResult r = run(f, off, homeScreen(), false);
  CHECK(r.ok && r.cfg.bridge_off && !r.restart && !r.join && !r.answer_restart && !r.owe_restart);
  f.set("bridge_off", "0").set("on", "1");
  r = run(f, off, homeScreen(), false);
  CHECK(r.ok && r.cfg.bridge_off && !r.restart);
  f.set("bridge_off", "1").set("on", "0");
  r = run(f, box, homeScreen(), false);
  CHECK(r.ok && !r.cfg.bridge_off && !r.restart);
  f.set("mqtt_host", "my broker");
  r = run(f, off, homeScreen(), false);
  CHECK(!r.ok && r.cfg.bridge_off);
}

static void testOwedRestartDue() {
  TEST("owedRestartDue(): join OK -> 5 s after OK was first seen");
  CHECK(!owedRestartDue(JOIN_PHASE_OK, 0, true));
  CHECK(!owedRestartDue(JOIN_PHASE_OK, 4999, true));
  CHECK(owedRestartDue(JOIN_PHASE_OK, 5000, true));
  CHECK(owedRestartDue(JOIN_PHASE_OK, 5000, false));
  CHECK(!owedRestartDue(JOIN_PHASE_OK, 4999, false));
  CHECK(owedRestartDue(JOIN_PHASE_OK, 60000, true));
  TEST("owedRestartDue(): trying -> wait");
  CHECK(!owedRestartDue(JOIN_PHASE_TRYING, 100000, true));
  CHECK(!owedRestartDue(JOIN_PHASE_TRYING, 100000, false));
  TEST("owedRestartDue(): failed with the access point open -> wait");
  CHECK(!owedRestartDue(JOIN_PHASE_FAILED, 0, true));
  TEST("owedRestartDue(): failed / idle with the access point closed -> now");
  CHECK(owedRestartDue(JOIN_PHASE_FAILED, 0, false));
  CHECK(owedRestartDue(JOIN_PHASE_IDLE, 0, false));
  CHECK(!owedRestartDue(JOIN_PHASE_IDLE, 0, true));
}

static void testRedirect() {
  TEST("Redirect: allowed host -> never");
  CHECK(portalRedirect("/setup", true, true) == NULL);
  CHECK(portalRedirect("/", true, false) == NULL);
  CHECK(portalRedirect("/generate_204", true, true) == NULL);
  TEST("Redirect: /setup under a foreign name -> /setup, AP open or not");
  CHECK(strcmp(portalRedirect("/setup", false, false), "/setup") == 0);
  CHECK(strcmp(portalRedirect("/setup", false, true), "/setup") == 0);
  TEST("Redirect: / under a foreign name -> / (AP closed), /setup (AP open)");
  CHECK(strcmp(portalRedirect("/", false, false), "/") == 0);
  CHECK(strcmp(portalRedirect("/", false, true), "/setup") == 0);
  TEST("Redirect: other paths -> /setup only while the AP is open");
  CHECK(strcmp(portalRedirect("/generate_204", false, true), "/setup") == 0);
  CHECK(strcmp(portalRedirect("/hotspot-detect.html", false, true), "/setup") == 0);
  CHECK(portalRedirect("/generate_204", false, false) == NULL);
  CHECK(portalRedirect("/setupx", false, false) == NULL);
  CHECK(portalRedirect(NULL, false, true) == NULL);
  TEST("Redirect: allowed host, / on the AP address, portal open -> /setup");
  CHECK(strcmp(portalRedirect("/", true, true, true, false), "/setup") == 0);
  TEST("Redirect: same with ?log -> none (web log page)");
  CHECK(portalRedirect("/", true, true, true, true) == NULL);
  TEST("Redirect: allowed host on the AP address, portal closed -> none");
  CHECK(portalRedirect("/", true, false, true, false) == NULL);
  TEST("Redirect: allowed host on the station address, portal open -> none");
  CHECK(portalRedirect("/", true, true, false, false) == NULL);
  TEST("Redirect: allowed host on the AP, other paths -> none");
  CHECK(portalRedirect("/setup", true, true, true, false) == NULL);
  CHECK(portalRedirect("/logs", true, true, true, false) == NULL);
  CHECK(portalRedirect("/generate_204", true, true, true, false) == NULL);
  TEST("Redirect: refused host rules do not change with on_ap / log");
  CHECK(strcmp(portalRedirect("/", false, true, true, true), "/setup") == 0);
  CHECK(strcmp(portalRedirect("/", false, false, false, true), "/") == 0);
  TEST("Redirect: /app under a foreign name -> /app, AP open or not");
  CHECK(strcmp(portalRedirect("/app", false, false, false, false, true), "/app") == 0);
  CHECK(strcmp(portalRedirect("/app", false, true, false, false, true), "/app") == 0);
  CHECK(strcmp(portalRedirect("/app", false, true, true, false, true), "/app") == 0);
  TEST("Redirect: /app under an allowed name -> never");
  CHECK(portalRedirect("/app", true, false, false, false, true) == NULL);
  CHECK(portalRedirect("/app", true, true, true, false, true) == NULL);
  TEST("Redirect: no web app (remote client) -> /app as any other path");
  CHECK(portalRedirect("/app", false, false) == NULL);
  CHECK(strcmp(portalRedirect("/app", false, true), "/setup") == 0);
  TEST("Redirect: the web app changes nothing for the other paths");
  CHECK(strcmp(portalRedirect("/generate_204", false, true, true, false, true), "/setup") == 0);
  CHECK(strcmp(portalRedirect("/", false, true, true, false, true), "/setup") == 0);
  CHECK(strcmp(portalRedirect("/", false, false, false, false, true), "/") == 0);
  CHECK(strcmp(portalRedirect("/setup", false, true, true, false, true), "/setup") == 0);
  CHECK(portalRedirect("/appx", false, false, false, false, true) == NULL);
  CHECK(portalRedirect("/app/f/x.woff2", false, false, false, false, true) == NULL);
}

int main() {
  testJsonChecker();
  testJsonWriter();
  testEscaping();
  testHost();
  testScanList();
  testFormUnchanged();
  testFormMissing();
  testFormFirstStart();
  testFormWifi();
  testFormMode();
  testFormBox();
  testFormMqtt();
  testFormTz();
  testFormScreen();
  testFormName();
  testFormErrors();
  testFormJoinRestart();
  testBridgeSwitch();
  testOwedRestartDue();
  testRedirect();
  printf("\n%d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
