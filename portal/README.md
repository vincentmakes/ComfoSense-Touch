# Setup portal (web page)

The page the device serves at `/setup`: Wi-Fi, operating mode, MQTT, time
zone, screen and device settings, in six languages. It talks to the device
over the small HTTP API below. It never loads a script, style, font or
picture from another host, and on the device's own setup Wi-Fi it makes no
request to another host at all, so it works there without internet. The one
exception: on the home network the Firmware card reads
`https://comfosense-touch.verdet.me/firmware/firmware.json` and, after a
press on Update, the update file next to it (see "Firmware card" below).

- `web/index.html`: the page (CSS, markup, script). Two placeholders take the
  texts and the time zones.
- `web/i18n.json`: the texts, one list per text in the order en, de, fr, it,
  nl, es. A list with one entry is a new English text waiting for the owner's
  wording; the page shows it in English in every language.
- `web/zones.json`: the time zones with their POSIX text. Made by
  `python3 scripts/portal/make_zones.py` from the machine's tzdata, run once
  and committed.
- `app/index.html`, `app/fonts/`, `app/icons/`: the web app at `/app`, see "Web app" below.
- `tools/mock_device.mjs`: a stand-in for the device (plain node), `POST /update`
  included. At `/` it serves the firmware's web log page itself, read from
  `src/ota/ota.cpp` (the pieces `R"HTML( ... )HTML"` of `serverIndex`), with
  stand-ins for its `GET /logs` and `POST /restart`.
- `tools/test_portal.mjs`: browser tests against the stand-in (Playwright). The
  marketing site is answered by `page.route()`: no test reaches the internet.

## Build

```bash
python3 scripts/portal/build.py                 # writes src/portal/portal_page.h and app_page.h
python3 scripts/portal/build.py --check         # fails when a header is out of date
python3 scripts/portal/build.py --html page.html   # also writes the setup page, to look at it (--app-html: the app)
```

The header holds the gzipped page (`PORTAL_PAGE_GZ`, `PORTAL_PAGE_GZ_LEN`)
and the SHA-256 of the page. Commit it with every change in `web/`. The
build refuses more than 24 KB of gzip (20 KB until 2.1.0; the Firmware card
needed more).

## Look at it, test it

```bash
node portal/tools/mock_device.mjs --scenario first   # or home, box, client; then open http://127.0.0.1:8080/setup
node portal/tools/test_portal.mjs                    # all tests; a word as argument runs only the matching ones
node portal/tools/replay_save.mjs                    # the page's save bodies: firmware rules vs. stand-in
```

The stand-in serves the bytes of `src/portal/portal_page.h`, so build first.
Scenarios: `first` (first start, setup Wi-Fi), `home` (configured, on the
home network, page in German), `box` (bridge box, no screen), `client`
(`home` as a remote client). `box` is a box at its first start; the tests ask
for one that was set up with the option `set_up` of `/__test/scenario`
(`{"name":"box","set_up":true}`), and for a disabled one with `bridge_off`
as well (`bridge_fail`: its switch cannot be saved, 500). A join fails
when the Wi-Fi password starts with `wrong`. The tests need Playwright with
Chromium; they are not part of CI. `replay_save.mjs` needs node and g++ only:
it makes save bodies with the page's own `body()`, sends them to the
stand-in and through the firmware's `applyForm()` (`replay_form.cpp`), and
prints a table of both answers (not part of CI either).

## HTTP API

