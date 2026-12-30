#include "screen_manager.h"
#include "../board_config.h"
#include "../config/build_defaults.h"
#include "../config/config_store.h"
#include "night_window.h"
#include "brightness_limits.h"
#include <time.h>
#include <Preferences.h>

#include "../serial_logger.h"
#define Serial LogSerial 


// EXIO pin definitions for V3 software PWM (1-based, subtract 1 for bit position)
#define EXIO_PWM 5  // EXIO5 connected to AP3032 FB pin (V3 only)

// Brightness set on the performance screen, kept across reboots
static const char* PREFS_NAMESPACE = "comfosense";
static const char* PREFS_KEY_BRIGHTNESS = "brightness";
// Night mode set on the settings screen, same namespace
static const char* PREFS_KEY_NTM_ON = "ntm_on";
// Window in minutes of the day (UShort). The keys "ntm_start" / "ntm_end" of
// early 1.8.0 builds held hours: they are no longer read or written, so an
// hour can never be taken for minutes.
static const char* PREFS_KEY_NTM_START = "ntm_start_m";
static const char* PREFS_KEY_NTM_END = "ntm_end_m";
// A run of stepper taps is one NVS write: saved this long after the last change
static const unsigned long NTM_SAVE_DELAY_MS = 3000;

namespace comfoair {

ScreenManager::ScreenManager() 
    : backlight_control(nullptr),
      io_write(nullptr),
      io_output_state(0x0E),   // V3 default: backlight on, LCD reset + SD CS high (0b00001110)
                                // V4: overwritten during begin() to 0xBF
      dimming_enabled(false),
      use_hardware_pwm(false),
      exio_pwm_pin(EXIO_PWM),
      current_brightness(DIMMING_DEFAULT_BRIGHTNESS),
      saved_brightness(DIMMING_DEFAULT_BRIGHTNESS),
      last_pwm_update(0),
      pwm_state(false),
      pwm_on_time_us(0),
      pwm_period_us(16700),  // 60Hz = 16700us period
                             // Flicker-free with R40=0 ohm (no filtering), range is limited by R36
      ntm_enabled(NTM_ENABLED),
      permanent_ntm(config().ntm_permanent),
      ntm_start_min(NTM_START_HOUR * 60),
      ntm_end_min(NTM_END_HOUR * 60),
      wake_duration_ms(config().ntm_wake_s * 1000UL),
      ntm_saved_enabled(NTM_ENABLED),
      ntm_saved_start(NTM_START_HOUR * 60),
      ntm_saved_end(NTM_END_HOUR * 60),
      ntm_rewrite_window(false),
      ntm_save_pending(false),
      ntm_changed_ms(0),
      screen_is_on(true),
      in_night_time_window(false),
      last_touch_time(0),
      screen_off_time(0)
{
}

void ScreenManager::begin(void (*backlightControlFn)(bool on),
                           void (*ioWriteFn)(uint8_t reg, uint8_t val)) {
    backlight_control = backlightControlFn;
    io_write = ioWriteFn;
    
    Serial.println("\n=== Screen Manager Initialized ===");
    
    // Set initial IO output state based on board version
    if (isTouchLCDv4()) {
        io_output_state = 0xBF;  // V4: CH32V003 all high EXCEPT BEE_EN (bit 6)
    }
    Serial.printf("IO Output State: 0x%02X\n", io_output_state);

    loadBrightness();
    loadNightMode();
    
    // ================================================================
    // DIMMING CONFIGURATION - version-aware
    // ================================================================
    if (config().dim_on) {
        if (isTouchLCDv3() && io_write) {
            // ---- V3: Software PWM via TCA9554 EXIO5 ----
            dimming_enabled = true;
            use_hardware_pwm = false;
            Serial.printf("Dimming: SOFTWARE PWM on EXIO%d via I2C (V3, 60Hz)\n", exio_pwm_pin);
            Serial.printf("Default Brightness: %d%%\n", current_brightness);
            Serial.println("Hardware: EXIO5 → AP3032 FB pin (R40=0Ω, direct connection)");
            Serial.println("Note: Using inverted mapping (100=brightest, 0=darkest)");
            
            // Initialize PWM timing
            calculatePWMTiming();
            
            // Start EXIO5 LOW (brightest/most stable) during init
            Serial.println("[Init] Setting EXIO5 LOW for stable startup");
            setPWMPin(false);
            pwm_state = false;
            last_pwm_update = micros();
            
            delay(100);  // Give AP3032 time to stabilize
            Serial.println("[Init] AP3032 stabilized, PWM will start in loop()");
            
        } else if (isTouchLCDv4() && io_write) {
            // ---- V4: Hardware PWM via CH32V003 register 0x05 ----
            // R36=62K and R40=10K are factory-populated on V4
            // The CH32V003 generates flicker-free PWM on its dedicated EXIO_PWM pin
            dimming_enabled = true;
            use_hardware_pwm = true;
            Serial.println("Dimming: HARDWARE PWM via CH32V003 reg 0x05 (V4)");
            Serial.printf("Default Brightness: %d%%\n", current_brightness);
            Serial.println("Hardware: CH32V003 EXIO_PWM → R40(10K) → AP3032 FB");
            Serial.printf("PWM range: 0–%d (safe max)\n", CH32V003_PWM_MAX);
            
            // Set initial brightness
            setHardwareBrightness(current_brightness);
            
        } else {
            dimming_enabled = false;
            use_hardware_pwm = false;
            Serial.println("Dimming: DISABLED (no IO write function provided)");
        }
    } else {
        dimming_enabled = false;
        use_hardware_pwm = false;
        Serial.println("Dimming: DISABLED (DIMMING_ENABLED = false)");
    }
    
    Serial.printf("NTM Enabled: %s\n", ntm_enabled ? "YES" : "NO");
    
    if (ntm_enabled) {
        if (permanent_ntm) {
            Serial.println("NTM Mode: PERMANENT (always active)");
        } else {
            Serial.printf("NTM Window: %02d:%02d to %02d:%02d\n", ntm_start_min / 60, ntm_start_min % 60,
                          ntm_end_min / 60, ntm_end_min % 60);
        }
        Serial.printf("Wake Duration: %lu seconds\n", wake_duration_ms / 1000);
    }
    
    // Start with screen on
    turnScreenOn();
}

void ScreenManager::loop() {
    // Before everything else: the NTM part below returns early in several places
    saveNightModeIfDue();

    // ================================================================
    // V3 SOFTWARE PWM - must be called every loop iteration
    // V4: No processing needed - CH32V003 handles PWM in hardware
    // ================================================================
    if (dimming_enabled && !use_hardware_pwm && screen_is_on) {
        // V3 only: Software PWM with startup delay
        static bool pwm_started = false;
        static unsigned long start_time = millis();
        
        if (!pwm_started && (millis() - start_time) > 2000) {
            Serial.println("[PWM] Starting V3 software PWM after initialization delay");
            pwm_started = true;
        }
        
        if (pwm_started) {
            updatePWM();
        }
    }
    
    // ================================================================
    // NIGHT TIME MODE - common to both V3 and V4
    // ================================================================
    if (!ntm_enabled) {
        return; // NTM disabled, screen stays on always
    }
    
    // Update whether we're in the night time window
    updateNightTimeState();
    
    // If not in night time window (and not permanent), screen should be on
    if (!in_night_time_window && !permanent_ntm) {
        if (!screen_is_on) {
            turnScreenOn();
        }
        return;
    }
    
    // We're in night time window (or permanent mode is active)

    // A fault of the unit is shown until somebody touches the screen
    if (alert.holding()) return;
    
    // Check if we need to turn screen off after wake duration expires
    if (screen_is_on && last_touch_time > 0) {
        unsigned long elapsed = millis() - last_touch_time;
        
        if (elapsed >= wake_duration_ms) {
            Serial.printf("[NTM] Wake duration expired (%lu ms), turning screen off\n", elapsed);
            turnScreenOff();
            last_touch_time = 0; // Reset
        }
    }
    
    // If screen is off and we're in NTM, it should stay off until touch
    if (!screen_is_on && last_touch_time == 0) {
        // Screen is correctly off during NTM, waiting for touch
        return;
    }
}

// ============================================================================
// V3 SOFTWARE PWM FUNCTIONS
// These are only used on V3 boards - guarded by use_hardware_pwm check
// ============================================================================

void ScreenManager::updatePWM() {
    if (!io_write || !dimming_enabled || use_hardware_pwm) return;
    
    unsigned long now = micros();
    unsigned long elapsed = now - last_pwm_update;
    
    // Handle edge case: brightness 0 = always off
    if (pwm_on_time_us == 0) {
        if (pwm_state) {
            pwm_state = false;
            setPWMPin(false);
        }
        return;
    }
    
    // Handle edge case: brightness 100 = always on
    if (pwm_on_time_us >= pwm_period_us) {
        if (!pwm_state) {
            pwm_state = true;
            setPWMPin(true);
        }
        return;
    }
    
    // Normal PWM operation
    if (pwm_state) {
        // Currently ON, check if we need to turn OFF
        if (elapsed >= pwm_on_time_us) {
            pwm_state = false;
            setPWMPin(false);
            last_pwm_update = now;
        }
    } else {
        // Currently OFF, check if we need to start new period
        uint16_t off_time_us = pwm_period_us - pwm_on_time_us;
        if (elapsed >= off_time_us) {
            pwm_state = true;
            setPWMPin(true);
            last_pwm_update = now;
        }
    }
}

void ScreenManager::setPWMPin(bool state) {
    // V3 software PWM only - do NOT call on V4!
    if (!io_write || use_hardware_pwm) return;
    
    // CRITICAL SAFEGUARD: Don't modify IO state if screen is off
    // This prevents PWM from accidentally turning backlight back on
    if (!screen_is_on) {
        return;
    }
    
    // Update the TCA output state for EXIO5 (bit 4, since EXIO5 is pin 5, 1-indexed)
    uint8_t bit_position = exio_pwm_pin - 1;  // EXIO5 -> bit 4
    
    uint8_t old_state = io_output_state;
    
    if (state) {
        io_output_state |= (1 << bit_position);
    } else {
        io_output_state &= ~(1 << bit_position);
    }
    
    // DEBUG: Log state changes periodically (first 10 seconds)
    static unsigned long last_debug = 0;
    static unsigned long start_time = millis();
    static int toggle_count = 0;
    
    toggle_count++;
    
    if (millis() - last_debug >= 2000 && (millis() - start_time) < 20000) {
        Serial.printf("[PWM DEBUG V3] Toggles/2s: %d, State=%d, IO: 0x%02X -> 0x%02X, Bri=%d%%, ON=%dus\n", 
                      toggle_count, state, old_state, io_output_state, 
                      current_brightness, pwm_on_time_us);
        last_debug = millis();
        toggle_count = 0;
    }
    
    // Write to TCA9554 output register
    io_write(TCA9554_REG_OUTPUT, io_output_state);
}

void ScreenManager::calculatePWMTiming(bool verbose) {
    // V3 only: Invert brightness for intuitive control
    // AP3032 FB works opposite: HIGH = darker, LOW = brighter
    // So we invert: user 100 -> 0% duty (brightest), user 0 -> 100% duty (darkest)
    
    uint8_t inverted_brightness = 100 - current_brightness;
    pwm_on_time_us = (uint16_t)((inverted_brightness * pwm_period_us) / 100);
    
    if (!verbose) return;
    Serial.printf("[Dimming V3] Brightness: %d%% -> Inverted: %d%% -> ON time: %dus/%dus (%.1f%% duty)\n",
                  current_brightness, inverted_brightness, pwm_on_time_us, pwm_period_us,
                  (pwm_on_time_us * 100.0f) / pwm_period_us);
}

// ============================================================================
// V4 HARDWARE PWM FUNCTION
// Single I2C write to CH32V003 register 0x05 - flicker-free, instant
// ============================================================================

void ScreenManager::setHardwareBrightness(uint8_t percent, bool verbose) {
    if (!io_write || !use_hardware_pwm) return;
    
    // V4 CH32V003 PWM -> R40 -> AP3032 FB pin
    // Higher duty = more FB pull-down = DIMMER
    // But the response is non-linear: duty 0-80 all look equally bright
    // because AP3032 is at full current. Visible dimming starts ~duty 80.
    // Map 0-100% to the useful visible range for natural-feeling control:
    //   100% -> duty 30  (brightest with slight headroom)
    //   0%   -> duty 240 (very dim but not fully off - turnScreenOff handles that)
    static const uint8_t DUTY_BRIGHT = 30;   // 100% brightness
    static const uint8_t DUTY_DIM    = 240;  // 0% brightness
    
    uint8_t duty = DUTY_DIM - (uint8_t)(((uint16_t)percent * (DUTY_DIM - DUTY_BRIGHT)) / 100);
    io_write(CH32V003_REG_PWM, duty);
    
    if (!verbose) return;
    Serial.printf("[Dimming V4] Brightness: %d%% → PWM duty: %d (range %d–%d)\n", 
                  percent, duty, DUTY_BRIGHT, DUTY_DIM);
}

// ============================================================================
// COMMON FUNCTIONS - work on both V3 and V4
// ============================================================================

void ScreenManager::onTouchDetected() {
    // Also with NTM off, so the hold does not outlive the touch. The wake timer
    // starts below as for any touch on a lit screen.
    if (alert.onTouch()) Serial.println("[NTM] Touch detected - fault seen");

    if (!ntm_enabled) {
        return; // NTM disabled, touches don't affect screen state
    }
    
    // If we're in night time window (or permanent mode) and screen is off, wake it
    if ((in_night_time_window || permanent_ntm) && !screen_is_on) {
        Serial.println("[NTM] Touch detected - waking screen");
        turnScreenOn();
        last_touch_time = millis();
    }
    // If screen is already on during NTM, reset the wake timer
    else if ((in_night_time_window || permanent_ntm) && screen_is_on) {
        Serial.println("[NTM] Touch detected - resetting wake timer");
        last_touch_time = millis();
    }
}

bool ScreenManager::noteAlert(bool gained_fault, bool any_fault) {
    switch (alert.onFaults(gained_fault, any_fault)) {
        case AlertWake::WAKE:
            if (screen_is_on) return false;
            Serial.println("[NTM] New fault of the unit - waking screen");
            turnScreenOn();
            return true;

        case AlertWake::RELEASE:
            // Not dark at once: the normal time after a touch, from now
            startWakeTimer();
            return false;

        default:
            return false;
    }
}

void ScreenManager::startWakeTimer() {
    last_touch_time = millis();
    if (last_touch_time == 0) last_touch_time = 1;  // 0 = "no wake timer"
}

void ScreenManager::setScreenOn(bool on) {
    if (on) {
        turnScreenOn();
    } else {
        turnScreenOff();
    }
}

void ScreenManager::setBrightness(uint8_t brightness) {
    if (brightness > 100) brightness = 100;
    if (brightness < BRIGHTNESS_MIN_PERCENT) brightness = BRIGHTNESS_MIN_PERCENT;
    
    if (current_brightness != brightness) {
        current_brightness = brightness;
        
        // While the screen is off the new value is applied by turnScreenOn()
        if (use_hardware_pwm) {
            // V4: One I2C write, done
            if (screen_is_on) setHardwareBrightness(brightness, false);
        } else if (dimming_enabled) {
            // V3: Recalculate software PWM timing
            calculatePWMTiming(false);
        }
    }
}

void ScreenManager::loadBrightness() {
    Preferences prefs;
    uint8_t value = DIMMING_DEFAULT_BRIGHTNESS;
    bool stored = false;
    if (prefs.begin(PREFS_NAMESPACE, false)) {
        stored = prefs.isKey(PREFS_KEY_BRIGHTNESS);
        if (stored) value = prefs.getUChar(PREFS_KEY_BRIGHTNESS, DIMMING_DEFAULT_BRIGHTNESS);
        prefs.end();
    }
    if (value > 100) value = 100;
    // A value stored before the minimum existed (slider at 0): raised to it.
    // DIMMING_DEFAULT_BRIGHTNESS is used as written (owner's configuration).
    if (stored && value < BRIGHTNESS_MIN_PERCENT) value = BRIGHTNESS_MIN_PERCENT;
    current_brightness = value;
    saved_brightness = value;
    Serial.printf("Brightness: %d%% (%s)\n", value, stored ? "saved" : "default");
}

void ScreenManager::saveBrightness() {
    if (current_brightness == saved_brightness) return;
    // Below the minimum only as the untouched secrets.h default: not stored
    if (current_brightness < BRIGHTNESS_MIN_PERCENT) return;

    Preferences prefs;
    if (!prefs.begin(PREFS_NAMESPACE, false)) {
        Serial.println("[Dimming] Could not open NVS - brightness not saved");
        return;
    }
    bool ok = prefs.putUChar(PREFS_KEY_BRIGHTNESS, current_brightness) == 1;
    prefs.end();

    if (ok) {
        saved_brightness = current_brightness;
        Serial.printf("[Dimming] Brightness saved: %d%%\n", current_brightness);
    } else {
        Serial.println("[Dimming] Writing NVS failed - brightness not saved");
    }
}

void ScreenManager::setNightTimeModeEnabled(bool enabled) {
    if (enabled == ntm_enabled) return;
    ntm_enabled = enabled;
    Serial.printf("[NTM] Mode %s\n", enabled ? "ENABLED" : "DISABLED");

    if (enabled) {
        // in_night_time_window may be stale from before it was switched off
        resyncNightTimeState();
    } else if (!screen_is_on) {
        // loop() leaves the screen alone while NTM is off: never leave it dark
        turnScreenOn();
    }
    noteNightModeChange();
}

void ScreenManager::setPermanentNightMode(bool permanent) {
    permanent_ntm = permanent;
    Serial.printf("[NTM] Permanent mode: %s\n", permanent ? "YES" : "NO");
}

void ScreenManager::setNightTimeWindow(uint16_t start_min, uint16_t end_min) {
    start_min %= NIGHT_MINUTES_PER_DAY;
    end_min %= NIGHT_MINUTES_PER_DAY;
    if (start_min == ntm_start_min && end_min == ntm_end_min) return;
    ntm_start_min = start_min;
    ntm_end_min = end_min;
    Serial.printf("[NTM] Night window updated: %02d:%02d to %02d:%02d\n",
                  ntm_start_min / 60, ntm_start_min % 60, ntm_end_min / 60, ntm_end_min % 60);
    if (ntm_enabled) resyncNightTimeState();
    noteNightModeChange();
}

void ScreenManager::setWakeDuration(uint32_t duration_ms) {
    wake_duration_ms = duration_ms;
    Serial.printf("[NTM] Wake duration updated: %lu seconds\n", duration_ms / 1000);
}

bool ScreenManager::isInNightTimeWindow() {
    if (permanent_ntm) {
        return true; // Permanent mode = always in "night time"
    }
    
    // Get current time
    time_t now;
    struct tm timeinfo;
    time(&now);
    localtime_r(&now, &timeinfo);
    
    // Minutes of the day. Crossing midnight (22:30 -> 06:30) or not
    // (01:00 -> 05:00); start == end is empty
    return night_in_window(timeinfo.tm_hour * 60 + timeinfo.tm_min, ntm_start_min, ntm_end_min) != 0;
}

void ScreenManager::updateNightTimeState() {
    bool was_in_window = in_night_time_window;
    in_night_time_window = isInNightTimeWindow();
    
    // Detect transition into night time window
    if (!was_in_window && in_night_time_window) {
        Serial.println("[NTM] Entering night time window");
        if (screen_is_on && !alert.holding()) {
            Serial.println("[NTM] Turning screen off (entering night time)");
            turnScreenOff();
        }
    }
    // Detect transition out of night time window
    else if (was_in_window && !in_night_time_window && !permanent_ntm) {
        Serial.println("[NTM] Exiting night time window");
        if (!screen_is_on) {
            Serial.println("[NTM] Turning screen on (day time)");
            turnScreenOn();
        }
    }
}

// A setter changed the window or switched NTM on: take the window state as it
// is now WITHOUT the edges of updateNightTimeState(). Entering the window that
// way must not blank the screen under the finger that just changed the
// setting: the wake timer starts instead and loop() switches the screen off
// after wake_duration_ms. Leaving it is handled by loop() (screen on outside
// the window).
void ScreenManager::resyncNightTimeState() {
    in_night_time_window = isInNightTimeWindow();
    if ((in_night_time_window || permanent_ntm) && screen_is_on) {
        startWakeTimer();
    }
}

void ScreenManager::noteNightModeChange() {
    ntm_save_pending = true;
    ntm_changed_ms = millis();
}

void ScreenManager::loadNightMode() {
    Preferences prefs;
    bool enabled = NTM_ENABLED;
    // secrets.h holds whole hours; the window is kept in minutes of the day
    const uint16_t default_start = NTM_START_HOUR * 60;
    const uint16_t default_end = NTM_END_HOUR * 60;
    uint16_t start = default_start;
    uint16_t end = default_end;
    bool stored = false;
    if (prefs.begin(PREFS_NAMESPACE, false)) {
        if (prefs.isKey(PREFS_KEY_NTM_ON)) { enabled = prefs.getBool(PREFS_KEY_NTM_ON, NTM_ENABLED); stored = true; }
        if (prefs.isKey(PREFS_KEY_NTM_START)) { start = prefs.getUShort(PREFS_KEY_NTM_START, default_start); stored = true; }
        if (prefs.isKey(PREFS_KEY_NTM_END)) { end = prefs.getUShort(PREFS_KEY_NTM_END, default_end); stored = true; }
        prefs.end();
    }
    // Where the values come from when nothing is stored: secrets.h if one was
    // compiled in, else the built-in values of build_defaults.h
    const char* default_label = BUILD_HAS_SECRETS_H ? "secrets.h" : "defaults";
    // The secrets.h window is always accepted (start == end there is an empty
    // window, as before); anything else must be a valid window
    if ((start != default_start || end != default_end) && !night_window_valid(start, end)) {
        Serial.printf("[NTM] Stored window %u to %u (minutes) invalid - using %s\n",
                      (unsigned)start, (unsigned)end, default_label);
        start = default_start;
        end = default_end;
        ntm_rewrite_window = true;   // what is stored is not what is used
    }
    ntm_enabled = enabled;
    ntm_start_min = start;
    ntm_end_min = end;
    ntm_saved_enabled = enabled;
    ntm_saved_start = start;
    ntm_saved_end = end;
    Serial.printf("NTM settings: %s, %02d:%02d to %02d:%02d (%s)\n", enabled ? "on" : "off",
                  start / 60, start % 60, end / 60, end % 60, stored ? "saved" : default_label);
}

void ScreenManager::saveNightModeIfDue() {
    if (!ntm_save_pending || millis() - ntm_changed_ms < NTM_SAVE_DELAY_MS) return;
    ntm_save_pending = false;

    // A key is written only if begin() would read back something else.
    // Changed and changed back = nothing to write.
    bool write_on = ntm_enabled != ntm_saved_enabled;
    bool write_start = ntm_rewrite_window || ntm_start_min != ntm_saved_start;
    bool write_end = ntm_rewrite_window || ntm_end_min != ntm_saved_end;
    if (!write_on && !write_start && !write_end) return;

    Preferences prefs;
    if (!prefs.begin(PREFS_NAMESPACE, false)) {
        Serial.println("[NTM] Could not open NVS - night mode not saved");
        return;
    }
    bool ok = true;
    if (write_on) {
        if (prefs.putBool(PREFS_KEY_NTM_ON, ntm_enabled) == 1) ntm_saved_enabled = ntm_enabled;
        else ok = false;
    }
    if (write_start) {
        if (prefs.putUShort(PREFS_KEY_NTM_START, ntm_start_min) == 2) ntm_saved_start = ntm_start_min;
        else ok = false;
    }
    if (write_end) {
        if (prefs.putUShort(PREFS_KEY_NTM_END, ntm_end_min) == 2) ntm_saved_end = ntm_end_min;
        else ok = false;
    }
    prefs.end();

    if (ok) {
        ntm_rewrite_window = false;
        Serial.printf("[NTM] Saved: %s, %02d:%02d to %02d:%02d\n", ntm_enabled ? "on" : "off",
                      ntm_start_min / 60, ntm_start_min % 60, ntm_end_min / 60, ntm_end_min % 60);
    } else {
        Serial.println("[NTM] Writing NVS failed - night mode not saved");
    }
}

// ============================================================================
// SCREEN ON/OFF - version-aware
// ============================================================================

void ScreenManager::turnScreenOn() {
    if (screen_is_on) {
        return; // Already on
    }
    
    Serial.println("[Screen] Turning ON");
    
    if (use_hardware_pwm) {
        // ---- V4: Hardware PWM - just set brightness ----
        setHardwareBrightness(current_brightness);

        // Defensive: never let buzzer bit creep into tracked output state
        io_output_state &= ~(1 << V4_BIT_BEE_EN);

    } else {
        // ---- V3: Software PWM + backlight bit ----
        
        // Ensure backlight bit is set in io_output_state
        io_output_state |= (1 << V3_BIT_BL_EN);
        
        // If dimming enabled, calculate PWM timing FIRST
        if (dimming_enabled && io_write) {
            calculatePWMTiming();
            
            // Set initial PWM state based on brightness
            if (current_brightness <= 50) {
                pwm_state = false;
                setPWMPin(false);
                Serial.printf("[Screen] Starting with PWM LOW (brightness=%d%%)\n", current_brightness);
            } else {
                pwm_state = true;
                setPWMPin(true);
                Serial.printf("[Screen] Starting with PWM HIGH (brightness=%d%%)\n", current_brightness);
            }
            
            last_pwm_update = micros();
        }
        
        // Turn on backlight (EXIO2 via TCA9554) AFTER setting PWM state
        if (backlight_control) {
            backlight_control(true);
        }
        
        // Final write to ensure both backlight and PWM state are correct
        if (io_write) {
            io_write(TCA9554_REG_OUTPUT, io_output_state);
            Serial.printf("[Screen] IO state after ON: 0x%02X (brightness=%d%%)\n", 
                          io_output_state, current_brightness);
        }
    }
    
    screen_is_on = true;
    screen_off_time = 0;
}

void ScreenManager::turnScreenOff() {
    if (!screen_is_on) {
        return; // Already off
    }
    
    Serial.println("[Screen] Turning OFF");
    
    if (use_hardware_pwm) {
        // ---- V4: Hardware PWM - set duty to max (inverted: max = off) ----
        if (io_write) {
            io_write(CH32V003_REG_PWM, CH32V003_PWM_MAX);
        }

        // Defensive: never let buzzer bit creep into tracked output state
        io_output_state &= ~(1 << V4_BIT_BEE_EN);

    } else {
        // ---- V3: Stop software PWM + clear backlight bit ----
        
        // Stop PWM FIRST (before turning off backlight)
        if (dimming_enabled && io_write) {
            pwm_state = false;
            setPWMPin(false);  // Set EXIO5 low
        }
        
        // Turn off backlight (EXIO2 via TCA9554)
        if (backlight_control) {
            backlight_control(false);
        }
        
        // Ensure backlight bit is cleared in io_output_state
        io_output_state &= ~(1 << V3_BIT_BL_EN);
        
        // Force final write to ensure backlight is OFF
        if (io_write) {
            io_write(TCA9554_REG_OUTPUT, io_output_state);
            Serial.printf("[Screen] IO state after OFF: 0x%02X\n", io_output_state);
        }
    }
    
    screen_is_on = false;
    screen_off_time = millis();
}

} // namespace comfoair
