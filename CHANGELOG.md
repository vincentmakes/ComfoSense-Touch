# Changelog

All notable changes to this project are documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

Sections named "in the README" in older entries are now in the documentation
([docs-comfosense.verdet.me](https://docs-comfosense.verdet.me)).

## [2.5.0] - 2026-12-29

The active errors of the ventilation unit are read and shown: on the main
screen, in the web app, over MQTT and in the web log.

This is built on the published protocol documentation and was tested on a PC.
It was then tried on one unit with two active errors (23 and 39, a faulty
extract air sensor): both were read at the first request, and the screen came
on in permanent night mode and stayed on until a touch. Thanks to @tamassza
for the test
([discussion #52](https://github.com/vincentmakes/ComfoSense-Touch/discussions/52)).
Not yet tried with a real error: any other error, the MQTT topics, the remote
client and the web app.

### Added
- **The unit's errors on the main screen:** while the unit reports a fault,
  its name stands in the place of the filter line, in yellow next to the
  warning sign, as on the unit's own display (for example
  "SENSOR_ODA ERROR"). With several faults the one with the lowest number is
  shown. The filter line comes back when the fault is gone. On a bridge with a
  screen and on a remote client.
- **The same in the web app** of the bridge; `GET /api/live` has a new key
  `error_line`, sent only while there is a fault.
- **Two MQTT topics**, both retained: `errors` with the numbers of all active
  errors (`27,43`, or `none`) and `error_text` with the name and code of the
  fault shown (`SENSOR_ODA ERROR 1027`, or `none`). Both say `unknown` when the
  unit left three requests in a row without an answer, also after a restart of
  the bridge. The code is the number the ComfoSense C shows.
- **A line in the web log** each time the errors change
  (`ComfoAir: MVHR errors: ...`). When a request for the errors gets no usable
  answer, the web log says why, with the bytes received.
- **A new fault turns the screen on at night.** It stays on until it is
  touched, or until the fault is gone, and then goes dark after the usual time.
  A fault that is still active does not wake it again, except after a restart.
  A dirty external filter (`EXTERNAL FILTER ALARM`) is shown but does not turn
  the screen on.
- The bridge asks the unit about 20 seconds after it first hears it, then
  every 10 minutes, every 2 minutes while there is a fault, and a few seconds
  after the unit's alarm flag changes. A lost answer is asked for once more
  after 5 seconds. The flag is published as `alarm_flag`.

A due filter change, service mode, a manual bypass and the like are in
`errors` but are not faults: they do not show a fault or wake the screen.

### Changed
- **The warning sign** is shown for a due filter change or a fault of the
  unit; the one no longer hides the other.

### Removed
- **MQTT topics `error_overheating` and `alarm_filter`**, and the other seven
  of the same kind (`error_temp_sensor_p_oda`, `error_preheat_location`,
  `error_ext_pressure_eha`, `error_ext_pressure_sup`,
  `error_tempcontrol_p_oda`, `error_tempcontrol_sup`, `warning_system`). They
  never carried a real value. Use `errors` and `error_text`. A remote client
  needs this version on the bridge to show errors.

### Fixed
- **The values 321 to 329 of the unit were read as error flags.** They belong
  to its schedule, so an error of the unit was never shown and a wrong one
  could have been.
- **The fan symbol on the main screen is drawn right after a start,** also
  when the unit runs at speed 2. Before, the pictures of all speeds stayed on
  top of each other until the speed changed. Thanks to @Flarna, who reported
  it with the fix
  ([discussion #58](https://github.com/vincentmakes/ComfoSense-Touch/discussions/58)).

## [2.4.0] - 2026-12-26

A temporary speed is shown on the mode button as on the unit's own display:
MANUAL with a small clock, and one press goes back to the schedule. See "Auto
and Manual Mode" in the documentation.

### Added
- **MANUAL with a clock** on the mode button: the unit is in auto mode with a
  speed set by hand, which it ends by itself (after 2 hours by default).
  Before, the button kept showing AUTO although the unit's display showed
  MANUAL with a clock. Shown whoever set the speed: the screen, the web app, a
  remote client, the ComfoSense C or Home Assistant.
  Fixes [#55](https://github.com/vincentmakes/ComfoSense-Touch/issues/55).
- The same look and the same press in the web app of the bridge;
  `GET /api/live` has a new key `mode_temp` (see `portal/README.md`).

### Changed
- **One press goes back to the schedule:** with the clock shown, a press on
  the mode button sends `auto` and the temporary speed is dropped. Before, it
  took two presses (MANUAL, then AUTO). For a lasting MANUAL from there, press
  twice (AUTO, then MANUAL); the first press ends the temporary speed or the
  boost.
- **Minus, plus or BOOST in AUTO** show the clock at once. For about 4 seconds
  a report from before the press is not shown; after that the button shows
  what the unit last reported.
- **A BOOST started in AUTO** shows the clock while it runs. As before it
  returns to the schedule when it was started from the schedule. A press on
  the mode button during it ends the boost and returns to the schedule.
- **Start-up log:** the 37 "Testing: ..." lines of the CAN decoder's self-test
  are gone. The build flag `-DCOMFO_DECODE_SELFTEST=1` switches it on again.

Unchanged: minus, plus and BOOST never change the unit's mode, AUTO and MANUAL
without the clock work as before, and so does a BOOST in lasting MANUAL. No new
MQTT topic or command, nothing to change in Home Assistant. A remote client
shows the clock with any bridge from v1.6.0; with an older one, which does not
publish `ventilation_mode`, the button works as before, without the clock.

The rules were tested on a PC and the look in the PC screen renderer, not yet
on a real unit.

## [2.3.1] - 2026-12-26

### Changed
- **The bridge asks the unit for more values every 10 minutes** (the first
  time about 8 seconds after it starts): besides the values asked so far, the
  current power consumption and avoided heating, the temperatures and
  humidities and the energy totals. 28 values, one every 2 seconds. The unit
  sends a value only when it changes, so after a restart a steady one stayed
  empty for a long time: the supply air temperature, or "Consumption" and
  "Specific power" on the PERFORMANCE page at a constant fan speed. They now
  show within about a minute after the start. In Home Assistant these sensors
  get a value about every 10 minutes.
- **These requests wait while a command is being checked.** After a speed or
  mode command the bridge asks the unit whether it took it. Until that is
  settled (a few seconds) the 10-minute requests pause and then go on where
  they stopped.

## [2.3.0] - 2026-12-25

A bridge box can be disabled on its setup page and stays powered: it leaves
the ventilation unit and MQTT alone until it is enabled again. See "First
Start and Setup Portal" in the documentation.

### Added
- **"Disable the bridge"** on the setup page, under Device. On a bridge box
  only (the board without a screen) and only once it is set up; a touch
  display does not have it. The page asks first, then the box restarts
  (about 10 seconds) and is disabled. The button is then "Enable the bridge",
  which restarts the box again.
- **What stops:** nothing is sent to the ventilation unit and nothing is read
  from it, as if the box were unplugged from the bus. There is no MQTT
  connection: nothing is published and no command is taken, Home Assistant
  keeps the last values it got, a remote client gets no new values, and the
  box is not in the card Devices of the other devices. The web app (`/app`)
  is off and its links are hidden.
- **What stays:** Wi-Fi, the setup page, the web log page, firmware updates
  and the time from the internet. The setup page shows "Bridge disabled" and
  a note, the web log page "Bridge (disabled)".
- **It is saved:** the box stays disabled after a power cut and after a
  firmware update, until it is enabled on the page. "Erase all settings"
  enables it again, with everything else erased.
- New request `POST /api/bridge`, with the same rules for who may call as the
  other requests, and `bridge_off` in the answer of `GET /api/state` (see
  `portal/README.md`).

### Changed
- The web app's two text links are now two icon buttons: the gear opens the
  setup page, the console the web log page. They are at the bottom on an
  upright phone and left of the pages in a wide window.
- The setup page and the web log page link to the other pages with icons too,
  at the top right: the project's icon opens the web app (on a running bridge
  only), the console the web log page, the gear the setup page. The text
  buttons for these links are gone; buttons that do something keep their text.
- The text of the web log is cyan instead of green.

### Notes
- **The LEDs of the board cannot be switched off by the firmware.** The power
  LED is on the 3.3 V supply and the CAN LED on the CAN send and receive
  lines, neither on a pin the firmware controls (read from Waveshare's
  schematic, not checked on a real board). While the bridge is disabled the
  send colour of the CAN LED stays dark; the receive colour keeps flickering
  while the unit talks on the bus.
- When the box is the only other device on the bus, that LED flickers more
  than before: the unit repeats frames that nobody acknowledges. This is
  harmless.

Not tried on a real bridge box yet.

## [2.2.0] - 2026-12-24

The bridge has a web app: the MAIN and PERFORMANCE pages of the touch screen
in the browser of a phone, a tablet or a computer on the home network. See
"Web App" in the documentation.

### Added
- **Web app** at `http://comfosense-bridge.local/app` (or
  `http://<IP of the bridge>/app`): the pages MAIN and PERFORMANCE as on the
  touch screen, scaled to the window, with live values (once a second) and the
  same buttons: minus, plus, BOOST, AUTO / MANUAL and the temperature profile.
  A press does what a touch on the screen does. It needs neither MQTT nor
  Home Assistant.
- **On the bridge only**, with or without a display. A remote client does not
  have it.
- **Page switch** outside the pages, house for MAIN and gauge for PERFORMANCE;
  a swipe and the left / right arrow keys change the page too. Keys on MAIN:
  `+`, `-`, `b` (BOOST), `m` (mode), `p` (next temperature profile).
- **Home screen of a phone or tablet:** the page brings the project's icon and
  a web app manifest. Not tried on real phones yet: the device serves plain
  http, so Android may open it as a normal browser tab.
- Values the unit has not reported show `--`; so do all its measured values
  after 15 minutes without anything heard from the unit, and every value while
  the bridge does not answer.
- **Language:** that of the touch screen. A bridge box, which has no language
  setting, shows the page in the browser's language (one of the six, else
  English).
- A link "Web app" on the setup page (under Device) and on the web log page of
  a bridge.
- As for the web log page there is no login: whoever is on the home network
  can use it.

### Changed
- For the web app, a bridge without a display now also keeps the last values
  of the main screen, the unit's errors and the Wi-Fi level. The touch screen,
  the MQTT topics and the commands are unchanged.
- New requests on the bridge: `GET /api/live` (the values) and
  `POST /api/app/press` (a button), with the same rules for who may call as
  the other requests (see `portal/README.md`).

The web app was tested in Chromium against a stand-in for the device, not yet
on a real unit or in other browsers.

## [2.1.2] - 2026-12-23

### Fixed
- **Avoided heating and avoided cooling were 100 times too low:**
  `comfoair/ah_actual` and `comfoair/ac_actual` (PDO 213, 216) are whole
  watts. A value of 878 W was published as 8.78 and shown as 9 W on the
  PERFORMANCE page. In Home Assistant the two sensors now show the real
  value, so their history has a step at the update.

### Removed
- **`comfoair/current_rmot` is no longer published:** PDO 37 is not an
  outdoor temperature. The running mean outdoor temperature is
  `comfoair/rmot` (PDO 209), unchanged.

## [2.1.1] - 2026-12-22

### Changed
- **The web log page has the look of the setup page:** black page, dark blue
  cards, the same buttons and font, and the title "ComfoSense Touch web log".
  The log itself is as before: across the full page, green on black. The
  question before a restart and its answer are shown in the page, not in
  browser pop-ups. Nothing else changes: same address, same buttons, same
  upload.

## [2.1.0] - 2026-12-21

Updating a device is one press: the setup page shows the installed and the
latest version and updates the device from the phone or computer. See "Web
Log and OTA" in the documentation.

### Added
- **Firmware card on the setup page** (`/setup`, above Device): "Installed:
  <version>", the latest version and a button **Update**. The browser of the
  phone or computer reads the latest version from
  `comfosense-touch.verdet.me`, downloads the update file and sends it to the
  device's own update upload; the device itself contacts nobody. A newer
  version is also announced at the top of the page. The device restarts, the
  settings are kept, and the page says "Updated to version <version>." On
  the device's own setup Wi-Fi (no internet on the phone there) the page does
  not look and says to open it on the home Wi-Fi. "Use a file instead": the
  same update with an update file of your own.
- **Update or repair over USB, settings kept:** the install page of the
  marketing site ([comfosense-touch.verdet.me/install](https://comfosense-touch.verdet.me/install/))
  can also update or repair a device over the USB cable without erasing its
  settings (a second installer file whose parts leave the settings area
  untouched).
- **Credit line** "ComfoSense Touch · Vincent Verdet ·
  comfosense-touch.verdet.me" at the bottom of the setup page and of the web
  log page, and the version with the author's name in the start-up log.
- The web log page links to the setup page's one-press update.
- **Every device has its own name on the network:** `comfosense-bridge`
  for the bridge, `comfosense-<code>` for a remote client (`<code>` = the
  end of its setup Wi-Fi name, in small letters, for example
  `comfosense-a1b2`). Used for `.local` addresses and in the router's list
  (was `comfoair-bridge` for every device). The bridge still answers to
  `comfoesp32.local`; a remote client no longer does.
- **Card Devices on the setup page** (above Firmware): the bridge and the
  remote clients that use the same MQTT broker and topic prefix, with mode,
  board, firmware version, network name and a link "Open" to each one's
  page; "Version <version> is available" next to an older one. Shown while
  MQTT is connected and another device is known. Each device publishes a
  retained `<prefix>/devices/<code>` (JSON: name, role, board, firmware,
  address, network name), emptied when it leaves (restart from the setup
  page, or by the broker as its last will). See "MQTT commands" in the
  documentation.
- **Name (optional)** under Device on the setup page, for example Living
  room (at most 24 bytes, no restart): shown in the browser tab, at the top
  of the setup page, on the web log page and in the card Devices of the other
  devices. Removed by "Erase all settings".
- The browser tab of the setup page shows the device's name, or Bridge /
  Remote client; the web log page shows mode, name and network name under
  its title.

### Changed
- The setup page may now be up to 24 KB of gzip in flash (was 20 KB).
- The device connects to MQTT with a fixed client id
  (`comfosense-<MAC address>`, was a random one at every connection), so the
  broker replaces the old session of a device that restarted at once.

## [2.0.0] - 2026-12-21

No file to edit any more: a device without saved settings opens its own
Wi-Fi at the first start, and every setting is made on a page that opens on
the phone. The touch screen has a fourth page, NETWORK. The device starts
and works without Wi-Fi. See "First Start and Setup Portal" and "Network
Screen" in the documentation.

**Updating from 1.9.0:** nothing to do for a firmware built with your
`secrets.h`. When that file has a Wi-Fi name, the device counts as set up:
it opens no setup Wi-Fi and uses the values of the file until settings are
saved on the setup page (saved settings win from then on). The settings made
on the screen (brightness, language, night mode) are kept. A firmware built
without a `secrets.h` starts like a new
device and opens its setup Wi-Fi. Bridge and remote client do not need to be
updated together: the MQTT topics did not change.

A device updated with the published update file instead of an own build
starts like a new device too (no `secrets.h` in it): it asks once for the
settings its `secrets.h` gave (Wi-Fi, MQTT, bridge or remote client, time
zone); the settings made on the screen are kept.

### Added
- **Setup Wi-Fi** `ComfoSense-XXXX` (the last four hex digits of the MAC
  address, WPA2). Opened at the first start while nothing is saved. Password:
  on a touch display one of its own (`XXXX-XXXX`, made once per device and
  kept, also by "Erase all settings"), shown on the NETWORK page with a QR
  code; on a bridge box (no screen) `comfosense`.
- **Setup page** (setup portal) at `/setup`, in six languages (EN, DE, FR, IT,
  NL, ES). On the setup Wi-Fi the phone opens it by itself (captive portal);
  otherwise `http://192.168.4.1`. Sections: Wi-Fi (on / off, network from a
  scan, password), operating mode (bridge / remote client; a bridge box is
  always a bridge), MQTT (on / off, server, port, user, password, topic
  prefix), time zone (list, preset from the phone or computer at the first
  start), screen (language, dimming, brightness, night mode on / off, from,
  until, always off, seconds it stays on after a touch), filter warning days,
  and under Device the web log / update page, Restart and "Erase all
  settings". Saved passwords are never sent back to the browser.
- **Save** tries the Wi-Fi and the page says "Connected to …. The device is
  now at <IP>." or "Could not join …. Check the password." A setting that
  needs a restart (mode, MQTT settings, dimming) restarts the device by
  itself, after the Wi-Fi test when there is one. The setup Wi-Fi closes 60
  seconds after the device joined the home Wi-Fi.
- On the home network the page is at `http://<IP of the device>/setup` or
  `http://comfoesp32.local/setup`, with a link on the web log / update page
  (still at `/`). Another name for the device is sent on to its IP address.
- **NETWORK page** (fourth page, swipe left from SETTINGS; four page dots):
  WI-FI panel (switch, network, status), SETUP panel (START opens the setup
  Wi-Fi for 10 minutes: it closes after 10 minutes without a phone on it, or
  with STOP) and OPERATION panel (bridge / remote client, time from internet
  / ventilation unit). Switching Wi-Fi off asks first and says what stops.
  At the first start the page stays shown until the device is set up.
- **Wi-Fi can be switched off** (NETWORK page or setup page): no internet
  time, no Home Assistant / MQTT, no web log, no update over Wi-Fi; time and
  date come from the ventilation unit's clock. A remote client always keeps
  Wi-Fi on, a bridge box too. With Wi-Fi on the time comes from the internet
  and sets the unit's clock, as before.
- **Bridge box:** opens its setup Wi-Fi by itself after 3 minutes without Wi-Fi
  (from the start, or from the moment the connection was lost) and closes it
  60 seconds after it is back on the home Wi-Fi.
- **Erase all settings** (setup page): removes everything saved on the device
  (Wi-Fi, MQTT, screen settings); it then starts like a new one, or with the
  values of a compiled-in `secrets.h`. The setup Wi-Fi's password stays.
- With dimming switched off, the SETTINGS page says "Dimming is switched off
  in the setup portal".
- **Ready-made firmware.** Every release has two files:
  `comfosense-touch-<version>-factory.bin`, the whole flash image for a new
  board (written at address 0x0), and `comfosense-touch-<version>-update.bin`
  for the update page of a device that already runs the firmware. A new board
  is installed from the browser at comfosense-touch.verdet.me/install (Chrome
  or Edge on a computer, USB cable); this erases the board. No `secrets.h` is
  compiled into these files.

### Changed
- **`src/secrets.h` is optional.** Its values are the defaults, used until
  settings are saved on the device. A `secrets.h` without some lines keeps the
  values it had (filter warning 100 days, dimming off).
- **One firmware for bridge and remote client:** the mode is a setting (setup
  page), changing it restarts the device. `REMOTE_CLIENT_MODE` is only the
  default.
- MQTT server, port, user, password and the topic prefix (default
  `comfoair`) are settings. The documented topics `comfoair/...` are those
  with the default prefix.
- Night mode "always off" (`NTM_PERMANENT`) and the seconds the screen stays
  on after a touch (`NTM_WAKE_DURATION_SEC`) are set on the setup page too.
- The web log / update page loads nothing from the internet (it works on the
  setup Wi-Fi) and shows the log as text. The device has no login: who is on
  the network can open the pages, as before for the update page.
- The update page refuses a file that is not a firmware update file (for
  example the factory image of a release): nothing is written and the running
  firmware stays.
- The `tzapu/WiFiManager` dependency was removed (it was never used).

### Fixed
- A memory error at the start of the MQTT client (in the firmware since early
  versions) could restart the device in a loop a moment after start. Seen on a
  remote client; the bridge had the same error.
- A device that started without Wi-Fi never started MQTT, the web log / update
  page or internet time, even when the Wi-Fi came back later. They now start
  when the network comes up.
- No 20-second wait for the Wi-Fi at start: the device starts at once and the
  wired display controls the unit over CAN without Wi-Fi.
- The web log page loaded jQuery from Google: without internet it did not
  work.
- The web log showed the log as page markup; it is now shown as text.
- A failed firmware update restarted the device all the same; it now restarts
  only when the new firmware was written completely, otherwise it keeps the
  firmware it has.

## [1.9.0] - 2026-12-20

The touch screen speaks six languages: English, German, French, Italian,
Dutch and Spanish. The words follow Zehnder's own naming (ComfoAir Q user
manuals, ComfoSense C manual). See "Languages" in the README.

### Added
- **LANGUAGE button** in the title line of the DEVICE panel on the settings
  screen. A tap moves to the next language (ENGLISH, DEUTSCH, FRANÇAIS,
  ITALIANO, NEDERLANDS, ESPAÑOL, then back to ENGLISH). All three screens
  change at once.
- The choice is kept across restarts (NVS, saved 3 seconds after the last
  tap, written only when it changed). `UI_LANGUAGE` in `secrets.h` (`"en"`,
  `"de"`, `"fr"`, `"it"`, `"nl"` or `"es"`) is the starting value; once the
  button is used, its choice wins. A `secrets.h` without `UI_LANGUAGE` gives
  English.
- The date and the filter line follow the language (month names, "in 87
  days" / "in 87 Tagen", one day / several days).
- Companion fonts with the accented letters the six languages need
  (Montserrat, SIL Open Font License; `scripts/fonts/` makes them again).
  The original fonts are unchanged.

### Changed
- Some English words changed to Zehnder's own: temperature profile NORMAL /
  COOL / WARM (was COOLING / HEATING), the EXTRACT fan (was EXHAUST), the
  tiles CONSUMPTION (was POWER), SUPPLY AIR TEMP. (was SUPPLY AIR), AVOIDED
  HEAT. (was HEAT SAVED) and AVOIDED / YEAR (was SAVED / YEAR), and "Filter
  change" (was "Filter Change"). MQTT topics and Home Assistant names did not
  change.
- Where a tile is too narrow for the full term, it is shortened with a dot,
  as Zehnder does on its own display (e.g. WÄRMERÜCKG., AVOIDED HEAT.). Tile
  captions may now run to 4 px from the tile's right edge.
- The temperature profile button shows its text centred, so NORMALE and
  NORMAAL fit.
- **Remote client: the performance values are received only while the
  PERFORMANCE page is shown** (12 topics with several messages a second that
  the main screen does not need). On opening the page the client asks the
  bridge for the values it knows (`comfoair/commands/publish_performance`,
  new; the bridge publishes them at once, nothing is sent to the unit), so the
  tiles fill within a moment; they show `--` until then. With an older bridge
  nothing answers: the tiles fill as the values change at the unit (bypass and
  the two yearly figures at once, they are retained). A screen wired to the
  unit is not affected.
- Shorter MQTT log lines: one line per received message
  (`MQTT rx <topic> = <value>`) instead of four, none for the performance
  topics, and `MQTT: connected (#n), subscribed X (Y failed)` on every
  connect. The MQTT wrapper's lines now also reach the OTA log (before they
  went to the USB serial port only).

### Fixed
- **A remote client no longer stays out of step with the unit.** A client
  could keep showing an old fan speed (and miss every change made at the
  ComfoSense C or from Home Assistant) until it was restarted, while presses
  on the client still worked. The trigger could not be proven; what the
  restart did is now done without one:
  - The client reads the main screen's stored values from the broker again
    every 60 seconds (fan speed, both modes, temperature profile, filter days,
    temperatures, humidities, alarms), not while one of its commands is in
    flight.
  - If the fan speed stays silent through three of these refreshes, the
    client drops the MQTT connection and connects again.
  - A subscription that fails is tried again every 5 seconds instead of being
    given up until the next reconnect.
  - The client reads every waiting MQTT message in one pass (at most 16 or
    10 ms) instead of one per loop.
  - A refresh that changes the shown speed or mode is logged
    (`MQTT: refresh corrected fan_speed 0 -> 1 (live update was missed, #1)`).
  - A speed or temperature profile picked on the client is no longer flipped
    back by a report that arrives in the 2 seconds before it is sent. The unit
    still wins once it is sent.
  - An empty `fan_speed` message (a cleared retained topic) is ignored instead
    of being shown as speed 0.
- **Bridge:** the main screen's values that the unit sends only on change
  (operating mode, ventilation mode, temperature profile, filter days, fan
  speed) are published again, retained, after every MQTT reconnect and every
  60 seconds. A change made while MQTT was down is no longer lost. The fan
  speed is left out while a speed command is being checked, the temperature
  profile for 5 seconds after a profile command. State topics only, never a
  command; Home Assistant sees the same value.
- **Bridge:** 1.5 seconds after a `temp_profile_*` command the bridge asks the
  unit for its temperature profile (the unit sends it only on change), so a
  missed answer no longer leaves the old profile on HA and the clients until
  the 10-minute poll.
- An MQTT message that filled the receive buffer exactly was terminated one
  byte past the end of the buffer; such a message is now dropped and logged.

## [1.8.0] - 2026-12-19

Night mode can be set on the touch screen: the SETTINGS page has an on/off
switch and the times the screen is off, in steps of 30 minutes. See "Night Mode" and "Settings screen"
in the README.

### Added
- **NIGHT MODE panel on the settings screen**, between BRIGHTNESS and DEVICE:
  an on/off switch, SCREEN OFF FROM and UNTIL with a minus and a plus button
  each. A tap steps 30 minutes, 23:30 wraps to 00:00 and back; a step never
  makes both times equal (it skips that time). With night mode off the times
  are dimmed and the buttons do nothing; with `NTM_PERMANENT true` in
  `secrets.h` the times do not apply and are dimmed as well, the switch still
  works.
- The night window now starts and ends at the half hour too (22:30 until
  06:30 = off from 22:30 to 06:29). A window on whole hours works as before.
- Changes apply at once and are kept across restarts (NVS, saved 3 seconds
  after the last change, written only when something changed). Once set on
  the screen they take precedence over `NTM_ENABLED`, `NTM_START_HOUR` and
  `NTM_END_HOUR` in `secrets.h`, as the brightness slider does over
  `DIMMING_DEFAULT_BRIGHTNESS`. The `secrets.h` values stay whole hours and
  are the starting values. Each display keeps its own setting.

### Changed
- Switching night mode on, or moving the times, while "now" is inside the
  window no longer blanks the screen under the finger: it stays on for the
  wake time (`NTM_WAKE_DURATION_SEC`) and then goes off. Switching night mode
  off while the screen is off turns it on.
- **The brightness slider goes from 5 % to 100 %.** A slider pulled to 0 by
  mistake left a screen too dark to find it again. A brightness below 5 %
  stored by an earlier version is raised to 5 % at start-up.
  `DIMMING_DEFAULT_BRIGHTNESS` from `secrets.h` is still used as written
  (also below 5 %) until the slider is used; the slider then shows that value
  with the knob at the left end.

## [1.7.0] - 2026-12-19

Two more screens on the touch display, PERFORMANCE (the fans' data and the
energy figures) and SETTINGS (brightness slider and device information), and a
Wi-Fi icon that shows the signal strength. See "Performance screen" and
"Settings screen" in the README. For a screen in remote client mode, flash the
bridge with this version as well to get the bypass opening and the energy
figures right after boot.

### Added
- **Three pages: MAIN, PERFORMANCE, SETTINGS.** Swipe left for the next page,
  swipe right for the previous one (no wrap-around). Three dots under the fan
  (main screen) and at the top right (the other pages) show which page is
  open.
  - The page slides in 200 ms. On Rev 3 boards with dimming (software PWM) it
    changes at once: the slide would make the backlight flicker there.
  - The screen returns to the main page after 60 seconds without a touch, and
    when night mode switches it off, so it always wakes up on the main page.
  - A swipe that starts on minus, plus, BOOST, the mode button or the
    temperature profile never presses it; neither does a slow horizontal
    drag (one that takes longer than a swipe). A drag that starts on the
    brightness panel never changes the page. A touch that wakes the screen
    from night mode is never a swipe.
- **Performance screen.**
  - Two fan cards, SUPPLY (cyan) and EXHAUST (yellow): a gauge with the fan
    duty, the air flow in m3/h, the duty in % and the fan speed in rpm.
  - Nine tiles: power (W), specific power (Wh/m3: power divided by the mean of
    supply and exhaust flow), flow balance (% more air supplied than
    extracted, negative when more is extracted), bypass opening (% open), heat
    recovery (%: how far the supply air is warmed from the outdoor towards the
    extract air temperature), supply air temperature (after the post heater),
    heat saved now (W), electricity used this year (kWh) and heat saved this
    year (kWh).
  - A value shows `--` until the unit has reported it. Specific power and flow
    balance need a flow of at least 10 m3/h, heat recovery a difference of at
    least 3 °C between extract and outdoor air; below that they show `--`.
  - The values are updated at most once a second.
  - It works on a screen wired to the unit (values from CAN) and on a screen
    in remote client mode (values from the bridge's MQTT topics).
- **Settings screen.**
  - Brightness slider: the new brightness is applied while dragging and saved
    when the finger is lifted, so it is kept across restarts. Once it has been
    saved it takes precedence over `DIMMING_DEFAULT_BRIGHTNESS` in
    `secrets.h`. With dimming switched off in `secrets.h` the panel shows OFF
    instead of the slider.
  - DEVICE panel (read only): firmware version and mode, IP address, Wi-Fi
    signal strength (dBm) and MQTT connection, updated every 5 seconds.
- Bridge: the bypass opening (`comfoair/bypass_state`, PDO 227), the
  electricity used this year (`comfoair/power_consumption_ytd`, PDO 129) and
  the heat saved this year (`comfoair/ah_ytd`, PDO 214) are now requested in
  the 10-minute cycle, like the other slow values.
- The swipe detection, the derived figures and the Wi-Fi signal level are in
  `src/ui/swipe_detector.h`, `src/comfoair/fan_stats.h` and
  `src/wifi/wifi_signal.h`, each with a host test run by the CI.

### Changed
- **The Wi-Fi icon shows the signal strength in four steps:** the dot and 1,
  2 or 3 arcs are lit at -80, -70 and -60 dBm or better, read every 5 seconds
  while connected, with 3 dB of hysteresis on the way down. Not connected:
  dot and arcs dim (30 %, was the whole icon at 50 %). The icon is drawn in
  code at the place and size of the former image, which is no longer linked
  (about 39 KB less flash).
- `comfoair/bypass_state`, `comfoair/power_consumption_ytd` and
  `comfoair/ah_ytd` are retained topics, so a screen in remote client mode
  shows them right after boot or a reconnect. With an older bridge the tiles
  show `--` until the bridge next publishes the values.
- LVGL theme transitions are off (`LV_THEME_DEFAULT_TRANSITION_TIME 0` in
  `include/lv_conf.h`). Nothing in this firmware advances the LVGL tick
  except the page slide, so the transition of a press never ran when it
  happened: it stayed pending and played during the next slide (buttons
  pulsed while the page slid). Now a button that is held while the screen is
  redrawn shows the theme's pressed look (slightly darker and 2 px larger)
  at once, and the page slide is the only animation.
- The brightness is no longer written to the log at each change.

### Fixed
- Bridge: MQTT topics of 30 characters or more (for example
  `comfoair/remaining_days_filter_replacement`) overflowed a 30-byte buffer
  by up to 13 bytes and overwrote the variables next to it in memory (the
  timer of the filter-days update and a log throttle). The published topics
  and values were not affected. The topic and value buffers are now sized
  for the longest decoded name and value, and filled with `snprintf`.
- A vertical drag on the temperature profile no longer shifts its text by a
  pixel (the button could scroll by 1 px).
- Build: the display library (GFX Library for Arduino 1.3.7) is fetched by
  its git tag `v1.3.7`, because the PlatformIO registry no longer offers
  1.3.7 and the build stopped at installing it.

## [1.6.0] - 2026-12-15

An AUTO / MANUAL button on the touch screen, and mode commands that are
checked against the unit. See "Auto and manual mode" in the README. For a
screen in remote client mode, flash the bridge with this version as well.

### Added
- **AUTO / MANUAL button** at the top left of the touch screen, in both
  screen modes (wired to the unit, and remote client over MQTT). It works like
  the mode switch of the ComfoSense C.
  - It shows AUTO (yellow) or MANUAL (dark), as reported by the unit in its
    ventilation mode (PDO 56, `comfoair/ventilation_mode`). It follows mode
    changes made at the unit, at the ComfoSense C or from Home Assistant.
  - A press switches to the other mode: `manual`, or `auto` (back to the
    schedule; a speed set by hand is dropped).
  - Minus, plus and BOOST do not change the mode.
  - A boost started while the unit followed its schedule returns to the
    schedule when its timer ends. Otherwise it returns to the previous speed,
    as before.
  - Switching to AUTO during a boost ends the boost.
- `auto` and `manual` are checked against the unit, from the button and from
  MQTT (`comfoair/commands/auto`, `comfoair/commands/manual`, `set_mode`). The
  bridge asks the unit for its mode after the command and sends the command
  again (at most twice) when the unit reports that its mode did not change.
  The rules are in `src/comfoair/mode_command.h`, with a host test.
- New retained topic `comfoair/ventilation_mode` (`auto` / `manual`): the
  unit's mode, from PDO 56. `comfoair/operating_mode` (PDO 49) is the speed
  timer that is running, not the mode: with a speed set by hand it reads
  `limited_manual` in auto mode and in manual mode. The button and the check
  of `auto` / `manual` use the ventilation mode. The first builds of this
  version used the operating mode: MANUAL pressed on the ComfoSense C was not
  shown on the screen, and MANUAL pressed on the screen fell back to AUTO
  while the bridge re-sent a command the unit had already accepted.
- `docs/haconfig/mqtt.yaml`: sensor "MVHR Ventilation Mode" and a `select`
  "MVHR Mode" (`auto` / `manual`, sent to `comfoair/commands/set_mode`).
- The log shows the unit's reply to each command frame
  (`MVHR answered command ...: ok` or `ERROR`), every mode change, and the
  outcome of each `auto` / `manual` command. The README lists each line.
- `comfoair/operating_mode` now also reports `boost` and `away` (the unit's
  own timers). `docs/haconfig/templates.yaml` maps them.
- Remote client mode: the screen subscribes to `comfoair/ventilation_mode`
  and `comfoair/operating_mode`.
  A speed button pressed within 3.5 seconds of switching to AUTO is sent once
  those 3.5 seconds are over, so the bridge's 2-second "unit wins" window
  after the return to the schedule does not drop it.
- Bridge: the ventilation mode (PDO 56) and the operating mode (PDO 49) are
  requested at boot, 1.5 seconds after every speed command, every `auto` /
  `manual` / `set_mode` / `boost_*` command, every change of the fan speed or
  the operating mode reported by the unit, and after a command that another
  device on the bus (ComfoSense C) sent to the unit. Before, the operating
  mode was only requested every 10 minutes.
- Bridge: after `auto` and `boost_*` the fan speed is published and requested
  again, so a screen that showed an assumed speed (for example at the end of a
  boost) gets the real one.
- Continuous integration (GitHub Actions) on every pull request and push to
  `main`: the host tests, a firmware build in bridge and remote client mode
  (downloadable from the run), and repository checks (version in
  `src/version.h` matches this changelog, no `secrets.h` committed, Home
  Assistant YAML parses).

### Fixed
- `auto` sent its two frames in the opposite order to aiocomfoconnect and
  without a pause: the speed set by hand was cancelled before manual mode.
  According to aiocomfoconnect, leaving manual mode can leave a temporary
  speed running, so from manual mode the unit would not end up on its
  schedule. The frames are now sent as aiocomfoconnect does (`85 15 08 01`,
  then `85 15 01 01`), 300 ms apart, and the result is checked. Not yet
  confirmed on a unit.
- `comfoair/operating_mode` reported `unlimited_manu` instead of
  `unlimited_manual` (the value was cut at 14 characters), so the Home
  Assistant template never showed "Unlimited Manual".
- `set_mode` treated every payload other than `auto` as `manual`. Other
  payloads are now ignored.

### Changed
- `comfoair/operating_mode` and `comfoair/ventilation_mode` are retained
  topics, so a screen in remote client mode knows the mode right after boot
  or a reconnect.
- `auto` and `boost_*` now drop a speed command that is still waiting for its
  confirmation. Before, a lost-looking speed command could be re-sent after
  `auto` and undo it.

### Removed
- The hidden, unused "Auto" label on the screen (replaced by the button).
- Topic `comfoair/frost_protection_unbalance`. It was PDO 56 under a wrong
  name (values `255` and `1`); the value is now `comfoair/ventilation_mode`.

## [1.5.3] - 2026-12-15

The ventilation unit now always wins over Home Assistant for the fan speed.
"The unit" is the MVHR itself, its display, its own schedule and any ComfoNet
controller on the bus (ComfoSense C). See "Fan speed: the unit always wins" in
the README.

### Fixed
- The bridge could report `fan_speed = 0` while the unit was still at another
  preset, and stay wrong until the next speed change. Three causes:
  - CAN frames without data (remote requests, which other ComfoNet devices
    such as a ComfoSense C send using the same CAN ID as the unit's data
    frame) were decoded as a value of 0. `decode()` now ignores RTR and
    zero-length frames for every PDO.
  - The unit only broadcasts the fan speed when it changes, and the bridge
    never asked for it. Fan speed (PDO 65) is now requested 1.5 seconds after
    every speed command and in the 10-minute RTR cycle.
  - CAN transmit flags were left uninitialized. They are now set explicitly:
    frames are sent single-shot (once, no automatic retransmission), and a
    transmit the driver refuses is logged with the driver's state and error
    counters. A frame lost on a busy bus is covered above the driver: commands
    are checked against the unit and re-sent, and a poll without an answer is
    repeated once.
- After a CAN bus-off the driver stayed stopped until the next reboot: no
  commands, no sensor values. It is now restarted when the recovery completes,
  and checked once a second.
- Home Assistant could override a speed set at the unit. When the unit changed
  speed, Home Assistant echoed that speed back as a command and the bridge
  forwarded it. A late echo could revert a second quick change made at the
  unit, and an echo after a schedule step, `auto` or the end of a boost turned
  it into a manual override. MQTT speed commands are now ignored for 2 seconds
  after a change made at the unit.
- `comfoair/commands/ventilation_level` accepted any payload and derived a
  speed from its first byte. Payloads other than `0`, `1`, `2` or `3` are now
  ignored.

### Added
- Speed commands are verified against the unit. A command is re-sent (at most
  twice) only when the unit itself reports, after the command, that it is
  still at the speed it had before. If the unit reports any other speed it was
  changed at the unit and the pending command is dropped. If the unit reports
  nothing, nothing is re-sent.
- When a speed command is ignored or cannot be confirmed, the bridge publishes
  the unit's real `fan_speed` again, so a touch screen in remote client mode
  stops showing the speed it asked for.
- The arbitration rules are in `src/comfoair/fan_speed_arbiter.h`, with a test
  that runs on a PC without hardware
  (`test/host/fan_speed_arbiter_test.cpp`).
- The log shows each fan speed change with the CAN frame that caused it,
  confirmations, re-sends, changes made at the unit, ignored commands with
  the reason, and any ignored non-data frame for the fan speed PDO. The README
  lists each line.

### Changed
- Home Assistant reference config (`docs/haconfig`): the fan speed control is
  now one MQTT `select` entity (`select.mvhr_ventilation_speed`) defined in
  `mqtt.yaml`. It shows the speed reported by the unit and only publishes when
  an option is picked. The `input_select` helper, the
  `mvhr_speed_select_state` template sensor and the automations "MVHR Speed
  Select Publish" and "MVHR Speed Select Update" are removed: they pushed a
  speed to the unit on their own (echo of a unit-side change, Home Assistant
  restart, sensor unavailable, fallback branches sending speed 1 or 2).
  `dashboard.yaml` uses the new entity. **Action needed:** follow "Migrating
  from the input_select setup" in the README. The firmware rules above apply
  with either setup.

## [1.5.2] - 2026-09-24

### Fixed
- The CAN bus initialization log always printed
  `Board: Waveshare ESP32-S3-Touch-LCD-4`, even on the headless
  ESP32-S3-RS485-CAN board. It now prints the board detected by
  `board_config.h` via a new `getBoardName()` helper. Log-only change; pins
  and behavior were already correct per board.
  Fixes [#21](https://github.com/vincentmakes/ComfoSense-Touch/issues/21).

## [1.5.1] - 2026-06-05

### Fixed
- `comfoair/commands/auto` had no effect when the unit was in `limited_manual`
  (the state produced by selecting a fan speed via touch or MQTT). The command
  only sent the operating-mode reset `85 15 08 01` (subunit `08`), but the
  firmware drives fan speed through `ventilation_level_X` = `84 15 01 01 …`
  (subunit `01`), so the active speed override was never cleared and the unit
  stayed in manual. `auto` now also sends the fan-speed reset `85 15 01 01`,
  returning the unit to auto from both `limited_manual` and `unlimited_manual`.
  Fixes [#13](https://github.com/vincentmakes/ComfoSense-Touch/issues/13).

## [1.5.0]

- Baseline release tracked from `main`.

[1.6.0]: https://github.com/vincentmakes/ComfoSense-Touch/compare/v1.5.3...v1.6.0
[1.5.3]: https://github.com/vincentmakes/ComfoSense-Touch/compare/v1.5.2...v1.5.3
[1.5.2]: https://github.com/vincentmakes/ComfoSense-Touch/compare/v1.5.1...v1.5.2
[1.5.1]: https://github.com/vincentmakes/ComfoSense-Touch/compare/v1.5.0...v1.5.1
[1.5.0]: https://github.com/vincentmakes/ComfoSense-Touch/releases/tag/v1.5.0
