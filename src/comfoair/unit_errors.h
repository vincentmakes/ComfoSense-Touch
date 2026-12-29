#ifndef COMFOAIR_UNIT_ERRORS_H
#define COMFOAIR_UNIT_ERRORS_H

// The unit's active errors: what they are called, how the answer of the unit
// is read, and when the bridge asks. Header-only, no Arduino dependency, no
// heap: host-tested in test/host/unit_errors_test.cpp. Nothing here sends a
// frame or a message; the time (millis()) always comes from the caller.
//
// Sources: aiocomfoconnect docs/PROTOCOL-RMI.md ("ERROR Unit commands",
// "Error list", numbering of "Firmware 1.4.0+") and docs/PROTOCOL.md
// ("ComfoControl CAN/RMI Protocol"); Zehnder's service manual, 6.3
// "Malfunction alerts on the display of the unit".
//
// The question and the answer:
//   - Request: 80 03 01 (GETACTIVEERRORS, unit ERROR 03, subunit 01), one
//     frame from us (node 0x11) to the unit (node 0x01).
//   - Answer: 32 bytes, a bit set. Byte j, bit i (0 = least significant) is
//     error id j * 8 + i. Bit 0 (id 0) is no error of the list: it is ignored.
//   - 32 bytes do not fit one frame: byte 0 of every frame is the block index
//     from 0, then up to 7 bytes; the last frame has 0x80 added to its index:
//       00 + 7, 01 + 7, 02 + 7, 03 + 7, 84 + 4 bytes.
//   - CAN id: 0x1F000000 + source + (destination << 6) + (counter << 12)
//     + (multi message << 14) + (error << 15) + (request << 16) + (seq << 17).
//     An answer has the sequence number of its request.
//
// Names (ErrorSet::name()):
//   - The name on the unit's own display: the part in parentheses of the RMI
//     list; where that list has none, the service manual's. The two sources
//     differ at 30, 45 and 59: there the manual's display name is used.
//   - An id without a name in both is shown as "ERROR <code>".
//   - Code = 1000 + id, the number the ComfoSense C shows.
//   - Some ids are a state and not a fault (isFault()): they are part of the
//     set, but must not raise an alert.
//   - Every fault is shown. A new one turns the screen on at night, except 78,
//     the external filter alarm (wakesScreen()).
//
// Joining the answer (ErrorReply):
//   - Only frames with our sequence number count, and only while an answer is
//     expected. The unit's single-frame answer without the error bit belongs
//     to an older command and is ignored; with the error bit the unit refused
//     the request.
//   - A lost, repeated, too long or too short frame spoils the whole answer
//     (BROKEN): a set with a hole would show an error as gone.
//   - The wait is ended by poll(), 1500 ms after the request. Read the waiting
//     CAN frames first, then call poll(): an answer that waited in the receive
//     queue while the main loop was busy still counts.
//   - The sequence number has two bits: our fourth message after the request
//     has the same one again, and the unit's answer to it (an error bit above
//     all) could be taken for ours. From that message on the wait is over,
//     without an answer: sequenceReused(), to be called before onFrame().
//   - For the log only: why the last wait ended without an answer
//     (missReason()) and the raw bytes of the frames taken for it, the one
//     that broke or refused it included (formatReceived()). Both stay until
//     the next expect(). Nothing is decided from them.
//
// When to ask (ErrorPoll):
//   - First 20 s after the unit was first heard, then every 10 min, every
//     2 min while the known set has a fault.
//   - 3 s after the unit's alarm flag (PDO 17) changed. More changes within
//     the 3 s, or any request sent meanwhile, make no extra request. Never
//     before the first request.
//   - Never while an answer is awaited.
//   - A missed answer (none, a broken one, a refusal): asked once more 5 s
//     later, the quick retry. A retry is never followed by another one: when
//     it is missed too, the next request comes after the normal interval,
//     counted from the retry (or after an alarm flag), and has its own retry.
//     So at most one quick retry per other request, also while the errors are
//     unknown. A request sent while the retry is owed is the retry.
//   - Two or more requests in a row refused: no quick retry. While the errors
//     are not UNKNOWN yet the next request comes after the normal interval (or
//     after an alarm flag). Once they are UNKNOWN it comes 1 hour after the
//     last refusal, and the alarm flag does not shorten that. An answer or a
//     missing one ends the row, and the rules above apply again.
//   - 3 requests in a row without an answer (retries and refusals count like
//     any other): state() is UNKNOWN, a known set is forgotten. The same when
//     nothing was known since the start.

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

