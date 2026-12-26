# Auto and manual mode
The unit has two modes, the same as on the ComfoSense C:

* **AUTO**: the unit follows its own schedule. A speed set by hand (minus, plus, BOOST, Home Assistant) is temporary: the unit goes back to the schedule by itself, after 2 hours by default.
* **MANUAL**: a speed set by hand stays until it is changed again.

The button at the top left of the screen shows the mode and a press switches to the other one. A small clock next to MANUAL means: auto mode with a temporary speed, as the unit's own display shows it. A press then goes back to the schedule:

| Button | The unit reports | A press sends |
| --- | --- | --- |
| **AUTO** (yellow) | `comfoair/ventilation_mode` = `auto`, no speed set by hand (`comfoair/operating_mode` = `auto`, or the unit's own boost or away timer) | `manual` |
| **MANUAL with a clock** (dark) | `comfoair/ventilation_mode` = `auto` and `comfoair/operating_mode` = `limited_manual`: a temporary speed | `auto`: back to the schedule, the temporary speed is dropped |
| **MANUAL** (dark) | `comfoair/ventilation_mode` = `manual` | `auto`: back to the schedule, a speed set by hand is dropped |
| **MODE** (dark) | nothing yet (first seconds after boot) | `auto` |

![Main screen with a temporary speed: MANUAL with a clock](../images/screen-main-temporary.png){ width="300" }

!!! note "Since 2.3.0"
    The look with the clock. Before, the button kept showing AUTO with a temporary speed, and going back to the schedule took two presses.

The unit reports two different things, and only the first one is the mode:

| Topic | CAN | Values | What it is |
| --- | --- | --- | --- |
| `comfoair/ventilation_mode` | PDO 56 | `auto`, `manual` | **The mode.** The button and the check of `auto` / `manual` commands use this |
| `comfoair/operating_mode` | PDO 49 | `auto`, `limited_manual`, `unlimited_manual`, `boost`, `away` | The speed timer that is running. `auto` = none, the unit follows its schedule. `limited_manual` = a speed set by hand, **in auto mode and in manual mode** |

Up to the first builds of v1.6.0 the button read the mode from `operating_mode`. With a speed set by hand the unit reports `limited_manual` there in both modes, so MANUAL pressed on the ComfoSense C was not shown, and MANUAL pressed on the screen fell back to AUTO although the unit had accepted it.

* **Minus, plus and BOOST never change the mode.** In AUTO they set a temporary speed, in MANUAL a lasting one. With a temporary speed the button shows MANUAL with the clock, whoever set the speed: this screen, the web app, a remote client, the ComfoSense C or Home Assistant.
* **To drop a temporary speed in AUTO before its 2 hours are over:** press the button once. For a lasting MANUAL from there, press it twice (AUTO, then MANUAL): the first press ends the temporary speed.
* **BOOST from the schedule returns to the schedule.** The button shows MANUAL with the clock while the boost runs. When a boost that was started in AUTO without a temporary speed runs out, the screen sends `auto` instead of a speed. In every other case it returns to the previous speed, as before.
* **Switching to AUTO during a boost ends the boost.** Switching to MANUAL at the ComfoSense C or from Home Assistant keeps it.
* **The button shows the unit's mode, not the last press.** A press is shown at once. For about 4 seconds the screen ignores a report that says the opposite (it is the mode from before the press), also for the clock after minus, plus or BOOST; after that it shows whatever the unit last reported. A mode change made at the unit, at the ComfoSense C or from Home Assistant is followed. While the unit runs its own boost or away timer the button shows no clock.

What the bridge sends, and how it checks the unit's answer: see [Mode commands](../how-it-works/mode-commands.md).
