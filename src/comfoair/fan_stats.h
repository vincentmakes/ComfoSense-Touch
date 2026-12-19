#ifndef FAN_STATS_H
#define FAN_STATS_H

// ============================================================================
// FanStats - figures derived from the unit's fan, power and temperature PDOs
// for the performance screen.
//
//  - Specific power (Wh/m3): electrical power divided by the mean of supply
//    and exhaust flow. Invalid below MIN_FLOW_M3H mean flow.
//  - Flow balance (%): how much more air is supplied than extracted,
//    (supply - exhaust) / exhaust. Negative when more is extracted. Invalid
//    when either flow is below MIN_FLOW_M3H.
//  - Heat recovery (%): temperature efficiency on the supply side,
//    (supply - outdoor) / (extract - outdoor), clamped to 0-100. Invalid when
//    extract and outdoor air differ by less than MIN_TEMP_DIFF_C: the ratio
//    is then dominated by sensor noise.
//
// Each function returns false when the figure is not meaningful; *out is
// only written when it returns true.
//
// Header-only and free of Arduino dependencies: see
// test/host/fan_stats_test.cpp
// ============================================================================

namespace comfoair {

class FanStats {
 public:
  static float minFlowM3h() { return 10.0f; }
  static float minTempDiffC() { return 3.0f; }

  static bool specificPower(float watts, float supply_flow, float exhaust_flow, float *wh_per_m3) {
    float mean_flow = (supply_flow + exhaust_flow) / 2.0f;
    if (!(watts >= 0.0f) || !(mean_flow >= minFlowM3h())) return false;  // also rejects NaN
    *wh_per_m3 = watts / mean_flow;
    return true;
  }

  static bool flowBalance(float supply_flow, float exhaust_flow, float *percent) {
    if (!(supply_flow >= minFlowM3h()) || !(exhaust_flow >= minFlowM3h())) return false;
    *percent = (supply_flow - exhaust_flow) / exhaust_flow * 100.0f;
    return true;
  }

  static bool heatRecovery(float supply_temp, float extract_temp, float outdoor_temp, float *percent) {
    float span = extract_temp - outdoor_temp;
    if (!(span >= minTempDiffC() || span <= -minTempDiffC())) return false;
    float ratio = (supply_temp - outdoor_temp) / span * 100.0f;
    if (ratio != ratio) return false;  // NaN supply temperature
    if (ratio < 0.0f) ratio = 0.0f;
    if (ratio > 100.0f) ratio = 100.0f;
    *percent = ratio;
    return true;
  }
};

}  // namespace comfoair

#endif  // FAN_STATS_H
