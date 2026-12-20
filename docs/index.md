# ComfoSense Touch

ComfoSense Touch is a firmware for the Waveshare ESP32-S3 4 inch touch display. It replaces the ComfoSense controller display and the ComfoConnect LAN C of a Zehnder ComfoAir Q ventilation unit. It talks to the unit over the CAN bus (ComfoNet) and to Home Assistant over MQTT. The same firmware also runs as a remote client (a second screen anywhere in the house, over MQTT) and as a pure MQTT bridge without a screen.

<table markdown>
<tr markdown>
<td align="center" markdown="span">![Main screen](images/screen-main.png){ width="260" }<br>Main</td>
<td align="center" markdown="span">![Performance screen](images/screen-performance.png){ width="260" }<br>Performance</td>
<td align="center" markdown="span">![Settings screen](images/screen-settings.png){ width="260" }<br>Settings</td>
</tr>
</table>

!!! info "Current release"
    See the [Release Notes](release-notes.md) for the current version and the full history.

## Features

- **Touch control over the CAN bus**: fan speed, BOOST in 20 minute steps and the temperature profile (NORMAL, COOL, WARM), without going through the MQTT broker.
- **Three pages**: MAIN, PERFORMANCE (two fan cards and nine tiles: consumption, flow balance, bypass, heat recovery, yearly figures) and SETTINGS (brightness, night mode, device information). Swipe to change the page.
- **Six languages**: English, German, French, Italian, Dutch and Spanish, with Zehnder's own words.
- **The unit always wins**: a change made at the unit, by its schedule or on a ComfoSense C is never overridden by an echo from Home Assistant. Speed commands are checked against what the unit reports.
- **Auto and manual mode**: the mode button works as on the ComfoSense C and shows the mode the unit reports.
- **Exact filter days** and the unit's temperature and humidity values.
- **Remote client mode**: a second screen anywhere in the house, connected over MQTT only.
- **Home Assistant**: nearly 40 values published over MQTT, commands, and a reference configuration with a dashboard.
- **Dimming and night mode**: brightness slider (Rev 4 out of the box, Rev 3 with two resistors) and a screen-off window set on the screen.
- **One firmware for three boards**: Touch LCD Rev 3, Touch LCD Rev 4 and the RS485-CAN bridge board, detected at startup.
- **OTA updates with a web log** and a remote reset.

## Where to go next

| Section | What is in it |
| --- | --- |
| [Getting Started](getting-started/overview.md) | The two modes, the hardware, flashing, configuration and mounting |
| [User Guide](user-guide/main-screen.md) | The three screens, auto and manual mode, languages, dimming and night mode, remote client, web log |
| [Home Assistant & MQTT](home-assistant/mqtt.md) | MQTT commands, Home Assistant configuration, speed, bypass and dashboard |
| [How It Works](how-it-works/fan-speed.md) | How the bridge checks fan speed and mode commands, and how a remote client stays in step |
| [Developer Guide](developer-guide/build-and-ci.md) | Build and CI, display and CAN notes, the Rev 4 technical guide, CAN emulation, roadmap |
