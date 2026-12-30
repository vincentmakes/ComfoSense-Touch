#include "error_data.h"
#include "../ui/GUI.h"
#include "../board_config.h"  // For hasDisplay()
#include "../screen/screen_manager.h"

#include "../serial_logger.h"
#define Serial LogSerial

namespace comfoair {

static_assert(ErrorSet::LINES_MAX_LEN + 1 == GUI_UNIT_ERROR_MAX,
              "the screen's buffer takes the longest error lines");

ErrorDataManager::ErrorDataManager()
    : screen_manager(nullptr), received(false), is_known(false) {
}

void ErrorDataManager::setErrors(const ErrorSet& set, bool known) {
    // CRITICAL: Only update display if it exists (prevents crash on headless boards)
    if (!hasDisplay()) {
        return;
    }
    if (received && known == is_known && (!known || set == last_known)) {
        return;  // a remote client reads the same value again every 60 s
    }
    received = true;
    is_known = known;

    // Only for the screen at night: an external filter alarm (78) is shown, but
    // neither turns the screen on nor holds it on (ErrorSet::wakesScreen())
    bool gained_waking = known && set.gainedWakingFault(last_known);
    bool any_waking = known && set.anyWakingFault();
    uint8_t fault = known ? set.firstFault() : 0;
    if (known) last_known = set;

    // Same order as FilterDataManager: 1. text and icon, 2. refresh request,
    // 3. invalidate
    char lines[ErrorSet::LINES_MAX_LEN + 1];
    if (fault && ErrorSet::screenLines(fault, lines, sizeof(lines))) {
        Serial.printf("ErrorDataManager: showing fault %u\n", (unsigned)ErrorSet::code(fault));
        GUI_set_unit_error(lines);
    } else {
        Serial.printf("ErrorDataManager: %s\n", known ? "no fault" : "errors not known");
        GUI_set_unit_error(NULL);
    }
    GUI_request_display_refresh();
    lv_obj_invalidate(GUI_Label__screen__filter);
    lv_obj_invalidate(GUI_Image__screen__image);

    // Not known = nothing to show, so nothing to hold the screen on for
    if (screen_manager && screen_manager->noteAlert(gained_waking, any_waking)) {
        GUI_request_page(GUI_PAGE_MAIN);
    }
}

} // namespace comfoair