namespace comfoair {

// The request bytes: GETACTIVEERRORS, unit ERROR, subunit 1.
const uint8_t ERROR_REQUEST[3] = { 0x80, 0x03, 0x01 };

// ============================================================================
// Which errors are active, and their texts
// ============================================================================

class ErrorSet {
 public:
  static const size_t BYTES = 32;

  // Longest texts, without the terminating NUL (a buffer needs one more).
  static const size_t NAME_MAX_LEN = 25;      // shownName(): "GROUND_HEAT_CONNECT ERROR"
  static const size_t LINES_MAX_LEN = 26;     // screenLines(): a name plus a '\n'
  static const size_t IDS_PAYLOAD_MAX = 911;  // formatIds(): "1,2,3,...,255"
  static const size_t TEXT_PAYLOAD_MAX = 30;  // formatText(): a name, a space, the code

  // Characters per line that screenLines() aims for.
  static const uint8_t LINE_CHARS = 14;

  ErrorSet() { clear(); }

  // From the 32 bytes of the unit's answer.
  explicit ErrorSet(const uint8_t* bytes) {
    memcpy(bits_, bytes, BYTES);
    bits_[0] &= 0xFE;  // id 0 is no error
  }

  void clear() { memset(bits_, 0, BYTES); }
  void add(uint8_t id) { if (id != 0) bits_[id >> 3] |= (uint8_t)(1u << (id & 7)); }

  bool has(uint8_t id) const { return (bits_[id >> 3] >> (id & 7)) & 1; }
  bool empty() const { return next(0) == 0; }

  uint8_t count() const {
    uint8_t n = 0;
    for (uint8_t id = next(0); id != 0; id = next(id)) n++;
    return n;
  }

  // The lowest active id above 'after', 0 = no more. Ids ascending:
  //   for (uint8_t id = set.next(0); id != 0; id = set.next(id)) ...
  uint8_t next(uint8_t after) const {
    for (unsigned id = after + 1u; id <= 255; id++) {
      if (has((uint8_t)id)) return (uint8_t)id;
    }
    return 0;
  }

  bool operator==(const ErrorSet& o) const { return memcmp(bits_, o.bits_, BYTES) == 0; }
  bool operator!=(const ErrorSet& o) const { return !(*this == o); }

  // ---- fault or state ------------------------------------------------------

  static bool isFault(uint8_t id) {
    switch (id) {
      case 0:    // no error
      case 77:   // filter change now: the screen's filter line shows it
      case 79:   // filter change soon: the same
      case 80:   // service mode
      case 89:   // bypass in manual mode
      case 96:   // ComfoHood activated
      case 100:  // error analysis in progress
        return false;
      default:
        return true;
    }
  }

  bool anyFault() const { return firstFault() != 0; }

  // The lowest active fault id, 0 = none.
  uint8_t firstFault() const {
    for (uint8_t id = next(0); id != 0; id = next(id)) {
      if (isFault(id)) return id;
    }
    return 0;
  }

  // ---- faults that turn the screen on at night -----------------------------

  // 78 is shown like every fault, but a dirty external filter can wait until
  // morning (owner's decision, December 2026).
  static bool wakesScreen(uint8_t id) { return isFault(id) && id != 78; }

  bool anyWakingFault() const {
    for (uint8_t id = next(0); id != 0; id = next(id)) {
      if (wakesScreen(id)) return true;
    }
    return false;
  }

  // This set has a waking fault that 'before' did not have.
  bool gainedWakingFault(const ErrorSet& before) const {
    for (uint8_t id = next(0); id != 0; id = next(id)) {
      if (wakesScreen(id) && !before.has(id)) return true;
    }
    return false;
  }

  // ---- names ---------------------------------------------------------------

  // The number the ComfoSense C shows.
  static uint16_t code(uint8_t id) { return (uint16_t)(1000 + id); }

