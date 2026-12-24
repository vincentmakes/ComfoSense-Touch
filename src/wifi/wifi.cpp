#include "../config/config_store.h"
#include <WiFi.h>
#include <esp_system.h>
#include <esp_mac.h>
#include "wifi.h"
#include "wifi_signal.h"
#include "device_name.h"
#include "../ui/GUI.h"
#include "../board_config.h"  // For hasDisplay()

#include "../serial_logger.h"
#define Serial LogSerial

namespace comfoair {

  // Mailbox between the Wi-Fi event task and loop()
  static portMUX_TYPE ev_mux = portMUX_INITIALIZER_UNLOCKED;

  // Fixed password of the access point of a board without a display (it is
  // in the documentation: nobody could read one made up on the device)
  static const char AP_PASS_NO_DISPLAY[] = "comfosense";
  // Letters of a made-up password: no I, O, 0, 1
  static const char AP_PASS_ALPHABET[] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";

  static const char* reasonText(NetPolicy::Reason r) {
    switch (r) {
      case NetPolicy::REASON_UNCONFIGURED: return "not configured";
      case NetPolicy::REASON_USER: return "opened on the screen";
      case NetPolicy::REASON_NO_WIFI: return "no Wi-Fi for 3 minutes";
      default: return "-";
    }
  }

  // A stored password as made by ensureApPassword(): XXXX-XXXX
  static bool apPassValid(const char* p) {
    if (strlen(p) != 9 || p[4] != '-') return false;
    for (int i = 0; i < 9; i++) {
      if (i == 4) continue;
      if (!strchr(AP_PASS_ALPHABET, p[i])) return false;
    }
    return true;
  }

  WiFi::WiFi() : radio(RADIO_OFF),
                 sta_begun(false),
                 connected(false),
                 ap_up(false),
                 ap_clients(0),
                 may_retry(false),
                 icon_dirty(false),
                 radio_failed_at(0),
                 radio_failed(false),
                 last_client_poll(0),
                 connection_lost_time(0),
                 down_since(0),
                 last_reconnect_attempt(0),
                 reconnect_attempts(0),
                 fallback(FB_IDLE),
                 fallback_at(0),
                 signal_level(WIFI_LEVEL_NONE),
                 last_signal_check(0),
                 last_rssi_log(0),
                 join_state(JOIN_IDLE),
                 join_start(0),
                 join_handshake_fails(0),
                 join_not_found(0),
                 join_seen_down(false),
                 logged_reason(0),
                 logged_reason_at(0),
                 reason_repeats(0),
                 ev_disconnects(0),
                 ev_last_reason(0),
                 ev_auth_fail(false),
                 ev_handshake_fails(0),
                 ev_not_found(0) {
    ap_name[0] = '\0';
    ap_pass[0] = '\0';
  }

  // A Wi-Fi name is set and Wi-Fi is switched on in the settings
  static bool wifiWanted() {
    return config().wifi_on && config().wifi_ssid[0] != '\0';
  }

  void WiFi::setup() {
    Serial.println();

    // Name from the last two bytes of the station MAC (device_name.h: the
    // same code as the host name of a remote client, here in upper case)
    snprintf(ap_name, sizeof(ap_name), "ComfoSense-%s", deviceId());
    for (char* p = ap_name + 11; *p; p++) *p = (char)toupper((unsigned char)*p);
    if (hasDisplay()) {
      if (!apPassLoad(ap_pass, sizeof(ap_pass)) || !apPassValid(ap_pass)) {
        ap_pass[0] = '\0';   // made with esp_random() once the radio runs
      }
    } else {
      strncpy(ap_pass, AP_PASS_NO_DISPLAY, sizeof(ap_pass) - 1);
      ap_pass[sizeof(ap_pass) - 1] = '\0';
    }

    ::WiFi.onEvent([this](WiFiEvent_t event, WiFiEventInfo_t info) {
      this->onWiFiEvent(event, info);
    });
    ::WiFi.persistent(false);           // Don't save WiFi config to flash (reduces wear)
    ::WiFi.setAutoReconnect(false);     // set from the policy in step()
    // Name in the router's list (DHCP): comfosense-bridge / comfosense-<code>.
    // Set before the radio starts: the core hands it over when the station starts.
    ::WiFi.setHostname(deviceHostName());
    Serial.printf("WiFi: Host name %s (%s)\n", deviceHostName(), deviceMdnsName());

    if (!config().wifi_on) {
      Serial.println("WiFi: Switched off in the settings");
    } else if (!config().wifi_ssid[0]) {
      Serial.println("WiFi: No Wi-Fi name set");
    } else {
      Serial.printf("WiFi: Connecting to %s in the background\n", config().wifi_ssid);
    }
    connection_lost_time = millis();
    down_since = connection_lost_time;

    // Starts the radio as the policy wants it (no waiting)
    step(millis());
  }

