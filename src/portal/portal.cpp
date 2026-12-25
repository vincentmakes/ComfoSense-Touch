#include "portal.h"
#include <WiFi.h>
#include <WebServer.h>
#include "portal_page.h"
#include "app_page.h"
#include "../wifi/wifi.h"
#include "../mqtt/mqtt.h"
#include "../mqtt/presence_service.h"
#include "../wifi/device_name.h"
#include "../time/time_manager.h"
#include "../screen/screen_manager.h"
#include "../config/config_store.h"
#include "../ui/i18n/strings.h"   // plain C: language of the screen
#include "../board_config.h"
#include "../version.h"

#include "../serial_logger.h"
#define Serial LogSerial

namespace comfoair {

using namespace portal;

static const unsigned long JOIN_DELAY_MS = 300;       // answer first, then the join test
static const unsigned long RESTART_DELAY_MS = 1500;   // answer first, then the restart
static const unsigned long SCAN_GIVE_UP_MS = 15000;   // the page stops asking after 15 s
static const unsigned long DNS_RETRY_MS = 5000;

// One buffer for every JSON answer (handlers run one after the other on
// the main task). Enough for 20 networks with 32-byte names that are all
// escaped to 6 bytes per byte.
static char json_buf[4608];
static_assert(sizeof(json_buf) >= APP_LIVE_JSON_CAP, "GET /api/live fits in the JSON buffer");

static const char* COLLECTED_HEADERS[] = { "Host", "X-Requested-With" };

static void ipText(IPAddress ip, char* buf, size_t size) {
  if ((uint32_t)ip == 0) { buf[0] = '\0'; return; }
  snprintf(buf, size, "%u.%u.%u.%u", ip[0], ip[1], ip[2], ip[3]);
}

// The web app shows and commands the unit: only on a running bridge. A remote
// client and a disabled bridge have no such page (404).
static bool servesApp() { return !clientMode() && !bridgeOff(); }

Portal::Portal()
    : server_(nullptr), wifi_(nullptr), mqtt_(nullptr), time_(nullptr), screen_(nullptr),
      presence_(nullptr),
      dns_running_(false), dns_failed_at_(0),
      apply_pending_(false), join_pending_(false), wifi_pending_(false), join_from_(0),
      restart_pending_(false), erase_pending_(false), restart_from_(0),
      restart_owed_(false), ok_seen_(false), ok_seen_at_(0),
      scan_state_(SCAN_IDLE), scan_started_(0) {
  memset(&apply_, 0, sizeof(apply_));
}

void Portal::begin(WiFi* wifi, MQTT* mqtt, TimeManager* time_mgr, ScreenManager* screen_mgr,
                   PresenceService* presence) {
  presence_ = presence;
  wifi_ = wifi;
  mqtt_ = mqtt;
  time_ = time_mgr;
  screen_ = screen_mgr;
}

void Portal::setup(WebServer& server) {
  server_ = &server;
  // Read per request (the core's hostHeader() keeps the value of an earlier
  // request when one comes without Host; collected headers are reset)
  server.collectHeaders(COLLECTED_HEADERS, sizeof(COLLECTED_HEADERS) / sizeof(COLLECTED_HEADERS[0]));

  server.on("/setup", HTTP_GET, [this]() { handlePage(); });
  server.on("/api/state", HTTP_GET, [this]() { handleState(); });
  server.on("/api/scan", HTTP_POST, [this]() { handleScanStart(); });
  server.on("/api/scan", HTTP_GET, [this]() { handleScanResult(); });
  server.on("/api/save", HTTP_POST, [this]() { handleSave(); });
  server.on("/api/join", HTTP_GET, [this]() { handleJoin(); });
  server.on("/api/restart", HTTP_POST, [this]() { handleRestart(); });
  server.on("/api/erase", HTTP_POST, [this]() { handleErase(); });
  server.on("/api/bridge", HTTP_POST, [this]() { handleBridge(); });
  server.on("/api/devices", HTTP_GET, [this]() { handleDevices(); });
  if (servesApp()) {
    server.on("/app", HTTP_GET, [this]() { handleApp(); });
    server.on("/api/live", HTTP_GET, [this]() { handleAppLive(); });
    server.on("/api/app/press", HTTP_POST, [this]() { handleAppPress(); });
    // Fonts, icons, manifest: public bytes, no Host check (a phone fetches
    // the home-screen icon on its own). The path holds a hash of the bytes.
    for (size_t i = 0; i < APP_ASSET_COUNT; i++) {
      const AppAsset* a = &APP_ASSETS[i];
      server.on(a->path, HTTP_GET, [this, a]() {
        server_->sendHeader("Cache-Control", "public, max-age=31536000, immutable");
        server_->send_P(200, a->type, (PGM_P)a->data, a->len);
      });
    }
  }
  server.onNotFound([this]() { handleNotFound(); });
}

// ---------------------------------------------------------------------------
// Who may call
// ---------------------------------------------------------------------------

void Portal::hostAddresses(char* sta, size_t sta_size, char* ap, size_t ap_size) {
  sta[0] = '\0';
  ap[0] = '\0';
  if (wifi_ && wifi_->isConnected()) ipText(::WiFi.localIP(), sta, sta_size);
  if (::WiFi.getMode() & WIFI_MODE_AP) ipText(::WiFi.softAPIP(), ap, ap_size);
}

bool Portal::allowed(bool post) {
  if (!server_) return false;
  char sta[16], ap[16];
  hostAddresses(sta, sizeof(sta), ap, sizeof(ap));
  if (!portalHostAllowed(server_->header("Host").c_str(), sta, ap, deviceMdnsName())) return false;
  if (post && !portalPostAllowed(server_->header("X-Requested-With").c_str())) return false;
  return true;
}

bool Portal::allow(bool post) {
  if (allowed(post)) return true;
  Serial.printf("Portal: refused %s %s (Host \"%.40s\"%s)\n", post ? "POST" : "GET",
                server_->uri().c_str(), server_->header("Host").c_str(),
                post && !portalPostAllowed(server_->header("X-Requested-With").c_str())
                    ? ", no X-Requested-With" : "");
  server_->sendHeader("Cache-Control", "no-store");
  server_->send(403, "text/plain", "Forbidden");
  return false;
}

// A GET under a name that is not the device's: to the same page on the
// address this connection reached (rules: portalRedirect()). A router name
// (comfoair-bridge.fritz.box) would otherwise load a page whose /api calls
// all get 403; on the setup Wi-Fi it answers the phones' captive probes.
bool Portal::captiveRedirect() {
  if (!server_ || server_->method() != HTTP_GET) return false;
  char sta[16], ap[16];
  hostAddresses(sta, sizeof(sta), ap, sizeof(ap));
  bool host_ok = portalHostAllowed(server_->header("Host").c_str(), sta, ap, deviceMdnsName());
  bool portal_open = wifi_ && wifi_->portalOpen() && ap[0];
  char addr[16];
  ipText(server_->client().localIP(), addr, sizeof(addr));
  bool on_ap = ap[0] && strcmp(addr, ap) == 0;
  const char* target = portalRedirect(server_->uri().c_str(), host_ok, portal_open,
                                      on_ap, server_->hasArg("log"), servesApp());
  if (!target) return false;
  if (!addr[0]) return false;
  char url[48];
  snprintf(url, sizeof(url), "http://%s%s", addr, target);
  server_->sendHeader("Location", url);
  server_->sendHeader("Cache-Control", "no-store");
  server_->send(302, "text/plain", "");
  return true;
}

// ---------------------------------------------------------------------------
// Answers
// ---------------------------------------------------------------------------

void Portal::sendJson(int code, const JsonWriter& w) {
  server_->sendHeader("Cache-Control", "no-store");
  if (!w.ok()) {
    Serial.println("Portal: answer too long - not sent");
    server_->send(500, "application/json; charset=utf-8", "{\"ok\":false,\"errors\":[]}");
    return;
  }
  server_->send(code, "application/json; charset=utf-8", w.c_str());
}

void Portal::sendOk() {
  JsonWriter w(json_buf, sizeof(json_buf));
  w.beginObject().flag("ok", true).endObject();
  sendJson(200, w);
}

void Portal::handlePage() {
  if (captiveRedirect()) return;
  server_->sendHeader("Content-Encoding", "gzip");
  server_->sendHeader("Cache-Control", "no-store");
  server_->send_P(200, "text/html; charset=utf-8", (PGM_P)PORTAL_PAGE_GZ, PORTAL_PAGE_GZ_LEN);
}

void Portal::handleNotFound() {
  if (captiveRedirect()) return;
  server_->sendHeader("Cache-Control", "no-store");
  server_->send(404, "text/plain", "Not found");
}

void Portal::handleState() {
  if (!allow(false)) return;
  const DeviceConfig& c = config();
  bool joined = wifi_ && wifi_->isConnected();
  char ip[16] = "";
  if (joined) ipText(::WiFi.localIP(), ip, sizeof(ip));
  const char* time_src = "none";
  if (time_) {
    timesrc::Source s = time_->source();
    if (s == timesrc::NET) time_src = "net";
    else if (s == timesrc::UNIT) time_src = "unit";
  }

  JsonWriter w(json_buf, sizeof(json_buf));
  w.beginObject()
   .field("fw", FIRMWARE_VERSION)
   .flag("screen", hasDisplay())
   .field("rev", hasDisplay() ? (isTouchLCDv4() ? "Rev 4" : "Rev 3") : "")
   .flag("configured", c.configured)
   .flag("ap", wifi_ && wifi_->portalOpen())
   .flag("wifi_joined", joined)
   .field("ip", ip)
   .field("rssi", joined ? (int)wifi_->getSignalStrength() : 0)
   .flag("mqtt_ok", mqtt_ && mqtt_->isConnected())
   .field("time", time_src)
   .field("host", deviceMdnsName())
   .field("id", deviceId())
   .key("c").beginObject()
     .field("name", c.dev_name)
     .flag("bridge_off", c.bridge_off)
     .flag("wifi_on", c.wifi_on)
     .field("ssid", c.wifi_ssid)
     .flag("wifi_pass_set", c.wifi_pass[0] != '\0')
     .field("mode", c.client_mode ? "client" : "bridge")
     .flag("mqtt_on", c.mqtt_on)
     .field("mqtt_host", c.mqtt_host)
     .field("mqtt_port", (int)c.mqtt_port)
     .field("mqtt_user", c.mqtt_user)
     .flag("mqtt_pass_set", c.mqtt_pass[0] != '\0')
     .field("mqtt_prefix", c.mqtt_prefix)
     .field("tz", c.tz)
     .field("lang", GUI_lang_code(GUI_get_lang()))
     .flag("dim_on", c.dim_on)
     .field("brightness", screen_ ? (int)screen_->getBrightness() : 0)
     .flag("night_on", screen_ && screen_->isNightTimeModeEnabled())
     .field("night_start", screen_ ? (int)screen_->getNightStartMinute() : 0)
     .field("night_end", screen_ ? (int)screen_->getNightEndMinute() : 0)
     .flag("night_always", c.ntm_permanent)
     .field("wake_s", (int)c.ntm_wake_s)
     .field("filter_days", (int)c.filter_warn_days)
   .endObject()
   .endObject();
  sendJson(200, w);
}

// ---------------------------------------------------------------------------
// Scan (asynchronous; the core's results are copied and freed at once)
// ---------------------------------------------------------------------------

void Portal::handleScanStart() {
  if (!allow(true)) return;
  if (scan_state_ != SCAN_RUNNING && joinRunning()) {
    // A scan takes the radio off the home channel for seconds: during a
    // join test it could fail the handshake (counted as a wrong password)
    nets_.clear();
    scan_state_ = SCAN_DONE;
    Serial.println("Portal: no Wi-Fi scan during the join test");
  } else if (scan_state_ != SCAN_RUNNING) {
    nets_.clear();
    // Only while the driver runs: scanNetworks() would switch the station
    // on behind WiFi's back
    int16_t r = (wifi_ && wifi_->radioOn()) ? ::WiFi.scanNetworks(true) : (int16_t)WIFI_SCAN_FAILED;
    if (r == WIFI_SCAN_RUNNING) {
      scan_state_ = SCAN_RUNNING;
      scan_started_ = millis();
    } else {
      Serial.println("Portal: Wi-Fi scan could not start");
      scan_state_ = SCAN_DONE;   // answers an empty list
    }
  }
  sendOk();
}

void Portal::pollScan() {
  if (scan_state_ != SCAN_RUNNING) return;
  int16_t n = ::WiFi.scanComplete();
  if (n == WIFI_SCAN_RUNNING) {
    if (millis() - scan_started_ < SCAN_GIVE_UP_MS) return;
    n = WIFI_SCAN_FAILED;
  }
  nets_.clear();
  if (n > 0) {
    for (int16_t i = 0; i < n; i++) {
      String ssid = ::WiFi.SSID(i);
      nets_.add(ssid.c_str(), ::WiFi.RSSI(i), ::WiFi.encryptionType(i) != WIFI_AUTH_OPEN);
    }
  }
  if (n < 0) Serial.println("Portal: Wi-Fi scan failed");
  ::WiFi.scanDelete();
  scan_state_ = SCAN_DONE;
}

void Portal::handleScanResult() {
  if (!allow(false)) return;
  pollScan();
  JsonWriter w(json_buf, sizeof(json_buf));
  w.beginObject();
  if (scan_state_ == SCAN_RUNNING) {
    w.flag("scanning", true);
  } else {
    w.flag("scanning", false).key("nets").beginArray();
    for (int i = 0; i < nets_.count(); i++) {
      const ScanNet& net = nets_.at(i);
      w.beginArray().str(net.ssid).num(net.rssi).boolean(net.locked).endArray();
    }
    w.endArray();
  }
  w.endObject();
  sendJson(200, w);
}

// ---------------------------------------------------------------------------
// Save
// ---------------------------------------------------------------------------

void Portal::handleSave() {
  if (!allow(true)) return;

  // Field values stay in these Strings while applyForm() reads them.
  // Static: the main task's stack is small, handlers never run at once.
  static String names[FormFields::MAX];
  static String values[FormFields::MAX];
  static FormResult r;
  FormFields fields;
  int n = 0;
  for (int i = 0; i < server_->args() && n < FormFields::MAX; i++) {
    names[n] = server_->argName(i);
    values[n] = server_->arg(i);
    // A value with a NUL byte in it would be cut short: left out (missing)
    if (values[n].length() != strlen(values[n].c_str())) continue;
    if (names[n] == "plain") continue;   // a body that was not a form
    fields.add(names[n].c_str(), values[n].c_str());
    n++;
  }

  ScreenSettings old_screen;
  memset(&old_screen, 0, sizeof(old_screen));
  configCopy(old_screen.lang, sizeof(old_screen.lang), GUI_lang_code(GUI_get_lang()));
  if (screen_) {
    old_screen.brightness = screen_->getBrightness();
    old_screen.night_on = screen_->isNightTimeModeEnabled();
    old_screen.night_start = screen_->getNightStartMinute();
    old_screen.night_end = screen_->getNightEndMinute();
  }
  const DeviceConfig old_cfg = config();
  bool sta = wifi_ && wifi_->isConnected();
  r = applyForm(fields, old_cfg, old_screen, hasDisplay(), sta, restart_owed_);
  // The passwords stay on the heap no longer than needed (the names stay)
  for (int i = 0; i < n; i++) {
    if (values[i].length()) memset((void*)values[i].c_str(), 0, values[i].length());
    values[i] = String();
  }

  JsonWriter w(json_buf, sizeof(json_buf));
  if (!r.ok) {
    w.beginObject().flag("ok", false).key("errors").beginArray();
    for (int i = 0; i < r.error_count; i++) w.str(r.errors[i]);
    w.endArray().endObject();
    Serial.printf("Portal: settings not saved (%d wrong field%s, first %s)\n", r.error_count,
                  r.error_count == 1 ? "" : "s", r.errors[0]);
    sendJson(400, w);
    return;
  }

  if (!configSave(r.cfg)) {
    w.beginObject().flag("ok", false).key("errors").beginArray().endArray().endObject();
    sendJson(500, w);
    return;
  }
  const DeviceConfig& c = config();

  // What runs live, through its owner (main.cpp), after the answer
  PortalApply a;
  memset(&a, 0, sizeof(a));
  a.tz = strcmp(old_cfg.tz, c.tz) != 0;
  a.filter_days = old_cfg.filter_warn_days != c.filter_warn_days;
  a.permanent = old_cfg.ntm_permanent != c.ntm_permanent;
  a.wake = old_cfg.ntm_wake_s != c.ntm_wake_s;
  if (hasDisplay()) {
    a.lang = strcmp(old_screen.lang, r.screen.lang) != 0;
    configCopy(a.lang_code, sizeof(a.lang_code), r.screen.lang);
    a.brightness = old_screen.brightness != r.screen.brightness;
    a.brightness_value = r.screen.brightness;
    a.night_on = old_screen.night_on != r.screen.night_on;
    a.night_on_value = r.screen.night_on;
    a.night_window = old_screen.night_start != r.screen.night_start ||
                     old_screen.night_end != r.screen.night_end;
    a.night_start = r.screen.night_start;
    a.night_end = r.screen.night_end;
  }
  bool wifi_changed = old_cfg.wifi_on != c.wifi_on || strcmp(old_cfg.wifi_ssid, c.wifi_ssid) != 0 ||
                      strcmp(old_cfg.wifi_pass, c.wifi_pass) != 0;

  w.beginObject().flag("ok", true).flag("restart", r.answer_restart).flag("join", r.answer_join).endObject();
  sendJson(200, w);
  if (r.owe_restart) {
    Serial.println("Portal: settings saved, joining the Wi-Fi first, restart after it");
  } else {
    Serial.printf("Portal: settings saved%s\n",
                  r.answer_restart ? ", restarting" : r.answer_join ? ", joining the Wi-Fi" : "");
  }

  unsigned long now = millis();
  apply_ = a;
  apply_pending_ = true;
  restart_owed_ = r.owe_restart;
  ok_seen_ = false;
  if (r.answer_restart) {
    restartSoon(false);
  } else if (r.answer_join || wifi_changed) {
    // A join test, or Wi-Fi switched off / a name stored while off
    join_pending_ = r.answer_join;
    wifi_pending_ = !r.answer_join;
    join_from_ = now;
  }
}

bool Portal::joinRunning() {
  return join_pending_ || (wifi_ && wifi_->joinState() == WiFi::JOIN_TRYING);
}

JoinPhase Portal::joinPhase() {
  if (join_pending_ || !wifi_) return JOIN_PHASE_TRYING;
  switch (wifi_->joinState()) {
    case WiFi::JOIN_TRYING: return JOIN_PHASE_TRYING;
    case WiFi::JOIN_OK: return JOIN_PHASE_OK;
    case WiFi::JOIN_FAILED: return JOIN_PHASE_FAILED;
    default: return JOIN_PHASE_IDLE;
  }
}

// A save needed a restart but a join test came first (owedRestartDue())
void Portal::runOwedRestart(unsigned long now) {
  if (!restart_owed_ || restart_pending_) return;
  JoinPhase phase = joinPhase();
  if (phase != JOIN_PHASE_OK) {
    ok_seen_ = false;
  } else if (!ok_seen_) {
    ok_seen_ = true;
    ok_seen_at_ = now;
  }
  bool portal_open = wifi_ && wifi_->portalOpen();
  if (!owedRestartDue(phase, ok_seen_ ? (uint32_t)(now - ok_seen_at_) : 0, portal_open)) return;
  restart_owed_ = false;
  Serial.printf("Portal: join test %s - restarting for the saved settings\n",
                phase == JOIN_PHASE_OK ? "OK" : phase == JOIN_PHASE_FAILED ? "failed, setup Wi-Fi closed"
                                                                          : "not running, setup Wi-Fi closed");
  restartSoon(false);
}

void Portal::handleJoin() {
  if (!allow(false)) return;
  const char* state = "idle";
  char ip[16] = "";
  if (join_pending_) {
    state = "trying";   // the test starts in a moment
  } else if (wifi_) {
    switch (wifi_->joinState()) {
      case WiFi::JOIN_TRYING: state = "trying"; break;
      case WiFi::JOIN_OK:
        state = "ok";
        if (wifi_->isConnected()) ipText(::WiFi.localIP(), ip, sizeof(ip));
        break;
      case WiFi::JOIN_FAILED: state = "failed"; break;
      default: break;
    }
  }
  JsonWriter w(json_buf, sizeof(json_buf));
  w.beginObject().field("state", state).field("ip", ip).endObject();
  sendJson(200, w);
}

void Portal::handleRestart() {
  if (!allow(true)) return;
  sendOk();
  restartSoon(false);
}

void Portal::handleErase() {
  if (!allow(true)) return;
  sendOk();
  restartSoon(true);
}

// Bridge box on / off (rules: bridgeSwitch()); read at boot, so it restarts
void Portal::handleBridge() {
  if (!allow(true)) return;
  String on = server_->arg("on");
  // Not sent, or with a NUL byte in it (would be cut short): missing
  bool has_on = server_->hasArg("on") && on.length() == strlen(on.c_str());
  DeviceConfig next;
  if (!bridgeSwitch(hasDisplay(), config(), has_on ? on.c_str() : NULL, next)) {
    JsonWriter w(json_buf, sizeof(json_buf));
    w.beginObject().flag("ok", false).endObject();
    sendJson(400, w);
    return;
  }
  // Not configSave(): it takes the new value over even when the write failed
  if (!configSaveBridgeOff(next.bridge_off)) {
    JsonWriter w(json_buf, sizeof(json_buf));
    w.beginObject().flag("ok", false).key("errors").beginArray().endArray().endObject();
    sendJson(500, w);
    return;
  }
  sendOk();
  Serial.printf("Portal: bridge %s on the setup page\n", next.bridge_off ? "disabled" : "enabled");
  restartSoon(false);
}

// The setup page's Devices card: this device and the others heard on MQTT
void Portal::handleDevices() {
  if (!allow(false)) return;
  JsonWriter w(json_buf, sizeof(json_buf));
  if (presence_) {
    presence_->writeDevices(w);
  } else {
    w.beginObject().key("self").beginObject().endObject().key("others").beginArray().endArray().endObject();
  }
  sendJson(200, w);
}

// ---------------------------------------------------------------------------
// Web app (bridge only)
// ---------------------------------------------------------------------------

void Portal::handleApp() {
  if (captiveRedirect()) return;
  server_->sendHeader("Content-Encoding", "gzip");
  server_->sendHeader("Cache-Control", "no-store");
  server_->send_P(200, "text/html; charset=utf-8", (PGM_P)APP_PAGE_GZ, APP_PAGE_GZ_LEN);
}

void Portal::sendLive(const char* lang_code) {
  AppLive live;
  memset(&live, 0, sizeof(live));
  appFillLive(live, lang_code);
  JsonWriter w(json_buf, sizeof(json_buf));
  writeLiveJson(w, live);
  sendJson(200, w);
}

// Asked for every few seconds by an open page: not logged
void Portal::handleAppLive() {
  if (!allow(false)) return;
  sendLive(server_->arg("lang").c_str());
}

void Portal::handleAppPress() {
  if (!allow(true)) return;
  String b = server_->arg("b");
  String v = server_->arg("v");
  // Not sent, or with a NUL byte in it (would be cut short): missing
  bool has_b = server_->hasArg("b") && b.length() == strlen(b.c_str());
  bool has_v = server_->hasArg("v") && v.length() == strlen(v.c_str());
  AppPress p;
  if (!parseAppPress(has_b ? b.c_str() : NULL, has_v ? v.c_str() : NULL, &p)) {
    JsonWriter w(json_buf, sizeof(json_buf));
    w.beginObject().flag("ok", false).endObject();
    sendJson(400, w);
    return;
  }
  // (parsed: b is one of the five names, v of these two a known value)
  bool with_value = p.button == APP_MODE || p.button == APP_PROFILE;
  Serial.printf("Web app: %s%s%s\n", b.c_str(), with_value ? " " : "", with_value ? v.c_str() : "");
  appPress(p);
  sendLive(server_->arg("lang").c_str());   // not sent: "", the device's language
}

void Portal::restartSoon(bool erase) {
  if (!restart_pending_) restart_from_ = millis();
  restart_pending_ = true;
  erase_pending_ = erase_pending_ || erase;
  Serial.printf("Portal: restart in %lu ms%s\n", RESTART_DELAY_MS,
                erase_pending_ ? ", settings erased before it" : "");
}

// ---------------------------------------------------------------------------
// loop()
// ---------------------------------------------------------------------------

void Portal::runDns(unsigned long now) {
  bool want = wifi_ && wifi_->portalOpen() && (::WiFi.getMode() & WIFI_MODE_AP);
  if (want && !dns_running_) {
    if (dns_failed_at_ && now - dns_failed_at_ < DNS_RETRY_MS) return;
    IPAddress ap = ::WiFi.softAPIP();
    if ((uint32_t)ap != 0 && dns_.start(53, "*", ap)) {
      dns_running_ = true;
      dns_failed_at_ = 0;
      Serial.printf("Portal: captive DNS on, every name -> %s\n", ap.toString().c_str());
    } else {
      dns_failed_at_ = now ? now : 1;
    }
  } else if (!want && dns_running_) {
    dns_.stop();
    dns_running_ = false;
    Serial.println("Portal: captive DNS off");
  }
  if (dns_running_) dns_.processNextRequest();
}

void Portal::loop() {
  unsigned long now = millis();
  runDns(now);

  if (apply_pending_) {
    apply_pending_ = false;
    portalApplySettings(apply_);
  }
  // (a scan started just before waits: it would disturb the test)
  if ((join_pending_ || wifi_pending_) && now - join_from_ >= JOIN_DELAY_MS &&
      scan_state_ != SCAN_RUNNING) {
    join_pending_ = false;
    wifi_pending_ = false;
    if (wifi_) wifi_->applyConfig();   // join test, or radio off with Wi-Fi off
  }
  // Leaving: off the list of devices now, 1.5 s before the restart (the
  // empty retained payload gets out; MQTT stays down until the restart)
  if (restart_pending_ && presence_) presence_->leave();
  if (restart_pending_ && now - restart_from_ >= RESTART_DELAY_MS) {
    if (erase_pending_) configEraseAll();
    Serial.println("Portal: restarting");
    ESP.restart();
  }
  runOwedRestart(now);
  pollScan();
}

}  // namespace comfoair
