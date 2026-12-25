#ifndef PORTAL_H
#define PORTAL_H

// Setup portal and web app (/app, bridge only) on the device's one web server (port 80, created in
// ota.cpp): the page at /setup, its JSON API (portal/README.md), the
// captive portal while the setup access point is open, and the checks that
// keep other websites out (the device has no login). Rules that need no
// hardware: portal_logic.h. Everything here runs in loop() context
// (WebServer handlers run inside OTA::loop()).

#include <Arduino.h>
#include <DNSServer.h>
#include "portal_logic.h"
#include "app_logic.h"

class WebServer;

namespace comfoair {

class WiFi;
class MQTT;
class TimeManager;
class ScreenManager;
class PresenceService;

// What a save changed that is applied while running. Applied by
// portalApplySettings() (main.cpp, owns the screen and its managers) from
// Portal::loop(), after the answer was sent. Headless-safe there.
struct PortalApply {
  bool tz;                    // config().tz -> TimeManager::applyTimeZone()
  bool filter_days;           // config().filter_warn_days -> warning sign
  bool permanent;             // config().ntm_permanent
  bool wake;                  // config().ntm_wake_s
  bool lang;
  char lang_code[3];
  bool brightness;
  uint8_t brightness_value;
  bool night_on;
  bool night_on_value;
  bool night_window;
  uint16_t night_start;
  uint16_t night_end;
};

// Defined in main.cpp
void portalApplySettings(const PortalApply& a);

// Web app (/app, bridge only), defined in main.cpp. Both run in a request
// handler: no waiting there.
// What the page shows now. lang_code: language of date and filter line, ""
// or unknown = the device's. The texts in out stay valid until the next call.
void appFillLive(AppLive& out, const char* lang_code);
// A press on the page, as the same press on the touch screen
void appPress(const AppPress& p);

class Portal {
 public:
  Portal();
  void begin(WiFi* wifi, MQTT* mqtt, TimeManager* time_mgr, ScreenManager* screen_mgr,
             PresenceService* presence);
  // Routes, header collection, captive answer; before server.begin()
  // (OTA::setup())
  void setup(WebServer& server);
  // Every loop(): captive DNS, the steps after an answer (apply, join test,
  // restart), the Wi-Fi scan
  void loop();

  // For the request being handled: Host (every /api/ request and every
  // POST) and X-Requested-With (every POST). allow() answers 403 when
  // refused; allowed() only decides (upload callback).
  bool allow(bool post);
  bool allowed(bool post);
  // Restart about 1.5 s from now (the answer is sent first); erase = all
  // saved settings removed just before it (configEraseAll())
  void restartSoon(bool erase);
  // GET under a foreign Host while the setup access point is open: 302 to
  // http://<access point>/setup sent (true). Also used for "/" (ota.cpp).
  bool captiveRedirect();

 private:
  enum ScanState { SCAN_IDLE, SCAN_RUNNING, SCAN_DONE };

  WebServer* server_;
  WiFi* wifi_;
  MQTT* mqtt_;
  TimeManager* time_;
  ScreenManager* screen_;
  PresenceService* presence_;

  DNSServer dns_;
  bool dns_running_;
  unsigned long dns_failed_at_;

  bool apply_pending_;
  PortalApply apply_;
  bool join_pending_;
  bool wifi_pending_;          // Wi-Fi settings changed without a join (Wi-Fi off)
  unsigned long join_from_;
  bool restart_pending_;
  bool erase_pending_;
  unsigned long restart_from_;
  // A save needed a restart, its join test runs first (RAM only)
  bool restart_owed_;
  bool ok_seen_;               // the join test was seen OK (for the 5 s)
  unsigned long ok_seen_at_;

  ScanState scan_state_;
  unsigned long scan_started_;
  portal::ScanList nets_;

  void handlePage();
  void handleState();
  void handleScanStart();
  void handleScanResult();
  void handleSave();
  void handleJoin();
  void handleRestart();
  void handleErase();
  void handleBridge();
  void handleDevices();
  void handleNotFound();
  // Web app
  void handleApp();
  void handleAppLive();
  void handleAppPress();
  void sendLive(const char* lang_code);

  void hostAddresses(char* sta, size_t sta_size, char* ap, size_t ap_size);
  void sendJson(int code, const portal::JsonWriter& w);
  void sendOk();
  void pollScan();
  void runDns(unsigned long now);
  bool joinRunning();          // join test scheduled or trying
  portal::JoinPhase joinPhase();
  void runOwedRestart(unsigned long now);
};

}  // namespace comfoair

#endif
