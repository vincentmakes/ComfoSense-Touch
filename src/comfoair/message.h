#ifndef COMFOMESSAGE_H
#define COMFOMESSAGE_H

#include <inttypes.h>
#include <PubSubClient.h>
#include <map>
#include "twai_wrapper.h"  // Changed from esp32_can.h
#include "mode_command.h"
#include <vector>      
#include <cstdint> 

namespace comfoair {
  struct DecodedMessage {
    char name[40];
    char val[20];   // longest value: "unlimited_manual"
  };

  class ComfoMessage {
    public:
      ComfoMessage();
      void test(const char * test, const char * name, const char * expectedValue);
      bool send(uint8_t length, uint8_t * buf);
      bool send(std::vector<uint8_t> *buf);
      bool decode(CAN_FRAME *frame, DecodedMessage *message);
      bool sendCommand(char const * command);
      // The two halves of "auto" (see mode_command.h for the order and timing)
      bool cancelManualMode();       // 85 15 08 01
      bool cancelSpeedOverride();    // 85 15 01 01
      
      // Time synchronization methods
      bool requestTime();
      bool setTime(uint32_t secondsSince2000);
      bool setTimeFromDateTime(uint16_t year, uint8_t month, uint8_t day, 
                               uint8_t hour, uint8_t minute, uint8_t second);
      
      // Data request methods (RTR)
      bool requestFilterDays();        // PDOID 192 - Filter days remaining
      bool requestTargetTemp();        // PDOID 212 - Target temperature
      bool requestBypassStatus();      // PDOID 66  - Bypass activation mode
      bool requestOperatingMode();     // PDOID 49  - Operating mode (active preset timer)
      bool requestManualMode();        // PDOID 56  - Ventilation mode (auto / manual)
      bool requestTempProfile();       // PDOID 67  - Temperature profile
      bool requestFanSpeed();          // PDOID 65  - Fan speed (preset 0-3)
      bool requestBypassState();       // PDOID 227 - Bypass opening (%)
      bool requestPowerConsumptionYtd(); // PDOID 129 - Power consumption this year (kWh)
      bool requestAvoidedHeatingYtd();   // PDOID 214 - Avoided heating this year (kWh)

    private:
      uint8_t sequence;
      
      // Helper for date/time calculations
      uint32_t dateTimeToSeconds(uint16_t year, uint8_t month, uint8_t day,
                                 uint8_t hour, uint8_t minute, uint8_t second);
      bool isLeapYear(uint16_t year);
  };
}

#endif