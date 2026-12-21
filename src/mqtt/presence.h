#ifndef MQTT_PRESENCE_H
#define MQTT_PRESENCE_H

// Names of this device and the list of the other devices on the same MQTT
// broker. Plain C++11, header-only, no Arduino, fixed arrays: host-tested in
// test/host/presence_test.cpp.
//
//   deviceIdFromMac()   "a1b2": last two bytes of the station MAC, lower-case
//                       hex (the XXXX of the setup Wi-Fi name ComfoSense-XXXX)
//   deviceHostName()    "comfosense-bridge" (bridge) / "comfosense-a1b2" (remote
//                       client): mDNS name (+ ".local") and DHCP host name
//   presenceTopic()     "<prefix>/devices/<id>", retained; an empty payload
//                       (also the MQTT last will) removes it
//   writePresence()     the payload: one flat JSON object
//   PeerTable           what was heard on "<prefix>/devices/+" (8 devices at most)
//   writeDevicesJson()  GET /api/devices

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../portal/portal_logic.h"   // JsonWriter, device_config.h (UTF-8, name rule)

namespace comfoair {
namespace presence {

using portal::JsonWriter;

// ---------------------------------------------------------------------------
// Names
// ---------------------------------------------------------------------------

static const size_t ID_LEN = 4;
static const size_t NAME_BYTES = CONFIG_NAME_MAX;   // 24 bytes
static const size_t FW_BYTES = 15;
static const size_t IP_BYTES = 15;
static const size_t HOST_BYTES = 40;
static const size_t REV_BYTES = 7;

// out: at least 5 bytes
inline void deviceIdFromMac(const uint8_t mac[6], char* out) {
  static const char HEX_DIGITS[] = "0123456789abcdef";
  out[0] = HEX_DIGITS[mac[4] >> 4];
  out[1] = HEX_DIGITS[mac[4] & 0x0F];
  out[2] = HEX_DIGITS[mac[5] >> 4];
  out[3] = HEX_DIGITS[mac[5] & 0x0F];
  out[4] = '\0';
}

// Exactly 4 lower-case hex digits
inline bool validId(const char* s, size_t len) {
  if (!s || len != ID_LEN) return false;
  for (size_t i = 0; i < len; i++) {
    char c = s[i];
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
  }
  return true;
}

// Host name without ".local" into out (at least 20 bytes). Returns out.
inline const char* deviceHostName(bool client, const char* id, char* out, size_t size) {
  if (!out || size == 0) return "";
  if (client) snprintf(out, size, "comfosense-%s", id ? id : "");
  else snprintf(out, size, "comfosense-bridge");
  return out;
}

// "<prefix>/devices/<id>" (id NULL: "+", the subscription). Returns buf.
inline const char* presenceTopic(char* buf, size_t size, const char* prefix, const char* id) {
  if (!buf || size == 0) return "";
  snprintf(buf, size, "%s/devices/%s", prefix ? prefix : "", id ? id : "+");
  return buf;
}

// The id of a topic "<prefix>/devices/<id>", or NULL (other topic, or an id
// that is not 4 lower-case hex digits)
inline const char* idOfTopic(const char* topic, const char* prefix) {
  if (!topic || !prefix) return NULL;
  size_t pl = strlen(prefix);
  if (strncmp(topic, prefix, pl) != 0 || strncmp(topic + pl, "/devices/", 9) != 0) return NULL;
  const char* id = topic + pl + 9;
  return validId(id, strlen(id)) ? id : NULL;
}

// ---------------------------------------------------------------------------
// One device: the payload's fields and their checks
// ---------------------------------------------------------------------------

struct Device {
  char id[ID_LEN + 1];
  char name[NAME_BYTES + 1];
  char role[7];             // "bridge" / "client"
  char rev[REV_BYTES + 1];    // "Rev 3", "Rev 4", "" (bridge box)
  char fw[FW_BYTES + 1];
  char ip[IP_BYTES + 1];
  char host[HOST_BYTES + 1];
};

// a.b.c.d, each 0-255 written with 1-3 digits: the page makes a link of it,
// nothing else may get through ("javascript:", "1.2.3.4/x", "1.2.3.4:80")
inline bool validIp(const char* s) {
  if (!s) return false;
  int parts = 0;
  const char* p = s;
  for (;;) {
    int digits = 0, v = 0;
    while (*p >= '0' && *p <= '9') { v = v * 10 + (*p - '0'); p++; digits++; if (digits > 3) return false; }
    if (digits == 0 || v > 255) return false;
    parts++;
    if (parts == 4) return *p == '\0';
    if (*p != '.') return false;
    p++;
  }
}

// Digits and dots, starting with a digit
inline bool validFw(const char* s) {
  if (!s || !(s[0] >= '0' && s[0] <= '9')) return false;
  for (; *s; s++) if (!((*s >= '0' && *s <= '9') || *s == '.')) return false;
  return true;
}

// Letters, digits, '-', '.' (not empty)
inline bool validHostText(const char* s) {
  if (!s || !*s) return false;
  for (; *s; s++) {
    char c = *s;
    if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '.')) return false;
  }
  return true;
}

