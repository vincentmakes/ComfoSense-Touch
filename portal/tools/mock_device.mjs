// Stand-in for the device's web server, for looking at and testing the setup
// page without a device. Plain node, no npm.
//
//   node portal/tools/mock_device.mjs [--port 8080] [--scenario first|home|box|client]
//
// Serves the page of src/portal/portal_page.h (the bytes the firmware serves)
// at /setup, the web app of src/portal/app_page.h at /app with its files (a
// bridge only) and the HTTP API of portal/README.md with state in memory.
// Test-only routes (not on the device):
//   POST /__test/scenario  {"name":"first|home|box|client", ...options}  start again
//   POST /__test/live      {field: value, ...}  changes the app's state (LIVE below; null =
//                          not known, "perf": null or {field: value}, "unit": false = nothing heard of
//                          the ventilation unit), "lang" the device's language. The mode button:
//                          "mode" alone, or {"mode": "manual", "mode_temp": true} with the clock.
//                          A fault: {"error": true, "error_line": "SENSOR_ODA\nERROR"}; with
//                          "error": false the answer has no "error_line", as the device's
//   POST /__test/down      {"mode":"drop"|"hang"|false}            stop / start answering
//   GET  /__test/log       requests seen, settings stored (passwords included)
// Options: rev ("Rev 3" / "Rev 4", screen boards), restart_on_save (every save needs a restart), vanish_after_join
// (stops answering once a join starts), reject (field names a save answers
// 400 with), join_ms, scan_ms, restart_ms, nets, prefix (the stored MQTT prefix),
// fw (the version it reports), state (fields of /api/state to set, e.g. {"ap":true}),
// update ("ok": the device's rules, "fail": answers FAIL after a good file, "old": restarts
// with the version it had, "gone": never answers again after the restart),
// update_fw (version after the update; default: the text the test wrote into
// the file's esp_app_desc_t version field, offset 48: a test's convention, the
// real device reports FIRMWARE_VERSION of the new firmware, and a release's
// file holds the IDF text there), update_ms (delay before the answer to /update).
// id (the device's code, default "a1b2"), others (the other devices GET /api/devices
// lists: [{id, name, role, rev, fw, ip, host}], default none, shown while mqtt_ok),
// dev_name (the stored device name), mode ("client": a remote client; scenario
// client = home as a remote client), live (as POST /__test/live, from the start),
// press_ms (delay before the answer of a press), set_up (true: a bridge box that was
// set up, on the home network; without it the scenario box is at its first start),
// bridge_off (true: the bridge box is disabled: no MQTT, no web app),
// bridge_fail (true: POST /api/bridge cannot write the setting: 500, nothing changed).
// A join fails when the Wi-Fi password starts with "wrong".
import http from "node:http";
import fs from "node:fs";
import path from "node:path";
import zlib from "node:zlib";
import { fileURLToPath } from "node:url";

const ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "..", "..");
const HEADER = path.join(ROOT, "src", "portal", "portal_page.h");

const APP_HEADER = path.join(ROOT, "src", "portal", "app_page.h");

// The bytes of an array of a generated header
function arrayBytes(text, name, file) {
  const body = text.match(new RegExp(name + "\\[\\] PROGMEM = \\{([^}]*)\\};"));
  if (!body) throw new Error("cannot read " + name + " in " + file);
  return Buffer.from(body[1].match(/0x[0-9a-fA-F]{2}/g).map((x) => parseInt(x, 16)));
}

// The gzip bytes of the firmware's header
export function pageBytes() {
  return arrayBytes(fs.readFileSync(HEADER, "utf8"), "PORTAL_PAGE_GZ", HEADER);
}

// The web app: { gz, assets: Map(path -> { type, data }) }, the table APP_ASSETS
export function appBytes() {
  const text = fs.readFileSync(APP_HEADER, "utf8");
  const assets = new Map();
  for (const m of text.matchAll(/\{ "([^"]+)", "([^"]+)", (APP_ASSET_\d+), sizeof\(\3\) \}/g)) {
    assets.set(m[1], { type: m[2], data: arrayBytes(text, m[3], APP_HEADER) });
  }
  if (!assets.size) throw new Error("no APP_ASSETS in " + APP_HEADER);
  return { gz: arrayBytes(text, "APP_PAGE_GZ", APP_HEADER), assets };
}