  // Event task: copy, never log, never touch LVGL
  void WiFi::onWiFiEvent(WiFiEvent_t event, WiFiEventInfo_t info) {
    if (event != ARDUINO_EVENT_WIFI_STA_DISCONNECTED) return;
    uint8_t reason = info.wifi_sta_disconnected.reason;
    portENTER_CRITICAL(&ev_mux);
    ev_disconnects = ev_disconnects + 1;
    ev_last_reason = reason;
    if (reason == WIFI_REASON_AUTH_FAIL) ev_auth_fail = true;
    if (reason == WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT || reason == WIFI_REASON_HANDSHAKE_TIMEOUT) {
      if (ev_handshake_fails < 255) ev_handshake_fails = ev_handshake_fails + 1;
    }
    if (reason == WIFI_REASON_NO_AP_FOUND && ev_not_found < 255) ev_not_found = ev_not_found + 1;
    portEXIT_CRITICAL(&ev_mux);
  }

  void WiFi::readEvents(unsigned long now) {
    portENTER_CRITICAL(&ev_mux);
    uint32_t disconnects = ev_disconnects;
    uint8_t reason = ev_last_reason;
    bool auth_fail = ev_auth_fail;
    uint8_t handshake = ev_handshake_fails;
    uint8_t not_found = ev_not_found;
    ev_disconnects = 0;
    ev_auth_fail = false;
    ev_handshake_fails = 0;
    ev_not_found = 0;
    portEXIT_CRITICAL(&ev_mux);

    if (disconnects == 0) return;

    // Our own disconnect (ASSOC_LEAVE) is not news. The others at most once
    // a minute per reason: with the router off, the station retries every
    // few seconds.
    if (reason != WIFI_REASON_ASSOC_LEAVE) {
      if (reason != logged_reason || now - logged_reason_at >= REASON_LOG_INTERVAL) {
        if (reason_repeats > 0) {
          Serial.printf("WiFi: (reason %u repeated %d times)\n", logged_reason, reason_repeats);
        }
        Serial.printf("WiFi: Disconnected (reason %u - %s)\n", reason,
                      ::WiFi.disconnectReasonName((wifi_err_reason_t)reason));
        logged_reason = reason;
        logged_reason_at = now;
        reason_repeats = (int)disconnects - 1;
      } else {
        reason_repeats += (int)disconnects;
      }
    }

    if (join_state == JOIN_TRYING) {
      join_handshake_fails += handshake;
      join_not_found += not_found;
      const char* why = nullptr;
      if (auth_fail || join_handshake_fails >= 2) why = "wrong password?";
      else if (join_not_found >= 2) why = "network not found";
      if (why) {
        join_state = JOIN_FAILED;
        Serial.printf("WiFi: Join test with %s FAILED (%s)\n", config().wifi_ssid, why);
      }
    }
  }

  void WiFi::radioSettings() {
    ::WiFi.setSleep(false);             // Disable WiFi sleep for better reliability
    ::WiFi.setTxPower(WIFI_POWER_19_5dBm);  // Maximum power for better range
  }

  void WiFi::ensureApPassword() {
    if (ap_pass[0]) return;
    // Only now: esp_random() is a true random source while the radio runs
    for (int i = 0; i < 9; i++) {
      ap_pass[i] = (i == 4) ? '-' : AP_PASS_ALPHABET[esp_random() % (sizeof(AP_PASS_ALPHABET) - 1)];
    }
    ap_pass[9] = '\0';
    bool saved = apPassSave(ap_pass);
    Serial.printf("WiFi: Setup access point password made%s\n",
                  saved ? " and saved" : " (NOT saved: NVS write failed)");
  }

  void WiFi::startStation() {
    ::WiFi.begin(config().wifi_ssid, config().wifi_pass);
    sta_begun = true;
  }

  void WiFi::setAutoReconnect(bool on) {
    ::WiFi.setAutoReconnect(on);        // a flag of the core, read on the next disconnect
  }

