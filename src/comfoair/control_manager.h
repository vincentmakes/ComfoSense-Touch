#ifndef CONTROL_MANAGER_H
#define CONTROL_MANAGER_H

#include <Arduino.h>

namespace comfoair {

// Forward declarations
class ComfoAir;
class MQTT;

class ControlManager {
public:
    ControlManager();
    
    void setup();
    void loop();  // Process pending commands AND boost timer
    void setComfoAir(ComfoAir* comfo);
    void setMQTT(MQTT* mqtt_client);
    
    // Button command triggers (called from GUI events)
    void increaseFanSpeed();
    void decreaseFanSpeed();
    void activateBoost();  // Activate or extend boost by 20 minutes
    void setAutoMode();    // AUTO button: hand the fan speed back to the unit's schedule
    void setTempProfile(uint8_t profile); // 0=NORMAL, 1=HEATING, 2=COOLING
    
    // CAN feedback handlers (called when CAN messages received)
    void updateFanSpeedFromCAN(uint8_t speed);
    void updateTempProfileFromCAN(uint8_t profile);
    void updateOperatingModeFromCAN(bool is_auto);  // unit reports auto / manual
    
    // Getters
    uint8_t getCurrentFanSpeed() { return current_fan_speed; }
    bool isBoostActive() { return boost_timer_active; }
    bool isAutoMode() { return auto_mode; }
    uint8_t getCurrentTempProfile() { return current_temp_profile; }
    int getRemainingBoostMinutes();  // Returns minutes remaining in boost
    
private:
    ComfoAir* comfoair;
    MQTT* mqtt;
    
    // Current state
    uint8_t current_fan_speed;     // 0-3 (actual fan speed)
    uint8_t speed_before_boost;    // Speed to return to after boost ends
    uint8_t current_temp_profile;  // 0=NORMAL, 1=HEATING, 2=COOLING

    // Operating mode. The unit is the authority: auto_mode is set optimistically
    // on a button press and follows what the unit reports. A report that
    // contradicts a button press is not shown while that command is still on its
    // way (it is the mode from before the press); once the hold is over the
    // display goes to the unit's last report, whatever it is.
    bool auto_mode;                // shown on the AUTO button; true = unit follows its schedule
    bool unit_mode_known;          // the unit has reported its mode at least once
    bool unit_reports_auto;        // last mode reported by the unit
    bool mode_hold_active;         // a command that sets the mode was sent recently
    unsigned long mode_hold_start; // millis() when that command was sent
    static const unsigned long MODE_HOLD_MS = 4000;  // send -> bridge poll (1.5 s) -> report
    bool boost_started_in_auto;    // return to auto (not a manual speed) when the boost ends
    unsigned long last_auto_command_time;  // millis() of the last AUTO press (0 = never)
    // Client mode: hold speed commands this long after an AUTO press. Returning
    // to auto usually changes the speed at the unit, and the bridge ignores MQTT
    // speed commands for 2 s after such a change (unit wins).
    static const unsigned long AUTO_SETTLE_MS = 3500;
    
    // Ã¢Å“â€¦ LOCAL BOOST TIMER (managed entirely by ESP32)
    bool boost_timer_active;           // Is boost timer running?
    unsigned long boost_end_time;      // millis() when boost should end
    unsigned long last_timer_update;   // Last time we updated the display
    static const unsigned long BOOST_DURATION_MS = 20 * 60 * 1000;  // 20 minutes in ms
    static const unsigned long TIMER_UPDATE_INTERVAL = 60000;       // Update display every 60 seconds (1 minute)
    
    // Demo mode flag (auto-detected based on CAN availability)
    bool demo_mode;
    unsigned long last_can_feedback;
    static const unsigned long CAN_TIMEOUT = 5000; // 5 seconds without CAN = demo mode
    
    // Input debouncing for remote client mode (prevent command flooding)
    unsigned long last_fan_speed_change;
    unsigned long last_temp_profile_change;
    uint8_t pending_fan_speed;
    uint8_t pending_temp_profile;
    bool fan_speed_command_pending;
    bool temp_profile_command_pending;
    static const unsigned long COMMAND_DEBOUNCE_MS = 2000; // Wait 2s before sending command
    
    // Internal helper functions
    void processPendingCommands();
    void updateBoostTimer();  // Ã¢Å“â€¦ NEW: Check and update boost timer every loop
    void endBoost(bool may_return_to_auto = true);  // Ã¢Å“â€¦ NEW: End boost and return to previous speed
    void updateDisplay();     // Update fan speed display and timer
    
    // Send command (via CAN or MQTT depending on configuration)
    void sendFanSpeedCommand(uint8_t speed);
    void sendTempProfileCommand(uint8_t profile);
    void sendAutoCommand();
    void setAutoModeDisplay(bool is_auto);  // update state + AUTO button
    bool modeHoldActive();                  // a mode-changing command is still in flight
    void reconcileOperatingMode();          // after the hold: show the unit's last report
    
    // Check if in demo mode
    bool isDemoMode();
};

} // namespace comfoair

#endif