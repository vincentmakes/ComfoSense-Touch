#ifndef SCREEN_MANAGER_H
#define SCREEN_MANAGER_H

#include <Arduino.h>
#include "alert_wake.h"

namespace comfoair {

class ScreenManager {
public:
    ScreenManager();
    
    // Initialize with backlight control function and IO expander write function
    // ioWriteFn: function to write to IO expander registers (routes to TCA9554 or CH32V003)
    void begin(void (*backlightControlFn)(bool on),
               void (*ioWriteFn)(uint8_t reg, uint8_t val) = nullptr);
    
    // Call this in main loop - MUST be called frequently for V3 software PWM generation
    // V4: No PWM processing needed in loop (hardware handles it)
    void loop();
    
    // Call this from touch callback to wake screen
    void onTouchDetected();
    
    // The unit's faults changed (rules in alert_wake.h). Both arguments count
    // only the faults that wake the screen (ErrorSet::wakesScreen()).
    // gained_fault: one is new, the screen goes on, also at night, and stays on
    // until a touch. any_fault false: none is left (the external filter alarm,
    // 78, may still be shown), back to the night rule after the wake duration.
    // Returns true when it turned the screen on.
    bool noteAlert(bool gained_fault, bool any_fault);

    // Manual screen control
    void setScreenOn(bool on);
    bool isScreenOn() const { return screen_is_on; }
    
    // Brightness control (BRIGHTNESS_MIN_PERCENT-100; DIMMING_DEFAULT_BRIGHTNESS
    // from secrets.h may be lower and applies until a value is stored)
    // V3: Adjusts software PWM duty cycle (only works if dimming enabled + R36/R40 soldered)
    // V4: Writes directly to CH32V003 hardware PWM register 0x05 (always works)
    // Called for every step of the brightness slider: no serial output.
    void setBrightness(uint8_t brightness);
    uint8_t getBrightness() const { return current_brightness; }
    // Store the current brightness in NVS (read back by begin()); only
    // written when it differs from the stored value.
    void saveBrightness();
    // Dimming works on this board with this configuration
    bool isDimmingAvailable() const { return dimming_enabled; }
    // V3: brightness is software PWM driven from loop()
    bool usesSoftwarePWM() const { return dimming_enabled && !use_hardware_pwm; }
    
    // NTM configuration. begin() reads on/off and the window from NVS (the
    // settings screen), falling back to secrets.h. The two setters below apply
    // at once and save to NVS 3 s after the last change (from loop()); if "now"
    // is inside the window they do not blank the screen but start the wake
    // timer, so it goes off after the wake duration.
    void setNightTimeModeEnabled(bool enabled);
    void setPermanentNightMode(bool permanent);
    // Window times in minutes of the day (0-1439, 22:30 = 1350)
    void setNightTimeWindow(uint16_t start_min, uint16_t end_min);
    void setWakeDuration(uint32_t duration_ms);
    bool isNightTimeModeEnabled() const { return ntm_enabled; }
    bool isPermanentNightMode() const { return permanent_ntm; }
    uint16_t getNightStartMinute() const { return ntm_start_min; }
    uint16_t getNightEndMinute() const { return ntm_end_min; }
    
    // Get current IO expander output state (for main.cpp to track)
    uint8_t getIOOutputState() const { return io_output_state; }
    
private:
    void (*backlight_control)(bool on);
    void (*io_write)(uint8_t reg, uint8_t val);   // Renamed from tca_write
    
    // IO expander state tracking
    uint8_t io_output_state;   // Current output register value (renamed from tca_output_state)
    
    // Dimming configuration
    bool dimming_enabled;        // true if ANY dimming is active (V3 sw or V4 hw)
    bool use_hardware_pwm;       // true for V4 (CH32V003), false for V3 (TCA9554)
    uint8_t exio_pwm_pin;        // EXIO pin for software PWM - V3 only (5 = EXIO5)
    uint8_t current_brightness;  // 0-100
    uint8_t saved_brightness;    // value stored in NVS
    
    // PWM state for V3 software PWM (unused on V4)
    unsigned long last_pwm_update;
    bool pwm_state;              // Current PWM pin state (high/low)
    uint16_t pwm_on_time_us;     // ON time in microseconds
    uint16_t pwm_period_us;      // Total period in microseconds (16700us = 60Hz)
    
    // NTM configuration
    bool ntm_enabled;
    bool permanent_ntm;
    uint16_t ntm_start_min;      // minutes of the day, 0-1439
    uint16_t ntm_end_min;
    uint32_t wake_duration_ms;

    // Night mode as begin() reads it back from NVS (stored value, else the
    // secrets.h fallback): the deferred save writes only what differs
    bool ntm_saved_enabled;
    uint16_t ntm_saved_start;
    uint16_t ntm_saved_end;
    bool ntm_rewrite_window;     // stored window was invalid: write both times
    bool ntm_save_pending;
    unsigned long ntm_changed_ms;
    
    // Runtime state
    bool screen_is_on;
    bool in_night_time_window;
    unsigned long last_touch_time;
    unsigned long screen_off_time;
    
    AlertWake alert;               // while it holds, the night rule never turns the screen off

    // Helper functions
    bool isInNightTimeWindow();
    void updateNightTimeState();
    void startWakeTimer();         // as a touch does: off after wake_duration_ms
    void resyncNightTimeState();   // after a setter: window state without the edges
    void turnScreenOn();
    void turnScreenOff();
    void updatePWM();              // V3 software PWM update via I2C
    void calculatePWMTiming(bool verbose = true);  // V3: Calculate ON/OFF times based on brightness
    void setPWMPin(bool state);    // V3: Set EXIO5 high or low via I2C
    void setHardwareBrightness(uint8_t percent, bool verbose = true);  // V4: Write to CH32V003 PWM register
    void loadBrightness();         // from NVS, DIMMING_DEFAULT_BRIGHTNESS if none stored
    void loadNightMode();          // from NVS, secrets.h values for missing/invalid keys
    void saveNightModeIfDue();     // deferred save, called at the top of loop()
    void noteNightModeChange();
};

} // namespace comfoair

#endif // SCREEN_MANAGER_H
