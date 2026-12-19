#ifndef BRIGHTNESS_LIMITS_H
#define BRIGHTNESS_LIMITS_H

// Lowest brightness (%) the settings slider can set and NVS can hold: a
// slider pulled to 0 by mistake would leave a screen too dark to find the
// slider again. Plain C, used by the settings screen and the screen manager.
// DIMMING_DEFAULT_BRIGHTNESS in secrets.h may still be lower; it applies
// while no brightness has been stored.
#define BRIGHTNESS_MIN_PERCENT 5

#endif  // BRIGHTNESS_LIMITS_H
