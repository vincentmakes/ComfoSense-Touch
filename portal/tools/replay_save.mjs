// Replays the setup page's POST /api/save bodies against the firmware's
// rules and the mock, and lists where their answers differ. Plain node + g++,
// no npm, no browser.
//
//   node portal/tools/replay_save.mjs
//
// The bodies are made by the page's own body() function (taken from
// portal/web/index.html) from the form as load() fills it for the mock's
// scenarios, with the edits of each case. Firmware side: applyForm() of
// src/portal/portal_logic.h, compiled from portal/tools/replay_form.cpp.
import { execFileSync } from "node:child_process";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { startMock } from "./mock_device.mjs";

const ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "..", "..");
const page = fs.readFileSync(path.join(ROOT, "portal", "web", "index.html"), "utf8");
const src = page.match(/\nfunction body\(c\) \{[\s\S]*?\n\}\n/);
if (!src) throw new Error("body() not found in portal/web/index.html");
const makeBody = (dev) => new Function("dev", src[0] + "; return body;")(dev);

// The form as load() fills it from the device's state, read back by collect()
const formOf = (c) => ({
  wifi_on: c.wifi_on, ssid: c.ssid, wifi_pass: "", mode: c.mode, mqtt_on: c.mqtt_on, mqtt_host: c.mqtt_host,
  mqtt_port: c.mqtt_port, mqtt_user: c.mqtt_user, mqtt_pass: "", mqtt_prefix: c.mqtt_prefix, tz: c.tz,
  lang: c.lang, dim_on: c.dim_on, brightness: c.brightness, night_on: c.night_on, night_start: c.night_start,
  night_end: c.night_end, night_always: c.night_always, wake_s: c.wake_s, filter_days: c.filter_days,
  name: c.name,
});

const NEW_NET = { ssid: "MyHome", wifi_pass: "home-secret-1" };
const BROKER = { mqtt_host: "192.168.1.10" };
const CASES = [
  ["first start: network + broker", "first", {}, { ...NEW_NET, ...BROKER }],
  ["first start: network, MQTT off", "first", {}, { ...NEW_NET, mqtt_on: false }],
  ["first start: open network", "first", {}, { ssid: "Cafe open", mqtt_on: false }],
  ["wrong: no network chosen", "first", {}, { ...BROKER }],
  ["wrong: password too short", "first", {}, { ssid: "MyHome", wifi_pass: "short", ...BROKER }],
  ["wrong: name 33 bytes", "first", {}, { ssid: "x".repeat(33), wifi_pass: "home-secret-1", mqtt_on: false }],
  ["wrong: MQTT port empty", "home", {}, { mqtt_port: NaN }],
  ["wrong: MQTT port 70000", "home", {}, { mqtt_port: 70000 }],
  ["wrong: server with a space", "home", {}, { mqtt_host: "my broker" }],
  ["wrong: server non-ASCII", "home", {}, { mqtt_host: "brök.lan" }],
  ["wrong: prefix with #", "home", {}, { mqtt_prefix: "comfo#air" }],
  ["wrong: MQTT user 64 chars", "home", {}, { mqtt_user: "u".repeat(64) }],
  ["wrong: time zone with a space", "home", {}, { tz: "CET -1" }],
  ["wrong: wake 3601 s, night on", "home", {}, { wake_s: 3601 }],
  ["wake empty, night off", "home", {}, { night_on: false, wake_s: NaN }],
  ["wrong: filter days 400", "home", {}, { filter_days: 400 }],
  ["wrong: night window empty", "home", {}, { night_start: 600, night_end: 600 }],
  ["night window empty, always", "home", {}, { night_start: 600, night_end: 600, night_always: true }],
  ["wrong: Wi-Fi password 64 non-hex", "home", {}, { wifi_pass: "g".repeat(64) }],
  ["home: nothing changed", "home", {}, {}],
  ["home: other network", "home", {}, { ssid: "Garage", wifi_pass: "garage-pass" }],
  ["home: language + brightness + tz", "home", {}, { lang: "fr", brightness: 80, tz: "GMT0BST,M3.5.0/1,M10.5.0" }],
  ["home: new MQTT password", "home", {}, { mqtt_pass: "new-secret" }],
  ["home: dimming off", "home", {}, { dim_on: false }],
  ["remote client", "home", {}, { mode: "client" }],
  ["remote client, MQTT and Wi-Fi off sent", "home", {}, { mode: "client", mqtt_on: false, wifi_on: false }],
  ["remote client from first start", "first", {}, { mode: "client", ...NEW_NET, ...BROKER }],
  ["Wi-Fi off", "home", {}, { wifi_on: false }],
  ["Wi-Fi off from first start", "first", {}, { wifi_on: false, mqtt_on: false }],
  ["bridge box: first start", "box", {}, { ...NEW_NET, ...BROKER }],
  ["bridge box: network only", "box", {}, { ...NEW_NET, mqtt_on: false }],
  ["bridge box: no network", "box", {}, { ...BROKER }],
  ["unchanged prefix home.vent/comfoair", "home", { prefix: "home.vent/comfoair" }, {}],
  ["prefix changed to home.vent/comfoair", "home", {}, { mqtt_prefix: "home.vent/comfoair" }],
  ["name set", "home", {}, { name: "Living room" }],
  ["name with accents, 24 bytes", "home", {}, { name: "Küche Küche Küche Kü" }],
  ["name with spaces around (the device trims)", "home", {}, { name: "  Hall  " }],
  ["name markup is only text", "home", {}, { name: "<img src=x onerror=1>" }],
  ["wrong: name 25 bytes", "home", {}, { name: "x".repeat(25) }],
  ["wrong: name 13 accented letters (26 bytes)", "home", {}, { name: "é".repeat(13) }],
  ["wrong: name with a tab", "home", {}, { name: "a\tb" }],
  ["name on a bridge box", "box", {}, { ...NEW_NET, ...BROKER, name: "Cellar" }],
];

