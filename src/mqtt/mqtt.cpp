#include <PubSubClient.h>
#include <WiFi.h>
#include <map>
#include "mqtt.h"
#include "../config/config_store.h"

// Log lines also go to the web log (OTA page)
#include "../serial_logger.h"
#define Serial LogSerial

namespace comfoair {

WiFiClient wifiClient;
  // Build the client here, never assign one: PubSubClient frees its buffer in
  // its destructor and has no copy, so a copy keeps a pointer to freed memory.
  MQTT::MQTT() : client(wifiClient) {}

  void MQTT::subscribeTo(const char* topic, MQTT_CALLBACK_SIGNATURE, Group group, bool quiet) {
    if (group >= GROUP_COUNT) group = GROUP_MAIN;
    Subscription& sub = this->subscriptions[topic];
    sub.callback = callback;
    sub.group = group;
    sub.quiet = quiet;
    sub.subscribed = false;
    // Already connected: subscribe this topic only (a connect subscribes all)
    if (this->client.connected() && group_active[group]) {
      sub.subscribed = subscribeOne(topic);
    }
  }

  void MQTT::setup() {
    // config() is static storage: PubSubClient keeps the host pointer
    this->client.setServer(config().mqtt_host, config().mqtt_port);
    this->client.setSocketTimeout(2);  // Cap TCP operations at 2s (default 15s blocks main loop)
    this->client.setBufferSize(512);   // Default 256 bytes silently drops larger messages
    this->client.setCallback([this](char* topic, unsigned char* payload, unsigned int length){
      // The payload is null-terminated in PubSubClient's buffer. A packet that
      // fills the buffer exactly leaves no room for the terminator: drop it.
      // Conservative size: 1 byte type + up to 4 length + 2 topic length +
      // 2 message id + topic + payload.
      size_t used = 9 + strlen(topic) + length;
      if (used >= client.getBufferSize()) {
        Serial.printf("MQTT: message on %s too large (%u bytes) - dropped\n", topic, length);
        return;
      }
      payload[length] = '\0';

      // Safe dispatch: only call callback if topic is registered. Exact topic
      // first, then a subscription "<parent>/+" (one level, the last one)
      auto it = subscriptions.find(topic);
      if (it == subscriptions.end()) {
        const char* slash = strrchr(topic, '/');
        if (slash && slash[1] != '\0') {
          std::string wild(topic, (size_t)(slash - topic) + 1);
          wild += '+';
          it = subscriptions.find(wild);
        }
      }
      if (it == subscriptions.end()) {
        Serial.printf("MQTT: no handler for %s\n", topic);
        return;
      }
      Subscription& sub = it->second;
      if (!group_active[sub.group]) return;  // late message of a group just unsubscribed

      if (!sub.quiet) {
        Serial.printf("MQTT rx %s = %s\n", topic, (const char*)payload);
      }
      sub.callback(topic, payload, length);
    });
  }

  void MQTT::loop() {
    this->ensureConnected();
    if (!client.loop()) return;   // keep-alive, one packet; false = not connected

    // Read what else is waiting, so a burst (retained values after a
    // subscribe, the bridge's 10 s repeat) is not read one packet per loop()
    unsigned long start = millis();
    int packets = 1;
    while (packets < MAX_PACKETS_PER_LOOP && wifiClient.available() > 0 &&
           millis() - start < MAX_LOOP_MS) {
      if (!client.loop()) return;
      packets++;
    }

    retryFailedSubscriptions();
  }

  void MQTT::writeToTopic(const char* topic, const char* payload, bool retained) {
    if (!this->client.connected()) {
      return;  // Skip publish when disconnected; data re-sent on next cycle
    }
    this->client.publish(topic, payload, retained);
  }

  bool MQTT::setGroupActive(Group group, bool active) {
    if (group >= GROUP_COUNT || group_active[group] == active) return false;
    group_active[group] = active;

    int done = 0;
    int failed = 0;
    int count = 0;
    bool connected = client.connected();
    for (auto it = subscriptions.begin(); it != subscriptions.end(); ++it) {
      Subscription& sub = it->second;
      if (sub.group != group) continue;
      count++;
      if (active) {
        sub.subscribed = connected && subscribeOne(it->first.c_str());
        if (sub.subscribed) done++; else failed++;
      } else {
        if (connected && sub.subscribed) {
          if (client.unsubscribe(it->first.c_str())) done++; else failed++;
        }
        sub.subscribed = false;
      }
      // Yield every 4 topics, as after a connect
      if (connected && count % 4 == 0) {
        delay(5);
        client.loop();
      }
    }
    if (connected) {
      Serial.printf("MQTT: group %d %s, %d topics (%d failed)\n", (int)group,
                    active ? "subscribed" : "unsubscribed", done, failed);
    }
    return true;
  }

