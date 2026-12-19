#include "message.h"
#include "twai_wrapper.h"
#include "CanAddress.h"
#include "commands.h"

#include "../serial_logger.h"
#define Serial LogSerial 

#define min(a,b) ((a) < (b) ? (a): (b))
#define DEBUG true
void printFrame(CAN_FRAME *message)
{/*
    Serial.print(message->id, HEX);
    Serial.print(" ");
    for (byte i = 0; i < message->length; i++) {
        if(message->data.byte[i] < 16) Serial.print("0");
        Serial.print(message->data.byte[i], HEX);
        Serial.print(" ");
    }
    Serial.println();*/
}
CAN_FRAME message;
#ifdef DEBUG
uint8_t hextob(char ch)
{
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
    if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
    return 0;
}
#endif
namespace comfoair {
  void ComfoMessage::test(const char * test, const char * name, const char * expectedValue) {
    #ifdef DEBUG
    Serial.print("Testing: ");
    Serial.print(test);
    Serial.print(" - ");
    Serial.print(name);
    Serial.print(" - ");
    Serial.println(expectedValue);

    message.id = 0;    
    for (uint8_t i=0; i< 8; i++) { 
      message.id <<=4; 
      message.id += hextob(test[i]); 
    } 
    message.length = hextob(test[8]); 
    for (uint8_t i=0; i<message.length; i++) { 
      message.data.uint8[i] = (hextob(test[i*2+9]) << 4) + hextob(test[i*2+10]); 
    } 
    DecodedMessage decodeddd;  
    this->decode(&message, &decodeddd); 
    if (strcmp(decodeddd.name, name) != 0) {
      Serial.print("[ERR] Received Name: ");
      Serial.println(decodeddd.name);
    }
    if (strcmp(expectedValue, decodeddd.val) != 0) {
      Serial.print("[ERR] Received Value: ");
      Serial.println(decodeddd.val);
    }
    #endif
  }
  ComfoMessage::ComfoMessage() {
    this->sequence = 0;
    message.extended = true;
    message.rtr = 0;
    #ifdef DEBUG 
    this->test("00040041107", "away_indicator", "true");
    this->test("00040041101", "away_indicator", "false");
    this->test("00104041102", "fan_speed", "2");
    this->test("00104041100", "fan_speed", "0");
    this->test("001D4041113", "exhaust_fan_duty", "19");
    this->test("001D4041126", "exhaust_fan_duty", "38");
    this->test("001D8041110", "supply_fan_duty", "16");
    this->test("001DC0412C400", "exhaust_fan_flow", "196");
    this->test("001DC04128200", "exhaust_fan_flow", "130");
    this->test("001E00412C800", "supply_fan_flow", "200");
    this->test("001E00412C900", "supply_fan_flow", "201");
    this->test("001E40412ED07", "exhaust_fan_speed", "2029");
    this->test("001E804127F07", "supply_fan_speed", "1919");
    this->test("0020004123200", "power_consumption_current", "50");
    this->test("0020004123200", "power_consumption_current", "50");
    this->test("0035404126E03", "ah_actual", "8.78");
    this->test("0035404126F03", "ah_actual", "8.79");
    this->test("0035804125401", "ah_ytd", "340");
    this->test("0035804125301", "ah_ytd", "339");
    this->test("0035C04124415", "ah_total", "5444");
    this->test("003500412DB00", "target_temp", "21.9");
    this->test("004480412D100", "extract_air_temp", "20.9");
    this->test("0044C04123700", "exhaust_air_temp", "5.5");
    this->test("0045004120900", "outdoor_air_temp", "0.9");
    this->test("004500412FFFF", "outdoor_air_temp", "-0.1");
    this->test("004500412FFA1", "outdoor_air_temp", "-9.5");
    this->test("004500412FEB3", "outdoor_air_temp", "-33.3");
    this->test("004580412C700", "post_heater_temp_before", "19.9");
    this->test("0048804112D", "extract_air_humidity", "45");
    this->test("00488041129", "extract_air_humidity", "41");
    this->test("0048C04115F", "exhaust_air_humidity", "95");
    this->test("0048C04115E", "exhaust_air_humidity", "94");
    this->test("00490041146", "outdoor_air_humidity", "70");
    this->test("00490041143", "outdoor_air_humidity", "67");
    this->test("00490041145", "outdoor_air_humidity", "69");
    this->test("0049804111B", "supply_air_humidity", "27");
    this->test("003740412C700", "post_heater_temp_after", "19.9");
    #endif
  }

