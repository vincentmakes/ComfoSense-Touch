# Auto and manual mode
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

What the bridge sends, and how it checks the unit's answer: see [Mode commands](../how-it-works/mode-commands.md).