On the device's one web server, port 80. JSON answers are `application/json`,
UTF-8, `Cache-Control: no-store`. Every `POST` carries the header
`X-Requested-With: ComfoSense`; without it the device answers 403.
Every `/api/…` request, every `POST` (also `/restart` and `/update` of the
web log page) and `GET /logs` need a `Host` that is the device's station
address, its setup Wi-Fi address, its own mDNS name (`comfosense-bridge.local`
or `comfosense-<id>.local`, see `host` below) or `comfoesp32.local` (with or
without `:80`; since 2.1.0 only the bridge answers mDNS for that old name);
any other `Host` gets 403. Exception, a `GET` under another `Host`:
`/setup` → 302 to `http://<the address it was reached on>/setup`, `/` → 302
to `http://<address>/` (to `/setup` while the setup Wi-Fi is open); any other
path → 302 to `/setup` while the setup Wi-Fi is open (phones' captive portal
checks), else 404. While the setup Wi-Fi is open, `GET /` on its own address
(`http://192.168.4.1/`, as the NETWORK screen shows it) → 302 to `/setup`;
the web log page is `/?log=1` there (the page's link), and `/` on the home
network is unchanged.

| Request | Answer |
| --- | --- |
| `GET /setup` | The page (`Content-Encoding: gzip`). |
| `GET /api/state` | `{"fw","screen","rev","configured","ap","wifi_joined","ip","rssi","mqtt_ok","time","host","id","c":{…}}`. `host`: the own mDNS name (`comfosense-bridge.local`, `comfosense-a1b2.local`), `id`: the 4 lower-case hex digits of the last two MAC bytes (the end of the setup Wi-Fi name). `rev`: `"Rev 3"` or `"Rev 4"` (the touch board), `""` for a bridge box (`screen` false). `ap` true = reached over the setup Wi-Fi. `time`: `net`, `unit` or `none`. `ip` "" and `rssi` 0 while not joined. `c`: `wifi_on`, `ssid`, `wifi_pass_set`, `mode` (`bridge` / `client`), `mqtt_on`, `mqtt_host`, `mqtt_port`, `mqtt_user`, `mqtt_pass_set`, `mqtt_prefix`, `tz`, `lang`, `dim_on`, `brightness`, `night_on`, `night_start`, `night_end`, `night_always`, `wake_s`, `filter_days`, `name` (the optional device name, "" when none), `bridge_off` (true = a bridge box disabled with `POST /api/bridge`; the saved choice, always false with a display or as a remote client). Never a password. |
| `POST /api/scan` | `{"ok":true}`, starts a Wi-Fi scan. During a join test none is started (it could break the test): `GET /api/scan` then gives an empty list. |
| `GET /api/scan` | `{"scanning":true}` while it runs, then `{"scanning":false,"nets":[["MyHome",-52,true],…]}` (name, dBm, needs a password), strongest first, no duplicates. |
| `POST /api/save` | Form body (`application/x-www-form-urlencoded`): `wifi_on`, `ssid`, `wifi_pass`, `mode`, `mqtt_on`, `mqtt_host`, `mqtt_port`, `mqtt_user`, `mqtt_pass`, `mqtt_prefix`, `tz`, `lang`, `dim_on`, `brightness`, `night_on`, `night_start`, `night_end`, `night_always`, `wake_s`, `filter_days`, `name` (switches `0` / `1`, times in minutes of the day). A bridge box sends no `wifi_on`, `mode` or screen fields (it sends `name`). `name`: spaces at both ends are removed, then at most 24 bytes of UTF-8, no control character (C0, DEL, C1), empty = no name; else the error `name`. Needs no restart. Answer 200 `{"ok":true,"restart":false,"join":true}` or 400 `{"ok":false,"errors":["mqtt_host",…]}`. |
| `GET /api/devices` | `{"self":{"id","name","role","rev","fw","ip","host"},"others":[{…},…]}` (same fields; `role` `bridge` / `client`). `others`: the other devices on the same MQTT broker and topic prefix, at most 8, in the order they were first seen; empty while MQTT is not connected. |
| `GET /api/join` | `{"state":"trying"}`, `{"state":"ok","ip":"192.168.1.42"}`, `{"state":"failed"}`, or `{"state":"idle"}` (no join test since the start). |
| `GET /app` | The web app (`Content-Encoding: gzip`), and its other files at the paths of `APP_ASSETS` (`src/portal/app_page.h`; cached for good, each path has a hash of the file). A bridge only: 404 on a remote client, as the next two. A disabled bridge box answers 404 to all three as well. |
| `GET /api/live` | What the screen's MAIN and PERFORMANCE pages show: `{"fw","name","lang","speed","boost","boost_min","mode","mode_temp","profile","in_temp_x10","in_hum","out_temp_x10","out_hum","filter_days","filter_line","filter_warn","error","error_line","time","date","wifi","screen","unit","perf":{…}}`. `mode`: the word on the mode button, `"auto"`, `"manual"` or `""` (MODE, not reported yet). `mode_temp` (always sent): true = MANUAL with the clock, the unit is in auto mode with a speed set by hand for a while (minus, plus, BOOST, or at the unit); `mode` is then `"manual"`. `error`: a fault of the ventilation unit is active (always false while `unit` is false). `error_line`: sent only then, the fault's name as on the unit's own display, in the lines the screen shows it (at most two, `\n` between them; at most 26 characters, ASCII), e.g. `"SENSOR_ODA\nERROR"`; the page shows it in the place of the filter line; not translated. A value that is not known has no key; while `unit` is false (nothing heard of the ventilation unit) none of its values has one. `?lang=xx`: language of `date` and `filter_line`, else the device's. |
| `POST /api/app/press` | Form body: `b` = `minus`, `plus`, `boost`, `mode` (with `v` = `auto` / `manual`, the wanted mode, never a toggle: `auto` does nothing while `mode` is `"auto"`, `manual` nothing while it is `"manual"` without `mode_temp`; with `mode_temp`, `auto` goes back to the schedule and `manual` makes manual mode last) or `profile` (with `v` = `0` normal, `1` cool, `2` warm), optional `lang` as above. Answer 200 = the JSON of `/api/live` after the press; 400 `{"ok":false}` for anything else. |
| `POST /api/bridge` | Form body: `on` = `0` (disable the bridge: no CAN, no MQTT) or `1` (enable it). Answer 200 `{"ok":true}`, then the device restarts about 1.5 s later, also when the value did not change. 400 `{"ok":false}`, nothing saved, no restart: `on` missing or anything else, a device with a display, a remote client, or a box that was never set up. 500 `{"ok":false,"errors":[]}`: the setting could not be written, no restart; the old choice stays, also in `c.bridge_off`. `POST /api/save` never changes it. |
| `POST /api/restart` | `{"ok":true}`, then the device restarts. |
| `POST /api/erase` | `{"ok":true}`, erases the settings and restarts. |

Passwords: an empty `wifi_pass` with the same `ssid` keeps the stored one;
with another `ssid` it means an open network. An empty `mqtt_pass` keeps the
stored one while `mqtt_user` is not empty; an empty `mqtt_user` means no
login.

`restart` true: the device restarts about 1.5 s after answering. `join` true:
the device now tries to join the Wi-Fi, and `restart` is false even when the
saved settings need one (first start, a new mode, …): the join test comes
first, so the page can show its result. The device then restarts by itself
about 5 s after the test succeeded, or, when it failed, once the setup Wi-Fi
has closed; a later save while that restart is still owed answers
`restart` true (or `join` true again).

`POST /update` (web log page) answers `OK` and restarts only when the new
firmware was written completely; otherwise `FAIL`, no restart, the device
keeps the firmware it has. A file that is not an application image (its first
bytes are checked, `src/ota/update_image.h`; for example a release's
`-factory.bin`) is not written at all: the answer is
`FAIL: not an update file`, no restart. An answer other than `OK` is a
failure.

What the page does:

- Every request has a timeout (8 s; 3 s for one poll). The first load shows
  "No answer from the device." with Try again when it fails.
- Scan: one at the start and on "Search again", asked once a second, given up
  after 15 s. The list stays usable ("Other network…").
- Join: asked once a second for 40 s. Five polls in a row without an answer:
  the phone has probably lost the setup Wi-Fi, the page says so (not as an
  error).
- Restart: "The device restarts", after 8 s the state is asked every 2 s and
  the page reloads when the device answers.
- Links to the device's other pages: two round buttons (`.nav`) at the right
  of the header, after the language select, 44 × 44 px each, 8 px apart. Gear and
  console are drawn at 28 px, the web app's icon at 24 px (`.mark`: its thicker
  lines look larger).
  `#app-link` goes to `/app` and is shown only when `c.mode` is `bridge` and
  `c.bridge_off` is false (a remote client has no web app); `#log-link` goes to
  `/?log=1`, the web log page. No visible text: their names are the texts
  `app_link` ("Web app") and `log_link` ("Web log and firmware update"), set as
  `aria-label` and `title` (attribute `data-ta`, checked by the build like
  `data-t`). Where the title leaves no room (phones), the select and the
  buttons go on a line of their own.