  // The name on the unit's own display, NULL when there is none.
  // (m) = from the service manual, the RMI list has no name. At 30, 45 and 59
  // the two sources differ: the manual's display name is used.
  static const char* name(uint8_t id) {
    switch (id) {
      case 21: return "DANGER! OVERHEATING!";
      case 22: return "TEMP_HRU ERROR";
      case 23: return "SENSOR_ETA ERROR";
      case 24: return "TEMP_SENSOR_ETA ERROR";
      case 25: return "SENSOR_EHA ERROR";
      case 26: return "TEMP_SENSOR_EHA ERROR";
      case 27: return "SENSOR_ODA ERROR";
      case 28: return "TEMP_SENSOR_ODA ERROR";
      case 29: return "SENSOR_ODA ERROR";            // (m)
      case 30: return "TEMP_SENSOR_ODA ERROR";       // RMI list: TEMP_SENSOR_P-ODA ERROR
      case 31: return "SENSOR_SUP ERROR";
      case 32: return "TEMP_SENSOR_SUP ERROR";
      case 33: return "INIT ERROR";
      case 35: return "PREHEAT_LOCATION ERROR";
      case 37: return "PREHEAT ERROR";
      case 38: return "PREHEAT ERROR";
      case 39: return "SENSOR_ETA ERROR";
      case 41: return "SENSOR_EHA ERROR";
      case 43: return "SENSOR_ODA ERROR";
      case 45: return "SENSOR_ODA ERROR";            // RMI list: SENSOR_P-ODA ERROR
      case 47: return "SENSOR_SUP ERROR";
      case 49: return "SENSOR_EHA ERROR";
      case 50: return "SENSOR_SUP ERROR";
      case 51: return "FAN_EHA ERROR";
      case 52: return "FAN_SUP ERROR";
      case 53: return "EXT_PRESSURE_EHA ERROR";
      case 54: return "EXT_PRESSURE_SUP ERROR";
      case 55: return "FAN_EHA ERROR";
      case 56: return "FAN_SUP ERROR";
      case 57: return "AIRFLOW_EHA ERROR";
      case 58: return "AIRFLOW_SUP ERROR";
      case 59: return "PREHEAT ERROR";               // RMI list: TEMPCONTROL_P-ODA ERROR
      case 60: return "TEMPCONTROL_SUP ERROR";
      case 61: return "TEMP_SUP_MIN ERROR";
      case 62: return "UNBALANCE ERROR";
      case 63: return "POSTHEAT_CONNECT ERROR";
      case 64: return "CCOOL_TEMP ERROR";
      case 65: return "T_ROOM_PRES ERROR";
      case 66: return "RF_PRES ERROR";
      case 67: return "OPTION_BOX CONNECT ERROR";
      case 68: return "PREHEAT_PRES ERROR";
      case 69: return "POSTHEAT_CONNECT ERROR";
      case 70: return "ANALOG_1_PRES ERROR";
      case 71: return "ANALOG_2_PRES ERROR";
      case 72: return "ANALOG_3_PRES ERROR";
      case 73: return "ANALOG_4_PRES ERROR";
      case 74: return "HOOD_CONNECT ERROR";
      case 75: return "CCOOL_CONNECT ERROR";
      case 76: return "GROUND_HEAT_CONNECT ERROR";
      case 77: return "CHANGE FILTERS NOW";          // (m)
      case 78: return "EXTERNAL FILTER ALARM";       // (m)
      case 79: return "EXPECT FILTER CHANGE SOON";   // (m)
      case 80: return "SERVICE MODE";
      case 81: return "PREHEAT ERROR";
      case 82: return "HOOD_TEMP ERROR";
      case 83: return "POSTHEAT_TEMP ERROR";
      case 84: return "GROUND_HEAT_TEMP ERROR";
      case 85: return "ANALOG_1_IN ERROR";
      case 86: return "ANALOG_2_IN ERROR";
      case 87: return "ANALOG_3_IN ERROR";
      case 88: return "ANALOG_4_IN ERROR";
      case 90: return "COMFOCOOL_HEAT ERROR";        // (m)
      case 91: return "CCOOL_COMPRESSOR ERROR";
      case 92: return "CCOOL_TEMP ERROR";
      case 93: return "CCOOL_TEMP ERROR";
      case 94: return "CCOOL_TEMP ERROR";
      case 95: return "HOOD_TEMP ERROR";
      case 99: return "CONFIGURATION ERROR";         // (m)
      default: return NULL;
    }
  }

