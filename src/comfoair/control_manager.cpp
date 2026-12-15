#include "control_manager.h"
#include "comfoair.h"
#include "../ui/GUI.h"
#include "../mqtt/mqtt.h"
#include "../secrets.h"
#include "../board_config.h"  // For hasDisplay()

// C wrapper functions to interface with C GUI events
extern "C" {
    void GUI_update_fan_speed_display_from_cpp(uint8_t speed, bool boost);
    void GUI_update_temp_profile_display_from_cpp(uint8_t profile);
    void GUI_update_boost_timer_display(int minutes_remaining);
    void GUI_update_auto_mode_display_from_cpp(bool is_auto);
}

namespace comfoair {

ControlManager::ControlManager() 
    : comfoair(nullptr),
      mqtt(nullptr),
      current_fan_speed(2), 
      speed_before_boost(2),
      current_temp_profile(255),
      auto_mode(false),
      unit_mode_known(false),
      unit_reports_auto(false),
      mode_hold_active(false),
      mode_hold_start(0),
      boost_started_in_auto(false),
      last_auto_command_time(0),
      boost_timer_active(false),
      boost_end_time(0),
      last_timer_update(0),
      demo_mode(true),
      last_can_feedback(0),
      last_fan_speed_change(0),
      last_temp_profile_change(0),
      pending_fan_speed(2),
      pending_temp_profile(0),
      fan_speed_command_pending(false),
      temp_profile_command_pending(false) {
}

void ControlManager::setup() {
    Serial.println("ControlManager: Initializing...");
    
    demo_mode = false;
    current_fan_speed = 2;
    speed_before_boost = 2;
    boost_timer_active = false;
    boost_end_time = 0;
    current_temp_profile = 255;
    
    #if defined(REMOTE_CLIENT_MODE) && REMOTE_CLIENT_MODE
        Serial.println("ControlManager: Ready (Remote Client Mode - commands via MQTT)");
    #else
        Serial.println("ControlManager: Ready (will send CAN commands when buttons pressed)");
    #endif
}

void ControlManager::setComfoAir(ComfoAir* comfo) {
    comfoair = comfo;
    Serial.println("ControlManager: ComfoAir linked");
}

void ControlManager::setMQTT(MQTT* mqtt_client) {
    mqtt = mqtt_client;
    Serial.println("ControlManager: MQTT linked for remote command sending");
}

bool ControlManager::isDemoMode() {
    if (last_can_feedback == 0) return true;
    return (millis() - last_can_feedback) > CAN_TIMEOUT;
}

int ControlManager::getRemainingBoostMinutes() {
    if (!boost_timer_active) return 0;
    
    unsigned long now = millis();
    if (now >= boost_end_time) return 0;
    
    unsigned long remaining_ms = boost_end_time - now;
    int minutes = (remaining_ms + 59999) / 60000;  // Round up to next minute
    return minutes;
}

// ============================================================================
//  BOOST TIMER MANAGEMENT (completely local to ESP32)
// ============================================================================

void ControlManager::updateBoostTimer() {
    if (!boost_timer_active) return;
    
    unsigned long now = millis();
    
    // Check if boost timer expired
    if (now >= boost_end_time) {
        Serial.println("ControlManager: Boost timer expired");
        endBoost();
        return;
    }
    
    // Update display every minute (60 seconds)
    if (now - last_timer_update >= 60000) {
        last_timer_update = now;
        int minutes_remaining = getRemainingBoostMinutes();
        GUI_update_boost_timer_display(minutes_remaining);
        Serial.printf("ControlManager: Boost timer - %d minutes remaining\n", minutes_remaining);
    }
}

// may_return_to_auto: false when the boost is cancelled by a minus/plus press,
// which always means "manual" - the previous speed is sent as before.
void ControlManager::endBoost(bool may_return_to_auto) {
    if (!boost_timer_active) return;
    
    boost_timer_active = false;
    boost_end_time = 0;

    bool return_to_auto = may_return_to_auto && boost_started_in_auto;
    boost_started_in_auto = false;
    
    // Show the previous speed; in auto the unit corrects it with its schedule speed
    current_fan_speed = speed_before_boost;
    
    // Hide the timer display
    GUI_update_boost_timer_display(0);
    
    // Update display
    updateDisplay();
    
    if (return_to_auto) {
        Serial.println("ControlManager: Boost ended, returning to auto mode");
        setAutoModeDisplay(true);
        last_auto_command_time = millis();
        sendAutoCommand();
    } else {
        Serial.printf("ControlManager: Boost ended, returning to speed %d\n", speed_before_boost);
        // Send command to MVHR
        sendFanSpeedCommand(current_fan_speed);
    }
}

// ============================================================================
// AUTO MODE
// ============================================================================

// AUTO button: hand the fan speed back to the unit's own schedule.
// Any later minus / plus / boost press puts the unit back in manual, because
// every ventilation_level_N command is a manual override at the unit.
void ControlManager::setAutoMode() {
    Serial.println("ControlManager: AUTO pressed - returning to auto mode");

    // A running boost is simply dropped: no speed command, auto takes over
    if (boost_timer_active) {
        boost_timer_active = false;
        boost_end_time = 0;
        boost_started_in_auto = false;
        current_fan_speed = speed_before_boost;
        GUI_update_boost_timer_display(0);
        updateDisplay();
    }

    // A speed change still waiting for its debounce is superseded
    fan_speed_command_pending = false;

    setAutoModeDisplay(true);
    last_auto_command_time = millis();
    sendAutoCommand();
}

void ControlManager::setAutoModeDisplay(bool is_auto) {
    if (auto_mode == is_auto) return;
    auto_mode = is_auto;
    GUI_update_auto_mode_display_from_cpp(is_auto);
}

void ControlManager::updateDisplay() {
    GUI_update_fan_speed_display_from_cpp(current_fan_speed, boost_timer_active);
    
    if (boost_timer_active) {
        int minutes = getRemainingBoostMinutes();
        GUI_update_boost_timer_display(minutes);
    }
}

// ============================================================================
// BUTTON COMMAND TRIGGERS (called from GUI)
// ============================================================================

void ControlManager::increaseFanSpeed() {
    // Manual interaction cancels boost
    if (boost_timer_active) {
        Serial.println("ControlManager: Manual speed change - cancelling boost");
        setAutoModeDisplay(false);
        endBoost(false);  // minus/plus = manual: previous speed, never back to auto
        return;  // endBoost() already updates display and sends command
    }
    
    // In auto, a press at the limit still means "manual": hold the current speed
    if (current_fan_speed < 3 || auto_mode) {
        if (current_fan_speed < 3) current_fan_speed++;
        speed_before_boost = current_fan_speed;  // Remember for future boost
        setAutoModeDisplay(false);  // a speed command is a manual override at the unit
        
        Serial.printf("ControlManager: Increase fan speed to %d\n", current_fan_speed);
        
        // Update display immediately
        updateDisplay();
        
        #if defined(REMOTE_CLIENT_MODE) && REMOTE_CLIENT_MODE
            pending_fan_speed = current_fan_speed;
            fan_speed_command_pending = true;
            last_fan_speed_change = millis();
            Serial.printf("ControlManager: Fan speed command pending (will send after %d ms debounce)\n", COMMAND_DEBOUNCE_MS);
        #else
            sendFanSpeedCommand(current_fan_speed);
        #endif
    } else {
        Serial.println("ControlManager: Already at max speed (3)");
    }
}

void ControlManager::decreaseFanSpeed() {
    // Manual interaction cancels boost
    if (boost_timer_active) {
        Serial.println("ControlManager: Manual speed change - cancelling boost");
        setAutoModeDisplay(false);
        endBoost(false);  // minus/plus = manual: previous speed, never back to auto
        return;  // endBoost() already updates display and sends command
    }
    
    // In auto, a press at the limit still means "manual": hold the current speed
    if (current_fan_speed > 0 || auto_mode) {
        if (current_fan_speed > 0) current_fan_speed--;
        speed_before_boost = current_fan_speed;  // Remember for future boost
        setAutoModeDisplay(false);  // a speed command is a manual override at the unit
        
        Serial.printf("ControlManager: Decrease fan speed to %d\n", current_fan_speed);
        
        // Update display immediately
        updateDisplay();
        
        #if defined(REMOTE_CLIENT_MODE) && REMOTE_CLIENT_MODE
            pending_fan_speed = current_fan_speed;
            fan_speed_command_pending = true;
            last_fan_speed_change = millis();
            Serial.printf("ControlManager: Fan speed command pending (will send after %d ms debounce)\n", COMMAND_DEBOUNCE_MS);
        #else
            sendFanSpeedCommand(current_fan_speed);
        #endif
    } else {
        Serial.println("ControlManager: Already at min speed (0)");
    }
}

void ControlManager::activateBoost() {
    if (boost_timer_active) {
        // FEATURE 4: Pressing boost again extends by 20 minutes
        Serial.println("ControlManager: Extending boost by 20 minutes");
        boost_end_time += BOOST_DURATION_MS;
        
        // Update display with new time
        int minutes = getRemainingBoostMinutes();
        GUI_update_boost_timer_display(minutes);
        Serial.printf("ControlManager: Boost extended to %d minutes\n", minutes);
    } else {
        // FEATURE 1 & 2: Start new boost - 20 minutes at speed 3
        Serial.println("ControlManager: Activating boost (20 minutes at speed 3)");
        
        // Save current speed to return to later
        speed_before_boost = current_fan_speed;

        // Started from auto: hand back to the schedule when the boost ends
        boost_started_in_auto = auto_mode;
        setAutoModeDisplay(false);  // speed 3 is a manual override at the unit
        
        // Set to speed 3
        current_fan_speed = 3;
        
        // Start timer
        boost_timer_active = true;
        boost_end_time = millis() + BOOST_DURATION_MS;
        last_timer_update = millis();
        
        // Update display
        updateDisplay();
        
        // Send speed 3 command to MVHR
        #if defined(REMOTE_CLIENT_MODE) && REMOTE_CLIENT_MODE
            if (last_auto_command_time != 0 && millis() - last_auto_command_time < AUTO_SETTLE_MS) {
                // Right after an AUTO press: queue it so processPendingCommands()
                // sends it once the bridge accepts speed commands again
                pending_fan_speed = 3;
                fan_speed_command_pending = true;
                last_fan_speed_change = millis() - COMMAND_DEBOUNCE_MS;  // no extra debounce
            } else {
                sendFanSpeedCommand(3);
            }
        #else
            sendFanSpeedCommand(3);
        #endif
        
        Serial.printf("ControlManager: Boost started - will return to speed %d after 20 minutes\n", speed_before_boost);
    }
}

void ControlManager::setTempProfile(uint8_t profile) {
    // Manual interaction cancels boost
    if (boost_timer_active) {
        Serial.println("ControlManager: Manual profile change - cancelling boost");
        endBoost();
    }
    
    if (profile > 2) profile = 0;
    
    current_temp_profile = profile;
    
    const char* profile_names[] = {"NORMAL", "COOLING", "HEATING"};
    Serial.printf("ControlManager: Temperature profile set to %s\n", profile_names[profile]);
    
    // Update display immediately
    GUI_update_temp_profile_display_from_cpp(profile);
    
    #if defined(REMOTE_CLIENT_MODE) && REMOTE_CLIENT_MODE
        pending_temp_profile = profile;
        temp_profile_command_pending = true;
        last_temp_profile_change = millis();
        Serial.printf("ControlManager: Temp profile command pending (will send after %d ms debounce)\n", COMMAND_DEBOUNCE_MS);
    #else
        sendTempProfileCommand(profile);
    #endif
}

// ============================================================================
// LOOP - Process Pending Commands AND Boost Timer
// ============================================================================

void ControlManager::loop() {
    // Update boost timer every loop iteration
    updateBoostTimer();

    // AUTO button: fall back to the unit's last report once no command is in flight
    reconcileOperatingMode();
    
    // Process debounced commands in remote client mode
    #if defined(REMOTE_CLIENT_MODE) && REMOTE_CLIENT_MODE
        processPendingCommands();
    #endif
}

void ControlManager::processPendingCommands() {
    unsigned long now = millis();
    
    if (fan_speed_command_pending) {
        bool auto_settled = (last_auto_command_time == 0) ||
                            (now - last_auto_command_time >= AUTO_SETTLE_MS);
        if (auto_settled && now - last_fan_speed_change >= COMMAND_DEBOUNCE_MS) {
            Serial.printf("ControlManager: Debounce complete - sending fan speed command: %d\n", pending_fan_speed);
            sendFanSpeedCommand(pending_fan_speed);
            fan_speed_command_pending = false;
        }
    }
    
    if (temp_profile_command_pending) {
        if (now - last_temp_profile_change >= COMMAND_DEBOUNCE_MS) {
            Serial.printf("ControlManager: Debounce complete - sending temp profile command: %d\n", pending_temp_profile);
            sendTempProfileCommand(pending_temp_profile);
            temp_profile_command_pending = false;
        }
    }
}

// ============================================================================
// CAN FEEDBACK HANDLERS
// ============================================================================

void ControlManager::updateFanSpeedFromCAN(uint8_t speed) {
    last_can_feedback = millis();
    demo_mode = false;
    
    // Only update if speed actually changed AND we're not in an active boost
    // (During boost, we control the speed locally)
    if (!boost_timer_active && speed != current_fan_speed) {
        current_fan_speed = speed;
        speed_before_boost = speed;  // Update our baseline
        
        #if defined(REMOTE_CLIENT_MODE) && REMOTE_CLIENT_MODE
            Serial.printf("ControlManager: Fan speed updated from MQTT: %d\n", speed);
            
            if (fan_speed_command_pending && speed == pending_fan_speed) {
                Serial.println("ControlManager: Pending fan speed command confirmed - clearing");
                fan_speed_command_pending = false;
            }
        #else
            Serial.printf("ControlManager: Fan speed updated from CAN: %d\n", speed);
        #endif
        
        // Update display
        updateDisplay();
    }
}

// The unit reports its operating mode (PDO 49 via CAN, or MQTT in client
// mode). The unit is the authority: this overrides whatever a button press
// assumed, e.g. when a manual speed expires at the unit's next schedule step.
void ControlManager::updateOperatingModeFromCAN(bool is_auto) {
    last_can_feedback = millis();
    demo_mode = false;

    unit_mode_known = true;
    unit_reports_auto = is_auto;

    if (is_auto == auto_mode) return;

    if (modeHoldActive()) {
        // Most likely the mode from before the button press. If it is still the
        // unit's answer when the hold ends, reconcileOperatingMode() shows it.
        return;
    }

    Serial.printf("ControlManager: Operating mode reported by unit: %s\n", is_auto ? "auto" : "manual");
    setAutoModeDisplay(is_auto);
}

// True while a command that sets the mode is waiting for its debounce or was
// sent less than MODE_HOLD_MS ago.
bool ControlManager::modeHoldActive() {
    if (fan_speed_command_pending) return true;
    return mode_hold_active && (millis() - mode_hold_start < MODE_HOLD_MS);
}

// Called from loop(). The unit wins: when no command is in flight the AUTO
// button shows the unit's last report, also when our command was dropped or
// lost and the unit therefore never reported a change.
void ControlManager::reconcileOperatingMode() {
    if (modeHoldActive()) return;
    mode_hold_active = false;

    if (unit_mode_known && unit_reports_auto != auto_mode) {
        Serial.printf("ControlManager: Operating mode follows the unit: %s\n", unit_reports_auto ? "auto" : "manual");
        setAutoModeDisplay(unit_reports_auto);
    }
}

void ControlManager::updateTempProfileFromCAN(uint8_t profile) {
    last_can_feedback = millis();
    demo_mode = false;
    
    if (profile != current_temp_profile) {
        current_temp_profile = profile;
        
        const char* profile_names[] = {"NORMAL", "COOLING", "HEATING"};
        
        #if defined(REMOTE_CLIENT_MODE) && REMOTE_CLIENT_MODE
            Serial.printf("ControlManager: Temperature profile updated from MQTT: %s\n",
                          profile_names[profile]);
            
            if (temp_profile_command_pending && profile == pending_temp_profile) {
                Serial.println("ControlManager: Pending temp profile command confirmed - clearing");
                temp_profile_command_pending = false;
            }
        #else
            Serial.printf("ControlManager: Temperature profile updated from CAN: %s\n",
                          profile_names[profile]);
        #endif
        
        GUI_update_temp_profile_display_from_cpp(profile);
    }
}

// ============================================================================
// COMMAND SENDERS
// ============================================================================

void ControlManager::sendFanSpeedCommand(uint8_t speed) {
    const char* commands[] = {
        "ventilation_level_0",
        "ventilation_level_1",
        "ventilation_level_2",
        "ventilation_level_3"
    };
    
    if (speed > 3) return;

    // A speed command sets the unit's mode (manual): wait for its report
    mode_hold_active = true;
    mode_hold_start = millis();
    
    #if defined(REMOTE_CLIENT_MODE) && REMOTE_CLIENT_MODE
        if (mqtt) {
            Serial.printf("ControlManager: Sending MQTT command: %s\n", commands[speed]);
            char topic[50];
            snprintf(topic, sizeof(topic), MQTT_PREFIX "/commands/%s", commands[speed]);
            mqtt->writeToTopic(topic, "");
        }
    #else
        if (comfoair) {
            Serial.printf("ControlManager: Sending CAN command: %s\n", commands[speed]);
            comfoair->sendCommand(commands[speed]);
        }
    #endif
}

void ControlManager::sendAutoCommand() {
    mode_hold_active = true;
    mode_hold_start = millis();

    #if defined(REMOTE_CLIENT_MODE) && REMOTE_CLIENT_MODE
        if (mqtt) {
            Serial.println("ControlManager: Sending MQTT command: auto");
            mqtt->writeToTopic(MQTT_PREFIX "/commands/auto", "");
        }
    #else
        if (comfoair) {
            Serial.println("ControlManager: Sending CAN command: auto");
            comfoair->sendCommand("auto");
        }
    #endif
}

void ControlManager::sendTempProfileCommand(uint8_t profile) {
    const char* commands[] = {
        "temp_profile_normal",
        "temp_profile_cool",
        "temp_profile_warm"
    };
    
    if (profile > 2) return;
    
    #if defined(REMOTE_CLIENT_MODE) && REMOTE_CLIENT_MODE
        if (mqtt) {
            Serial.printf("ControlManager: Sending MQTT command: %s\n", commands[profile]);
            char topic[50];
            snprintf(topic, sizeof(topic), MQTT_PREFIX "/commands/%s", commands[profile]);
            mqtt->writeToTopic(topic, "");
        }
    #else
        if (comfoair) {
            Serial.printf("ControlManager: Sending CAN command: %s\n", commands[profile]);
            comfoair->sendCommand(commands[profile]);
        }
    #endif
}

} // namespace comfoair

