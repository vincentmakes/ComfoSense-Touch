# CLAUDE.md

## Project Overview
ESP32-S3 firmware for ComfoAir Q ventilation (MVHR) control via CAN bus, with touch LCD display (LVGL) and MQTT integration. Supports two modes: normal (CAN-connected bridge) and remote client (MQTT-only display).

## Build
```bash
pio run                    # Build (PlatformIO)
pio run -t upload          # Flash
pio device monitor         # Serial monitor
```

### CI (`.github/workflows/ci.yml`, on every PR and push to `main`)
- `host-test`: the host tests in `test/host/` (fan speed arbiter, mode command, swipe detector, fan stats, fan data, wifi signal, night window, screen texts, MQTT feed guard, state cache) with `-Werror`. The screen texts test compiles `src/ui/i18n/strings.c` as C first (`gcc -std=c11 -c`), then links it. The fan data test compiles `src/comfoair/fan_data.cpp` itself, with `-I test/host/stubs` (a stand-in `Arduino.h`).
- `firmware`: `pio run -e esp32s3` in bridge and client mode, with `src/secrets_template.h` copied to `src/secrets.h` (client mode sets `REMOTE_CLIENT_MODE true` via `sed`; keep that `#define` line format in the template).
- `repo-checks`: `bash scripts/ci/repo_checks.sh` — `FIRMWARE_VERSION` in `src/version.h` must equal the top `## [x.y.z]` of `CHANGELOG.md` (a top `## [Unreleased]` skips it), no `secrets.h` tracked, `docs/haconfig/*.yaml` parse. Bump both together.
- `docs`: `pip install -r docs/requirements.txt`, `mkdocs build --strict` (any warning fails: broken link or anchor, missing image or snippet file, page missing from `nav`).
- `website`: `bash website/build.sh`, then `python3 website/tools/check_site.py website/_site` (fails on a missing local file, a missing screen picture for the `PAGES` × `LANGS` of `website/js/devices.js`, a missing `og:image` file, a model JSON that does not parse, or anything loaded from another host).
- The firmware built for a pull request can be downloaded from the run's artifacts (`firmware-bridge-placeholder-secrets` / `firmware-client-placeholder-secrets`, `firmware.bin`, kept 14 days); it has the placeholder Wi-Fi and MQTT settings of `src/secrets_template.h`, so it does not connect as-is. RAM and flash usage are in the run summary (step "Size summary").
- The LilyGo T5 client is maintained in another repository and is not built here.
- CI is documented here only, not on the documentation site (owner's wish).

## Documentation (MkDocs)
- **The owner's text and pictures are never removed or reworded.** Pages may be arranged and added to, with his agreement. No command lines, CI notes or how-to steps he did not write or ask for go on the site.
- Site `https://docs-comfosense.verdet.me`: `mkdocs.yml` at the root, pages in `docs/`, Material theme. Built and published by Cloudflare Pages from `main` (build command `bash docs/build.sh`, output `site/`, not committed); no deploy workflow.
- **README** = pitch, screenshots, what's new, features, what you need, quick start, links. Everything else goes on a page, not in the README. Links from the README to the site use the full `https://docs-comfosense.verdet.me/...` address.
- **Page map** (a change to a feature updates its page): screens → `user-guide/main-screen.md`, `performance-screen.md`, `settings-screen.md`; mode button → `user-guide/auto-manual.md`; languages → `user-guide/languages.md`; dimming / night mode → `user-guide/dimming-night-mode.md`; remote client → `user-guide/remote-client.md`; OTA / web log → `user-guide/web-log-ota.md`; `secrets_template.h` settings → `getting-started/configuration.md`; MQTT commands → `home-assistant/mqtt.md`; HA setup → `home-assistant/*.md`; speed arbitration → `how-it-works/fan-speed.md`; mode command checks → `how-it-works/mode-commands.md`; client feed / re-publish → `how-it-works/remote-client-feed.md`; board photos / research links → `getting-started/hardware.md` ("Board photos and research notes") and the home page; Rev 4 bring-up → `developer-guide/rev4-technical-guide.md`; roadmap → `docs/roadmap.md`; release notes include `CHANGELOG.md`.
- Run `mkdocs build --strict` before every docs commit. A new page goes into `nav` in `mkdocs.yml`.
- The HA files are shown from `docs/haconfig/*.yaml` with snippets (`--8<-- "docs/haconfig/mqtt.yaml"`): edit the yaml, never paste a copy into a page. `docs/haconfig/` and `docs/images/` keep their paths (CI, README).
- `exclude_docs` keeps out of the site: `docs/3d models/`, `*.drawio`, `*.pdf` (Zehnder's service manual, not re-published), `UserStories.md`, `claude.md`, `LILYGO-T5-CLIENT-PLAN.md`, `build.sh`, `requirements.txt`.
- Links from a page to a repository file that is not on the site: full `https://github.com/vincentmakes/ComfoSense-Touch/blob/main/...` URL (`%20` for the space in `docs/3d models`).

## Website (marketing site)
- One static page in `website/`, `https://comfosense-touch.verdet.me`. No npm at build time. Its own Cloudflare Pages project, separate from the docs site (the project named `comfosense-touch` is the docs one, root of the repository): root directory `website`, build command `bash build.sh`, output `_site` (not committed, in `.gitignore`). Documented here only, not on the documentation site.
- Facts and wording only from the README and the docs pages; no claim that is not there. The "Key Features" list of the main page is the owner's wording: do not reword it.
- In the main page's list (owner's decision): "Filter change alert" is split from "Sensors & data" (its own number, so no two markers share one) and "Night-time mode" is last, as it has no marker on the drawing.
- Three assembled models only (owner: no exploded view): wall display, desktop display (stand white), bridge box. Housings from the print files in `docs/3d models/` through `website/tools/convert_models.py` (no arguments: reads the two 3MF files, writes `assets/models/*.json`, byte for byte reproducible), assembled in `website/js/devices.js`; board, glass, antenna and holder are modelled in code.
- The 18 screen pictures in `website/assets/screens/` (`<page>-<lang>.png`) are the same renders as `docs/images/screen-*.png`: a changed screen needs new pictures in both places.
- Stills (`assets/stills/`, `tools/render_stills.js`, needs Playwright) are the fallback without WebGL: re-render them after a model, camera or marker change (then `tools/render_og.js` for `assets/og.png`). Tools: `website/tools/README.md`.
- Viewer (`js/viewer.js`): `<div class="viewer" data-viewer data-device="wall|desktop|bridge" data-page="main|performance|settings" data-lang="en…es" data-markers="labels|numbers|none">` with a still `<img class="viewer-still">`; attributes are observed. Buttons `data-viewer-for="<id>"` + `data-set-page` / `data-set-lang`. Feature lists `<ol data-features-for="<id>" data-page="…">` with `<li data-feature="<id>">`: a marker's number is the position of its `li`. Markers are defined in `devices.js`, display markers in screenshot pixels (480 × 480). Drag or arrow keys on the focused canvas turn the model (Home: start pose); without WebGL the still stays and nothing is focusable.
- Inter (`assets/fonts/`) and three.js (`js/vendor/`) are served from the site: no request to another host. Keep it that way (`check_site.py` fails otherwise).
- Colours: screen cyan and yellow; markers orange with white numbers.

## Architecture

### Modes
- **Normal mode** (`REMOTE_CLIENT_MODE=false`): Direct CAN bus to MVHR, publishes state to MQTT, receives commands from MQTT/touch
- **Remote client mode** (`REMOTE_CLIENT_MODE=true`): No CAN, receives all data via MQTT, sends commands via MQTT

### Key Data Flow
```
Touch/HA -> ControlManager -> ComfoAir::sendCommand() -> CAN -> MVHR
MVHR -> CAN -> ComfoAir::loop() decode -> MQTT publish + ControlManager update -> Display
```

### MQTT Topics
- State: `comfoair/<name>` (e.g., `comfoair/fan_speed`) — published by bridge from CAN data
- Commands: `comfoair/commands/<command>` (e.g., `comfoair/commands/ventilation_level_2`) — received from HA

### Important: The Unit Always Wins (fan speed arbitration)
Hard requirement from the owner: **the unit always wins over HA.** "Unit" = the MVHR, its display, its own schedule and the ComfoSense C on the bus. Everything arriving over MQTT (HA, the touch display in client mode) is the other side. All rules live in `FanSpeedArbiter` (`src/comfoair/fan_speed_arbiter.h`, header-only, no Arduino dependency) and are host-tested:
```bash
g++ -std=c++11 -Wall -Wextra -o /tmp/arbiter_test test/host/fan_speed_arbiter_test.cpp && /tmp/arbiter_test
```
Change the rules there, add a test case, and run it. Do not re-implement speed logic in `comfoair.cpp`.

- **Every speed command must go through `ComfoAir::issueFanSpeedCommand()`** (MQTT handlers via `handleFanSpeedRequest()`, touch via `sendCommand()`, re-sends). It sends the CAN command and calls `arbiter.onCommandSent()`.
- **Verification:** RTR for PDO 65 at +1.5s, decision at +3s. Re-send (max 2) **only** if the unit reported, after the poll, that it is still at the pre-command speed. Any other speed = changed at the unit → pending command dropped. No report = unknown → no re-send. Never add a blind "not at target → re-send".
- **Unit-wins window:** for 2s after a speed change the bridge did not command, every MQTT speed request is dropped. This kills HA echoes of unit-side changes (which would turn a schedule step, `auto` or a boost end into a manual override) and stale echoes reverting a second quick change at the unit.
- **Echo of our own command:** request equals `currentSpeed()` (CAN-confirmed) within 2s of our last command → dropped. Compared against the confirmed speed, not the last-sent one, so rapid 1→2→1 sequences are not falsely deduped.
- When a request is dropped by the unit-wins window or a command is given up/unconfirmed, `publishFanSpeed()` re-publishes the real speed so the client display drops its optimistic value.
- The unit only broadcasts PDO 65 (`fan_speed`) on change; the RTR after a command and in the 10-minute cycle is what keeps the bridge honest.

**HA side:** the reference config (`docs/haconfig/mqtt.yaml`) uses one MQTT `select` entity (`command_topic: comfoair/commands/ventilation_level`, `state_topic: comfoair/fan_speed`). Do NOT bring back an `input_select` synced with the fan speed sensor by automations: they echo unit-side changes back as commands and fire on HA restart / `unavailable`. Do NOT add echo-prevention conditions in HA automations either (e.g., comparing `trigger.to_state.state` to a fan speed sensor) — they silently block commands when the sensor value is stale or retained.

### Auto / manual mode (mode button, verified mode commands)
The unit has two modes, as on the ComfoSense C. **Manual is a whole mode, not "a speed was set by hand".**
- Protocol (aiocomfoconnect `set_mode()`, `PROTOCOL-RMI.md`, `PROTOCOL-PDO.md`): manual mode = SCHEDULE timer `08 01` (`84 15 08 01 …` start, `85 15 08 01` cancel). A speed set by hand = preset timer `01 01` (`ventilation_level_N`); in auto mode the unit ends it after its default of 2 hours, in manual mode it stays.
- **The mode is PDO 56 (`ventilation_mode`: 1 `manual`, 255 `auto`), NOT PDO 49.** PDO 49 `operating_mode` is the active preset timer: 255 `auto` (schedule), 1 `limited_manual` (a speed set by hand, **in auto and in manual mode**), 5 `unlimited_manual`, 6 `boost`, 11 `away`. Seen on the owner's unit: `manual` accepted (`MVHR answered command: ok`), PDO 49 still `limited_manual`; MANUAL pressed on the ComfoSense C also gives `limited_manual`. Never decide auto/manual from PDO 49 when PDO 56 is available, and never treat `limited_manual` as "not manual".
- **`auto` = `85 15 08 01`, THEN `85 15 01 01`, 300 ms apart.** Do not swap them or send them back-to-back: leaving manual mode can leave a temporary speed running, which only the second cancel removes.
- **Bridge:** `auto`, `manual` and `set_mode` go through `ComfoAir::sendModeCommand()` → `ModeCommand` (`src/comfoair/mode_command.h`, header-only, host-tested in `test/host/mode_command_test.cpp`): frames, poll of PDO 49 and PDO 56 at +1.5s (again at +2.25s if a needed answer is missing), decision at +3s. `manual`: confirmed by PDO 56 = manual, re-sent (max 2) only on PDO 56 = auto reported after the poll. `auto`: confirmed by PDO 56 = auto and PDO 49 = 255, re-sent on PDO 56 = manual or PDO 49 = 1/5 reported after the poll; boost/away/unknown on PDO 49 = blocked. Missing answer = no re-send. A unit that never reported PDO 56 is judged on PDO 49 alone (5 confirms manual, 255 confirms auto; manual is then never re-sent). Do not send these commands with `comfoMessage.sendCommand()` directly.
- `auto` and `boost_*` call `speedArbiter.cancelVerification()` (they take over the speed); `manual` does not. A speed command after `auto` cancels the pending auto check (newest command wins).
- **Mode button** (`ControlManager::toggleMode()`): shows AUTO / MANUAL from `ventilation_mode` (PDO 56), MODE until the first report. Only while `ventilation_mode` was never reported (`manual_flag_known` false, older bridge) it falls back to `operating_mode`: AUTO for `auto`/`limited_manual`, MANUAL for `unlimited_manual`, unchanged for boost/away. A press sends the other mode. Minus/plus/BOOST never change the shown mode. Do not make the button a local toggle: a press is optimistic, a contradicting report is held back while the command is in flight (`modeHoldActive()`, 4s), then `reconcileOperatingMode()` shows the unit's last report.
- Feedback path: PDO 56 → `ventilation_mode` → `ControlManager::updateManualModeFromCAN(is_manual)`; PDO 49 → `operating_mode` → `ControlManager::updateOperatingModeFromCAN(mode)` (keeps `unit_on_schedule` for the boost end). Directly on a wired screen, via the retained `comfoair/ventilation_mode` / `comfoair/operating_mode` topics in client mode (`ModeCommand::modeFromName()` also accepts the `unlimited_manu` of older bridges).
- PDO 49 and PDO 56 are only sent on change, and the bridge may miss the frame: `scheduleModePoll()` asks for both (`requestOperatingMode()` sends both RTRs) at boot and 1.5s after every speed command, `boost_*`, unit-side change of speed or PDO 49, and after an RMI frame another node sent to the unit (`noteForeignCommand()`, e.g. a button on the ComfoSense C; at most one poll per 5s), plus the 10-minute cycle.
- A screen boost started on the schedule (`boost_started_on_schedule`) ends with `auto`, otherwise with the previous speed.
- Client mode holds a speed command until 3.5s after sending `auto` (`AUTO_SETTLE_MS`): returning to the schedule usually changes the speed at the unit, which opens the bridge's 2s unit-wins window.
- The unit's reply to our RMI frames is logged by `ComfoAir::logCommandReply()` (`MVHR answered command …`).

### Touch screen pages (MAIN → PERFORMANCE → SETTINGS, swipe)
- **Pages:** `GUI_Page_t` + `page_screens[]` in `src/ui/Behaviour/GUI_Navigation.c`; swipe left = `GUI_request_page_step(1)`, right = `-1`, no wrap-around, refused while a slide runs. Screens: `screen.c` (main), `screen_advanced.c` (performance: layout constants + `tile_defs[]`), `screen_settings.c` (brightness, NIGHT MODE, DEVICE panels), shared helpers in `screen_widgets.c`. Page dots: `GUI_create_page_dots()`, `GUI_PAGE_DOTS_WIDTH`.
- **Swipes:** `SwipeDetector` (`src/ui/swipe_detector.h`, header-only, host-tested in `test/host/swipe_detector_test.cpp`) is fed every sample in `lvgl_touch_read_cb` (`main.cpp`). Do not switch to `LV_EVENT_GESTURE`: LVGL restarts its sum when one read moves < 3 px, and the touch callback reads each GT911 sample more than once, so slow swipes never add up.
- **Swipe coordinates = LVGL's widget coordinates:** LVGL 9.1 transforms the point the read callback returns by the display rotation (`indev_pointer_proc()`), so on Rev 4 (rotation 180) the flipped GT911 point in `touch_read_state()` is flipped back: the widgets see the raw GT911 point (taps work, keep that flip). Swipe detector and `GUI_swipe_blocked_at()` take the point through `lvgl_widget_point()` (`src/ui/touch_point.h`, same transform as LVGL) inside the callback; never feed them `data->point` directly.
- **Click-cancel:** a press that becomes a swipe (`SWIPE_LEFT/RIGHT`) or a slow horizontal drag (`SLOW_DRAG`: swipe distance and direction, but over `MAX_MS`) must never click the button it started on: `lv_indev_wait_release()` for all three, then a refresh on release so the pressed look is cleared. Presses starting on a `USER_1` object report nothing and are left to LVGL.
- `LV_OBJ_FLAG_USER_1` = "a press starting here is never a swipe" (`GUI_swipe_blocked_at()`; set on the brightness panel and slider; the panel is clickable so the hit test finds it). A press that wakes the screen is blocked too.
- The touch callback only requests the page; the screen is loaded by `GUI_process_navigation()` from `loop()` after `lv_timer_handler()`. Never load a screen from inside the indev read. It also returns to the main page after 60 s idle and while the screen is off, and closes the temperature-profile dropdown (top layer) before leaving the main screen.
- All screens are created once at boot (`GUI_initScreenContents()`) and never deleted (`lv_screen_load_anim(..., false)`): fixed 128KB LVGL pool.
- **LVGL tick:** nothing drives it in this firmware (no `lv_tick_inc` / `lv_tick_set_cb` elsewhere; redraws use `lv_refr_now()`). `drive_slide()` advances it with `lv_tick_inc()` only while the 200 ms slide runs. Under software PWM dimming (Rev 3, `screen_uses_software_pwm()`) the page changes instantly: a full-screen slide starves the PWM in `loop()` and the backlight flickers.
- **`LV_THEME_DEFAULT_TRANSITION_TIME 0`** (`include/lv_conf.h`): with no tick, theme transitions (press, scroll snap-back) never ran when started and played during the next slide. Keep it 0; do not add animations that need the tick. Objects that overflow by a pixel scroll: make them non-scrollable (`LV_OBJ_FLAG_SCROLLABLE`, e.g. the dropdown, the arcs).
- **Brightness:** NVS via `Preferences`, namespace `comfosense`, key `brightness`, read in `ScreenManager::begin()` (fallback `DIMMING_DEFAULT_BRIGHTNESS`). The slider applies live (≤ every 40 ms) and saves on release / press lost only (`saveBrightness()` writes only on change: flash wear). `setBrightness()` logs nothing on purpose (called per slider step). Minimum `BRIGHTNESS_MIN_PERCENT` (5, `src/screen/brightness_limits.h`, shared by UI and `ScreenManager`): slider range 5–100, `setBrightness()` clamps, `saveBrightness()` never stores less, `loadBrightness()` raises a stored value below it. `DIMMING_DEFAULT_BRIGHTNESS` is used as written while nothing is stored (slider text shows it, knob at the minimum).
- **Night mode panel:** `lv_switch` + four stepper buttons (`LV_EVENT_CLICKED`, 50 ms debounce, taps only). The theme gives `lv_switch` a 120 ms knob animation: `anim_duration` 0 on the switch (no LVGL tick, see above). No `LV_OBJ_FLAG_USER_1`: a swipe may start on it, click-cancel keeps it from toggling/stepping. All times are minutes of the day (0–1439), shown as HH:MM. Window logic `night_in_window()` / `night_step_time()` (one tap = `NIGHT_STEP_MINUTES` = 30, wraps 23:30 ↔ 00:00, skips the time equal to the other end) in `src/screen/night_window.h` (plain C, used by `screen_settings.c` and `ScreenManager`; host-tested in `test/host/night_window_test.cpp`, incl. every whole-hour window (24 × 24) at every minute of the day against the old hour expression; start == end = empty window).
- **Night mode in `ScreenManager`:** NVS keys `ntm_on` (Bool), `ntm_start_m`, `ntm_end_m` (UShort, minutes of the day; namespace `comfosense`), each falls back to `secrets.h` (`NTM_START_HOUR` / `NTM_END_HOUR` × 60). The hour keys `ntm_start` / `ntm_end` of early 1.8.0 builds are no longer read or written (an hour must never be read as minutes). A stored window that is not the `secrets.h` one and not valid (`night_window_valid()`: both 0–1439, multiples of 30, start ≠ end) is replaced by the `secrets.h` hours and rewritten on the next save. `setNightTimeModeEnabled()` / `setNightTimeWindow()` apply at once and save 3 s after the last change (`saveNightModeIfDue()` at the top of `loop()`, before its early returns; writes only keys that differ from what `begin()` would read). They must never blank the screen under the finger: `resyncNightTimeState()` takes the window state without the edges of `updateNightTimeState()` and starts the wake timer (`last_touch_time`) inside the window. `NTM_PERMANENT` and the wake duration stay `secrets.h`-only.
- **Data:** `FanDataManager` (`src/comfoair/fan_data.{h,cpp}`) gets every decoded value (`ComfoAir::loop()`; MQTT topics in client mode), updates widgets at most once a second. It talks to the screen through `src/ui/fan_data_view.h` only (plain C, no LVGL; included by `GUI.h`), so it is host-tested in `test/host/fan_data_test.cpp`; keep it that way. Derived figures (specific power, flow balance, heat recovery) only in `FanStats` (`src/comfoair/fan_stats.h`, header-only, host-tested in `test/host/fan_stats_test.cpp`). `bypass_state` (PDO 227), `power_consumption_ytd` (PDO 129) and `ah_ytd` (PDO 214) are retained and polled as steps 6–8 of the 10-minute cycle. DEVICE panel: `updateDeviceInfo()` in `main.cpp` → `GUI_update_device_info()`, every 5 s.
- **Languages (EN, DE, FR, IT, NL, ES):**
  - `src/ui/i18n/strings.{h,c}` is the only place for screen text: one table per language, indexed by `GUI_StringId`. No string literals for user-visible text in the screens. The word list follows Zehnder's naming (ComfoAir Q user manuals, ComfoSense C manual): do not reword a term without the owner.
  - Labels are made with `GUI_create_label_tr()` or bound with `GUI_bind_text()` (static table, no allocation). `GUI_apply_language()` re-sets the bound labels and calls the hooks `GUI_apply_language__screen()` (filter line, date, profile button options), `GUI_apply_language__settings()` (language button, OFF, DEVICE rows) and `GUI_apply_language__mode_button()` (`control_manager.cpp`). It returns while the screen is NULL (headless). A language change never creates or deletes a widget.
  - Fonts: the companion fonts `*_extra.c` in `src/ui/Content/assets/fonts/` hold only the non-ASCII letters and are set as LVGL fallbacks of `defaultsmall_1`, `largebold_1` and `GUI_font_montserrat_14` (a RAM copy of `lv_font_montserrat_14`, made in `GUI_initFonts()`; the theme uses it; LVGL is not modified). The originals' glyph data is untouched. A new non-ASCII letter → add it to `GUI_FONT_EXTRA_CHARS` in `src/ui/i18n/font_chars.h` and run `scripts/fonts/generate_fonts.sh`; the host test fails on a missing or unused letter.
  - Every new or changed text must fit in all six languages (the PC renderer's fit check): tile captions 134 px (10 px from the left, may end 4 px before the tile's right edge, `TILE_CAPTION_W`, fixed slot that clips), temperature profile button 102 px (no symbol, LVGL centres the text). A term too long for its slot is shortened with a dot, Zehnder style, with the owner's agreement.
  - On-screen words are not MQTT names: topics, command names and HA entities stay as they are.
  - Choice: NVS key `lang` (namespace `comfosense`, 2-letter code), saved 3 s after the last tap (`saveLanguageIfDue()` at the top of `loop()`, only on change); fallback `UI_LANGUAGE` in `secrets.h`, `"en"` when missing; applied in `setup()` after `GUI_init()`, before the first frame. Language button: title line of the DEVICE panel, `LV_EVENT_CLICKED`, 50 ms debounce, no `LV_OBJ_FLAG_USER_1`.
- **Wi-Fi icon:** drawn in code (`wifi_icon_draw_cb` in `screen.c`, geometry of the former image). Level from `wifiIconLevel()` (`src/wifi/wifi_signal.h`, header-only, host-tested in `test/host/wifi_signal_test.cpp`): -80/-70/-60 dBm, 3 dB hysteresis down. `WiFi::updateWiFiIcon()` re-reads the RSSI every 5 s and calls `GUI_set_wifi_level()`, which redraws only on a change.
- The black hub circle `GUI_Button__screen__centerfan` on the main screen stays (owner's wish: it hides how the blades meet).
- New GUI entry points must stay headless-safe: `GUI_process_navigation()` / `GUI_settings_init_brightness()` / `updateDeviceInfo()` are only called under `hasDisplay()`, `FanDataManager` and `updateWiFiIcon()` check `hasDisplay()`, the GUI functions return while their screen is NULL.

### MQTT Publishing
- Bridge: every decoded value goes through the publish-on-change table in `ComfoAir::loop()` (`lastPublished[]`), which is reset every 10 s (`HEARTBEAT_INTERVAL_MS`), so a value the unit sends often is re-published at least every 10 s. Never rely on a single delivery: at QoS 0 HA or the client can miss one publish, and a publish while MQTT is down is lost (`writeToTopic()` returns, the table counts it as sent).
- The unit sends `operating_mode`, `ventilation_mode`, `temp_profile`, `remaining_days_filter_replacement` and `fan_speed` only on change (plus the 10-minute poll). `ComfoAir::publishMainState()` re-publishes their last decoded value (retained, state topics only, never a command) after every MQTT (re)connect (`mqtt->connectCount()` changed) and every 60 s; `fan_speed` via `publishFanSpeed()`, skipped while `speedArbiter.verificationPending()` or less than 5 s after a speed command; `temp_profile` skipped for 5 s after a `temp_profile_*` command. Works with `mqtt == nullptr`.
- Last decoded values live in `StateCache` (`src/comfoair/state_cache.h`, header-only, fixed arrays, host-tested in `test/host/state_cache_test.cpp`): the 4 main-screen values above and the 12 performance values, with the retain flag of the normal publish path. Keep its retain flags equal to the `retain` list in `ComfoAir::loop()`.
- `comfoair/commands/publish_performance` (no payload): `ComfoAir::publishPerformance()` publishes the 12 performance values it knows at once (state only, no CAN frame). The client sends it when the PERFORMANCE page opens and after a reconnect while it is shown (`requestPerformanceValues()` in `main.cpp`, from `loop()` after `setGroupActive()`, never from an MQTT callback). An older bridge does not answer.
- After every `temp_profile_*` command (MQTT and touch, `dispatchCommand()`) the bridge asks for PDO 67 1.5 s later (`processProfilePoll()`, one-shot).
- Only retain key topics: `fan_speed`, `operating_mode`, `ventilation_mode`, temps, humidity, `temp_profile`, filter, errors, `bypass_state`, `power_consumption_ytd`, `ah_ytd`
- Retaining ALL topics floods the broker with disk writes and slows command delivery

### CAN Bus
- 50kbps, extended frames, via TWAI driver (GPIO6 TX, GPIO0 RX)
- CAN processing throttled to every 10ms in main loop
- RTR requests for slow data (filter days, target temp, bypass, operating mode, temp profile, fan speed) every 10 minutes
- `decode()` ignores RTR and zero-length frames. An RTR frame has the same CAN ID as the unit's data frame but no payload, so decoding it yields a phantom 0 (e.g. `fan_speed = 0`). Other ComfoNet devices (ComfoSense C) send them. Do not decode a frame without checking `frame->rtr`
- **CAN frames are sent single-shot (`tx_msg.ss = 1` in `twai_wrapper.h`). Do NOT turn on automatic retransmission.** It was tried in an early 1.5.3 build (flags cleared to 0) and the bridge stopped sending and receiving on the owner's bus: a frame that cannot get through was retried forever, the TX queue blocked and the controller went bus-off. A dropped frame is handled above the driver: `FanSpeedArbiter` / `ModeCommand` check commands against the unit, re-send on evidence, and repeat an unanswered poll once
- `twai_message_t` must still be zero-initialized before the flags are set — its `ss` / `self` / `dlc_non_comp` bits are otherwise stack garbage
- **Bus-off recovery:** `twai_initiate_recovery()` leaves the driver STOPPED; `twai_start()` must follow (on `TWAI_ALERT_BUS_RECOVERED`, plus the once-a-second `ensureRunning()` check). Without it one bus-off stops all CAN traffic, RX included, until reboot

### Remote client MQTT feed
- **Refresh / guard:** `MainFeedGuard` (`src/mqtt/main_feed_guard.h`, header-only, host-tested in `test/host/main_feed_guard_test.cpp`), driven by `runFeedGuard()` in `main.cpp`. `REFRESH` every 60 s while connected: `MQTT::refreshTopics()` sends SUBSCRIBE again for the main-screen topics (`MAIN_SCREEN_TOPICS[]`) and the broker re-sends their retained values. Postponed (not skipped) while `ControlManager::commandInFlight()` (a speed / profile command waiting, a mode hold, or any command sent < 5 s ago). `RECONNECT` (`MQTT::reconnect()`) after 3 refreshes in a row without a `fan_speed` message, never before the first `fan_speed` of the connection. A refresh answer that changes the shown speed or mode is logged `MQTT: refresh corrected ...`; keep that line, it is the owner's evidence.
- **Performance group:** the 12 performance topics are `MQTT::GROUP_PERFORMANCE`, quiet (not logged), subscribed only while the PERFORMANCE page is shown. `show_page()` (`GUI_Navigation.c`) calls `screen_page_changed(page)` once per page change (swipe, instant change under software PWM, idle / night return; weak default there); `main.cpp` only notes the page, `applyPageChange()` in `loop()` calls `setGroupActive()` and, when the page is left, `FanDataManager::forgetRemoteValues()` (tiles show `--` until fresh values arrive; extract / outdoor temperature are kept, they come from main-screen topics). Never switch the group from inside LVGL. A wired screen ignores the hook.
- **`MQTT` wrapper:** per subscription a group, a quiet flag and whether the last SUBSCRIBE was written; failed ones are retried every 5 s from `loop()`; `subscribeTo()` while connected subscribes only that topic; `loop()` reads up to 16 waiting packets or 10 ms per call. A message that fills PubSubClient's buffer exactly is dropped before the payload is terminated (the terminator would land one byte past the buffer). One log line per message (`MQTT rx <topic> = <payload>`), none for quiet topics; `mqtt.cpp` logs through `LogSerial` (OTA log). The bridge's command subscriptions use the same wrapper (`GROUP_MAIN`, not quiet).
- **No flip-back before a command is sent (client mode):** while `fan_speed_command_pending`, `updateFanSpeedFromCAN()` ignores a report that differs from `pending_fan_speed` (the 2 s `COMMAND_DEBOUNCE_MS`); the same for `updateTempProfileFromCAN()` while `temp_profile_command_pending`. Once sent, the bridge decides (unit wins, it re-publishes the real speed when it drops the command).
- The client's `fan_speed` callback ignores a payload that is not `0`–`3` (an empty retained message would otherwise show speed 0).

## Key Files
- `src/main.cpp` — Main loop, MQTT subscriptions (client mode), manager wiring
- `src/comfoair/comfoair.cpp` — CAN processing, MQTT command subscriptions
- `src/comfoair/fan_speed_arbiter.h` — Fan speed arbitration rules (unit always wins); test in `test/host/`
- `src/comfoair/mode_command.h` — auto / manual command sequence and verification; test in `test/host/`
- `src/comfoair/message.cpp` — CAN frame encode/decode, command definitions
- `src/comfoair/control_manager.cpp` — Fan speed/boost/temp profile, touch event handling
- `src/comfoair/fan_data.{h,cpp}`, `src/comfoair/fan_stats.h`, `src/ui/fan_data_view.h` — Performance screen values and derived figures; tests in `test/host/`
- `src/comfoair/state_cache.h` — Bridge: last value of the re-published main-screen values and of the performance values; test in `test/host/`
- `src/mqtt/main_feed_guard.h` — Remote client: refresh of the main-screen values every 60 s, reconnect on a silent `fan_speed`; test in `test/host/`
- `src/ui/swipe_detector.h` — Swipe recognition; test in `test/host/`
- `src/ui/Content/screens/screen_advanced.c`, `screen_settings.c`, `src/ui/Behaviour/GUI_Navigation.c` — Performance and settings screens, page changes
- `src/wifi/wifi_signal.h` — Wi-Fi icon level from the RSSI; test in `test/host/`
- `src/screen/night_window.h` — Night mode window and hour steppers (plain C); test in `test/host/`
- `src/ui/i18n/strings.{h,c}`, `font_chars.h` — Screen texts in six languages, date and filter line formats (plain C); test in `test/host/`
- `scripts/fonts/generate_fonts.sh` — Makes the companion fonts with the accented letters
- `src/screen/screen_manager.cpp` — Backlight, dimming, night mode, brightness in NVS
- `src/comfoair/commands.h` — CAN command byte arrays
- `src/mqtt/mqtt.cpp` — MQTT client wrapper (PubSubClient)
- `src/ui/` — LVGL UI (C code), touch handling
- `src/secrets.h` — WiFi/MQTT credentials (not committed)
- `website/index.html`, `website/js/viewer.js`, `website/js/devices.js` — Marketing site: the page, the 3D viewer, the models, cameras and markers
- `website/tools/` — Model converter, still renderers, site check (`website/tools/README.md`)

## Common Pitfalls
- `Serial` is actually `LogSerial` (serial_logger.h) which also writes to OTA log buffer — don't remove serial logging without understanding this
- `sendCommand()` in message.cpp previously leaked `new std::vector` per call — use stack allocation instead
- MQTT socket timeout must be low (2s) to avoid blocking main loop (default PubSubClient is 15s)
- The LVGL memory pool is fixed at 128KB with no expansion — avoid unnecessary widget creation/destruction
- **Headless mode (no display):** All GUI update functions (`GUI_update_fan_speed_display_from_cpp`, etc.) must guard with `if (!hasDisplay()) return;` — LVGL is not initialized in headless bridge mode and calling `lv_obj_*` on null pointers crashes
- **MQTT subscriptions:** PubSubClient's `subscribe()` can silently fail when many subscriptions are sent in rapid succession (TCP write buffer overflow). `mqtt.cpp` tries each up to 3 times, yields every 4 subscriptions and retries the failed ones every 5 s until they succeed
