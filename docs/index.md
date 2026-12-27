![ComfoSense Touch](images/logo/logo-light.svg#only-light){ width="320" }
![ComfoSense Touch](images/logo/logo-dark.svg#only-dark){ width="320" }

# ComfoSense Touch

ComfoSense Touch is a firmware for the Waveshare ESP32-S3 4 inch touch display. It replaces the ComfoSense controller display and the ComfoConnect LAN C of a Zehnder ComfoAir Q ventilation unit. It talks to the unit over the CAN bus (ComfoNet) and to Home Assistant over MQTT. The same firmware also runs as a remote client (a second screen anywhere in the house, over MQTT) and as a pure MQTT bridge without a screen.

<table markdown>
<tr markdown>
<td align="center" markdown="span">![Main screen](images/screen-main.png){ width="260" }<br>Main</td>
<td align="center" markdown="span">![Performance screen](images/screen-performance.png){ width="260" }<br>Performance</td>
<td align="center" markdown="span">![Settings screen](images/screen-settings.png){ width="260" }<br>Settings</td>
<td align="center" markdown="span">![Network screen](images/screen-network.png){ width="260" }<br>Network</td>
</tr>
</table>

!!! tip "Website"
    [comfosense-touch.verdet.me](https://comfosense-touch.verdet.me/): see the device in 3D, press its screen, then [install the firmware from the browser](https://comfosense-touch.verdet.me/install/).

!!! info "Current release"
    See the [Release Notes](release-notes.md) for the current version and the full history.

## Features

- **Touch control over the CAN bus**: fan speed, BOOST in 20 minute steps and the temperature profile (NORMAL, COOL, WARM), without going through the MQTT broker.
- **Four pages**: MAIN, PERFORMANCE (two fan cards and nine tiles: consumption, flow balance, bypass, heat recovery, yearly figures), SETTINGS (brightness, night mode, device information) and NETWORK (Wi-Fi, setup portal). Swipe to change the page.
- **Set up from a phone**: no file to edit. At the first start the device opens its own Wi-Fi; a page on the phone holds every setting (Wi-Fi, MQTT, bridge or remote client, time zone, screen), in six languages. See [First Start and Setup Portal](getting-started/first-start.md).
- **Six languages**: English, German, French, Italian, Dutch and Spanish, with Zehnder's own words.
- **The unit always wins**: a change made at the unit, by its schedule or on a ComfoSense C is never overridden by an echo from Home Assistant. Speed commands are checked against what the unit reports.
- **Auto and manual mode**: the mode button works as on the ComfoSense C and shows the mode the unit reports.
- **Exact filter days** and the unit's temperature and humidity values.
- **Remote client mode**: a second screen anywhere in the house, connected over MQTT only.
- **Home Assistant**: nearly 40 values published over MQTT, commands, and a reference configuration with a dashboard.
- **Dimming and night mode**: brightness slider (Rev 4 out of the box, Rev 3 with two resistors) and a screen-off window set on the screen.
- **One firmware for three boards**: Touch LCD Rev 3, Touch LCD Rev 4 and the RS485-CAN bridge board, detected at startup.
- **OTA updates with a web log** and a remote reset.

## Hardware research and board photos

The photos of the board and the notes from the research behind this project are on these pages:

- [Rev 3 dimming: board photos and the two resistors](user-guide/dimming-night-mode.md#rev-3-hardware-modification-required)
- [Power drawn from the ComfoNet](getting-started/hardware.md#power)
- [Display & Touch (TCA9554, CH32V003, pins)](developer-guide/display-touch.md)
- [CAN drivers](developer-guide/can-driver.md)
- [Rev 4 technical guide](developer-guide/rev4-technical-guide.md)
- [ComfoAir emulation with a USB to CAN analyzer](developer-guide/can-emulation.md)
- [Wall mount, desktop mount and bridge box pictures](getting-started/mounting.md)

## Videos and project pages

- [Demo ComfoSense Touch](https://youtu.be/69VF5-dpnYU) (2 min, YouTube)
- [ComfoAir Q350 controlled by Waveshare ESP32 S3 Devices](https://youtu.be/65SZh4qoj3Y) (YouTube): a bridge and a remote client
- [Alternative to Zehnder ComfoAir Q controller](https://hackaday.io/project/204316-alternative-to-zehnder-comfoair-q-controller) on Hackaday.io
- [Alternative to Zehnder ComfoAir Q controller](https://www.hackster.io/vincentmakes/alternative-to-zehnder-comfoair-q-controller-cf87f8) on Hackster.io

## Where to go next

| Section | What is in it |
| --- | --- |
| [Getting Started](getting-started/overview.md) | The two modes, the hardware, flashing, the first start and the setup portal, configuration and mounting |
| [User Guide](user-guide/main-screen.md) | The four screens, auto and manual mode, languages, dimming and night mode, remote client, web log |
| [Home Assistant & MQTT](home-assistant/mqtt.md) | MQTT commands, Home Assistant configuration, speed, bypass and dashboard |
| [How It Works](how-it-works/fan-speed.md) | How the bridge checks fan speed and mode commands, and how a remote client stays in step |
| [Developer Guide](developer-guide/display-touch.md) | Display and CAN notes, the Rev 4 technical guide, CAN emulation, roadmap |

<!-- AUTHOR CREDIT: never remove (see CLAUDE.md, "Author and credit (never remove)"). -->
Made by [Vincent Verdet](https://cv.verdet.me) · [GitHub](https://github.com/vincentmakes) · [LinkedIn](https://www.linkedin.com/in/vincent-verdet/) · [Ko-fi](https://ko-fi.com/vincentmakes)
