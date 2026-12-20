# What the bridge sends, and how it checks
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

* The bridge must run v1.6.0 or later. It retains `comfoair/ventilation_mode` and `comfoair/operating_mode` (so the screen knows the mode right after boot). With a bridge that does not publish `ventilation_mode` the button still sends its command and falls back to `operating_mode` for what it shows, with the error described in [Auto and manual mode](../user-guide/auto-manual.md).
* A speed button pressed right after switching to AUTO is sent 3.5 seconds after that press. Returning to the schedule usually changes the speed at the unit, and the bridge ignores MQTT speed commands for 2 seconds after such a change (see [Fan speed: the unit always wins](fan-speed.md)).
