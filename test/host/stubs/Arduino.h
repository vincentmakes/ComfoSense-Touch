// Host stand-in for <Arduino.h>, for the host tests that compile a firmware
// source (test/host/fan_data_test.cpp). Only what those sources use; the test
// defines millis().
#ifndef HOST_TEST_ARDUINO_H
#define HOST_TEST_ARDUINO_H

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

unsigned long millis();

#endif