  // ---- texts ---------------------------------------------------------------
  // Every function here writes at most n bytes including the NUL and returns
  // false when the buffer was too small. The text is then empty, never a part
  // of it (except formatLog(), which ends with "...").

  // The name, or "ERROR <code>" for an id without one.
  static bool shownName(uint8_t id, char* buf, size_t n) {
    Out out(buf, n);
    putName(out, id);
    return out.finish();
  }

  // The shown name for a narrow slot of two lines: at most one '\n'.
  //   1. Up to LINE_CHARS characters: one line.
  //   2. Broken at a space, when both lines then fit.
  //   3. Else at a space or after '_' or '-'.
  // In 2 and 3 the break that makes the longer line shortest wins, on a tie a
  // space, then the first one. A space becomes the '\n', nothing else is lost.
  static bool screenLines(uint8_t id, char* buf, size_t n) {
    Out out(buf, n);
    const char* fixed = screenLinesOverride(id);
    if (fixed) {
      out.put(fixed);
      return out.finish();
    }

    char text[NAME_MAX_LEN + 1];
    shownName(id, text, sizeof(text));
    const size_t len = strlen(text);
    if (len <= LINE_CHARS) {
      out.put(text);
      return out.finish();
    }

    size_t at = 0;             // characters of the first line, 0 = no break found
    size_t best = len;         // length of the longer line
    for (size_t i = 1; i + 1 < len; i++) {
      if (text[i] != ' ') continue;
      size_t longer = longerOf(i, len - i - 1);
      if (longer < best) { best = longer; at = i; }
    }
    if (at == 0 || best > LINE_CHARS) {
      for (size_t i = 1; i + 1 < len; i++) {
        if (text[i] != '_' && text[i] != '-') continue;
        size_t longer = longerOf(i + 1, len - i - 1);
        if (longer < best) { best = longer; at = i + 1; }
      }
    }
    if (at == 0) {
      out.put(text);
      return out.finish();
    }
    out.put(text, at);
    out.put("\n");
    out.put(text + at + (text[at] == ' ' ? 1 : 0));
    return out.finish();
  }

  // Characters of the longest line of a text.
  static size_t longestLine(const char* text) {
    size_t best = 0, line = 0;
    for (; *text; text++) {
      line = (*text == '\n') ? 0 : line + 1;
      if (line > best) best = line;
    }
    return best;
  }

  // MQTT payload "errors": all active ids ascending, "27,43", or "none".
  bool formatIds(char* buf, size_t n) const {
    Out out(buf, n);
    if (empty()) out.put("none");
    for (uint8_t id = next(0); id != 0; id = next(id)) {
      if (out.length() > 0) out.put(",");
      out.number(id);
    }
    return out.finish();
  }

  // MQTT payload for people: the first fault, "SENSOR_ODA ERROR 1027"
  // ("ERROR 1097" without a name), or "none" without a fault.
  bool formatText(char* buf, size_t n) const {
    Out out(buf, n);
    uint8_t id = firstFault();
    if (id == 0) {
      out.put("none");
    } else {
      putName(out, id);
      if (name(id)) {
        out.put(" ");
        out.number(code(id));
      }
    }
    return out.finish();
  }

  // One line for the web log: "27 SENSOR_ODA ERROR (1027), 97 ERROR 1097", or
  // "none". What does not fit is left out in whole items and the line ends
  // with "..." (return value false).
  bool formatLog(char* buf, size_t n) const {
    static const size_t MORE_LEN = 5;  // ", ..."
    Out out(buf, n);
    if (empty()) {
      out.put("none");
      return out.finish();
    }
    for (uint8_t id = next(0); id != 0; id = next(id)) {
      char text[2 + 4 + NAME_MAX_LEN + 7 + 1];  // ", " "255 " name " (1255)"
      Out item(text, sizeof(text));
      if (out.length() > 0) item.put(", ");
      item.number(id);
      item.put(" ");
      putName(item, id);
      if (name(id)) {
        item.put(" (");
        item.number(code(id));
        item.put(")");
      }
      size_t reserve = next(id) != 0 ? MORE_LEN : 0;
      if (out.length() + item.length() + reserve + 1 > n) {
        out.put(out.length() > 0 ? ", ..." : "...");
        out.finish();
        return false;
      }
      out.put(text);
    }
    return out.finish();
  }

