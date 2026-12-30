# Screen renderer (PC)

This tool runs the firmware's touch screen on a PC and saves pictures of it. It compiles every `.c` file under `src/ui` (the four pages, the fonts, the images, the word lists) together with LVGL 9.1.0 and the repository's own `include/lv_conf.h`, draws into a 480 × 480 frame buffer in memory, and writes screenshots. A small script says what to show and when to take a picture. Touches and swipes go through a copy of the firmware's touch handling, so a script can press buttons and change pages as a finger would.

It made the 24 screen pictures of the website (`website/assets/screens/<page>-<lang>.png`), which are the same renders as `docs/images/screen-*.png`, and the six first-start pictures of its mounting animation (`network-first-<lang>.png`).

## What it needs

- A C compiler (`cc`) and a C++ compiler (`g++`), and `make`.
- `python3` with Pillow, which turns the screenshots into PNG files.
- The LVGL 9.1.0 sources. PlatformIO downloads them with the first `pio run` in the repository, into `.pio/libdeps/esp32s3/lvgl`, which is where the Makefile looks. Another folder can be given with `LVGL_DIR=<folder>`. The build stops with a message when the folder is missing or does not hold version 9.1.0.

## How to run it

From the repository root:

```bash
make -C scripts/screen-render -j8                       # build only
make -C scripts/screen-render run SCRIPT=scripts/site_en.txt OUT=/tmp/screens
```

`SCRIPT` and `OUT` are read from inside `scripts/screen-render` (that is what `-C` does), so give `OUT` as a full path. The pictures go only where `OUT` says; `make run` without `OUT` stops. The build goes to `scripts/screen-render/build/`, which git ignores; `make -C scripts/screen-render clean` removes it.

Make variables:

| Variable | Default | Meaning |
| --- | --- | --- |
| `SCRIPT` | `scripts/site_en.txt` | The script to run. |
| `OUT` | none | Folder for the pictures; created when missing. |
| `LVGL_DIR` | `$(SRC_ROOT)/.pio/libdeps/esp32s3/lvgl` | The LVGL 9.1.0 sources. |
| `SRC_ROOT` | two folders up (the repository) | The firmware tree whose `src/ui` and `include/lv_conf.h` are used. |
| `RUNFLAGS` | none | Options for the program, see below. |
| `M32` | off | `M32=1` builds a 32-bit program (needs `gcc-multilib`), so pointers and LVGL objects have the sizes of the ESP32-S3 and the `mem` figures are close to the device's. Its build goes to `build/m32/`. |

Program options (`RUNFLAGS="..."`): `--lang=XX` starts in that language (as `UI_LANGUAGE` or the stored choice; default `en`), `--rot180` takes the input path of the Rev 4 board (display rotated by 180°, the touch point flipped in the read as in `touch_read_state()`).

The program itself is `build/native/render SCRIPT OUTDIR [options]`. It writes `.ppm` files; `make run` converts them to `.png` with `topng.py` afterwards. The program ends with exit code 3 when a check in the script failed, and `make run` then stops before the conversion.

## The site's 24 pictures

```bash
for l in en de fr it nl es; do
  make -C scripts/screen-render run SCRIPT=scripts/site_$l.txt OUT=/tmp/screens
done
```

