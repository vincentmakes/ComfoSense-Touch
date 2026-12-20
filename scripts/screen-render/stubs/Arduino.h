/* Stand-in for <Arduino.h>, for the UI sources that include it.
 * Only what the C UI code uses. millis() returns the harness's simulated
 * clock (see harness.c), so debounce logic behaves as on the device. */
#ifndef HOST_ARDUINO_H
#define HOST_ARDUINO_H
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#ifdef __cplusplus
extern "C" {
#endif
unsigned long millis(void);
void delay(unsigned long ms);
#ifdef __cplusplus
}
#endif

#endif
