# Main Screen

The top bar, the sensor data and the controls of the main screen. The mode button at the top left is described in [Auto and manual mode](auto-manual.md). MANUAL with a small clock next to it means a temporary speed in auto mode: one press goes back to the schedule.

## Top bar
The top bar of the main screen shows the time and date, the Wi-Fi icon and the filter warning. The Wi-Fi icon shows the signal strength: the dot and 1, 2 or 3 arcs are lit at -80, -70 and -60 dBm or better (checked every 5 seconds, with 3 dB of margin before it drops a step, so it does not flicker at a boundary). While Wi-Fi is not connected, the dot and the arcs are all dim.

!!! note "Since 2.0.0"
    The icon is all dim with Wi-Fi switched off as well. The time and date come from the internet while Wi-Fi is on and the internet time is known; otherwise a screen wired to the unit shows the ventilation unit's own clock. They appear once the time is known. Where the time comes from is shown on the [NETWORK page](network-screen.md#operation-panel).

## Filter and other Sensor Data
Filter and sensor data are fetched using the CAN command directly (so we don't rely on a MQTT broker which could fail - we keep MQTT only for HA integration and associated usage from a mobile device)
A warning icon appears if the filters needs to be changed within 21 days. This can be changed in secrets.h through WARNING_THRESHOLD_DAYS value

!!! note "Since 2.0.0"
    The number of days is set on the setup page (Filter warning, "days before the change"), see [First Start and Setup Portal](../getting-started/first-start.md#the-setup-page). `WARNING_THRESHOLD_DAYS` is only the default.

## Malfunctions of the unit

Since 2.5.0, when the ventilation unit reports a malfunction, its name is shown in yellow at the right of the top bar, next to the warning icon, in the place of the filter line. The filter line comes back when the malfunction is gone. This works on a screen wired to the unit and on a [remote client](remote-client.md) (the bridge needs 2.5.0 too).

![Main screen with a malfunction of the unit: SENSOR_ODA ERROR next to the warning icon](../images/screen-main-error.png){ width="300" }

* **The name** is the one on the unit's own display, in English in every language, so it can be looked up in Zehnder's manual (here `SENSOR_ODA ERROR`: the sensor of the outdoor air). A malfunction without a known name is shown as `ERROR` and its number, for example `ERROR 1097`, as on the ComfoSense C. With several at once, the one with the lowest number is shown.
* **When it appears:** the bridge asks the unit every 10 minutes, so a malfunction can show up to 10 minutes late. While there is one it asks every 2 minutes.
* **Not shown here:** the unit's filter change messages (the filter line is there for them), service mode, the bypass in manual mode and the cooker hood. They are not malfunctions. A dirty external filter (`EXTERNAL FILTER ALARM`) is shown.
* During night mode a new malfunction turns the screen on, see [Dimming and Night Mode](dimming-night-mode.md#a-malfunction-during-night-mode).
* All active messages are also published over MQTT, see [MQTT commands](../home-assistant/mqtt.md#malfunction-topics-since-250).

!!! note "Tried on one unit so far"
    This follows the published documentation of the unit's protocol. Real malfunctions are rare: it has been tried on one unit, with a faulty extract air sensor (`SENSOR_ETA ERROR`, codes 1023 and 1039). Both malfunctions were read, and the screen turned on during night mode and stayed on until it was touched. What the screen showed there has not been confirmed yet. Other malfunctions, the remote client, the web app and MQTT have not been tried with a real malfunction. If your unit has one, please [tell what the screen showed](https://github.com/vincentmakes/ComfoSense-Touch/issues) and what was on the unit's own display.

## Controls
Controls are interacting via CAN command directly as well. They are limited for now to : Fan Increase, Fan Decrease, Boost (20min increments) and Change of Temperature profile (NORMAL, COOL, WARM). To access any other advanced features, one would need to go to the MVHR itself. The [settings screen](settings-screen.md) has a brightness slider; other controls (bypass, etc.) may follow later, but those first basic controls are reflecting my usage of the unit thus far. 

!!! note
    Note that the Boost function by 20min increments is on the esp32 side only and we're not using the logic from the ComfoAir which has some limitations. Essentially, it set the fan speed on 3 for a period of time define by how many times one presses the Boost button. The boost button can be pressed at any time to increase the current count by 20min (capped at 99 min). 
    Pressing any other fan control interrupts the Boost mode and timer.

Here's an example in boost mode with the timer just started at 20min.

<img width="300" alt="Screenshot 2025-11-01 at 20 25 42" src="https://github.com/user-attachments/assets/8b3d8986-1d7d-4480-a682-edb0600a9527" />


Additional automation should be done through Home Assistant (such as changing fan speed depending on sensor data, time of the day, etc)