This writes `main-<lang>.png`, `performance-<lang>.png`, `settings-<lang>.png` and `network-<lang>.png` for the six languages. Each script sets the sample values (NETWORK: Wi-Fi on and connected to `MyHome`, portal closed, bridge, time from internet; setup Wi-Fi `ComfoSense-A1B2`, password `7KQ4-MXWP`, address `192.168.4.1`, as in the design `design/network-setup/screen/`), takes the main page, then swipes to the performance, settings and network pages as a finger would. The files are byte for byte the ones in `website/assets/screens/` (Pillow 13.0.0, `optimize=True`). To update the site and the documentation after a change of a screen, copy them to `website/assets/screens/` and the matching ones to `docs/images/` (`screen-network.png` is `network-en.png`). The two other NETWORK pictures of the documentation come from `scripts/docs_network.txt` (English): `network-portal.png` (START tapped, "Closes in 10 min", QR code) → `docs/images/screen-network-portal.png`, `network-wifi-off.png` (a tap on the switch: "Turn Wi-Fi off?") → `docs/images/screen-network-wifi-off.png`. The MAIN page with a temporary speed (MANUAL with the clock, English) comes from `scripts/docs_main.txt`: `main-temporary.png` → `docs/images/screen-main-temporary.png`. The same script makes the MAIN page with a fault of the unit (`SENSOR_ODA ERROR`): `main-error.png` → `docs/images/screen-main-error.png`.

The website's mounting animation ends with the first start of a new device: the NETWORK page with the setup Wi-Fi, its password and the QR code, not set up yet. These six pictures come from `scripts/site_first_start.txt`, one run per language. The picture is always written as `network-first.png`; copy it to `website/assets/screens/network-first-<lang>.png`:

```bash
for l in en de fr it nl es; do
  make -C scripts/screen-render run SCRIPT=scripts/site_first_start.txt OUT=/tmp/first/$l RUNFLAGS="--lang=$l"
  cp /tmp/first/$l/network-first.png website/assets/screens/network-first-$l.png
done
```

## The NETWORK page

```bash
for l in en de fr it nl es; do
  make -C scripts/screen-render run SCRIPT=scripts/network_states.txt OUT=/tmp/network/$l RUNFLAGS="--lang=$l"
done
make -C scripts/screen-render run SCRIPT=scripts/network_touch.txt OUT=/tmp/network/touch
```

`network_states.txt` shows the page in each state of the design (`design/network-setup/screen/`: idle, portal open, first start, Wi-Fi off, not set, the two messages, remote client) with the fit and glyph checks in each. `network_touch.txt` swipes through the four pages and back and checks what the switch, START / STOP and the messages ask for, that a swipe starting on a message changes nothing, the idle return held at the first start and a change of language while the portal is open. The QR code of `network-portal.png` decodes to `WIFI:T:WPA;S:ComfoSense-A1B2;P:7KQ4-MXWP;;` (e.g. `zbarimg`). `settings_dim_off.txt` checks the dimming note of the SETTINGS page (inside the panel, at most two lines).

## The unit's faults

```bash
for l in en de fr it nl es; do
  make -C scripts/screen-render run SCRIPT=scripts/unit_errors.txt OUT=/tmp/faults/$l RUNFLAGS="--lang=$l"
done
```

`unit_errors.txt` shows every text that `ErrorSet::screenLines()` (`src/comfoair/unit_errors.h`) makes in the place of the filter line and checks each with `errorfit`. The texts are copies: a changed name or line break there needs the same change in the script.

## Script language

One command per line: `<t> <command> [arguments]`. `t` is the simulated time in milliseconds at which the command runs; it must not go backwards, and the program starts at `t` = 1000. Between two commands the main loop runs once per simulated millisecond. Lines starting with `#` and empty lines are skipped.

### Input and pictures

| Command | What it does |
| --- | --- |
| `touch X Y` | Finger down at the screen point X, Y (pixels, x to the right, y down). |
| `move X Y MS` | The finger moves in a straight line to X, Y within MS milliseconds. |
| `release` | Finger up. The firmware sees the release 20 ms later, as with the real touch controller. |
| `shot NAME.ppm` | Saves the frame buffer as it is now as `OUT/NAME.ppm` (`NAME.png` after `make run`). |
| `end` | Stops the script. |