// ============================================================================
// C WRAPPER FUNCTIONS (called from C++ to update C GUI)
// ============================================================================

extern "C" {

void GUI_update_fan_speed_display_from_cpp(uint8_t speed, bool boost) {
    if (!hasDisplay()) return;
    Serial.printf("GUI: Updating fan speed display - speed=%d, boost=%d\n", speed, boost);

    // 1. Hide all fan speed images first
    lv_obj_set_style_opa(GUI_Image__screen__fanspeed0, LV_OPA_0, 0);
    lv_obj_set_style_opa(GUI_Image__screen__fanspeed1, LV_OPA_0, 0);
    lv_obj_set_style_opa(GUI_Image__screen__fanspeed2, LV_OPA_0, 0);
    lv_obj_set_style_opa(GUI_Image__screen__fanspeed3, LV_OPA_0, 0);
    lv_obj_set_style_opa(GUI_Image__screen__fanspeedboost, LV_OPA_0, 0);
    
    // 2. Show the appropriate image based on state
    lv_obj_t* active_image = nullptr;
    
    if (boost) {
        // FEATURE 5: Show boost fan image during boost
        active_image = GUI_Image__screen__fanspeedboost;
    } else {
        switch (speed) {
            case 0: active_image = GUI_Image__screen__fanspeed0; break;
            case 1: active_image = GUI_Image__screen__fanspeed1; break;
            case 2: active_image = GUI_Image__screen__fanspeed2; break;
            case 3: active_image = GUI_Image__screen__fanspeed3; break;
        }
    }
    
    if (active_image) {
        lv_obj_set_style_opa(active_image, LV_OPA_COVER, 0);
    }
    
    // 3. Request display refresh
    GUI_request_display_refresh();
    
    // 4. Invalidate the objects
    lv_obj_t* parent = lv_obj_get_parent(GUI_Image__screen__fanspeed0);
    if (parent) {
        lv_obj_invalidate(parent);
    }
    if (active_image) {
        lv_obj_invalidate(active_image);
    }
    
    Serial.println("GUI: Fan speed display updated");
}

void GUI_update_temp_profile_display_from_cpp(uint8_t profile) {
    if (!hasDisplay()) return;
    Serial.printf("GUI: Update temp profile display to %d\n", profile);

    // profile: 0=NORMAL, 1=COOLING, 2=HEATING
    // dropdown options: "NORMAL\nCOOLING\nHEATING" (indices 0, 1, 2)
    if (profile > 2) return;

    lv_dropdown_set_selected(GUI_Dropdown__screen__modedropdown, profile);
    GUI_request_display_refresh();
    lv_obj_invalidate(GUI_Dropdown__screen__modedropdown);
}

void GUI_update_auto_mode_display_from_cpp(bool is_auto) {
    if (!hasDisplay()) return;
    Serial.printf("GUI: AUTO button -> %s\n", is_auto ? "auto" : "manual");

    // Auto: yellow with black text (like the selected dropdown entry).
    // Manual: panel blue with white text.
    lv_obj_set_style_bg_color(GUI_Button__screen__autobutton,
                              is_auto ? lv_color_make(255, 200, 2) : lv_color_make(0, 33, 56),
                              LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_color(GUI_Label__screen__autolabel,
                                is_auto ? lv_color_make(0, 0, 0) : lv_color_make(255, 255, 255),
                                LV_PART_MAIN | LV_STATE_DEFAULT);

    GUI_request_display_refresh();
    lv_obj_invalidate(GUI_Button__screen__autobutton);
}

void GUI_update_boost_timer_display(int minutes_remaining) {
    if (!hasDisplay()) return;
    // FEATURE 2: Display minutes remaining in centerfan placeholder
    // Small font, white color, no background

    if (minutes_remaining > 0) {
        char timer_text[4];
        if (minutes_remaining > 99) minutes_remaining = 99;  // Cap at 99
        snprintf(timer_text, sizeof(timer_text), "%02d'", minutes_remaining);
        
        lv_label_set_text(GUI_Label__screen__boosttimer, timer_text);
        
        // Set style: small font (defaultsmall_1), white color
        lv_obj_set_style_text_font(GUI_Label__screen__boosttimer, &defaultsmall_1, 0);
        lv_obj_set_style_text_color(GUI_Label__screen__boosttimer, lv_color_hex(0xFFFFFF), 0);
        
        // Make visible
        lv_obj_clear_flag(GUI_Label__screen__boosttimer, LV_OBJ_FLAG_HIDDEN);
    } else {
        // Timer expired or not active - hide the label
        lv_obj_add_flag(GUI_Label__screen__boosttimer, LV_OBJ_FLAG_HIDDEN);
    }
    
    lv_obj_invalidate(GUI_Label__screen__boosttimer);
}

}  // extern "C"