  void WiFi::applyRadio(unsigned long now) {
    if (fallback != FB_IDLE) return;    // held off by a manual reconnect
    if (radio_failed && now - radio_failed_at < 5000) return;
    radio_failed = false;

    Radio want = policy.apWanted() ? RADIO_AP_STA : policy.staWanted() ? RADIO_STA : RADIO_OFF;
    if (want != radio) {
      bool ok = true;
      if (want == RADIO_AP_STA) {
        // Station interface stays on: a scan is possible
        ok = ::WiFi.mode(WIFI_AP_STA);
        if (ok) {
          radioSettings();
          ensureApPassword();
          ok = ::WiFi.softAP(ap_name, ap_pass);
          ap_up = ok;
          if (ok) {
            Serial.printf("WiFi: Setup access point %s open (%s), address %s\n", ap_name,
                          reasonText(policy.reason()), ::WiFi.softAPIP().toString().c_str());
          }
        }
      } else if (want == RADIO_STA) {
        if (radio == RADIO_AP_STA) {
          ::WiFi.softAPdisconnect(true);   // AP off, station kept (its return value is unreliable)
          ok = (::WiFi.getMode() == WIFI_MODE_STA);
          Serial.println("WiFi: Setup access point closed");
        } else {
          ok = ::WiFi.mode(WIFI_STA);
          if (ok) radioSettings();
        }
        ap_up = false;
        ap_clients = 0;
      } else {
        setAutoReconnect(false);
        ok = ::WiFi.mode(WIFI_OFF);
        if (radio == RADIO_AP_STA) Serial.println("WiFi: Setup access point closed");
        Serial.println("WiFi: Radio off");
        ap_up = false;
        ap_clients = 0;
        sta_begun = false;
      }
      if (!ok) {
        Serial.printf("WiFi: Could not switch the radio (mode %d) - trying again in 5 s\n", (int)want);
        radio_failed = true;
        radio_failed_at = now;
        return;
      }
      if (radio == RADIO_OFF) sta_begun = false;   // driver (re)started: no station settings
      radio = want;
    }

    if (radio == RADIO_OFF) return;
    // During a join test the new begin() waits until the old connection is
    // reported down (begin() with unchanged settings is a no-op while the
    // core still says connected)
    if (policy.staWanted() && !sta_begun && (join_state != JOIN_TRYING || join_seen_down)) {
      Serial.printf("WiFi: Connecting to %s\n", config().wifi_ssid);
      startStation();
      connection_lost_time = now;
    } else if (!policy.staWanted() && sta_begun) {
      setAutoReconnect(false);
      ::WiFi.disconnect(false, true);   // station off its network, settings cleared
      sta_begun = false;
      Serial.println("WiFi: Station stopped");
    }
  }

  // The 2-minute fallback in case the core's auto-reconnect is stuck: steps,
  // never a delay()
  void WiFi::runFallback(unsigned long now) {
    if (fallback == FB_RADIO_OFF) {
      if (now - fallback_at >= FALLBACK_OFF_MS) {
        fallback = FB_IDLE;
        applyRadio(now);                // radio back on, station begins again
      }
      return;
    }
    if (connected || !may_retry || radio == RADIO_OFF || !sta_begun) return;
    if (now - connection_lost_time < MANUAL_RECONNECT_THRESHOLD) return;
    if (now - last_reconnect_attempt < RECONNECT_INTERVAL) return;

    reconnect_attempts++;
    Serial.printf("WiFi: Manual reconnection attempt #%d (auto-reconnect may be stuck), down for %lu s\n",
                  reconnect_attempts, (now - down_since) / 1000);
    last_reconnect_attempt = now;
    connection_lost_time = now;         // next attempt after another 2 minutes
    if (ap_up) {
      // Keep the access point: reconnect the station only
      ::WiFi.disconnect(false, false);
      startStation();
    } else {
      // Full reset: radio off for a second, then on again (applyRadio())
      setAutoReconnect(false);
      ::WiFi.mode(WIFI_OFF);
      radio = RADIO_OFF;
      sta_begun = false;
      fallback = FB_RADIO_OFF;
      fallback_at = now;
    }
  }

