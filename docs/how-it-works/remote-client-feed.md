# Staying in step with the unit
The bridge sends the fan speed, the two mode values, the temperature profile and the filter days only when they change (retained by the broker). A message the client misses would leave an old value on its screen until the next change; before v1.9.0 only a restart of the client repaired it. From v1.9.0 on:

* **The client reads the main screen's values again every 60 seconds**: it subscribes once more to `fan_speed`, `operating_mode`, `ventilation_mode`, `temp_profile`, `remaining_days_filter_replacement`, the two temperatures, the two humidities and the two alarms, and the broker answers each with its stored value. Not while a command of the client is waiting or was sent less than 5 seconds ago (the broker may still hold the value from before it); the refresh follows once the command is through.
* **The client reconnects when the fan speed stays silent**: if `fan_speed` was received on the connection and then three refreshes in a row bring no `fan_speed` message, the connection is dropped and made again. Never before the first `fan_speed` of a connection, so an empty broker does not cause a reconnect loop.
* **A subscription that fails is tried again every 5 seconds** (it was given up until the next reconnect).
* **The bridge re-publishes these values** (retained, the state topics only, never a command) after every MQTT reconnect and every 60 seconds. A value that changed while MQTT was down is no longer lost. `fan_speed` is left out while a speed command is being checked or was sent less than 5 seconds ago. For Home Assistant nothing changes: the same value, no state change.
* **A pressed speed or a picked temperature profile stays on the screen** for the 2 seconds before the client sends it; a report in that time no longer flips it back. Once the command is sent, the bridge decides as always (the unit wins).
* **The bridge asks the unit for its temperature profile** 1.5 seconds after a `temp_profile_*` command (the unit sends it only on change), and leaves the profile out of the 60-second re-publish for 5 seconds after such a command.

The client's OTA log:

| Log line | Meaning |
| --- | --- |
| `MQTT: connected (#2), subscribed 11 (0 failed)` | Connection number since boot and the subscriptions written (the 12 performance topics only while that page is shown) |
| `MQTT rx comfoair/fan_speed = 1` | One line per received message (none for the performance topics) |
| `MQTT: SUBSCRIBE FAILED: comfoair/... (retried every 5 s)` / `MQTT: subscribe comfoair/... done (retry)` | A subscription could not be written, and its retry |
| `MQTT: group 1 subscribed, 12 topics (0 failed)` / `MQTT: group 1 unsubscribed, 12 topics (0 failed)` | PERFORMANCE page opened / left |
| `MQTT: refresh corrected fan_speed 0 -> 1 (live update was missed, #1)` | A refresh changed the fan speed (or `ventilation_mode`) on the screen: a live update had been missed and is now repaired. `#` counts them since boot |
| `MQTT: no fan_speed after 3 refreshes - reconnecting` | The feed was silent; the client connects again |
| `MQTT: message on comfoair/... too large (N bytes) - dropped` | A message filled the receive buffer (512 bytes) and was not used |
| `ComfoAir: published 12 performance values on request` (bridge) | Answer to `publish_performance` from a client that opened its PERFORMANCE page |