// The app's sample values: those of the screen pictures (website/assets/screens/)
const LANGS = ["en", "de", "fr", "it", "nl", "es"];
const LIVE = {
  speed: 2, mode: "auto", mode_temp: false, profile: 0, in_temp_x10: 215, in_hum: 45, out_temp_x10: 83, out_hum: 62, filter_days: 87,
  error: false, error_line: null, time: "14:32", date: true, wifi: 3, unit: true,
  perf: { supply_duty: 42, exhaust_duty: 39, supply_flow: 204, exhaust_flow: 198, supply_rpm: 1920, exhaust_rpm: 2030,
          power: 38, specific_power_x100: 19, flow_balance: 3, bypass_open: 0, heat_recovery: 87, supply_air_temp_x10: 194,
          heat_saved: 412, energy_used_ytd: 186, heat_saved_ytd: 2140 },
};
// GUI_format_date_lang() and GUI_format_filter_line_lang() of src/ui/i18n/strings.c
const DATES = ["19 Dec. 2026", "19. Dez. 2026", "19 déc. 2026", "19 dic 2026", "19 dec. 2026", "19 dic 2026"];
const FILTER = [["Filter change\nin", "day", "days"], ["Filterwechsel\nin", "Tag", "Tagen"], ["Changer filtres\ndans", "jour", "jours"],
                ["Cambio filtri\ntra", "giorno", "giorni"], ["Filters vervangen\nover", "dag", "dagen"], ["Cambiar filtros\nen", "día", "días"]];
const BOOST_MS = 20 * 60000;

function changeLive(s, change) {
  const { lang, perf, ...rest } = change;
  if (lang) s.c.lang = lang;
  if ("mode" in rest) s.live.mode_temp = false;   // unless given too
  Object.assign(s.live, rest);
  if (perf === null) s.live.perf = {};
  else if (perf) s.live.perf = Object.assign({}, s.live.perf, perf);
}

// GET /api/live: the keys in the firmware's order (writeLiveJson() of
// src/portal/app_logic.h); a value that is not known (null) has no key
function liveState(s, wanted) {
  const v = s.live, lang = LANGS.includes(wanted) ? wanted : s.c.lang, l = LANGS.indexOf(lang);
  if (v.boost && Date.now() >= v.boost.until) endBoost(v, true);
  const known = (o) => Object.fromEntries(Object.entries(o).filter(([, x]) => x !== null && x !== undefined));
  // No value of the ventilation unit for 15 minutes ("unit": false): none of them is known
  const u = (x) => (v.unit ? x : null), days = u(v.filter_days);
  return known({
    fw: s.fw, name: s.c.name, lang, speed: v.speed, boost: !!v.boost,
    boost_min: v.boost ? Math.ceil((v.boost.until - Date.now()) / 60000) : 0, mode: v.mode, mode_temp: v.mode_temp,
    profile: v.profile,
    in_temp_x10: u(v.in_temp_x10), in_hum: u(v.in_hum), out_temp_x10: u(v.out_temp_x10), out_hum: u(v.out_hum), filter_days: days,
    filter_line: days === null ? null : `${FILTER[l][0]} ${days} ${FILTER[l][days === 1 ? 1 : 2]}`,
    filter_warn: days !== null && days <= s.c.filter_days, error: v.unit && v.error,
    error_line: v.unit && v.error && v.error_line ? v.error_line : null, time: v.time || "",
    date: v.time ? (v.date === true ? DATES[l] : v.date) : "", wifi: v.wifi, screen: s.screen, unit: v.unit,
    perf: v.unit ? known(v.perf) : {},
  });
}