  // Strict reader of the formatIds() payload (not NUL-terminated): "none", or
  // ids 1..255 of 1 to 3 digits separated by single commas, in any order.
  // Anything else: false, *out untouched.
  static bool parseIds(const char* payload, size_t len, ErrorSet* out) {
    if (!payload || len == 0) return false;
    ErrorSet set;
    if (len == 4 && memcmp(payload, "none", 4) == 0) {
      *out = set;
      return true;
    }
    unsigned value = 0;
    uint8_t digits = 0;
    for (size_t i = 0; i <= len; i++) {
      if (i == len || payload[i] == ',') {
        if (digits == 0 || value == 0 || value > 255) return false;
        set.add((uint8_t)value);
        value = 0;
        digits = 0;
        continue;
      }
      char c = payload[i];
      if (c < '0' || c > '9' || ++digits > 3) return false;
      value = value * 10 + (unsigned)(c - '0');
    }
    *out = set;
    return true;
  }

 private:
  // Bounded text writer: a piece that does not fit is not written at all and
  // spoils the text.
  class Out {
   public:
    Out(char* buf, size_t n) : buf_(buf), n_(n), len_(0), ok_(n > 0) {
      if (n_ > 0) buf_[0] = '\0';
    }
    void put(const char* s) { put(s, strlen(s)); }
    void put(const char* s, size_t k) {
      if (!ok_ || k >= n_ - len_) { ok_ = false; return; }
      memcpy(buf_ + len_, s, k);
      len_ += k;
      buf_[len_] = '\0';
    }
    void number(unsigned v) {
      char d[5];
      size_t i = sizeof(d);
      do { d[--i] = (char)('0' + v % 10); v /= 10; } while (v && i > 0);
      put(d + i, sizeof(d) - i);
    }
    size_t length() const { return len_; }
    // The end: an incomplete text is emptied.
    bool finish() {
      if (!ok_ && n_ > 0) buf_[0] = '\0';
      return ok_;
    }

   private:
    char* buf_;
    size_t n_;
    size_t len_;
    bool ok_;
  };

  static size_t longerOf(size_t a, size_t b) { return a > b ? a : b; }

  static void putName(Out& out, uint8_t id) {
    const char* known = name(id);
    if (known) {
      out.put(known);
    } else {
      out.put("ERROR ");
      out.number(code(id));
    }
  }

  // ==== PER-ID OVERRIDES OF screenLines() ===================================
  // For a name whose lines by the rule are too wide in pixels on the screen
  // (at most one '\n', at most LINES_MAX_LEN characters). The place takes
  // 137 px (as the widest filter line, the Dutch one) in Montserrat 14:
  // checked for every id with scripts/screen-render/scripts/unit_errors.txt.
  static const char* screenLinesOverride(uint8_t id) {
    switch (id) {
      case 90: return "COMFOCOOL_\nHEAT ERROR";       // COMFOCOOL_HEAT is 144 px
      // CCOOL_COMPRESSOR is 164 px, COMPRESSOR ERROR 159 px: the name does not
      // fit and no break fits, so it is shortened with a dot (owner's decision,
      // December 2026). name() keeps the full name for MQTT and the web log.
      case 91: return "CCOOL_COMPR.\nERROR";
      default: return NULL;
    }
  }
  // ==========================================================================

  uint8_t bits_[BYTES];
};

// ============================================================================
// Joins the frames of the unit's answer
// ============================================================================

class ErrorReply {
 public:
  static const uint8_t NODE_US = 0x11;
  static const uint8_t NODE_UNIT = 0x01;
  static const uint32_t TIMEOUT_MS = 1500;

  enum Result {
    IGNORED,   // not a frame of the awaited answer
    PARTIAL,   // taken, more to come
    COMPLETE,  // all 32 bytes are in bytes()
    REFUSED,   // the unit answered with the error bit: it does not know the request
    BROKEN     // ours, but a frame is missing, repeated or has a wrong length
  };

  // Why the last wait ended without an answer (a refusal is a Result only)
  enum MissReason {
    NO_MISS,               // still waiting, answered, refused, or nothing asked yet
    MISS_TIMEOUT,
    MISS_BROKEN,
    MISS_SEQUENCE_REUSED
  };

