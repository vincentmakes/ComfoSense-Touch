/*
 * TWAI Wrapper - Replaces esp32_can library with native ESP-IDF TWAI
 * Uses centralized board_config.h for automatic pin configuration
 * Supports:
 *   - Waveshare ESP32-S3-Touch-LCD-4.0 (CAN: TX=GPIO6, RX=GPIO0)
 *   - Waveshare ESP32-S3-RS485-CAN (CAN: TX=GPIO15, RX=GPIO16)
 */

#ifndef TWAI_WRAPPER_H
#define TWAI_WRAPPER_H

#include <Arduino.h>
#include "driver/twai.h"
#include "driver/gpio.h"
#include "../board_config.h"  // Centralized board detection and pin config

// CAN_FRAME structure compatible with old esp32_can library
typedef struct {
    uint32_t id;          // CAN ID
    uint8_t extended;     // Extended frame (1) or standard (0)
    uint8_t rtr;          // RTR frame
    uint8_t length;       // Data length
    union {
        uint8_t byte[8];
        uint8_t uint8[8];
        uint32_t uint32[2];
    } data;
} CAN_FRAME;

// The driver is installed and started by begin() only (bridge mode). Until
// then (always in remote client mode and on a disabled bridge) read(), sendFrame() and the health
// check do nothing and return false: no call touches the TWAI driver or the
// CAN pins (except holdIdle(), which only parks the TX pin).
class TWAIWrapper {
private:
    bool initialized;
    gpio_num_t tx_pin;
    gpio_num_t rx_pin;
    
public:
    TWAIWrapper() : initialized(false), tx_pin(GPIO_NUM_NC), rx_pin(GPIO_NUM_NC) {}
    
    // Get detected board type (for debugging/logging)
    BoardType getBoardType() const {
        return g_board_type;
    }

    // True once begin() installed and started the driver
    bool started() const {
        return initialized;
    }
    
    // Initialize TWAI driver using centralized board config
    bool begin(uint32_t baudrate) {
        // Get pins from centralized board config
        tx_pin = getCAN_TX();
        rx_pin = getCAN_RX();
        
        Serial.print("🚌 Initializing CAN bus on TX=GPIO");
        Serial.print((int)tx_pin);
        Serial.print(", RX=GPIO");
        Serial.println((int)rx_pin);
        
        // GPIO0 pull-up if used (Touch LCD board)
        if (rx_pin == GPIO_NUM_0) {
            pinMode(0, INPUT_PULLUP);
            delay(10);
        }
        
        // Select timing config based on baudrate
        twai_timing_config_t t_config;
        if (baudrate == 50000) {
            t_config = TWAI_TIMING_CONFIG_50KBITS();
        } else if (baudrate == 125000) {
            t_config = TWAI_TIMING_CONFIG_125KBITS();
        } else if (baudrate == 250000) {
            t_config = TWAI_TIMING_CONFIG_250KBITS();
        } else if (baudrate == 500000) {
            t_config = TWAI_TIMING_CONFIG_500KBITS();
        } else {
            // Default to 50k
            t_config = TWAI_TIMING_CONFIG_50KBITS();
        }
        
        // Accept all messages
        twai_filter_config_t f_config = TWAI_FILTER_CONFIG_ACCEPT_ALL();
        
        // Configure TWAI with detected pins
        twai_general_config_t g_config = {
            .mode = TWAI_MODE_NORMAL,
            .tx_io = tx_pin,
            .rx_io = rx_pin,
            .clkout_io = (gpio_num_t)TWAI_IO_UNUSED,
            .bus_off_io = (gpio_num_t)TWAI_IO_UNUSED,
            .tx_queue_len = 32,
            .rx_queue_len = 32,
            .alerts_enabled = TWAI_ALERT_ALL,
            .clkout_divider = 0
        };
        
        // Install driver
        if (twai_driver_install(&g_config, &t_config, &f_config) != ESP_OK) {
            Serial.println("❌ TWAI: Failed to install driver");
            return false;
        }
        
        // Start driver
        if (twai_start() != ESP_OK) {
            Serial.println("❌ TWAI: Failed to start driver");
            return false;
        }
        
        initialized = true;
        Serial.println("✅ TWAI Driver started successfully");
        return true;
    }
    
