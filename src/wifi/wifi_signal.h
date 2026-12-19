#ifndef WIFI_SIGNAL_H
#define WIFI_SIGNAL_H

// ============================================================================
// Wi-Fi icon level: how many of the three arcs are lit, from the RSSI.
//
//   -1  not connected (dot and arcs dim)
//    0  dot only        RSSI below -80 dBm
//    1  dot + 1 arc     -80 dBm or better
//    2  dot + 2 arcs    -70 dBm or better
//    3  dot + 3 arcs    -60 dBm or better
//
// Hysteresis, so the icon does not flicker at a boundary: a level goes UP as
// soon as the RSSI reaches the threshold above (e.g. 2 -> 3 at -60 dBm), and
// goes DOWN only once the RSSI is more than HYSTERESIS_DB below the threshold
// of the current level (e.g. 3 -> 2 only below -63 dBm). Between the two the
// level stays. Jumps over several levels happen in one step. Without a
// previous level (just connected) the plain thresholds apply.
//
// Header-only, no Arduino dependency: see test/host/wifi_signal_test.cpp
// ============================================================================

namespace comfoair {

static const int WIFI_LEVEL_NONE = -1;        // not connected
static const int WIFI_SIGNAL_HYSTERESIS_DB = 3;

// Lowest RSSI (dBm) for 1, 2 and 3 arcs
static const int WIFI_SIGNAL_THRESHOLDS[3] = { -80, -70, -60 };

// Levels whose threshold `rssi` reaches when every threshold is lowered by `margin`
inline int wifiLevelAt(int rssi, int margin) {
  int level = 0;
  for (int i = 0; i < 3; i++) {
    if (rssi >= WIFI_SIGNAL_THRESHOLDS[i] - margin) level = i + 1;
  }
  return level;
}

// New level from the RSSI and the level shown so far (WIFI_LEVEL_NONE if none)
inline int wifiSignalLevel(int rssi, int previous_level) {
  int up = wifiLevelAt(rssi, 0);
  if (previous_level < 0 || previous_level > 3) return up;
  if (up > previous_level) return up;
  int down = wifiLevelAt(rssi, WIFI_SIGNAL_HYSTERESIS_DB);
  if (down < previous_level) return down;
  return previous_level;
}

// Icon level: WIFI_LEVEL_NONE while not connected
inline int wifiIconLevel(bool connected, int rssi, int previous_level) {
  if (!connected) return WIFI_LEVEL_NONE;
  return wifiSignalLevel(rssi, previous_level);
}

}  // namespace comfoair

#endif  // WIFI_SIGNAL_H
