#include "device_name.h"
#include <Arduino.h>
#include <esp_mac.h>
#include "../config/config_store.h"
#include "../mqtt/presence.h"

namespace comfoair {

  static bool names_made = false;
  static char id_text[presence::ID_LEN + 1];
  static char host_text[24];
  static char mdns_text[32];
  static char mac_text[13];

  static void makeNames() {
    if (names_made) return;
    names_made = true;
    uint8_t mac[6] = {0};
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    presence::deviceIdFromMac(mac, id_text);
    presence::deviceHostName(clientMode(), id_text, host_text, sizeof(host_text));
    snprintf(mdns_text, sizeof(mdns_text), "%s.local", host_text);
    snprintf(mac_text, sizeof(mac_text), "%02x%02x%02x%02x%02x%02x", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
  }

  const char* deviceId() { makeNames(); return id_text; }
  const char* deviceHostName() { makeNames(); return host_text; }
  const char* deviceMdnsName() { makeNames(); return mdns_text; }
  const char* deviceMacText() { makeNames(); return mac_text; }

}