// "" or "Rev " + one or two digits
inline bool validRev(const char* s) {
  if (!s) return false;
  size_t n = strlen(s);
  if (n == 0) return true;
  if ((n != 5 && n != 6) || strncmp(s, "Rev ", 4) != 0) return false;
  for (size_t i = 4; i < n; i++) if (!(s[i] >= '0' && s[i] <= '9')) return false;
  return true;
}

inline bool validRole(const char* s) {
  return s && (strcmp(s, "bridge") == 0 || strcmp(s, "client") == 0);
}

// The payload of this device: {"name","role","rev","fw","ip","host"}
inline bool writePresence(JsonWriter& w, const Device& d) {
  w.beginObject()
   .field("name", d.name)
   .field("role", d.role)
   .field("rev", d.rev)
   .field("fw", d.fw)
   .field("ip", d.ip)
   .field("host", d.host)
   .endObject();
  return w.ok();
}

// ---------------------------------------------------------------------------
// Reader: one flat JSON object whose values are all strings. Escapes
// decoded: \" \\ \/ \b \f \n \r \t and \uXXXX of the Basic Multilingual
// Plane (to UTF-8); \u0000, \u of a surrogate (U+D800-U+DFFF), any other escape, a
// value that is not a string, a nested object, a repeated or cut object:
// not the expected object (refused). A key the reader does not know is
// skipped; a known value too long for its field is refused.
// ---------------------------------------------------------------------------

