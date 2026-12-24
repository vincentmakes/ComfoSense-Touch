#ifndef CONTROL_MANAGER_H
#define CONTROL_MANAGER_H

#include <Arduino.h>
#include "mode_command.h"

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
    void toggleMode();     // AUTO / MANUAL button: switch the unit to the other mode
    void setMode(bool to_manual);  // switch the unit to this mode (toggleMode(), web app)
    void setTempProfile(uint8_t profile); // 0 = normal, 1 = cool, 2 = warm (order of the profile button)
    
    // CAN feedback handlers (called when CAN messages received)
    bool updateFanSpeedFromCAN(uint8_t speed);       // true: the shown speed changed
    void updateTempProfileFromCAN(uint8_t profile);
    void updateOperatingModeFromCAN(uint8_t mode);  // PDO 49 value, see ModeCommand::MODE_*
    bool updateManualModeFromCAN(bool is_manual);   // PDO 56: the unit's auto / manual mode; true: button changed

    // Client mode: a command of this screen is waiting to be sent, a mode
    // command is in flight, or a command was sent less than
    // COMMAND_IN_FLIGHT_MS ago. The broker may still hold the value from
    // before it. Always false on a screen wired to the unit.
    bool commandInFlight();
    
    // Getters
    uint8_t getCurrentFanSpeed() { return current_fan_speed; }
    bool isBoostActive() { return boost_timer_active; }
    bool isManualMode() { return manual_mode; }
    // What the mode button shows: MODE (nothing reported or pressed yet), AUTO or MANUAL
    enum ShownMode { SHOWN_MODE_UNKNOWN, SHOWN_MODE_AUTO, SHOWN_MODE_MANUAL };
    ShownMode getShownMode() const {
        if (!mode_shown) return SHOWN_MODE_UNKNOWN;
        return manual_mode ? SHOWN_MODE_MANUAL : SHOWN_MODE_AUTO;
    }
    uint8_t getCurrentTempProfile() { return current_temp_profile; }
    int getRemainingBoostMinutes();  // Returns minutes remaining in boost
    
private:
    ComfoAir* comfoair;
    MQTT* mqtt;
    
    // Current state
    uint8_t current_fan_speed;     // 0-3 (actual fan speed)
    uint8_t speed_before_boost;    // Speed to return to after boost ends
    uint8_t current_temp_profile;  // 0 = normal, 1 = cool, 2 = warm (order of the profile button)

    // Operating mode, as on the ComfoSense C: AUTO (the unit follows its
    // schedule; a speed set by hand is temporary and the unit ends it by itself)
    // or MANUAL (a speed set by hand stays). The button shows the mode and a
    // press switches to the other one. Minus / plus / BOOST never change it.
    //
    // The unit is the authority. A press is shown at once; a report that says
    // the opposite is not shown while that command is on its way, and once the
    // hold is over the button shows the unit's last report, whatever it is.
    bool manual_mode;              // shown on the button
    bool mode_shown;               // false until the first report or press: button shows MODE
    bool unit_mode_known;          // the unit has reported auto or manual at least once
    bool manual_flag_known;        // ... as its ventilation mode (PDO 56), which then decides alone
    bool unit_reports_manual;      // last mode reported by the unit
    bool unit_on_schedule;         // last report was "auto" with no temporary speed
    bool mode_hold_active;         // a mode command was sent recently
    unsigned long mode_hold_start; // millis() when that command was sent
    static const unsigned long MODE_HOLD_MS = 4000;  // send -> bridge poll (1.5 s) -> report
    bool boost_started_on_schedule;  // boost end: back to the schedule, not to a speed
    unsigned long last_auto_command_time;  // millis() of the last "auto" sent (0 = never)
    // Client mode: hold speed commands this long after sending "auto". Returning
    // to the schedule usually changes the speed at the unit, and the bridge
    // ignores MQTT speed commands for 2 s after such a change (unit wins).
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
    // Client mode: when the last speed, mode or profile command went out
    bool command_sent;
    unsigned long last_command_sent;
    static const unsigned long COMMAND_IN_FLIGHT_MS = 5000;
    void noteCommandSent();
    
    // Internal helper functions
    void processPendingCommands();
    void updateBoostTimer();  // Ã¢Å“â€¦ NEW: Check and update boost timer every loop
    void endBoost(bool may_return_to_schedule = true);  // Ã¢Å“â€¦ NEW: End boost and return to previous speed
    void updateDisplay();     // Update fan speed display and timer
    
    // Send command (via CAN or MQTT depending on configuration)
    void sendFanSpeedCommand(uint8_t speed);
    void sendTempProfileCommand(uint8_t profile);
    void sendModeCommand(bool to_auto);     // "auto" or "manual"
    void returnToSchedule();                // send "auto" while staying in auto mode
    void setModeDisplay(bool is_manual);    // update state + button
    bool applyUnitMode(bool is_manual);     // the unit reported auto or manual: button follows (true: changed)
    bool modeHoldActive();                  // a mode command is still in flight
    void reconcileOperatingMode();          // after the hold: show the unit's last report
    
    // Check if in demo mode
    bool isDemoMode();
};

} // namespace comfoair

#endif