// A press: the rules of ControlManager (control_manager.cpp) as far as the page
// can see them, at a unit that accepts every command. false = 400.
// The mode button (mode_button.h): `mode` is its word, `mode_temp` the clock.
// A speed set by hand in auto mode gives MANUAL with the clock; lasting manual
// and MODE stay as they are. (A real unit then also takes its schedule's speed
// after "auto"; the stand-in has no schedule and keeps the speed.)
const setMode = (v, mode) => { v.mode = mode; v.mode_temp = false; };
const speedByHand = (v) => { if (v.mode === "auto") { v.mode = "manual"; v.mode_temp = true; } };
// A boost started on the schedule hands back to it, unless a step ended it or
// the unit was switched to manual meanwhile; else the speed from before is sent
function endBoost(v, may_return_to_schedule) {
  const b = v.boost;
  v.speed = b.prev; v.boost = null;
  if (may_return_to_schedule && b.on_schedule && v.mode_temp) setMode(v, "auto");
  else speedByHand(v);
}
function appPress(v, b, x) {
  if (b === "minus" || b === "plus") {
    const speed = Math.max(0, Math.min(3, v.speed + (b === "plus" ? 1 : -1)));
    if (v.boost) endBoost(v, false);      // a step only ends the boost
    else if (speed !== v.speed) { v.speed = speed; speedByHand(v); }   // at 0 or 3 nothing is sent
  } else if (b === "boost") {
    if (v.boost) v.boost.until += BOOST_MS;
    else { v.boost = { until: Date.now() + BOOST_MS, prev: v.speed, on_schedule: v.mode === "auto" }; v.speed = 3; speedByHand(v); }
  } else if (b === "mode" && (x === "auto" || x === "manual")) {
    // appModeToggleNeeded() of app_logic.h; to auto drops a boost, to manual keeps it
    if (x === "auto" ? v.mode !== "auto" : v.mode !== "manual" || v.mode_temp) {
      if (x === "auto" && v.boost) { v.speed = v.boost.prev; v.boost = null; }
      setMode(v, x);
    }
  } else if (b === "profile" && /^[012]$/.test(x || "")) {
    if (v.boost) endBoost(v, true);
    v.profile = Number(x);
  } else return false;
  return true;
}

// The web log page of the firmware: the raw pieces R"HTML( ... )HTML" of
// serverIndex in src/ota/ota.cpp, in their order
export function logPage() {
  const file = path.join(ROOT, "src", "ota", "ota.cpp");
  const text = fs.readFileSync(file, "utf8");
  const from = text.indexOf("serverIndex[] PROGMEM =");
  const to = text.indexOf(')HTML";', from);
  if (from < 0 || to < 0) throw new Error("cannot read the web log page in " + file);
  const pieces = [...text.slice(from, to + 7).matchAll(/R"HTML\(([\s\S]*?)\)HTML"/g)].map((m) => m[1]);
  if (!pieces.length) throw new Error("no page pieces in " + file);
  return pieces.join("");
}

const NETS = [["MyHome", -52, true], ["MyHome-Guest", -58, true], ["Garage", -71, true], ["FRITZ!Box 7590", -80, true], ["Cafe open", -84, false]];

function defaults(screen) {
  return {
    wifi_on: true, ssid: "", wifi_pass: "", mode: "bridge", mqtt_on: true, mqtt_host: "", mqtt_port: 1883,
    mqtt_user: "", mqtt_pass: "", mqtt_prefix: "comfoair", tz: "CET-1CEST,M3.5.0,M10.5.0/3", lang: "en",
    dim_on: screen, brightness: 60, night_on: false, night_start: 1320, night_end: 360, night_always: false,
    wake_s: 30, filter_days: 21, name: "", bridge_off: false,
  };
}

function scenario(name, opts) {
  const s = {
    name, opts: Object.assign({ join_ms: 1500, scan_ms: 1200, restart_ms: 2000, nets: NETS, reject: [] }, opts || {}),
    fw: (opts && opts.fw) || "2.0.0", id: (opts && opts.id) || "a1b2", screen: name !== "box", rev: name === "box" ? "" : "Rev 4", configured: false, ap: true,
    wifi_joined: false, ip: "", rssi: 0, mqtt_ok: false, time: "unit", c: defaults(name !== "box"),
    scanUntil: 0, scanned: false, join: null, downUntil: 0, down: false, restarts: 0, erased: 0, owed: false, updates: [],
    live: Object.assign({}, LIVE, { boost: null }),
  };
  if (opts && opts.prefix) s.c.mqtt_prefix = opts.prefix;
  if (opts && opts.state) Object.assign(s, opts.state);
  if (opts && opts.rev && s.screen) s.rev = opts.rev;   // "Rev 3" or "Rev 4", as the device sends it
  if (name === "home" || name === "client") {
    Object.assign(s, { configured: true, ap: false, wifi_joined: true, ip: "192.168.1.42", rssi: -55, mqtt_ok: true, time: "net" });
    Object.assign(s.c, { ssid: "MyHome", wifi_pass: "home-secret-1", mqtt_host: "192.168.1.10", mqtt_user: "ha",
                         mqtt_pass: "mqtt-secret-1", lang: "de", night_on: true });
    if (name === "client") s.c.mode = "client";
    if (opts && opts.prefix) s.c.mqtt_prefix = opts.prefix;
    if (opts && opts.state) Object.assign(s, opts.state);
  }
  if (name === "box" && opts && opts.set_up) {
    Object.assign(s, { configured: true, ap: false, wifi_joined: true, ip: "192.168.1.42", rssi: -55, mqtt_ok: true, time: "net" }, opts.state);
    Object.assign(s.c, { ssid: "MyHome", wifi_pass: "home-secret-1", mqtt_host: "192.168.1.10", mqtt_user: "ha", mqtt_pass: "mqtt-secret-1" });
  }
  if (opts && opts.bridge_off) s.c.bridge_off = true;
  if (opts && opts.live) changeLive(s, opts.live);
  if (opts && typeof opts.dev_name === "string") s.c.name = opts.dev_name;   // the stored device name
  if (opts && opts.mode) s.c.mode = opts.mode;
  return s;
}

