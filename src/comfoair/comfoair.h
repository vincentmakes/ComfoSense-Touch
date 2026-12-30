#ifndef COMFOAIRClass_H
#define COMFOAIRClass_H
#include "message.h"
#include "fan_speed_arbiter.h"
#include "mode_command.h"
#include "state_cache.h"
#include "live_state.h"
#include "unit_errors.h"

// Forward declarations
namespace comfoair {
  class SensorDataManager;
  class FilterDataManager;
  class ControlManager;
  class TimeManager;
  class ErrorDataManager;
  class FanDataManager;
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
      void setErrorDataManager(ErrorDataManager* manager);
      void setFanDataManager(FanDataManager* manager);
      
      // Last decoded main-screen values for the web app (/app), with or
      // without a display. See live_state.h.
      LiveState& liveState() { return liveValues; }

      // Send CAN command
      bool sendCommand(const char* command);
      
      // Time synchronization methods
      void requestDeviceTime();
      void setDeviceTime(uint32_t device_seconds);
      
      // Data request methods (RTR)
      void requestOperatingMode();     // PDOID 49 + 56 - Operating mode and ventilation mode
      void requestTempProfile();       // PDOID 67  - Temperature profile
      void requestFanSpeed();          // PDOID 65  - Fan speed (preset 0-3)
      void requestPdo(uint16_t pdo, const char* what);  // RTR for any standard PDO
      
    private:
      CAN_FRAME canMessage;
      ComfoMessage comfoMessage;
      DecodedMessage decodedMessage;
      SensorDataManager* sensorManager;
      FilterDataManager* filterManager;
      ControlManager* controlManager;
      TimeManager* timeManager;
      ErrorDataManager* errorManager;
      FanDataManager* fanDataManager;
      
      // Fan speed arbitration: echo detection, command verification and the
      // "unit always wins" rule. See fan_speed_arbiter.h.
      FanSpeedArbiter speedArbiter;

      // Single entry point for every speed command (MQTT, touch, re-send)
      bool issueFanSpeedCommand(uint8_t speed, bool is_resend = false);
      // MQTT speed request: arbiter decides whether it is forwarded
      void handleFanSpeedRequest(uint8_t requested_speed);
      // Called from loop(): poll / re-send / give up on the last speed command
      void processFanSpeedVerification();
      // A fan speed (PDO 65) data frame was decoded
      void onFanSpeedFrame(uint8_t speed);
      // Re-publish the unit's real speed (after dropping or abandoning a command)
      void publishFanSpeed();

      // Last decoded value of the main-screen values the unit sends only on
      // change (operating_mode, ventilation_mode, temp_profile,
      // remaining_days_filter_replacement) and of the 12 performance values.
      // See state_cache.h.
      StateCache stateCache;
      LiveState liveValues;   // fed by loop() with every decoded value
      // Main-screen values: re-published (retained, state topics only) after
      // every MQTT (re)connect and every MAIN_STATE_INTERVAL_MS, so a value
      // published while MQTT was down is not lost. fan_speed through
      // publishFanSpeed(), not while a speed command is being checked;
      // temp_profile not for MAIN_STATE_QUIET_MS after a profile command.
      static const unsigned long MAIN_STATE_INTERVAL_MS = 60000;
      static const unsigned long MAIN_STATE_QUIET_MS = 5000;  // after a speed / profile command
      uint32_t mainStateConnects = 0;
      unsigned long mainStateAt = 0;
      void processMainState();     // called from loop()
      void publishMainState();
      // comfoair/commands/publish_performance: a client opened its
      // PERFORMANCE page. The 12 values known, at once. No CAN frame.
      void publishPerformance();

      // temp_profile_*: the unit sends PDO 67 only on change, so ask for it
      // PROFILE_POLL_AFTER_MS after the command (one-shot)
      static const unsigned long PROFILE_POLL_AFTER_MS = 1500;
      bool profile_poll_pending = false;
      unsigned long profile_poll_due_at = 0;
      bool profile_command_sent = false;
      unsigned long profile_command_at = 0;
      void processProfilePoll();

      // Non-speed commands (MQTT and touch): mode commands -> sendModeCommand()
      bool dispatchCommand(const char* command);
      // auto / manual: sent in steps and checked against the unit (ModeCommand).
      // auto and boost_* also drop a pending speed verification.
      bool sendModeCommand(const char* command);
      ModeCommand modeCommand;
      uint8_t lastUnitMode = ModeCommand::MODE_UNKNOWN;  // last PDO 49 value, for the log
      // Called from loop(): send the next frame / poll / re-send / give up
      void processModeCommand();
      // An operating mode (PDO 49) data frame was decoded
      void onOperatingModeFrame(const char* mode_name);
      // A ventilation mode (PDO 56: auto / manual) data frame was decoded
      void onManualModeFrame(const char* mode_name);
      char lastVentilationMode[20] = "";  // last PDO 56 value, for the log
      // A command from another device on the bus (ComfoSense C) to the unit
      void noteForeignCommand(const CAN_FRAME& frame);
      static const unsigned long FOREIGN_POLL_MIN_INTERVAL_MS = 5000;
      unsigned long foreign_poll_at = 0;
      // Log the unit's answer to one of our commands
      void logCommandReply(const CAN_FRAME& frame);
      // Mode poll (PDO 49 and PDO 56), 1.5s after anything that can change it
      void scheduleModePoll(bool with_speed);
      void processModePoll();
      static const unsigned long MODE_POLL_AFTER_MS = 1500;
      bool mode_poll_pending = false;
      bool mode_poll_with_speed = false;
      unsigned long mode_poll_due_at = 0;

      // The unit's active errors (unit_errors.h): asked for from loop() only,
      // never while a command of ours is being checked. A new set goes to the
      // log, MQTT, the display and the web app.
      ErrorReply errorReply;
      ErrorPoll errorPoll;
      bool alarmFlag = false;            // last value of PDO 17
      // A received frame. True: it was part of the awaited answer
      bool takeErrorReply(const CAN_FRAME& frame);
      void processErrorPoll();           // after the frames of this pass: timeout, next request
      void onErrorReplyMissed(unsigned long now);  // timeout, broken, sequence number reused: log, then count
      void onErrorsChanged();            // changed, known for the first time, or just unknown
      // Topics errors and error_text (retained): the known set, else "unknown".
      // Not for ErrorPoll::NOT_KNOWN_YET
      void publishErrors();

      // Handle device time response
      void handleDeviceTimeResponse(uint32_t device_seconds);

      // Non-blocking slow data request state machine
      uint8_t slow_data_step = 0;
      unsigned long last_slow_data_step_time = 0;
      // The cycle waits while a command of ours is being checked against the
      // unit, at most SLOW_DATA_MAX_HOLD_MS per request (slowDataMayPoll())
      static const unsigned long SLOW_DATA_MAX_HOLD_MS = 30000;
      bool slow_data_holding = false;
      unsigned long slow_data_hold_since = 0;
      bool commandBeingChecked() const;
      bool slowDataMayPoll(unsigned long now_ms);
  };
}

#endif