  bool ComfoMessage::sendCommand(char const * command) {
    // FIXED: Use stack-allocated vector (no heap allocation/leak)
    #define CMDIF(name) if (strcmp(command, #name) == 0) { \
                          std::vector<uint8_t> cmd( CMD_ ## name ); \
                          return this->send(cmd.size(), cmd.data()); \
                        } else
    CMDIF(ventilation_level_0)
    CMDIF(ventilation_level_1)
    CMDIF(ventilation_level_2)
    CMDIF(ventilation_level_3)
    CMDIF(boost_10_min)
    CMDIF(boost_20_min)
    CMDIF(boost_30_min)
    CMDIF(boost_60_min)
    CMDIF(boost_end)
    // "auto" must cancel BOTH timers: manual mode (subunit 08 01, set by
    // "manual" -> "unlimited_manual") and the speed set by hand (subunit 01 01,
    // set by ventilation_level_X -> "limited_manual"). Cancelling an inactive
    // timer is a harmless no-op. See issue #13.
    // Order as in aiocomfoconnect set_mode("auto"): manual mode first, then the
    // speed. Leaving manual mode can leave a temporary speed running, which
    // only the second cancel removes.
    // ComfoAir::sendModeCommand() does not use this path: it sends the two
    // frames 300 ms apart and checks the result (ModeCommand).
    if (strcmp(command, "auto") == 0) {
      bool ok1 = this->cancelManualMode();
      bool ok2 = this->cancelSpeedOverride();
      return ok1 && ok2;
    } else
    CMDIF(manual)
    CMDIF(bypass_activate_1h)
    CMDIF(bypass_deactivate_1h)
    CMDIF(bypass_auto)
    CMDIF(ventilation_supply_only)
    CMDIF(ventilation_supply_only_reset)
    CMDIF(ventilation_extract_only)
    CMDIF(ventilation_extract_only_reset)
    CMDIF(temp_profile_normal)
    CMDIF(temp_profile_cool)
    CMDIF(temp_profile_warm)
    return false;
  }

  bool ComfoMessage::cancelManualMode() {
    std::vector<uint8_t> cmd CMD_auto;              // 85 15 08 01
    return this->send(cmd.size(), cmd.data());
  }

  bool ComfoMessage::cancelSpeedOverride() {
    std::vector<uint8_t> cmd CMD_auto_speed_reset;  // 85 15 01 01
    return this->send(cmd.size(), cmd.data());
  }