- The web log page has the same buttons at the right of its header: `#app` with the
  same rule, and the gear to `/setup`, named "Web app" and "Settings (setup
  page)". Its CSS is a copy: change both.
- Icons: gear and console are the Material paths of the web app (`app/icons/`);
  the web app's icon is the project's mark, the two paths of
  `design/logo/logo/mark-small-dark.svg` copied unchanged, in its own colours.
- "Disable the bridge" / "Enable the bridge" (`#bridge`, in `sec-device`): shown
  only on a bridge box that is set up (`screen` false, `configured` true,
  `c.mode` `bridge`). It asks in the page's dialog, sends `POST /api/bridge`
  and waits for the restart as above. While `c.bridge_off` is true the page
  shows the chip "Bridge disabled" and a note that nothing is sent to or read
  from the ventilation unit and that MQTT is off, and the "Web app" link is
  hidden. The web log page says "Bridge (disabled)" and hides its link too.
- At the very bottom, one line that is not translated: `ComfoSense Touch ·
  Vincent Verdet · comfosense-touch.verdet.me` (link to the site, new tab).
  The owner's rule: this credit line stays; `scripts/ci/repo_checks.sh`
  fails without his name in `web/index.html`, `app/index.html` and
  `src/ota/ota.cpp`.

## Web app (`/app`)

