#ifndef LIVE_STATE_H
#define LIVE_STATE_H

#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "unit_errors.h"

// ============================================================================
// LiveState - the bridge's last decoded main-screen values for the web app
// (/app, GET /api/live), kept with or without a display.
//
//  - Temperatures, humidities and filter days, each with "was it ever
//    reported". Never a dummy value: the managers of the touch screen
//    (SensorDataManager, FilterDataManager) show made-up figures before the
//    first report, the web app must not.
//  - The unit's active errors, as ComfoAir hands them over (unit_errors.h,
//    ErrorPoll): known or not is decided there, nothing is timed here.
//
//  - Whether the unit is heard at all (unitHeard()): any decoded value counts,
//    also one that is not kept here.
//
// Feed it every decoded value; other names are not kept. The time comes from
// the caller (millis()), a roll-over is handled.
//
// Fixed members, no heap. Header-only and free of Arduino dependencies.
// Host test: test/host/live_state_test.cpp
// ============================================================================

namespace comfoair {

class LiveState {
 public:
  static const uint32_t UNIT_SILENT_MS = 900000;      // 15 minutes, longer than the bridge's 10-minute poll cycle

  LiveState() : seen_(0), filter_days_(0), errors_known_(false), heard_(false), heard_at_(0) {
    for (int i = 0; i < NUMBER_COUNT; i++) numbers_[i] = 0.0f;
  }

  // name: decoded name (e.g. "extract_air_temp"), value: its text. A text
  // that is not a number leaves the last value (and "seen") as it was.
  void onValue(const char* name, const char* value, uint32_t now_ms) {
    if (!name || !value) return;
    heard_ = true;
    heard_at_ = now_ms;

    if (strcmp(name, "extract_air_temp") == 0) setNumber(IN_TEMP, value);
    else if (strcmp(name, "outdoor_air_temp") == 0) setNumber(OUT_TEMP, value);
    else if (strcmp(name, "extract_air_humidity") == 0) setNumber(IN_HUM, value);
    else if (strcmp(name, "outdoor_air_humidity") == 0) setNumber(OUT_HUM, value);
    else if (strcmp(name, "remaining_days_filter_replacement") == 0) setFilterDays(value);
  }

  // Extract air (inside)
  bool hasInTemp() const { return has(IN_TEMP); }
  float inTemp() const { return numbers_[IN_TEMP]; }     // °C
  bool hasInHum() const { return has(IN_HUM); }
  float inHum() const { return numbers_[IN_HUM]; }       // %
  // Outdoor air
  bool hasOutTemp() const { return has(OUT_TEMP); }
  float outTemp() const { return numbers_[OUT_TEMP]; }   // °C
  bool hasOutHum() const { return has(OUT_HUM); }
  float outHum() const { return numbers_[OUT_HUM]; }     // %

  bool hasFilterDays() const { return has(FILTER_DAYS); }
  int filterDays() const { return filter_days_; }

  // The unit's active errors. known = false: they are not known (any more),
  // the set does not count.
  void setErrors(const ErrorSet& set, bool known) {
    errors_known_ = known;
    errors_ = known ? set : ErrorSet();
  }
  bool errorsKnown() const { return errors_known_; }
  const ErrorSet& errors() const { return errors_; }   // empty while not known

  // A fault of the unit is known and active (a state such as a due filter
  // change is none, ErrorSet::isFault())
  bool anyError(uint32_t /*now_ms*/) const { return errors_.anyFault(); }
  // The one that is shown: the lowest fault id, 0 = none
  uint8_t shownFault() const { return errors_.firstFault(); }

  // A value of the unit was decoded within UNIT_SILENT_MS; false before the first
  bool unitHeard(uint32_t now_ms) const {
    return heard_ && (uint32_t)(now_ms - heard_at_) <= UNIT_SILENT_MS;
  }

 private:
  enum Kept { IN_TEMP, OUT_TEMP, IN_HUM, OUT_HUM, NUMBER_COUNT, FILTER_DAYS = NUMBER_COUNT };

  float numbers_[NUMBER_COUNT];
  uint8_t seen_;               // bit per Kept: reported at least once
  int filter_days_;
  ErrorSet errors_;            // empty while not known
  bool errors_known_;
  bool heard_;                 // a value was decoded since the start
  uint32_t heard_at_;          // the last one

  bool has(Kept k) const { return (seen_ & (1u << k)) != 0; }

  void setNumber(Kept k, const char* value) {
    char* end = NULL;
    float v = (float)strtod(value, &end);   // atof() of the screen's route
    if (end == value || !isfinite(v)) return;
    numbers_[k] = v;
    seen_ = (uint8_t)(seen_ | (1u << k));
  }

  void setFilterDays(const char* value) {
    char* end = NULL;
    long v = strtol(value, &end, 10);       // atoi() of the screen's route
    if (end == value) return;
    filter_days_ = (int)v;
    seen_ = (uint8_t)(seen_ | (1u << FILTER_DAYS));
  }
};

}  // namespace comfoair

#endif