    // Bridge disabled on the setup page, instead of begin(): the box is silent
    // as if unplugged. Without the driver nothing is sent and nothing is
    // acknowledged; TX is held high (recessive) so that the board's isolator
    // and transceiver never see a floating or low TXD line, which could drive
    // the bus. The level is set before the pin becomes an output: no low
    // (dominant) pulse in between. RX is left alone, initialized stays false.
    void holdIdle() {
        gpio_num_t tx = getCAN_TX();
        gpio_set_level(tx, 1);
        pinMode((uint8_t)tx, OUTPUT);
        digitalWrite((uint8_t)tx, HIGH);
        Serial.printf("[TWAI] Driver not started, TX=GPIO%d held recessive\n", (int)tx);
    }
    
    // Set debugging mode (for compatibility - does nothing)
    void setDebuggingMode(bool debug) {
        // Native TWAI doesn't have this, but we keep for compatibility
    }
    
    // Watch for messages (for compatibility - does nothing as filter already set)
    void watchFor() {
        // Filter already configured in begin()
    }
    
    // Read a CAN frame (convert TWAI message to CAN_FRAME)
    // IMPROVED: Direct queue polling instead of relying solely on alerts
    bool read(CAN_FRAME &frame) {
        if (!initialized) return false;
        
        // Try direct receive first (non-blocking, 0 timeout)
        // This polls the receive queue directly regardless of alert state
        twai_message_t rx_msg = {};
        if (twai_receive(&rx_msg, 0) == ESP_OK) {
            // Convert TWAI message to CAN_FRAME
            frame.id = rx_msg.identifier;
            frame.extended = rx_msg.extd;
            frame.rtr = rx_msg.rtr;
            frame.length = rx_msg.data_length_code;
            memcpy(frame.data.byte, rx_msg.data, rx_msg.data_length_code);
            return true;
        }
        
        // Check for alerts (bus errors, etc.) even if no data received
        uint32_t alerts;
        if (twai_read_alerts(&alerts, 0) == ESP_OK) {
            // Handle critical alerts
            if (alerts & TWAI_ALERT_BUS_OFF) {
                Serial.println("[TWAI] BUS OFF - starting recovery");
                logStatus("bus off");
                twai_initiate_recovery();
            }
            if (alerts & TWAI_ALERT_BUS_RECOVERED) {
                // Recovery leaves the driver STOPPED: without twai_start() it
                // neither sends nor receives again until the next reboot.
                esp_err_t err = twai_start();
                Serial.printf("[TWAI] Bus recovered - driver restarted (%s)\n",
                              err == ESP_OK ? "ok" : esp_err_to_name(err));
            }
            
            if (alerts & TWAI_ALERT_TX_FAILED) {
                // Single-shot frame that lost arbitration or hit a bus error.
                // Not retried here: speed and mode commands are checked
                // against the unit and re-sent by FanSpeedArbiter / ModeCommand.
                tx_failed_since_log++;
                if (millis() - last_tx_failed_log >= 1000) {
                    Serial.printf("[TWAI] %lu frame(s) not transmitted (lost arbitration or bus error)\n",
                                  (unsigned long)tx_failed_since_log);
                    tx_failed_since_log = 0;
                    last_tx_failed_log = millis();
                }
            }
            if (alerts & TWAI_ALERT_RX_QUEUE_FULL) {
                Serial.println("[TWAI] RX QUEUE FULL — frames dropped!");
            }
            if (alerts & TWAI_ALERT_RX_FIFO_OVERRUN) {
                Serial.println("[TWAI] RX FIFO OVERRUN — hardware overflow!");
            }
        }
        
        // Safety net, once a second: a driver that is not running cannot
        // receive either, so it is restarted here even if the alert was missed.
        if (millis() - last_health_check >= 1000) {
            last_health_check = millis();
            ensureRunning();
        }

        return false;
    }
    
