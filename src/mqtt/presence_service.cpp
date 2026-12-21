#include "presence_service.h"
#include <Arduino.h>
#include <WiFi.h>
#include "mqtt.h"
#include "topic.h"
#include "../config/config_store.h"
#include "../wifi/device_name.h"
#include "../board_config.h"
#include "../version.h"

#include "../serial_logger.h"
#define Serial LogSerial

namespace comfoair {

using namespace presence;

static const unsigned long CHECK_MS = 1000;   // payload compared once a second
static const unsigned long PRUNE_MS = 5000;   // after a connect: entries not sent again are gone

PresenceService::PresenceService()
    : mqtt_(nullptr), published_on_(0), seen_conn_(0), conn_seen_at_(0), pruned_(true),
      last_check_(0), left_(false) {
  topic_[0] = '\0';
  last_[0] = '\0';
}

void PresenceService::setup(MQTT* mqtt) {
  mqtt_ = mqtt;
  peers_.setSelf(deviceId());
  presenceTopic(topic_, sizeof(topic_), topic::prefix(), deviceId());
  if (!mqtt_) return;
  char client_id[32];
  snprintf(client_id, sizeof(client_id), "comfosense-%s", deviceMacText());
  mqtt_->setClientId(client_id);
  mqtt_->setWill(topic_);
  char sub[64];
  presenceTopic(sub, sizeof(sub), topic::prefix(), NULL);
  mqtt_->subscribeTo(sub, [this](char* t, uint8_t* p, unsigned int n) { onMessage(t, p, n); },
                     MQTT::GROUP_DEVICES, true);
  Serial.printf("Devices: this device is %s on %s\n", deviceId(), topic_);
}

// MQTT callback (inside mqtt->loop(), loop() context): only the table
void PresenceService::onMessage(const char* topic, const uint8_t* payload, unsigned int len) {
  const char* id = idOfTopic(topic, topic::prefix());
  if (!id || !mqtt_) return;
  PeerTable::Result r = peers_.update(id, (const char*)payload, len, mqtt_->connectCount());
  if (r == PeerTable::ADDED) Serial.printf("Devices: %s heard (%d other device%s)\n", id, peers_.count(), peers_.count() == 1 ? "" : "s");
  else if (r == PeerTable::REMOVED) Serial.printf("Devices: %s left\n", id);
}

void PresenceService::fillSelf(Device& d) {
  memset(&d, 0, sizeof(d));
  configCopy(d.id, sizeof(d.id), deviceId());
  configCopy(d.name, sizeof(d.name), config().dev_name);
  configCopy(d.role, sizeof(d.role), clientMode() ? "client" : "bridge");
  configCopy(d.rev, sizeof(d.rev), hasDisplay() ? (isTouchLCDv4() ? "Rev 4" : "Rev 3") : "");
  configCopy(d.fw, sizeof(d.fw), FIRMWARE_VERSION);
  if (::WiFi.isConnected()) {
    IPAddress ip = ::WiFi.localIP();
    snprintf(d.ip, sizeof(d.ip), "%u.%u.%u.%u", ip[0], ip[1], ip[2], ip[3]);
  }
  configCopy(d.host, sizeof(d.host), deviceMdnsName());
}

void PresenceService::loop() {
  if (!mqtt_ || left_ || !mqtt_->isConnected()) return;
  unsigned long now = millis();
  uint32_t conn = mqtt_->connectCount();
  if (conn != seen_conn_) {
    seen_conn_ = conn;
    conn_seen_at_ = now;
    pruned_ = false;
  }
  if (!pruned_ && now - conn_seen_at_ >= PRUNE_MS) {
    pruned_ = true;
    peers_.prune(conn);
  }
  if (published_on_ == conn && now - last_check_ < CHECK_MS) return;
  last_check_ = now;

  Device self;
  fillSelf(self);
  if (!self.ip[0]) return;   // no address yet: nothing to link to
  char buf[sizeof(last_)];
  portal::JsonWriter w(buf, sizeof(buf));
  if (!writePresence(w, self)) return;
  if (published_on_ == conn && strcmp(buf, last_) == 0) return;
  mqtt_->writeToTopic(topic_, buf, true);
  published_on_ = conn;
  memcpy(last_, buf, w.length() + 1);
  Serial.printf("Devices: published %s\n", buf);
}

void PresenceService::leave() {
  if (left_ || !mqtt_) return;
  left_ = true;
  if (mqtt_->isConnected()) {
    mqtt_->writeToTopic(topic_, "", true);
    Serial.println("Devices: left the list (restart)");
  }
  mqtt_->stop();
}

bool PresenceService::writeDevices(portal::JsonWriter& w) {
  Device self;
  fillSelf(self);
  bool shown = mqtt_ && !left_ && mqtt_->isConnected();
  return writeDevicesJson(w, self, peers_, shown);
}

}  // namespace comfoair