  bool ComfoMessage::decode(CAN_FRAME *frame, DecodedMessage *message) {
    // Clear the message structure to prevent garbage data
    memset(message, 0, sizeof(DecodedMessage));
    
    // ====================================================================
    // SPECIAL CASE: Time response (CAN ID 0x10040001)
    // ====================================================================
    // Tested and confirmed: 2025-10-26
    // Time response comes on a special CAN ID, not via PDOID
    // Format: 4 bytes, little-endian, seconds since 2000-01-01
    // ====================================================================
    if (frame->id == 0x10040001) {
      if (frame->length >= 4) {
        uint8_t *vals = &frame->data.uint8[0];
        uint32_t device_seconds = vals[0] | (vals[1] << 8) | (vals[2] << 16) | (vals[3] << 24);
        
        snprintf(message->val, 15, "%u", device_seconds);
        strncpy(message->name, "device_time", 39);
        message->name[39] = '\0';
        
        Serial.printf("ComfoMessage: Time response decoded: %u seconds\n", device_seconds);
        return true;
      }
    }
    // ====================================================================
    
    uint16_t PDOID = (frame->id & 0x01fff000) >> 14;

    // ====================================================================
    // Ignore frames that carry no data.
    // ====================================================================
    // A remote-request (RTR) frame uses the SAME CAN ID as the unit's data
    // frame for that PDO, but has no payload - the TWAI driver zero-fills it.
    // Decoding it would report a phantom value of 0 (e.g. fan_speed = 0 while
    // the unit is really at 1). Other ComfoNet devices on the bus, such as a
    // ComfoSense C, send these requests. Checking length alone is not enough:
    // an RTR frame may carry a non-zero DLC.
    // ====================================================================
    if (frame->rtr || frame->length == 0) {
      if (PDOID == 65) {
        static unsigned long last_ignored_log = 0;
        unsigned long now_ms = millis();
        if (last_ignored_log == 0 || now_ms - last_ignored_log >= 10000) {
          last_ignored_log = now_ms;
          Serial.printf("ComfoMessage: Ignored non-data frame for PDO 65 (id=0x%08X rtr=%d len=%d)\n",
                        (unsigned int)frame->id, frame->rtr, frame->length);
        }
      }
      return false;
    }

    uint8_t *vals = &frame->data.uint8[0];
    #define uint16 (vals[0] + (vals[1]<<8))
    #define int16 (vals[1] < 0x80 ? (vals[0] + (vals[1] << 8)) : - ((vals[0] ^ 0xFF) + ((vals[1] ^ 0xFF) << 8) + 1))
    #define uint32 (uint16 + ((vals[2] + (vals[3]<<8))<<16))
    #define LAZYSWITCH(id, key, format, transformation) case id: \
                                                  snprintf(message->val, 15, format, transformation); \
                                                  strncpy(message->name, key, 39); \
                                                  message->name[39] = '\0'; \
                                                  return true;

// For documentation on PDOID's see: https://github.com/michaelarnauts/comfoconnect/blob/master/PROTOCOL-PDO.md
    switch (PDOID) {
     LAZYSWITCH(1, "device_time", "%u", uint32)  // Device time in seconds since 2000-01-01
      LAZYSWITCH(16, "away_indicator", "%s", vals[0] == 0x07 ? "true" : "false")
      //LAZYSWITCH(49, "operating_mode", "%s", vals[0] == 1 ? "limited_manual": (vals[0] == 0xff ? "auto": "unlimited_manual"))  // 01 = limited_manual, FF = auto, 05 = unlimited_manual
      // PDOID 49: Operating Mode
      // Filter out empty RTR ACK frames (length=0)
      case 49: {
        if (frame->length < 1) {
          return false;  // Ignore empty RTR ACK
        }
        // The active PRESET timer (aiocomfoconnect PROTOCOL-PDO.md), not the
        // mode: 255 auto (schedule), 1 limited_manual (speed set by hand, in
        // auto AND in manual mode), 5 unlimited_manual, 6 boost timer,
        // 11 away timer. Auto / manual mode is PDO 56 below.
        const char* mode_str = ModeCommand::modeName(vals[0]);
        if (mode_str) {
          snprintf(message->val, sizeof(message->val), "%s", mode_str);
        } else {
          snprintf(message->val, sizeof(message->val), "mode_%d", vals[0]);
        }
        strncpy(message->name, "operating_mode", 39);
        message->name[39] = '\0';
        return true;
      }
      // PDOID 56: manual mode timer = the unit's auto / manual mode
      // (aiocomfoconnect PROTOCOL-PDO.md: 255 auto, 1 manual).
      case 56: {
        const char* mode_str = ModeCommand::manualFlagName(vals[0]);
        if (mode_str) {
          snprintf(message->val, sizeof(message->val), "%s", mode_str);
        } else {
          snprintf(message->val, sizeof(message->val), "mode_%d", vals[0]);
        }
        strncpy(message->name, "ventilation_mode", 39);
        message->name[39] = '\0';
        return true;
      }
      LAZYSWITCH(65, "fan_speed", "%d", vals[0])
      //LAZYSWITCH(66, "bypass_activation_mode", "%s", vals[0] == 0 ? "auto": (vals[0] == 1 ? "activated": "deactivated")) // 0 auto, 1 activated, 2 deactivated
      // PDOID 66: Bypass Activation Mode
      // Filter out empty RTR ACK frames (length=0)
      case 66: {
        if (frame->length < 1) {
          return false;  // Ignore empty RTR ACK
        }
        const char* mode_str;
        if (vals[0] == 0) {
          mode_str = "auto";
        } else if (vals[0] == 1) {
          mode_str = "activated";
        } else {
          mode_str = "deactivated";
        }
        snprintf(message->val, 15, "%s", mode_str);
        strncpy(message->name, "bypass_activation_mode", 39);
        message->name[39] = '\0';
        return true;
      }
      LAZYSWITCH(67, "temp_profile", "%s", vals[0] == 0 ? "auto": (vals[0] == 1 ? "cold": "warm")) // 0 auto, 1 cold, 2 warm
      LAZYSWITCH(81, "next_fan_change", "%d", uint32)
      LAZYSWITCH(82, "next_bypass_change", "%d", uint32)

      // Fans
      LAZYSWITCH(117, "exhaust_fan_duty", "%d", vals[0]) // %
      LAZYSWITCH(118, "supply_fan_duty", "%d", vals[0]) // %
      LAZYSWITCH(119, "exhaust_fan_flow", "%d", uint16) // m3/h
      LAZYSWITCH(120, "supply_fan_flow", "%d", uint16) // m3/h
      LAZYSWITCH(121, "exhaust_fan_speed", "%d", uint16) // rpm
      LAZYSWITCH(122, "supply_fan_speed", "%d", uint16) // rpm

      // Power
      LAZYSWITCH(128, "power_consumption_current", "%d", uint16) 
      LAZYSWITCH(129, "power_consumption_ytd", "%d", uint16)  // kWh
      LAZYSWITCH(130, "power_consumption_since_start", "%d", uint16)  // kWh

   
     // PDOID 192: Filter Days Remaining
      // Filter out empty RTR ACK frames (length=0)
      case 192: {
        if (frame->length < 2) {
          return false;  // Ignore empty RTR ACK
        }
        uint16_t raw_value = vals[0] + (vals[1] << 8);
        snprintf(message->val, 15, "%d", raw_value);
        strncpy(message->name, "remaining_days_filter_replacement", 39);
        message->name[39] = '\0';
        return true;
      }
      
      
      // Avoided heating section
      LAZYSWITCH(213, "ah_actual", "%.2f", uint16/ 100.0)  // watts
      LAZYSWITCH(214, "ah_ytd", "%d", uint16)  // kWh
      LAZYSWITCH(215, "ah_total", "%d", uint16)  // kWh
      // AVoided cooling section
      LAZYSWITCH(216, "ac_actual", "%.2f", uint16/ 100.0)  // watts
      LAZYSWITCH(217, "ac_ytd", "%d", uint16)  // wh
      LAZYSWITCH(218, "ac_total", "%d", uint16)  // wh   
      
      //LAZYSWITCH(227, "bypass_state", "%d", vals[0])  // %
      // PDOID 227: Bypass State (open percentage)
      // Filter out empty RTR ACK frames (length=0)
      case 227: {
        if (frame->length < 1) {
          return false;  // Ignore empty RTR ACK
        }
        snprintf(message->val, 15, "%d", vals[0]);
        strncpy(message->name, "bypass_state", 39);
        message->name[39] = '\0';
        return true;
      }
      
      // temps
      LAZYSWITCH(209, "rmot", "%.1f", int16/ 10.0)  // C
      //LAZYSWITCH(212, "target_temp", "%.1f", uint16/ 10.0)  // C

      
      // PDOID 212: Target Temperature
      // Filter out empty RTR ACK frames (length=0)
      case 212: {
        if (frame->length < 2) {
          return false;  // Ignore empty RTR ACK
        }
        uint16_t raw_value = vals[0] + (vals[1] << 8);
        float temp_c = raw_value / 10.0f;
        snprintf(message->val, 15, "%.1f", temp_c);
        strncpy(message->name, "target_temp", 39);
        message->name[39] = '\0';
        return true;
      }
      


      LAZYSWITCH(220, "pre_heater_temp_before", "%.1f", int16/10.0) // C
      LAZYSWITCH(221, "post_heater_temp_after", "%.1f", int16/10.0)  // C
      LAZYSWITCH(274, "extract_air_temp", "%.1f", int16 /10.0)  // C
      LAZYSWITCH(275, "exhaust_air_temp", "%.1f", int16 /10.0)  // C
      LAZYSWITCH(276, "outdoor_air_temp", "%.1f", int16 /10.0)  // C
      LAZYSWITCH(277, "pre_heater_temp_after", "%.1f", int16 /10.0)  // C
      LAZYSWITCH(278, "post_heater_temp_before", "%.1f", int16 /10.0)  // C
      // Humidity
      LAZYSWITCH(290, "extract_air_humidity", "%d", vals[0])  // %
      LAZYSWITCH(291, "exhaust_air_humidity", "%d", vals[0])  // %   
      LAZYSWITCH(292, "outdoor_air_humidity", "%d", vals[0])  // %   
      LAZYSWITCH(293, "pre_heater_humidity_after", "%d", vals[0]) // %
      LAZYSWITCH(294, "supply_air_humidity", "%d", vals[0])  // %   
      
      // ==============================================================================
      // ERROR/ALARM MESSAGES
      // Based on: https://github.com/michaelarnauts/aiocomfoconnect PROTOCOL-RMI.md
      // ==============================================================================
      
      // Status indicators (may show problems)
      LAZYSWITCH(37, "current_rmot", "%d", vals[0])  // Current RMOT (may indicate errors)
      
      // CRITICAL ERRORS
      LAZYSWITCH(321, "error_overheating", "%s", vals[0] ? "ACTIVE" : "clear")  
      // DANGER! OVERHEATING! Two or more sensors detecting incorrect temperature. Ventilation stopped.
      
      // TEMPERATURE SENSOR ERRORS
      LAZYSWITCH(322, "error_temp_sensor_p_oda", "%s", vals[0] ? "ACTIVE" : "clear")  
      // Pre-conditioned outdoor air temperature sensor detecting incorrect temperature
      
      // PRE-HEATER ERRORS
      LAZYSWITCH(323, "error_preheat_location", "%s", vals[0] ? "ACTIVE" : "clear")  
      // Pre-heater present but not in correct position (right/left)
      
      // PRESSURE ERRORS
      LAZYSWITCH(324, "error_ext_pressure_eha", "%s", vals[0] ? "ACTIVE" : "clear")  
      // Exhaust air pressure too high. Check outlets, ducts, filters for pollution/obstructions. Check valve settings.
      
      LAZYSWITCH(325, "error_ext_pressure_sup", "%s", vals[0] ? "ACTIVE" : "clear")  
      // Supply air pressure too high. Check outlets, ducts, filters for pollution/obstructions. Check valve settings.
      
      // TEMPERATURE CONTROL ERRORS
      LAZYSWITCH(326, "error_tempcontrol_p_oda", "%s", vals[0] ? "ACTIVE" : "clear")  
      // Failed to reach required temperature too often for outdoor air after pre-heater
      
      LAZYSWITCH(327, "error_tempcontrol_sup", "%s", vals[0] ? "ACTIVE" : "clear")  
      // Failed to reach required temperature too often for supply air. Modulating bypass may have malfunction.
      
      // MAINTENANCE ALARMS
      LAZYSWITCH(328, "alarm_filter", "%s", vals[0] ? "REPLACE" : "ok")  
      // Filter replacement alarm
      
      // GENERAL WARNINGS
      LAZYSWITCH(329, "warning_system", "%s", vals[0] ? "WARNING" : "ok")  
      // General system warning
      
      // ==============================================================================
      
      default: 
        return false;
    }
  }
  
