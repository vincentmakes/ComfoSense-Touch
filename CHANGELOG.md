# Changelog

All notable changes to this project are documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [1.7.0] - 2026-12-19

A second screen on the touch display, PERFORMANCE, with the fans' data and a
brightness slider. See "Performance screen" in the README. For a screen in
remote client mode, flash the bridge with this version as well to get the
bypass opening right after boot.

### Added
- **Performance screen.** Swipe left on the main screen to open it, swipe
  right to go back. Two dots under the fan (main screen) and at the top right
  (performance screen) show which page is open.
  - Two fan cards, SUPPLY (cyan) and EXHAUST (yellow): a gauge with the fan
    duty, the air flow in m3/h, the duty in % and the fan speed in rpm.
  - Six tiles: power (W), specific power (Wh/m3: power divided by the mean of
    supply and exhaust flow), flow balance (% more air supplied than
    extracted, negative when more is extracted), bypass opening (% open), heat
    recovery (%: how far the supply air is warmed from the outdoor towards the
    extract air temperature) and supply air temperature (after the post
    heater).
  - A value shows `--` until the unit has reported it. Specific power and flow
    balance need a flow of at least 10 m3/h, heat recovery a difference of at
    least 3 °C between extract and outdoor air; below that they show `--`.
  - The values are updated at most once a second.
  - A swipe that starts on minus, plus, BOOST, the mode button or the
    temperature profile does not press it. A drag that starts on the
    brightness panel never changes the page. A touch that wakes the screen
    from night mode is never a swipe.
  - The page slides in 200 ms. On Rev 3 boards with dimming (software PWM) it
    changes at once: the slide would make the backlight flicker there.
  - It works on a screen wired to the unit (values from CAN) and on a screen
    in remote client mode (values from the bridge's MQTT topics).
- **Brightness slider** on the performance screen. The new brightness is
  applied while dragging and saved when the finger is lifted, so it is kept
  across restarts. Once it has been saved it takes precedence over
  `DIMMING_DEFAULT_BRIGHTNESS` in `secrets.h`. With dimming switched off in
  `secrets.h` the panel shows OFF instead of the slider.
- The screen returns to the main screen after 60 seconds without a touch, and
  when night mode switches it off, so it always wakes up on the main screen.
- Bridge: the bypass opening (`comfoair/bypass_state`, PDO 227) is now
  requested in the 10-minute cycle, like the other slow values.
- The swipe detection and the derived figures are in
  `src/ui/swipe_detector.h` and `src/comfoair/fan_stats.h`, each with a host
  test run by the CI.

### Changed
- `comfoair/bypass_state` is a retained topic, so a screen in remote client
  mode shows the bypass opening right after boot or a reconnect. With an older
  bridge the tile shows `--` until the bridge next publishes the value.
- The brightness is no longer written to the log at each change.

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