  // One frame more than an answer can have before it is COMPLETE or BROKEN
  static const uint8_t RECORDED_FRAMES = 6;
  // Longest text of formatReceived(): "255 frames: ", then 8 bytes per frame
  // as "00 " without the last space, " | " between the frames.
  static const size_t RECEIVED_TEXT_MAX = 12 + RECORDED_FRAMES * 23 + (RECORDED_FRAMES - 1) * 3;

  ErrorReply() : waiting_(false), seq_(0), sent_(0), next_(0), len_(0), asked_at_(0),
                 miss_(NO_MISS), received_(0) {
    memset(bytes_, 0, sizeof(bytes_));
    memset(raw_, 0, sizeof(raw_));
    memset(raw_len_, 0, sizeof(raw_len_));
  }

  // The request was sent with this sequence number (0..3).
  // sent: how many messages we have sent so far, this request included.
  void expect(uint8_t seq, uint32_t now_ms, uint32_t sent = 0) {
    waiting_ = true;
    seq_ = seq & 0x3;
    sent_ = sent;
    next_ = 0;
    len_ = 0;
    asked_at_ = now_ms;
    miss_ = NO_MISS;
    received_ = 0;
  }

  // Call before onFrame() with the number of messages sent so far. True once
  // when a later one of ours has the sequence number of the request: the wait
  // has ended without an answer.
  bool sequenceReused(uint32_t sent) {
    if (!waiting_ || (uint32_t)(sent - sent_) < SEQUENCES) return false;
    waiting_ = false;
    miss_ = MISS_SEQUENCE_REUSED;
    return true;
  }

  // Every received CAN frame. COMPLETE, REFUSED and BROKEN end the wait.
  // The time is not used here, see poll().
  Result onFrame(uint32_t can_id, const uint8_t* data, uint8_t len, bool rtr, uint32_t /*now_ms*/) {
    if (!waiting_ || rtr) return IGNORED;
    if (((can_id >> 24) & 0x1F) != 0x1F) return IGNORED;       // not an RMI frame
    if ((can_id & 0x3F) != NODE_UNIT) return IGNORED;
    if (((can_id >> 6) & 0x3F) != NODE_US) return IGNORED;
    if ((can_id >> 16) & 1) return IGNORED;                    // a request
    if (((can_id >> 17) & 3) != seq_) return IGNORED;
    if ((can_id >> 15) & 1) {
      record(data, len);
      return end(REFUSED);
    }
    if (!((can_id >> 14) & 1)) return IGNORED;                 // answer to an older command

    record(data, len);
    if (len == 0 || len > 8 || !data) return end(BROKEN);
    const bool last = (data[0] & 0x80) != 0;
    const uint8_t payload = (uint8_t)(len - 1);
    if ((data[0] & 0x7F) != next_) return end(BROKEN);         // lost or repeated frame
    if (!last && payload != BLOCK) return end(BROKEN);         // only the last one may be short
    if (len_ + payload > ErrorSet::BYTES) return end(BROKEN);
    memcpy(bytes_ + len_, data + 1, payload);
    len_ = (uint8_t)(len_ + payload);
    next_++;
    if (!last) return PARTIAL;
    return end(len_ == ErrorSet::BYTES ? COMPLETE : BROKEN);
  }

  // An answer is awaited and its time is over.
  bool timedOut(uint32_t now_ms) const {
    return waiting_ && (uint32_t)(now_ms - asked_at_) >= TIMEOUT_MS;
  }

  // Call regularly, after the received frames were handed to onFrame(). True
  // once when the time is over: the wait has ended without an answer.
  bool poll(uint32_t now_ms) {
    if (!timedOut(now_ms)) return false;
    waiting_ = false;
    miss_ = MISS_TIMEOUT;
    return true;
  }

  bool waiting() const { return waiting_; }

  // The 32 bytes after COMPLETE, valid until the next expect().
  const uint8_t* bytes() const { return bytes_; }

  MissReason missReason() const { return miss_; }

  // For the log; "" for NO_MISS.
  const char* missReasonName() const {
    switch (miss_) {
      case MISS_TIMEOUT:         return "timeout";
      case MISS_BROKEN:          return "broken";
      case MISS_SEQUENCE_REUSED: return "sequence number reused";
      case NO_MISS:              break;
    }
    return "";
  }

