#ifndef STATE_CACHE_H
#define STATE_CACHE_H

#include <stdint.h>
#include <string.h>

// ============================================================================
// StateCache - the bridge's last decoded value of the topics it publishes
// again on its own.
//
//  - MAIN: values the unit sends only on change, shown on the main screen.
//    Re-published (retained) after every MQTT (re)connect and every 60 s,
//    see ComfoAir::publishMainState().
//  - PERFORMANCE: the 12 values of the PERFORMANCE page. Published at once
//    when a client asks with comfoair/commands/publish_performance (it has
//    just opened the page), with the same retain flags as the normal publish
//    path, see ComfoAir::publishPerformance().
//
// Fixed arrays, no heap. Header-only and free of Arduino dependencies.
// Host test: test/host/state_cache_test.cpp
// ============================================================================

namespace comfoair {

class StateCache {
 public:
  enum Kind : uint8_t { MAIN, PERFORMANCE };

  struct Entry {
    const char* name;   // decoded name = topic after "<MQTT_PREFIX>/"
    Kind kind;
    bool retained;      // as published by the bridge's normal path
  };

  static const int COUNT = 16;
  static const size_t VALUE_LEN = 24;   // DecodedMessage::val fits (checked in comfoair.cpp)

  static const Entry& entry(int i) {
    static const Entry ENTRIES[COUNT] = {
      { "operating_mode",                    MAIN,        true },
      { "ventilation_mode",                  MAIN,        true },
      { "temp_profile",                      MAIN,        true },
      { "remaining_days_filter_replacement", MAIN,        true },
      { "supply_fan_duty",                   PERFORMANCE, false },
      { "exhaust_fan_duty",                  PERFORMANCE, false },
      { "supply_fan_flow",                   PERFORMANCE, false },
      { "exhaust_fan_flow",                  PERFORMANCE, false },
      { "supply_fan_speed",                  PERFORMANCE, false },
      { "exhaust_fan_speed",                 PERFORMANCE, false },
      { "power_consumption_current",         PERFORMANCE, false },
      { "bypass_state",                      PERFORMANCE, true },
      { "post_heater_temp_after",            PERFORMANCE, false },
      { "ah_actual",                         PERFORMANCE, false },
      { "power_consumption_ytd",             PERFORMANCE, true },
      { "ah_ytd",                            PERFORMANCE, true },
    };
    return ENTRIES[i];
  }

  // Index of a name, -1 when it is not kept
  static int indexOf(const char* name) {
    if (!name) return -1;
    for (int i = 0; i < COUNT; i++) {
      if (strcmp(name, entry(i).name) == 0) return i;
    }
    return -1;
  }

  StateCache() { memset(values_, 0, sizeof(values_)); }

  // A decoded value. Returns false (nothing kept) for other names.
  bool remember(const char* name, const char* value) {
    int i = indexOf(name);
    if (i < 0 || !value) return false;
    strncpy(values_[i], value, VALUE_LEN - 1);
    values_[i][VALUE_LEN - 1] = '\0';
    return true;
  }

  bool known(int i) const { return i >= 0 && i < COUNT && values_[i][0] != '\0'; }
  const char* value(int i) const { return (i >= 0 && i < COUNT) ? values_[i] : ""; }

 private:
  char values_[COUNT][VALUE_LEN];
};

}  // namespace comfoair

#endif