  bool ComfoMessage::send(std::vector<uint8_t> *buf) {
    return this->send(buf->size(), buf->data());
  }

  bool ComfoMessage::send(uint8_t length, uint8_t *buf) {
    this->sequence++;
    this->sequence = this->sequence & 0x3;
    message.extended = true;
    message.rtr = false;  // âœ… Safety: Ensure RTR is always cleared for regular commands
    bool ok = true;  // false if any fragment could not be queued for transmission
    if (length > 8) {
      CanAddress addr = CanAddress(0x11, 0x1, 0, 1, 0, 1, this->sequence);
      uint8_t dataGrams = length / 7;
      if (dataGrams * 7 == length)  {
        dataGrams--;
      }

      for (uint8_t i = 0; i < dataGrams; i++) {
        memset(message.data.byte, 0, 8);
        message.data.uint8[0] = i;
        message.length = min((i*7)+7, length) - i*7 + 1;
        message.id = addr.canID();
        memcpy(& message.data.uint8[1], &buf[i * 7], message.length - 1);
        ok = CAN0.sendFrame(message) && ok;
        printFrame(&message);
      }


      // Send last packet
      memset(message.data.uint8, 0, 8);
      message.data.uint8[0] = dataGrams | 0x80;
      message.length = length - dataGrams * 7 + 1;
      memcpy(& message.data.uint8[1], &buf[dataGrams * 7], length - dataGrams * 7);
      ok = CAN0.sendFrame(message) && ok;
      printFrame(&message);

    } else {
      CanAddress addr = CanAddress(0x11, 0x1, 0, 0, 0, 1, this->sequence);
      message.id = addr.canID();
      message.length = length;
      memcpy(message.data.uint8, buf, length);
      ok = CAN0.sendFrame(message) && ok;
      printFrame(&message);

    }
    if (!ok) {
      Serial.println("ComfoMessage: CAN TX failed - command frame(s) not queued");
    }
    return ok;
  }

