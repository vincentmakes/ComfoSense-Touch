#ifndef MQTT_H
#define MQTT_H

#include <inttypes.h>
#include <PubSubClient.h>
#include <map>

namespace comfoair {
  class MQTT {
    public:
      MQTT();
      void subscribeTo(const char* topic, MQTT_CALLBACK_SIGNATURE);
      void setup();
      void loop();
      void writeToTopic(const char* topic, const char* payload, bool retained = false);
      bool isConnected() { return client.connected(); }  // socket state, sends nothing

    private:
      PubSubClient client;
      std::map<std::string, std::function<void(char*, uint8_t*, unsigned int)>> callbackMap;
      unsigned long lastReconnectAttempt = 0;
      void subscribeToTopics();
      void ensureConnected();
  };
}

#endif