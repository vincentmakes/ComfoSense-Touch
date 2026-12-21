#ifndef MQTT_TOPIC_H
#define MQTT_TOPIC_H

// MQTT topics with the prefix set at run time ("comfoair" unless changed):
// state "<prefix>/<name>", command "<prefix>/commands/<name>". No
// allocation; plain C++11, host-tested in test/host/topic_test.cpp.

#include <stddef.h>
#include <stdio.h>
#include <string.h>

namespace comfoair {
namespace topic {

enum {
  PREFIX_LEN = 32,   // characters, as DeviceConfig::mqtt_prefix
  NAME_LEN = 39,     // longest name: DecodedMessage::name (40 bytes)
  // Buffer size for any topic the firmware builds, terminator included:
  // prefix + "/commands/" + name + '\0', with headroom
  SIZE = PREFIX_LEN + 10 + NAME_LEN + 1 + 14
};

inline char* prefixBuffer() {
  static char buf[PREFIX_LEN + 1] = "comfoair";
  return buf;
}

// Copied (cut at PREFIX_LEN). NULL or empty keeps the default "comfoair".
// Set once at boot, before any topic is built or subscribed.
inline void setPrefix(const char* prefix) {
  if (!prefix || !*prefix) prefix = "comfoair";
  char* buf = prefixBuffer();
  size_t len = strlen(prefix);
  if (len > PREFIX_LEN) len = PREFIX_LEN;
  memcpy(buf, prefix, len);
  buf[len] = '\0';
}

inline const char* prefix() { return prefixBuffer(); }

// "<prefix>/<name>" into buf. Always terminated; a too small buffer gives a
// cut topic, never an overflow. Returns buf.
inline const char* state(char* buf, size_t size, const char* name) {
  if (!buf || size == 0) return "";
  snprintf(buf, size, "%s/%s", prefix(), name ? name : "");
  return buf;
}

// "<prefix>/commands/<name>" into buf, as state()
inline const char* command(char* buf, size_t size, const char* name) {
  if (!buf || size == 0) return "";
  snprintf(buf, size, "%s/commands/%s", prefix(), name ? name : "");
  return buf;
}

// The part after "<prefix>/", or NULL when the topic has another prefix
inline const char* nameOf(const char* t) {
  if (!t) return NULL;
  const char* p = prefix();
  size_t len = strlen(p);
  if (strncmp(t, p, len) != 0 || t[len] != '/') return NULL;
  return t + len + 1;
}

} // namespace topic
} // namespace comfoair

#endif