  // Time synchronization methods
  bool ComfoMessage::requestTime() {
    Serial.println("ComfoMessage: Sending time request (RTR to 0x10080028)");
    
    // ====================================================================
    // FIX: Use LOCAL message variable to avoid polluting global state
    // ====================================================================
    // The global 'message' variable is used by send() for regular commands
    // Using it for RTR would leave message.rtr = true, breaking all
    // subsequent commands. Use a local variable instead.
    // ====================================================================
    CAN_FRAME rtr_message;
    rtr_message.id = 0x10080028;
    rtr_message.extended = true;
    rtr_message.rtr = true;  // Remote Transmission Request (no data)
    rtr_message.length = 0;
    memset(rtr_message.data.byte, 0, 8);  // Ensure clean data buffer
    
    // ====================================================================
    // Send RTR frame ONCE (no loop, no delays)
    // ====================================================================
    // Previous code sent 3x with 100ms delays = 300ms blocking
    // One RTR is sufficient, MVHR will respond if it's ready
    // ====================================================================
    bool success = CAN0.sendFrame(rtr_message);
    
    if (success) {
      Serial.println("ComfoMessage:  Time request sent (1 RTR, non-blocking)");
      Serial.println("ComfoMessage:    Response expected on 0x10040001 within 5s");
    } else {
      Serial.println("ComfoMessage:Time request failed (no CAN ACK)");
    }
    
    // Global 'message' variable is untouched - regular commands will work!
    
    return success;
  }

