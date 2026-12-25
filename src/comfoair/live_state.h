#ifndef LIVE_STATE_H
#define LIVE_STATE_H

#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

// ============================================================================
// LiveState - the bridge's last decoded main-screen values for the web app
// (/app, GET /api/live), kept with or without a display.
//
//  - Temperatures, humidities and filter days, each with "was it ever
//    reported". Never a dummy value: the managers of the touch screen
//    (SensorDataManager, FilterDataManager) show made-up figures before the
//    first report, the web app must not.
//  - The unit's errors and alarms, with the rule of ErrorDataManager
//    (error_data.cpp): one is active while its last report said so, and all
//    are forgotten ERROR_TIMEOUT_MS after the last CHANGE of any of them (a
//    repeated report does not restart that time; the next "active" report
//    after it counts as a change again).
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
  static const uint32_t ERROR_TIMEOUT_MS = 3600000;   // 1 hour, ErrorDataManager::ERROR_TIMEOUT
  static const uint32_t UNIT_SILENT_MS = 900000;      // 15 minutes, longer than the bridge's 10-minute poll cycle
  static const int ERROR_COUNT = 9;

  // The names ComfoAir::loop() routes to ErrorDataManager
  static const char* errorName(int i) {
    static const char* const NAMES[ERROR_COUNT] = {
      "error_overheating",
      "error_temp_sensor_p_oda",
      "error_preheat_location",
      "error_ext_pressure_eha",
      "error_ext_pressure_sup",
      "error_tempcontrol_p_oda",
      "error_tempcontrol_sup",
      "alarm_filter",
      "warning_system",
    };
    return NAMES[i];
  }

  LiveState() : seen_(0), filter_days_(0), errors_(0), has_error_data_(false), last_error_change_(0),
                heard_(false), heard_at_(0) {
    for (int i = 0; i < NUMBER_COUNT; i++) numbers_[i] = 0.0f;
  }

  // name: decoded name (e.g. "extract_air_temp"), value: its text. A text
  // that is not a number leaves the last value (and "seen") as it was.
  void onValue(const char* name, const char* value, uint32_t now_ms) {
    expireErrors(now_ms);
    if (!name || !value) return;
    heard_ = true;
    heard_at_ = now_ms;

    if (strcmp(name, "extract_air_temp") == 0) setNumber(IN_TEMP, value);
    else if (strcmp(name, "outdoor_air_temp") == 0) setNumber(OUT_TEMP, value);
    else if (strcmp(name, "extract_air_humidity") == 0) setNumber(IN_HUM, value);
    else if (strcmp(name, "outdoor_air_humidity") == 0) setNumber(OUT_HUM, value);
    else if (strcmp(name, "remaining_days_filter_replacement") == 0) setFilterDays(value);
    else setError(name, value, now_ms);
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

  // Any error or alarm of the unit active (ErrorDataManager::hasAnyActiveError())
  bool anyError(uint32_t now_ms) {
    expireErrors(now_ms);
    return errors_ != 0;
  }

  // A value of the unit was decoded within UNIT_SILENT_MS; false before the first
  bool unitHeard(uint32_t now_ms) const {
    return heard_ && (uint32_t)(now_ms - heard_at_) <= UNIT_SILENT_MS;
  }

 private:
  enum Kept { IN_TEMP, OUT_TEMP, IN_HUM, OUT_HUM, NUMBER_COUNT, FILTER_DAYS = NUMBER_COUNT };

  float numbers_[NUMBER_COUNT];
  uint8_t seen_;               // bit per Kept: reported at least once
  int filter_days_;
  uint16_t errors_;            // bit per errorName(): active
  bool has_error_data_;        // one changed since the start or the last expiry
  uint32_t last_error_change_;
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

  void setError(const char* name, const char* value, uint32_t now_ms) {
    for (int i = 0; i < ERROR_COUNT; i++) {
      if (strcmp(name, errorName(i)) != 0) continue;
      bool active = strcmp(value, "ACTIVE") == 0 || strcmp(value, "REPLACE") == 0 ||
                    strcmp(value, "WARNING") == 0;
      uint16_t bit = (uint16_t)(1u << i);
      if (((errors_ & bit) != 0) == active) return;
      errors_ = (uint16_t)(errors_ ^ bit);
      has_error_data_ = true;
      last_error_change_ = now_ms;
      return;
    }
  }

  void expireErrors(uint32_t now_ms) {
    if (!has_error_data_) return;
    if ((uint32_t)(now_ms - last_error_change_) <= ERROR_TIMEOUT_MS) return;
    errors_ = 0;
    has_error_data_ = false;
  }
};

}  // namespace comfoair

#endif
