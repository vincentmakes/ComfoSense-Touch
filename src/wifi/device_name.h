#ifndef DEVICE_NAME_H
#define DEVICE_NAME_H

// The device's names on the network, from the station MAC (read from the
// eFuse, no radio needed) and the run-time mode (fixed while running).
// Rules: src/mqtt/presence.h (deviceIdFromMac(), deviceHostName()).
//   deviceId()        "a1b2" (the XXXX of the setup Wi-Fi name ComfoSense-XXXX, lower case)
//   deviceHostName()  "comfosense-bridge" / "comfosense-a1b2": mDNS and DHCP host name
//   deviceMdnsName()  the same + ".local"
//   deviceMacText()   the whole station MAC, 12 lower-case hex digits (MQTT client id)
// Read after configLoad() (the mode).

namespace comfoair {
  const char* deviceId();
  const char* deviceHostName();
  const char* deviceMdnsName();
  const char* deviceMacText();
}

#endif
