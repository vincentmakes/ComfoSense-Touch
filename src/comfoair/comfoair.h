#ifndef COMFOAIRClass_H
#define COMFOAIRClass_H
#include "message.h"

// Forward declarations
namespace comfoair {
  class SensorDataManager;
  class FilterDataManager;
  class ControlManager;
  class TimeManager;
  class ErrorDataManager;  // ← NEW
}

namespace comfoair {
  class ComfoAir {
    public:
      ComfoAir();
      void setup();
      void loop();
      void setSensorDataManager(SensorDataManager* manager);
      void setFilterDataManager(FilterDataManager* manager);
      void setControlManager(ControlManager* manager);
      void setTimeManager(TimeManager* manager);
      void setErrorDataManager(ErrorDataManager* manager);  // ← NEW
      
      // Send CAN command
      bool sendCommand(const char* command);
      
      // Time synchronization methods
      void requestDeviceTime();
      void setDeviceTime(uint32_t device_seconds);
      
      // Data request methods (RTR)
      void requestFilterDays();        // PDOID 192 - Filter days remaining
      void requestTargetTemp();        // PDOID 212 - Target temperature
      void requestBypassStatus();      // PDOID 66  - Bypass activation mode
      void requestOperatingMode();     // PDOID 49  - Operating mode
      void requestTempProfile();       // PDOID 67  - Temperature profile
      void requestFanSpeed();          // PDOID 65  - Fan speed (preset 0-3)
      
    private:
      CAN_FRAME canMessage;
      ComfoMessage comfoMessage;
      DecodedMessage decodedMessage;
      SensorDataManager* sensorManager;
      FilterDataManager* filterManager;
      ControlManager* controlManager;
      TimeManager* timeManager;
      ErrorDataManager* errorManager;  // ← NEW
      
      // Echo detection: ignore MQTT commands matching CAN-confirmed speed
      unsigned long last_fan_speed_command_time;  // When we last sent a speed command
      uint8_t current_fan_speed;  // CAN-confirmed MVHR speed (used for echo detection)
      
      // Speed command verification: after a speed command we poll PDO 65 and
      // re-send if the unit does not confirm the requested speed.
      static const uint8_t VERIFY_IDLE = 255;
      static const unsigned long VERIFY_POLL_MS = 1500;     // RTR for PDO 65 after this long
      static const unsigned long VERIFY_DEADLINE_MS = 3000; // compare against target after this long
      static const uint8_t VERIFY_MAX_RESENDS = 2;
      uint8_t verify_target = VERIFY_IDLE;   // speed we are waiting for (VERIFY_IDLE = nothing pending)
      unsigned long verify_sent_at = 0;
      uint8_t verify_resends = 0;
      bool verify_polled = false;

      // Single entry point for every speed command (MQTT, touch, retry)
      bool issueFanSpeedCommand(uint8_t speed, bool is_resend = false);
      // Shared MQTT handler: echo check, then issueFanSpeedCommand()
      void handleFanSpeedRequest(uint8_t requested_speed);
      void processFanSpeedVerification();

      // Handle device time response
      void handleDeviceTimeResponse(uint32_t device_seconds);

      // Non-blocking slow data request state machine
      uint8_t slow_data_step = 0;
      unsigned long last_slow_data_step_time = 0;
  };
}

#endif