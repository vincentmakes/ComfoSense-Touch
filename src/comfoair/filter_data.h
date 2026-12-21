#ifndef FILTER_DATA_H
#define FILTER_DATA_H

#include <Arduino.h>
#include "../config/build_defaults.h"
#include "../config/config_store.h"

namespace comfoair {

class FilterDataManager {
public:
    FilterDataManager();
    
    void setup();
    void loop();
    
    // Update filter days from CAN
    void updateFilterDays(int days);
    
    // Get current filter days
    int getFilterDays();

    // The warning threshold (config().filter_warn_days) changed: the
    // warning sign is shown or hidden again. loop() context only.
    void thresholdChanged();
    
private:
    int filter_days_remaining;
    bool has_data;
    unsigned long last_update;
    
    // Update GUI display
    void updateDisplay();
    
    // Update warning icon visibility
    void updateWarningIcon();
    
    // Check if we should use dummy data (no CAN update for >24 hours)
    bool shouldUseDummyData();
    
    static const unsigned long DATA_TIMEOUT = 86400000; // 24 hours in milliseconds
    static const int DUMMY_DAYS = 99;

    // Warning sign at or below this many days (settings, WARNING_THRESHOLD_DAYS
    // of secrets.h until changed)
    static int warningThreshold() { return config().filter_warn_days; }


};

} // namespace comfoair

#endif