  // Frames taken since the last expect().
  uint8_t receivedFrames() const { return received_; }

  // The frames taken since the last expect(), block index byte first:
  // "0 frames", "1 frame: 00 01 02", "2 frames: 00 01 02 | 01 08". A frame
  // without bytes, or with an impossible length, is "no bytes". Returns the
  // length of the text. A text that does not fit is cut, always terminated.
  size_t formatReceived(char* buf, size_t size) const {
    if (!buf || size == 0) return 0;
    buf[0] = '\0';
    size_t n = 0;
    char piece[8];
    snprintf(piece, sizeof(piece), "%u", (unsigned)received_);
    append(buf, size, &n, piece);
    append(buf, size, &n, received_ == 1 ? " frame" : " frames");
    for (uint8_t f = 0; f < received_ && f < RECORDED_FRAMES; f++) {
      append(buf, size, &n, f == 0 ? ": " : " | ");
      if (raw_len_[f] == 0) append(buf, size, &n, "no bytes");
      for (uint8_t i = 0; i < raw_len_[f]; i++) {
        snprintf(piece, sizeof(piece), i == 0 ? "%02X" : " %02X", (unsigned)raw_[f][i]);
        append(buf, size, &n, piece);
      }
    }
    return n;
  }

 private:
  static const uint8_t BLOCK = 7;
  static const uint32_t SEQUENCES = 4;   // 0..3, then again from 0

  Result end(Result r) {
    waiting_ = false;
    if (r == BROKEN) miss_ = MISS_BROKEN;
    return r;
  }

  // Log only. Never reads more than 8 bytes.
  void record(const uint8_t* data, uint8_t len) {
    if (received_ < RECORDED_FRAMES) {
      const uint8_t n = (data && len <= 8) ? len : 0;
      if (n > 0) memcpy(raw_[received_], data, n);
      raw_len_[received_] = n;
    }
    if (received_ < 255) received_++;
  }

  // Adds as much of s as fits; *n < size before and after.
  static void append(char* buf, size_t size, size_t* n, const char* s) {
    while (*s && *n + 1 < size) buf[(*n)++] = *s++;
    buf[*n] = '\0';
  }

  bool waiting_;
  uint8_t seq_;
  uint32_t sent_;      // messages sent up to and including the request
  uint8_t next_;       // index of the next block
  uint8_t len_;        // bytes joined so far
  uint32_t asked_at_;
  uint8_t bytes_[ErrorSet::BYTES];
  MissReason miss_;
  uint8_t received_;   // frames taken, also those raw_ has no room for
  uint8_t raw_[RECORDED_FRAMES][8];
  uint8_t raw_len_[RECORDED_FRAMES];
};

// ============================================================================
// When to ask, and what is known
// ============================================================================

class ErrorPoll {
 public:
  static const uint32_t FIRST_AFTER_MS = 20UL * 1000;             // after the unit was first heard
  static const uint32_t INTERVAL_MS = 10UL * 60 * 1000;
  static const uint32_t INTERVAL_FAULT_MS = 2UL * 60 * 1000;      // while a fault is known
  static const uint32_t AFTER_ALARM_MS = 3UL * 1000;              // after the alarm flag changed
  static const uint32_t RETRY_AFTER_MS = 5UL * 1000;              // after a missed answer, once
  static const uint32_t AFTER_REFUSED_MS = 60UL * 60 * 1000;      // after MAX_REFUSALS in a row, only while UNKNOWN
  static const uint8_t MAX_REFUSALS = 2;
  static const uint8_t MAX_MISSES = 3;                            // then the errors are UNKNOWN

  enum State {
    NOT_KNOWN_YET,  // since the start no answer, and not yet MAX_MISSES requests in a row
    KNOWN,          // current() is the last answer
    UNKNOWN         // the last MAX_MISSES requests, or more, had no answer
  };

  ErrorPoll() { reset(); }

  void reset() {
    heard_ = false;
    heard_at_ = 0;
    asked_ = false;
    asked_at_ = 0;
    waiting_ = false;
    retry_owed_ = false;
    is_retry_ = false;
    missed_at_ = 0;
    refusals_ = 0;
    alarm_ = false;
    alarm_at_ = 0;
    misses_ = 0;
    state_ = NOT_KNOWN_YET;
    current_.clear();
  }

