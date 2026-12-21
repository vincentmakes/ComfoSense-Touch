// Stand-in for the device's web server, for looking at and testing the setup
// page without a device. Plain node, no npm.
//
//   node portal/tools/mock_device.mjs [--port 8080] [--scenario first|home|box]
//
// Serves the page of src/portal/portal_page.h (the bytes the firmware serves)
// at /setup and the HTTP API of portal/README.md with state in memory.
// Test-only routes (not on the device):
//   POST /__test/scenario  {"name":"first|home|box", ...options}  start again
//   POST /__test/down      {"mode":"drop"|"hang"|false}            stop / start answering
//   GET  /__test/log       requests seen, settings stored (passwords included)
// Options: restart_on_save (every save needs a restart), vanish_after_join
// (stops answering once a join starts), reject (field names a save answers
// 400 with), join_ms, scan_ms, restart_ms, nets, prefix (the stored MQTT prefix).
// A join fails when the Wi-Fi password starts with "wrong".
import http from "node:http";
import fs from "node:fs";
import path from "node:path";
import zlib from "node:zlib";
import { fileURLToPath } from "node:url";

const ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "..", "..");
const HEADER = path.join(ROOT, "src", "portal", "portal_page.h");

// The gzip bytes of the firmware's header
export function pageBytes() {
  const text = fs.readFileSync(HEADER, "utf8");
  const body = text.match(/PORTAL_PAGE_GZ\[\] PROGMEM = \{([^}]*)\};/);
  if (!body) throw new Error("cannot read " + HEADER);
  return Buffer.from(body[1].match(/0x[0-9a-fA-F]{2}/g).map((x) => parseInt(x, 16)));
}

const NETS = [["MyHome", -52, true], ["MyHome-Guest", -58, true], ["Garage", -71, true], ["FRITZ!Box 7590", -80, true], ["Cafe open", -84, false]];

function defaults(screen) {
  return {
    wifi_on: true, ssid: "", wifi_pass: "", mode: "bridge", mqtt_on: true, mqtt_host: "", mqtt_port: 1883,
    mqtt_user: "", mqtt_pass: "", mqtt_prefix: "comfoair", tz: "CET-1CEST,M3.5.0,M10.5.0/3", lang: "en",
    dim_on: screen, brightness: 60, night_on: false, night_start: 1320, night_end: 360, night_always: false,
    wake_s: 30, filter_days: 21,
  };
}

function scenario(name, opts) {
  const s = {
    name, opts: Object.assign({ join_ms: 1500, scan_ms: 1200, restart_ms: 2000, nets: NETS, reject: [] }, opts || {}),
    fw: "2.0.0", screen: name !== "box", rev: name === "box" ? "" : "Rev 4", configured: false, ap: true,
    wifi_joined: false, ip: "", rssi: 0, mqtt_ok: false, time: "unit", c: defaults(name !== "box"),
    scanUntil: 0, scanned: false, join: null, downUntil: 0, down: false, restarts: 0, erased: 0,
  };
  if (opts && opts.prefix) s.c.mqtt_prefix = opts.prefix;
  if (name === "home") {
    Object.assign(s, { configured: true, ap: false, wifi_joined: true, ip: "192.168.1.42", rssi: -55, mqtt_ok: true, time: "net" });
    Object.assign(s.c, { ssid: "MyHome", wifi_pass: "home-secret-1", mqtt_host: "192.168.1.10", mqtt_user: "ha",
                         mqtt_pass: "mqtt-secret-1", lang: "de", night_on: true });
    if (opts && opts.prefix) s.c.mqtt_prefix = opts.prefix;
  }
  return s;
}

// The device's checks (src/config/device_config.h)
const BOOL = ["wifi_on", "mqtt_on", "dim_on", "night_on", "night_always"];
const SCREEN_FIELDS = ["wifi_on", "mode", "lang", "dim_on", "brightness", "night_on", "night_start", "night_end", "night_always", "wake_s", "filter_days"];
const ALL_FIELDS = ["ssid", "wifi_pass", "mqtt_on", "mqtt_host", "mqtt_port", "mqtt_user", "mqtt_pass", "mqtt_prefix", "tz", ...SCREEN_FIELDS];
const intIn = (v, lo, hi) => /^\d+$/.test(v) && Number(v) >= lo && Number(v) <= hi;
const bytes = (v) => Buffer.byteLength(v, "utf8");

