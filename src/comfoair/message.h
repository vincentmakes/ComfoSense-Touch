#ifndef COMFOMESSAGE_H
#define COMFOMESSAGE_H

#include <inttypes.h>
#include <PubSubClient.h>
#include <map>
#include "twai_wrapper.h"  // Changed from esp32_can.h
#include "mode_command.h"
#include <vector>      
#include <cstdint> 

// Self-test of the CAN decoder: at start ComfoMessage() decodes its test vectors
// and logs each one. Off by default, -DCOMFO_DECODE_SELFTEST=1 switches it on.
#ifndef COMFO_DECODE_SELFTEST
#define COMFO_DECODE_SELFTEST 0
#endif

namespace comfoair {
  struct DecodedMessage {
    char name[40];
    char val[20];   // longest value: "unlimited_manual"
  };

  class ComfoMessage {
    public:
      ComfoMessage();
#if COMFO_DECODE_SELFTEST
      void test(const char * test, const char * name, const char * expectedValue);
#endif
      bool send(uint8_t length, uint8_t * buf);
      bool send(std::vector<uint8_t> *buf);
      bool decode(CAN_FRAME *frame, DecodedMessage *message);
      bool sendCommand(char const * command);
      // The two halves of "auto" (see mode_command.h for the order and timing)
      bool cancelManualMode();       // 85 15 08 01
      bool cancelSpeedOverride();    // 85 15 01 01
      
      // The unit's active errors (RMI request 80 03 01, unit_errors.h)
      bool requestActiveErrors();
      // Sequence number (0-3) in the CAN id of the last send(); the unit's
      // answer has the same one
      uint8_t lastSequence() const { return sequence; }
      // Messages sent since the start, each send() counts once (also one of
      // several frames: they share the sequence number)
      uint32_t sentCount() const { return sent_count; }

      // Time synchronization methods
      bool requestTime();
      bool setTime(uint32_t secondsSince2000);
      bool setTimeFromDateTime(uint16_t year, uint8_t month, uint8_t day, 
                               uint8_t hour, uint8_t minute, uint8_t second);
      
      // Data request methods (RTR)
      bool requestOperatingMode();     // PDOID 49  - Operating mode (active preset timer)
      bool requestManualMode();        // PDOID 56  - Ventilation mode (auto / manual)
      bool requestTempProfile();       // PDOID 67  - Temperature profile
      bool requestFanSpeed();          // PDOID 65  - Fan speed (preset 0-3)
      bool requestPdo(uint16_t pdo, const char* what);  // RTR for any standard PDO

    private:
      uint8_t sequence;
      uint32_t sent_count;
      
      // Helper for date/time calculations
      uint32_t dateTimeToSeconds(uint16_t year, uint8_t month, uint8_t day,
                                 uint8_t hour, uint8_t minute, uint8_t second);
      bool isLeapYear(uint16_t year);
  };
}

#endif