  int MQTT::refreshTopics(const char* const* topics, size_t count) {
    if (!client.connected()) return 0;
    int done = 0;
    for (size_t i = 0; i < count; i++) {
      auto it = subscriptions.find(topics[i]);
      if (it == subscriptions.end() || !group_active[it->second.group]) continue;
      bool ok = subscribeOne(topics[i]);
      it->second.subscribed = ok;   // a failed one is retried by loop()
      if (ok) done++;
      if ((i + 1) % 4 == 0) {
        delay(5);
        client.loop();
      }
    }
    return done;
  }

  void MQTT::setClientId(const char* id) { client_id = id ? id : ""; }
  void MQTT::setWill(const char* topic) { will_topic = topic ? topic : ""; }

  void MQTT::stop() {
    stopped = true;
    if (client.connected()) client.disconnect();
  }

  void MQTT::reconnect() {
    client.disconnect();
    // Connect on the next loop(), not after the usual 5 s wait
    lastReconnectAttempt = millis() - RECONNECT_INTERVAL_MS;
  }

// PRIVATE STUFF

  void MQTT::ensureConnected() {
    if (stopped || this->client.connected()) {
      return;
    }

    // Non-blocking: only attempt reconnection every 5 seconds
    unsigned long now = millis();
    if (now - lastReconnectAttempt < RECONNECT_INTERVAL_MS) {
      return;
    }
    lastReconnectAttempt = now;

    Serial.print("Attempting MQTT connection...");
    String clientId = client_id.c_str();
    if (!clientId.length()) {
      clientId = "ESP32Client-";
      clientId += String(random(0xffff), HEX);
    }
    // No user name set: a broker without login. Last will (when set):
    // retained, empty, QoS 0.
    const DeviceConfig& cfg = config();
    const char* user = cfg.mqtt_user[0] ? cfg.mqtt_user : NULL;
    const char* pass = cfg.mqtt_user[0] ? cfg.mqtt_pass : NULL;
    bool ok = will_topic.length()
        ? client.connect(clientId.c_str(), user, pass, will_topic.c_str(), 0, true, "")
        : client.connect(clientId.c_str(), user, pass);
    if (ok) {
      connect_count++;
      Serial.println("connected");
      int subscribed = 0;
      int failed = 0;
      subscribeToTopics(&subscribed, &failed);
      last_retry = millis();
      Serial.printf("MQTT: connected (#%u), subscribed %d (%d failed)\n",
                    (unsigned)connect_count, subscribed, failed);
    } else {
      Serial.print("failed, rc=");
      Serial.print(client.state());
      Serial.println(" will retry in 5 seconds");
    }
  }

  // One SUBSCRIBE (QoS 1), up to 3 attempts
  bool MQTT::subscribeOne(const char* topic) {
    for (int attempt = 0; attempt < 3; attempt++) {
      if (client.subscribe(topic, 1)) return true;
      if (!client.connected()) return false;
      // Let TCP stack flush before retrying
      delay(10);
      client.loop();
    }
    return false;
  }

  // After a connect: every topic of an active group
  void MQTT::subscribeToTopics(int* subscribed, int* failed) {
    int count = 0;
    for (auto it = subscriptions.begin(); it != subscriptions.end(); ++it) {
      Subscription& sub = it->second;
      sub.subscribed = false;
      if (!group_active[sub.group]) continue;

      const char* topic = it->first.c_str();
      sub.subscribed = subscribeOne(topic);
      if (sub.subscribed) {
        (*subscribed)++;
      } else {
        Serial.printf("MQTT: SUBSCRIBE FAILED: %s (retried every %lu s)\n", topic,
                      RETRY_INTERVAL_MS / 1000);
        (*failed)++;
      }
      count++;

      // Yield every 4 subscriptions to let TCP stack breathe
      if (count % 4 == 0) {
        delay(5);
        client.loop();  // Process any incoming SUBACK/retained messages
      }
    }
  }

  // Subscriptions that could not be written are tried again every 5 s
  void MQTT::retryFailedSubscriptions() {
    unsigned long now = millis();
    if (now - last_retry < RETRY_INTERVAL_MS) return;
    last_retry = now;

    for (auto it = subscriptions.begin(); it != subscriptions.end(); ++it) {
      Subscription& sub = it->second;
      if (sub.subscribed || !group_active[sub.group]) continue;
      if (!client.connected()) return;
      sub.subscribed = subscribeOne(it->first.c_str());
      Serial.printf("MQTT: subscribe %s %s\n", it->first.c_str(),
                    sub.subscribed ? "done (retry)" : "failed again");
    }
  }

} // namespace comfoair