function validate(s, f) {
  const e = [];
  const wanted = s.screen ? ALL_FIELDS : ALL_FIELDS.filter((k) => !SCREEN_FIELDS.includes(k));
  for (const k of wanted) if (!(k in f)) e.push(k);
  for (const k of BOOL) if (k in f && f[k] !== "0" && f[k] !== "1") e.push(k);
  const wifiOn = s.screen ? f.wifi_on === "1" : true;
  if (wifiOn && !(bytes(f.ssid || "") >= 1 && bytes(f.ssid) <= 32)) e.push("ssid");
  const wp = f.wifi_pass || "";
  if (wp !== "" && !(wp.length >= 8 && wp.length <= 63) && !/^[0-9A-Fa-f]{64}$/.test(wp)) e.push("wifi_pass");
  if (s.screen && f.mode !== "bridge" && f.mode !== "client") e.push("mode");
  const mqttOn = f.mqtt_on === "1" || (s.screen && f.mode === "client");
  if (mqttOn) {
    if (!/^[!-~]{1,63}$/.test(f.mqtt_host || "")) e.push("mqtt_host");
    if (!intIn(f.mqtt_port || "", 1, 65535)) e.push("mqtt_port");
    const p = f.mqtt_prefix || "";
    if (!/^[!-~]{1,32}$/.test(p) || /[+#]/.test(p)) e.push("mqtt_prefix");
  }
  if ((f.mqtt_user || "").length > 63) e.push("mqtt_user");
  if ((f.mqtt_pass || "").length > 63) e.push("mqtt_pass");
  if (!/^[!-~]{1,47}$/.test(f.tz || "")) e.push("tz");
  if (s.screen) {
    if (!["en", "de", "fr", "it", "nl", "es"].includes(f.lang)) e.push("lang");
    if (!intIn(f.brightness || "", 5, 100)) e.push("brightness");
    for (const k of ["night_start", "night_end"]) if (!(intIn(f[k] || "", 0, 1439) && Number(f[k]) % 30 === 0)) e.push(k);
    if (!intIn(f.wake_s || "", 5, 3600)) e.push("wake_s");
    if (!intIn(f.filter_days || "", 0, 365)) e.push("filter_days");
  }
  for (const k of s.opts.reject) if (!e.includes(k)) e.push(k);
  return e;
}

function publicState(s) {
  const c = Object.assign({}, s.c);
  c.wifi_pass_set = c.wifi_pass !== ""; c.mqtt_pass_set = c.mqtt_pass !== "";
  delete c.wifi_pass; delete c.mqtt_pass;
  for (const k of ["night_start", "night_end", "brightness", "wake_s", "filter_days", "mqtt_port"]) c[k] = Number(c[k]);
  return { fw: s.fw, screen: s.screen, rev: s.rev, configured: s.configured, ap: s.ap, wifi_joined: s.wifi_joined,
           ip: s.wifi_joined ? s.ip : "", rssi: s.wifi_joined ? s.rssi : 0, mqtt_ok: s.mqtt_ok, time: s.time, c };
}

function save(s, f) {
  const old = s.c, c = Object.assign({}, old);
  const screenFields = s.screen ? SCREEN_FIELDS : [];
  for (const k of ["ssid", "mqtt_host", "mqtt_port", "mqtt_user", "mqtt_prefix", "tz", ...screenFields]) c[k] = BOOL.includes(k) ? f[k] === "1" : f[k];
  c.mqtt_on = f.mqtt_on === "1";
  if (!s.screen) { c.wifi_on = true; c.mode = "bridge"; }
  if (c.mode === "client") { c.wifi_on = true; c.mqtt_on = true; }
  for (const k of ["mqtt_port", "brightness", "night_start", "night_end", "wake_s", "filter_days"]) c[k] = Number(c[k]);
  // Passwords: empty with the same network keeps it, with another network = open network
  c.wifi_pass = f.wifi_pass !== "" ? f.wifi_pass : (f.ssid === old.ssid ? old.wifi_pass : "");
  // Empty MQTT password keeps it while there is a user; no user = no login
  c.mqtt_pass = c.mqtt_user === "" ? "" : (f.mqtt_pass !== "" ? f.mqtt_pass : old.mqtt_pass);
  const restart = !!s.opts.restart_on_save || c.mode !== old.mode || c.wifi_on !== old.wifi_on;
  const join = !restart && c.wifi_on && (c.ssid !== old.ssid || f.wifi_pass !== "" || !s.wifi_joined);
  s.c = c; s.configured = true;
  return { restart, join };
}

export function startMock({ port = 0, name = "first", opts = {}, quiet = true } = {}) {
  const gz = pageBytes();
  let s = scenario(name, opts);
  const log = [];
  const hanging = new Set();

  const send = (res, code, obj) => {
    const b = Buffer.from(JSON.stringify(obj));
    res.writeHead(code, { "Content-Type": "application/json; charset=utf-8", "Cache-Control": "no-store", "Content-Length": b.length });
    res.end(b);
  };
  const restartSoon = () => { setTimeout(() => { s.downUntil = Date.now() + s.opts.restart_ms; s.restarts++; }, 1500); };
  const joinState = () => {
    const j = s.join;
    if (!j) return { state: "failed" };
    if (Date.now() < j.until) return { state: "trying" };
    if (j.fail) return { state: "failed" };
    s.wifi_joined = true; s.ip = "192.168.1.42"; s.rssi = -55;
    return { state: "ok", ip: s.ip };
  };

  const server = http.createServer((req, res) => {
    const chunks = [];
    req.on("data", (d) => chunks.push(d));
    req.on("end", () => {
      const body = Buffer.concat(chunks).toString("utf8");
      const url = new URL(req.url, "http://device");
      const p = url.pathname;
      log.push({ method: req.method, path: p, headers: req.headers, body, at: Date.now() });
      if (!quiet) console.log(req.method, req.url);

      if (p.startsWith("/__test/")) {
        const j = body ? JSON.parse(body) : {};
        if (p === "/__test/scenario" && req.method === "POST") {
          const { name: n, ...o } = j;
          s = scenario(n || "first", o); log.length = 0;
          return send(res, 200, { ok: true });
        }
        if (p === "/__test/down" && req.method === "POST") {
          s.down = j.mode || false;
          if (!s.down) { for (const r of hanging) r.destroy(); hanging.clear(); }
          return send(res, 200, { ok: true });
        }
        if (p === "/__test/log") return send(res, 200, { requests: log, stored: s.c, restarts: s.restarts, erased: s.erased });
        return send(res, 404, { ok: false });
      }

      // Not answering: restarting, gone to another network, or told so by a test
      const down = s.down || (Date.now() < s.downUntil ? "drop" : false);
      if (down === "drop") return req.socket.destroy();
      if (down === "hang") { hanging.add(req.socket); req.socket.on("close", () => hanging.delete(req.socket)); return; }

      if (req.method === "POST" && req.headers["x-requested-with"] !== "ComfoSense") {
        res.writeHead(403, { "Content-Type": "text/plain" }); return res.end("Forbidden");
      }
      if (req.method === "GET" && p === "/setup") {
        res.writeHead(200, { "Content-Type": "text/html; charset=utf-8", "Content-Encoding": "gzip", "Cache-Control": "no-store", "Content-Length": gz.length });
        return res.end(gz);
      }
      if (req.method === "GET" && p === "/") {
        // The device's existing web log / firmware update page
        res.writeHead(200, { "Content-Type": "text/html; charset=utf-8" });
        return res.end("<!DOCTYPE html><title>Web log</title><h1 id=\"weblog\">Web log</h1>");
      }
      if (req.method === "GET" && p === "/api/state") return send(res, 200, publicState(s));
      if (p === "/api/scan" && req.method === "POST") { s.scanUntil = Date.now() + s.opts.scan_ms; s.scanned = true; return send(res, 200, { ok: true }); }
      if (p === "/api/scan" && req.method === "GET") {
        if (Date.now() < s.scanUntil) return send(res, 200, { scanning: true });
        return send(res, 200, { scanning: false, nets: s.scanned ? s.opts.nets : [] });
      }
      if (p === "/api/save" && req.method === "POST") {
        if (!/^application\/x-www-form-urlencoded/.test(req.headers["content-type"] || "")) return send(res, 400, { ok: false, errors: [] });
        const f = Object.fromEntries(new URLSearchParams(body));
        const errors = validate(s, f);
        if (errors.length) return send(res, 400, { ok: false, errors });
        const r = save(s, f);
        if (r.restart) restartSoon();
        if (r.join) {
          s.join = { until: Date.now() + s.opts.join_ms, fail: s.c.wifi_pass.startsWith("wrong") };
          s.wifi_joined = false;
          if (s.opts.vanish_after_join) setTimeout(() => { s.down = "drop"; }, 50);
        }
        return send(res, 200, { ok: true, restart: r.restart, join: r.join });
      }
      if (p === "/api/join" && req.method === "GET") return send(res, 200, joinState());
      if (p === "/api/restart" && req.method === "POST") { restartSoon(); return send(res, 200, { ok: true }); }
      if (p === "/api/erase" && req.method === "POST") {
        const opts0 = s.opts, n = s.screen ? "first" : "box", erased = s.erased + 1;
        s = scenario(n, opts0); s.erased = erased; restartSoon();
        return send(res, 200, { ok: true });
      }
      res.writeHead(404, { "Content-Type": "text/plain" }); res.end("Not found");
    });
  });
  return new Promise((resolve) => server.listen(port, "127.0.0.1", () => {
    resolve({ server, port: server.address().port, close: () => new Promise((r) => { for (const x of hanging) x.destroy(); server.closeAllConnections(); server.close(r); }) });
  }));
}

if (process.argv[1] && path.resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
  const arg = (k, d) => { const i = process.argv.indexOf(k); return i > 0 ? process.argv[i + 1] : d; };
  const name = arg("--scenario", "first");
  if (!["first", "home", "box"].includes(name)) { console.error("scenario: first, home or box"); process.exit(2); }
  startMock({ port: Number(arg("--port", 8080)), name, quiet: false }).then(({ port }) => {
    console.log(`mock device (${name}) at http://127.0.0.1:${port}/setup`);
  });
}