The pages MAIN and PERFORMANCE of the touch screen in the browser, live, also
for a bridge box without a screen: a replica of the 480 × 480 screen, scaled to
the window (at the top of a window taller than wide, else centred). It talks
to the device only.

- `app/index.html`: the page (CSS, markup, script). Positions, sizes and
  colours are those of `src/ui/Content/screens/screen.c`, `screen_advanced.c`
  and `screen_widgets.c`; the drawings are SVG. **A changed screen in the
  firmware needs the same change here.**
- `app/fonts/`: Montserrat 400, 500 and 700 as WOFF2 subsets, made once by
  `bash scripts/portal/make_app_fonts.sh` (npm, fonttools, brotli) and
  committed; run it again when `GUI_FONT_EXTRA_CHARS` changes.
- The build puts in: the words, from `src/ui/i18n/strings.c` (the ids named in
  the page, `data-s="POWER"` or `"POWER"` in the script; it fails when a
  language lacks one), the names of the two links from `web/i18n.json`, and the
  paths of the other files (`{{icon.png}}`). The icons are read from
  `design/logo/web/`, the web app manifest is written by the build. Budgets:
  20 KB gzip for the page, 45 KB for the fonts.
- `GET /api/live` once a second while the page is visible, 4 s timeout; after
  three failed polls in a row no Wi-Fi bars and `--` everywhere. A press shows
  the answer at once; presses go out one after the other, and when one gets no
  answer those still waiting are dropped.
- Language: the device's (`lang` of the answer). A bridge box (`screen` false)
  has no language setting: the browser's, sent as `lang` with every request
  (all but the first poll).
- Outside the square, not scaled with it: the page switch (`#switch`, house =
  MAIN, gauge = PERFORMANCE), under the square in an upright window, to its
  right in a wide one; two icon links (`.links`); at the bottom the footer with
  the credit line.
