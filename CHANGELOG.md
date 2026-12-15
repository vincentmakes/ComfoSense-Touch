# Changelog

All notable changes to this project are documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [1.5.3] - 2026-12-15

### Fixed
- The bridge could report `fan_speed = 0` while the unit was still at another
  preset, and stay wrong until the next speed change. Three causes:
  - CAN frames without data (remote requests, which other ComfoNet devices
    such as a ComfoSense C send using the same CAN ID as the unit's data
    frame) were decoded as a value of 0. `decode()` now ignores RTR and
    zero-length frames for every PDO.
  - The unit only broadcasts the fan speed when it changes, and the bridge
    never asked for it. Fan speed (PDO 65) is now requested after every speed
    command and in the 10-minute RTR cycle.
  - CAN transmit flags were left uninitialized, so a command frame could be
    sent single-shot and silently dropped on a busy bus. The flags are now
    cleared, and a transmit that cannot be queued is logged.

### Added
- Speed commands are verified: if the unit does not report the requested
  speed within 3 seconds, the command is re-sent (at most twice).
- The log shows each fan speed change with the CAN frame that caused it, and
  any ignored non-data frame for the fan speed PDO.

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

[1.5.3]: https://github.com/vincentmakes/ComfoSense-Touch/compare/v1.5.2...v1.5.3
[1.5.2]: https://github.com/vincentmakes/ComfoSense-Touch/compare/v1.5.1...v1.5.2
[1.5.1]: https://github.com/vincentmakes/ComfoSense-Touch/compare/v1.5.0...v1.5.1
[1.5.0]: https://github.com/vincentmakes/ComfoSense-Touch/releases/tag/v1.5.0