  // ============================================================================
  // âœ… NEW: Request Filter Days Remaining (PDOID 192)
  // ============================================================================
  bool ComfoMessage::requestFilterDays() {
    Serial.println("ComfoMessage: Requesting filter days (RTR for PDOID 192)");
    
    // PDOID 192 = remaining_days_filter_replacement
    // Calculate CAN ID from PDOID: (PDOID << 14) | other_bits
    // For PDOID 192: (192 << 14) = 0x00300000
    // Full CAN ID: 0x00300041 (observed from protocol docs)
    
    CAN_FRAME rtr_message;
    rtr_message.id = 0x00300041;  // PDOID 192 in extended format
    rtr_message.extended = true;
    rtr_message.rtr = true;  // Remote Transmission Request (no data)
    rtr_message.length = 0;
    memset(rtr_message.data.byte, 0, 8);
    
    bool success = CAN0.sendFrame(rtr_message);
    
    if (success) {
      Serial.println("ComfoMessage: Filter days request sent (RTR to 0x00300041)");
      Serial.println("ComfoMessage:    Response expected within 5s");
    } else {
      Serial.println("ComfoMessage: Filter days request failed (no CAN ACK)");
    }
    
    return success;
  }

  // ============================================================================
  // ✅ NEW: Request Target Temperature (PDOID 212)
  // ============================================================================
  bool ComfoMessage::requestTargetTemp() {
    Serial.println("ComfoMessage: Requesting target temp (RTR for PDOID 212)");
    
    // PDOID 212 = target_temp
    // Calculate CAN ID from PDOID: (PDOID << 14) | 0x41
    // For PDOID 212: (212 << 14) = 0x00350000
    // Full CAN ID: 0x00350041
    
    CAN_FRAME rtr_message;
    rtr_message.id = 0x00350041;  // PDOID 212 in extended format
    rtr_message.extended = true;
    rtr_message.rtr = true;  // Remote Transmission Request (no data)
    rtr_message.length = 0;
    memset(rtr_message.data.byte, 0, 8);
    
    bool success = CAN0.sendFrame(rtr_message);
    
    if (success) {
      Serial.println("ComfoMessage: Target temp request sent (RTR to 0x00350041)");
      Serial.println("ComfoMessage:    Response expected within 5s");
    } else {
      Serial.println("ComfoMessage: Target temp request failed (no CAN ACK)");
    }
    
    return success;
  }

  // ============================================================================
  // ✅ NEW: Request Bypass Status (PDOID 66)
  // ============================================================================
  bool ComfoMessage::requestBypassStatus() {
    Serial.println("ComfoMessage: Requesting bypass status (RTR for PDOID 66)");
    
    // PDOID 66 = bypass_activation_mode
    // Calculate CAN ID from PDOID: (PDOID << 14) | 0x41
    // For PDOID 66: (66 << 14) = 0x00108000
    // Full CAN ID: 0x00108041
    
    CAN_FRAME rtr_message;
    rtr_message.id = 0x00108041;  // PDOID 66 in extended format
    rtr_message.extended = true;
    rtr_message.rtr = true;  // Remote Transmission Request (no data)
    rtr_message.length = 0;
    memset(rtr_message.data.byte, 0, 8);
    
    bool success = CAN0.sendFrame(rtr_message);
    
    if (success) {
      Serial.println("ComfoMessage: Bypass status request sent (RTR to 0x00108041)");
      Serial.println("ComfoMessage:    Response expected within 5s");
    } else {
      Serial.println("ComfoMessage: Bypass status request failed (no CAN ACK)");
    }
    
    return success;
  }