- The icon links: gear = `/setup`, console = `/?log=1`, one set of elements at
  the end of `#wrap`. Upright: two round 44 px buttons at the bottom of the
  window, above the credit line, icons 24 px. Wide: a pill left of the square,
  the mirror image of `#switch` (two halves of 56 × 60 px, 16 px from the
  square, icons 32 px); the grid's left and right columns are at least 72 px,
  so the square stays in the middle, and `size()` leaves 144 px. No visible
  text: their names are the texts `setup` and `log_link`, as `aria-label` and
  `title`. The icons are the Material icons `SettingsOutlined` and
  `TerminalOutlined`, their paths copied unchanged from `@mui/icons-material`
  into the page; source and licence (Apache 2.0) in `app/icons/`.
- Mode button: AUTO sends `v=manual`, every other look (MANUAL with or without
  the clock, MODE) `v=auto`. The clock (`#clock`) is the drawing of
  `mode_clock_draw_cb()` in `screen.c`, shown while `mode_temp`; it takes no
  press.
- Page switch, swipe, arrow keys: change of page. Keys `+ - b m p` on MAIN.
- Differences from the screen: no page dots (the switch replaces them); the
  fan's arcs are dim while the speed is not known.
- Older browsers: the page that is not shown has the attribute `inert`, set
  with `toggleAttribute()`, and the CSS hides `[inert]`; the DOM property
  alone does nothing in a browser without `inert`.

```bash
node portal/tools/mock_device.mjs --scenario box     # then open http://127.0.0.1:8080/app (home: German)
node portal/tools/test_app.mjs [folder] [filter]     # all tests; with a folder also screenshots, compared with the firmware's renders
curl -d '{"unit":false}' http://127.0.0.1:8080/__test/live   # change what the stand-in reports (LIVE in mock_device.mjs)
curl -d '{"mode":"manual","mode_temp":true}' http://127.0.0.1:8080/__test/live   # MANUAL with the clock
curl -d '{"error":true,"error_line":"SENSOR_ODA\nERROR"}' http://127.0.0.1:8080/__test/live   # a fault of the unit
```

`test_app.mjs` compares MANUAL with the clock too when the folder holds the
renders `firmware-temp-<lang>.png`. To make one with the screen renderer
(`scripts/screen-render/`), run a script with these lines:

```
1000 call sample_state
1000 call wifi 3
1000 call temp
1100 shot firmware-temp-en.ppm
1100 end
```

## Devices card

Section `sec-devs`, above Firmware, hidden while `others` of `/api/devices`
is empty. `GET /api/devices` once at the start and every 15 s, skipped while
the page is hidden or an update runs (a failed poll keeps the list). Rows:
"This device" first (chip, no link), then the others. Each row: the name, or
the mode when none; then mode (when there is a name), board (`Touch display
Rev N` / `Bridge box`) and `Firmware <fw>`; the `host` of another device in
small text; "Version x.y.z is available." when the site's version (Firmware
card) is newer than its `fw`. Another device gets a link "Open" to
`http://<ip>/setup` (same tab) only when `ip` is a dotted quad. Every value
of another device is set with `textContent`, never as HTML. No update
button for another device (it is updated from its own page).

Where the list comes from (firmware, `src/mqtt/presence.h`,
`presence_service.cpp`): every device publishes retained
`<prefix>/devices/<id>` with `{"name","role","rev","fw","ip","host"}` (at
most 240 bytes) after every MQTT connection and when a value changes; the
last will (retained, empty) and an empty retained publish before a restart
from the setup page or `/update` remove it. Each device subscribes to
`<prefix>/devices/+` (quiet, not logged) and keeps a valid entry (`id` 4
lower-case hex digits, own one ignored, all of `role`, `fw`, `ip`, `host`
present and valid; a bad message keeps the old entry; an empty one removes
it); entries not heard again within 5 s of a new connection are dropped.