    // Send a CAN frame (convert CAN_FRAME to TWAI message)
    bool sendFrame(CAN_FRAME &frame) {
        if (!initialized) return false;
        
        // Zero-initialize: twai_message_t carries flag bits beyond extd/rtr
        // (ss = single-shot, self = self-reception, dlc_non_comp). Left
        // uninitialized they are stack garbage.
        twai_message_t tx_msg = {};
        tx_msg.identifier = frame.id;
        tx_msg.extd = frame.extended;
        tx_msg.rtr = frame.rtr;
        tx_msg.data_length_code = frame.length;
        memcpy(tx_msg.data, frame.data.byte, frame.length);

        // Single shot, set explicitly: the controller sends the frame once and
        // drops it if that fails. v1.5.3 cleared this flag (automatic
        // retransmission) and the bridge could then no longer send at all: a
        // frame that cannot get through (e.g. our RTR colliding with the same
        // RTR from a ComfoSense C) was retried forever, which blocked the TX
        // queue and drove the controller to bus-off. A dropped frame is
        // handled above this layer: commands are checked against the unit and
        // re-sent, polls are repeated.
        tx_msg.ss = 1;
        
        // Try to send with 5ms timeout
        esp_err_t err = twai_transmit(&tx_msg, pdMS_TO_TICKS(5));
        if (err == ESP_OK) {
            return true;
        }

        // Refused by the driver: not running (bus-off / stopped) or queue full
        if (millis() - last_tx_refused_log >= 2000) {
            last_tx_refused_log = millis();
            Serial.printf("[TWAI] Frame 0x%08X refused by the driver: %s\n",
                          (unsigned int)frame.id, esp_err_to_name(err));
            logStatus("tx refused");
        }
        if (err == ESP_ERR_TIMEOUT) {
            // Queue full although frames are single-shot: drop what is stuck
            twai_clear_transmit_queue();
        }
        ensureRunning();
        
        return false;
    }

private:
    unsigned long last_health_check = 0;
    unsigned long last_tx_refused_log = 0;
    unsigned long last_tx_failed_log = 0;
    uint32_t tx_failed_since_log = 0;

    static const char* stateName(twai_state_t state) {
        switch (state) {
            case TWAI_STATE_STOPPED:    return "STOPPED";
            case TWAI_STATE_RUNNING:    return "RUNNING";
            case TWAI_STATE_BUS_OFF:    return "BUS_OFF";
            case TWAI_STATE_RECOVERING: return "RECOVERING";
            default:                    return "?";
        }
    }

    void logStatus(const char* why) {
        if (!initialized) return;
        twai_status_info_t st;
        if (twai_get_status_info(&st) != ESP_OK) return;
        Serial.printf("[TWAI] status (%s): state=%s tx_err=%lu rx_err=%lu queued=%lu tx_failed=%lu arb_lost=%lu bus_errors=%lu\n",
                      why, stateName(st.state),
                      (unsigned long)st.tx_error_counter, (unsigned long)st.rx_error_counter,
                      (unsigned long)st.msgs_to_tx, (unsigned long)st.tx_failed_count,
                      (unsigned long)st.arb_lost_count, (unsigned long)st.bus_error_count);
    }

    // Bring the driver back to RUNNING. Bus-off needs a recovery first; the
    // recovery ends in STOPPED, which needs twai_start().
    void ensureRunning() {
        if (!initialized) return;
        twai_status_info_t st;
        if (twai_get_status_info(&st) != ESP_OK) return;

        if (st.state == TWAI_STATE_BUS_OFF) {
            Serial.println("[TWAI] Driver is bus-off - starting recovery");
            twai_initiate_recovery();
        } else if (st.state == TWAI_STATE_STOPPED) {
            esp_err_t err = twai_start();
            Serial.printf("[TWAI] Driver was stopped - restarted (%s)\n",
                          err == ESP_OK ? "ok" : esp_err_to_name(err));
        }
    }
};

// Global instance to replace CAN0
extern TWAIWrapper CAN0;

#endif // TWAI_WRAPPER_H