  // Any CAN frame from the unit; only the first one counts.
  void onUnitHeard(uint32_t now_ms) {
    if (heard_) return;
    heard_ = true;
    heard_at_ = now_ms;
  }

  // The unit's alarm flag (PDO 17) changed its value.
  void onAlarmFlagChanged(uint32_t now_ms) {
    if (alarm_) return;  // the 3 s run from the first change
    alarm_ = true;
    alarm_at_ = now_ms;
  }

  // A request should be sent now. Stays true until onSent().
  bool due(uint32_t now_ms) const {
    if (!heard_ || waiting_) return false;
    if (!asked_) return since(heard_at_, now_ms) >= FIRST_AFTER_MS;
    if (refusals_ >= MAX_REFUSALS && state_ == UNKNOWN) {
      return since(missed_at_, now_ms) >= AFTER_REFUSED_MS;
    }
    if (retry_owed_ && since(missed_at_, now_ms) >= RETRY_AFTER_MS) return true;
    if (alarm_ && since(alarm_at_, now_ms) >= AFTER_ALARM_MS) return true;
    return since(asked_at_, now_ms) >= (current_.anyFault() ? INTERVAL_FAULT_MS : INTERVAL_MS);
  }

  // The request was sent. One of onAnswer() / onRefused() / onNoAnswer() must
  // follow, nothing is due before.
  void onSent(uint32_t now_ms) {
    asked_ = true;
    asked_at_ = now_ms;
    waiting_ = true;
    is_retry_ = retry_owed_;
    retry_owed_ = false;
    alarm_ = false;
  }

  // The unit answered. True: the set changed or was not known before. For
  // gainedWakingFault() copy current() before this call.
  bool onAnswer(const ErrorSet& set, uint32_t /*now_ms*/) {
    bool changed = !known() || set != current_;
    waiting_ = false;
    misses_ = 0;
    refusals_ = 0;
    state_ = KNOWN;
    current_ = set;
    return changed;
  }

  // The unit refused the request. True: see onNoAnswer().
  bool onRefused(uint32_t now_ms) {
    if (refusals_ < MAX_REFUSALS) refusals_++;
    return miss(now_ms);
  }

  // Timeout, a broken answer or a reused sequence number. True once, when
  // state() has just become UNKNOWN: current() is empty from now on.
  bool onNoAnswer(uint32_t now_ms) {
    refusals_ = 0;
    return miss(now_ms);
  }

  State state() const { return state_; }
  bool known() const { return state_ == KNOWN; }
  // Refusals in a row, counted up to MAX_REFUSALS. 1 = the row has just begun.
  uint8_t refusals() const { return refusals_; }
  // Requests in a row without a set (refusals too), counted up to MAX_MISSES.
  uint8_t misses() const { return misses_; }
  bool waiting() const { return waiting_; }
  // The last known set, empty while known() is false.
  const ErrorSet& current() const { return current_; }

 private:
  static uint32_t since(uint32_t then, uint32_t now) { return (uint32_t)(now - then); }

  bool miss(uint32_t now_ms) {
    waiting_ = false;
    missed_at_ = now_ms;
    // Never after a second refusal in a row, whatever the state is
    retry_owed_ = !is_retry_ && refusals_ < MAX_REFUSALS;
    if (misses_ < MAX_MISSES) misses_++;
    if (misses_ < MAX_MISSES || state_ == UNKNOWN) return false;
    state_ = UNKNOWN;
    current_.clear();
    return true;
  }

  bool heard_;
  uint32_t heard_at_;
  bool asked_;            // at least one request was sent
  uint32_t asked_at_;
  bool waiting_;          // for the answer
  bool retry_owed_;       // the last request was missed and was no retry
  bool is_retry_;         // the last request sent was the quick retry
  uint32_t missed_at_;    // when the last answer was missed or refused
  uint8_t refusals_;      // requests in a row that were refused
  bool alarm_;            // the alarm flag changed since the last request
  uint32_t alarm_at_;
  uint8_t misses_;        // requests in a row without a set
  State state_;
  ErrorSet current_;
};

}  // namespace comfoair

#endif