const tmp = fs.mkdtempSync(path.join(os.tmpdir(), "replay-"));
const bin = path.join(tmp, "replay_form");
execFileSync("g++", ["-std=c++11", "-Wall", "-Wextra", "-Werror", "-o", bin, path.join(ROOT, "portal", "tools", "replay_form.cpp")]);

const mock = await startMock({ name: "first" });
const base = `http://127.0.0.1:${mock.port}`;
const rows = [];
const lines = [];
for (const [label, scen, opts, edits] of CASES) {
  await fetch(base + "/__test/scenario", { method: "POST", body: JSON.stringify({ name: scen, ...opts }) });
  const dev = await (await fetch(base + "/api/state")).json();
  const body = makeBody(dev)(Object.assign(formOf(dev.c), edits));
  const r = await fetch(base + "/api/save", {
    method: "POST", body,
    headers: { "Content-Type": "application/x-www-form-urlencoded", "X-Requested-With": "ComfoSense" },
  });
  const j = await r.json();
  const stored = (await (await fetch(base + "/__test/log")).json()).stored;
  rows.push({ label, body, mock: { ok: j.ok, errors: j.errors || [], restart: !!j.restart, join: !!j.join, name: j.ok ? stored.name : dev.c.name } });
  lines.push(`${scen}\t${opts.prefix || "-"}\t${body}`);
}
await mock.close();
const out = execFileSync(bin, { input: lines.join("\n") + "\n" }).toString().trim().split("\n").map((l) => JSON.parse(l));

const fmt = (a) => (a.ok ? `ok restart=${a.restart ? 1 : 0} join=${a.join ? 1 : 0}` : `400 [${a.errors.join(",")}]`) +
  (a.name ? ` name="${a.name}"` : "");
let diff = 0;
console.log("| Case | Mock | Firmware | Same |");
console.log("| --- | --- | --- | --- |");
rows.forEach((row, i) => {
  const fw = out[i], m = row.mock;
  const same = fmt(fw) === fmt(m);
  if (!same) diff++;
  console.log(`| ${row.label} | ${fmt(m)} | ${fmt(fw)} | ${same ? "yes" : "**no**"} |`);
});
console.log(`\n${rows.length} cases, ${diff} differences`);
if (process.argv.includes("--bodies")) rows.forEach((r) => console.log(r.label + ": " + r.body));
fs.rmSync(tmp, { recursive: true, force: true });
process.exit(diff ? 1 : 0);