  // ============================================================================
  // ✅ NEW: Request Operating Mode (PDOID 49)
  // ============================================================================
  bool ComfoMessage::requestOperatingMode() {
    Serial.println("ComfoMessage: Requesting operating mode (RTR for PDOID 49)");
    
    // PDOID 49 = operating_mode
    // Calculate CAN ID from PDOID: (PDOID << 14) | 0x41
    // For PDOID 49: (49 << 14) = 0x000C4000
    // Full CAN ID: 0x000C4041
    
    CAN_FRAME rtr_message;
    rtr_message.id = 0x000C4041;  // PDOID 49 in extended format
    rtr_message.extended = true;
    rtr_message.rtr = true;  // Remote Transmission Request (no data)
    rtr_message.length = 0;
    memset(rtr_message.data.byte, 0, 8);
    
    bool success = CAN0.sendFrame(rtr_message);
    
    if (success) {
      Serial.println("ComfoMessage: Operating mode request sent (RTR to 0x000C4041)");
      Serial.println("ComfoMessage:    Response expected within 5s");
    } else {
      Serial.println("ComfoMessage: Operating mode request failed (no CAN ACK)");
    }

    return success;
  }

  // ============================================================================
  // Request Manual Mode (PDOID 56): the unit's auto / manual mode
  // ============================================================================
  bool ComfoMessage::requestManualMode() {
    CAN_FRAME rtr_message;
    rtr_message.id = 0x000E0041;  // (56 << 14) | 0x41
    rtr_message.extended = true;
    rtr_message.rtr = true;
    rtr_message.length = 0;
    memset(rtr_message.data.byte, 0, 8);

    bool success = CAN0.sendFrame(rtr_message);
    if (success) {
      Serial.println("ComfoMessage: Ventilation mode request sent (RTR to 0x000E0041)");
    } else {
      Serial.println("ComfoMessage: Ventilation mode request failed (RTR to 0x000E0041 not queued)");
    }
    return success;
  }

  // ============================================================================
  // Request Temp Profile (PDOID 67)
  // ============================================================================
  bool ComfoMessage::requestTempProfile() {
    Serial.println("ComfoMessage: Requesting temp profile (RTR for PDOID 67)");

    // PDOID 67 = temp_profile
    // CAN ID: (67 << 14) | 0x41 = 0x0010C041

    CAN_FRAME rtr_message;
    rtr_message.id = 0x0010C041;
    rtr_message.extended = true;
    rtr_message.rtr = true;
    rtr_message.length = 0;
    memset(rtr_message.data.byte, 0, 8);

    bool success = CAN0.sendFrame(rtr_message);

    if (success) {
      Serial.println("ComfoMessage: Temp profile request sent (RTR to 0x0010C041)");
    } else {
      Serial.println("ComfoMessage: Temp profile request failed (no CAN ACK)");
    }

    return success;
  }


  // ============================================================================
  // Request Fan Speed (PDOID 65)
  // ============================================================================
  // The unit only broadcasts PDO 65 when the speed changes, so this is how we
  // confirm a speed command and recover from a missed change frame.
  bool ComfoMessage::requestFanSpeed() {
    // PDOID 65 = fan_speed
    // CAN ID: (65 << 14) | 0x41 = 0x00104041

    CAN_FRAME rtr_message;
    rtr_message.id = 0x00104041;
    rtr_message.extended = true;
    rtr_message.rtr = true;
    rtr_message.length = 0;
    memset(rtr_message.data.byte, 0, 8);

    bool success = CAN0.sendFrame(rtr_message);

    if (!success) {
      Serial.println("ComfoMessage: Fan speed request failed (RTR to 0x00104041 not queued)");
    }

    return success;
  }

