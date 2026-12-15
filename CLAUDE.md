# CLAUDE.md

## Project Overview
ESP32-S3 firmware for ComfoAir Q ventilation (MVHR) control via CAN bus, with touch LCD display (LVGL) and MQTT integration. Supports two modes: normal (CAN-connected bridge) and remote client (MQTT-only display).

## Build
```bash
pio run                    # Build (PlatformIO)
pio run -t upload          # Flash
pio device monitor         # Serial monitor
```

## Architecture

### Modes
- **Normal mode** (`REMOTE_CLIENT_MODE=false`): Direct CAN bus to MVHR, publishes state to MQTT, receives commands from MQTT/touch
- **Remote client mode** (`REMOTE_CLIENT_MODE=true`): No CAN, receives all data via MQTT, sends commands via MQTT

### Key Data Flow
```
Touch/HA -> ControlManager -> ComfoAir::sendCommand() -> CAN -> MVHR
MVHR -> CAN -> ComfoAir::loop() decode -> MQTT publish + ControlManager update -> Display
```

### MQTT Topics
- State: `comfoair/<name>` (e.g., `comfoair/fan_speed`) — published by bridge from CAN data
- Commands: `comfoair/commands/<command>` (e.g., `comfoair/commands/ventilation_level_2`) — received from HA

### Important: HA Echo Loop Prevention
HA's MQTT integration echoes commands back when it sees state changes. The bridge detects these echoes by comparing the requested speed against `current_fan_speed` (CAN-confirmed MVHR speed) within a 2-second window after the last command (`last_fan_speed_command_time` in comfoair.cpp). This approach is more robust than tracking `last_sent_fan_speed` because HA echoes always match the *current* MVHR speed, while rapid user sequences (1→2→1) won't be falsely deduped — the echo from step 1 can't poison the dedup state since it matches current CAN speed, not the last-sent value. **Every speed command must go through `ComfoAir::issueFanSpeedCommand()`** (MQTT handlers, touch via `sendCommand()`, retries) — it updates `last_fan_speed_command_time` and arms verification.

**Do NOT add echo-prevention conditions in HA automations** (e.g., comparing `trigger.to_state.state` to a fan speed sensor). The firmware dedup handles this. HA-side conditions can silently block commands when the sensor value is stale or retained — this is especially problematic for `fan_speed` which is published with retain.

### Fan Speed Command Verification
Speed commands are not fire-and-forget. After `issueFanSpeedCommand()`, `processFanSpeedVerification()` (comfoair.cpp) sends an RTR for PDO 65 at +1.5s and compares `current_fan_speed` with the target at +3s; on mismatch it re-sends, at most 2 times, then logs and gives up. The unit only broadcasts PDO 65 (`fan_speed`) on change, so the RTR is what protects against a single missed frame. A newer speed request replaces the pending target.

### MQTT Publishing
- Always publish every decoded CAN value to MQTT (do NOT deduplicate/publish-on-change) — at QoS 0, HA can miss a single publish and never recover until the next change
- Only retain key topics: `fan_speed`, temps, humidity, `temp_profile`, filter, errors
- Retaining ALL topics floods the broker with disk writes and slows command delivery

### CAN Bus
- 50kbps, extended frames, via TWAI driver (GPIO6 TX, GPIO0 RX)
- CAN processing throttled to every 10ms in main loop
- RTR requests for slow data (filter days, target temp, bypass, operating mode, temp profile, fan speed) every 10 minutes
- `decode()` ignores RTR and zero-length frames. An RTR frame has the same CAN ID as the unit's data frame but no payload, so decoding it yields a phantom 0 (e.g. `fan_speed = 0`). Other ComfoNet devices (ComfoSense C) send them. Do not decode a frame without checking `frame->rtr`
- `twai_message_t` must be zero-initialized before `twai_transmit()` — its `ss` (single-shot) / `self` flag bits are otherwise stack garbage, and single-shot frames are dropped on lost arbitration

## Key Files
- `src/main.cpp` — Main loop, MQTT subscriptions (client mode), manager wiring
- `src/comfoair/comfoair.cpp` — CAN processing, MQTT command subscriptions, dedup logic
- `src/comfoair/message.cpp` — CAN frame encode/decode, command definitions
- `src/comfoair/control_manager.cpp` — Fan speed/boost/temp profile, touch event handling
- `src/comfoair/commands.h` — CAN command byte arrays
- `src/mqtt/mqtt.cpp` — MQTT client wrapper (PubSubClient)
- `src/ui/` — LVGL UI (C code), touch handling
- `src/secrets.h` — WiFi/MQTT credentials (not committed)

## Common Pitfalls
- `Serial` is actually `LogSerial` (serial_logger.h) which also writes to OTA log buffer — don't remove serial logging without understanding this
- `sendCommand()` in message.cpp previously leaked `new std::vector` per call — use stack allocation instead
- MQTT socket timeout must be low (2s) to avoid blocking main loop (default PubSubClient is 15s)
- The LVGL memory pool is fixed at 128KB with no expansion — avoid unnecessary widget creation/destruction
- **Headless mode (no display):** All GUI update functions (`GUI_update_fan_speed_display_from_cpp`, etc.) must guard with `if (!hasDisplay()) return;` — LVGL is not initialized in headless bridge mode and calling `lv_obj_*` on null pointers crashes
- **MQTT subscriptions:** PubSubClient's `subscribe()` can silently fail when many subscriptions are sent in rapid succession (TCP write buffer overflow). `mqtt.cpp` retries failed subscriptions and yields between batches to prevent this
