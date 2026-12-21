// Host-side test of the device names and the list of devices
// (src/mqtt/presence.h): host name rule, topics, payload writer and reader,
// every refusal rule of the peer table, GET /api/devices.
//
// Build and run from the repository root (no PlatformIO needed):
//   g++ -std=c++11 -Wall -Wextra -o /tmp/presence_test test/host/presence_test.cpp && /tmp/presence_test

#include <cstdio>
#include <cstring>
#include <string>
#include "../../src/mqtt/presence.h"

using namespace comfoair;
using namespace comfoair::presence;

static int failures = 0;
static int checks = 0;

#define CHECK(cond) do { \
    checks++; \
    if (!(cond)) { failures++; printf("  FAIL line %d: %s\n", __LINE__, #cond); } \
  } while (0)

#define TEST(name) printf("%s\n", name)

static Device dev(const char* name, const char* role, const char* rev, const char* fw, const char* ip, const char* host) {
  Device d;
  memset(&d, 0, sizeof(d));
  configCopy(d.name, sizeof(d.name), name);
  configCopy(d.role, sizeof(d.role), role);
  configCopy(d.rev, sizeof(d.rev), rev);
  configCopy(d.fw, sizeof(d.fw), fw);
  configCopy(d.ip, sizeof(d.ip), ip);
  configCopy(d.host, sizeof(d.host), host);
  return d;
}

static std::string payload(const Device& d) {
  char buf[512];
  JsonWriter w(buf, sizeof(buf));
  writePresence(w, d);
  return w.ok() ? std::string(buf) : std::string();
}

static PeerTable::Result put(PeerTable& t, const char* id, const std::string& p, uint32_t gen = 1) {
  return t.update(id, p.c_str(), p.size(), gen);
}

static const char* GOOD = "{\"name\":\"Living room\",\"role\":\"client\",\"rev\":\"Rev 4\",\"fw\":\"2.1.0\",\"ip\":\"192.168.1.41\",\"host\":\"comfosense-a1b2.local\"}";

static void testNames() {
  TEST("Names: id from the last two MAC bytes, lower-case hex");
  uint8_t mac[6] = { 0x24, 0x6f, 0x28, 0x00, 0xA1, 0xB2 };
  char id[5];
  deviceIdFromMac(mac, id);
  CHECK(strcmp(id, "a1b2") == 0);
  uint8_t mac2[6] = { 0, 0, 0, 0, 0x00, 0x0f };
  deviceIdFromMac(mac2, id);
  CHECK(strcmp(id, "000f") == 0);
  uint8_t mac3[6] = { 0, 0, 0, 0, 0xFF, 0xFF };
  deviceIdFromMac(mac3, id);
  CHECK(strcmp(id, "ffff") == 0);

  TEST("Names: host name, bridge and remote client");
  char host[24];
  CHECK(strcmp(deviceHostName(false, "a1b2", host, sizeof(host)), "comfosense-bridge") == 0);
  CHECK(strcmp(deviceHostName(true, "a1b2", host, sizeof(host)), "comfosense-a1b2") == 0);
  CHECK(strlen(deviceHostName(true, "ffff", host, sizeof(host))) == 15);

  TEST("Names: id check");
  CHECK(validId("a1b2", 4));
  CHECK(validId("0000", 4));
  CHECK(!validId("A1B2", 4));
  CHECK(!validId("a1b", 3));
  CHECK(!validId("a1b2c", 5));
  CHECK(!validId("a1g2", 4));
  CHECK(!validId("+", 1));
  CHECK(!validId(NULL, 4));
}

static void testTopics() {
  TEST("Topics: builder, subscription, id of a topic");
  char t[80];
  CHECK(strcmp(presenceTopic(t, sizeof(t), "comfoair", "a1b2"), "comfoair/devices/a1b2") == 0);
  CHECK(strcmp(presenceTopic(t, sizeof(t), "comfoair", NULL), "comfoair/devices/+") == 0);
  CHECK(strcmp(presenceTopic(t, sizeof(t), "home.vent/comfoair", "0001"), "home.vent/comfoair/devices/0001") == 0);
  char small[10];
  presenceTopic(small, sizeof(small), "comfoair", "a1b2");
  CHECK(strlen(small) == 9);   // cut, never an overflow
  CHECK(strcmp(idOfTopic("comfoair/devices/a1b2", "comfoair"), "a1b2") == 0);
  CHECK(idOfTopic("comfoair/devices/A1B2", "comfoair") == NULL);
  CHECK(idOfTopic("comfoair/devices/a1b2/x", "comfoair") == NULL);
  CHECK(idOfTopic("comfoair/devices/", "comfoair") == NULL);
  CHECK(idOfTopic("other/devices/a1b2", "comfoair") == NULL);
  CHECK(idOfTopic("comfoair/fan_speed", "comfoair") == NULL);
  CHECK(idOfTopic("comfoairx/devices/a1b2", "comfoair") == NULL);
}

static void testRoundTrip() {
  TEST("Payload: writer -> reader round trip");
  Device d = dev("Living room", "client", "Rev 4", "2.1.0", "192.168.1.41", "comfosense-a1b2.local");
  std::string p = payload(d);
  CHECK(p == GOOD);
  Device r;
  memset(&r, 0, sizeof(r));
  CHECK(readPresence(p.c_str(), p.size(), r));
  CHECK(strcmp(r.name, "Living room") == 0 && strcmp(r.role, "client") == 0 && strcmp(r.rev, "Rev 4") == 0);
  CHECK(strcmp(r.fw, "2.1.0") == 0 && strcmp(r.ip, "192.168.1.41") == 0 && strcmp(r.host, "comfosense-a1b2.local") == 0);

  TEST("Payload: bridge box (rev empty), no name");
  d = dev("", "bridge", "", "2.0.0", "10.0.0.2", "comfosense-bridge.local");
  p = payload(d);
  CHECK(readPresence(p.c_str(), p.size(), r));
  CHECK(r.name[0] == '\0' && r.rev[0] == '\0' && strcmp(r.role, "bridge") == 0);

  TEST("Payload: name with quotes, backslash, accents: decoded as written");
  d = dev("K\"che \\ Wohn", "client", "Rev 3", "2.1.0", "192.168.1.5", "comfosense-0001.local");
  p = payload(d);
  CHECK(p.find("K\\\"che \\\\ Wohn") != std::string::npos);
  CHECK(readPresence(p.c_str(), p.size(), r) && strcmp(r.name, "K\"che \\ Wohn") == 0);
  d = dev("K\xC3\xBC" "che", "client", "Rev 3", "2.1.0", "192.168.1.5", "comfosense-0001.local");
  p = payload(d);
  CHECK(readPresence(p.c_str(), p.size(), r) && strcmp(r.name, "K\xC3\xBC" "che") == 0);
  // Longest name: 24 bytes, 12 letters of two bytes
  d = dev("\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9", "client", "Rev 3", "2.1.0", "192.168.1.5", "h");
  p = payload(d);
  CHECK(readPresence(p.c_str(), p.size(), r) && strlen(r.name) == 24);

  TEST("Payload: \\u escapes of other writers");
  const char* u = "{\"name\":\"K\\u00fcche \\u20ac \\/\",\"role\":\"client\",\"fw\":\"2.1.0\",\"ip\":\"1.2.3.4\",\"host\":\"h\"}";
  CHECK(readPresence(u, strlen(u), r) && strcmp(r.name, "K\xC3\xBC" "che \xE2\x82\xAC /") == 0);
  const char* sur = "{\"name\":\"\\ud83d\\ude00\",\"role\":\"client\",\"fw\":\"2.1.0\",\"ip\":\"1.2.3.4\",\"host\":\"h\"}";
  CHECK(!readPresence(sur, strlen(sur), r));
  const char* nul = "{\"name\":\"a\\u0000b\",\"role\":\"client\",\"fw\":\"2.1.0\",\"ip\":\"1.2.3.4\",\"host\":\"h\"}";
  CHECK(!readPresence(nul, strlen(nul), r));
  const char* nl = "{\"name\":\"a\\nb\",\"role\":\"client\",\"fw\":\"2.1.0\",\"ip\":\"1.2.3.4\",\"host\":\"h\"}";
  CHECK(!readPresence(nl, strlen(nl), r));
  const char* bad_esc = "{\"name\":\"a\\qb\",\"role\":\"client\",\"fw\":\"2.1.0\",\"ip\":\"1.2.3.4\",\"host\":\"h\"}";
  CHECK(!readPresence(bad_esc, strlen(bad_esc), r));

  TEST("Payload: spaces between the parts, unknown keys skipped, order free");
  const char* sp = " { \"host\" : \"h\" , \"x\":\"y\", \"ip\":\"1.2.3.4\",\"fw\":\"2\",\"role\":\"bridge\" } ";
  CHECK(readPresence(sp, strlen(sp), r) && strcmp(r.host, "h") == 0 && r.name[0] == '\0');
}

static void testReaderRefusals() {
  Device r;
  memset(&r, 0, sizeof(r));
  TEST("Reader: not the expected object");
  const char* bad[] = {
    "", "x", "[]", "{}", "{", "null", "\"a\"",
    "{\"role\":\"client\",\"fw\":\"2.1.0\",\"ip\":\"1.2.3.4\",\"host\":\"h\"",             // cut
    "{\"role\":\"client\",\"fw\":\"2.1.0\",\"ip\":\"1.2.3.4\",\"host\":\"h\"}x",           // something after
    "{\"role\":\"client\",\"fw\":2,\"ip\":\"1.2.3.4\",\"host\":\"h\"}",                   // a number
    "{\"role\":\"client\",\"fw\":\"2\",\"ip\":\"1.2.3.4\",\"host\":\"h\",\"x\":{}}",      // nested object
    "{\"role\":\"client\",\"fw\":\"2\",\"ip\":\"1.2.3.4\",\"host\":\"h\",\"x\":true}",    // true
    "{\"role\":\"client\",\"role\":\"bridge\",\"fw\":\"2\",\"ip\":\"1.2.3.4\",\"host\":\"h\"}",   // repeated
    "{\"role\":\"client\",\"fw\":\"2\",\"ip\":\"1.2.3.4\"}",                              // host missing
    "{\"fw\":\"2\",\"ip\":\"1.2.3.4\",\"host\":\"h\"}",                                   // role missing
    "{\"role\":\"client\" \"fw\":\"2\",\"ip\":\"1.2.3.4\",\"host\":\"h\"}",               // no comma
    "{\"role\":\"client\",\"fw\":\"2\",\"ip\":\"1.2.3.4\",\"host\":\"h\",}",              // trailing comma
    "{\"role\":\"cli\nent\",\"fw\":\"2\",\"ip\":\"1.2.3.4\",\"host\":\"h\"}",             // raw control character
  };
  for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
    bool got = readPresence(bad[i], strlen(bad[i]), r);
    if (got) printf("  accepted: %s\n", bad[i]);
    CHECK(!got);
  }

  TEST("Reader: field rules");
  struct { const char* name; const char* role; const char* rev; const char* fw; const char* ip; const char* host; bool ok; } cases[] = {
    { "", "client", "Rev 4", "2.1.0", "192.168.1.41", "comfosense-a1b2.local", true },
    { "", "bridge", "", "2.1.0", "0.0.0.0", "a", true },
    { "", "server", "", "2.1.0", "1.2.3.4", "h", false },            // bad role
    { "", "Bridge", "", "2.1.0", "1.2.3.4", "h", false },
    { "", "client", "", "2.1.0", "javascript:alert(1)", "h", false }, // ip
    { "", "client", "", "2.1.0", "1.2.3.4/x", "h", false },
    { "", "client", "", "2.1.0", "1.2.3.4:80", "h", false },
    { "", "client", "", "2.1.0", "1.2.3", "h", false },
    { "", "client", "", "2.1.0", "1.2.3.4.5", "h", false },
    { "", "client", "", "2.1.0", "1.2.3.256", "h", false },
    { "", "client", "", "2.1.0", "01.2.3.4", "h", true },             // digits only: harmless
    { "", "client", "", "2.1.0", "1.2.3.0004", "h", false },
    { "", "client", "", "2.1.0", "", "h", false },
    { "", "client", "", "2.1.0", " 1.2.3.4", "h", false },
    { "", "client", "", "2.1.0-beta", "1.2.3.4", "h", false },        // fw
    { "", "client", "", "", "1.2.3.4", "h", false },
    { "", "client", "", ".1", "1.2.3.4", "h", false },
    { "", "client", "", "2.1.0", "1.2.3.4", "h/x", false },           // host
    { "", "client", "", "2.1.0", "1.2.3.4", "<b>", false },
    { "", "client", "", "2.1.0", "1.2.3.4", "", false },
    { "", "client", "Rev 10", "2.1.0", "1.2.3.4", "h", true },        // rev
    { "", "client", "Rev x", "2.1.0", "1.2.3.4", "h", false },
    { "", "client", "<i>", "2.1.0", "1.2.3.4", "h", false },
    { " a", "client", "", "2.1.0", "1.2.3.4", "h", false },           // name: space at an end
    { "a\x7f", "client", "", "2.1.0", "1.2.3.4", "h", false },        // DEL
    { "a\xC2\x85", "client", "", "2.1.0", "1.2.3.4", "h", false },    // C1 control
    { "<img src=x onerror=1>", "client", "", "2.1.0", "1.2.3.4", "h", true },          // text for the page
  };
  for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
    Device d = dev(cases[i].name, cases[i].role, cases[i].rev, cases[i].fw, cases[i].ip, cases[i].host);
    std::string p = payload(d);
    bool got = readPresence(p.c_str(), p.size(), r);
    if (got != cases[i].ok) printf("  case %u: %s\n", (unsigned)i, p.c_str());
    CHECK(got == cases[i].ok);
  }

  TEST("Reader: fields too long");
  const char* longs[] = {
    "{\"name\":\"0123456789012345678901234\",\"role\":\"client\",\"fw\":\"2\",\"ip\":\"1.2.3.4\",\"host\":\"h\"}",   // 25
    "{\"role\":\"client\",\"fw\":\"1234567890123456\",\"ip\":\"1.2.3.4\",\"host\":\"h\"}",                       // fw 16
    "{\"role\":\"client\",\"fw\":\"2\",\"ip\":\"1.2.3.4\",\"host\":\"12345678901234567890123456789012345678901\"}",   // host 41
    "{\"role\":\"client\",\"rev\":\"Rev 1234\",\"fw\":\"2\",\"ip\":\"1.2.3.4\",\"host\":\"h\"}",                  // rev 8
    "{\"role\":\"clients\",\"fw\":\"2\",\"ip\":\"1.2.3.4\",\"host\":\"h\"}",                                      // role 7
    "{\"role\":\"client\",\"fw\":\"2\",\"ip\":\"111.222.233.2444\",\"host\":\"h\"}",                              // ip 16
    "{\"name\":\"<img src=x onerror=alert(1)>\",\"role\":\"client\",\"fw\":\"2\",\"ip\":\"1.2.3.4\",\"host\":\"h\"}",  // 28 bytes
  };
  for (size_t i = 0; i < sizeof(longs) / sizeof(longs[0]); i++) CHECK(!readPresence(longs[i], strlen(longs[i]), r));
  const char* fits = "{\"name\":\"012345678901234567890123\",\"role\":\"client\",\"fw\":\"123456789012345\",\"ip\":\"111.222.233.244\",\"host\":\"1234567890123456789012345678901234567890\"}";
  CHECK(readPresence(fits, strlen(fits), r));

  TEST("Reader: name bytes that are not UTF-8 (written as \\ufffd by the writer)");
  Device d = dev("a\xFF" "b", "client", "", "2.1.0", "1.2.3.4", "h");
  std::string p = payload(d);
  CHECK(p.find("a\\ufffdb") != std::string::npos);
  CHECK(readPresence(p.c_str(), p.size(), r) && strcmp(r.name, "a\xEF\xBF\xBD" "b") == 0);
  std::string raw = std::string("{\"name\":\"a\xFF" "b\",\"role\":\"client\",\"fw\":\"2\",\"ip\":\"1.2.3.4\",\"host\":\"h\"}");
  CHECK(!readPresence(raw.c_str(), raw.size(), r));   // raw bytes of another writer
}

