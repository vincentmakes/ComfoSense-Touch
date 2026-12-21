#ifndef NET_POLICY_H
#define NET_POLICY_H

// When the setup access point (portal) is open and when the station may try
// the home Wi-Fi. Plain C++11, no Arduino: host-tested in
// test/host/net_policy_test.cpp. Driven by WiFi::loop() with tick(); all time
// arithmetic is on uint32_t differences, so millis() may wrap.
//
// Rules (numbers as in CLAUDE.md, "Settings, network and time"):
//  1. Not configured at boot: open at once, reason UNCONFIGURED, no time
//     limit, not closed by requestClose(). Once configured turns true while
//     it is open (the portal saved), it goes on as a USER portal (rule 2),
//     timer started at that moment.
//  2. requestOpen(): reason USER. Closed by requestClose(), or after 600 s
//     without a phone on the access point (restarted from the last moment a
//     phone was connected).
//  3. Board without a display, a Wi-Fi name set, station not connected for
//     180 s in a row (from boot or from the loss): reason NO_WIFI, no limit.
//  4. Open with a phone connected: the station does not retry the home
//     Wi-Fi (retries make the access point drop phones), except while a join
//     test runs.
//  5. The station connects while open (a transition): closed 60 s later, for
//     every reason; a drop within the 60 s keeps it open.
//  6. requestOpen() while open: ignored. requestClose(): USER only.
//  7. Radio: access point = open; station = wifi_on && ssid_set; neither =
//     radio off.

#include <stdint.h>

namespace comfoair {

class NetPolicy {
 public:
  enum Reason { REASON_NONE = 0, REASON_UNCONFIGURED, REASON_USER, REASON_NO_WIFI };

  struct Inputs {
    bool configured;
    bool wifi_on;
    bool ssid_set;
    bool has_display;
    bool sta_connected;
    int ap_clients;       // phones on the access point
    bool join_trying;     // a join test runs (WiFi::applyConfig())
  };

  static const uint32_t USER_IDLE_MS = 600000;       // rule 2
  static const uint32_t NO_WIFI_AFTER_MS = 180000;   // rule 3
  static const uint32_t CLOSE_AFTER_JOIN_MS = 60000; // rule 5

  NetPolicy()
      : started_(false), open_(false), reason_(REASON_NONE), idle_since_(0),
        close_pending_(false), close_from_(0), prev_sta_(false), down_since_(0),
        now_(0), sta_wanted_(false), may_retry_(false) {}

  void tick(uint32_t now, const Inputs& in) {
    now_ = now;
    sta_wanted_ = in.wifi_on && in.ssid_set;

    if (!started_) {
      started_ = true;
      prev_sta_ = in.sta_connected;
      down_since_ = now;
      if (!in.configured) open(REASON_UNCONFIGURED, now);   // rule 1
    }

    bool joined = in.sta_connected && !prev_sta_;
    bool dropped = !in.sta_connected && prev_sta_;
    prev_sta_ = in.sta_connected;
    if (dropped) down_since_ = now;

    if (open_) {
      // Rule 1: the portal saved the settings
      if (reason_ == REASON_UNCONFIGURED && in.configured) {
        reason_ = REASON_USER;
        idle_since_ = now;
      }
      // Rule 2: a phone on the access point restarts the timer
      if (in.ap_clients > 0) idle_since_ = now;
      // Rule 5
      if (joined) {
        close_pending_ = true;
        close_from_ = now;
      } else if (dropped) {
        close_pending_ = false;
      }
      if (close_pending_ && now - close_from_ >= CLOSE_AFTER_JOIN_MS) {
        close();
      } else if (reason_ == REASON_USER && now - idle_since_ >= USER_IDLE_MS) {
        close();
      }
    } else if (!in.has_display && in.ssid_set && !in.sta_connected &&
               now - down_since_ >= NO_WIFI_AFTER_MS) {
      open(REASON_NO_WIFI, now);   // rule 3
    }

    // Rule 4
    may_retry_ = sta_wanted_ && (!open_ || in.ap_clients <= 0 || in.join_trying);
  }

  // Rule 2 / 6 (the NETWORK screen's START)
  void requestOpen(uint32_t now) {
    if (open_) return;
    open(REASON_USER, now);
  }

  // Rule 6 (STOP): closes only a USER portal
  void requestClose() {
    if (open_ && reason_ == REASON_USER) close();
  }

  bool portalOpen() const { return open_; }
  Reason reason() const { return open_ ? reason_ : REASON_NONE; }

  // Seconds until the portal closes on its own, rounded up; 0 = no limit
  // (or closed). As of the last tick().
  uint32_t secondsLeft() const {
    if (!open_) return 0;
    bool limited = false;
    uint32_t left_ms = 0;
    if (reason_ == REASON_USER) {
      uint32_t idle = now_ - idle_since_;
      left_ms = idle >= USER_IDLE_MS ? 0 : USER_IDLE_MS - idle;
      limited = true;
    }
    if (close_pending_) {
      uint32_t since = now_ - close_from_;
      uint32_t left = since >= CLOSE_AFTER_JOIN_MS ? 0 : CLOSE_AFTER_JOIN_MS - since;
      if (!limited || left < left_ms) left_ms = left;
      limited = true;
    }
    if (!limited) return 0;
    uint32_t s = (left_ms + 999) / 1000;
    return s == 0 ? 1 : s;
  }

  // Rule 7
  bool apWanted() const { return open_; }
  bool staWanted() const { return sta_wanted_; }
  // Rule 4: the station may (re)try the home Wi-Fi
  bool staMayRetry() const { return may_retry_; }

 private:
  void open(Reason r, uint32_t now) {
    open_ = true;
    reason_ = r;
    idle_since_ = now;
    close_pending_ = false;
  }

  void close() {
    open_ = false;
    reason_ = REASON_NONE;
    close_pending_ = false;
    // Rule 3 counts again from the moment it closed
    down_since_ = now_;
  }

  bool started_;
  bool open_;
  Reason reason_;
  uint32_t idle_since_;     // rule 2: last moment a phone was connected (or opened)
  bool close_pending_;      // rule 5
  uint32_t close_from_;
  bool prev_sta_;
  uint32_t down_since_;     // rule 3: station not connected since
  uint32_t now_;
  bool sta_wanted_;
  bool may_retry_;
};

} // namespace comfoair

#endif