A swipe is `touch`, `move` and `release`, e.g. `1200 touch 400 240`, `1210 move 220 240 120`, `1400 release` for the next page. A tap is `touch` and then `release`; two taps on the same button need at least 50 ms between them (the firmware's debounce).

The firmware does not redraw the screen when a finger goes down; a button is drawn pressed only if something else asks for a redraw while the finger is on it. To take a picture of a pressed button, the touch has to be read first (the input is read every 5 ms): `touch` at T, `call refresh` at T+6, `shot` at T+8, then `release` (T+9 or later; this is what `website/tools/render_sim.py` does). This works for minus, plus, BOOST, the mode button, the profile button, an option of the open profile list, the four time steppers and the language button. The release then clicks the button as on the device (see "Stand-ins" for what a click does).

### Actions (`call ACTION`)

| Action | What it does |
| --- | --- |
| `sample_state` | The sample values of the pictures: speed 2, AUTO, no boost, 21.5 °C / 45 % inside, 8.3 °C / 62 % outside, filter in 87 days, 14:32, 19 Dec. 2026. |
| `fan0` … `fan3` | Fan speed 0 to 3; a shown boost timer is hidden, as when a boost ends. |
| `boost` | The boost fan picture, timer label unchanged. |
| `boost_min N` | The boost picture with `NN'` (N = 1 to 99) on the fan hub, as `ControlManager::updateDisplay()` shows a running boost. |
| `auto`, `manual` | The mode button as AUTO (yellow) or MANUAL (blue). |
| `temp` | The mode button as MANUAL (blue) with the clock right of it: auto mode, a speed set by hand. |
| `mode_unknown` | The mode button as MODE (before the unit's first report). |
| `profile N` | Temperature profile 0 NORMAL, 1 COOL, 2 WARM on the profile button. |
| `dd_open`, `dd_close` | Opens or closes the profile list. |
| `goto PAGE` | Shows `main`, `performance`, `settings` or `network` at once, without a swipe and without the slide (the firmware's own instant page change). Fails while a slide runs. |
| `lang CODE` | Language `en`, `de`, `fr`, `it`, `nl` or `es`, as at start-up. |
| `filter DAYS` | The filter line. |
| `filter_warn 0\|1` | The filter is due (1, the state at the start) or not (0). The warning icon is shown for this or for a fault. |
| `error TEXT` | A fault of the unit in the place of the filter line, as `ErrorDataManager` shows it; `\n` stands for a line break (`error SENSOR_ODA\nERROR`). The warning icon follows. `error none`: no fault, the filter line is back. |
| `date D M Y` | The date line. |
| `time HH:MM` | The clock. |
| `wifi L` | Wi-Fi icon level, -1 (not connected, also with Wi-Fi off) to 3. |
| `fan_data`, `fan_data_none` | The performance page with sample values, or with none (`--`). |
| `device_info`, `device_offline` | The DEVICE panel connected (firmware 2.0.0, IP, -55 dBm, MQTT connected) or not. |
| `bri N` | Brightness N % (5 to 100) on the slider and its text. |
| `dim_on`, `dim_off` | Dimming available or not (the brightness panel's two looks). |
| `night_on`, `night_off` | The night mode switch on or off (off greys the times and steppers). |
| `times HH:MM HH:MM` | The night window start and end. |
| `perm_on`, `perm_off` | Permanent night mode (`NTM_PERMANENT`) on or off. |
| `screen_on`, `screen_off` | The screen on or off (night mode); a touch turns it on. |
| `pwm_on`, `pwm_off` | Software PWM dimming (Rev 3): pages then change without the slide. |
| `refresh` | Asks for a redraw (`GUI_request_display_refresh()`). |
| `net KEY=VALUE ...` | Changes fields of the network view and hands it to `GUI_update_network_view()`, as `main.cpp` would. Keys: `on`, `locked`, `state` (0 off, 1 not set, 2 not connected, 3 connected), `ssid`, `portal`, `stop` (`portal_can_stop`), `min`, `ap`, `pass`, `addr`, `client`, `time` (0 none, 1 internet, 2 ventilation unit); `ssid=` is empty. `net zero ...` starts from the zeroed view. |

### Checks and measurements

A check prints `[check] ... ok` or `FAIL`; a failed check makes the program end with exit code 3.

| Command | What it does |
| --- | --- |
| `page NAME` | Check: the shown page is `main`, `performance`, `settings` or `network`. |
| `pagehook CALLS LAST` | Check: `screen_page_changed()` was called CALLS times, the last time for page LAST (0, 1, 2, 3). |
| `netreq NAME` | Takes the network screen's request (`GUI_take_network_request()`, as `loop()` will) and checks it: `none`, `wifi_on`, `wifi_off`, `start`, `stop`. |
| `netmsg NAME` | Check: the message shown on the network page, `none`, `off` (Turn Wi-Fi off?) or `client` (Wi-Fi stays on). |
| `netswitch 0\|1` | Check: the Wi-Fi switch shows off or on. |
| `netshown OBJ 0\|1` | Check: a named object (below) is shown, no hidden parent. |
| `holds 0\|1` | Check: `GUI_network_holds_page()`. |
| `maxlines OBJ N` | Check: a named label (e.g. `dimnote`, the brightness panel's note) is shown, inside its parent, in at most N lines. |
| `stubs N` | Check: N calls of the control manager (minus, plus, BOOST, mode, profile) since the start or the last `reset`. |
| `night ON HH:MM HH:MM ENABLE WINDOW` | Check: night mode on (1) or off (0), the window, and the number of switch and window changes the screen made. |
| `nighttext HH:MM HH:MM` | Check: the two time texts, and that each fits its slot. |
| `bricheck VALUE SAVES` | Check: brightness value and number of saves. |
| `britext TEXT` | Check: the brightness text (e.g. `25 %`). |
| `brimin N` | Check: no brightness below N was ever set. |
| `langis CODE [CHANGES]` | Check: the language, and how many times the screen changed it. |
| `textis OBJ TEXT` | Check: the text of `mode`, `boost`, `timer`, `filter`, `date`, `langbtn`, `dropdown` (all options) or `ddsel` (the selected option), or of a named label or button below (e.g. `setupbtn`, `netstatus`, `netcloses`); `\|` stands for a line break. |
| `ddopen 0\|1` | Check: the profile list is closed (0) or open (1). |
| `fitcheck` | Check: every language-dependent text of the four pages (on the network page every text) fits its place (a wrapped text: its lines, 12 px above its box's bottom and 8 px above what lies under it; 8 px from the QR code), also the mode button in its three states, the filter line for several day counts and the date for all months. |
| `errorfit` | Check: the fault text (`error`) has at most two lines, stays 8 px inside the top panel and 6 px from the warning icon (as the longest filter line, the Dutch one), its letters are in the font, and the icon is shown. Prints its width. |
| `glyphcheck` | Check: every letter of every shown text and of the whole word list of all languages is in the fonts. |
| `pressed OBJ` | Prints whether the object is in the pressed state (1), not (0), or not found (-1). |
| `coords NAME` | Prints `[coords] NAME X Y W H EXT`: the object's rectangle in screen pixels and its extended click area (pixels added on each side by the firmware). |
| `coords all` | The same for every name below that exists in the present state. |
| `measure FONT TEXT` | Prints the size of a text in `m14`, `small`, `font1` or `bold`. |
| `mem [LABEL]` | Prints the use of LVGL's memory pool. |
| `scrollcheck` | Prints every object of the shown page that could scroll. |
| `anims` | Prints the running animations and the LVGL tick. |
| `swipes` | Prints how many presses, swipes and slow drags the swipe detector saw. |
| `reset` | Sets the counters of the checks above back to 0. |
| `state` | Prints `[state] t=… page P lang L fan F timer T mode M profile N list 0\|1 bri B night 0\|1 HH:MM HH:MM wifi W net S N portal 0\|1 MIN msg K time T`: what the screen shows now (fan `0`…`3`, `boost` or `none`; timer text or `-`; mode `auto`, `manual`, `temp` (MANUAL with the clock) or `unknown`; `wifi` the last icon level set; `net` the Wi-Fi switch and the view's `state`; `portal` open and its minutes; `msg` `none`, `off` or `client`; `time` the view's time source). No check. `website/tools/render_sim.py` reads the start state of the site's pictures with it. |

`coords` names: `minus`, `plus`, `boost`, `mode`, `modeclock` (the clock right of it), `profile` (also `dropdown`), `list` (the open profile list), `item0` … `item2` (the part of the open list each option takes), `dot0` … `dot3` (page dots of the shown page), `main.dot0` … `network.dot3` (of a given page), `fan`, `hub`, `timer`, `insideTemp`, `outsideTemp`, `insideHum`, `outsideHum`, `wifi`, `filter` (the filter line or fault text), `warnicon`, `toppanel`, `brightpanel`, `slider`, `pct` (brightness text), `nightpanel`, `switch`, `startMinus`, `startPlus`, `endMinus`, `endPlus`, `startTime`, `endTime`, `lang` (language button), `langlabel`, `devicepanel`; network page: `netswitch`, `setupbtn`, `qrbox`, `qr`, `msgshade`, `msgbox`, `msgbtn0`, `msgbtn1`, the panels `netwifipanel`, `netsetuppanel`, `netoppanel`, and the labels `netssid`, `netstatus`, `nethint2`, `netapname`, `netcloses`, `netmode`, `nettime`, `netmsgtitle`. `scripts/coords_all.txt` prints them all.

The program also prints what the screen does: `[stub]` lines for each call to the firmware's C++ side, `[input]` lines for the touches, and `[warn]` when an animation is waiting outside a page slide (it would only play during the next slide, since nothing drives LVGL's tick).

## Stand-ins

The firmware's C++ side is not compiled. `harness.c` and `shim.cpp` stand in for it, and they are kept up to date by hand: when the code they copy changes, they must be changed too.

- `shim.cpp` is a copy of `lvgl_touch_read_cb()` in `src/main.cpp` with the real `src/ui/swipe_detector.h` and `src/ui/touch_point.h`.
- `harness_touch_read_state()` in `harness.c` follows `touch_read_state()` in `src/main.cpp` (the touch controller, 20 ms release delay, the Rev 4 flip). The main loop of `harness.c` follows `loop()`: `lv_timer_handler()`, `GUI_process_navigation()`, `GUI_process_display_refresh()`, and every 5 ms `lv_indev_read()`.
- `GUI_update_fan_speed_display_from_cpp()`, `GUI_update_mode_button_from_cpp()`, `GUI_update_temp_profile_display_from_cpp()`, `GUI_update_boost_timer_display()` and `GUI_apply_language__mode_button()` are copies of the ones in `src/comfoair/control_manager.cpp`.
- The control manager itself (`control_manager_increase_fan_speed()` and the others) only prints a line: a click on minus, plus, BOOST, the mode button or a profile changes nothing on the screen by itself. The script sets the state it wants to show with the actions above.
- `set_unit_error()` (`error`) follows `ErrorDataManager::setErrors()` in `src/comfoair/error_data.cpp`.
- The network view (`net`) stands for what `main.cpp` will fill from the Wi-Fi, portal and time code; the requests are only read and checked.
- The `screen_*` functions (brightness, night mode, screen on/off, page and language hooks) keep their values in `harness.c` instead of the `ScreenManager` and NVS.
- `stubs/Arduino.h` gives the UI sources `millis()` and `delay()`, which run on the simulated clock.

## Limits

- Pictures are always the full 480 × 480 screen.
- The values are fixed sample values; nothing comes from a unit, CAN or MQTT.
- The clock does not run: `sample_state` sets 14:32 and `time` another time; the date stays as set.
- The colours are those of the RGB565 frame buffer, converted to 8 bits per channel.
