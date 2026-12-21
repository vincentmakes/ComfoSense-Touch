# Setup portal (web page)

The page the device serves at `/setup`: Wi-Fi, operating mode, MQTT, time
zone, screen and device settings, in six languages. It talks to the device
over the small HTTP API below. Nothing is loaded from another host, so it
works on the device's own setup Wi-Fi without internet.

- `web/index.html`: the page (CSS, markup, script). Two placeholders take the
  texts and the time zones.
- `web/i18n.json`: the texts, one list per text in the order en, de, fr, it,
  nl, es. A list with one entry is a new English text waiting for the owner's
  wording; the page shows it in English in every language.
- `web/zones.json`: the time zones with their POSIX text. Made by
  `python3 scripts/portal/make_zones.py` from the machine's tzdata, run once
  and committed.
- `tools/mock_device.mjs`: a stand-in for the device (plain node).
- `tools/test_portal.mjs`: browser tests against the stand-in (Playwright).

## Build

```bash
python3 scripts/portal/build.py                 # writes src/portal/portal_page.h
python3 scripts/portal/build.py --check         # fails when the header is out of date
python3 scripts/portal/build.py --html page.html   # also writes the page, to look at it
```

The header holds the gzipped page (`PORTAL_PAGE_GZ`, `PORTAL_PAGE_GZ_LEN`)
and the SHA-256 of the page. Commit it with every change in `web/`. The
build refuses more than 20 KB of gzip.

## Look at it, test it

```bash
node portal/tools/mock_device.mjs --scenario first   # or home, box; then open http://127.0.0.1:8080/setup
node portal/tools/test_portal.mjs                    # all tests; a word as argument runs only the matching ones
node portal/tools/replay_save.mjs                    # the page's save bodies: firmware rules vs. stand-in
```

The stand-in serves the bytes of `src/portal/portal_page.h`, so build first.
Scenarios: `first` (first start, setup Wi-Fi), `home` (configured, on the
home network, page in German), `box` (bridge box, no screen). A join fails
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
address, its setup Wi-Fi address or `comfoesp32.local` (with or without
`:80`); any other `Host` gets 403. Exception, a `GET` under another `Host`:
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
| `GET /api/state` | `{"fw","screen","rev","configured","ap","wifi_joined","ip","rssi","mqtt_ok","time","c":{…}}`. `rev`: `"Rev 3"` or `"Rev 4"` (the touch board), `""` for a bridge box (`screen` false). `ap` true = reached over the setup Wi-Fi. `time`: `net`, `unit` or `none`. `ip` "" and `rssi` 0 while not joined. `c`: `wifi_on`, `ssid`, `wifi_pass_set`, `mode` (`bridge` / `client`), `mqtt_on`, `mqtt_host`, `mqtt_port`, `mqtt_user`, `mqtt_pass_set`, `mqtt_prefix`, `tz`, `lang`, `dim_on`, `brightness`, `night_on`, `night_start`, `night_end`, `night_always`, `wake_s`, `filter_days`. Never a password. |
| `POST /api/scan` | `{"ok":true}`, starts a Wi-Fi scan. During a join test none is started (it could break the test): `GET /api/scan` then gives an empty list. |
| `GET /api/scan` | `{"scanning":true}` while it runs, then `{"scanning":false,"nets":[["MyHome",-52,true],…]}` (name, dBm, needs a password), strongest first, no duplicates. |
| `POST /api/save` | Form body (`application/x-www-form-urlencoded`): `wifi_on`, `ssid`, `wifi_pass`, `mode`, `mqtt_on`, `mqtt_host`, `mqtt_port`, `mqtt_user`, `mqtt_pass`, `mqtt_prefix`, `tz`, `lang`, `dim_on`, `brightness`, `night_on`, `night_start`, `night_end`, `night_always`, `wake_s`, `filter_days` (switches `0` / `1`, times in minutes of the day). A bridge box sends no `wifi_on`, `mode` or screen fields. Answer 200 `{"ok":true,"restart":false,"join":true}` or 400 `{"ok":false,"errors":["mqtt_host",…]}`. |
| `GET /api/join` | `{"state":"trying"}`, `{"state":"ok","ip":"192.168.1.42"}`, `{"state":"failed"}`, or `{"state":"idle"}` (no join test since the start). |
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
- "Web log and firmware update" goes to `/`, the device's existing page.
