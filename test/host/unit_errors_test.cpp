// Host-side test for the unit's active errors: names and texts (ErrorSet),
// the multi-message answer (ErrorReply) and the request times (ErrorPoll).
//
// Build and run from the repository root (no PlatformIO needed):
//   g++ -std=c++11 -Wall -Wextra -o /tmp/unit_errors_test test/host/unit_errors_test.cpp && /tmp/unit_errors_test

#include <cstdio>
#include <cstring>
#include <string>
#include "../../src/comfoair/unit_errors.h"

using comfoair::ErrorSet;
typedef comfoair::ErrorReply R;
typedef comfoair::ErrorPoll P;

static int failures = 0;
static int checks = 0;

#define CHECK(cond) do { \
    checks++; \
    if (!(cond)) { failures++; printf("  FAIL line %d: %s\n", __LINE__, #cond); } \
  } while (0)

#define TEST(name) printf("%s\n", name)

// The real CAN id layout, as CanAddress::canID().
static uint32_t rmiId(uint8_t src, uint8_t dst, bool multi, bool error, bool request, uint8_t seq,
                      uint8_t counter = 0) {
  return 0x1F000000u | src | ((uint32_t)dst << 6) | ((uint32_t)counter << 12) |
         ((uint32_t)multi << 14) | ((uint32_t)error << 15) | ((uint32_t)request << 16) |
         ((uint32_t)seq << 17);
}

static uint32_t answerId(uint8_t seq) { return rmiId(0x01, 0x11, true, false, false, seq); }

// Frame k (0..4) of the answer with these 32 bytes; returns its length.
static uint8_t frameOf(const uint8_t* bytes, uint8_t k, uint8_t* data) {
  uint8_t payload = k < 4 ? 7 : 4;
  data[0] = k < 4 ? k : 0x84;
  memcpy(data + 1, bytes + 7 * k, payload);
  return (uint8_t)(payload + 1);
}

static R::Result feed(R& r, const uint8_t* bytes, uint8_t k, uint8_t seq, uint32_t now) {
  uint8_t data[8];
  uint8_t len = frameOf(bytes, k, data);
  return r.onFrame(answerId(seq), data, len, false, now);
}

static std::string received(const R& r) {
  char b[R::RECEIVED_TEXT_MAX + 1];
  size_t n = r.formatReceived(b, sizeof(b));
  CHECK(n == strlen(b));
  return b;
}

static ErrorSet setOf(uint8_t a, uint8_t b = 0, uint8_t c = 0) {
  ErrorSet s;
  s.add(a); s.add(b); s.add(c);
  return s;
}

static std::string lines(uint8_t id) {
  char b[ErrorSet::LINES_MAX_LEN + 1];
  CHECK(ErrorSet::screenLines(id, b, sizeof(b)));
  return b;
}

static std::string shown(uint8_t id) {
  char b[ErrorSet::NAME_MAX_LEN + 1];
  CHECK(ErrorSet::shownName(id, b, sizeof(b)));
  return b;
}

static std::string ids(const ErrorSet& s) {
  char b[ErrorSet::IDS_PAYLOAD_MAX + 1];
  CHECK(s.formatIds(b, sizeof(b)));
  return b;
}

static std::string text(const ErrorSet& s) {
  char b[ErrorSet::TEXT_PAYLOAD_MAX + 1];
  CHECK(s.formatText(b, sizeof(b)));
  return b;
}

static bool nameIs(uint8_t id, const char* want) {
  const char* have = ErrorSet::name(id);
  return have && strcmp(have, want) == 0;
}

static bool refusedPayload(const char* p, size_t len) {
  ErrorSet s = setOf(33);
  bool ok = ErrorSet::parseIds(p, len, &s);
  return !ok && s == setOf(33);  // *out untouched
}

static bool parsesTo(const char* p, const ErrorSet& want) {
  ErrorSet s = setOf(33);
  return ErrorSet::parseIds(p, strlen(p), &s) && s == want;
}

static uint32_t rnd_state = 12345;
static uint32_t rnd() {
  rnd_state = rnd_state * 1664525u + 1013904223u;
  return rnd_state >> 8;
}

int main() {
  // ==========================================================================
  // ErrorSet
  // ==========================================================================

  TEST("set: bit order, iteration, count, equality");
  {
    uint8_t b[32] = { 0 };
    CHECK(ErrorSet(b).empty());
    CHECK(ErrorSet(b) == ErrorSet());
    b[3] = 0x08;                                  // byte 3, bit 3
    ErrorSet s(b);
    CHECK(!s.empty() && s.count() == 1 && s.has(27) && s.next(0) == 27 && s.next(27) == 0);
    CHECK(s == setOf(27) && s != ErrorSet());
    for (unsigned id = 1; id < 256; id++) {
      uint8_t one[32] = { 0 };
      one[id / 8] = (uint8_t)(1u << (id % 8));
      ErrorSet o(one);
      CHECK(o.count() == 1 && o.next(0) == id && o.has((uint8_t)id) && o == setOf((uint8_t)id));
    }
    memset(b, 0xFF, sizeof(b));
    ErrorSet all(b);
    CHECK(all.count() == 255 && all.next(0) == 1 && all.next(254) == 255 && all.next(255) == 0);
    uint8_t zero[32] = { 1 };                     // id 0 is no error
    CHECK(ErrorSet(zero).empty() && !ErrorSet(zero).anyFault());
  }

  TEST("faults and states");
  {
    const uint8_t states[] = { 77, 79, 80, 89, 96, 100 };
    ErrorSet s;
    for (unsigned i = 0; i < sizeof(states); i++) {
      CHECK(!ErrorSet::isFault(states[i]));
      s.add(states[i]);
    }
    unsigned faults = 0;
    for (unsigned id = 1; id < 256; id++) faults += ErrorSet::isFault((uint8_t)id);
    CHECK(faults == 255 - sizeof(states));
    CHECK(!s.empty() && !s.anyFault() && s.firstFault() == 0);
    CHECK(!s.anyWakingFault() && !s.gainedWakingFault(ErrorSet()));
    s.add(90);
    CHECK(s.anyFault() && s.firstFault() == 90);
    CHECK(s.anyWakingFault() && s.gainedWakingFault(ErrorSet()));
    CHECK(!s.gainedWakingFault(s));
    CHECK(setOf(27, 43).gainedWakingFault(setOf(27)));
    CHECK(setOf(43).gainedWakingFault(setOf(27)));      // one goes, another comes
    CHECK(!setOf(27).gainedWakingFault(setOf(27, 43)));
    CHECK(!setOf(27, 77).gainedWakingFault(setOf(27)));
  }

  TEST("faults that wake the screen: every one but the external filter alarm (78)");
  {
    const uint8_t wake[] = { 21, 27, 43, 91, 200 };
    for (unsigned i = 0; i < sizeof(wake); i++) CHECK(ErrorSet::wakesScreen(wake[i]));
    const uint8_t quiet[] = { 0, 77, 78, 79, 80, 89, 96, 100 };
    for (unsigned i = 0; i < sizeof(quiet); i++) CHECK(!ErrorSet::wakesScreen(quiet[i]));

    // 78 alone: a fault, shown, but nothing for the screen at night
    CHECK(ErrorSet::isFault(78));
    CHECK(setOf(78).anyFault() && setOf(78).firstFault() == 78);
    CHECK(text(setOf(78)) == "EXTERNAL FILTER ALARM 1078");
    CHECK(!setOf(78).anyWakingFault());
    CHECK(!setOf(78).gainedWakingFault(ErrorSet()));
    CHECK(!ErrorSet().anyWakingFault());

    // 78 next to another fault
    CHECK(setOf(27, 78).anyWakingFault());
    CHECK(setOf(27, 78).gainedWakingFault(setOf(78)));   // 27 is new
    CHECK(!setOf(27, 78).gainedWakingFault(setOf(27)));  // only 78 is new
    CHECK(!setOf(78).gainedWakingFault(setOf(27, 78)));  // 27 is gone
  }

  TEST("names: against the service manual");
  {
    CHECK(nameIs(21, "DANGER! OVERHEATING!"));
    CHECK(nameIs(22, "TEMP_HRU ERROR"));
    CHECK(nameIs(27, "SENSOR_ODA ERROR"));
    CHECK(nameIs(29, "SENSOR_ODA ERROR"));
    CHECK(nameIs(35, "PREHEAT_LOCATION ERROR"));
    CHECK(nameIs(53, "EXT_PRESSURE_EHA ERROR"));
    CHECK(nameIs(54, "EXT_PRESSURE_SUP ERROR"));
    CHECK(nameIs(62, "UNBALANCE ERROR"));
    CHECK(nameIs(67, "OPTION_BOX CONNECT ERROR"));
    CHECK(nameIs(68, "PREHEAT_PRES ERROR"));
    CHECK(nameIs(75, "CCOOL_CONNECT ERROR"));
    CHECK(nameIs(76, "GROUND_HEAT_CONNECT ERROR"));
    CHECK(nameIs(77, "CHANGE FILTERS NOW"));
    CHECK(nameIs(78, "EXTERNAL FILTER ALARM"));
    CHECK(nameIs(79, "EXPECT FILTER CHANGE SOON"));
    CHECK(nameIs(80, "SERVICE MODE"));
    CHECK(nameIs(81, "PREHEAT ERROR"));
    CHECK(nameIs(90, "COMFOCOOL_HEAT ERROR"));
    CHECK(nameIs(91, "CCOOL_COMPRESSOR ERROR"));
    CHECK(nameIs(99, "CONFIGURATION ERROR"));
    // the RMI list has other names here, the manual's are used
    CHECK(nameIs(30, "TEMP_SENSOR_ODA ERROR"));
    CHECK(nameIs(45, "SENSOR_ODA ERROR"));
    CHECK(nameIs(59, "PREHEAT ERROR"));
    const uint8_t none[] = { 0, 1, 20, 34, 36, 40, 42, 44, 46, 48, 89, 96, 97, 98, 100, 101, 102,
                             103, 104, 105, 106, 255 };
    for (unsigned i = 0; i < sizeof(none); i++) CHECK(ErrorSet::name(none[i]) == NULL);
  }

  TEST("shown name, code and screen lines of every id");
  {
    size_t longest_name = 0, longest_lines = 0;
    for (unsigned i = 1; i < 256; i++) {
      uint8_t id = (uint8_t)i;
      CHECK(ErrorSet::code(id) == 1000 + i);
      std::string n = shown(id), l = lines(id);
      CHECK(!n.empty());
      char want[16];
      snprintf(want, sizeof(want), "ERROR %u", 1000 + i);
      CHECK(ErrorSet::name(id) ? n == ErrorSet::name(id) : n == want);
      if (n.size() > longest_name) longest_name = n.size();
      if (l.size() > longest_lines) longest_lines = l.size();

      size_t at = l.find('\n');
      if (at == std::string::npos) {
        CHECK(l == n);
        CHECK(n.size() <= ErrorSet::LINE_CHARS);
      } else {
        CHECK(l.find('\n', at + 1) == std::string::npos);
        CHECK(at > 0 && at + 1 < l.size());
        std::string a = l.substr(0, at), b = l.substr(at + 1);
        bool at_space = a + " " + b == n;
        bool after_mark = a + b == n && (a[at - 1] == '_' || a[at - 1] == '-');
        // 91 is shortened with a dot, no break of the whole name fits the screen
        bool shortened = id == 91 && a[at - 1] == '.' && n.compare(0, at - 1, a, 0, at - 1) == 0 &&
                         n.substr(n.rfind(' ') + 1) == b;
        CHECK(at_space || after_mark || shortened);
        CHECK(ErrorSet::longestLine(l.c_str()) == (a.size() > b.size() ? a.size() : b.size()));
      }
      if (ErrorSet::longestLine(l.c_str()) > ErrorSet::LINE_CHARS) {
        std::string one = l;
        one.replace(one.find('\n'), 1, " | ");
        printf("  line over %d characters: %u %s (%u)\n", (int)ErrorSet::LINE_CHARS, i, one.c_str(),
               (unsigned)ErrorSet::longestLine(l.c_str()));
      }
    }
    CHECK(longest_name == ErrorSet::NAME_MAX_LEN);
    CHECK(longest_lines == ErrorSet::LINES_MAX_LEN);
  }

  TEST("screen lines: examples");
  {
    CHECK(lines(27) == "SENSOR_ODA\nERROR");
    CHECK(lines(53) == "EXT_PRESSURE_\nEHA ERROR");
    CHECK(lines(76) == "GROUND_HEAT_\nCONNECT ERROR");
    CHECK(lines(21) == "DANGER!\nOVERHEATING!");
    CHECK(lines(79) == "EXPECT FILTER\nCHANGE SOON");
    CHECK(lines(97) == "ERROR 1097");
    CHECK(lines(80) == "SERVICE MODE");
    CHECK(lines(59) == "PREHEAT ERROR");
    CHECK(lines(60) == "TEMPCONTROL_\nSUP ERROR");
    // the two set by hand (screenLinesOverride())
    CHECK(lines(90) == "COMFOCOOL_\nHEAT ERROR");
    CHECK(lines(91) == "CCOOL_COMPR.\nERROR");
    CHECK(ErrorSet::longestLine("") == 0);
    CHECK(ErrorSet::longestLine("AB") == 2);
    CHECK(ErrorSet::longestLine("AB\nCDE") == 3);
    CHECK(ErrorSet::longestLine("ABCD\nE") == 4);
  }

  TEST("ids payload: format, worst case, too small");
  {
    CHECK(ids(ErrorSet()) == "none");
    CHECK(ids(setOf(43, 27)) == "27,43");
    CHECK(ids(setOf(77)) == "77");
    uint8_t ff[32];
    memset(ff, 0xFF, sizeof(ff));
    ErrorSet all(ff);
    CHECK(ids(all).size() == ErrorSet::IDS_PAYLOAD_MAX);
    char b[ErrorSet::IDS_PAYLOAD_MAX + 1];
    CHECK(!all.formatIds(b, ErrorSet::IDS_PAYLOAD_MAX) && b[0] == '\0');
    CHECK(!setOf(27, 43).formatIds(b, 5) && b[0] == '\0');
    CHECK(setOf(27, 43).formatIds(b, 6) && strcmp(b, "27,43") == 0);
    CHECK(!ErrorSet().formatIds(b, 4) && b[0] == '\0');
    CHECK(!ErrorSet().formatIds(b, 0));
  }

  TEST("ids payload: round trip of random sets");
  for (int i = 0; i < 2000; i++) {
    ErrorSet s;
    uint32_t n = rnd() % 40;
    if (i % 50 == 0) n = 600;
    for (uint32_t k = 0; k < n; k++) s.add((uint8_t)(rnd() & 0xFF));
    std::string p = ids(s);
    CHECK(parsesTo(p.c_str(), s));
  }

  TEST("ids payload: strict reader");
  {
    CHECK(parsesTo("none", ErrorSet()));
    CHECK(parsesTo("27", setOf(27)));
    CHECK(parsesTo("1,255", setOf(1, 255)));
    CHECK(parsesTo("43,27,27", setOf(27, 43)));   // order and repeats do not matter
    ErrorSet s;
    CHECK(ErrorSet::parseIds("27,43xx", 5, &s) && s == setOf(27, 43));  // the length ends it
    const char* bad[] = { "", " ", ",", "27,", ",27", "27,,43", "27, 43", " 27", "27 ", "+27", "-27",
                          "0", "000", "27,0", "256", "999", "0027", "1000", "2a", "a", "0x1B", "27;43",
                          "27.0", "27\n", "None", "NONE", "none ", "non", "nonee", "none,27", "27,none",
                          "unavailable", "unknown" };
    for (unsigned i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
      bool ok = refusedPayload(bad[i], strlen(bad[i]));
      if (!ok) printf("  accepted: \"%s\"\n", bad[i]);
      CHECK(ok);
    }
    CHECK(refusedPayload("27\0", 3));             // a NUL is no digit
    CHECK(refusedPayload(NULL, 0));
  }

  TEST("text payload: first fault, worst case, too small");
  {
    CHECK(text(ErrorSet()) == "none");
    CHECK(text(setOf(77, 80)) == "none");         // states only
    CHECK(text(setOf(27, 43)) == "SENSOR_ODA ERROR 1027");
    CHECK(text(setOf(77, 90)) == "COMFOCOOL_HEAT ERROR 1090");
    CHECK(text(setOf(97)) == "ERROR 1097");
    size_t longest = 0;
    for (unsigned id = 1; id < 256; id++) {
      size_t n = text(setOf((uint8_t)id)).size();
      if (n > longest) longest = n;
    }
    CHECK(longest == ErrorSet::TEXT_PAYLOAD_MAX);
    char b[32];
    memset(b, '#', sizeof(b));
    CHECK(!setOf(27).formatText(b, 21) && b[0] == '\0' && b[21] == '#');
    CHECK(setOf(27).formatText(b, 22) && b[22] == '#');
    CHECK(!ErrorSet::shownName(27, b, 16) && b[0] == '\0');
    CHECK(!ErrorSet::screenLines(76, b, ErrorSet::LINES_MAX_LEN) && b[0] == '\0');
  }

  TEST("log line: format and cut");
  {
    char b[2048];
    CHECK(ErrorSet().formatLog(b, sizeof(b)) && strcmp(b, "none") == 0);
    CHECK(setOf(27, 43, 97).formatLog(b, sizeof(b)));
    const std::string full = "27 SENSOR_ODA ERROR (1027), 43 SENSOR_ODA ERROR (1043), 97 ERROR 1097";
    CHECK(b == full);
    CHECK(setOf(77).formatLog(b, sizeof(b)) && strcmp(b, "77 CHANGE FILTERS NOW (1077)") == 0);

    // Every buffer size: never past the end, whole items, then "...".
    for (size_t n = 0; n <= full.size() + 3; n++) {
      memset(b, '#', sizeof(b));
      bool ok = setOf(27, 43, 97).formatLog(b, n);
      CHECK(b[n] == '#');
      CHECK(ok == (n > full.size()));
      if (n == 0) continue;
      std::string s = b;
      if (ok) CHECK(s == full);
      else if (n < 4) CHECK(s == "");
      else CHECK(s == "..." || s == "27 SENSOR_ODA ERROR (1027), ..." ||
                 s == "27 SENSOR_ODA ERROR (1027), 43 SENSOR_ODA ERROR (1043), ...");
    }
    CHECK(!setOf(27, 43, 97).formatLog(b, 32) && strcmp(b, "27 SENSOR_ODA ERROR (1027), ...") == 0);
    CHECK(!setOf(27, 43, 97).formatLog(b, 31) && strcmp(b, "...") == 0);
    CHECK(!ErrorSet().formatLog(b, 4) && b[0] == '\0');

    uint8_t ff[32];
    memset(ff, 0xFF, sizeof(ff));
    CHECK(!ErrorSet(ff).formatLog(b, 200));
    std::string cut = b;
    CHECK(cut.size() < 200 && cut.substr(cut.size() - 5) == ", ...");
  }

  // ==========================================================================
  // ErrorReply
  // ==========================================================================

  const uint8_t no_error[32] = { 0 };
  uint8_t two[32] = { 0 };
  two[3] = 0x08;   // 27
  two[5] = 0x08;   // 43

  TEST("answer: request bytes and the documented CAN id layout");
  {
    CHECK(sizeof(comfoair::ERROR_REQUEST) == 3);
    CHECK(comfoair::ERROR_REQUEST[0] == 0x80 && comfoair::ERROR_REQUEST[1] == 0x03 &&
          comfoair::ERROR_REQUEST[2] == 0x01);
    CHECK(rmiId(0x34, 0x01, false, false, true, 0, 1) == 0x1F011074);
    CHECK(rmiId(0x01, 0x34, true, false, false, 0, 1) == 0x1F005D01);
    CHECK(rmiId(0x01, 0x34, false, true, false, 0, 1) == 0x1F009D01);
  }

  TEST("answer: the documented frames, no error active, every sequence number");
  for (uint8_t seq = 0; seq < 4; seq++) {
    R r;
    CHECK(!r.waiting());
    r.expect(seq, 1000);
    CHECK(r.waiting());
    for (uint8_t k = 0; k < 4; k++) CHECK(feed(r, no_error, k, seq, 1010 + k) == R::PARTIAL);
    CHECK(feed(r, no_error, 4, seq, 1020) == R::COMPLETE);
    CHECK(!r.waiting());
    CHECK(ErrorSet(r.bytes()).empty());
    CHECK(!r.poll(9999));
  }

  TEST("answer: 27 and 43 active; the last answer leaves nothing in the next");
  {
    R r;
    r.expect(2, 0);
    for (uint8_t k = 0; k < 5; k++) CHECK(feed(r, two, k, 2, 5) == (k < 4 ? R::PARTIAL : R::COMPLETE));
    CHECK(ErrorSet(r.bytes()) == setOf(27, 43));
    r.expect(3, 10);
    for (uint8_t k = 0; k < 5; k++) feed(r, no_error, k, 3, 15);
    CHECK(ErrorSet(r.bytes()).empty());
  }

  TEST("answer: every byte lands in its place");
  {
    uint8_t b[32];
    for (int i = 0; i < 32; i++) b[i] = (uint8_t)(i * 7 + 1);
    R r;
    r.expect(1, 0);
    for (uint8_t k = 0; k < 5; k++) feed(r, b, k, 1, 5);
    CHECK(memcmp(r.bytes(), b, 32) == 0);
  }

  TEST("answer: foreign frames in between are ignored");
  {
    R r;
    uint8_t d[8];
    uint8_t n = frameOf(two, 0, d);
    CHECK(r.onFrame(answerId(0), d, n, false, 0) == R::IGNORED);   // nothing asked yet
    r.expect(1, 0);
    CHECK(feed(r, two, 0, 1, 1) == R::PARTIAL);
    n = frameOf(two, 1, d);
    CHECK(r.onFrame(rmiId(0x01, 0x34, true, false, false, 1), d, n, false, 2) == R::IGNORED);  // for another node
    CHECK(r.onFrame(rmiId(0x02, 0x11, true, false, false, 1), d, n, false, 2) == R::IGNORED);  // from another node
    CHECK(r.onFrame(answerId(2), d, n, false, 2) == R::IGNORED);                               // other sequence
    CHECK(r.onFrame(rmiId(0x01, 0x11, true, false, true, 1), d, n, false, 2) == R::IGNORED);   // a request
    CHECK(r.onFrame(answerId(1), d, n, true, 2) == R::IGNORED);                                // RTR
    CHECK(r.onFrame(answerId(1) & 0x00FFFFFF, d, n, false, 2) == R::IGNORED);                  // not RMI
    CHECK(r.onFrame((49u << 14) | 0x41, d, 1, false, 2) == R::IGNORED);                        // a PDO
    CHECK(r.onFrame(rmiId(0x01, 0x11, false, false, false, 1), d, 2, false, 2) == R::IGNORED); // single frame
    CHECK(r.onFrame(rmiId(0x01, 0x11, false, false, false, 1), d, 0, false, 2) == R::IGNORED); // empty "ok"
    CHECK(r.onFrame(rmiId(0x01, 0x11, false, true, false, 0), d, 1, false, 2) == R::IGNORED);  // another's refusal
    CHECK(r.waiting());
    for (uint8_t k = 1; k < 5; k++) CHECK(feed(r, two, k, 1, 3) == (k < 4 ? R::PARTIAL : R::COMPLETE));
    CHECK(ErrorSet(r.bytes()) == setOf(27, 43));
    CHECK(feed(r, two, 4, 1, 4) == R::IGNORED);
    CHECK(feed(r, two, 0, 1, 4) == R::IGNORED);
  }

  TEST("answer: lost, repeated, first missing");
  for (uint8_t lost = 0; lost < 4; lost++) {
    R r;
    r.expect(0, 0);
    for (uint8_t k = 0; k < lost; k++) CHECK(feed(r, two, k, 0, 1) == R::PARTIAL);
    CHECK(feed(r, two, (uint8_t)(lost + 1), 0, 1) == R::BROKEN);
    CHECK(!r.waiting());
    CHECK(feed(r, two, lost, 0, 1) == R::IGNORED);
    CHECK(!r.poll(5000));                         // no timeout on top

    r.expect(0, 0);
    for (uint8_t k = 0; k <= lost; k++) CHECK(feed(r, two, k, 0, 1) == R::PARTIAL);
    CHECK(feed(r, two, lost, 0, 1) == R::BROKEN);
    CHECK(!r.waiting());
  }

  TEST("answer: wrong lengths");
  {
    uint8_t d[8] = { 0 };
    for (unsigned len = 0; len <= 8; len++) {     // last frame
      R r;
      r.expect(0, 0);
      for (uint8_t k = 0; k < 4; k++) feed(r, two, k, 0, 1);
      d[0] = 0x84;
      CHECK(r.onFrame(answerId(0), d, (uint8_t)len, false, 1) == (len == 5 ? R::COMPLETE : R::BROKEN));
      CHECK(!r.waiting());
    }
    R r;
    r.expect(0, 0);                               // never ends: more than 32 bytes
    for (uint8_t k = 0; k < 4; k++) feed(r, two, k, 0, 1);
    d[0] = 0x04;
    CHECK(r.onFrame(answerId(0), d, 8, false, 1) == R::BROKEN);
    r.expect(0, 0);                               // ends too early
    CHECK(feed(r, two, 0, 0, 1) == R::PARTIAL);
    d[0] = 0x81;
    CHECK(r.onFrame(answerId(0), d, 8, false, 1) == R::BROKEN);
    r.expect(0, 0);                               // short frame that is not the last
    d[0] = 0x00;
    CHECK(r.onFrame(answerId(0), d, 7, false, 1) == R::BROKEN);
    r.expect(0, 0);                               // impossible length
    CHECK(r.onFrame(answerId(0), d, 9, false, 1) == R::BROKEN);
    r.expect(0, 0);
    CHECK(r.onFrame(answerId(0), NULL, 0, false, 1) == R::BROKEN);
  }

  TEST("answer: refused");
  {
    uint8_t d[8] = { 0x0B };
    R r;
    r.expect(3, 0);
    CHECK(r.onFrame(rmiId(0x01, 0x11, false, true, false, 3), d, 1, false, 1) == R::REFUSED);
    CHECK(!r.waiting());
    CHECK(feed(r, two, 0, 3, 2) == R::IGNORED);
    r.expect(3, 0);
    CHECK(r.onFrame(rmiId(0x01, 0x11, false, true, false, 3), NULL, 0, false, 1) == R::REFUSED);
  }

  TEST("answer: timeout, reported once, also over the millis() roll-over");
  {
    const uint32_t starts[] = { 0, 1000, 0xFFFFFF00u };
    for (int i = 0; i < 3; i++) {
      uint32_t t = starts[i];
      R r;
      CHECK(!r.timedOut(t) && !r.poll(t));
      r.expect(0, t);
      feed(r, two, 0, 0, t + 1);
      CHECK(!r.poll(t + R::TIMEOUT_MS - 1));
      CHECK(r.timedOut(t + R::TIMEOUT_MS));
      CHECK(r.poll(t + R::TIMEOUT_MS));
      CHECK(!r.poll(t + R::TIMEOUT_MS + 1));
      CHECK(!r.waiting() && !r.timedOut(t + R::TIMEOUT_MS + 1));
      CHECK(feed(r, two, 1, 0, t + R::TIMEOUT_MS + 2) == R::IGNORED);
    }
  }

  TEST("answer: read late from the receive queue, before poll(), still counts");
  {
    R r;
    r.expect(0, 0);
    for (uint8_t k = 0; k < 5; k++) CHECK(feed(r, two, k, 0, 2500) == (k < 4 ? R::PARTIAL : R::COMPLETE));
    CHECK(!r.poll(2500));
  }

  // ComfoMessage::send() counts first and then uses the number
  struct Sender {
    uint8_t sequence; uint32_t sent;
    uint8_t send() { sequence++; sequence = sequence & 0x3; sent++; return sequence; }
  };

  TEST("answer: our fourth later message has the same number: the wait is over");
  for (uint32_t before = 0; before < 9; before++) {
    Sender us = { 0, 0 };
    if (before == 8) us.sent = 0xFFFFFFFEu;       // the count rolls over
    else for (uint32_t i = 0; i < before; i++) us.send();
    R r;
    CHECK(!r.sequenceReused(us.sent + 100));      // nothing asked yet
    uint8_t seq = us.send();
    r.expect(seq, 0, us.sent);
    CHECK(!r.sequenceReused(us.sent));
    for (int later = 1; later <= 3; later++) {    // three others: refusals of theirs are not ours
      uint8_t other = us.send();
      CHECK(other != seq);
      CHECK(!r.sequenceReused(us.sent));
      CHECK(r.onFrame(rmiId(0x01, 0x11, false, true, false, other), NULL, 0, false, 1) == R::IGNORED);
    }
    CHECK(r.waiting());
    CHECK(us.send() == seq);
    CHECK(r.sequenceReused(us.sent));
    CHECK(!r.waiting());
    CHECK(!r.sequenceReused(us.sent));            // once
    CHECK(r.onFrame(rmiId(0x01, 0x11, false, true, false, seq), NULL, 0, false, 1) == R::IGNORED);
    CHECK(!r.poll(R::TIMEOUT_MS));                // no timeout on top
  }

  TEST("answer: complete with three later messages of ours in between");
  {
    Sender us = { 0, 0 };
    R r;
    uint8_t seq = us.send();
    r.expect(seq, 0, us.sent);
    for (uint8_t k = 0; k < 5; k++) {
      if (k < 3) us.send();
      CHECK(!r.sequenceReused(us.sent));
      CHECK(feed(r, two, k, seq, 5) == (k < 4 ? R::PARTIAL : R::COMPLETE));
    }
    CHECK(!r.sequenceReused(us.sent + 100));      // nothing awaited any more
  }

  TEST("miss: timeout without a frame, after two frames");
  {
    R r;
    CHECK(r.missReason() == R::NO_MISS && received(r) == "0 frames");
    r.expect(0, 0);
    CHECK(r.missReason() == R::NO_MISS && strcmp(r.missReasonName(), "") == 0);
    CHECK(r.poll(R::TIMEOUT_MS));
    CHECK(r.missReason() == R::MISS_TIMEOUT && strcmp(r.missReasonName(), "timeout") == 0);
    CHECK(r.receivedFrames() == 0 && received(r) == "0 frames");

    r.expect(1, 0);
    CHECK(r.missReason() == R::NO_MISS);
    CHECK(feed(r, two, 0, 1, 1) == R::PARTIAL);
    CHECK(received(r) == "1 frame: 00 00 00 00 08 00 08 00");
    CHECK(feed(r, two, 1, 1, 1) == R::PARTIAL);
    CHECK(feed(r, two, 2, 2, 1) == R::IGNORED);   // not ours: not recorded
    CHECK(r.poll(R::TIMEOUT_MS));
    CHECK(r.missReason() == R::MISS_TIMEOUT && r.receivedFrames() == 2);
    CHECK(received(r) == "2 frames: 00 00 00 00 08 00 08 00 | 01 00 00 00 00 00 00 00");
    CHECK(feed(r, two, 2, 1, 1600) == R::IGNORED);   // late: the record stays as it was
    CHECK(r.receivedFrames() == 2);
    r.expect(2, 2000);                            // the next request clears both
    CHECK(r.missReason() == R::NO_MISS && r.receivedFrames() == 0 && received(r) == "0 frames");
  }

  TEST("miss: broken, the breaking frame is recorded");
  {
    const uint8_t wrong[8] = { 0x02, 0x11, 0x22, 0x33, 0xAB, 0xCD, 0xEF, 0xFF };
    R r;
    r.expect(0, 0);                               // wrong block index
    CHECK(feed(r, two, 0, 0, 1) == R::PARTIAL);
    CHECK(r.onFrame(answerId(0), wrong, 8, false, 1) == R::BROKEN);
    CHECK(r.missReason() == R::MISS_BROKEN && strcmp(r.missReasonName(), "broken") == 0);
    CHECK(received(r) == "2 frames: 00 00 00 00 08 00 08 00 | 02 11 22 33 AB CD EF FF");
    CHECK(!r.poll(5000) && !r.sequenceReused(100));
    CHECK(r.missReason() == R::MISS_BROKEN);

    const uint8_t brief[3] = { 0x00, 0x88, 0x99 };
    r.expect(0, 0);                               // wrong length
    CHECK(r.onFrame(answerId(0), brief, 3, false, 1) == R::BROKEN);
    CHECK(r.missReason() == R::MISS_BROKEN && received(r) == "1 frame: 00 88 99");

    r.expect(0, 0);                               // impossible length: nothing is read
    CHECK(r.onFrame(answerId(0), brief, 9, false, 1) == R::BROKEN);
    CHECK(received(r) == "1 frame: no bytes");
    r.expect(0, 0);
    CHECK(r.onFrame(answerId(0), NULL, 8, false, 1) == R::BROKEN);
    CHECK(received(r) == "1 frame: no bytes");
    r.expect(0, 0);
    CHECK(r.onFrame(answerId(0), brief, 0, false, 1) == R::BROKEN);
    CHECK(received(r) == "1 frame: no bytes");
  }

  TEST("miss: refused, its bytes are recorded and it has no miss reason");
  {
    const uint8_t d[4] = { 0x0B, 0x80, 0x03, 0x01 };
    const uint32_t id = rmiId(0x01, 0x11, false, true, false, 3);
    R r;
    r.expect(3, 0);
    CHECK(r.onFrame(id, d, 4, false, 1) == R::REFUSED);
    CHECK(r.missReason() == R::NO_MISS && received(r) == "1 frame: 0B 80 03 01");
    r.expect(3, 0);
    CHECK(feed(r, two, 0, 3, 1) == R::PARTIAL);   // after a good frame
    CHECK(r.onFrame(id, d, 1, false, 1) == R::REFUSED);
    CHECK(received(r) == "2 frames: 00 00 00 00 08 00 08 00 | 0B");
    r.expect(3, 0);
    CHECK(r.onFrame(id, NULL, 0, false, 1) == R::REFUSED);
    CHECK(received(r) == "1 frame: no bytes");
  }

  TEST("miss: sequence number reused");
  {
    R r;
    r.expect(0, 0, 10);
    CHECK(feed(r, two, 0, 0, 1) == R::PARTIAL);
    CHECK(!r.sequenceReused(13) && r.missReason() == R::NO_MISS);
    CHECK(r.sequenceReused(14));
    CHECK(r.missReason() == R::MISS_SEQUENCE_REUSED);
    CHECK(strcmp(r.missReasonName(), "sequence number reused") == 0);
    CHECK(received(r) == "1 frame: 00 00 00 00 08 00 08 00");
  }

  TEST("miss: a complete answer has none, also after a miss before it");
  {
    R r;
    r.expect(0, 0);
    CHECK(r.poll(R::TIMEOUT_MS));
    r.expect(1, 2000);
    for (uint8_t k = 0; k < 5; k++) CHECK(feed(r, two, k, 1, 2001) == (k < 4 ? R::PARTIAL : R::COMPLETE));
    CHECK(r.missReason() == R::NO_MISS && r.receivedFrames() == 5);
    CHECK(!r.poll(9999) && r.missReason() == R::NO_MISS);
  }

  TEST("miss: the longest record, and buffers of every size");
  {
    uint8_t all[32];
    memset(all, 0xFF, sizeof(all));
    const uint8_t more[8] = { 0x04, 1, 2, 3, 4, 5, 6, 7 };
    R r;
    r.expect(0, 0);
    for (uint8_t k = 0; k < 4; k++) CHECK(feed(r, all, k, 0, 1) == R::PARTIAL);
    CHECK(r.onFrame(answerId(0), more, 8, false, 1) == R::BROKEN);
    const std::string full = received(r);
    CHECK(full == "5 frames: 00 FF FF FF FF FF FF FF | 01 FF FF FF FF FF FF FF | "
                  "02 FF FF FF FF FF FF FF | 03 FF FF FF FF FF FF FF | 04 01 02 03 04 05 06 07");
    // The whole log line stays below the 239 characters of its buffer
    CHECK(strlen("ComfoAir: MVHR errors: no answer (sequence number reused, )") + R::RECEIVED_TEXT_MAX < 240);

    CHECK(r.formatReceived(NULL, 10) == 0);
    char b[200];
    for (size_t size = 0; size <= full.size() + 2; size++) {
      memset(b, '#', sizeof(b));
      size_t n = r.formatReceived(b, size);
      size_t want = size == 0 ? 0 : (size - 1 < full.size() ? size - 1 : full.size());
      CHECK(n == want);
      if (size > 0) CHECK(b[n] == '\0' && full.compare(0, n, b) == 0);
      bool untouched = true;
      for (size_t i = size; i < sizeof(b); i++) if (b[i] != '#') untouched = false;
      CHECK(untouched);
    }
  }

  // ==========================================================================
  // ErrorPoll
  // ==========================================================================

  TEST("poll: misses in a row, counted up to the third, an answer clears them");
  {
    P p;
    CHECK(p.misses() == 0);
    p.onUnitHeard(0);
    int logged = 0;                               // as ComfoAir::onErrorReplyMissed()
    for (int i = 0; i < 6; i++) {
      p.onSent(20000);
      if (p.misses() < P::MAX_MISSES) logged++;
      p.onNoAnswer(21500);
      CHECK(p.misses() == (i < 3 ? i + 1 : 3));
    }
    CHECK(logged == 3);
    p.onSent(30000);
    p.onAnswer(ErrorSet(), 30100);
    CHECK(p.misses() == 0);
    p.onSent(40000);
    p.onRefused(40100);                           // counts too
    CHECK(p.misses() == 1);
  }

  TEST("poll: first request 20 s after the unit was first heard, due until sent");
  {
    P p;
    CHECK(!p.due(0) && !p.due(10000000));
    p.onUnitHeard(5000);
    p.onUnitHeard(15000);                         // only the first counts
    CHECK(!p.due(5000 + P::FIRST_AFTER_MS - 1));
    CHECK(p.due(5000 + P::FIRST_AFTER_MS));
    CHECK(p.due(5000 + P::FIRST_AFTER_MS + 90000));
    CHECK(!p.known() && p.current().empty());
    p.onSent(200000);
    CHECK(p.waiting());
    CHECK(!p.due(200000 + 10 * P::INTERVAL_MS));  // the answer is awaited
    p.reset();
    CHECK(!p.waiting() && !p.due(10000000));
    p.onUnitHeard(300000);
    CHECK(!p.due(300000 + P::FIRST_AFTER_MS - 1) && p.due(300000 + P::FIRST_AFTER_MS));
  }

  TEST("poll: 10 min, 2 min with a fault, a state is no fault; changed or not");
  {
    P p;
    p.onUnitHeard(0);
    uint32_t t = P::FIRST_AFTER_MS;
    p.onSent(t);
    CHECK(p.onAnswer(ErrorSet(), t + 100));       // known for the first time
    CHECK(p.known() && !p.waiting());
    CHECK(!p.due(t + P::INTERVAL_MS - 1) && p.due(t + P::INTERVAL_MS));
    t += P::INTERVAL_MS;
    p.onSent(t);
    CHECK(!p.onAnswer(ErrorSet(), t + 100));
    t += P::INTERVAL_MS;
    p.onSent(t);
    CHECK(p.onAnswer(setOf(77), t + 100));        // changed, but no fault
    CHECK(!p.due(t + P::INTERVAL_MS - 1));
    t += P::INTERVAL_MS;
    p.onSent(t);
    CHECK(p.onAnswer(setOf(27, 77), t + 100));
    CHECK(p.current() == setOf(27, 77));
    CHECK(!p.due(t + P::INTERVAL_FAULT_MS - 1) && p.due(t + P::INTERVAL_FAULT_MS));
    t += P::INTERVAL_FAULT_MS;
    p.onSent(t);
    CHECK(!p.onAnswer(setOf(27, 77), t + 100));
    t += P::INTERVAL_FAULT_MS;
    p.onSent(t);
    CHECK(p.onAnswer(ErrorSet(), t + 100));       // gone: back to 10 min
    CHECK(!p.due(t + P::INTERVAL_MS - 1) && p.due(t + P::INTERVAL_MS));
  }

  TEST("poll: alarm flag");
  {
    P p;
    p.onAlarmFlagChanged(0);
    p.onUnitHeard(0);
    CHECK(!p.due(P::FIRST_AFTER_MS - 1));         // never before the first request
    uint32_t t = P::FIRST_AFTER_MS;
    p.onSent(t);
    p.onAnswer(ErrorSet(), t);
    CHECK(!p.due(t + 10000));                     // that change is served

    p.onAlarmFlagChanged(t + 10000);
    p.onAlarmFlagChanged(t + 12000);              // one request for both
    CHECK(!p.due(t + 10000 + P::AFTER_ALARM_MS - 1));
    CHECK(p.due(t + 10000 + P::AFTER_ALARM_MS) && p.due(t + 30000));
    p.onSent(t + 30000);
    p.onAnswer(ErrorSet(), t + 30100);
    CHECK(!p.due(t + 60000));
    t += 30000;

    p.onAlarmFlagChanged(t + P::INTERVAL_MS - 1000);  // a normal request in between
    p.onSent(t + P::INTERVAL_MS);
    p.onAnswer(ErrorSet(), t + P::INTERVAL_MS + 100);
    CHECK(!p.due(t + P::INTERVAL_MS + 60000));
    t += P::INTERVAL_MS;

    p.onAlarmFlagChanged(t + 60000);              // while the answer is awaited: asked again
    p.onSent(t + 63000);
    p.onAlarmFlagChanged(t + 63500);
    CHECK(!p.due(t + 63500 + P::AFTER_ALARM_MS));
    p.onAnswer(ErrorSet(), t + 64000);
    CHECK(!p.due(t + 63500 + P::AFTER_ALARM_MS - 1) && p.due(t + 63500 + P::AFTER_ALARM_MS));
  }

  TEST("poll: a missed answer: one quick retry, then the normal interval");
  for (int known = 0; known < 2; known++) {
    const uint32_t interval = known ? P::INTERVAL_FAULT_MS : P::INTERVAL_MS;
    P p;
    p.onUnitHeard(0);
    uint32_t t = P::FIRST_AFTER_MS;
    p.onSent(t);
    if (known) {
      p.onAnswer(setOf(27), t);
      t += interval;
      p.onSent(t);
    }
    p.onNoAnswer(t + 1500);
    CHECK(!p.due(t + 1500 + P::RETRY_AFTER_MS - 1) && p.due(t + 1500 + P::RETRY_AFTER_MS));
    t += 1500 + P::RETRY_AFTER_MS;
    p.onSent(t);                                  // the retry, missed too
    CHECK(!p.due(t + 1000));
    p.onNoAnswer(t + 1500);
    CHECK(!p.due(t + 1500 + P::RETRY_AFTER_MS));
    CHECK(!p.due(t + interval - 1) && p.due(t + interval));
    t += interval;
    p.onSent(t);                                  // a fresh miss has its own retry
    p.onNoAnswer(t + 1500);
    CHECK(!p.due(t + 1500 + P::RETRY_AFTER_MS - 1) && p.due(t + 1500 + P::RETRY_AFTER_MS));
    t += 1500 + P::RETRY_AFTER_MS;
    p.onSent(t);
    p.onAnswer(ErrorSet(), t + 100);              // the retry was answered
    CHECK(!p.due(t + P::INTERVAL_MS - 1) && p.due(t + P::INTERVAL_MS));
  }

  TEST("poll: a unit that never answers, a day in steps of 100 ms");
  {
    P p;
    p.onUnitHeard(0);
    uint32_t sent[400];
    int n = 0, reported = 0;
    uint32_t unknown_at = 0;
    for (uint32_t now = 0; now < 24UL * 3600 * 1000; now += 100) {
      if (p.waiting() && now - sent[n - 1] >= R::TIMEOUT_MS && p.onNoAnswer(now)) {
        reported++;
        unknown_at = now;
      }
      if (n < 400 && p.due(now)) { sent[n++] = now; p.onSent(now); }
    }
    CHECK(sent[0] == 20000 && sent[1] == 26500 && sent[2] == 626500 && sent[3] == 633000);
    CHECK(reported == 1 && unknown_at == 628000 && p.state() == P::UNKNOWN);
    // in pairs 6.5 s apart, 10 min between the pairs
    for (int i = 1; i < n; i++) {
      CHECK(sent[i] - sent[i - 1] == (i % 2 ? R::TIMEOUT_MS + P::RETRY_AFTER_MS : P::INTERVAL_MS));
    }
    CHECK(n == 286);
  }

  TEST("poll: alarm flag and retry");
  {
    P p;
    p.onUnitHeard(0);
    p.onSent(20000);
    p.onAlarmFlagChanged(20500);
    p.onNoAnswer(21500);
    CHECK(!p.due(20500 + P::AFTER_ALARM_MS - 1) && p.due(20500 + P::AFTER_ALARM_MS));
    p.onSent(23500);                              // serves both: this was the retry
    p.onNoAnswer(25000);
    CHECK(!p.due(25000 + P::RETRY_AFTER_MS) && !p.due(23500 + P::INTERVAL_MS - 1));
    p.onAlarmFlagChanged(40000);                  // still shortens the normal interval
    CHECK(!p.due(40000 + P::AFTER_ALARM_MS - 1) && p.due(40000 + P::AFTER_ALARM_MS));
    p.onSent(43000);                              // and has a retry of its own
    p.onNoAnswer(44500);
    CHECK(!p.due(44500 + P::RETRY_AFTER_MS - 1) && p.due(44500 + P::RETRY_AFTER_MS));
  }

  TEST("poll: refused once: quick retry, then the normal interval");
  {
    P p;
    p.onUnitHeard(0);
    p.onSent(20000);
    CHECK(!p.onRefused(20100));
    CHECK(p.refusals() == 1 && !p.waiting());
    CHECK(!p.due(20100 + P::RETRY_AFTER_MS - 1) && p.due(20100 + P::RETRY_AFTER_MS));
    p.onSent(25100);
    p.onNoAnswer(26600);                          // not refused again
    CHECK(p.refusals() == 0);
    CHECK(!p.due(25100 + P::INTERVAL_MS - 1) && p.due(25100 + P::INTERVAL_MS));

    P q;                                          // an answer in between
    q.onUnitHeard(0);
    q.onSent(20000);
    q.onRefused(20100);
    q.onSent(25100);
    q.onAnswer(ErrorSet(), 25200);
    CHECK(q.refusals() == 0);
    q.onSent(625100);
    q.onRefused(625200);
    CHECK(q.refusals() == 1 && q.due(625200 + P::RETRY_AFTER_MS));
  }

  TEST("poll: everything refused from the start: unknown after 10 min, then hourly");
  {
    P p;
    p.onUnitHeard(0);
    uint32_t sent[40];
    int n = 0, reported = 0;
    uint32_t unknown_at = 0;
    for (uint32_t now = 0; now < 24UL * 3600 * 1000; now += 100) {
      if (p.waiting() && now - sent[n - 1] >= 100 && p.onRefused(now)) {
        reported++;
        unknown_at = now;
      }
      if (n < 40 && p.due(now)) { sent[n++] = now; p.onSent(now); }
    }
    CHECK(sent[0] == 20000 && sent[1] == 25100 && sent[2] == 625100);
    CHECK(reported == 1 && unknown_at == 625200 && p.state() == P::UNKNOWN);
    CHECK(sent[3] == 625200 + P::AFTER_REFUSED_MS);
    for (int i = 3; i < n; i++) CHECK(sent[i] - sent[i - 1] == 100 + P::AFTER_REFUSED_MS);
    CHECK(n == 26);
  }

  TEST("poll: known fault, then refused: unknown after 2 min, then hourly");
  {
    P p;
    p.onUnitHeard(0);
    p.onSent(20000);
    p.onAnswer(setOf(27), 20100);
    CHECK(!p.due(139999) && p.due(140000));
    p.onSent(140000);
    CHECK(!p.onRefused(140100));
    CHECK(!p.due(145099) && p.due(145100));       // the quick retry
    p.onSent(145100);
    CHECK(!p.onRefused(145200));
    CHECK(p.refusals() == 2 && p.known() && p.current() == setOf(27));
    CHECK(!p.due(145200 + P::RETRY_AFTER_MS));    // no second one
    CHECK(!p.due(265099) && p.due(265100));       // 2 min
    p.onSent(265100);
    CHECK(p.onRefused(265200));
    CHECK(p.state() == P::UNKNOWN && p.current().empty());
    CHECK(!p.due(265200 + P::AFTER_REFUSED_MS - 1) && p.due(265200 + P::AFTER_REFUSED_MS));
  }

  TEST("poll: refused twice: the alarm flag still counts, no longer once unknown");
  {
    P p;
    p.onUnitHeard(0);
    p.onSent(20000);
    CHECK(!p.onRefused(20100));
    p.onSent(25100);
    CHECK(!p.onRefused(25200));
    CHECK(p.refusals() == 2 && p.state() == P::NOT_KNOWN_YET && !p.waiting());
    CHECK(!p.due(25100 + P::INTERVAL_MS - 1) && p.due(25100 + P::INTERVAL_MS));
    p.onAlarmFlagChanged(30000);
    CHECK(!p.due(30000 + P::AFTER_ALARM_MS - 1) && p.due(30000 + P::AFTER_ALARM_MS));
    p.onSent(33000);
    CHECK(p.onRefused(33100));                    // the third miss
    CHECK(p.state() == P::UNKNOWN && p.refusals() == 2);
    p.onAlarmFlagChanged(40000);
    CHECK(!p.due(33100 + P::AFTER_REFUSED_MS - 1) && p.due(33100 + P::AFTER_REFUSED_MS));
  }

  TEST("poll: the hourly wait ends with an answer or with a timeout");
  {
    P p;
    p.onUnitHeard(0);
    p.onSent(20000);  p.onRefused(20100);
    p.onSent(25100);  p.onRefused(25200);
    p.onSent(625100); CHECK(p.onRefused(625200));
    P q = p;
    uint32_t t = 625200 + P::AFTER_REFUSED_MS;

    p.onSent(t);                                  // answered
    CHECK(p.onAnswer(ErrorSet(), t + 100));
    CHECK(p.state() == P::KNOWN && p.refusals() == 0);
    CHECK(!p.due(t + P::INTERVAL_MS - 1) && p.due(t + P::INTERVAL_MS));

    q.onSent(t);                                  // not refused any more, but lost
    CHECK(!q.onNoAnswer(t + 1500));
    CHECK(q.state() == P::UNKNOWN && q.refusals() == 0);
    CHECK(!q.due(t + 1500 + P::RETRY_AFTER_MS - 1) && q.due(t + 1500 + P::RETRY_AFTER_MS));
    t += 1500 + P::RETRY_AFTER_MS;
    q.onSent(t);
    CHECK(!q.onNoAnswer(t + 1500));
    CHECK(!q.due(t + P::INTERVAL_MS - 1) && q.due(t + P::INTERVAL_MS));
  }

  TEST("poll: refusals count as misses, an answer starts the count again");
  {
    P p;
    p.onUnitHeard(0);
    uint32_t t = 20000;
    p.onSent(t);
    CHECK(p.onAnswer(setOf(27), t + 100));
    CHECK(p.due(t + P::INTERVAL_FAULT_MS));       // back to normal

    bool forgotten[3];                            // refusals count as misses
    for (int i = 0; i < 3; i++) { p.onSent(t); forgotten[i] = p.onRefused(t); }
    CHECK(!forgotten[0] && !forgotten[1] && forgotten[2] && !p.known());
  }

  TEST("poll: three misses in a row, unknown reported once, then known again");
  {
    P p;
    p.onUnitHeard(0);
    uint32_t t = 20000;
    p.onSent(t);
    p.onAnswer(setOf(27), t);
    p.onSent(t); CHECK(!p.onNoAnswer(t));
    p.onSent(t); CHECK(!p.onNoAnswer(t));
    CHECK(p.known() && p.current() == setOf(27));
    CHECK(p.due(t + P::INTERVAL_FAULT_MS));       // still the 2 min of the known fault
    p.onSent(t); CHECK(!p.onAnswer(setOf(27), t));  // an answer starts the count again
    p.onSent(t); CHECK(!p.onNoAnswer(t));
    p.onSent(t); CHECK(!p.onNoAnswer(t));
    p.onSent(t); CHECK(p.onNoAnswer(t));
    CHECK(!p.known() && p.state() == P::UNKNOWN && p.current().empty());
    CHECK(!p.due(t + P::RETRY_AFTER_MS - 1) && p.due(t + P::RETRY_AFTER_MS));
    p.onSent(t); CHECK(!p.onNoAnswer(t));
    CHECK(!p.due(t + P::INTERVAL_MS - 1) && p.due(t + P::INTERVAL_MS));  // no fault known: 10 min
    for (int i = 0; i < 300; i++) { p.onSent(t); CHECK(!p.onNoAnswer(t)); }
    p.onSent(t);
    CHECK(p.onAnswer(ErrorSet(), t));             // empty as before, but known now
    CHECK(p.known());
  }

  TEST("poll: never answered from the start: unknown after the third, once");
  for (int refuse = 0; refuse < 2; refuse++) {
    P p;
    CHECK(p.state() == P::NOT_KNOWN_YET);
    p.onUnitHeard(0);
    for (int i = 1; i <= 5; i++) {
      p.onSent(20000);
      CHECK((refuse ? p.onRefused(21500) : p.onNoAnswer(21500)) == (i == 3));
      CHECK(p.state() == (i < 3 ? P::NOT_KNOWN_YET : P::UNKNOWN));
      CHECK(!p.known() && p.current().empty());
    }
    p.onSent(30000);
    CHECK(p.onAnswer(ErrorSet(), 30100) && p.state() == P::KNOWN);
    p.reset();
    CHECK(p.state() == P::NOT_KNOWN_YET);
  }

  TEST("poll: a miss before the first answer is no 'unknown'");
  {
    P p;
    p.onUnitHeard(0);
    p.onSent(20000); CHECK(!p.onNoAnswer(21500));
    p.onSent(26500); CHECK(!p.onRefused(26600));
    CHECK(p.state() == P::NOT_KNOWN_YET);
    p.onSent(626500); CHECK(p.onAnswer(ErrorSet(), 626600));
    CHECK(p.state() == P::KNOWN);
  }

  TEST("poll: millis() roll-over");
  {
    P p;
    uint32_t t = 0xFFFFFFFFu - 5000;
    p.onUnitHeard(t);
    CHECK(!p.due(t) && !p.due(t + P::FIRST_AFTER_MS - 1) && p.due(t + P::FIRST_AFTER_MS));
    p.onSent(t);
    p.onAnswer(ErrorSet(), t);
    CHECK(!p.due(t + P::INTERVAL_MS - 1) && p.due(t + P::INTERVAL_MS));
    p.onAlarmFlagChanged(0xFFFFFFFFu);
    CHECK(!p.due(P::AFTER_ALARM_MS - 2) && p.due(P::AFTER_ALARM_MS - 1));
    p.onSent(t);
    p.onRefused(t);
    CHECK(!p.due(t + P::RETRY_AFTER_MS - 1) && p.due(t + P::RETRY_AFTER_MS));
    p.onSent(t);
    p.onRefused(t);
    CHECK(!p.due(t + P::INTERVAL_MS - 1) && p.due(t + P::INTERVAL_MS));
    p.onSent(t);
    CHECK(p.onRefused(t));
    CHECK(!p.due(t + P::AFTER_REFUSED_MS - 1) && p.due(t + P::AFTER_REFUSED_MS));
  }

  printf("\n%d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
