# Zehnder Comfoair Q350 MQTT bridge + Touch Screen
[![ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/vincentmakes)  

## Latest update - v1.9.0
The touch screen now speaks six languages: English, German, French, Italian, Dutch and Spanish, with Zehnder's own words. Choose it with the LANGUAGE button on the SETTINGS page (kept across restarts) or with `UI_LANGUAGE` in `secrets.h`. Some English words changed to Zehnder's too (COOL / WARM, EXTRACT, CONSUMPTION, AVOIDED HEAT.). See [Languages](#languages) and the [changelog](CHANGELOG.md).

A remote client now stays in step with the unit by itself: it reads the main screen's values again every minute and reconnects to the broker when the fan speed stays silent. Update bridge and client together (see [Remote Client Mode](#remote-client-mode)).

<table>
  <tr>
    <td align="center"><img src="docs/images/screen-main.png" width="260" alt="Main screen"><br>Main</td>
    <td align="center"><img src="docs/images/screen-performance.png" width="260" alt="Performance screen"><br>Performance</td>
    <td align="center"><img src="docs/images/screen-settings.png" width="260" alt="Settings screen"><br>Settings</td>
  </tr>
</table>


## Stable release - 25.03.2026
The latest update has several improvements, ensuring clean processing of the CAN frames/commands and making sure that all necessary data is pulled at startup. Automation yaml in Home Assistant is also updated accordingly for the fan speed control. Tested on [Waveshare ESP32-S3-RS485 CAN](https://www.waveshare.com/esp32-s3-rs485-can.htm?&aff_id=142371) as MQTT Bridge (server) and [Waveshare ESP32-S3-Touch Rev4](https://www.waveshare.com/esp32-s3-touch-lcd-4.htm?&aff_id=142371) as client display (Works on both Rev3 and Rev4)



## Introduction
This project is inspired by the work of many others who successfully managed to replace the hardware bridge from Zehnder called "Comfoconnect LAN C" by an ESP32 + CAN transceiver, namely those ones in particular : https://github.com/vekexasia/comfoair-esp32 & https://github.com/dardhal/comfoair-esp32 and leveraging the excellent work from Michael Arnauts on mapping the CAN frames : https://github.com/michaelarnauts/aiocomfoconnect

This new device is meant to not only replace the ComfoConnect LAN but also the ComfoSense controller display which is the default display typically installed in the house to interact with the ComfoAir. On top of having a much better UI, it's been optimized to be very snappy and responsive.

This device can function in two modes: Directly connected to the ComfoAir, in place of the ComfoSense or as a Remote Client.

Remote Client requires a simpler MQTT bridge, using the same firmware with slightly different settings

<img width="869" height="443" alt="image" src="https://github.com/user-attachments/assets/0ac9e52d-0ce7-4bae-bc95-ab738f8bc27c" />


<img width="869"  alt="image" src="https://github.com/user-attachments/assets/ad29c069-3cab-4e7a-9899-cef812fbbe6c" />




Demo of the device

[![Watch the video](https://img.youtube.com/vi/69VF5-dpnYU/maxresdefault.jpg)](https://youtu.be/69VF5-dpnYU)

### [Demo ComfoSense Touch](https://youtu.be/69VF5-dpnYU) (2min - Youtube)

ComfoSense C67 in comparison

<img width="300" alt="image" src="https://github.com/user-attachments/assets/9b135c1b-a45b-4518-a536-6289baf93e6a" />


This version has the following features and tackle the issues below:

    1. Wifi connection close to the Comfoair can be limited due to its location (typically the attic or the cellar), hence bringing the IoT device closer to a central area in the house (where the ComfoSense display controller normally sits) mitigate this.
    
    2. Better user interface than the one ComfoSense, with all basic functions exposed in one screen
    
    3. Provides exact number of days before filter change is needed (instead of the generic message Expect change of filter soon ... for 3 weeks)
    
    4. Provides additional sensor data coming from the MVHR (temperature, humidity)
    
    5. Provide same integration with HomeAssistant via MQTT, similarly to the original ESP32 + CAN Transceiver program

This means this display can be used also by people who are not interested in the HA integration but simply want a better UI/UX than the one provided by Zehnder

## What to use : Hardware Components

1. Specifically the Waveshare ESP32S3 4 inch Touch display Dev Board (contains an embedded CAN transceiver): https://www.waveshare.com/esp32-s3-touch-lcd-4.htm?&aff_id=142371
Watchout that Waveshare also has a 4.3in device which wouldn't work for this project, both from a power and lack of CAN transceiver pov.
> [!IMPORTANT]  
> Both **Rev 3** and **Rev 4** of the Waveshare board are supported by this firmware. The firmware automatically detects the board version at startup and configures pins, I/O expander, touch controller and backlight accordingly. No code changes are needed — just flash and go.

2. Optionally (Rev 3 only): two SMD resistors, size 0402 (0R or a wire and a 100k value) in order for the dimming feature to work. **Rev 4 does not require any hardware modification** — it has a dedicated CH32V003 chip that handles backlight PWM natively. See the Dimming section for more details.

3. For the Bridge, this device is ideal: https://www.waveshare.com/esp32-s3-rs485-can.htm?&aff_id=142371 . This firmware is fully compatible with it and requires few adjustments of the PINs in twai_wrapper and main.cpp to be fully functional.

## Home Assistant Dashboard
Having this setup will allow you to consume all the sensor data coming from the ComfoAir and display that in a HA Dashboard, like this one.  

<img width="1375" height="680" alt="Screenshot 2026-03-19 at 19 04 09" src="https://github.com/user-attachments/assets/33675fd5-1cd1-4d7a-a215-ed56c2348054" />


## How to use : Flashing the firmware in the ESP32 development board

First, rename the "secrets_template.h" file at the top of this repository into "**secrets.h**" and fill in the configuration: 
Wifi, MQTT config, Night Time Mode, Dimming, Timezone, screen language

In **platformio.in**i, set the path to your device (by default it is **/dev/cu.usbmodem1101**).


Then compile the code using PlatformIO:

```shell
pio run -t clean
pio run -e esp32s3
pio run -t upload -e esp32s3
pio device monitor -b 115200
```
### Continuous integration
Every pull request and every push to `main` runs [GitHub Actions](.github/workflows/ci.yml):
* the host tests in `test/host/` (fan speed arbitration, auto / manual mode commands, swipe detection, performance screen figures and values, Wi-Fi signal level, night mode window, screen texts in all languages, the remote client's MQTT feed guard, the bridge's state cache; they run on a PC, no hardware);
* a firmware build in both modes (bridge and remote client), using the placeholder values of `src/secrets_template.h`. RAM and flash usage are shown in the run summary;
* repository checks (`scripts/ci/repo_checks.sh`): the version in `src/version.h` matches the top entry of `CHANGELOG.md`, no `secrets.h` is committed, and the Home Assistant files in `docs/haconfig` are valid YAML.

The firmware built for a pull request can be downloaded from the run's artifacts (`firmware-bridge-…` / `firmware-client-…`, kept 14 days). It contains the placeholder Wi-Fi and MQTT settings, so it will not connect as-is: build with your own `secrets.h` for real use.

That's it ! Check further below for the mounting bracket to install it on the wall and options for dimming the screen (Rev 3 requires hardware changes, Rev 4 works out of the box)

## Physical Mounting on the wall

> [!IMPORTANT] 
> When printing the decorating frame, consider scaling it up to 100.2% along the X and Y axis. This is already modified in the 3mf file. Otherwise it's a little bit tight to
> install and you could damage the screen when putting it on or off (the edges crack easily)

The mounting consists of 3 main part : two oversized (150%) Garmin style mount (male and female) and a decorative frame fixed by friction fit (to be improved)
There are also 4 spacers which I couldn't print in one block with the rest.

### Exploded View
<img width="630" height="427" alt="Screenshot 2025-10-13 at 21 13 38" src="https://github.com/user-attachments/assets/bc6cec2d-78e7-4756-b521-b968adbb318a" />
<img width="616" height="444" alt="Screenshot 2025-10-13 at 21 13 54" src="https://github.com/user-attachments/assets/d7627883-ff95-4f8a-a9a3-e4513db0246c" />



### Partially installed View
<img width="401" height="505" alt="Screenshot 2025-10-13 at 21 03 39" src="https://github.com/user-attachments/assets/d05f1e82-8608-4693-9c84-68b03b4bfe2a" />
<img width="452" height="532" alt="Screenshot 2025-10-13 at 21 04 36" src="https://github.com/user-attachments/assets/c397266f-36fe-41c8-ada1-e499f48246b9" />
<img width="406" height="470" alt="Screenshot 2025-10-13 at 21 04 50" src="https://github.com/user-attachments/assets/19eaab50-7157-47e3-8a91-93aab00d5241" />
<img width="462" height="487" alt="Screenshot 2025-10-13 at 21 05 23" src="https://github.com/user-attachments/assets/361ac999-a9c5-406a-a605-eae045d39541" />

It will fit into the existing standard junction box (Swiss size, 81mm diam / 57mm in between mounting screws, 4 sides).
Fusion files are included as well as ready to print 3mf files with a Bambulab profile

## Other option : as a remote client
Remote Client mode doesn't require direct connection to the ComfoAir CAN bus and can be set anywhere as long as there's a MQTT bridge. The display can be powered directly via a USB-C to USB-A cable. I have created a Desktop mount for that purpose.

If you are using a straight cable, you can use the alternative decorative frame - if you want to hide the cable in the back, you will need to use a 180° USB-C to USB-A cable.


<img width="674" height="464" alt="Screenshot 2025-10-26 at 16 32 19" src="https://github.com/user-attachments/assets/dc0fef3b-23fa-43eb-ba84-8d1efe282fe5" />

## Other option : as a pure MQTT bridge

One could use this touch screen device as a pure MQTT bridge, but my recommendation is to use this product instead (from Waveshare as well) :  https://www.waveshare.com/esp32-s3-rs485-can.htm (19$).

This has several benefits over the touch screen device :  
        1. 15$ cheaper  
        2. no power button which means it boots back up automatically in case of interruption of power  
        3. more energy efficient since no screen, which means less strain on the ComfoAir unit  
        4. it has an external antenna port available - for when the wifi coverage is not optimal   

The current firmware is fully compatible: simply set the Remote Client mode to false in secrets.h and disable the night time modes and dimming features. The firmware will automatically detect the board type (Touch LCD Rev 3, Touch LCD Rev 4, or RS485-CAN) and adjust pins and features accordingly — a single firmware binary works across all three hardware variants.

### Version 2 of the packaging ###
To install it: Pop out the board from the DIN case, remove the LED in the middle, and lower the two other LED untill they are 20mm above the PCB.  
Get a RJ45 Terminal Block 8P Connector Ethernet Rj45 Male Female To 8 Pin from Aliexpress: https://a.aliexpress.com/_EIlz7ko  
Install an external antenna in the mounting hole and plug into the board  
Connect wires from the RJ45 to the board, starting from the right side (pin 1 to 4) : CANL, CANH, GND, VCC:  

<img width="400"  src="https://github.com/user-attachments/assets/519f91d7-6628-4846-a235-c883f4311f65"  />  

<img width="300"  src="https://github.com/user-attachments/assets/ba1bb092-00bc-405b-8ed2-6522ef8efe5b"  />  


It is then ready to be plugged into the ComfoAir using a RJ45 cable and the ComfoNet port (the RJ45 is not for ethernet). I would advise to double check the connection to not short anything.

## Features and logic
### Time Management
Time is fetched from NTP servers. The timezone can be setup in secrets.h : follow the instructions in there to get your correct timezone. 

When used in direct mode, it fetches the time of the MVHR, compares it to the NTP server and sync it if needed. Be aware I have tested this setup currently in CET and not yet in CEST. We know the MVHR is handling its own Summer Time /Winter Time change so we'll have to see what's the outcome in April and adjust if needed.

### Top bar
The top bar of the main screen shows the time and date, the Wi-Fi icon and the filter warning. The Wi-Fi icon shows the signal strength: the dot and 1, 2 or 3 arcs are lit at -80, -70 and -60 dBm or better (checked every 5 seconds, with 3 dB of margin before it drops a step, so it does not flicker at a boundary). While Wi-Fi is not connected, the dot and the arcs are all dim.

### Filter and other Sensor Data
Filter and sensor data are fetched using the CAN command directly (so we don't rely on a MQTT broker which could fail - we keep MQTT only for HA integration and associated usage from a mobile device)
A warning icon appears if the filters needs to be changed within 21 days. This can be changed in secrets.h through WARNING_THRESHOLD_DAYS value

### Controls
Controls are interacting via CAN command directly as well. They are limited for now to : Fan Increase, Fan Decrease, Boost (20min increments) and Change of Temperature profile (NORMAL, COOL, WARM). To access any other advanced features, one would need to go to the MVHR itself. The [settings screen](#settings-screen) has a brightness slider; other controls (bypass, etc.) may follow later, but those first basic controls are reflecting my usage of the unit thus far. 
> [!NOTE]
>Note that the Boost function by 20min increments is on the esp32 side only and we're not using the logic from the ComfoAir which has some limitations. Essentially, it set the fan >speed on 3 for a period of time define by how many times one presses the Boost button. The boost button can be pressed at any time to increase the current count by 20min (capped at 99 min). 
>Pressing any other fan control interrupts the Boost mode and timer.

Here's an example in boost mode with the timer just started at 20min.

<img width="300" alt="Screenshot 2025-11-01 at 20 25 42" src="https://github.com/user-attachments/assets/8b3d8986-1d7d-4480-a682-edb0600a9527" />


Additional automation should be done through Home Assistant (such as changing fan speed depending on sensor data, time of the day, etc)

### Performance screen
The pages are MAIN → PERFORMANCE → SETTINGS: swipe left for the next page, swipe right for the previous one (no wrap-around). The three dots under the fan (main screen) and at the top right (the other pages) show which page is open.

* **Two fan cards**, SUPPLY (cyan) and EXTRACT (yellow): a gauge with the fan duty, the air flow in m3/h, the duty in % and the fan speed in rpm.
* **Nine tiles:**

| Tile | What it shows |
| --- | --- |
| CONSUMPTION | Power drawn by the unit (W) |
| SPECIFIC POWER | Power divided by the mean of supply and extract flow (Wh/m3). Needs at least 10 m3/h |
| FLOW BALANCE | How much more air is supplied than extracted (%), negative when more is extracted. Needs at least 10 m3/h on both fans |
| BYPASS | How far the bypass is open (%) |
| HEAT RECOVERY | How far the supply air is warmed from the outdoor towards the extract air temperature (%). Needs at least 3 °C between extract and outdoor air |
| SUPPLY AIR TEMP. | Supply air temperature, after the post heater |
| AVOIDED HEAT. | Heating power the unit saves now by recovering heat (W) |
| USED / YEAR | Electricity used by the unit this year (kWh) |
| AVOIDED / YEAR | Heating energy saved by heat recovery this year (kWh) |

* A value shows `--` until the unit has reported it (or while the figure is not meaningful, see the table). The values are updated at most once a second.
* A swipe, or a slow horizontal drag, that starts on minus, plus, BOOST, the mode button or the temperature profile never presses it. A drag on the brightness panel never changes the page.
* The screen goes back to the main page after 60 seconds without a touch, and when night mode switches it off.
* The page slides in; on Rev 3 boards with dimming it changes at once, because the slide would make the software PWM backlight flicker.
* It works on a screen wired to the unit and in remote client mode. In remote client mode the values come from the bridge's MQTT topics (`supply_fan_duty`, `exhaust_fan_duty`, `supply_fan_flow`, `exhaust_fan_flow`, `supply_fan_speed`, `exhaust_fan_speed`, `power_consumption_current`, `bypass_state`, `post_heater_temp_after`, `extract_air_temp`, `outdoor_air_temp`, `ah_actual`, `power_consumption_ytd`, `ah_ytd`). From bridge v1.7.0 on, `bypass_state`, `power_consumption_ytd` and `ah_ytd` are retained and requested from the unit every 10 minutes, so they show right after boot.
* From v1.9.0 on, a remote client receives these topics only while the PERFORMANCE page is shown (they come several times a second and the main screen does not need them). On opening the page, and after a reconnect while it is shown, the client sends `comfoair/commands/publish_performance` and the bridge publishes the values it knows at once (nothing is sent to the unit); the tiles show `--` until they arrive. With a bridge older than v1.9.0 nothing answers: the tiles fill as the values change at the unit, bypass and the two yearly figures at once (retained). Extract and outdoor temperature come through the main screen's topics all the time.

### Settings screen
The third page, swipe left from PERFORMANCE.

* **Brightness slider** (only with dimming enabled, see [Dimming the screen](#dimming-the-screen)): 5 % to 100 %, applied while dragging, saved when the finger is lifted and kept across restarts. With dimming switched off the panel shows OFF.
* **NIGHT MODE panel** (see [Night Mode](#night-mode)): an on/off switch and the times the screen is off, SCREEN OFF FROM and UNTIL, each with a minus and a plus button. A tap steps 30 minutes (23:30 wraps to 00:00 and back); a step skips the time that would make both equal. With night mode off, or with `NTM_PERMANENT true` in `secrets.h` (the times do not apply), the times are dimmed and their buttons do nothing. Changes apply at once and are saved 3 seconds after the last tap.
* **DEVICE panel**: firmware version and mode (bridge or remote client), IP address, Wi-Fi signal strength in dBm, and whether MQTT is connected. Updated every 5 seconds. The button in its title line shows the screen language (e.g. ENGLISH); a tap moves to the next one, see [Languages](#languages).

### Languages
The touch screen shows its texts in English, German, French, Italian, Dutch or Spanish.

* **Choosing:** tap the language button in the title line of the DEVICE panel on the [settings screen](#settings-screen); each tap moves to the next language (ENGLISH, DEUTSCH, FRANÇAIS, ITALIANO, NEDERLANDS, ESPAÑOL, then ENGLISH again) and all screens change at once. `UI_LANGUAGE` in `secrets.h` (`"en"`, `"de"`, `"fr"`, `"it"`, `"nl"` or `"es"`) is the starting value. Once the button has been used, the screen's choice wins and is kept across restarts. Without `UI_LANGUAGE` the screen starts in English. Each display keeps its own setting.
* **Words:** the terms follow Zehnder's own manuals and unit display (ComfoAir Q user manuals, ComfoSense C manual), so the screen uses the same words as the unit. The BOOST button reads BOOST in every language. Where a tile is too narrow for the full term, it is shortened with a dot, as Zehnder does on its own display (e.g. WÄRMERÜCKG., AVOIDED HEAT.).
* **Only the screen:** MQTT topics, command names and Home Assistant entities stay in English and did not change.
* **Known weak spots:** the Dutch words come from Zehnder's Belgian edition, the Spanish words from the 2016 edition. There is no Portuguese, because no Zehnder document in Portuguese was found. Corrections are welcome (open an issue).

<table>
  <tr>
    <td align="center"><img src="docs/images/screen-performance-de.png" width="200" alt="Performance screen in German"><br>Deutsch</td>
    <td align="center"><img src="docs/images/screen-settings-fr.png" width="200" alt="Settings screen in French"><br>Français</td>
    <td align="center"><img src="docs/images/screen-main-it.png" width="200" alt="Main screen in Italian"><br>Italiano</td>
  </tr>
  <tr>
    <td align="center"><img src="docs/images/screen-performance-nl.png" width="200" alt="Performance screen in Dutch"><br>Nederlands</td>
    <td align="center"><img src="docs/images/screen-settings-es.png" width="200" alt="Settings screen in Spanish"><br>Español</td>
    <td></td>
  </tr>
</table>

### Auto and manual mode
The unit has two modes, the same as on the ComfoSense C:

* **AUTO**: the unit follows its own schedule. A speed set by hand (minus, plus, BOOST, Home Assistant) is temporary: the unit goes back to the schedule by itself, after 2 hours by default.
* **MANUAL**: a speed set by hand stays until it is changed again.

The button at the top left of the screen shows the mode and a press switches to the other one:

| Button | The unit reports (`comfoair/ventilation_mode`) | A press sends |
| --- | --- | --- |
| **AUTO** (yellow) | `auto` | `manual` |
| **MANUAL** (dark) | `manual` | `auto`: back to the schedule, a speed set by hand is dropped |
| **MODE** (dark) | nothing yet (first seconds after boot) | `auto` |

The unit reports two different things, and only the first one is the mode:

| Topic | CAN | Values | What it is |
| --- | --- | --- | --- |
| `comfoair/ventilation_mode` | PDO 56 | `auto`, `manual` | **The mode.** The button and the check of `auto` / `manual` commands use this |
| `comfoair/operating_mode` | PDO 49 | `auto`, `limited_manual`, `unlimited_manual`, `boost`, `away` | The speed timer that is running. `auto` = none, the unit follows its schedule. `limited_manual` = a speed set by hand, **in auto mode and in manual mode** |

Up to the first builds of v1.6.0 the button read the mode from `operating_mode`. With a speed set by hand the unit reports `limited_manual` there in both modes, so MANUAL pressed on the ComfoSense C was not shown, and MANUAL pressed on the screen fell back to AUTO although the unit had accepted it.

* **Minus, plus and BOOST never change the mode.** In AUTO they set a temporary speed, in MANUAL a lasting one.
* **To drop a temporary speed in AUTO before its 2 hours are over:** press the button twice (MANUAL, then AUTO).
* **BOOST from the schedule returns to the schedule.** When a boost that was started in AUTO without a temporary speed runs out, the screen sends `auto` instead of a speed. In every other case it returns to the previous speed, as before.
* **Switching to AUTO during a boost ends the boost.** Switching to MANUAL keeps it.
* **The button shows the unit's mode, not the last press.** A press is shown at once. For about 4 seconds the screen ignores a report that says the opposite (it is the mode from before the press); after that it shows whatever the unit last reported. A mode change made at the unit, at the ComfoSense C or from Home Assistant is followed. While the unit runs its own boost or away timer the button keeps its look.

#### What the bridge sends, and how it checks
Both modes are timers of the unit's schedule function (sources: [aiocomfoconnect](https://github.com/michaelarnauts/aiocomfoconnect) `set_mode()`, `docs/PROTOCOL-RMI.md` and `docs/PROTOCOL-PDO.md`):

| Command | CAN (RMI) | Meaning |
| --- | --- | --- |
| `manual` | `84 15 08 01 00000000 01000000 01` | start the manual mode timer |
| `auto` | `85 15 08 01`, then 300 ms later `85 15 01 01` | cancel the manual mode timer, then cancel the speed set by hand |
| `ventilation_level_N` | `84 15 01 01 00000000 01000000 0N` | speed set by hand |

The order of the two `auto` frames follows aiocomfoconnect: leaving manual mode can leave a temporary speed running, which only the second frame removes. Before v1.6.0 they were sent the other way round and without a pause.

After `auto` or `manual` (from the button, `comfoair/commands/auto`, `comfoair/commands/manual` or `set_mode`) the bridge asks the unit for both values 1.5 seconds later, once more if an answer is missing, and decides after 3 seconds:

* `manual` is confirmed when the unit reports ventilation mode `manual`. It is sent again only when the unit reports ventilation mode `auto` after being asked. The speed timer says nothing about it.
* `auto` is confirmed when the unit reports ventilation mode `auto` and speed timer `auto`. It is sent again when, after being asked, the unit still reports ventilation mode `manual` or a speed set by hand.
* A unit that never reports its ventilation mode is judged on the speed timer alone (`unlimited_manual` confirms `manual`, `auto` confirms `auto`), and `manual` is then never sent again.

| Log line | Meaning |
| --- | --- |
| `Switching MVHR to auto mode` | The command was started |
| `MVHR answered command seq=1: ok (...)` | The unit's reply to a command frame. `ERROR` means the unit refused it |
| `MVHR ventilation mode -> manual` | The unit reported a new mode (PDO 56). One such line must appear a few seconds after boot |
| `MVHR operating mode -> limited_manual` | The unit reported a new speed timer (PDO 49) |
| `Auto mode confirmed by MVHR` / `Manual mode confirmed by MVHR` | The unit is in the requested mode |
| `MVHR still reports mode manual, speed timer limited_manual - expected auto, re-sending (1/2)` | The unit did not change mode; the command is sent again, at most twice |
| `MVHR still reports mode ... after 2 re-sends of auto - giving up` | The unit keeps its mode |
| `MVHR did not report its mode after the manual command - not re-sending` | An answer needed to judge is missing, so nothing is forced. With `(this unit never reported its ventilation mode, PDO 56)` the unit does not send that value at all |
| `MVHR reports speed timer boost after the auto command (a timer is running at the unit) - not re-sending` | A boost or away timer of the unit is running |
| `Node 0x.. sent a command to the MVHR - checking the mode` | Another device on the bus (ComfoSense C) sent a command to the unit; the bridge asks the unit for its mode 1.5 seconds later (at most once every 5 seconds) |

A speed command that arrives while `auto` is still being checked ends that check: the newer command wins. `auto` and `boost_*` in turn drop a speed command that is still waiting for its confirmation. The rules live in `src/comfoair/mode_command.h` and are tested on a PC:
```shell
g++ -std=c++11 -Wall -Wextra -o /tmp/mode_test test/host/mode_command_test.cpp && /tmp/mode_test
```

Before v1.6.0 `unlimited_manual` was cut to `unlimited_manu`, a boost or away timer was reported as unlimited manual, and the ventilation mode was published under a wrong name (`comfoair/frost_protection_unbalance`, values `255` and `1`).

The bridge asks the unit for both values at boot, 1.5 seconds after every speed or mode command, after every change of the speed or the speed timer at the unit, after a command from another device on the bus, and every 10 minutes.

In remote client mode:
* The bridge must run v1.6.0 or later. It retains `comfoair/ventilation_mode` and `comfoair/operating_mode` (so the screen knows the mode right after boot). With a bridge that does not publish `ventilation_mode` the button still sends its command and falls back to `operating_mode` for what it shows, with the error described above.
* A speed button pressed right after switching to AUTO is sent 3.5 seconds after that press. Returning to the schedule usually changes the speed at the unit, and the bridge ignores MQTT speed commands for 2 seconds after such a change (see below).

### Fan speed: the unit always wins
The ventilation unit is the authority on the fan speed. "The unit" means the MVHR itself, its display, its own schedule and any Zehnder controller on the bus (ComfoSense C). Everything that reaches the bridge over MQTT (Home Assistant, the touch screen in remote client mode) is the other side. When the two disagree, the unit wins:

* **What the bridge reports is what the unit said.** `comfoair/fan_speed` is only published from data frames sent by the unit. Request frames from other devices on the bus (a ComfoSense C sends them, with the same CAN ID as the unit's answer but no data) are ignored; before v1.5.3 they were decoded as speed `0`.
* **The bridge asks instead of assuming.** The unit only broadcasts its fan speed when it changes, so the bridge requests it 1.5 seconds after every speed command and every 10 minutes.
* **A speed command is re-sent only when the unit says it did not get it.** If, after that request, the unit reports it is still at the speed it had before the command, the command is sent again (at most twice). If the unit reports any other speed, someone changed it at the unit: the pending command is dropped. If the unit reports nothing, nothing is re-sent.
* **After a change made at the unit, MQTT speed commands are ignored for 2 seconds.** This stops Home Assistant from echoing the unit's own change back as a command (which would turn a schedule step, `auto` or the end of a boost into a manual override), and stops a late echo from reverting a second quick change made at the unit.
* **Echoes of the bridge's own commands are ignored**, as before: a request for the speed the unit is already at, within 2 seconds of a command.

When a command is ignored or cannot be confirmed, the bridge publishes the unit's real speed again so a remote touch screen drops the value it was showing.

The OTA log shows what happened and why:

| Log line | Meaning |
| --- | --- |
| `MVHR fan speed 1 -> 0 (id=... len=... data0=...)` | The unit reported a new speed, with the CAN frame that carried it |
| `Speed 0 confirmed by MVHR` | A command reached the unit |
| `MVHR reports it is still at speed 1, expected 0 - re-sending (1/2)` | The command was lost and is sent again |
| `MVHR still at speed 1 after 2 re-sends - giving up` | The unit refuses the speed (for example a boost is running on the unit) |
| `MVHR did not report its speed after the command - not re-sending` | No answer from the unit, so nothing is forced |
| `Speed changed at the unit to 2 - unit wins, pending command dropped` | Someone changed the speed at the unit while a command was pending |
| `Speed changed at the unit to 2 - MQTT speed commands ignored for 2000 ms` | A change made at the unit |
| `Ignored - speed was changed at the unit ... (unit wins)` | An MQTT speed command arrived right after a change at the unit |
| `Echo ignored - MVHR already at speed 2` | Echo of the bridge's own command |
| `Ignored non-data frame for PDO 65` | A request frame from another device on the bus was skipped |
| `CAN TX failed - command frame(s) not queued` | The command could not be handed to the CAN driver |
| `[TWAI] Frame 0x... refused by the driver: ...` followed by `[TWAI] status (...)` | The CAN driver is not running or its queue is full; the status line shows its state and error counters |
| `[TWAI] N frame(s) not transmitted (lost arbitration or bus error)` | Frames are sent once; these were lost on a busy bus. Commands are checked against the unit and re-sent, polls are repeated once |
| `[TWAI] BUS OFF - starting recovery` / `[TWAI] Bus recovered - driver restarted` | The CAN controller left the bus after too many errors and came back by itself |

The rules live in `src/comfoair/fan_speed_arbiter.h` and are tested on a PC, without hardware:
```shell
g++ -std=c++11 -Wall -Wextra -o /tmp/arbiter_test test/host/fan_speed_arbiter_test.cpp && /tmp/arbiter_test
```

### Dimming the screen

Dimming allows you to reduce the screen brightness to a comfortable level. It can be enabled in `secrets.h` by switching the DIMMING flag to true: `#define DIMMING true`

The brightness at boot is `DIMMING_DEFAULT_BRIGHTNESS` in `secrets.h` until the slider on the [settings screen](#settings-screen) has been used: from then on the value saved by the slider takes precedence. The slider goes from 5 % to 100 %, so the screen cannot be made too dark to find it again by mistake; a lower value saved by an earlier version is raised to 5 % at boot. `DIMMING_DEFAULT_BRIGHTNESS` is used as written, also below 5 % (the template has 0, the darkest setting, still lit): the slider then shows that value with the knob at the left end until it is touched.

#### Rev 4 — No hardware modification needed
> [!NOTE]
> Rev 4 boards include a CH32V003 RISC-V microcontroller that provides native hardware PWM for backlight control. Simply enable the dimming flag in `secrets.h` and the firmware handles everything automatically. The brightness range is smooth and flicker-free across the whole range.

#### Rev 3 — Hardware modification required
> [!IMPORTANT] 
> On Rev 3 boards, dimming requires hardware modifications by adding a size 0402 100k resistor in the R36 location and putting a 0R resistor in R40 location.
> Those are really tiny resistors which might be challenging without a microscope. More details on the location in the two pictures below.
>
> The firmware uses software PWM at 60Hz through the TCA9554 I/O expander (EXIO5) to drive the AP3032 backlight controller's FB pin.

> [!NOTE]
> The schematics from Waveshare shows few things which I think are not correct. 
> 1. It shows this can be controlled via a PWM from GPIO42. Tracing it physically, I can confirm that my board which is a v3.0 uses EXIO5 instead just like v1 and v2.
> 2.  The datasheet from the AP3032 even suggest a 10k/100nF RC low pass filter but they are using a much higher frequency (25kHz) which might not work with the I2C expander - or would impact the performance of the whole system. We are running the PWM at 60Hz in our case and 0R actually works. I've tried higher values, up to 220k but this was not very successful.
> 
> Confirmed by Waveshare in the following issue: https://github.com/waveshareteam/ESP32-display-support/issues/30
> 1. Rev 4 of this board now includes a dedicated chip (CH32V003) to handle the dimming — no more resistor to solder
> 2. On Rev 3, reducing R36 to 68k might help with the range of brightness (not tested yet)


**High level view (Rev 3 only)**  

![ESP32-S3-LCD-4-details-intro](https://github.com/user-attachments/assets/a9e630cc-98de-408f-b94d-9fdce430dc17)




**Detailed location for installing new resistors (Rev 3 only)**  

<img width="806" height="605" alt="R40_R36_location" src="https://github.com/user-attachments/assets/a0437215-9b4b-4e60-8c90-fb25a2a443de" />


### Night Mode

There's a feature to shutdown the screen during the night (or any given window).
During that window, the screen can come back to life with a simple tap and will remain on for 30s (`NTM_WAKE_DURATION_SEC`).
This mode is not linked to the dimming feature and can be used without hardware modification on both Rev 3 and Rev 4.

* **On the screen:** the NIGHT MODE panel on the [settings screen](#settings-screen) switches it on and off and sets the start and end time, in steps of 30 minutes. The window runs from the start time to the end time (22:00 until 06:00 = off from 22:00 to 05:59; 22:30 until 06:30 = off from 22:30 to 06:29). Changes apply at once; switching it on, or moving the times, while the current time is inside the window does not blank the screen under your finger: it stays on for the wake time and then goes off.
* **In `secrets.h`:** `NTM_ENABLED`, `NTM_START_HOUR` and `NTM_END_HOUR` (whole hours) are the values used until the panel has been used. From then on the values set on the screen (kept across restarts) take precedence. `NTM_PERMANENT` (screen always off, a tap wakes it) and `NTM_WAKE_DURATION_SEC` are set in `secrets.h` only.
* Each display keeps its own setting (a screen wired to the unit and a remote client alike).

### Remote Client Mode

This mode can be enabled in secrets.h. When set to true, the device is no longer a MQTT bridge but requires another MQTT bridge and MQTT broker (check the repo mentionned at the beginning).
The benefit is the device doesn't have to be hooked up to the Comfonet and can be installed anywhere in the house, as a secondary controller.
The diagram below illustrates the architecture of the two modes

<img width="800" alt="image" src="https://github.com/user-attachments/assets/d15e320c-76d2-4e3e-8ec3-89ae38b1aeb1" />

#### Staying in step with the unit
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



### Power
I have found in a service manual that the Comfonet can deliver 12V at up to 400mA which is 4.8W
Our device consumes at best 1.2W (5V at 230mA measured at full brightness on Rev 3) which means it can be connected directly in place of the ComfoSense C67.
At minimum brightness I'm operating at, I have measured 5V at 110mA which is 0.55W. Rev 4 has similar power characteristics thanks to the same AP3032 backlight driver.

<img width="902" height="309" alt="Screenshot 2025-10-11 at 14 16 59" src="https://github.com/user-attachments/assets/860e895b-08bd-40b6-a3f8-3b2253ed920b" />
(source: https://zehnderamerica.com/resources/comfoair-q-installer-manual/)
Another manual mentions 150mA max which means 1.8W and is a bit close to the limit but would still work,especially with the screen dimmed

<img width="696" height="116" alt="image" src="https://github.com/user-attachments/assets/8721c505-c25d-41b7-895a-ea2db5fcfd09" />
(source: https://www.phstore.co.uk/PDF/Zehnder/Install_Manual_ComfoAir_Q.pdf)

Testing live, I was able to power the Waveshare at full brightness and existing ComfoSense at once.
I have not tested the case if more devices than that are connected to it (sensors, other modules).

### OTA Serial Display

Adding the following includes in a cpp file allows any serial output coming out of it to also be displayed in the web interface, also used for OTA updated. 

``` cpp
#include "../serial_logger.h"
#define Serial LogSerial 
```

There's also an added feature to remotely soft reset the device.
<img width="400" src="https://github.com/user-attachments/assets/0d147cff-d914-4e40-a085-106e00a5769a" />




## Advanced explanations and troubleshooting I went through

### Display & Touch
Getting something displayed on those Waveshare devices was extremly challenging : 
1. There's no examples using PlatformIO configuration, only Arduino ones 
2. The documentation exists, but one has to dig through it thoroughly at hardware level in order to get the accurate information and in some cases below it's simply incorrect.

#### Rev 3 — TCA9554 I/O Expander
The LCD screen is driven via I/O extender using a TCA9554 chip from TI. Looking at the schematic we can see that the Pin A0, A1 and A2 are at ground. From TI documentation of the chip we can deduct that the address is 0x20 (0x2Y where Y is the Hex conversion of A2/A1/A0 which in our case is 0b000)

<img width="527" height="275" alt="Screenshot 2025-10-09 095513" src="https://github.com/user-attachments/assets/e492b7da-d0ac-4080-be31-0fbfc6d7e133" />

#### Rev 4 — CH32V003 RISC-V MCU
Rev 4 replaces the TCA9554 with a CH32V003F4U6 RISC-V microcontroller at I2C address 0x24. This chip manages GPIO, hardware PWM for backlight, battery ADC and interrupt handling. The register map is different from the TCA9554 (output register at 0x02, direction at 0x03 with inverted sense). The firmware automatically handles these differences.

The GT911 touch controller on Rev 4 has no OTP (One-Time Programmable) configuration — the firmware writes the 480×480 resolution and touch parameters to the GT911 at every boot. Rev 3 boards have OTP-programmed GT911 chips that work out of the box. The display uses LVGL-based 180° rotation on Rev 4 (hardware rotation causes rendering artifacts with partial updates).

#### Pin Configuration (both revisions)



The schematics also displays a table with all the PINs which is different from the generic one on the Wiki page: https://files.waveshare.com/wiki/ESP32-S3-Touch-LCD-4/ESP32-S3-Touch-LCD-4_V3.0.pdf
I have used the working Arduino examples as a reference as some PINs are not referenced correctly in the schematics nor in the Wiki Page (GX Pins seems correct but RX and BX are not) and this has caused me a lot of headaches.

The RGB panel pin assignments are identical between Rev 3 and Rev 4. The key differences are in I2C, CAN and touch pin routing — the firmware's `board_config.h` handles this automatically via runtime detection.


```cpp Arduino_DataBus *bus = new Arduino_SWSPI(
    GFX_NOT_DEFINED /* DC */, 42 /* CS */,
    2 /* SCK */, 1 /* MOSI */, GFX_NOT_DEFINED /* MISO */);

Arduino_ESP32RGBPanel *rgbpanel = new Arduino_ESP32RGBPanel(
    40 /* DE */, 39 /* VSYNC */, 38 /* HSYNC */, 41 /* PCLK */,
    46 /* R0 */, 3 /* R1 */, 8 /* R2 */, 18 /* R3 */, 17 /* R4 */,
    14 /* G0 */, 13 /* G1 */, 12 /* G2 */, 11 /* G3 */, 10 /* G4 */, 9 /* G5 */,
    5 /* B0 */, 45 /* B1 */, 48 /* B2 */, 47 /* B3 */, 21 /* B4 */,
    1 /* hsync_polarity */, 10 /* hsync_front_porch */, 8 /* hsync_pulse_width */, 50 /* hsync_back_porch */,
    1 /* vsync_polarity */, 10 /* vsync_front_porch */, 8 /* vsync_pulse_width */, 20 /* vsync_back_porch */);
 ```

If you have a different version, you would need to double check those items and adjust main.cpp if necessary. Note that the firmware's `board_config.h` handles pin differences between Rev 3 (TCA9554 @ 0x20, I2C SDA=15/SCL=7) and Rev 4 (CH32V003 @ 0x24, I2C SDA=15/SCL=7, CAN TX=6/RX=0) automatically.

From a refreshing of sensor data and dropdown menu, only this exact pattern works and make the display refresh the screen properly (What I've called "Strategy 5" in the code - after trying 4 other different ways)

```cpp
// 1. Set the text
lv_label_set_text(GUI_Label__screen__time, new_text);

// 2. Request display refresh (calls lv_refr_now())
GUI_request_display_refresh();

// 3. Invalidate the objects
lv_obj_invalidate(GUI_Label__screen__time);
```
Same principle applies for the dropdown menu with associated events (VALUE_CHANGED, READY)


### CAN drivers
One must use the default TWAI drivers for CAN communication. Beside the baud rate and PINS, the default general configuration needs to be changed to the following
```cpp
    twai_general_config_t g_config = {
        .mode = TWAI_MODE_NORMAL,
        .tx_io = TX_GPIO_NUM,
        .rx_io = RX_GPIO_NUM,
        .clkout_io = (gpio_num_t)TWAI_IO_UNUSED,
        .bus_off_io = (gpio_num_t)TWAI_IO_UNUSED,
        .tx_queue_len = 32,
        .rx_queue_len = 32,
        .alerts_enabled = TWAI_ALERT_RX_DATA | TWAI_ALERT_TX_SUCCESS | TWAI_ALERT_TX_FAILED | TWAI_ALERT_BUS_OFF,
        .clkout_divider = 0
 ```

Changing the queue length is key: not changing it results in the driver splitting the CAN frames with a delay. This results in the frame not being read by the ComfoAir unit on top of making the display being very unresponsive
 
## SIT : ComfoAir emulation (One way)
Testing is crucial for the CAN integration and since I didn't feel like debugging in the attic, nor hooking up and playing directly with the MVHR, I'm using a USB to CAN analyzer together with the CAN Utils suite on a VM.
I've recorded a serie of steps (Fan speed 0->3; Temp Heat->Cool->Normal) and playing it back. Additionnally, the recording also capture sensor data from the ComfoAir which I can feed back into the ESP32.

Here's how to set that up:
1. Install CAN utils on the VM:
```shell
sudo apt update
sudo apt install can-utils
```


Plug your USB to CAN device into your laptop and make sure it is passed to the VM

Identify the CAN Interface: In the Linux terminal, list the network interfaces to see if your CAN device is recognized. It will likely appear as can0.
```shell
ip link show
```

Configure and Bring Up the CAN Interface: You'll need to set the bitrate for your CAN bus. For example, for a 50kbps bus:
```shell
sudo ip link set can0 type can bitrate 50000
sudo ip link set can0 up
ip -details link show can0
```
Interface should be up

Send one CAN Signal (in that case the temperature extracted - e.g inside temperature)
```shell
cansend can0 00448041#E100
```

Capture CAN Signals from the MVHR: Use the candump command to capture CAN traffic and save it to a log file.
```shell
candump can0 -l 
```

Replay CAN Signals: Use the canplayer command to replay the captured signals from the log file.
```shell
canplayer -v -I candump-2025-10-14_163157.log can0=can0
```




## MQTT commands to interact with the ventilation unit (copy / paste from repo mentionned at the top)
This software publishes lots of values to the MQTT broker (nearly 40 in total), but it is also subscribed to the configured MQTT broker listening for the following topics being published below the `${MQTT_PREFIX}/commands/${KEY}` path, the available commands (${KEY} value) being :

  * ventilation_level_0
  * ventilation_level_1
  * ventilation_level_2
  * ventilation_level_3
  * boost_10_min
  * boost_20_min
  * boost_30_min
  * boost_60_min
  * boost_end
  * auto
  * manual
  * bypass_activate_1h
  * bypass_deactivate_1h
  * bypass_auto
  * ventilation_supply_only
  * ventilation_supply_only_reset
  * ventilation_extract_only
  * ventilation_extract_only_reset
  * ventilation_balance
  * temp_profile_normal
  * temp_profile_cool
  * temp_profile_warm
  * publish_performance (from v1.9.0: publishes the PERFORMANCE page's 12 values the bridge knows, at once; sent by a remote client when the page is opened; nothing is sent to the unit)

These topics (ie. "comfoair/commands/ventilation_level_3") need no payload to be acted on. There are two additional topics with take a payload as a parameter, namely :
  * ventilation_level : accepts the strings `0` or `1`, `2`, `3` as values, used to set the desired fan speed level (would be equivalent to the "ventilation_level_?" above). This is the topic used by the Home Assistant `select` entity; any other payload is ignored
  * set_mode : which accepts `auto` or `manual` as payload, and would be equivalent to the "auto" and "manual" above

You may use any visual MQTT client of your choice (ie [MQTT Explorer](http://mqtt-explorer.com/)) to see the topics and values being set, and to debug your HA config, if it does not work the first time.


## Home Assistant basic configuration

Head over to the "docs/haconfig" directory in this project and have a look into the "mqtt.yaml" file. For the Home Assistant MQTT integration to automatically have entities created for topics, they need to be published under the Home Assistant topic root in MQTT, and the "data" topics to have associated "status" topics, which this project does not provide.

The way around it is to manually define the new sensors for each of the new MQTT topics, which is what the "mqtt.yaml" file is for. Put the file in the HA configuration directory and make sure the file is loaded up from "configuration.yaml" as below :
```yaml
mqtt: !include mqtt.yaml
```

After reloading your YAML files you may use HA "Developer Tools" to search for the new sensors (a MQTT entity named "MVHR Exhaust Fan Speed" for MQTT topic "comfoair/exhaust_fan_speed" will have a sensor named "sensor.mvhr_exhaust_fan_speed" created).

File "templates.yaml" is also provided with this project with a few of the sensors having human-readable versions by using templates, so for example, you can use the sensor that reports fan speeds such as "Speed 2 (Default)" instead of just a "2". You may need to either load the "templates.yaml" file from "configuration.yaml" or add the file's contents to your existing templates config file :
```yaml
mqtt: !include templates.yaml
```

## Home Assistant advanced configuration

### Setting ventilation speed from Home Assistant GUI
The "mqtt.yaml" file defines a `select` entity for the ventilation speed :
```yaml
select:
-   name: "MVHR Ventilation Speed"
    command_topic: "comfoair/commands/ventilation_level"
    state_topic: "comfoair/fan_speed"
    options: ["0", "1", "2", "3"]
    icon: mdi:fan
```

This creates "select.mvhr_ventilation_speed". Add it as any other entity to a Lovelace card in the GUI, and use the `select.select_option` action on it from your own automations (night mode, CO2, etc).

The entity always shows the speed reported by the unit, and only publishes a command when an option is picked. No helper, no template sensor and no automation is needed. If a command does not reach the unit, the entity simply stays on the unit's real speed.

> [!IMPORTANT]
> Do not build the speed control from an "input_select" helper kept in sync with the fan speed sensor by automations (this is what this project documented before v1.5.3). Such automations push a speed to the unit on their own: they echo every change made at the unit back as a command, and they fire when Home Assistant restarts or when the sensor becomes unavailable. The unit must always win over Home Assistant, see [Fan speed: the unit always wins](#fan-speed-the-unit-always-wins).

#### Migrating from the "input_select" setup
1. Update "mqtt.yaml" with the `select` block above and reload the MQTT entities (or restart Home Assistant).
2. Delete the two automations "MVHR Speed Select Publish" and "MVHR Speed Select Update".
3. Delete the "mvhr_speed_select_state" template sensor from "configuration.yaml".
4. Delete the "MVHR Ventilation Speed" Dropdown helper ("input_select.mvhr_ventilation_speed").
5. In your dashboard and in your own automations, replace "input_select.mvhr_ventilation_speed" with "select.mvhr_ventilation_speed", and the action "input_select.select_option" with "select.select_option". The options are the numbers `0` to `3`.


### Setting ventilation speed from Home Assistant GUI
As in the previous case we need a "Helper" to (well, help) us both set the bypass state (activated or deactivated) and to show it in a switch-like entity in Home Assistant GUI. As we can only set the bypass to 100% for 1 hour or force disable the bypass (set it to 0%) for one hour, the right option is for an "input_boolean" (Helper of type "Toggle") to be created (gave it a name "MVHR Force Bypass" and an entity_id of "input_boolean.mvhr_bypass_on_off").

Once done create a template sensor off the helper, as per the code below to be added to "configuration.yaml" :
```yaml
  - platform: template
    sensors:
      mvhr_bypass_select_state:
        value_template: "{{ states('input_boolean.mvhr_bypass_on_off') }}"
```

So we can finally create an automation, "automations.yaml" file in this repository has been updated with both the automation so that the switch in the UI can be used to set the bypass on or off, as well as the automation so that when the bypass state is changed (forced) from the MVHR unit, the switch also changes in the UI.

Note I made the decision to consider the bypass on when open factor to be 85 % or higher, and deem the bypass closed for open factors below 85 %. Had it been possible to set the bypass open factor programmaticallly I would have chosen a different entity to show (ie a dial), but we can just set the bypass 100% open for one hour, or 0% open for one hour, besides setting it for auto, and hence some arbitrary cut-off point had to be chosen.


Note, as it is also the case for the fan speed set through MQTT, after the two hours have passed since setting the fan speed manually (or one hour for the bypass state), the MVHR unit should automatically fall back to auto mode for the given function (fan or bypass) with no need for human intervention.

