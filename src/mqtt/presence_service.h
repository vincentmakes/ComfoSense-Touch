#ifndef PRESENCE_SERVICE_H
#define PRESENCE_SERVICE_H

// The list of devices over MQTT (rules: presence.h). Every device publishes
// itself on "<prefix>/devices/<id>" (retained; last will: the same topic,
// retained, empty) and listens on "<prefix>/devices/+". The setup page reads
// the list (GET /api/devices, portal.cpp). loop() context only: publishing
// from loop(), never from an MQTT callback.

#include <stdint.h>
#include "presence.h"

namespace comfoair {

class MQTT;

class PresenceService {
 public:
  PresenceService();
  // In setup(), after mqtt->setup() and before the first connect (mqtt may
  // be nullptr: no MQTT, /api/devices then lists this device only)
  void setup(MQTT* mqtt);
  // From loop() while the station is connected, after mqtt->loop(): publishes
  // after every (re)connect and when the payload changed (name, address)
  void loop();
  // Before a deliberate restart: the empty retained payload once (best
  // effort), then MQTT disconnected for good (no reconnect until the restart)
  void leave();
  // GET /api/devices
  bool writeDevices(portal::JsonWriter& w);

 private:
  MQTT* mqtt_;
  presence::PeerTable peers_;
  char topic_[64];
  char last_[256];               // payload last published
  uint32_t published_on_;        // connection it was published on (0 = none)
  uint32_t seen_conn_;           // connection seen by loop()
  unsigned long conn_seen_at_;
  bool pruned_;
  unsigned long last_check_;
  bool left_;

  void fillSelf(presence::Device& d);
  void onMessage(const char* topic, const uint8_t* payload, unsigned int len);
};

}  // namespace comfoair

#endif