  // ============================================================================
  // Request Bypass State (PDOID 227): how far the bypass is open (%)
  // ============================================================================
  bool ComfoMessage::requestBypassState() {
    CAN_FRAME rtr_message;
    rtr_message.id = 0x0038C041;  // (227 << 14) | 0x41
    rtr_message.extended = true;
    rtr_message.rtr = true;
    rtr_message.length = 0;
    memset(rtr_message.data.byte, 0, 8);

    bool success = CAN0.sendFrame(rtr_message);
    if (success) {
      Serial.println("ComfoMessage: Bypass state request sent (RTR to 0x0038C041)");
    } else {
      Serial.println("ComfoMessage: Bypass state request failed (RTR to 0x0038C041 not queued)");
    }
    return success;
  }


  // ============================================================================
  // Request the yearly energy counters for the performance screen. Both are
  // only sent by the unit on change (a few times an hour at most).
  // ============================================================================
  static bool requestPdo(uint32_t id, const char* what) {
    CAN_FRAME rtr_message;
    rtr_message.id = id;
    rtr_message.extended = true;
    rtr_message.rtr = true;
    rtr_message.length = 0;
    memset(rtr_message.data.byte, 0, 8);

    bool success = CAN0.sendFrame(rtr_message);
    Serial.printf("ComfoMessage: %s request %s (RTR to 0x%08X)\n", what,
                  success ? "sent" : "failed, not queued", (unsigned int)id);
    return success;
  }

  bool ComfoMessage::requestPowerConsumptionYtd() {
    return requestPdo(0x00204041, "Power consumption YTD");  // (129 << 14) | 0x41
  }

  bool ComfoMessage::requestAvoidedHeatingYtd() {
    return requestPdo(0x00358041, "Avoided heating YTD");    // (214 << 14) | 0x41
  }


  bool ComfoMessage::setTime(uint32_t secondsSince2000) {
    Serial.printf("ComfoMessage: Setting device time to %u seconds since 2000-01-01\n", secondsSince2000);
    
    // ====================================================================
    // CONFIRMED WORKING: CAN ID 0x10040001
    // ====================================================================
    // Tested on 2025-10-26: Both 0x10040001 and 0x10040028 work
    // Using 0x10040001 (the same ID where time is read from)
    // 
    // Format: 4 bytes, little-endian, seconds since 2000-01-01
    // NOTE: MVHR expects UTC time, not local time with timezone!
    // ====================================================================
    
    message.id = 0x10040001;  // CONFIRMED WORKING
    message.extended = true;
    message.rtr = false;  // Not RTR - we're sending data
    message.length = 4;
    
    // Pack time as little-endian 4 bytes
    message.data.uint8[0] = (secondsSince2000) & 0xFF;
    message.data.uint8[1] = (secondsSince2000 >> 8) & 0xFF;
    message.data.uint8[2] = (secondsSince2000 >> 16) & 0xFF;
    message.data.uint8[3] = (secondsSince2000 >> 24) & 0xFF;
    
    bool success = CAN0.sendFrame(message);
    
    if (success) {
      Serial.printf("ComfoMessage:  Time set command sent to 0x10040001: [%02X %02X %02X %02X]\n",
                   message.data.uint8[0], message.data.uint8[1], 
                   message.data.uint8[2], message.data.uint8[3]);
    } else {
      Serial.println("ComfoMessage: Failed to send time set command");
    }
    
    return success;
  }

  bool ComfoMessage::setTimeFromDateTime(uint16_t year, uint8_t month, uint8_t day,
                                         uint8_t hour, uint8_t minute, uint8_t second) {
    uint32_t seconds = dateTimeToSeconds(year, month, day, hour, minute, second);
    return setTime(seconds);
  }

  uint32_t ComfoMessage::dateTimeToSeconds(uint16_t year, uint8_t month, uint8_t day,
                                           uint8_t hour, uint8_t minute, uint8_t second) {
    // Calculate days since 2000-01-01
    uint32_t days = 0;
    
    // Add days for complete years
    for (uint16_t y = 2000; y < year; y++) {
      days += isLeapYear(y) ? 366 : 365;
    }
    
    // Add days for complete months in current year
    const uint8_t daysInMonth[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    for (uint8_t m = 1; m < month; m++) {
      days += daysInMonth[m - 1];
      if (m == 2 && isLeapYear(year)) {
        days++; // Add leap day
      }
    }
    
    // Add remaining days
    days += day - 1;  // day is 1-indexed
    
    // Convert to seconds
    uint32_t totalSeconds = days * 86400UL + hour * 3600UL + minute * 60UL + second;
    
    return totalSeconds;
  }

  bool ComfoMessage::isLeapYear(uint16_t year) {
    return (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
  }

}