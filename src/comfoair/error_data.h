#ifndef ERROR_DATA_H
#define ERROR_DATA_H

#include <Arduino.h>
#include "unit_errors.h"

namespace comfoair {

class ScreenManager;

// Shows the unit's active errors on the main screen: the lowest fault in the
// place of the filter line, with the warning icon. A new fault wakes the
// screen at night, except the external filter alarm (78). Fed by ComfoAir
// (bridge) or by the topic "errors" (remote client). What is a fault and how
// it is written: unit_errors.h.
class ErrorDataManager {
public:
    ErrorDataManager();

    void setScreenManager(ScreenManager* manager) { screen_manager = manager; }

    // The unit's errors. known = false: they are not known (any more), nothing
    // is shown. The same report again changes nothing. loop() context only.
    void setErrors(const ErrorSet& set, bool known);

private:
    ScreenManager* screen_manager;
    bool received;         // setErrors() was called before
    bool is_known;
    // The last known set, kept while the errors are unknown: a short silence of
    // the unit does not wake the screen again for the same fault
    ErrorSet last_known;
};

} // namespace comfoair

#endif