  void WiFi::step(unsigned long now) {
    readEvents(now);

    // Station state (the core's status, set in its own event handler)
    bool c = radio != RADIO_OFF && ::WiFi.status() == WL_CONNECTED;
    if (c != connected) {
      connected = c;
      icon_dirty = true;
      if (c) {
        logConnectionStats();
        reconnect_attempts = 0;
      } else {
        connection_lost_time = now;
        down_since = now;
        if (radio == RADIO_OFF || !wifiWanted()) {
          Serial.println("WiFi: Disconnected (Wi-Fi off)");
        } else if (join_state == JOIN_TRYING) {
          Serial.println("WiFi: Disconnected for the join test");
        } else {
          Serial.println("WiFi: Connection lost - reconnecting in the background");
        }
      }
    }

    // Phones on the access point
    if (!ap_up) {
      ap_clients = 0;
    } else if (now - last_client_poll >= CLIENT_POLL_INTERVAL) {
      last_client_poll = now;
      int n = ::WiFi.softAPgetStationNum();
      if (n != ap_clients) {
        Serial.printf("WiFi: %d phone(s) on the setup access point\n", n);
        ap_clients = n;
      }
    }

    // Join test: only a connection made after applyConfig() counts (the
    // station is dropped there; until the core reports it down, `connected`
    // is still the old network)
    if (join_state == JOIN_TRYING && !connected) join_seen_down = true;
    if (join_state == JOIN_FAILED && connected && join_seen_down) {
      // Connected after all with the same settings (slow DHCP, router back)
      join_state = JOIN_OK;
      Serial.printf("WiFi: Join test with %s OK after all\n", config().wifi_ssid);
    }
    if (join_state == JOIN_TRYING) {
      if (connected && join_seen_down) {
        join_state = JOIN_OK;
        Serial.printf("WiFi: Join test with %s OK\n", config().wifi_ssid);
      } else if (now - join_start >= JOIN_TIMEOUT) {
        join_state = JOIN_FAILED;
        Serial.printf("WiFi: Join test with %s FAILED (no address after %lu s)\n",
                      config().wifi_ssid, JOIN_TIMEOUT / 1000);
      }
    }

    NetPolicy::Inputs in;
    in.configured = config().configured;
    in.wifi_on = config().wifi_on;
    in.ssid_set = config().wifi_ssid[0] != '\0';
    in.has_display = hasDisplay();
    in.sta_connected = connected;
    in.ap_clients = ap_clients;
    in.join_trying = join_state == JOIN_TRYING;
    policy.tick((uint32_t)now, in);

    bool begun_before = sta_begun;
    applyRadio(now);

    // Rule 4: no retries of the home Wi-Fi while a phone is on the portal
    bool retry = policy.staMayRetry();
    if (retry != may_retry && policy.portalOpen() && policy.staWanted()) {
      Serial.println(retry ? "WiFi: Home Wi-Fi retries resumed"
                           : "WiFi: Home Wi-Fi retries paused (a phone is on the setup access point)");
    }
    setAutoReconnect(retry);
    if (retry && !may_retry && begun_before && sta_begun && !connected && radio != RADIO_OFF) {
      // Retries were paused (rule 4); the core only retries on a
      // disconnect: start an attempt now
      ::WiFi.disconnect(false, false);
      startStation();
      connection_lost_time = now;
    }
    may_retry = retry;

    runFallback(now);
  }

  void WiFi::loop() {
    unsigned long now = millis();
    step(now);

    // Signal strength on the icon (the level only changes the display when
    // it crosses a threshold, see wifi_signal.h)
    if (icon_dirty || (connected && now - last_signal_check >= SIGNAL_CHECK_INTERVAL)) {
      icon_dirty = false;
      last_signal_check = now;
      updateWiFiIcon();
    }

    // Connected - log a weak signal every 30 seconds
    if (connected && now - last_rssi_log >= 30000) {
      int8_t rssi = getSignalStrength();
      if (rssi < -80) {
        Serial.printf("WiFi: Warning - weak signal: %d dBm\n", rssi);
      }
      last_rssi_log = now;
    }
  }

  bool WiFi::isConnected() {
    return connected;
  }

  bool WiFi::isEnabled() {
    return config().wifi_on;
  }

  bool WiFi::setEnabled(bool on) {
    if (clientMode() || !hasDisplay()) {
      Serial.println("WiFi: Wi-Fi cannot be switched off on this device");
      return false;
    }
    if (config().wifi_on != on) {
      DeviceConfig c = config();
      c.wifi_on = on;
      configSave(c);                    // config() is updated even if NVS fails
      Serial.printf("WiFi: Switched %s\n", on ? "on" : "off");
    }
    step(millis());
    return true;
  }