// The device's rules: applyForm() of src/portal/portal_logic.h (checks of
// src/config/device_config.h). A missing field keeps the old value; fields
// of a switched-off group (Wi-Fi, MQTT, night mode, dimming off) are stored
// if valid, else the old value is kept, never an error. Lengths in bytes.
const FIELDS = ["wifi_on", "ssid", "wifi_pass", "mode", "mqtt_on", "mqtt_host", "mqtt_port", "mqtt_user", "mqtt_pass",
                "mqtt_prefix", "tz", "lang", "dim_on", "brightness", "night_on", "night_start", "night_end", "night_always",
                "wake_s", "filter_days", "name"];
const intIn = (v, lo, hi) => /^\d{1,7}$/.test(v) && Number(v) >= lo && Number(v) <= hi;
const bytes = (v) => Buffer.byteLength(v, "utf8");
const ascii = (v, max) => new RegExp(`^[!-~]{1,${max}}$`).test(v);
const passOk = (v) => (bytes(v) >= 8 && bytes(v) <= 63) || /^[0-9A-Fa-f]{64}$/.test(v);
const windowOk = (a, b) => a !== b;

function applyForm(s, f) {
  const old = s.c, c = Object.assign({}, old), e = new Set();
  const has = (k) => k in f;
  const bool = (k, cur) => (!has(k) ? cur : f[k] === "1" ? true : f[k] === "0" ? false : (e.add(k), cur));
  const whole = (k, lo, hi, cur, checked) => {
    if (!has(k)) return cur;
    if (intIn(f[k], lo, hi)) return Number(f[k]);
    if (checked) e.add(k);
    return cur;
  };
  const text = (k, valid, checked) => {
    if (has(k) && valid(f[k])) c[k] = f[k];
    else if (has(k) && checked) e.add(k);
  };

  if (has("mode")) {
    if (f.mode === "bridge") c.mode = "bridge";
    else if (f.mode === "client" && s.screen) c.mode = "client";
    else e.add("mode");
  }
  if (!s.screen) c.mode = "bridge";
  if (s.screen) c.wifi_on = bool("wifi_on", c.wifi_on);
  if (!s.screen || c.mode === "client") c.wifi_on = true;

  const ssidOk = (v) => bytes(v) >= 1 && bytes(v) <= 32;
  if (has("ssid") && ssidOk(f.ssid)) c.ssid = f.ssid;
  else if (c.wifi_on && (has("ssid") || !ssidOk(c.ssid))) e.add("ssid");
  // Passwords: empty with the same network keeps it, with another network = open network
  const same = c.ssid === old.ssid;
  let passSent = false;
  if (has("wifi_pass") && f.wifi_pass !== "") {
    if (passOk(f.wifi_pass)) { c.wifi_pass = f.wifi_pass; passSent = true; }
    else if (c.wifi_on) e.add("wifi_pass");
    else if (!same) c.wifi_pass = "";
  } else if (has("wifi_pass") && !same) c.wifi_pass = "";

  c.mqtt_on = bool("mqtt_on", c.mqtt_on);
  if (c.mode === "client") c.mqtt_on = true;
  const mq = c.mqtt_on;
  text("mqtt_host", (v) => ascii(v, 63), mq);
  if (mq && !e.has("mqtt_host") && !ascii(c.mqtt_host, 63)) e.add("mqtt_host");
  c.mqtt_port = whole("mqtt_port", 1, 65535, c.mqtt_port, mq);
  text("mqtt_user", (v) => bytes(v) <= 63, mq);
  // Empty MQTT password keeps it while there is a user; no user = no login
  if (c.mqtt_user === "") c.mqtt_pass = "";
  else if (has("mqtt_pass") && f.mqtt_pass !== "") {
    if (bytes(f.mqtt_pass) <= 63) c.mqtt_pass = f.mqtt_pass;
    else if (mq) e.add("mqtt_pass");
  }
  text("mqtt_prefix", (v) => ascii(v, 32) && !/[+#]/.test(v), mq);
  if (has("tz")) { if (ascii(f.tz, 47)) c.tz = f.tz; else e.add("tz"); }

  if (s.screen) {
    if (has("lang")) { if (["en", "de", "fr", "it", "nl", "es"].includes(f.lang)) c.lang = f.lang; else e.add("lang"); }
    c.dim_on = bool("dim_on", c.dim_on);
    c.brightness = whole("brightness", 5, 100, c.brightness, c.dim_on);
    c.night_on = bool("night_on", c.night_on);
    c.night_always = bool("night_always", c.night_always);
    const night = c.night_on;
    const time = (k) => (has(k) && !(intIn(f[k], 0, 1439) && Number(f[k]) % 30 === 0) ? (night && e.add(k), null) : has(k) ? Number(f[k]) : c[k]);
    const start = time("night_start"), end = time("night_end");
    if (start !== null && end !== null && (has("night_start") || has("night_end"))) {
      if (windowOk(start, end)) { c.night_start = start; c.night_end = end; }
      else if (night && !c.night_always) { e.add("night_start"); e.add("night_end"); }
    }
    c.wake_s = whole("wake_s", 5, 3600, c.wake_s, night);
    c.filter_days = whole("filter_days", 0, 365, c.filter_days, true);
  }
  // Name: spaces at both ends removed, at most 24 bytes, no control characters
  if (has("name")) {
    const n = f.name.replace(/^ +| +$/g, "");
    if (bytes(n) <= 24 && !/[\u0000-\u001f\u007f-\u009f]/.test(n)) c.name = n; else e.add("name");
  }
  for (const k of s.opts.reject) e.add(k);
  const errors = FIELDS.filter((k) => e.has(k));
  // restart: what the device reads only at boot (configNeedsRestart())
  const restart = !!s.opts.restart_on_save || ["mode", "mqtt_on", "mqtt_host", "mqtt_port", "mqtt_user", "mqtt_pass",
    "mqtt_prefix", "dim_on"].some((k) => c[k] !== old[k]);
  const join = c.wifi_on && c.ssid !== "" && (c.ssid !== old.ssid || passSent || !s.wifi_joined);
  const needed = restart || s.owed;
  return { errors, c, join, restart: needed && !join, owe: needed && join };
}

// The device's check of an upload's first bytes (src/ota/update_image.h):
// 0xE9, chip id 9 (little-endian) at 12, esp_app_desc_t magic 0xABCD5432 at 32
export function isApp(b) {
  return !!b && b.length >= 36 && b[0] === 0xe9 && b.readUInt16LE(12) === 9 && b.readUInt32LE(32) === 0xabcd5432;
}
// The version text of esp_app_desc_t (after magic, secure_version, reserv1[2])
function appVersion(b) {
  if (!isApp(b) || b.length < 80) return "";
  const v = b.subarray(48, 80), end = v.indexOf(0);
  return v.subarray(0, end < 0 ? 32 : end).toString("latin1");
}
// The part named "update" of a multipart/form-data body (the web log page's field)
function uploadedFile(raw, type) {
  const m = type.match(/boundary=(?:"([^"]+)"|([^;]+))/);
  if (!m) return null;
  const sep = Buffer.from("--" + (m[1] || m[2]));
  for (let at = raw.indexOf(sep); at >= 0;) {
    const next = raw.indexOf(sep, at + sep.length);
    if (next < 0) break;
    const part = raw.subarray(at + sep.length + 2, next - 2), head = part.indexOf("\r\n\r\n");
    const h = part.subarray(0, head).toString("utf8");
    if (head >= 0 && /name="update"/.test(h)) return { name: (h.match(/filename="([^"]*)"/) || [, ""])[1], data: part.subarray(head + 4) };
    at = next;
  }
  return null;
}

// MQTT is not running on a disabled bridge
const mqttOk = (s) => s.mqtt_ok && !s.c.bridge_off;
// mDNS name: fixed at boot (a mode change restarts)
const hostOf = (s) => (s.c.mode === "client" ? `comfosense-${s.id}.local` : "comfosense-bridge.local");
function selfDevice(s) {
  return { id: s.id, name: s.c.name, role: s.c.mode === "client" ? "client" : "bridge", rev: s.rev, fw: s.fw,
           ip: s.wifi_joined ? s.ip : "", host: hostOf(s) };
}

function publicState(s) {
  const c = Object.assign({}, s.c);
  c.wifi_pass_set = c.wifi_pass !== ""; c.mqtt_pass_set = c.mqtt_pass !== "";
  delete c.wifi_pass; delete c.mqtt_pass;
  for (const k of ["night_start", "night_end", "brightness", "wake_s", "filter_days", "mqtt_port"]) c[k] = Number(c[k]);
  return { fw: s.fw, screen: s.screen, rev: s.rev, configured: s.configured, ap: s.ap, wifi_joined: s.wifi_joined,
           ip: s.wifi_joined ? s.ip : "", rssi: s.wifi_joined ? s.rssi : 0, mqtt_ok: mqttOk(s), time: s.time,
           host: hostOf(s), id: s.id, c };
}

export function startMock({ port = 0, name = "first", opts = {}, quiet = true } = {}) {
  const gz = pageBytes(), app = appBytes();
  let s = scenario(name, opts);
  const log = [];
  const hanging = new Set();
  let listening = port;
  const port0 = () => listening;
  const weblog = logPage();

  const send = (res, code, obj) => {
    const b = Buffer.from(JSON.stringify(obj));
    res.writeHead(code, { "Content-Type": "application/json; charset=utf-8", "Cache-Control": "no-store", "Content-Length": b.length });
    res.end(b);
  };
  // The device that was asked restarts, not the one a next test started meanwhile
  const restartIn = (ms) => { const d = s; setTimeout(() => { d.downUntil = Date.now() + d.opts.restart_ms; d.restarts++; }, ms); };
  const restartSoon = () => restartIn(1500);
  // A restart owed by a save waits for its join test: 5 s after OK, at once
  // after a failure while the setup Wi-Fi is closed (owedRestartDue())
  const owedRestart = (ms) => { s.owed = false; restartIn(ms); };
  const joinState = () => {
    const j = s.join;
    if (!j) return { state: "idle", ip: "" };
    if (Date.now() < j.until) return { state: "trying", ip: "" };
    if (j.fail) { if (s.owed && !s.ap) owedRestart(0); return { state: "failed", ip: "" }; }
    s.wifi_joined = true; s.ip = "192.168.1.42"; s.rssi = -55;
    if (s.owed) owedRestart(5000);
    return { state: "ok", ip: s.ip };
  };

  const server = http.createServer((req, res) => {
    const chunks = [];
    req.on("data", (d) => chunks.push(d));
    req.on("end", () => {
      const raw = Buffer.concat(chunks);
      const url = new URL(req.url, "http://device");
      const p = url.pathname;
      const body = p === "/update" ? "" : raw.toString("utf8");
      log.push({ method: req.method, path: p, query: url.search, headers: req.headers, body, size: raw.length, at: Date.now() });
      if (!quiet) console.log(req.method, req.url);

      if (p.startsWith("/__test/")) {
        const j = body ? JSON.parse(body) : {};
        if (p === "/__test/scenario" && req.method === "POST") {
          const { name: n, ...o } = j;
          s = scenario(n || "first", o); log.length = 0;
          return send(res, 200, { ok: true });
        }
        if (p === "/__test/live" && req.method === "POST") { changeLive(s, j); return send(res, 200, { ok: true }); }
        if (p === "/__test/down" && req.method === "POST") {
          s.down = j.mode || false;
          if (!s.down) { for (const r of hanging) r.destroy(); hanging.clear(); }
          return send(res, 200, { ok: true });
        }
        if (p === "/__test/log") return send(res, 200, { requests: log, stored: s.c, restarts: s.restarts, erased: s.erased, updates: s.updates, fw: s.fw });
        return send(res, 404, { ok: false });
      }

      // Not answering: restarting, gone to another network, or told so by a test
      const down = s.down || (Date.now() < s.downUntil ? "drop" : false);
      if (down === "drop") return req.socket.destroy();
      if (down === "hang") { hanging.add(req.socket); req.socket.on("close", () => hanging.delete(req.socket)); return; }

      // Host rule of the device (portalHostAllowed()), checked here for /update, /api/bridge and the app's routes only:
      // its station address, its setup Wi-Fi address, its own mDNS name, comfoesp32.local, with or
      // without :80; for the stand-in also the address it listens on
      if (["/update", "/api/bridge", "/api/live", "/api/app/press"].includes(p) && ![`127.0.0.1:${port0()}`, ...[s.ip, "192.168.4.1", "comfoesp32.local", hostOf(s)].filter(Boolean).flatMap((h) => [h, h + ":80"])]
            .includes(req.headers.host || "")) {
        res.writeHead(403, { "Content-Type": "text/plain" }); return res.end("Forbidden");
      }
      if (req.method === "POST" && req.headers["x-requested-with"] !== "ComfoSense") {
        res.writeHead(403, { "Content-Type": "text/plain" }); return res.end("Forbidden");
      }
      if (req.method === "GET" && p === "/setup") {
        res.writeHead(200, { "Content-Type": "text/html; charset=utf-8", "Content-Encoding": "gzip", "Cache-Control": "no-store", "Content-Length": gz.length });
        return res.end(gz);
      }
      if (req.method === "GET" && p === "/") {
        // Reached over the setup Wi-Fi without ?log: the device sends it to /setup
        if (s.ap && !url.searchParams.has("log")) {
          res.writeHead(302, { "Location": "/setup", "Cache-Control": "no-store" }); return res.end();
        }
        // The device's web log / firmware update page, as the firmware has it
        res.writeHead(200, { "Content-Type": "text/html; charset=utf-8", "Connection": "close" });
        return res.end(weblog);
      }
      // The web log page's own two routes: the log as text, and its restart
      if (req.method === "GET" && p === "/logs") {
        const lines = ["1042ms: ComfoSense Touch " + s.fw + " by Vincent Verdet (github.com/vincentmakes/ComfoSense-Touch)",
                       "1911ms: WiFi: " + (s.wifi_joined ? "connected, " + s.ip : "not connected"), "2207ms: mDNS: " + hostOf(s),
                       ...Array.from({ length: 60 }, (_, i) => (5000 + i * 1000) + "ms: MQTT rx comfoair/fan_speed = " + (i % 4))];
        res.writeHead(200, { "Content-Type": "text/plain; charset=utf-8", "Cache-Control": "no-store" });
        return res.end(lines.join("\n") + "\n");
      }
      if (req.method === "POST" && p === "/restart") {
        restartSoon();
        res.writeHead(200, { "Content-Type": "text/plain" }); return res.end("Restarting...");
      }
      // The web app: a running bridge only, a remote client and a disabled bridge have none of it (404 below)
      if (s.c.mode !== "client" && !s.c.bridge_off) {
        if (req.method === "GET" && p === "/app") {
          res.writeHead(200, { "Content-Type": "text/html; charset=utf-8", "Content-Encoding": "gzip", "Cache-Control": "no-store", "Content-Length": app.gz.length });
          return res.end(app.gz);
        }
        if (req.method === "GET" && app.assets.has(p)) {
          const a = app.assets.get(p);
          res.writeHead(200, { "Content-Type": a.type, "Cache-Control": "public, max-age=31536000, immutable", "Content-Length": a.data.length });
          return res.end(a.data);
        }
        if (req.method === "GET" && p === "/api/live") return send(res, 200, liveState(s, url.searchParams.get("lang")));
        if (req.method === "POST" && p === "/api/app/press") {
          const f = new URLSearchParams(/^application\/x-www-form-urlencoded/.test(req.headers["content-type"] || "") ? body : "");
          if (!appPress(s.live, f.get("b"), f.get("v"))) return send(res, 400, { ok: false });
          return void setTimeout(() => send(res, 200, liveState(s, f.get("lang"))), s.opts.press_ms || 0);
        }
      }
      if (req.method === "GET" && p === "/api/state") return send(res, 200, publicState(s));
      // The others only while MQTT is connected (the device's rule)
      if (req.method === "GET" && p === "/api/devices") return send(res, 200, { self: selfDevice(s), others: mqttOk(s) ? (s.opts.others || []) : [] });
      if (p === "/api/scan" && req.method === "POST") {
        // No scan during a join test (the device refuses it: empty list)
        const joining = s.join && Date.now() < s.join.until;
        s.scanUntil = joining ? 0 : Date.now() + s.opts.scan_ms; s.scanned = true; s.scanNets = joining ? [] : s.opts.nets;
        return send(res, 200, { ok: true });
      }
      if (p === "/api/scan" && req.method === "GET") {
        if (Date.now() < s.scanUntil) return send(res, 200, { scanning: true });
        return send(res, 200, { scanning: false, nets: s.scanned ? s.scanNets : [] });
      }
      if (p === "/api/save" && req.method === "POST") {
        if (!/^application\/x-www-form-urlencoded/.test(req.headers["content-type"] || "")) return send(res, 400, { ok: false, errors: [] });
        const f = Object.fromEntries(new URLSearchParams(body));
        const r = applyForm(s, f);
        if (r.errors.length) return send(res, 400, { ok: false, errors: r.errors });
        s.c = r.c; s.configured = true; s.owed = r.owe;
        if (r.restart) restartSoon();
        if (r.join) {
          s.join = { until: Date.now() + s.opts.join_ms, fail: s.c.wifi_pass.startsWith("wrong") };
          s.wifi_joined = false;
          if (s.opts.vanish_after_join) setTimeout(() => { s.down = "drop"; }, 50);
        }
        return send(res, 200, { ok: true, restart: r.restart, join: r.join });
      }
      if (p === "/api/join" && req.method === "GET") return send(res, 200, joinState());
      if (p === "/update" && req.method === "POST") {
        const file = uploadedFile(raw, req.headers["content-type"] || "");
        const answer = (text) => setTimeout(() => {
          res.writeHead(200, { "Content-Type": "text/plain", "Connection": "close" }); res.end(text);
          if (text !== "OK") return;
          s.updates.push(file.name);
          // Restart 1.5 s after the answer: down for restart_ms, then the new version
          const mode = s.opts.update || "ok", want = s.opts.update_fw || appVersion(file.data) || s.fw;
          setTimeout(() => {
            s.downUntil = Date.now() + s.opts.restart_ms; s.restarts++;
            if (mode === "gone") s.down = "drop";
            else if (mode !== "old") s.fw = want;
          }, 1500);
        }, s.opts.update_ms || 0);
        if (!file || !isApp(file.data)) return answer("FAIL: not an update file");
        return answer(s.opts.update === "fail" ? "FAIL" : "OK");
      }
      if (p === "/api/restart" && req.method === "POST") { restartSoon(); return send(res, 200, { ok: true }); }
      // Bridge box on / off: the rule of bridgeSwitch() (src/portal/portal_logic.h)
      if (p === "/api/bridge" && req.method === "POST") {
        const on = new URLSearchParams(/^application\/x-www-form-urlencoded/.test(req.headers["content-type"] || "") ? body : "").get("on");
        if (s.screen || !s.configured || s.c.mode !== "bridge" || (on !== "0" && on !== "1")) return send(res, 400, { ok: false });
        if (s.opts.bridge_fail) return send(res, 500, { ok: false, errors: [] });
        s.c.bridge_off = on === "0"; restartSoon();
        return send(res, 200, { ok: true });
      }
      if (p === "/api/erase" && req.method === "POST") {
        const { set_up, bridge_off, ...opts0 } = s.opts, n = s.screen ? "first" : "box", erased = s.erased + 1;
        s = scenario(n, opts0); s.erased = erased; restartSoon();
        return send(res, 200, { ok: true });
      }
      res.writeHead(404, { "Content-Type": "text/plain" }); res.end("Not found");
    });
  });
  return new Promise((resolve) => server.listen(port, "127.0.0.1", () => {
    listening = server.address().port;
    resolve({ server, port: server.address().port, close: () => new Promise((r) => { for (const x of hanging) x.destroy(); server.closeAllConnections(); server.close(r); }) });
  }));
}

if (process.argv[1] && path.resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
  const arg = (k, d) => { const i = process.argv.indexOf(k); return i > 0 ? process.argv[i + 1] : d; };
  const name = arg("--scenario", "first");
  if (!["first", "home", "box", "client"].includes(name)) { console.error("scenario: first, home, box or client"); process.exit(2); }
  startMock({ port: Number(arg("--port", 8080)), name, quiet: false }).then(({ port }) => {
    console.log(`mock device (${name}) at http://127.0.0.1:${port}/setup` + (name === "client" ? "" : ` and http://127.0.0.1:${port}/app`));
  });
}