static void testTable() {
  PeerTable t;
  t.setSelf("0001");
  std::string good = GOOD;

  TEST("Table: add, own id ignored, bad id ignored");
  CHECK(put(t, "a1b2", good) == PeerTable::ADDED && t.count() == 1);
  CHECK(strcmp(t.at(0).id, "a1b2") == 0 && strcmp(t.at(0).name, "Living room") == 0);
  CHECK(put(t, "0001", good) == PeerTable::IGNORED && t.count() == 1);
  CHECK(put(t, "A1B2", good) == PeerTable::IGNORED);
  CHECK(put(t, "a1b", good) == PeerTable::IGNORED);
  CHECK(put(t, "a1b2c", good) == PeerTable::IGNORED);
  CHECK(put(t, "+", good) == PeerTable::IGNORED);
  CHECK(t.update(NULL, good.c_str(), good.size(), 1) == PeerTable::IGNORED);
  CHECK(t.count() == 1);

  TEST("Table: update of an existing entry");
  Device d = dev("Kitchen", "client", "Rev 3", "2.0.0", "192.168.1.77", "comfosense-a1b2.local");
  CHECK(put(t, "a1b2", payload(d)) == PeerTable::UPDATED && t.count() == 1);
  CHECK(strcmp(t.at(0).name, "Kitchen") == 0 && strcmp(t.at(0).ip, "192.168.1.77") == 0 && strcmp(t.at(0).rev, "Rev 3") == 0);

  TEST("Table: a bad payload leaves the old entry as it was");
  CHECK(put(t, "a1b2", "not json") == PeerTable::IGNORED);
  d = dev("Kitchen", "client", "Rev 3", "2.0.0", "javascript:alert(1)", "comfosense-a1b2.local");
  CHECK(put(t, "a1b2", payload(d)) == PeerTable::IGNORED);
  CHECK(t.count() == 1 && strcmp(t.at(0).ip, "192.168.1.77") == 0 && strcmp(t.at(0).name, "Kitchen") == 0);
  CHECK(put(t, "beef", "not json") == PeerTable::IGNORED && t.count() == 1);   // new id, bad payload: not added

  TEST("Table: empty payload removes (last will)");
  CHECK(put(t, "a1b2", "") == PeerTable::REMOVED && t.count() == 0);
  CHECK(put(t, "a1b2", "") == PeerTable::IGNORED);

  TEST("Table: at most 8 other devices, the 9th is ignored");
  const char* ids[] = { "0002", "0003", "0004", "0005", "0006", "0007", "0008", "0009", "000a" };
  for (int i = 0; i < 8; i++) CHECK(put(t, ids[i], good) == PeerTable::ADDED);
  CHECK(t.count() == 8);
  CHECK(put(t, ids[8], good) == PeerTable::IGNORED && t.count() == 8);
  CHECK(put(t, "0005", good) == PeerTable::UPDATED);     // a known one is still updated when full
  CHECK(put(t, "0004", "") == PeerTable::REMOVED && t.count() == 7);
  CHECK(put(t, ids[8], good) == PeerTable::ADDED && t.count() == 8);
  CHECK(strcmp(t.at(2).id, "0005") == 0);                // order kept after a removal

  TEST("Table: prune keeps what was heard on the current connection");
  t.clear();
  CHECK(put(t, "0002", good, 1) == PeerTable::ADDED);
  CHECK(put(t, "0003", good, 1) == PeerTable::ADDED);
  CHECK(put(t, "0002", good, 2) == PeerTable::UPDATED);  // sent again after the reconnect
  t.prune(2);
  CHECK(t.count() == 1 && strcmp(t.at(0).id, "0002") == 0);
}