  void WiFi::applyConfig() {
    unsigned long now = millis();
    readEvents(now);                    // reasons from before the test do not count
    join_handshake_fails = 0;
    join_not_found = 0;
    reconnect_attempts = 0;
    last_reconnect_attempt = now;
    // Drop the station on purpose, so unchanged settings are really tested
    // too. Its own disconnect (ASSOC_LEAVE) is not counted as a failure.
    if (radio != RADIO_OFF && sta_begun) {
      setAutoReconnect(false);
      ::WiFi.disconnect(false, false);
    }
    sta_begun = false;                  // step() begins with the new name / password
    if (!wifiWanted()) {
      join_state = JOIN_IDLE;           // nothing to join
    } else {
      join_state = JOIN_TRYING;
      join_start = now;
      join_seen_down = !connected;
      Serial.printf("WiFi: Join test with %s started\n", config().wifi_ssid);
    }
    step(now);
  }

  WiFi::JoinState WiFi::joinState() {
    return join_state;
  }

  void WiFi::requestPortal(bool open) {
    if (open) {
      policy.requestOpen((uint32_t)millis());
    } else {
      policy.requestClose();
    }
    step(millis());
  }

  bool WiFi::portalOpen() { return policy.portalOpen(); }
  NetPolicy::Reason WiFi::portalReason() { return policy.reason(); }
  uint32_t WiFi::portalSecondsLeft() { return policy.secondsLeft(); }
  int WiFi::portalClients() { return ap_clients; }
  const char* WiFi::apName() { return ap_name; }
  const char* WiFi::apPassword() { return ap_pass; }
  void WiFi::apAddress(char* out, size_t size) {
    if (!out || size == 0) return;
    IPAddress ip = ap_up ? ::WiFi.softAPIP() : IPAddress(192, 168, 4, 1);
    snprintf(out, size, "%u.%u.%u.%u", ip[0], ip[1], ip[2], ip[3]);
  }
  bool WiFi::networkUp() { return connected || ap_up; }
  bool WiFi::radioOn() { return radio != RADIO_OFF; }

  int8_t WiFi::getSignalStrength() {
    if (!connected) {
      return -100;  // Return very weak signal if not connected
    }
    return ::WiFi.RSSI();  // Returns signal strength in dBm
  }

  void WiFi::logConnectionStats() {
    Serial.println("================================================");
    Serial.println("WiFi: CONNECTION ESTABLISHED");
    Serial.println("================================================");
    Serial.print("  IP Address:    ");
    Serial.println(::WiFi.localIP());
    Serial.print("  Gateway:       ");
    Serial.println(::WiFi.gatewayIP());
    Serial.print("  Subnet Mask:   ");
    Serial.println(::WiFi.subnetMask());
    Serial.print("  MAC Address:   ");
    Serial.println(::WiFi.macAddress());

    int8_t rssi = ::WiFi.RSSI();
    Serial.print("  Signal (RSSI): ");
    Serial.print(rssi);
    Serial.print(" dBm");

    // Signal quality interpretation
    if (rssi >= -50) {
      Serial.println(" (Excellent)");
    } else if (rssi >= -60) {
      Serial.println(" (Good)");
    } else if (rssi >= -70) {
      Serial.println(" (Fair)");
    } else if (rssi >= -80) {
      Serial.println(" (Weak)");
    } else {
      Serial.println(" (Very Weak - expect issues)");
    }

    Serial.print("  Channel:       ");
    Serial.println(::WiFi.channel());

    if (reconnect_attempts > 0) {
      unsigned long downtime = (millis() - down_since) / 1000;
      Serial.printf("  Reconnected after %d attempts (%lu seconds)\n",
                    reconnect_attempts, downtime);
    }

    Serial.println("================================================");
  }

  // loop() context only (LVGL)
  void WiFi::updateWiFiIcon() {
    // Dot and 0-3 arcs lit from the RSSI, all dim while not connected
    signal_level = wifiIconLevel(connected, connected ? ::WiFi.RSSI() : 0, signal_level);

    // CRITICAL: Only update display if it exists (prevents crash on headless
    // boards; the web app reads the level there, iconLevel())
    if (!hasDisplay()) {
      return;
    }
    if (GUI_set_wifi_level(signal_level)) {
      GUI_request_display_refresh();
    }
  }

}
