#ifndef COMFOWIFI_H
#define COMFOWIFI_H

#include <WiFi.h>
#include "net_policy.h"

// Station (home Wi-Fi) and setup access point (portal). Never waits: setup()
// returns at once, loop() runs the steps. The Wi-Fi event handler only copies
// values (it runs in the event task); everything else, logging included,
// happens in loop(). Rules of the access point: net_policy.h. All public
// functions are for loop() context (main task) only.

namespace comfoair {
  class WiFi {
    public:
      enum JoinState { JOIN_IDLE, JOIN_TRYING, JOIN_OK, JOIN_FAILED };

      WiFi();
      void setup();
      void loop();
      bool isConnected();               // station has an IP address
      void updateWiFiIcon();
      // Level of the Wi-Fi icon (wifiIconLevel(): -1 not connected, 0-3
      // arcs), kept up to date without a display too
      int iconLevel() const { return signal_level; }
      int8_t getSignalStrength();       // Returns RSSI in dBm

      // Wi-Fi switch of the settings (config().wifi_on)
      bool isEnabled();
      // Refused (false) in client mode and on a board without a display.
      // Applies at once and saves wifi_on with configSave().
      bool setEnabled(bool on);

      // The Wi-Fi name / password in config() changed: reconnect with them
      // and start a join test (no test while Wi-Fi is off or no name is set)
      void applyConfig();
      // A join test fails after 20 s without an IP address, or on a
      // wrong-password / network-not-found reason; the result is kept until
      // the next applyConfig()
      JoinState joinState();

      // START (true) / STOP (false) of the NETWORK screen (rules 2 and 6)
      void requestPortal(bool open);
      bool portalOpen();
      NetPolicy::Reason portalReason();
      uint32_t portalSecondsLeft();     // 0 = no limit
      int portalClients();              // phones on the access point
      const char* apName();             // "ComfoSense-XXXX"
      const char* apPassword();         // "" until the radio was started once (screen board)
      // Address of the access point as text into out ("192.168.4.1" while it is not up)
      void apAddress(char* out, size_t size);

      // The station has an IP address or the access point is up: a web
      // server can serve
      bool networkUp();
      // The Wi-Fi driver runs (station and / or access point)
      bool radioOn();

    private:
      enum Radio { RADIO_OFF, RADIO_STA, RADIO_AP_STA };
      enum Fallback { FB_IDLE, FB_RADIO_OFF };

      NetPolicy policy;
      Radio radio;
      bool sta_begun;                   // begin() called since the station was last started / stopped
      bool connected;
      bool ap_up;
      int ap_clients;
      bool may_retry;                   // rule 4, as of the last step()
      bool icon_dirty;
      unsigned long radio_failed_at;
      bool radio_failed;

      unsigned long last_client_poll;
      unsigned long connection_lost_time;   // start of the 2-minute wait of the fallback
      unsigned long down_since;             // station not connected since
      unsigned long last_reconnect_attempt;
      int reconnect_attempts;
      Fallback fallback;
      unsigned long fallback_at;
      int signal_level;                 // shown on the icon: -1 not connected, 0-3 arcs
      unsigned long last_signal_check;
      unsigned long last_rssi_log;

      JoinState join_state;
      unsigned long join_start;
      int join_handshake_fails;
      int join_not_found;
      bool join_seen_down;              // station seen not connected since the test started

      // Disconnect reasons, logged at most once a minute per reason
      uint8_t logged_reason;
      unsigned long logged_reason_at;
      int reason_repeats;

      char ap_name[20];
      char ap_pass[12];

      // Mailbox of the event task (portENTER_CRITICAL in wifi.cpp)
      volatile uint32_t ev_disconnects;
      volatile uint8_t ev_last_reason;
      volatile bool ev_auth_fail;
      volatile uint8_t ev_handshake_fails;
      volatile uint8_t ev_not_found;

      static const unsigned long CLIENT_POLL_INTERVAL = 1000;        // phones on the access point
      static const unsigned long RECONNECT_INTERVAL = 30000;         // Manual reconnect interval (30 seconds)
      static const unsigned long MANUAL_RECONNECT_THRESHOLD = 120000; // Try manual reconnect after 2 minutes of auto-reconnect failure
      static const unsigned long FALLBACK_OFF_MS = 1000;             // radio off this long during a manual reconnect
      static const unsigned long SIGNAL_CHECK_INTERVAL = 5000;       // Re-read the RSSI for the icon every 5 seconds while connected
      static const unsigned long JOIN_TIMEOUT = 20000;
      static const unsigned long REASON_LOG_INTERVAL = 60000;

      void onWiFiEvent(WiFiEvent_t event, WiFiEventInfo_t info);
      void step(unsigned long now);
      void readEvents(unsigned long now);
      void applyRadio(unsigned long now);
      void radioSettings();
      void startStation();
      void ensureApPassword();
      void setAutoReconnect(bool on);
      void runFallback(unsigned long now);
      void logConnectionStats();
  };
}
#endif