The tab title is `<name> · ComfoSense Touch`, or `<mode> · ComfoSense
Touch` without a name; the line under the title starts with the name. The
Firmware card's "not on the setup Wi-Fi" rule accepts `ip`, `host` and
`comfoesp32.local` as the home network address.

## Firmware card

Section `sec-fw`, above Device: "Installed: <fw of /api/state>", one status
line (`role="status"`, `aria-live="polite"`), the button Update (shown only
when a newer version was found) and "Use a file instead" (file picker
`accept=".bin"` + button, always shown). The device itself contacts nobody
and has no route for this: the browser downloads and hands the file to
`POST /update`.

- Site: `FW_SITE` = `https://comfosense-touch.verdet.me/firmware/` (the
  marketing site serves these files with `Access-Control-Allow-Origin: *`).
- Looks once, after the first `/api/state`: `GET FW_SITE + "firmware.json"`,
  `cache: "no-store"`, 8 s timeout. Not on the setup Wi-Fi: `ap` true and
  `location.hostname` neither `ip`, nor `host`, nor `comfoesp32.local` = no request, the
  card says to open the page on the home Wi-Fi.
- `firmware.json` is used only when `version` matches `^\d+\.\d+\.\d+$`,
  `chip` is `"ESP32-S3"`, `update.file` matches `^[A-Za-z0-9._-]+\.bin$` (a
  bare name: the download can only come from `FW_SITE`) and `update.size` is
  a whole number from 100,000 to 8,000,000. Anything else, or no answer:
  "Cannot look for a new version: this phone or computer has no internet
  connection right now."
- Versions compared as three numbers. Newer: "Version x.y.z is available.",
  the Update button and a notice line at the top of the page (a link to the
  card). Same or older: "This device is up to date."
- Update: the page's dialog ("Update to version x.y.z?", "The device
  restarts. Your settings are kept."), then (1) `GET FW_SITE + update.file`
  (`no-store`), progress from the stream, ended when no byte came for 30 s,
  the byte count must equal `update.size`; (2) `XMLHttpRequest`
  `POST /update`, `FormData` field `update` (the web log page's field), file
  name `update.file`, header `X-Requested-With: ComfoSense`, progress from
  `xhr.upload`, ended after 60 s without progress; (3) answer `OK` (200):
  "Restarting…", `GET /api/state` every 2 s for 90 s. An answer counts when it
  has the new version, or once the device was gone (it restarts 1.5 s after
  `OK`), or after 20 s. New version: "Updated to version x.y.z." (the
  Installed line and the line under the title follow); old version: failed;
  none: "The device did not come back yet. Wait a minute and reload this
  page." (4) `FAIL: not an update file`: "This is not an update file. Use the
  file ending in -update.bin."; anything else (other answer, other status,
  no answer, failed download): "The update failed. The device keeps the
  version it has."
- While downloading or sending: Update, the file picker and Save / Restart /
  Erase are disabled, and leaving the page asks first (`beforeunload`). A
  second press starts nothing.
- The file way uses the same send and wait; after `OK` it shows the version
  the device reports.

The stand-in's `POST /update` follows the device: the `Host` rule and the
header (403), the first bytes checked as in `src/ota/update_image.h`
(`FAIL: not an update file`), `OK`, then a restart (no answer for
`restart_ms`), then `fw` = the text the test wrote into the file's
`esp_app_desc_t` version field (offset 48; the real device reports the new
firmware's `FIRMWARE_VERSION`) or `update_fw`. Options `update` (`fail`, `old`: back with the
version it had, `gone`: never back) and `update_ms` (a slow answer). The
tests cover: newer version to "Updated", same and older, the site
unreachable, every rule of `firmware.json`, a file of another size, a
stalled download (and a second press), the device refusing the file or
failing, back with the old version, never back, the file picker, no request
on the setup Wi-Fi, every new text in six languages at 390 and 1280 px, the
credit line, and no request to any host but the device and `FW_SITE`.
