#ifndef TIME_SOURCE_H
#define TIME_SOURCE_H

// Where the clock comes from, and the ventilation unit's clock format. Plain
// C++11, no Arduino: host-tested in test/host/time_source_test.cpp. Used by
// TimeManager.

#include <stdint.h>

namespace comfoair {
namespace timesrc {

enum Source { NONE = 0, NET, UNIT };

// (1) Wi-Fi on and an SNTP sync -> NET; (2) bridge and the unit's clock is
// known -> UNIT; (3) an SNTP sync -> NET (the clock runs on from the last
// sync); (4) NONE. ntp_synced = an SNTP notification since the clock was last
// set from the unit.
inline Source pick(bool wifi_on, bool ntp_synced, bool bridge, bool unit_known) {
  if (wifi_on && ntp_synced) return NET;
  if (bridge && unit_known) return UNIT;
  if (ntp_synced) return NET;
  return NONE;
}

// The unit counts seconds since 2000-01-01 00:00:00 (CAN ID 0x10040001, read
// and written). This firmware has always written UTC there.
// If a unit's own display shows the wrong hour with Wi-Fi off, this is the
// line to change (false = the unit's clock is local time).
static const bool UNIT_CLOCK_IS_UTC = true;
static const int64_t UNIT_EPOCH_UNIX = 946684800;   // 2000-01-01 00:00:00 UTC

// Unix UTC seconds from a unit reading. utc_offset_s (local time minus UTC,
// seconds) is only used when the unit's clock is local time.
inline int64_t unitToUnix(uint32_t unit_s, int32_t utc_offset_s) {
  int64_t t = (int64_t)unit_s + UNIT_EPOCH_UNIX;
  if (!UNIT_CLOCK_IS_UTC) t -= utc_offset_s;
  return t;
}

// The inverse: what is written to the unit for a Unix UTC time
inline uint32_t unixToUnit(int64_t unix_utc, int32_t utc_offset_s) {
  int64_t t = unix_utc - UNIT_EPOCH_UNIX;
  if (!UNIT_CLOCK_IS_UTC) t += utc_offset_s;
  if (t < 0) t = 0;
  if (t > 0xFFFFFFFFll) t = 0xFFFFFFFFll;
  return (uint32_t)t;
}

// A reading before 2020-01-01 = the unit's clock is not set = not known
static const int64_t UNIT_VALID_FROM_UNIX = 1577836800;   // 2020-01-01 00:00:00 UTC
inline bool unitReadingKnown(int64_t unix_utc) { return unix_utc >= UNIT_VALID_FROM_UNIX; }

// When to ask the unit for its clock (bridge): first about 10 s after
// `since` (TimeManager::setup(), after the CAN bus is up), then every 30 s
// until the first answer, then every hour. last_ask = `since` until the first
// ask. Wrap-safe.
static const uint32_t UNIT_FIRST_ASK_MS = 10000;
static const uint32_t UNIT_RETRY_MS = 30000;
static const uint32_t UNIT_HOURLY_MS = 3600000;

inline bool unitAskDue(uint32_t now, uint32_t last_ask, bool asked_once, bool ever_answered) {
  uint32_t wait = !asked_once ? UNIT_FIRST_ASK_MS
                  : !ever_answered ? UNIT_RETRY_MS : UNIT_HOURLY_MS;
  return now - last_ask >= wait;
}

// Local time minus UTC in seconds, from the broken-down local time of
// unix_utc (newlib's struct tm has no tm_gmtoff)
inline int64_t daysFromCivil(int64_t y, int m, int d) {
  if (m <= 2) y -= 1;
  const int64_t era = (y >= 0 ? y : y - 399) / 400;
  const int64_t yoe = y - era * 400;
  const int64_t doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + doe - 719468;
}

inline int32_t utcOffset(int year, int mon1, int mday, int hour, int min, int sec, int64_t unix_utc) {
  int64_t as_utc = daysFromCivil(year, mon1, mday) * 86400 +
                   hour * 3600 + min * 60 + sec;
  return (int32_t)(as_utc - unix_utc);
}

} // namespace timesrc
} // namespace comfoair

#endif
