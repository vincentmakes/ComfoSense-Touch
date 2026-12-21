#ifndef MQTT_H
#define MQTT_H

#include <inttypes.h>
#include <PubSubClient.h>
#include <map>

namespace comfoair {
  class MQTT {
    public:
      // Subscription groups. A group that is not active is not subscribed and
      // its late messages are dropped. GROUP_PERFORMANCE starts inactive (the
      // remote client's performance topics, only while that page is shown).
      // GROUP_DEVICES: "<prefix>/devices/+", the list of devices (always on).
      enum Group : uint8_t {
        GROUP_MAIN = 0,
        GROUP_PERFORMANCE = 1,
        GROUP_DEVICES = 2,
        GROUP_COUNT
      };

      MQTT();
      // No copies: the PubSubClient inside owns a buffer it frees itself
      MQTT(const MQTT&) = delete;
      MQTT& operator=(const MQTT&) = delete;
      // quiet: received messages are not logged (high-traffic topics).
      // A topic ending in "/+" also takes the messages of every topic one
      // level below it (only when no subscription has that exact topic).
      void subscribeTo(const char* topic, MQTT_CALLBACK_SIGNATURE,
                       Group group = GROUP_MAIN, bool quiet = false);
      void setup();
      void loop();
      void writeToTopic(const char* topic, const char* payload, bool retained = false);
      bool isConnected() { return client.connected(); }  // socket state, sends nothing

      // Subscribe / unsubscribe the group's topics. Returns true if the state changed.
      bool setGroupActive(Group group, bool active);
      bool isGroupActive(Group group) const { return group < GROUP_COUNT && group_active[group]; }
      // SUBSCRIBE again, so the broker re-sends the retained values. Returns
      // the number of SUBSCRIBE packets written.
      int refreshTopics(const char* const* topics, size_t count);
      // Drop the connection; loop() connects and subscribes again at once
      void reconnect();
      uint32_t connectCount() const { return connect_count; }  // successful connects since boot

      // Before setup()'s first connect. Client id of every connect (stable:
      // the broker replaces a dead session of this device at once, instead
      // of sending its last will after this device came back).
      void setClientId(const char* id);
      // Last will: retained, empty payload, QoS 0, on this topic (the broker
      // publishes it when the connection is lost without a DISCONNECT)
      void setWill(const char* topic);
      // Disconnect for good (a restart follows): no reconnect after it
      void stop();

    private:
      struct Subscription {
        std::function<void(char*, uint8_t*, unsigned int)> callback;
        Group group;
        bool quiet;
        bool subscribed;  // the last SUBSCRIBE on this connection was written
      };

      PubSubClient client;
      std::map<std::string, Subscription> subscriptions;
      bool group_active[GROUP_COUNT] = { true, false, true };
      unsigned long lastReconnectAttempt = 0;
      unsigned long last_retry = 0;
      uint32_t connect_count = 0;
      std::string client_id;
      std::string will_topic;
      bool stopped = false;

      static const unsigned long RECONNECT_INTERVAL_MS = 5000;
      static const unsigned long RETRY_INTERVAL_MS = 5000;   // failed subscriptions
      static const int MAX_PACKETS_PER_LOOP = 16;
      static const unsigned long MAX_LOOP_MS = 10;

      bool subscribeOne(const char* topic);
      void subscribeToTopics(int* subscribed, int* failed);
      void retryFailedSubscriptions();
      void ensureConnected();
  };
}

#endif
