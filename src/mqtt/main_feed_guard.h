#ifndef MAIN_FEED_GUARD_H
#define MAIN_FEED_GUARD_H

#include <stdint.h>

// ============================================================================
// MainFeedGuard - keeps the remote client's main screen in step with the unit.
//
// The bridge publishes fan_speed, the two mode topics, the temperature
// profile and the filter days only when they change (retained). A client
// that misses one of those messages shows an old value until the next
// change. A restart repaired that, because it subscribed again and the
// broker sent the retained values. The guard does the same without a restart:
//
//  - REFRESH every REFRESH_INTERVAL_MS while connected: subscribe again to
//    the main-screen topics, the broker answers each with its retained value.
//    While a command of the client is in flight the refresh is postponed (the
//    broker may still hold the value from before the command), not skipped.
//  - RECONNECT when fan_speed was received on this connection and then
//    MAX_SILENT_REFRESHES refreshes in a row brought no fan_speed message:
//    the feed is dead, drop the connection (a reconnect subscribes again).
//    Never before the first fan_speed of a connection, so an empty broker or
//    a bridge that never published does not cause a reconnect loop.
//
// Header-only and free of Arduino dependencies (time is passed in), unsigned
// arithmetic so a millis() wrap is harmless.
// Host test: test/host/main_feed_guard_test.cpp
// ============================================================================

namespace comfoair {

class MainFeedGuard {
 public:
  static const unsigned long REFRESH_INTERVAL_MS = 60000;
  static const uint8_t MAX_SILENT_REFRESHES = 3;
  static const unsigned long REFRESH_ANSWER_WINDOW_MS = 3000;  // retained answers arrive in this time

  // What loop() must do now
  enum Action {
    NONE,
    REFRESH,    // subscribe again to the main-screen topics
    RECONNECT   // drop the MQTT connection
  };

  // A new MQTT connection: the first refresh is due one interval later
  void onConnected(unsigned long now) {
    connected_ = true;
    interval_start_ = now;
    fan_speed_seen_ = false;
    fan_speed_since_refresh_ = false;
    silent_refreshes_ = 0;
    refresh_sent_ = false;
  }

  void onDisconnected() {
    connected_ = false;
    refresh_sent_ = false;
  }

  // A fan_speed message arrived (live or as a refresh answer)
  void onFanSpeed(unsigned long now) {
    (void)now;
    fan_speed_seen_ = true;
    fan_speed_since_refresh_ = true;
  }

  Action tick(unsigned long now, bool connected, bool command_in_flight) {
    if (!connected || !connected_) return NONE;
    if (now - interval_start_ < REFRESH_INTERVAL_MS) return NONE;
    if (command_in_flight) return NONE;  // still due: sent once the command is through

    interval_start_ = now;
    if (fan_speed_seen_) {
      if (fan_speed_since_refresh_) {
        silent_refreshes_ = 0;
      } else if (++silent_refreshes_ >= MAX_SILENT_REFRESHES) {
        // Dead feed. The reconnect calls onConnected(); until then nothing
        // more is asked for.
        silent_refreshes_ = 0;
        fan_speed_seen_ = false;
        fan_speed_since_refresh_ = false;
        refresh_sent_ = false;
        return RECONNECT;
      }
    }
    fan_speed_since_refresh_ = false;
    refresh_sent_ = true;
    refresh_at_ = now;
    return REFRESH;
  }

  // True for a message that arrives shortly after the last REFRESH: most
  // likely the broker's retained answer, not a live update
  bool isRefreshAnswer(unsigned long now) const {
    return refresh_sent_ && now - refresh_at_ < REFRESH_ANSWER_WINDOW_MS;
  }

  uint8_t silentRefreshes() const { return silent_refreshes_; }

 private:
  bool connected_ = false;
  unsigned long interval_start_ = 0;     // last connect or refresh
  bool fan_speed_seen_ = false;          // on this connection
  bool fan_speed_since_refresh_ = false; // since the last refresh (or the connect)
  uint8_t silent_refreshes_ = 0;         // refreshes in a row without a fan_speed message
  bool refresh_sent_ = false;
  unsigned long refresh_at_ = 0;
};

}  // namespace comfoair

#endif
