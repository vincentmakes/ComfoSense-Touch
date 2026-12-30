<p align="center">
  <a href="https://comfosense-touch.verdet.me">
    <picture>
      <source media="(prefers-color-scheme: dark)" srcset="docs/images/logo/logo-dark.svg">
      <img src="docs/images/logo/logo-light.svg" alt="ComfoSense Touch" width="420">
    </picture>
  </a>
</p>

# Zehnder Comfoair Q350 MQTT bridge + Touch Screen

A touch screen and MQTT bridge for the Zehnder ComfoAir Q ventilation unit, on the Waveshare ESP32-S3 boards.

[![CI](https://github.com/vincentmakes/ComfoSense-Touch/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/vincentmakes/ComfoSense-Touch/actions/workflows/ci.yml)
[![Latest release](https://img.shields.io/github/v/release/vincentmakes/ComfoSense-Touch)](https://github.com/vincentmakes/ComfoSense-Touch/releases/latest)
[![Install from the browser](https://img.shields.io/badge/Install-from%20the%20browser-00c6ff)](https://comfosense-touch.verdet.me/install/) [![Installs](https://img.shields.io/endpoint?url=https%3A%2F%2Fcomfosense-touch.verdet.me%2Fapi%2Finstalls)](https://comfosense-touch.verdet.me/install/)
[![ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/vincentmakes)  

**[Website](https://comfosense-touch.verdet.me)** | **[Install from the browser](https://comfosense-touch.verdet.me/install/)** | [Documentation](https://docs-comfosense.verdet.me) | [Getting Started](https://docs-comfosense.verdet.me/getting-started/overview/) | [User Guide](https://docs-comfosense.verdet.me/user-guide/main-screen/) | [Home Assistant](https://docs-comfosense.verdet.me/home-assistant/mqtt/) | [Changelog](CHANGELOG.md)

> [!TIP]
> **The easy way in: [comfosense-touch.verdet.me](https://comfosense-touch.verdet.me/).** See the device in 3D, press its screen, then **[install the firmware from the browser](https://comfosense-touch.verdet.me/install/)**: plug the board in with a USB cable and press Install. Nothing to install on the computer, no file to edit.

<img width="869" height="443" alt="Direct mode: the touch screen on the wall in place of the ComfoSense, with its key features" src="https://github.com/user-attachments/assets/0ac9e52d-0ce7-4bae-bc95-ab738f8bc27c" />

<img width="869" alt="Remote client mode: the touch screen on a desktop mount and the MQTT bridge, same firmware for both devices" src="https://github.com/user-attachments/assets/ad29c069-3cab-4e7a-9899-cef812fbbe6c" />

The four pages of the screen:

<table>
  <tr>
    <td align="center"><img src="docs/images/screen-main.png" width="260" alt="Main screen"><br>Main</td>
    <td align="center"><img src="docs/images/screen-performance.png" width="260" alt="Performance screen"><br>Performance</td>
    <td align="center"><img src="docs/images/screen-settings.png" width="260" alt="Settings screen"><br>Settings</td>
    <td align="center"><img src="docs/images/screen-network.png" width="260" alt="Network screen"><br>Network</td>
  </tr>
</table>

## What it is

This device replaces two Zehnder parts at once: the ComfoConnect LAN C (the bridge to the network) and the ComfoSense controller display on the wall. It talks to the ComfoAir over its CAN bus (ComfoNet) and to Home Assistant over MQTT. It can also run as a remote client: a second screen anywhere in the house, fed over MQTT by a bridge. People who do not use Home Assistant get a better screen than the ComfoSense, with the exact number of days before the filters must be changed.

For the Zehnder ComfoAir Q series (Q350, Q450, Q600). Tested on a Q350.

[![Watch the video](https://img.youtube.com/vi/69VF5-dpnYU/maxresdefault.jpg)](https://youtu.be/69VF5-dpnYU)

[Demo ComfoSense Touch](https://youtu.be/69VF5-dpnYU) (2min - Youtube)

## What's new

**v2.5.0:** A malfunction of the ventilation unit is shown on the main screen, with the name from the unit's own display (for example `SENSOR_ODA ERROR`) next to the warning icon, and a new one turns the screen on during night mode. Also on a remote client, in the web app and over MQTT. Tried on one unit with a real malfunction so far (a faulty extract air sensor, on a bridge with a screen); not yet with other malfunctions, on a remote client, in the web app or over MQTT. See [Main screen](https://docs-comfosense.verdet.me/user-guide/main-screen/#malfunctions-of-the-unit).

**v2.4.0:** With a temporary speed (minus, plus or BOOST in AUTO) the mode button shows MANUAL with a small clock, as the unit's own display does, and one press goes back to the schedule. Also on a remote client and in the web app. See [Auto and manual mode](https://docs-comfosense.verdet.me/user-guide/auto-manual/).

**v2.3.0:** A bridge box can be disabled on its setup page without unplugging it: it stops talking to the ventilation unit and to MQTT, and stays that way until you enable it again, also after a power cut. Wi-Fi, the setup page and firmware updates stay on. See [Disabling the bridge](https://docs-comfosense.verdet.me/getting-started/first-start/#disabling-the-bridge).

**v2.2.0:** The bridge shows the MAIN and PERFORMANCE pages of the screen as a web page too, at `http://comfosense-bridge.local/app`, for a phone, a tablet or a computer on the home network: live values and the same buttons, also for a bridge box without a screen. No MQTT and no Home Assistant needed. See [Web app](https://docs-comfosense.verdet.me/user-guide/web-app/).

**v2.1.0:** Updating is one press: the setup page of the device shows the installed and the latest version and updates it from the phone or computer, settings kept. The [install page](https://comfosense-touch.verdet.me/install/) can also update or repair a device over USB and keep its settings. Every device now has its own name on the network (`comfosense-bridge.local`, `comfosense-<code>.local`) and an optional name such as Living room, and each setup page lists the other devices with a link. See [Web log and OTA](https://docs-comfosense.verdet.me/user-guide/web-log-ota/).

**v2.0.0:** No file to edit any more: at the first start the device opens its own Wi-Fi, `ComfoSense-XXXX`, and every setting is made on a page that opens on the phone (Wi-Fi, MQTT, bridge or remote client, time zone, screen), in six languages. The touch screen has a fourth page, NETWORK: Wi-Fi on / off, the setup Wi-Fi with its password and a QR code, and where the time comes from. The device starts and works without Wi-Fi; with Wi-Fi off the time comes from the ventilation unit. A `secrets.h` still works as the defaults, and a device built with one keeps working as before after the update. Ready-made firmware with every release, [installed on a new board from the browser](https://comfosense-touch.verdet.me/install/). See [First start](https://docs-comfosense.verdet.me/getting-started/first-start/), [Network screen](https://docs-comfosense.verdet.me/user-guide/network-screen/) and the [changelog](CHANGELOG.md).

Tested on [Waveshare ESP32-S3-RS485 CAN](https://www.waveshare.com/esp32-s3-rs485-can.htm?&aff_id=142371) as MQTT Bridge (server) and [Waveshare ESP32-S3-Touch Rev4](https://www.waveshare.com/esp32-s3-touch-lcd-4.htm?&aff_id=142371) as client display (Works on both Rev3 and Rev4)

All versions: [Release Notes](https://docs-comfosense.verdet.me/release-notes/).

## Features

- **Touch control over the CAN bus**: fan speed, BOOST in 20 minute steps and the temperature profile (NORMAL, COOL, WARM), without going through the MQTT broker.
- **Four pages**: MAIN, PERFORMANCE (fans, bypass, energy), SETTINGS (brightness, night mode, device information) and NETWORK (Wi-Fi, setup portal). Swipe to change the page.
- **Install from the browser**: ready-made firmware with every release, put on a new board from [the website](https://comfosense-touch.verdet.me/install/) over USB. Nothing to build.
- **Set up from a phone**: no file to edit. At the first start the device opens its own Wi-Fi and a page on the phone holds every setting, in six languages.
- **Six languages**: English, German, French, Italian, Dutch and Spanish, with Zehnder's own words.
- **The unit always wins**: a change made at the unit, by its schedule or on a ComfoSense C is never overridden by an echo from Home Assistant. Speed commands are checked against what the unit reports.
- **Auto and manual mode**: the mode button works as on the ComfoSense C and shows the mode the unit reports.
- **Remote client mode**: a second screen anywhere in the house, connected over MQTT only.
- **Web app**: the MAIN and PERFORMANCE pages of the bridge in the browser of a phone, a tablet or a computer on the home network, with the same buttons ([Web app](https://docs-comfosense.verdet.me/user-guide/web-app/)).
- **Home Assistant**: nearly 40 values published over MQTT, commands, and a reference configuration with a dashboard.
- **Dimming and night mode**: brightness slider (Rev 4 out of the box, Rev 3 with two resistors) and a screen-off window set on the screen.
- **One firmware for three boards**: Touch LCD Rev 3, Touch LCD Rev 4 and the RS485-CAN bridge board, detected at startup.
- **OTA updates with a web log** and a remote reset.

## What you need

1. The Waveshare ESP32S3 4 inch Touch display Dev Board (contains an embedded CAN transceiver): https://www.waveshare.com/esp32-s3-touch-lcd-4.htm?&aff_id=142371 . Rev 3 and Rev 4 both work. Not the 4.3in device: it has no CAN transceiver.
2. Optionally (Rev 3 only): two SMD resistors, size 0402, for the dimming feature. Rev 4 needs no hardware modification.
3. For the Bridge: https://www.waveshare.com/esp32-s3-rs485-can.htm?&aff_id=142371

Details, power and the mounting bracket: [Hardware](https://docs-comfosense.verdet.me/getting-started/hardware/) and [Mounting](https://docs-comfosense.verdet.me/getting-started/mounting/).

## Quick start

### 1. Put the firmware on the board

**The easy way, from the browser:** open [comfosense-touch.verdet.me/install](https://comfosense-touch.verdet.me/install/) in Chrome or Edge on a computer, plug the board in with a USB-C cable and press Install. Nothing to install on the computer, no file to edit. This is for a new board: it erases the board, saved settings included. To update a device that already runs ComfoSense Touch and keep its settings, see [Web log and OTA](https://docs-comfosense.verdet.me/user-guide/web-log-ota/).

**Or build it yourself** with PlatformIO:

1. In `platformio.ini`, set the path to your device (by default `/dev/cu.usbmodem1101`).
2. Build, flash and watch the log with PlatformIO:

```shell
pio run -t clean
pio run -e esp32s3
pio run -t upload -e esp32s3
pio device monitor -b 115200
```

### 2. Set it up from a phone

At the first start the device opens its own Wi-Fi, `ComfoSense-XXXX`. Join it with a phone (the touch screen shows the password and a QR code) and fill in Wi-Fi, MQTT, bridge or remote client, timezone and the screen settings on the page that opens ([first start](https://docs-comfosense.verdet.me/getting-started/first-start/)).

The full guide: [Flashing the firmware](https://docs-comfosense.verdet.me/getting-started/flashing/).

## Home Assistant

<img width="1375" height="680" alt="Screenshot 2026-03-19 at 19 04 09" src="https://github.com/user-attachments/assets/33675fd5-1cd1-4d7a-a215-ed56c2348054" />

The bridge publishes the unit's values over MQTT and takes commands on `comfoair/commands/...`. The reference configuration in [`docs/haconfig`](docs/haconfig) defines the sensors, the ventilation speed `select` entity and a dashboard: see [Home Assistant & MQTT](https://docs-comfosense.verdet.me/home-assistant/mqtt/).

## Documentation

Full documentation is published at **[docs-comfosense.verdet.me](https://docs-comfosense.verdet.me)**.

| Section | Description |
| --- | --- |
| [Getting Started](https://docs-comfosense.verdet.me/getting-started/overview/) | The two modes, hardware, flashing, first start and setup portal, configuration, mounting |
| [User Guide](https://docs-comfosense.verdet.me/user-guide/main-screen/) | The four screens, auto and manual mode, languages, dimming and night mode, remote client, web log |
| [Home Assistant & MQTT](https://docs-comfosense.verdet.me/home-assistant/mqtt/) | MQTT commands, Home Assistant configuration, speed, bypass, dashboard |
| [How It Works](https://docs-comfosense.verdet.me/how-it-works/fan-speed/) | How the bridge checks fan speed and mode commands, how a remote client stays in step |
| [Board photos and research](https://docs-comfosense.verdet.me/getting-started/hardware/#board-photos-and-research-notes) | Board photos, Rev 3 dimming modification, power, display and CAN notes |
| [Developer Guide](https://docs-comfosense.verdet.me/developer-guide/display-touch/) | Display and CAN notes, Rev 4 technical guide, CAN emulation, roadmap |
| [Changelog](CHANGELOG.md) | Release history |

<!-- AUTHOR CREDIT: never remove, hide, shorten, rename or replace this section (here, in a fork or a copy).
     The MIT licence requires the copyright notice to stay in every copy; the CI checks fail without it. See CLAUDE.md, "Author and credit (never remove)". -->
## Author

ComfoSense Touch is designed, built and maintained by **Vincent Verdet**: the firmware, the screens, the 3D printed housings, the documentation and the [website](https://comfosense-touch.verdet.me/#about).

[GitHub](https://github.com/vincentmakes) · [LinkedIn](https://www.linkedin.com/in/vincent-verdet/) · [CV](https://cv.verdet.me) · [Ko-fi](https://ko-fi.com/vincentmakes)

## Credits

This project is inspired by the work of many others who successfully managed to replace the hardware bridge from Zehnder called "Comfoconnect LAN C" by an ESP32 + CAN transceiver, namely those ones in particular : https://github.com/vekexasia/comfoair-esp32 & https://github.com/dardhal/comfoair-esp32 and leveraging the excellent work from Michael Arnauts on mapping the CAN frames : https://github.com/michaelarnauts/aiocomfoconnect

## Support and license

If this project is useful to you, you can support it on [Ko-fi](https://ko-fi.com/vincentmakes). Questions and corrections: open an issue.

MIT License, see [LICENSE](LICENSE).
