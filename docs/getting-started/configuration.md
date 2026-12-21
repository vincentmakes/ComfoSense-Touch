# Configuration

!!! note "Since 2.0.0"
    Every setting below is made on the device's setup page (see [First Start and Setup Portal](first-start.md)), some also on the touch screen; the table under [Where each setting is made](#where-each-setting-is-made) lists where. `src/secrets.h` is optional: its values are the defaults, used until settings are saved on the device. Saved settings win.

All settings are in `src/secrets.h`, your copy of `src/secrets_template.h` (see [Flashing the firmware](flashing.md)). It holds your Wi-Fi and MQTT passwords and is never committed.

| Setting | Template value | Meaning | See |
| --- | --- | --- | --- |
| `WIFI_SSID` | `"*****"` | Name of your Wi-Fi network | |
| `WIFI_PASS` | `"*****"` | Wi-Fi password | |
| `MQTT_ENABLED` | `true` | `false` turns MQTT off altogether. MQTT is used for Home Assistant. Always on in remote client mode | [MQTT commands](../home-assistant/mqtt.md) |
| `MQTT_HOST` | `"******"` | Address of the MQTT broker | |
| `MQTT_PORT` | `1883` | Port of the MQTT broker | |
| `MQTT_USER`, `MQTT_PASS` | `"*****"` | Login of the MQTT broker | |
| `MQTT_PREFIX` | `"comfoair"` | First part of every topic (`comfoair/fan_speed`, `comfoair/commands/...`) | [MQTT commands](../home-assistant/mqtt.md) |
| `REMOTE_CLIENT_MODE` | `false` | `true`: the device is a remote client. No CAN bus, all data and commands go over MQTT through a separate bridge, no time sync with the unit. `false`: connected to the unit's CAN bus, MQTT in parallel | [Remote Client Mode](../user-guide/remote-client.md) |
| `TIMEZONE` | `"CET-1CEST,M3.5.0,M10.5.0/3"` | Timezone in POSIX format (the ESP32 does not take IANA names such as `Europe/Zurich`). The template lists common timezones and how to convert an IANA name | [Time Management](#time-management) |
| `UI_LANGUAGE` | `"en"` | Starting language of the screen: `"en"`, `"de"`, `"fr"`, `"it"`, `"nl"` or `"es"` (an unknown code gives English). The language button on the settings screen takes precedence once used | [Languages](../user-guide/languages.md) |
| `WARNING_THRESHOLD_DAYS` | `21` | The filter warning icon appears when the filters must be changed within this many days | [Main screen](../user-guide/main-screen.md#filter-and-other-sensor-data) |
| `NTM_ENABLED` | `false` | Night mode on or off, until it is set on the settings screen | [Night Mode](../user-guide/dimming-night-mode.md#night-mode) |
| `NTM_PERMANENT` | `false` | `true`: the screen is always off, a tap wakes it for `NTM_WAKE_DURATION_SEC` | [Night Mode](../user-guide/dimming-night-mode.md#night-mode) |
| `NTM_START_HOUR`, `NTM_END_HOUR` | `22`, `6` | Night mode window in whole hours (0-23), until the times are set on the settings screen | [Night Mode](../user-guide/dimming-night-mode.md#night-mode) |
| `NTM_WAKE_DURATION_SEC` | `30` | Seconds the screen stays on after a tap during night mode | [Night Mode](../user-guide/dimming-night-mode.md#night-mode) |
| `DIMMING_ENABLED` | `true` | Brightness dimming on or off. Off: full brightness. Rev 3 boards need two resistors | [Dimming the screen](../user-guide/dimming-night-mode.md#dimming-the-screen) |
| `DIMMING_DEFAULT_BRIGHTNESS` | `0` | Brightness at boot (0 = darkest, 100 = brightest) until the slider on the settings screen is used | [Dimming the screen](../user-guide/dimming-night-mode.md#dimming-the-screen) |

For a pure MQTT bridge, see [Hardware](hardware.md#other-option-as-a-pure-mqtt-bridge).

## Where each setting is made

Since 2.0.0. The words are those of the setup page and of the screen.

| `secrets.h` (default only) | Setup page | Touch screen |
| --- | --- | --- |
| `WIFI_SSID`, `WIFI_PASS` | Wi-Fi: Network, Password (and Use Wi-Fi, on / off) | NETWORK page: Wi-Fi on / off |
| `MQTT_ENABLED` | MQTT / Home Assistant: Use MQTT | |
| `MQTT_HOST`, `MQTT_PORT` | MQTT / Home Assistant: Server, Port | |
| `MQTT_USER`, `MQTT_PASS` | MQTT / Home Assistant: User, Password | |
| `MQTT_PREFIX` | MQTT / Home Assistant: Topic prefix | |
| `REMOTE_CLIENT_MODE` | Operating mode: Bridge or Remote client | NETWORK page: shown only |
| `TIMEZONE` | Time: Time zone | |
| `UI_LANGUAGE` | Screen: Language | SETTINGS page: language button |
| `WARNING_THRESHOLD_DAYS` | Screen: Filter warning | |
| `NTM_ENABLED`, `NTM_START_HOUR`, `NTM_END_HOUR` | Screen: Night mode, Screen off from, until | SETTINGS page: NIGHT MODE panel |
| `NTM_PERMANENT` | Screen: Screen always off, a touch wakes it | |
| `NTM_WAKE_DURATION_SEC` | Screen: Stays on after a touch | |
| `DIMMING_ENABLED` | Screen: Dimming | |
| `DIMMING_DEFAULT_BRIGHTNESS` | Screen: Brightness | SETTINGS page: brightness slider |
| (none) | Device: Name (optional), since 2.1.0 | |

* Without a `secrets.h` the device starts with the template's values, without Wi-Fi name and MQTT server, and opens its setup Wi-Fi.
* A device updated from 1.9.0 with a firmware built with its `secrets.h` keeps working as before: when that file has a Wi-Fi name, the device counts as set up, opens no setup Wi-Fi at the start and uses the values of the file until settings are saved on the setup page. The settings made on the screen (brightness, language, night mode) are kept.
* A change of the mode, of the MQTT settings or of dimming restarts the device; the other settings apply at once.
* Name (optional), since 2.1.0: a name for the device, for example Living room, at most 24 characters (an accented letter counts as two), no line breaks. Shown in the browser tab, on the setup page, on the web log page and in the card Devices of the other devices. Empty = no name. It has no `secrets.h` value, needs no restart and is removed by "Erase all settings".

## Time Management

!!! note "Since 2.0.0"
    The time zone is set on the setup page (Time). With Wi-Fi off, or while the internet time is not known, the bridge shows the ventilation unit's own clock; see [Network screen](../user-guide/network-screen.md#switching-wi-fi-off).

Time is fetched from NTP servers. The timezone can be setup in secrets.h : follow the instructions in there to get your correct timezone. 

When used in direct mode, it fetches the time of the MVHR, compares it to the NTP server and sync it if needed. Be aware I have tested this setup currently in CET and not yet in CEST. We know the MVHR is handling its own Summer Time /Winter Time change so we'll have to see what's the outcome in April and adjust if needed.