static void testDevicesJson() {
  TEST("GET /api/devices: self first, others with their id, empty without MQTT");
  PeerTable t;
  t.setSelf("0001");
  put(t, "a1b2", GOOD);
  Device d = dev("K\"x", "client", "Rev 3", "2.0.0", "192.168.1.77", "comfosense-beef.local");
  put(t, "beef", payload(d));
  Device self = dev("", "bridge", "", "2.1.0", "192.168.1.40", "comfosense-bridge.local");
  configCopy(self.id, sizeof(self.id), "0001");
  char buf[4608];
  JsonWriter w(buf, sizeof(buf));
  CHECK(writeDevicesJson(w, self, t, true));
  CHECK(std::string(buf) ==
        "{\"self\":{\"id\":\"0001\",\"name\":\"\",\"role\":\"bridge\",\"rev\":\"\",\"fw\":\"2.1.0\",\"ip\":\"192.168.1.40\",\"host\":\"comfosense-bridge.local\"},"
        "\"others\":[{\"id\":\"a1b2\",\"name\":\"Living room\",\"role\":\"client\",\"rev\":\"Rev 4\",\"fw\":\"2.1.0\",\"ip\":\"192.168.1.41\",\"host\":\"comfosense-a1b2.local\"},"
        "{\"id\":\"beef\",\"name\":\"K\\\"x\",\"role\":\"client\",\"rev\":\"Rev 3\",\"fw\":\"2.0.0\",\"ip\":\"192.168.1.77\",\"host\":\"comfosense-beef.local\"}]}");
  JsonWriter w2(buf, sizeof(buf));
  CHECK(writeDevicesJson(w2, self, t, false));
  CHECK(std::string(buf).find("\"others\":[]") != std::string::npos);

  TEST("GET /api/devices: 8 others with the longest fields fit the portal's 4608-byte buffer");
  PeerTable full;
  full.setSelf("0001");
  // 24 bytes of quotes: 48 after escaping
  std::string name(24, '"');
  std::string host(40, 'h');
  Device big = dev(name.c_str(), "client", "Rev 44", "123456789012345", "111.222.233.244", host.c_str());
  std::string p = payload(big);
  const char* ids[] = { "0002", "0003", "0004", "0005", "0006", "0007", "0008", "0009" };
  for (int i = 0; i < 8; i++) CHECK(put(full, ids[i], p) == PeerTable::ADDED);
  configCopy(big.id, sizeof(big.id), "0001");
  JsonWriter w3(buf, sizeof(buf));
  CHECK(writeDevicesJson(w3, big, full, true));
  printf("  longest answer: %u bytes\n", (unsigned)w3.length());
  CHECK(w3.length() < 2000);

  TEST("Payload: the longest one fits PubSubClient's 512-byte buffer with the longest topic");
  char t2[80];
  presenceTopic(t2, sizeof(t2), "abcdefghijklmnopqrstuvwxyz012345", "ffff");   // prefix of 32
  size_t used = 9 + strlen(t2) + p.size();   // as the check in mqtt.cpp counts it
  printf("  longest message: %u bytes\n", (unsigned)used);
  CHECK(used < 512);
}

int main() {
  testNames();
  testTopics();
  testRoundTrip();
  testReaderRefusals();
  testTable();
  testDevicesJson();
  printf("\n%d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
