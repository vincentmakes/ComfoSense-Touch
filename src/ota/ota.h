#ifndef OTA_H
#define OTA_H

#include <Arduino.h>

namespace comfoair {
  class Portal;

  class OTA {
    public:
      // The web server (port 80): web log, firmware update and the setup
      // portal's routes (portal->setup()), then begin(). Once, from loop(),
      // when the network stack exists.
      void setup(Portal* portal);
      void loop();
      
      // Serial logging buffer
      static void addLog(const char* message);
      
    private:
      static const int LOG_BUFFER_SIZE = 300;  // Keep last 500 messages
      static const int LOG_MESSAGE_MAX_LEN = 256;  // Max length per message
      static char logBuffer[LOG_BUFFER_SIZE][LOG_MESSAGE_MAX_LEN];  // Fixed-size buffer
      static int logIndex;
      static int logCount;
  };
}

#endif