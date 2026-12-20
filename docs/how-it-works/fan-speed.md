# Fan speed: the unit always wins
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