namespace detail {

struct Reader {
  const char* p;
  const char* end;
  bool ws() { while (p < end && (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')) p++; return true; }
  bool eat(char c) { ws(); if (p < end && *p == c) { p++; return true; } return false; }
  static int hexVal(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
  }
  // A string into out (cap bytes with the terminator). Too long: *too_long
  // set, the rest read and dropped.
  bool str(char* out, size_t cap, bool* too_long) {
    ws();
    if (p >= end || *p != '"') return false;
    p++;
    size_t n = 0;
    *too_long = false;
    for (;;) {
      if (p >= end) return false;
      unsigned char c = (unsigned char)*p++;
      char buf[4];
      size_t k = 0;
      if (c == '"') break;
      if (c < 0x20) return false;                 // raw control character: not JSON
      if (c != '\\') {
        buf[k++] = (char)c;
      } else {
        if (p >= end) return false;
        char e = *p++;
        switch (e) {
          case '"': buf[k++] = '"'; break;
          case '\\': buf[k++] = '\\'; break;
          case '/': buf[k++] = '/'; break;
          case 'b': buf[k++] = '\b'; break;
          case 'f': buf[k++] = '\f'; break;
          case 'n': buf[k++] = '\n'; break;
          case 'r': buf[k++] = '\r'; break;
          case 't': buf[k++] = '\t'; break;
          case 'u': {
            if (end - p < 4) return false;
            uint32_t cp = 0;
            for (int i = 0; i < 4; i++) {
              int v = hexVal(p[i]);
              if (v < 0) return false;
              cp = (cp << 4) | (uint32_t)v;
            }
            p += 4;
            if (cp == 0 || (cp >= 0xD800 && cp <= 0xDFFF)) return false;   // NUL would cut the text
            if (cp < 0x80) buf[k++] = (char)cp;
            else if (cp < 0x800) { buf[k++] = (char)(0xC0 | (cp >> 6)); buf[k++] = (char)(0x80 | (cp & 0x3F)); }
            else {
              buf[k++] = (char)(0xE0 | (cp >> 12));
              buf[k++] = (char)(0x80 | ((cp >> 6) & 0x3F));
              buf[k++] = (char)(0x80 | (cp & 0x3F));
            }
            break;
          }
          default: return false;
        }
      }
      for (size_t i = 0; i < k; i++) {
        if (!out) continue;
        if (n + 1 < cap) out[n++] = buf[i];
        else *too_long = true;
      }
    }
    if (out && cap) out[n] = '\0';
    return true;
  }
};

}  // namespace detail

// Reads a payload into d (id not touched). False = not the expected object
// or a field that breaks a rule: d is then undefined, keep the old entry.
// Rules: role "bridge" / "client"; ip a dotted quad; fw digits and dots;
// host letters, digits, '-', '.'; rev "" or "Rev N"; name the device name
// rule (at most 24 bytes UTF-8, no control character, no space at an end).
// role, fw, ip and host are required; name and rev may be missing ("").
inline bool readPresence(const char* payload, size_t len, Device& d) {
  if (!payload || len == 0) return false;
  char id[ID_LEN + 1];
  memcpy(id, d.id, sizeof(id));
  memset(&d, 0, sizeof(d));
  memcpy(d.id, id, sizeof(id));
  detail::Reader r;
  r.p = payload;
  r.end = payload + len;
  if (!r.eat('{')) return false;
  bool seen[6] = { false, false, false, false, false, false };
  static const char* const KEYS[6] = { "name", "role", "rev", "fw", "ip", "host" };
  char* fields[6] = { d.name, d.role, d.rev, d.fw, d.ip, d.host };
  const size_t caps[6] = { sizeof(d.name), sizeof(d.role), sizeof(d.rev), sizeof(d.fw), sizeof(d.ip), sizeof(d.host) };
  r.ws();
  if (r.p < r.end && *r.p == '}') {
    return false;   // empty object: required fields missing
  }
  for (;;) {
    char key[8];
    bool long_key = false, too_long = false;
    if (!r.str(key, sizeof(key), &long_key)) return false;
    if (!r.eat(':')) return false;
    int which = -1;
    if (!long_key) {
      for (int i = 0; i < 6; i++) if (strcmp(key, KEYS[i]) == 0) which = i;
    }
    if (which >= 0) {
      if (seen[which]) return false;              // repeated key
      seen[which] = true;
      if (!r.str(fields[which], caps[which], &too_long)) return false;
      if (too_long) return false;
    } else {
      if (!r.str(NULL, 0, &too_long)) return false;   // unknown key: skipped
    }
    if (r.eat(',')) continue;
    if (r.eat('}')) break;
    return false;
  }
  r.ws();
  if (r.p != r.end) return false;                 // something after the object
  if (!seen[1] || !seen[3] || !seen[4] || !seen[5]) return false;
  return validRole(d.role) && validFw(d.fw) && validIp(d.ip) && validHostText(d.host) &&
         validRev(d.rev) && validDeviceName(d.name);
}

// ---------------------------------------------------------------------------
// The other devices
// ---------------------------------------------------------------------------

class PeerTable {
 public:
  static const int MAX = 8;
  enum Result { ADDED, UPDATED, REMOVED, IGNORED };

  PeerTable() : count_(0) { self_[0] = '\0'; }
  void setSelf(const char* id) { configCopy(self_, sizeof(self_), id); }
  void clear() { count_ = 0; }
  int count() const { return count_; }
  const Device& at(int i) const { return peers_[i].d; }

  // A message on "<prefix>/devices/<id>". gen: the connection it came on
  // (MQTT::connectCount()), for prune().
  Result update(const char* id, const char* payload, size_t len, uint32_t gen) {
    if (!id || !validId(id, strlen(id)) || strcmp(id, self_) == 0) return IGNORED;
    int i = find(id);
    if (len == 0) {
      if (i < 0) return IGNORED;
      for (int j = i; j < count_ - 1; j++) peers_[j] = peers_[j + 1];
      count_--;
      return REMOVED;
    }
    Device d;
    memset(&d, 0, sizeof(d));
    memcpy(d.id, id, ID_LEN + 1);
    if (!readPresence(payload, len, d)) return IGNORED;   // the old entry stays
    if (i >= 0) {
      peers_[i].d = d;
      peers_[i].gen = gen;
      return UPDATED;
    }
    if (count_ >= MAX) return IGNORED;                     // the 9th is ignored
    peers_[count_].d = d;
    peers_[count_].gen = gen;
    count_++;
    return ADDED;
  }

  // Drops what was not heard on connection gen: after a reconnect the broker
  // sends every retained entry again, one that is gone is not among them
  void prune(uint32_t gen) {
    int n = 0;
    for (int i = 0; i < count_; i++) {
      if (peers_[i].gen == gen) peers_[n++] = peers_[i];
    }
    count_ = n;
  }

 private:
  struct Peer { Device d; uint32_t gen; };
  Peer peers_[MAX];
  int count_;
  char self_[ID_LEN + 1];
  int find(const char* id) const {
    for (int i = 0; i < count_; i++) if (strcmp(peers_[i].d.id, id) == 0) return i;
    return -1;
  }
};

// GET /api/devices: {"self":{...,"id"},"others":[{...,"id"},...]};
// others_shown false (no MQTT connection): an empty list
inline bool writeDevicesJson(JsonWriter& w, const Device& self, const PeerTable& peers, bool others_shown) {
  w.beginObject().key("self");
  w.beginObject().field("id", self.id).field("name", self.name).field("role", self.role)
   .field("rev", self.rev).field("fw", self.fw).field("ip", self.ip).field("host", self.host).endObject();
  w.key("others").beginArray();
  for (int i = 0; others_shown && i < peers.count(); i++) {
    const Device& d = peers.at(i);
    w.beginObject().field("id", d.id).field("name", d.name).field("role", d.role)
     .field("rev", d.rev).field("fw", d.fw).field("ip", d.ip).field("host", d.host).endObject();
  }
  w.endArray().endObject();
  return w.ok();
}

}  // namespace presence
}  // namespace comfoair

#endif
