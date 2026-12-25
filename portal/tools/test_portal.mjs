// Browser tests of the setup page against the mock device. Plain node and
// Playwright (installed globally; not part of CI, which has no browser).
//
//   node portal/tools/test_portal.mjs [name filter]
//
// Checks first that src/portal/portal_page.h is the build of portal/web/
// (the mock serves the header's bytes). Exits 1 when a test fails.
import { createRequire } from "node:module";
import { execFileSync } from "node:child_process";
import fs from "node:fs";
import http from "node:http";
import path from "node:path";
import { fileURLToPath } from "node:url";
import zlib from "node:zlib";
import { startMock, pageBytes } from "./mock_device.mjs";

const ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "..", "..");
const require = createRequire(import.meta.url);
function loadPlaywright() {
  try { return require("playwright"); } catch (e) { /* not next to this file */ }
  const globalRoot = execFileSync("npm", ["root", "-g"], { encoding: "utf8" }).trim();
  return createRequire(path.join(globalRoot, "noop.js"))("playwright");
}
const { chromium } = loadPlaywright();

try {
  execFileSync("python3", [path.join(ROOT, "scripts", "portal", "build.py"), "--check"], { stdio: "inherit" });
} catch (e) {
  console.error("FAIL: the header is not up to date");
  process.exit(1);
}

const LANGS = ["en", "de", "fr", "it", "nl", "es"];
const T = JSON.parse(fs.readFileSync(path.join(ROOT, "portal", "web", "i18n.json"), "utf8"));
const tx = (k, lang, v) => (T[k][LANGS.indexOf(lang)] || T[k][0]).replace(/\{(\w+)\}/g, (_, n) => (v && v[n] !== undefined ? v[n] : ""));
const SECRETS = ["home-secret-1", "mqtt-secret-1", "correct horse", "s3cret-mqtt"];

const mock = await startMock({ name: "first" });
const BASE = `http://127.0.0.1:${mock.port}`;
const browser = await chromium.launch();
const tests = [];
const test = (name, fn) => tests.push({ name, fn });
class Fail extends Error {}
const ok = (cond, text) => { if (!cond) throw new Fail(text); };
const eq = (a, b, text) => { if (a !== b) throw new Fail(`${text}: got ${JSON.stringify(a)}, expected ${JSON.stringify(b)}`); };

async function device(path, body) {
  const r = await fetch(BASE + path, body === undefined ? {} : { method: "POST", body: JSON.stringify(body) });
  return r.json();
}
const setScenario = (name, opts) => device("/__test/scenario", Object.assign({ name }, opts || {}));
const setDown = (mode) => device("/__test/down", { mode });
const deviceLog = () => device("/__test/log");

// The marketing site the Firmware card reads (FW_SITE of the page). Never
// reached: page.route() answers it. site: firmware.json as an object (or a
// string, sent as it is), file: the update file, hold: never answer the file.
const SITE = "https://comfosense-touch.verdet.me/firmware/";
const UPDATE = "comfosense-touch-update.bin";
// An application image as the device checks it (update_image.h), its version in esp_app_desc_t
function appImage(version, size = 200000, app = true) {
  const b = Buffer.alloc(size, 0xff);
  b[0] = 0xe9; b.writeUInt16LE(app ? 9 : 0, 12); b.writeUInt32LE(app ? 0xabcd5432 : 0, 32);
  b.fill(0, 48, 80); b.write(version, 48, "latin1");
  return b;
}
const fwJson = (version, size = 200000, more) => Object.assign({ version, chip: "ESP32-S3",
  factory: { file: "comfosense-touch-factory.bin", size: 300000, sha256: "0".repeat(64) },
  update: { file: UPDATE, size, sha256: "0".repeat(64) } }, more || {});

// Opens the page in a fresh browser context. Every request must go to the device
// or FW_SITE, no page error, and no answer of the device may hold a password.
let current = null;
async function open(scenario, o = {}) {
  await setScenario(scenario, Object.assign({ scan_ms: 300 }, o.opts));
  if (o.down) await setDown(o.down);
  const ctx = await browser.newContext({ viewport: o.viewport || { width: 390, height: 844 }, locale: o.locale || "en-GB",
                                         timezoneId: o.tz || "Europe/Zurich", deviceScaleFactor: o.scale || 1 });
  const page = await ctx.newPage();
  const problems = [], bodies = [], site = [];
  const fwv = (o.opts && o.opts.fw) || "2.0.0";
  const json = o.site !== undefined ? o.site : fwJson(fwv);
  const file = o.file || appImage(json && typeof json.version === "string" ? json.version : fwv);
  await page.route(SITE + "**", (r) => {
    const name = r.request().url().slice(SITE.length);
    site.push(name);
    const cors = { "Access-Control-Allow-Origin": "*" };
    if (name === "firmware.json") {
      if (o.siteDown) return r.abort("internetdisconnected");
      return r.fulfill({ status: 200, headers: cors, contentType: "application/json", body: typeof json === "string" ? json : JSON.stringify(json) });
    }
    if (o.hold) return;   // no answer at all: the page's 30 s stall timer
    return r.fulfill({ status: 200, headers: cors, contentType: "application/octet-stream", body: file });
  });
  page.on("request", (r) => {
    const u = new URL(r.url());
    if (u.host === "comfosense-touch.verdet.me" ? !/^\/firmware\/[A-Za-z0-9._-]+$/.test(u.pathname) : u.host !== `127.0.0.1:${mock.port}` && u.protocol !== "data:") problems.push("request to " + r.url());
  });
  page.on("pageerror", (e) => problems.push("page error: " + e.message));
  page.on("console", (m) => { if (m.type() === "error" && !/Failed to load resource|ERR_EMPTY_RESPONSE|ERR_CONNECTION/.test(m.text())) problems.push("console: " + m.text()); });
  page.on("response", async (r) => { if (r.url().includes("/api/")) { try { bodies.push(await r.text()); } catch (e) { /* gone */ } } });
  current = { ctx, page, problems, bodies, site };
  if (o.before) await o.before(page);
  await page.goto(BASE + "/setup");
  if (!o.noWait) await ready(page);
  return page;
}
// Closes the page of the test; fails on what it saw
async function closePage() {
  const c = current; current = null;
  await c.ctx.close();
  if (c.problems.length) throw new Fail(c.problems.join("; "));
}
// The form is shown and the first scan is over
async function ready(page) {
  await page.waitForSelector("#page:not([hidden])", { timeout: 10000 });
  await page.waitForFunction(() => !document.getElementById("scan").disabled, null, { timeout: 20000 });
}
const msg = (page) => page.textContent("#msg");
const waitMsg = (page, text, ms) => page.waitForFunction((t) => document.getElementById("msg").textContent === t, text, { timeout: ms || 15000 })
  .catch(async () => { throw new Fail(`message "${text}" not shown, it is "${await msg(page)}"`); });
const visible = (page, sel) => page.isVisible(sel);
// A switch, as a keyboard user sets it (the fixed Save bar may cover it for a click)
async function setSwitch(page, id, on) {
  if ((await page.isChecked(id)) === on) return;
  await page.focus(id);
  await page.keyboard.press("Space");
  eq(await page.isChecked(id), on, id + " switched");
}
async function fillFirstStart(page, pass) {
  await page.selectOption("#ssid_sel", "MyHome");
  await page.fill("#wifi_pass", pass);
  await page.fill("#mqtt_host", "192.168.1.10");
  await page.fill("#mqtt_user", "ha");
  await page.fill("#mqtt_pass", "s3cret-mqtt");
}
const saves = async () => (await deviceLog()).requests.filter((r) => r.path === "/api/save");
async function noSecretsInDom(page) {
  const dom = await page.evaluate(() => document.documentElement.outerHTML + "\n" +
    [...document.querySelectorAll("input")].map((i) => i.value).join("\n"));
  for (const s of SECRETS) ok(!dom.includes(s), `password "${s}" in the page`);
}

// ---------------------------------------------------------------------------

test("first start: join a network until connected", async () => {
  const page = await open("first", { tz: "Europe/Lisbon" });
  eq(await page.getAttribute("html", "lang"), "en", "page language");
  eq(await page.inputValue("#tz_sel"), "Europe/Lisbon", "time zone of the browser preselected");
  ok(await page.isVisible("#chips .chip.no"), "setup Wi-Fi chip");
  const options = await page.$$eval("#ssid_sel option", (o) => o.map((x) => x.textContent));
  ok(options.some((x) => x.includes("Cafe open") && x.includes("(open)")), "open network marked");
  eq(options[options.length - 1], tx("other_net", "en"), "last entry");
  await fillFirstStart(page, "correct horse");
  await page.click("#save");
  await waitMsg(page, tx("msg_joining", "en", { ssid: "MyHome" }), 3000);
  eq(await page.isDisabled("#save"), true, "Save disabled while joining");
  await waitMsg(page, tx("msg_joined", "en", { ssid: "MyHome", ip: "192.168.1.42" }));
  await page.waitForFunction(() => !document.getElementById("wifi-pass-saved").hidden);
  eq(await page.inputValue("#wifi_pass"), "", "Wi-Fi password field emptied");
  eq(await page.inputValue("#mqtt_pass"), "", "MQTT password field emptied");
  const log = await deviceLog();
  const s = log.requests.find((r) => r.path === "/api/save");
  eq(s.headers["x-requested-with"], "ComfoSense", "POST header");
  ok(/^application\/x-www-form-urlencoded/.test(s.headers["content-type"]), "form body");
  const f = Object.fromEntries(new URLSearchParams(s.body));
  eq(Object.keys(f).sort().join(","), "brightness,dim_on,filter_days,lang,mode,mqtt_host,mqtt_on,mqtt_pass,mqtt_port,mqtt_prefix,mqtt_user,name,night_always,night_end,night_on,night_start,ssid,tz,wake_s,wifi_on,wifi_pass", "fields sent");
  eq(f.wifi_on, "1", "wifi_on"); eq(f.mode, "bridge", "mode");
  eq(log.stored.ssid, "MyHome", "stored network"); eq(log.stored.wifi_pass, "correct horse", "stored password");
  eq(log.stored.tz, "WET0WEST,M3.5.0/1,M10.5.0", "stored time zone"); eq(log.stored.mqtt_pass, "s3cret-mqtt", "stored MQTT password");
  ok(log.requests.filter((r) => r.method === "POST").every((r) => r.headers["x-requested-with"] === "ComfoSense"), "every POST has the header");
  await noSecretsInDom(page);
});

test("wrong Wi-Fi password", async () => {
  const page = await open("first");
  await fillFirstStart(page, "wrongpass1");
  await page.click("#save");
  await waitMsg(page, tx("msg_failed", "en", { ssid: "MyHome" }));
  eq(await page.getAttribute("#msg", "class"), "bad", "error colour");
  eq(await page.isDisabled("#save"), false, "Save usable again");
  eq(await page.inputValue("#wifi_pass"), "wrongpass1", "typed password kept to correct it");
});

test("Wi-Fi password counted in bytes, as the device does", async () => {
  const page = await open("first");
  await fillFirstStart(page, "\u00e4\u00e4\u00e4");          // 3 letters, 6 bytes
  await page.click("#save");
  ok(await visible(page, "#wifi-pass-err"), "6 bytes: too short");
  await page.fill("#wifi_pass", "\u00e4".repeat(32));          // 32 letters, 64 bytes, not hex
  await page.click("#save");
  ok(await visible(page, "#wifi-pass-err"), "64 bytes that are not hex digits");
  eq((await saves()).length, 0, "nothing sent while marked");
  const pass = "\u00e4".repeat(31) + "a";                       // 63 bytes
  await page.fill("#wifi_pass", pass);
  await page.click("#save");
  await waitMsg(page, tx("msg_joined", "en", { ssid: "MyHome", ip: "192.168.1.42" }));
  eq((await deviceLog()).stored.wifi_pass, pass, "63 bytes accepted and stored");
});

test("field checks of the page", async () => {
  const page = await open("first");
  await page.click("#save");
  eq(await msg(page), tx("msg_fix", "en"), "message");
  ok(await visible(page, "#ssid-err"), "network needed");
  eq(await page.textContent("#mqtt-host-err"), tx("server", "en") + ": " + tx("err_required", "en"), "server needed");
  eq(await page.evaluate(() => document.activeElement.id), "ssid_sel", "focus on the first wrong field");
  eq(await page.getAttribute("#ssid_sel", "aria-invalid"), "true", "aria-invalid");
  // A network that needs a password, with none typed
  await page.selectOption("#ssid_sel", "Garage");
  await page.fill("#mqtt_host", "broker");
  await page.click("#save");
  ok(await visible(page, "#wifi-pass-err"), "password needed for a locked network");
  await page.fill("#wifi_pass", "short");
  await page.fill("#mqtt_port", "0");
  await page.fill("#mqtt_prefix", "comfo air");
  await page.click("#save");
  ok(await visible(page, "#wifi-pass-err"), "password too short");
  await page.fill("#wifi_pass", "0123456789abcdef0123456789ABCDEF0123456789abcdef0123456789abcdeg");
  await page.click("#save");
  ok(await visible(page, "#wifi-pass-err"), "64 characters that are not hex digits");
  await page.fill("#wifi_pass", "x".repeat(64));
  eq((await page.inputValue("#wifi_pass")).length, 64, "64 characters can be typed");
  await page.fill("#wifi_pass", "0123456789abcdef0123456789ABCDEF0123456789abcdef0123456789abcdef");
  await page.click("#save");
  ok(!(await visible(page, "#wifi-pass-err")), "64 hex digits accepted");
  await page.fill("#wifi_pass", "short");
  eq(await page.textContent("#mqtt-host-err"), tx("port", "en") + ": " + tx("err_port", "en"), "port text");
  ok(await visible(page, "#prefix-err"), "prefix");
  ok(!(await visible(page, "#ssid-err")), "network now fine");
  await setSwitch(page, "#night_on", true);
  await page.fill("#wake_s", "2");
  await page.click("#save");
  ok(await page.$eval("#wake_s", (e) => e.classList.contains("bad")), "wake time marked");
  // Other time zone: POSIX text with a space
  await page.selectOption("#tz_sel", "\u0000");
  await page.fill("#tz", "CET -1");
  await page.click("#save");
  ok(await page.$eval("#tz", (e) => e.classList.contains("bad")), "POSIX text marked");
  // Language of the marks follows the page language
  await page.selectOption("#ui-lang", "1");
  eq(await page.textContent("#mqtt-host-err"), tx("port", "de") + ": " + tx("err_port", "de"), "port text in German");
  eq((await saves()).length, 0, "nothing sent while fields are wrong");
});

test("fields the device refuses are marked", async () => {
  const page = await open("first", { opts: { reject: ["mqtt_prefix", "tz", "filter_days"] } });
  await fillFirstStart(page, "correct horse");
  await page.click("#save");
  await waitMsg(page, tx("msg_fix", "en"), 3000);
  ok(await visible(page, "#prefix-err"), "prefix error shown");
  ok(await page.$eval("#tz_sel", (e) => e.classList.contains("bad")), "time zone marked");
  ok(await page.$eval("#filter_days", (e) => e.classList.contains("bad")), "filter days marked");
  eq(await page.evaluate(() => document.activeElement.id), "mqtt_prefix", "focus on the first refused field");
  eq(await page.isDisabled("#save"), false, "Save usable again");
});

test("remote client forces Wi-Fi and MQTT on, mode change restarts", async () => {
  const page = await open("home");
  await setSwitch(page, "#wifi_on", false);
  await setSwitch(page, "#mqtt_on", false);
  await page.click("label[for=mode_client]");
  ok(await page.isChecked("#mode_client"), "client chosen");
  ok(await page.isChecked("#wifi_on") && await page.isDisabled("#wifi_on"), "Wi-Fi on and locked");
  ok(await page.isChecked("#mqtt_on") && await page.isDisabled("#mqtt_on"), "MQTT on and locked");
  ok(await visible(page, "#mqtt-fields") && await visible(page, "#wifi-fields"), "fields shown");
  ok(await page.$eval("#mode-client", (e) => e.classList.contains("on")), "card highlighted");
  await page.click("#save");
  await waitMsg(page, tx("msg_restart", "de"), 3000);
  const f = Object.fromEntries(new URLSearchParams((await saves())[0].body));
  eq(f.mode, "client", "mode sent"); eq(f.wifi_on, "1", "wifi_on sent"); eq(f.mqtt_on, "1", "mqtt_on sent");
  // Back after the restart: the page reloads itself
  await page.waitForEvent("load", { timeout: 20000 });
  await ready(page);
  ok((await page.textContent("#sub")).includes(tx("mode_client", "de")), "client mode shown after the reload");
});

test("MQTT prefix the device reported is kept, a new one is checked", async () => {
  const page = await open("home", { opts: { prefix: "home.vent/comfoair" } });
  eq(await page.inputValue("#mqtt_prefix"), "home.vent/comfoair", "prefix shown");
  await page.fill("#filter_days", "30");   // a change that needs no restart
  await page.click("#save");
  await waitMsg(page, tx("msg_saved", "de"), 3000);
  const f = Object.fromEntries(new URLSearchParams((await saves())[0].body));
  eq(f.mqtt_prefix, "home.vent/comfoair", "prefix sent unchanged");
  eq((await deviceLog()).stored.filter_days, 30, "other field saved");
  await page.fill("#mqtt_prefix", "a.b");
  await page.click("#save");
  ok(await visible(page, "#prefix-err"), "new prefix with a dot marked");
  eq(await msg(page), tx("msg_fix", "de"), "message");
  eq((await saves()).length, 1, "not sent");
});

test("Wi-Fi off shows the warning", async () => {
  const page = await open("home");
  ok(!(await visible(page, "#wifi-warn")), "no warning while on");
  await setSwitch(page, "#wifi_on", false);
  ok(await visible(page, "#wifi-warn"), "warning");
  eq(await page.textContent("#wifi-warn"), tx("wifi_off_warn", "de"), "warning text");
  ok(!(await visible(page, "#wifi-fields")), "Wi-Fi fields hidden");
});

test("line under the title names the board as the device reports it", async () => {
  for (const rev of ["Rev 3", "Rev 4"]) {
    const page = await open("first", { opts: { rev } });
    eq(await page.textContent("#sub"), `Firmware 2.0.0 · ${tx("board_touch", "en")} ${rev} · ${tx("mode_bridge", "en")}`, rev);
  }
});

test("bridge box: no mode, no screen, no Wi-Fi switch", async () => {
  const page = await open("box");
  for (const id of ["#sec-mode", "#sec-screen", "#wifi-on-line"]) ok(!(await visible(page, id)), id + " hidden");
  eq(await page.textContent("#sub"), `Firmware 2.0.0 · ${tx("board_box", "en")} · ${tx("mode_bridge", "en")}`, "bridge box named, no board revision");
  ok(await visible(page, "#wifi-fields"), "Wi-Fi fields shown");
  await fillFirstStart(page, "correct horse");
  await page.click("#save");
  await waitMsg(page, tx("msg_joined", "en", { ssid: "MyHome", ip: "192.168.1.42" }));
  const f = Object.fromEntries(new URLSearchParams((await saves())[0].body));
  eq(Object.keys(f).sort().join(","), "mqtt_host,mqtt_on,mqtt_pass,mqtt_port,mqtt_prefix,mqtt_user,name,ssid,tz,wifi_pass", "fields sent by a bridge box");
});

test("restart dialog: focus, Escape, Tab, confirm", async () => {
  const page = await open("home");
  await page.focus("#restart");
  await page.keyboard.press("Enter");
  ok(await visible(page, "#dlg"), "dialog open");
  eq(await page.textContent("#dlg-t"), tx("restart_title", "de"), "title");
  eq(await page.evaluate(() => document.activeElement.id), "dlg-no", "focus on Cancel");
  for (let i = 0; i < 5; i++) {
    await page.keyboard.press(i % 2 ? "Shift+Tab" : "Tab");
    ok(await page.evaluate(() => document.getElementById("dlg").contains(document.activeElement)), "focus stays in the dialog");
  }
  await page.keyboard.press("Escape");
  ok(!(await visible(page, "#dlg")), "Escape closes");
  eq(await page.evaluate(() => document.activeElement.id), "restart", "focus back on Restart");
  await page.click("#restart");
  await page.click("#dlg-no");
  eq((await deviceLog()).requests.filter((r) => r.path === "/api/restart").length, 0, "Cancel sends nothing");
  await page.click("#restart");
  await page.click("#dlg-yes");
  await waitMsg(page, tx("msg_restart", "de"), 3000);
  eq((await deviceLog()).requests.filter((r) => r.path === "/api/restart" && r.headers["x-requested-with"] === "ComfoSense").length, 1, "restart sent");
  ok(await page.isDisabled("#save") && await page.isDisabled("#erase"), "buttons locked while it restarts");
});

test("erase dialog: confirm, device comes back unconfigured", async () => {
  const page = await open("home");
  await page.click("#erase");
  eq(await page.textContent("#dlg-b"), tx("erase_body", "de"), "dialog text");
  eq(await page.textContent("#dlg-yes"), tx("erase", "de"), "button text");
  await page.click("#dlg-yes");
  await waitMsg(page, tx("msg_restart", "de"), 3000);
  eq((await deviceLog()).erased, 1, "erased");
  await page.waitForEvent("load", { timeout: 20000 });
  await ready(page);
  eq(await page.textContent("#chips .chip.no"), tx("chip_setup", "en"), "setup Wi-Fi after the erase (page in the browser's English)");
  ok(!(await visible(page, "#wifi-pass-saved")), "no stored password");
});

// The bridge box that was set up, disabled and enabled again
const BOX = { set_up: true };
const chips = (page) => page.$$eval("#chips .chip", (l) => l.map((e) => e.textContent));
const bridgePosts = async () => (await deviceLog()).requests.filter((r) => r.path === "/api/bridge");
async function bridgeShown(page, off, lang) {
  const k = off ? "bridge_on" : "bridge_off", c = await chips(page), note = await visible(page, "#bridge-note");
  ok(await visible(page, "#bridge"), "button shown");
  eq(await page.textContent("#bridge"), tx(k, lang), "button text");
  eq(await page.getAttribute("#bridge", "class") || "", off ? "primary" : "", "button style");
  eq(note, off, "note");
  if (off) eq(await page.textContent("#bridge-note"), tx("bridge_off_note", lang), "note text");
  eq(c.includes(tx("chip_bridge_off", lang)), off, "chip Bridge disabled");
  eq(c.includes(tx("chip_mqtt_ok", lang)), !off, "chip MQTT connected");
  ok(!c.includes(tx("chip_mqtt_no", lang)), "no chip MQTT not connected");
  eq(await visible(page, "#app-link"), !off, "Web app link");
}

test("bridge box: disable the bridge, then enable it", async () => {
  const page = await open("box", { opts: BOX });
  await bridgeShown(page, false, "en");
  eq(await page.textContent("#bridge"), "Disable the bridge", "English text");
  await page.click("#bridge");
  eq(await page.textContent("#dlg-t"), "Disable the bridge?", "title");
  eq(await page.textContent("#dlg-b"), tx("bridge_off_body", "en"), "body");
  eq(await page.textContent("#dlg-yes"), tx("bridge_off", "en"), "yes button");
  await page.click("#dlg-no");
  ok(!(await visible(page, "#dlg")), "dialog closed");
  eq((await bridgePosts()).length, 0, "Cancel sends nothing");
  for (const off of [true, false]) {
    await page.click("#bridge");
    if (!off) { eq(await page.textContent("#dlg-t"), "Enable the bridge?", "title"); eq(await page.textContent("#dlg-b"), "The device restarts.", "body"); }
    await page.click("#dlg-yes");
    await waitMsg(page, tx("msg_restart", "en"), 3000);
    for (const id of ["#save", "#bridge", "#restart", "#erase"]) ok(await page.isDisabled(id), id + " locked while it restarts");
    const sent = await bridgePosts();
    eq(sent.length, off ? 1 : 2, "sent once");
    eq(sent[sent.length - 1].body, off ? "on=0" : "on=1", "body sent");
    eq(sent[sent.length - 1].headers["x-requested-with"], "ComfoSense", "POST header");
    await page.waitForEvent("load", { timeout: 20000 });
    await ready(page);
    eq((await deviceLog()).restarts, off ? 1 : 2, "the device restarted");
    await bridgeShown(page, off, "en");
  }
});

test("bridge box: refused or no answer, the button is usable again", async () => {
  const page = await open("box", { opts: BOX });
  await page.route("**/api/bridge", (r) => r.fulfill({ status: 400, contentType: "application/json", body: '{"ok":false}' }), { times: 1 });
  await page.click("#bridge"); await page.click("#dlg-yes");
  await waitMsg(page, tx("msg_no_answer", "en"), 3000);
  ok(!(await page.isDisabled("#bridge")), "usable after a refusal");
  await page.evaluate(() => setMsg("", null, false));
  await setDown("drop");
  await page.click("#bridge"); await page.click("#dlg-yes");
  await waitMsg(page, tx("msg_no_answer", "en"), 3000);
  ok(!(await page.isDisabled("#bridge")), "usable after no answer");
  await bridgeShown(page, false, "en");
});

test("bridge box: the setting cannot be written, the old choice stays", async () => {
  for (const off of [false, true]) {
    const page = await open("box", { opts: Object.assign({ bridge_fail: true, bridge_off: off }, BOX) });
    await page.click("#bridge"); await page.click("#dlg-yes");
    await waitMsg(page, tx("msg_no_answer", "en"), 3000);
    eq((await bridgePosts()).length, 1, "sent once");
    ok(!(await page.isDisabled("#bridge")), "usable after the failure");
    await bridgeShown(page, off, "en");
    await page.reload(); await ready(page);
    await bridgeShown(page, off, "en");
    eq((await deviceLog()).restarts, 0, "no restart");
    if (!off) await closePage();
  }
});

test("bridge box: button and chip follow the page language", async () => {
  const page = await open("box", { opts: Object.assign({ bridge_off: true, others: OTHERS }, BOX) });
  await bridgeShown(page, true, "en");
  for (const lang of ["de", "fr", "it", "nl", "es", "en"]) {
    await page.selectOption("#ui-lang", String(LANGS.indexOf(lang)));
    await bridgeShown(page, true, lang);
  }
  ok(!(await visible(page, "#sec-devs")), "no other devices listed");
  // A save on the disabled box changes the name, not the switch
  await page.fill("#name", "Attic");
  await page.click("#save");
  await waitMsg(page, tx("msg_saved", "en"), 3000);
  const st = (await deviceLog()).stored;
  eq(st.name, "Attic", "name stored"); eq(st.bridge_off, true, "still disabled");
  await closePage();
  const p2 = await open("box", { opts: BOX });
  await p2.selectOption("#ui-lang", "1");
  await bridgeShown(p2, false, "de");
});

test("bridge button: only on a bridge box that was set up", async () => {
  for (const name of ["home", "first", "client", "box"]) {   // box: at its first start
    const page = await open(name);
    ok(!(await visible(page, "#bridge")), name + ": no button");
    ok(!(await visible(page, "#bridge-note")), name + ": no note");
    if (name !== "box") await closePage();
  }
});

test("web log page of a bridge box: enabled, disabled", async () => {
  for (const off of [false, true]) {
    const page = await open("box", { opts: Object.assign({ bridge_off: off }, BOX) });
    await page.goto(BASE + "/?log=1");
    await waitText(page, "#who", (off ? "Bridge (disabled)" : "Bridge") + " \u00b7 comfosense-bridge.local");
    eq(await visible(page, "#app"), !off, "Web app link");
    if (!off) await closePage();
  }
});

test("mock contract: /api/bridge follows the device's rules", async () => {
  const post = async (body, headers) => { const r = await fetch(BASE + "/api/bridge", { method: "POST", body,
    headers: Object.assign({ "X-Requested-With": "ComfoSense", "Content-Type": "application/x-www-form-urlencoded" }, headers) }); return r.status; };
  const get = async (p) => { const r = await fetch(BASE + p); await r.arrayBuffer(); return r.status; };
  for (const [name, opts] of [["home"], ["client"], ["first"], ["box"]]) { await setScenario(name, opts); eq(await post("on=0"), 400, name + ": refused"); }
  await setScenario("box", Object.assign({ others: OTHERS }, BOX));
  for (const body of ["", "on=", "on=2", "on=true", "off=1"]) eq(await post(body), 400, `"${body}" refused`);
  eq(await post("on=0", { "X-Requested-With": "x" }), 403, "without the header");
  eq((await deviceLog()).stored.bridge_off, false, "nothing changed");
  eq(await get("/app"), 200, "/app while enabled");
  await setScenario("box", Object.assign({ others: OTHERS, bridge_off: true }, BOX));
  for (const p of ["/app", "/api/live"]) eq(await get(p), 404, p + " while disabled");
  const press = await fetch(BASE + "/api/app/press", { method: "POST", body: "b=plus", headers: { "X-Requested-With": "ComfoSense", "Content-Type": "application/x-www-form-urlencoded" } });
  eq(press.status, 404, "press while disabled");
  const s = await device("/api/state");
  eq(s.c.bridge_off, true, "bridge_off in the state"); eq(s.mqtt_ok, false, "no MQTT");
  eq((await device("/api/devices")).others.length, 0, "no others");
});

// The header at the window's width: nothing sticks out, is cut or lies on something else
const headerProblems = (page) => page.evaluate(() => {
  const out = [], h = document.querySelector("header"), box = h.getBoundingClientRect(), name = (e) => e.id || e.tagName;
  if (document.documentElement.scrollWidth > window.innerWidth) out.push("wider than the window");
  const shown = [...h.querySelectorAll("*")].filter((e) => !e.closest("svg") && e.getBoundingClientRect().width);
  for (const e of shown) {
    const r = e.getBoundingClientRect();
    if (r.left < box.left - 0.5 || r.right > box.right + 0.5 || r.top < box.top - 0.5 || r.bottom > box.bottom + 0.5) out.push("sticks out: " + name(e));
    if (e.scrollWidth > e.clientWidth + 1 && getComputedStyle(e).display !== "inline") out.push("cut: " + name(e));
  }
  const parts = shown.filter((e) => e.matches("h1, select, nav a")).map((e) => [name(e), e.getBoundingClientRect()]);
  parts.forEach(([a, p], i) => parts.slice(i + 1).forEach(([b, q]) => {
    if (p.left < q.right - 0.5 && q.left < p.right - 0.5 && p.top < q.bottom - 0.5 && q.top < p.bottom - 0.5) out.push(a + " over " + b);
  }));
  return out;
});

test("six languages: every text there, never wider than 320 px", async () => {
  const states = [
    ["home", null], ["first", null], ["box", null],
    ["home", async (p) => { await setSwitch(p, "#wifi_on", false); }],
    ["home", async (p) => { await p.click("label[for=mode_client]"); }],
    ["first", async (p) => { await p.fill("#mqtt_prefix", "a b"); await p.fill("#mqtt_port", ""); await p.click("#save"); }],
    ["home", async (p) => { await p.click("#erase"); }],
    ["box", null, { set_up: true }],
    ["box", null, { set_up: true, bridge_off: true }],
    ["box", async (p) => { await p.click("#bridge"); }, { set_up: true }],
  ];
  for (const lang of LANGS) {
    for (const [sc, act, opts] of states) {
      const page = await open(sc, { viewport: { width: 320, height: 640 }, opts });
      await page.selectOption("#ui-lang", String(LANGS.indexOf(lang)));
      if (act) await act(page);
      eq(await page.getAttribute("html", "lang"), lang, "html lang");
      const want = Object.fromEntries(Object.keys(T).map((k) => [k, tx(k, lang)]));
      const rawKeys = Object.keys(T).filter((k) => !T[k].includes(k));
      const bad = await page.evaluate(([keys, want]) => {
        const out = [];
        for (const e of document.querySelectorAll("[data-t]")) if (!e.textContent.trim() || e.textContent !== want[e.dataset.t]) out.push("empty or wrong: " + e.dataset.t);
        for (const e of document.querySelectorAll("[data-ta]")) for (const a of ["aria-label", "title"]) if (!e.getAttribute(a) || e.getAttribute(a) !== want[e.dataset.ta]) out.push(a + " empty or wrong: " + e.dataset.ta);
        const walk = document.createTreeWalker(document.body, NodeFilter.SHOW_TEXT);
        for (let n; (n = walk.nextNode());) if (keys.includes(n.textContent.trim())) out.push("raw key: " + n.textContent.trim());
        for (const o of document.querySelectorAll("option")) if (!o.textContent.trim() || keys.includes(o.textContent.trim())) out.push("option: " + o.value);
        for (const e of document.querySelectorAll("input, select")) {
          if (e.type === "radio" || e.closest("[hidden]")) continue;
          const named = (e.labels && e.labels.length && [...e.labels].some((l) => l.textContent.trim())) || e.getAttribute("aria-label") ||
            (e.getAttribute("aria-labelledby") && document.getElementById(e.getAttribute("aria-labelledby")).textContent.trim());
          if (!named) out.push("no label: " + e.id);
        }
        if (document.documentElement.scrollWidth > window.innerWidth) out.push("wider than the window: " + document.documentElement.scrollWidth);
        for (const e of document.querySelectorAll("body *")) {
          const r = e.getBoundingClientRect();
          if (r.width && r.right > window.innerWidth + 0.5 && !e.closest("[hidden]")) { out.push("sticks out: " + (e.id || e.tagName)); break; }
        }
        return out;
      }, [rawKeys, want]);
      ok(bad.length === 0, `${lang} / ${sc}${act ? " (changed)" : ""}: ${bad.join("; ")}`);
      const cut = await headerProblems(page);
      ok(cut.length === 0, `${lang} / ${sc}, header: ${cut.join("; ")}`);
      eq(await page.textContent("#save"), tx("save", lang), `${lang}: Save text`);
      await closePage();
    }
  }
});

test("first language: device's when configured, else the browser's, else English", async () => {
  let page = await open("first", { locale: "fr-CH" });
  eq(await page.getAttribute("html", "lang"), "fr", "browser French");
  await closePage();
  page = await open("first", { locale: "ja-JP" });
  eq(await page.getAttribute("html", "lang"), "en", "browser Japanese gives English");
  await closePage();
  page = await open("home", { locale: "fr-FR" });
  eq(await page.getAttribute("html", "lang"), "de", "configured device: its language");
  await page.selectOption("#ui-lang", "4");
  eq(await page.getAttribute("html", "lang"), "nl", "header select changes the page");
  eq(await page.inputValue("#lang"), "de", "device language field unchanged");
  eq(await page.getAttribute("#ui-lang", "aria-label"), tx("language", "nl"), "header select named");
});

test("passwords never in an answer or in the page", async () => {
  const page = await open("home");
  ok(await visible(page, "#wifi-pass-saved") && await visible(page, "#mqtt-pass-saved"), "stored passwords announced");
  eq(await page.inputValue("#wifi_pass"), "", "Wi-Fi password field empty");
  await page.fill("#filter_days", "30");   // a change that needs no restart
  await page.click("#save");
  await waitMsg(page, tx("msg_saved", "de"), 3000);
  const log = await deviceLog();
  eq(log.stored.wifi_pass, "home-secret-1", "empty field keeps the Wi-Fi password");
  eq(log.stored.mqtt_pass, "mqtt-secret-1", "empty field keeps the MQTT password");
  await page.waitForTimeout(500);
  await noSecretsInDom(page);
  for (const b of current.bodies) for (const s of SECRETS) ok(!b.includes(s), `password "${s}" in an answer`);
  const html = zlib.gunzipSync(pageBytes()).toString("utf8");
  const addrs = html.replace(/\/\/ .*$/gm, "").match(/https?:[^"'\s)]*|\/\/[a-z][^"'\s)]*/gi) || [];
  eq(addrs.sort().join(" "), "http:// https://comfosense-touch.verdet.me https://comfosense-touch.verdet.me/firmware/",
     "the only addresses of another host: the Devices card's link (\"http://\" + a checked address), the credit link and FW_SITE");
  ok(!/<(script|link|img|iframe|style)[^>]+(src|href)="(?!data:)/i.test(html), "no script, style, font or picture loaded from anywhere");
  ok(!/\binnerHTML\b|\balert\(|\bconfirm\(|\bprompt\(|localStorage|sessionStorage/.test(html), "no innerHTML, dialogs or storage");
  ok(!/mock|design|sample/i.test(html), "no mention of the mock or the design");
});

test("network names are text, never markup", async () => {
  const evil = '<img src=x onerror="window.__x=1">';
  const page = await open("first", { opts: { nets: [[evil, -50, true], ["MyHome", -60, true]] } });
  const texts = await page.$$eval("#ssid_sel option", (o) => o.map((x) => x.textContent));
  ok(texts.some((x) => x.includes(evil)), "name shown as typed");
  eq(await page.evaluate(() => document.querySelectorAll("img").length + (window.__x || 0)), 0, "no element made from it");
  await page.selectOption("#ssid_sel", "\u0000");
  await page.fill("#ssid", "Hidden <b>net</b>");
  await page.fill("#wifi_pass", "correct horse");
  await page.fill("#mqtt_host", "broker");
  await page.click("#save");
  await waitMsg(page, tx("msg_joined", "en", { ssid: "Hidden <b>net</b>", ip: "192.168.1.42" }));
  eq((await deviceLog()).stored.ssid, "Hidden <b>net</b>", "typed name stored");
  eq(await page.$$eval("#msg b, #chips b", (x) => x.length), 0, "no markup from the name");
});

test("keyboard: every control reached by Tab", async () => {
  const page = await open("home");
  await setSwitch(page, "#night_always", false);
  await page.selectOption("#ssid_sel", "\u0000");
  await page.selectOption("#tz_sel", "\u0000");
  const want = await page.evaluate(() => [...document.querySelectorAll("input, select, button, a[href]")]
    .filter((e) => !e.closest("[hidden]") && !e.disabled && !(e.type === "radio" && !e.checked))
    .map((e) => e.id || e.dataset.show + "-show"));
  await page.focus("#ui-lang");
  const seen = new Set(["ui-lang"]);
  for (let i = 0; i < 80; i++) {
    await page.keyboard.press("Tab");
    seen.add(await page.evaluate(() => { const e = document.activeElement; return e.id || (e.dataset.show ? e.dataset.show + "-show" : e.tagName); }));
  }
  const missing = want.filter((id) => !seen.has(id));
  ok(missing.length === 0, "not reached: " + missing.join(", "));
  // The mode radios with the arrow keys
  await page.focus("#mode_bridge");
  await page.keyboard.press("ArrowDown");
  ok(await page.isChecked("#mode_client"), "arrow key picks the other mode");
  ok(await page.isDisabled("#wifi_on"), "and the page follows");
});

test("device not answering at the first load (hangs), then Try again", async () => {
  // The page loads, the state request never gets an answer
  const held = [];
  const page = await open("home", { noWait: true, before: (p) => p.route("**/api/state", (r) => { held.push(r); }) });
  ok(!(await visible(page, "#page")) && !(await visible(page, "#boot")), "quiet while loading");
  await page.waitForSelector("#boot:not([hidden])", { timeout: 12000 });
  eq(await page.textContent("#boot p"), tx("msg_no_answer", "en"), "message");
  ok(!(await visible(page, "#foot")), "no Save button without the device's state");
  eq(await page.evaluate(() => document.activeElement.id), "retry", "focus on Try again");
  await page.unroute("**/api/state");
  for (const r of held) r.abort().catch(() => {});
  await page.click("#retry");
  await ready(page);
  ok(!(await visible(page, "#boot")), "message gone");
});

test("device not answering at the first load (connection reset)", async () => {
  const page = await open("home", { noWait: true, before: (p) => p.route("**/api/state", (r) => r.abort("connectionreset")) });
  await page.waitForSelector("#boot:not([hidden])", { timeout: 3000 });
  ok(!(await visible(page, "#page")), "no half-filled form");
});

test("device lost after a join: msg_lost, not an error", async () => {
  const page = await open("first", { opts: { vanish_after_join: true } });
  await fillFirstStart(page, "correct horse");
  await page.click("#save");
  await waitMsg(page, tx("msg_lost", "en", { ssid: "MyHome" }), 12000);
  eq(await page.getAttribute("#msg", "class"), "", "not in the error colour");
});

test("save while the device is gone", async () => {
  const page = await open("home");
  await setDown("drop");
  await page.click("#save");
  await waitMsg(page, tx("msg_no_answer", "de"), 10000);
  eq(await page.getAttribute("#msg", "class"), "bad", "error colour");
  eq(await page.isDisabled("#save"), false, "Save usable again");
});

test("scan while the device is gone: the list stays usable", async () => {
  const page = await open("home");
  await setDown("drop");
  await page.click("#scan");
  await page.waitForFunction(() => !document.getElementById("scan").disabled, null, { timeout: 20000 });
  const opts = await page.$$eval("#ssid_sel option", (o) => o.map((x) => x.value));
  ok(opts.includes("\u0000") && opts.includes("MyHome"), "Other network and the stored network still there");
});

test("restart announced, device never answers again: the message stays", async () => {
  const page = await open("home");
  await page.click("#restart");
  await page.click("#dlg-yes");
  await waitMsg(page, tx("msg_restart", "de"), 3000);
  await setDown("drop");
  await page.waitForTimeout(13000);
  eq(await msg(page), tx("msg_restart", "de"), "message stays");
  const polls = (await deviceLog()).requests.filter((r) => r.path === "/api/state").length;
  ok(polls >= 4, "asked again for the state (" + polls + " times)");
});

test("link to the web log page", async () => {
  const page = await open("home");
  await page.click("#log-link");
  await page.waitForSelector("#logs");
  const u = new URL(page.url());
  eq(u.pathname + u.search, "/?log=1", "same tab, path /?log=1");
});

test("links to the web app: on a bridge only (setup page, web log page)", async () => {
  // The bridge with a screen, the bridge box, a device at its first start (a bridge); then a remote client
  for (const [name, shown] of [["home", true], ["box", true], ["first", true], ["client", false]]) {
    const page = await open(name);
    eq(await visible(page, "#app-link"), shown, name + ": setup page");
    if (shown) {
      eq(await page.getAttribute("#app-link", "aria-label"), "Web app", name + ": name");
      await page.click("#app-link"); await page.waitForSelector("#stage");
      eq(new URL(page.url()).pathname, "/app", name + ": same tab, path /app");
    }
    await page.goto(BASE + "/?log=1");
    await page.waitForFunction(() => document.getElementById("who").textContent !== "");
    eq(await visible(page, "#app"), shown, name + ": web log page");
    if (shown) {
      eq(await page.getAttribute("#app", "aria-label"), "Web app", name + ": name on the web log page");
      await page.click("#app"); await page.waitForSelector("#stage");
      eq(new URL(page.url()).pathname, "/app", name + ": web log page's link");
    }
    if (name !== "client") await closePage();
  }
});

test("icon links to the other pages: in the header, named, large enough, free (setup page, web log page)", async () => {
  // [scenario, options, a running bridge: only that one has the web app]
  const cases = [["home", {}, true], ["box", BOX, true], ["first", {}, true], ["client", {}, false], ["box", Object.assign({ bridge_off: true }, BOX), false]];
  for (const width of [320, 390, 1100]) {
    for (const [sc, opts, app] of cases) {
      const page = await open(sc, { viewport: { width, height: 800 }, opts });
      await page.selectOption("#ui-lang", "0");
      for (const log of [false, true]) {
        if (log) { await page.goto(BASE + "/?log=1"); await page.waitForFunction(() => document.getElementById("who").textContent !== ""); }
        const at = `${sc}${opts.bridge_off ? " (disabled)" : ""}, ${width} px, ${log ? "web log page" : "setup page"}: `;
        const other = log ? ["/setup", "Settings (setup page)"] : ["/?log=1", tx("log_link", "en")];
        const want = (app ? [["/app", "Web app"]] : []).concat([other]);
        eq(await page.locator("nav").count(), 1, at + "one group of links");
        const got = await page.evaluate(() => {
          const nav = document.querySelector("header nav");
          const links = [...nav.querySelectorAll("a")].filter((a) => a.getBoundingClientRect().width);
          const n = nav.getBoundingClientRect(), h = document.querySelector("header").getBoundingClientRect();
          const panel = document.createElement("i"); panel.style.color = "var(--panel)"; document.body.append(panel);
          const PANEL = getComputedStyle(panel).color; panel.remove();
          return { bg: getComputedStyle(nav).backgroundColor, w: n.width, h: n.height,
            fromRight: Math.round(h.right - n.right), cards: document.querySelectorAll("section a[href='/app'], section a[href='/setup'], section a[href='/?log=1']").length,
            links: links.map((a) => {
              const r = a.getBoundingClientRect(), hit = [[0.5, 0.5], [0.2, 0.5], [0.8, 0.5], [0.5, 0.1], [0.5, 0.9]]
                .every(([x, y]) => a.contains(document.elementFromPoint(r.left + r.width * x, r.top + r.height * y)));
              const s = a.querySelector("svg").getBoundingClientRect(), cs = getComputedStyle(a), rad = cs.borderTopLeftRadius;
              const px = a.getAttribute("href") === "/app" ? 24 : 28;   // the project's icon has thicker lines
              return { href: a.getAttribute("href"), name: a.getAttribute("aria-label"), title: a.title, text: a.textContent.trim(), svgs: a.querySelectorAll("svg").length,
                w: r.width, h: r.height, x: r.left, hit, px, iw: s.width, ih: s.height,
                round: cs.borderRadius === rad && parseFloat(rad) >= (rad.endsWith("%") ? 50 : r.width / 2), panel: cs.backgroundColor === PANEL,
                mid: Math.abs(s.left + s.width / 2 - r.left - r.width / 2) < 1 && Math.abs(s.top + s.height / 2 - r.top - r.height / 2) < 1 };
            }) };
        });
        eq(JSON.stringify(got.links.map((l) => [l.href, l.name])), JSON.stringify(want), at + "links and names in their order");
        got.links.forEach((l, i) => {
          eq(l.title, l.name, at + "title"); eq(l.text, "", at + "no text"); eq(l.svgs, 1, at + "one drawing");
          eq(`${l.w} x ${l.h}`, "44 x 44", `${at}${l.name}: size`);
          ok(l.round, `${at}${l.name}: a circle`); ok(l.panel, `${at}${l.name}: its own background`);
          ok(l.hit, `${at}${l.name}: something lies over it`); eq(`${l.iw} x ${l.ih}`, `${l.px} x ${l.px}`, `${at}${l.name}: icon size`); ok(l.mid, `${at}${l.name}: icon in the middle`);
          if (i) eq(l.x - got.links[i - 1].x, 44 + 8, at + "left to right, 8 px apart");
        });
        eq(got.bg, "rgba(0, 0, 0, 0)", at + "no shared background"); eq(got.w, 52 * want.length - 8, at + "as wide as its buttons"); eq(got.h, 44, at + "height of the group");
        eq(got.fromRight, 8, at + "at the right of the header"); eq(got.cards, 0, at + "no such link in a card");
        const bad = await headerProblems(page);
        ok(bad.length === 0, at + bad.join("; "));
      }
      // The gear leads back
      await page.click("header a[href='/setup']"); await ready(page);
      await closePage();
    }
  }
});

test("on the setup Wi-Fi: / is the setup page, /?log=1 the web log", async () => {
  await setScenario("first");
  let r = await fetch(BASE + "/", { redirect: "manual" });
  eq(r.status, 302, "/ redirected"); eq(r.headers.get("location"), "/setup", "to /setup");
  r = await fetch(BASE + "/?log=1", { redirect: "manual" });
  eq(r.status, 200, "/?log=1 served");
  const page = await open("first");
  await page.click("#log-link");
  await page.waitForSelector("#logs");
});

// The web log page (src/ota/ota.cpp), served by the stand-in as the firmware has it
const waitText = (page, sel, text, ms) => page.waitForFunction(([s, t]) => document.querySelector(s).textContent === t, [sel, text], { timeout: ms || 5000 })
  .catch(async () => { throw new Fail(`${sel}: got ${JSON.stringify(await page.textContent(sel))}, expected ${JSON.stringify(text)}`); });

test("web log page: log, device line, look of the setup page", async () => {
  const page = await open("home", { viewport: { width: 1280, height: 900 }, opts: { dev_name: "Living room" } });
  const setup = await page.evaluate(() => ({ bg: getComputedStyle(document.body).backgroundColor, font: getComputedStyle(document.body).fontFamily,
    card: getComputedStyle(document.getElementById("sec-device")).backgroundColor, radius: getComputedStyle(document.getElementById("sec-device")).borderRadius,
    btn: getComputedStyle(document.getElementById("restart")).backgroundColor, btnRadius: getComputedStyle(document.getElementById("restart")).borderRadius }));
  await page.goto(BASE + "/");
  await page.waitForFunction(() => document.getElementById("logs").textContent.includes("MQTT rx"));
  await waitText(page, "#who", "Bridge \u00b7 Living room \u00b7 comfosense-bridge.local");
  eq(await page.title(), "Living room - ComfoSense Touch web log", "tab title");
  eq(await page.textContent("h1"), "ComfoSense Touch web log", "title");
  const log = await page.evaluate(() => {
    const cs = (el) => getComputedStyle(el), l = document.getElementById("logs"), card = l.closest("section"), r = l.getBoundingClientRect();
    return { bg: cs(document.body).backgroundColor, font: cs(document.body).fontFamily, card: cs(card).backgroundColor, radius: cs(card).borderRadius,
      btn: cs(document.getElementById("refresh")).backgroundColor, btnRadius: cs(document.getElementById("refresh")).borderRadius,
      logBg: cs(l).backgroundColor, logColor: cs(l).color, w: r.width, h: r.height, page: document.documentElement.clientWidth,
      wide: document.documentElement.scrollWidth, atEnd: l.scrollTop + l.clientHeight >= l.scrollHeight - 1,
      markup: l.children.length, credit: document.querySelector(".credit").textContent };
  });
  for (const k of ["bg", "font", "card", "radius", "btn", "btnRadius"]) eq(log[k], setup[k], "same " + k + " as the setup page");
  eq(log.logBg, "rgb(0, 0, 0)", "log on black"); eq(log.logColor, "rgb(0, 199, 255)", "log in cyan");
  eq(log.h, 400, "log 400 px high");
  ok(log.w >= log.page - 60, "log across the page (" + log.w + " of " + log.page + " px)");
  eq(log.wide, log.page, "no sideways scroll");
  ok(log.atEnd, "log scrolled to its end"); eq(log.markup, 0, "log shown as text");
  ok(log.credit.includes("Vincent Verdet") && log.credit.includes("comfosense-touch.verdet.me"), "credit line");
  eq(await page.getAttribute(".credit a", "href"), "https://comfosense-touch.verdet.me", "credit link");
  // Narrow window: still usable, nothing cut
  await page.setViewportSize({ width: 390, height: 844 });
  eq(await page.evaluate(() => document.documentElement.scrollWidth), 390, "no sideways scroll at 390 px");
  // The buttons
  await page.click("#clear");
  eq(await page.textContent("#logs"), "", "Clear Display");
  await page.click("#refresh");
  await page.waitForFunction(() => document.getElementById("logs").textContent.includes("MQTT rx"));
  const before = (await deviceLog()).requests.filter((r) => r.path === "/logs").length;
  await page.click("#autoBtn");
  eq(await page.textContent("#autoBtn"), "Auto-Refresh: ON", "auto refresh on"); eq(await page.getAttribute("#autoBtn", "aria-pressed"), "true", "pressed");
  await page.waitForTimeout(2300);
  ok((await deviceLog()).requests.filter((r) => r.path === "/logs").length >= before + 2, "log asked for every second");
  await page.click("#autoBtn");
  eq(await page.textContent("#autoBtn"), "Auto-Refresh: OFF", "auto refresh off");
  await page.click("a[href='/setup']");
  await ready(page);
});

test("web log page: restart question, upload answers", async () => {
  const page = await open("home", { viewport: { width: 1280, height: 900 } });
  await page.goto(BASE + "/");
  await page.waitForSelector("#logs");
  ok(!(await visible(page, "#dlg")), "no dialog at the start");
  await page.focus("#restart");
  await page.keyboard.press("Enter");
  ok(await visible(page, "#dlg"), "dialog open");
  eq(await page.textContent("#dlg-t"), "Are you sure you want to restart the device?", "question");
  eq(await page.evaluate(() => document.activeElement.id), "dlg-no", "focus on Cancel");
  for (let i = 0; i < 5; i++) {
    await page.keyboard.press(i % 2 ? "Shift+Tab" : "Tab");
    ok(await page.evaluate(() => document.getElementById("dlg").contains(document.activeElement)), "focus stays in the dialog");
  }
  await page.keyboard.press("Escape");
  ok(!(await visible(page, "#dlg")), "Escape closes");
  eq(await page.evaluate(() => document.activeElement.id), "restart", "focus back on Restart Device");
  await page.click("#restart");
  await page.click("#dlg-no");
  eq((await deviceLog()).requests.filter((r) => r.path === "/restart").length, 0, "Cancel sends nothing");
  // Upload: a file that is not an update file, then a good one
  await page.setInputFiles("input[type=file]", { name: "comfosense-touch-factory.bin", mimeType: "application/octet-stream", buffer: appImage("9.9.9", 200000, false) });
  await page.click("#upload_form button");
  await waitText(page, "#prg", "This is not an update file. Use the file ending in -update.bin.");
  eq((await deviceLog()).restarts, 0, "no restart after a refused file");
  await page.setInputFiles("input[type=file]", { name: UPDATE, mimeType: "application/octet-stream", buffer: appImage("9.9.9") });
  await page.click("#upload_form button");
  await waitText(page, "#prg", "progress: 100% - OK, restarting");
  const up = (await deviceLog()).requests.filter((r) => r.path === "/update");
  eq(up.length, 2, "two uploads"); ok(up.every((r) => r.headers["x-requested-with"] === "ComfoSense"), "uploads carry the header");
  await page.waitForFunction(async () => { try { return (await (await fetch("/api/state", { cache: "no-store" })).json()).fw === "9.9.9"; } catch (e) { return false; } }, null, { timeout: 10000, polling: 500 });
  // Restart
  await page.click("#restart");
  await page.click("#dlg-yes");
  await waitText(page, "#st", "Device is restarting... Page will reload in 10 seconds.");
  eq((await deviceLog()).requests.filter((r) => r.path === "/restart" && r.headers["x-requested-with"] === "ComfoSense").length, 1, "restart sent");
  // Until the stand-in restarted: its restart timer must not run into the next test
  for (const t0 = Date.now(); (await deviceLog()).restarts < 2;) {
    ok(Date.now() - t0 < 6000, "the device restarted");
    await new Promise((r) => setTimeout(r, 200));
  }
});

test("mock contract: POST without the header is refused, JSON is no-store", async () => {
  await setScenario("home");
  let r = await fetch(BASE + "/api/restart", { method: "POST" });
  eq(r.status, 403, "POST without X-Requested-With");
  r = await fetch(BASE + "/api/state");
  eq(r.headers.get("cache-control"), "no-store", "Cache-Control");
  ok(/^application\/json/.test(r.headers.get("content-type")), "JSON type");
  const st = await r.json();
  ok(!("wifi_pass" in st.c) && !("mqtt_pass" in st.c), "no password in the state");
  r = await fetch(BASE + "/setup");
  eq(r.headers.get("content-encoding"), "gzip", "page gzipped");
});


// ---- Firmware card --------------------------------------------------------

const fwText = (page) => page.textContent("#fw-st");
const waitFw = (page, text, ms) => page.waitForFunction((t) => document.getElementById("fw-st").textContent === t, text, { timeout: ms || 15000 })
  .catch(async () => { throw new Fail(`card: "${text}" not shown, it is "${await fwText(page)}"`); });
// Every text the status line showed, in order
const watchFw = (page) => page.evaluate(() => { window.__fw = []; new MutationObserver(() => window.__fw.push(document.getElementById("fw-st").textContent))
  .observe(document.getElementById("fw-st"), { childList: true, characterData: true, subtree: true }); });
const updates = async () => (await deviceLog()).requests.filter((r) => r.path === "/update");
const leaveBlocked = (page) => page.evaluate(() => { const e = new Event("beforeunload", { cancelable: true }); dispatchEvent(e); return e.defaultPrevented; });
async function pressUpdate(page, v) {
  await page.click("#fw-go");
  eq(await page.textContent("#dlg-t"), tx("fw_ask", "en", { v }), "dialog title");
  eq(await page.textContent("#dlg-b"), tx("fw_ask_b", "en"), "dialog text");
  eq(await page.textContent("#dlg-yes"), tx("fw_update", "en"), "dialog button");
  await page.click("#dlg-yes");
}

test("firmware: newer version, one press to Updated", async () => {
  // (the device's language is German in "home": English chosen in the header)
  const p = await open("home", { site: fwJson("2.1.0") });
  await p.selectOption("#ui-lang", "0");
  await waitFw(p, tx("fw_new", "en", { v: "2.1.0" }));
  eq(await p.textContent("#fw-inst"), tx("fw_installed", "en", { v: "2.0.0" }), "installed version");
  ok(await visible(p, "#fw-go"), "Update button");
  ok(await visible(p, "#fw-note"), "notice at the top");
  eq(await p.textContent("#fw-note a"), tx("fw_new", "en", { v: "2.1.0" }), "notice text");
  eq(await p.getAttribute("#fw-note a", "href"), "#sec-fw", "notice links to the card");
  eq(await p.getAttribute("#fw-st", "role"), "status", "status line role");
  eq(await p.getAttribute("#fw-st", "aria-live"), "polite", "status line aria-live");
  eq(current.site.join(","), "firmware.json", "one request to the site");
  await watchFw(p);
  // Cancel first: nothing happens
  await p.click("#fw-go"); await p.click("#dlg-no");
  eq((await updates()).length, 0, "Cancel sends nothing");
  eq(current.site.length, 1, "Cancel downloads nothing");
  await pressUpdate(p, "2.1.0");
  await waitFw(p, tx("fw_done", "en", { v: "2.1.0" }), 30000);
  const seen = await p.evaluate(() => window.__fw);
  ok(seen.some((x) => x.startsWith(tx("fw_down", "en", { n: "" }).replace(/ %$/, ""))), "download progress shown: " + seen.join(" | "));
  ok(seen.includes(tx("fw_sending", "en", { n: 100 })), "sending progress shown");
  ok(seen.includes(tx("fw_restart", "en")), "restart shown");
  eq(await p.textContent("#fw-inst"), tx("fw_installed", "en", { v: "2.1.0" }), "installed version after the update");
  ok((await p.textContent("#sub")).startsWith("Firmware 2.1.0 "), "sub title shows the new version");
  ok(!(await visible(p, "#fw-go")) && !(await visible(p, "#fw-note")), "button and notice gone");
  eq(current.site.join(","), "firmware.json," + UPDATE, "the update file downloaded once");
  const u = await updates();
  eq(u.length, 1, "one upload");
  eq(u[0].headers["x-requested-with"], "ComfoSense", "upload header");
  ok(/^multipart\/form-data/.test(u[0].headers["content-type"]), "multipart upload");
  ok(u[0].size > 200000 && u[0].size < 201000, "the whole file sent (" + u[0].size + " bytes)");
  const log = await deviceLog();
  eq(log.updates.join(","), UPDATE, "file name of the upload"); eq(log.fw, "2.1.0", "device runs the new version");
  ok(!(await leaveBlocked(p)), "no leave warning once done");
  eq(await p.isDisabled("#save"), false, "Save usable again");
});

test("firmware: a field typed but not saved stays after the update", async () => {
  const page = await open("home", { site: fwJson("2.1.0") });
  await page.selectOption("#ui-lang", "0");
  await waitFw(page, tx("fw_new", "en", { v: "2.1.0" }));
  await page.fill("#mqtt_host", "broker.typed");
  await pressUpdate(page, "2.1.0");
  await waitFw(page, tx("fw_done", "en", { v: "2.1.0" }), 30000);
  eq(await page.inputValue("#mqtt_host"), "broker.typed", "typed MQTT server kept");
  ok((await page.textContent("#sub")).startsWith("Firmware 2.1.0 "), "sub title shows the new version");
  eq((await saves()).length, 0, "nothing saved");
});

test("firmware: same and older version on the site", async () => {
  for (const [dev, site] of [["2.1.0", "2.1.0"], ["2.1.0", "2.0.9"], ["2.10.0", "2.9.0"], ["10.0.0", "9.99.99"]]) {
    const page = await open("home", { opts: { fw: dev }, site: fwJson(site) });
    await waitFw(page, tx("fw_current", "de"));
    ok(!(await visible(page, "#fw-go")) && !(await visible(page, "#fw-note")), `${dev} / ${site}: no button, no notice`);
    await closePage();
  }
  // Compared as three numbers, not as text
  const page = await open("home", { opts: { fw: "2.9.0" }, site: fwJson("2.10.0") });
  await waitFw(page, tx("fw_new", "de", { v: "2.10.0" }));
});

test("firmware: site unreachable", async () => {
  const page = await open("home", { siteDown: true });
  await waitFw(page, tx("fw_offline", "de"));
  eq(await page.getAttribute("#fw-st", "class"), "bad", "error colour");
  ok(!(await visible(page, "#fw-go")), "no Update button");
  ok(await visible(page, "#fw-file") && await visible(page, "#fw-send"), "file way shown");
});

test("firmware: firmware.json checked strictly", async () => {
  const good = fwJson("2.1.0");
  const bad = [
    ["not JSON", "<html>"], ["empty object", {}], ["version 2.1", Object.assign({}, good, { version: "2.1" })],
    ["version as a number", Object.assign({}, good, { version: 210 })], ["version v2.1.0", Object.assign({}, good, { version: "v2.1.0" })],
    ["version in an array", Object.assign({}, good, { version: ["2.1.0"] })],
    ["other chip", Object.assign({}, good, { chip: "ESP32" })], ["no update", Object.assign({}, good, { update: undefined })],
    ["path in the file name", Object.assign({}, good, { update: { file: "../x.bin", size: 200000 } })],
    ["address as the file name", Object.assign({}, good, { update: { file: "https://evil.example/x.bin", size: 200000 } })],
    ["not .bin", Object.assign({}, good, { update: { file: "x.exe", size: 200000 } })],
    ["size too small", Object.assign({}, good, { update: { file: UPDATE, size: 99999 } })],
    ["size too large", Object.assign({}, good, { update: { file: UPDATE, size: 8000001 } })],
    ["size as text", Object.assign({}, good, { update: { file: UPDATE, size: "200000" } })],
    ["size not whole", Object.assign({}, good, { update: { file: UPDATE, size: 200000.5 } })],
  ];
  for (const [name, json] of bad) {
    const page = await open("home", { site: json });
    await waitFw(page, tx("fw_offline", "de"));
    ok(!(await visible(page, "#fw-go")), name + ": no Update button");
    eq(current.site.join(","), "firmware.json", name + ": nothing else asked");
    await closePage();
  }
  // The limits themselves are fine
  for (const size of [100000, 8000000]) {
    const page = await open("home", { site: fwJson("2.1.0", size) });
    await waitFw(page, tx("fw_new", "de", { v: "2.1.0" }));
    await closePage();
  }
});

test("firmware: file of another size than firmware.json says", async () => {
  for (const size of [199999, 200001]) {
    const page = await open("home", { site: fwJson("2.1.0"), file: appImage("2.1.0", size) });
    await page.selectOption("#ui-lang", "0");
    await pressUpdate(page, "2.1.0");
    await waitFw(page, tx("fw_fail", "en"));
    eq(await page.getAttribute("#fw-st", "class"), "bad", "error colour");
    eq((await updates()).length, 0, size + ": nothing sent to the device");
    ok(!(await page.isDisabled("#fw-go")), "Update usable again");
    ok(!(await leaveBlocked(page)), "no leave warning after the failure");
    await closePage();
  }
});

test("firmware: download stalls, a second press starts nothing", async () => {
  const page = await open("home", { site: fwJson("2.1.0"), hold: true });
  await page.selectOption("#ui-lang", "0");
  await pressUpdate(page, "2.1.0");
  await waitFw(page, tx("fw_down", "en", { n: 0 }), 3000);
  ok(await page.isDisabled("#fw-go") && await page.isDisabled("#fw-file"), "Update and file picker disabled");
  ok(await page.isDisabled("#save"), "Save disabled");
  ok(await leaveBlocked(page), "leave warning while downloading");
  await page.evaluate(() => { document.getElementById("fw-go").click(); document.getElementById("fw-send").click(); });
  ok(!(await visible(page, "#dlg")), "no second dialog");
  await page.waitForTimeout(1000);
  eq(current.site.filter((x) => x === UPDATE).length, 1, "one download only");
  await waitFw(page, tx("fw_fail", "en"), 40000);
  eq((await updates()).length, 0, "nothing sent");
  ok(!(await leaveBlocked(page)), "warning gone");
  ok(!(await page.isDisabled("#fw-go")), "Update usable again");
});

test("firmware: the device refuses the file, or fails", async () => {
  // Not an application image (a factory image starts with the bootloader)
  let page = await open("home", { site: fwJson("2.1.0"), file: appImage("2.1.0", 200000, false) });
  await page.selectOption("#ui-lang", "0");
  await pressUpdate(page, "2.1.0");
  await waitFw(page, tx("fw_not_app", "en"));
  eq((await updates()).length, 1, "sent once"); eq((await deviceLog()).restarts, 0, "no restart");
  await closePage();
  page = await open("home", { site: fwJson("2.1.0"), opts: { update: "fail" } });
  await page.selectOption("#ui-lang", "0");
  await pressUpdate(page, "2.1.0");
  await waitFw(page, tx("fw_fail", "en"));
  eq(await page.getAttribute("#fw-st", "class"), "bad", "error colour");
  eq((await deviceLog()).fw, "2.0.0", "device unchanged");
  await closePage();
  // Refused by the device (403: an upload not from its own page)
  page = await open("home", { site: fwJson("2.1.0") });
  await page.selectOption("#ui-lang", "0");
  await page.route("**/update", (r) => r.fulfill({ status: 403, body: "Forbidden" }));
  await pressUpdate(page, "2.1.0");
  await waitFw(page, tx("fw_fail", "en"));
});

test("firmware: the device comes back with the old version", async () => {
  const page = await open("home", { site: fwJson("2.1.0"), opts: { update: "old" } });
  await page.selectOption("#ui-lang", "0");
  await pressUpdate(page, "2.1.0");
  await waitFw(page, tx("fw_restart", "en"));
  await waitFw(page, tx("fw_fail", "en"), 30000);
  eq(await page.textContent("#fw-inst"), tx("fw_installed", "en", { v: "2.0.0" }), "installed version unchanged");
  ok(await visible(page, "#fw-go"), "Update offered again");
});

test("firmware: the device never comes back", async () => {
  const page = await open("home", { site: fwJson("2.1.0"), opts: { update: "gone" } });
  await page.selectOption("#ui-lang", "0");
  await pressUpdate(page, "2.1.0");
  await waitFw(page, tx("fw_restart", "en"));
  await page.waitForTimeout(80000);
  eq(await fwText(page), tx("fw_restart", "en"), "still waiting after 80 s");
  await waitFw(page, tx("fw_late", "en"), 20000);
  const polls = (await deviceLog()).requests.filter((r) => r.path === "/api/state").length;
  ok(polls >= 2, "the state was asked for");
});

test("firmware: a file of your own", async () => {
  const page = await open("home");
  await page.selectOption("#ui-lang", "0");
  await waitFw(page, tx("fw_current", "en"));
  ok(await page.isDisabled("#fw-send"), "button disabled without a file");
  await page.setInputFiles("#fw-file", { name: "comfosense-touch-2.3.4-update.bin", mimeType: "application/octet-stream", buffer: appImage("2.3.4") });
  ok(!(await page.isDisabled("#fw-send")), "button usable with a file");
  await page.click("#fw-send");
  await waitFw(page, tx("fw_done", "en", { v: "2.3.4" }), 30000);
  eq((await deviceLog()).updates.join(","), "comfosense-touch-2.3.4-update.bin", "file name sent");
  ok((await page.textContent("#sub")).startsWith("Firmware 2.3.4 "), "sub title");
  // A factory image: refused, the existing sentence
  await page.setInputFiles("#fw-file", { name: "comfosense-touch-2.3.4-factory.bin", mimeType: "application/octet-stream", buffer: appImage("2.3.4", 200000, false) });
  await page.click("#fw-send");
  await waitFw(page, tx("fw_not_app", "en"));
  eq(current.site.join(","), "firmware.json", "the site was never asked for a file");
});

test("firmware: on the setup Wi-Fi no request to the site", async () => {
  const page = await open("first");
  await waitFw(page, tx("fw_ap", "en"));
  eq(await page.textContent("#fw-inst"), tx("fw_installed", "en", { v: "2.0.0" }), "installed version");
  ok(await visible(page, "#fw-file"), "file picker shown");
  await page.waitForTimeout(1000);
  eq(current.site.length, 0, "no request to the site");
  await closePage();
  // Setup Wi-Fi open, but this page opened on the home network (the device's address)
  const p2 = await open("home", { opts: { state: { ap: true, ip: "127.0.0.1" } } });
  await waitFw(p2, tx("fw_current", "de"));
  eq(current.site.join(","), "firmware.json", "asked on the home network");
});

test("firmware: six languages, every text, no overflow at 390 and 1280 px", async () => {
  const keys = ["fw_checking", "fw_new", "fw_current", "fw_offline", "fw_ap", "fw_down", "fw_sending", "fw_restart", "fw_done", "fw_late", "fw_not_app", "fw_fail"];
  for (const width of [390, 1280]) {
    for (const lang of LANGS) {
      const page = await open("home", { viewport: { width, height: 900 }, site: fwJson("2.1.0") });
      await page.selectOption("#ui-lang", String(LANGS.indexOf(lang)));
      await waitFw(page, tx("fw_new", lang, { v: "2.1.0" }));
      const check = () => page.evaluate(() => {
        const out = [];
        if (document.documentElement.scrollWidth > window.innerWidth) out.push("wider than the window");
        for (const e of document.querySelectorAll("#sec-fw *, #fw-note *, #dlg *, .credit")) {
          const r = e.getBoundingClientRect();
          if (r.width && !e.closest("[hidden]") && (r.right > window.innerWidth + 0.5 || e.scrollWidth > e.clientWidth + 1 && getComputedStyle(e).overflow !== "visible")) out.push("sticks out: " + (e.id || e.tagName));
        }
        return out;
      });
      for (const k of keys) {
        const want = tx(k, lang, { v: "2.1.0", n: 100 });
        await page.evaluate(([k]) => fwSay(k, { v: "2.1.0", n: 100 }, false), [k]);
        eq(await fwText(page), want, `${lang} ${k}`);
        ok(!T[k].includes(k) && want.trim(), `${lang} ${k} has a text`);
        const bad = await check();
        ok(bad.length === 0, `${lang} / ${width} px / ${k}: ${bad.join("; ")}`);
      }
      eq(await page.textContent("#fw-inst"), tx("fw_installed", lang, { v: "2.0.0" }), lang + " installed");
      for (const [sel, k] of [["#fw-go", "fw_update"], ["label[for=fw-file]", "fw_file"], ["#fw-send", "fw_send"], ["#sec-fw h2", "sec_fw"], ["#fw-note a", "fw_new"]])
        eq(await page.textContent(sel), tx(k, lang, { v: "2.1.0" }), `${lang} ${k}`);
      await page.click("#fw-go");
      eq(await page.textContent("#dlg-t"), tx("fw_ask", lang, { v: "2.1.0" }), lang + " dialog title");
      eq(await page.textContent("#dlg-b"), tx("fw_ask_b", lang), lang + " dialog text");
      const bad = await check();
      ok(bad.length === 0, `${lang} / ${width} px / dialog: ${bad.join("; ")}`);
      await page.click("#dlg-no");
      await closePage();
    }
  }
});

test("firmware: the web log page's link /setup#sec-fw shows the card", async () => {
  const page = await open("home", { noWait: true });
  await page.goto(BASE + "/setup#sec-fw");
  await ready(page);
  ok(await page.evaluate(() => { const r = document.getElementById("sec-fw").getBoundingClientRect(); return r.top >= 0 && r.top < innerHeight; }), "card in view");
});

test("credit line at the bottom of the page", async () => {
  const page = await open("home");
  eq((await page.textContent(".credit")).replace(/\s+/g, " ").trim(), "ComfoSense Touch · Vincent Verdet · comfosense-touch.verdet.me", "text");
  eq(await page.getAttribute(".credit a", "href"), "https://comfosense-touch.verdet.me", "link");
  eq(await page.getAttribute(".credit a", "target"), "_blank", "new tab");
  eq(await page.getAttribute(".credit a", "rel"), "noopener", "rel");
  ok(await page.evaluate(() => { window.scrollTo(0, 1e6); return document.querySelector(".credit").getBoundingClientRect().bottom <= document.getElementById("foot").getBoundingClientRect().top + 0.5; }),
     "not under the Save bar at the end of the page");
});

test("mock contract: /update follows the device's rules", async () => {
  await setScenario("home");
  const post = (headers, body) => new Promise((res, rej) => {
    const r = http.request({ host: "127.0.0.1", port: mock.port, path: "/update", method: "POST", headers }, (a) => {
      let t = ""; a.on("data", (d) => (t += d)); a.on("end", () => res({ status: a.statusCode, text: t }));
    });
    r.on("error", rej); r.end(body);
  });
  const form = (buf) => {
    const b = "----x7";
    return { type: "multipart/form-data; boundary=" + b, body: Buffer.concat([Buffer.from(`--${b}\r\nContent-Disposition: form-data; name="update"; filename="u.bin"\r\nContent-Type: application/octet-stream\r\n\r\n`), buf, Buffer.from(`\r\n--${b}--\r\n`)]) };
  };
  let f = form(appImage("2.1.0", 1000));
  let r = await post({ "Content-Type": f.type, Host: "evil.example", "X-Requested-With": "ComfoSense" }, f.body);
  eq(r.status, 403, "foreign Host");
  r = await post({ "Content-Type": f.type, Host: `127.0.0.1:${mock.port}` }, f.body);
  eq(r.status, 403, "no X-Requested-With");
  f = form(appImage("2.1.0", 1000, false));
  r = await post({ "Content-Type": f.type, Host: "comfoesp32.local", "X-Requested-With": "ComfoSense" }, f.body);
  eq(r.text, "FAIL: not an update file", "factory-like file");
  f = form(appImage("2.1.0", 1000));
  r = await post({ "Content-Type": f.type, Host: "192.168.1.42:80", "X-Requested-With": "ComfoSense" }, f.body);
  eq(r.text, "OK", "application image");
});

// ---- Devices card, device name, tab title ----

const OTHERS = [
  { id: "c0de", name: "Living room", role: "client", rev: "Rev 4", fw: "2.1.0", ip: "192.168.1.41", host: "comfosense-c0de.local" },
  { id: "beef", name: "", role: "client", rev: "Rev 3", fw: "2.0.0", ip: "192.168.1.43", host: "comfosense-beef.local" },
];
const rows = (page) => page.$$eval("#devs li", (lis) => lis.map((li) => ({
  b: li.querySelector("b").textContent, small: [...li.querySelectorAll("small")].map((x) => x.textContent),
  chip: li.querySelector(".chip") ? li.querySelector(".chip").textContent : null,
  href: li.querySelector("a") ? li.querySelector("a").getAttribute("href") : null,
  target: li.querySelector("a") ? li.querySelector("a").getAttribute("target") : null,
  link: li.querySelector("a") ? li.querySelector("a").textContent : null,
  newClass: [...li.querySelectorAll("small.new")].length,
  html: li.innerHTML })));
const waitDevs = (page) => page.waitForFunction(() => !document.getElementById("sec-devs").hidden && document.querySelectorAll("#devs li").length > 0, null, { timeout: 10000 })
  .catch(() => { throw new Fail("Devices card not shown"); });

test("devices: card hidden with no other device, or without MQTT", async () => {
  let page = await open("home");
  await page.waitForTimeout(800);
  ok(!(await visible(page, "#sec-devs")), "hidden: nobody else");
  ok((await deviceLog()).requests.some((r) => r.path === "/api/devices"), "asked at page load");
  await closePage();
  page = await open("home", { opts: { others: OTHERS, state: { mqtt_ok: false } } });
  await page.waitForTimeout(800);
  ok(!(await visible(page, "#sec-devs")), "hidden: MQTT not connected (the device lists nobody)");
  await closePage();
  page = await open("first", { opts: { others: OTHERS } });
  await page.waitForTimeout(800);
  ok(!(await visible(page, "#sec-devs")), "hidden on the setup Wi-Fi before MQTT");
});

test("devices: two others, this device first, links, update hint", async () => {
  const page = await open("home", { opts: { others: OTHERS }, site: fwJson("2.1.0") });
  await page.selectOption("#ui-lang", "0");
  await waitDevs(page);
  await waitFw(page, tx("fw_new", "en", { v: "2.1.0" }));
  ok(await page.evaluate(() => document.getElementById("sec-devs").nextElementSibling.id === "sec-fw"), "directly above the Firmware card");
  eq(await page.textContent("#sec-devs h2"), tx("sec_devs", "en"), "title");
  const r = await rows(page);
  eq(r.length, 3, "three rows");
  eq(r[0].b, tx("mode_bridge", "en"), "this device first, no name: its role");
  eq(r[0].chip, tx("dev_this", "en"), "marked This device");
  eq(r[0].href, null, "no link to itself");
  eq(r[0].small[0], `${tx("board_touch", "en")} Rev 4 · Firmware 2.0.0`, "board and version");
  eq(r[1].b, "Living room", "name of the other");
  eq(r[1].small[0], `${tx("mode_client", "en")} · ${tx("board_touch", "en")} Rev 4 · Firmware 2.1.0`, "role, board, version");
  eq(r[1].small[1], "comfosense-c0de.local", "host as small text");
  eq(r[1].href, "http://192.168.1.41/setup", "link to its setup page");
  eq(r[1].target, null, "same tab");
  eq(r[1].link, tx("dev_open", "en"), "link text");
  eq(r[1].newClass, 0, "up to date: no hint");
  eq(r[2].b, tx("mode_client", "en"), "no name: the role word");
  eq(r[2].small[0], `${tx("board_touch", "en")} Rev 3 · Firmware 2.0.0`, "older device");
  eq(r[2].newClass, 1, "older device: hint");
  ok(r[2].small.includes(tx("fw_new", "en", { v: "2.1.0" })), "hint text");
  eq(r[0].newClass, 1, "this device is older too: hint");
  // No update button for another device
  eq(await page.$$eval("#devs button", (b) => b.length), 0, "no button on the rows");
  // German: every text of the card
  await page.selectOption("#ui-lang", "1");
  const d = await rows(page);
  eq(d[0].chip, tx("dev_this", "de"), "German chip");
  eq(d[1].link, tx("dev_open", "de"), "German link");
  ok(d[2].small.includes(tx("fw_new", "de", { v: "2.1.0" })), "German hint");
});

test("devices: values of other devices are text, a bad address gets no link", async () => {
  const evil = [
    { id: "dead", name: "<img src=x onerror=alert(1)>", role: "client", rev: "<b>x</b>", fw: "2.1.0", ip: "javascript:alert(1)", host: "<script>alert(2)</script>" },
    { id: "cafe", name: "Kitchen", role: "client", rev: "Rev 4", fw: "2.1.0", ip: "1.2.3.4/x", host: "comfosense-cafe.local" },
    { id: "f00d", name: 5, role: [], fw: {}, ip: null },
    "not an object",
  ];
  const page = await open("home", { opts: { others: evil }, before: (p) => p.addInitScript(() => { window.alert = () => { window.__alerted = true; }; }) });
  await page.selectOption("#ui-lang", "0");
  await waitDevs(page);
  const r = await rows(page);
  eq(r.length, 4, "this device and the three objects");
  eq(r[1].b, "<img src=x onerror=alert(1)>", "hostile name shown as text");
  eq(await page.$$eval("#devs img, #devs script, #devs li b b", (x) => x.length), 0, "no element made from a value");
  ok(r[1].small.includes("<script>alert(2)</script>"), "host shown as text");
  eq(r[1].href, null, "no link for javascript:");
  eq(r[2].href, null, "no link for 1.2.3.4/x");
  eq(r[3].b, tx("mode_bridge", "en"), "wrong types: shown as empty values");
  eq(r[3].href, null, "no address: no link");
  ok(!(await page.evaluate(() => window.__alerted)), "nothing ran");
});

test("devices: asked again every 15 s while the page is shown", async () => {
  const page = await open("home");
  await page.waitForTimeout(500);
  ok(!(await visible(page, "#sec-devs")), "hidden at first");
  // Another device announces itself (the stand-in keeps its state otherwise)
  await setScenario("home", { others: OTHERS.slice(0, 1) });
  await page.waitForFunction(() => !document.getElementById("sec-devs").hidden, null, { timeout: 20000 })
    .catch(() => { throw new Fail("not shown within 20 s"); });
  eq((await rows(page)).length, 2, "this device and the new one");
});

test("tab title and line under the title: name, else the role, in the page's language", async () => {
  let page = await open("home");
  eq(await page.title(), `${tx("mode_bridge", "de")} · ComfoSense Touch`, "German, no name");
  await page.selectOption("#ui-lang", "0");
  eq(await page.title(), `${tx("mode_bridge", "en")} · ComfoSense Touch`, "English, no name");
  ok((await page.textContent("#sub")).startsWith("Firmware 2.0.0 · "), "sub line without a name");
  await closePage();
  page = await open("home", { opts: { mode: "client" } });
  eq(await page.title(), `${tx("mode_client", "de")} · ComfoSense Touch`, "German, remote client");
  await page.selectOption("#ui-lang", "2");
  eq(await page.title(), `${tx("mode_client", "fr")} · ComfoSense Touch`, "French, remote client");
  await closePage();
  page = await open("home", { opts: { dev_name: "Living room" } });
  eq(await page.title(), "Living room · ComfoSense Touch", "name");
  ok((await page.textContent("#sub")).startsWith("Living room · Firmware 2.0.0 · "), "sub line starts with the name");
  await page.selectOption("#ui-lang", "0");
  eq(await page.title(), "Living room · ComfoSense Touch", "name in every language");
});

test("device name: saved, too long refused, kept after an update run", async () => {
  let page = await open("home", { site: fwJson("2.1.0") });
  await page.selectOption("#ui-lang", "0");
  eq(await page.textContent("label[for=name]"), tx("dev_name", "en"), "label");
  eq(await page.textContent("#name-hint"), tx("name_hint", "en"), "hint");
  ok(await page.evaluate(() => { const s = document.getElementById("sec-device"); return s.querySelector("h2 ~ :not([hidden])").getAttribute("for") === "name"; }), "first thing of the Device section");
  // Too long in bytes (13 accented letters = 26 bytes): marked, nothing sent
  await page.fill("#name", "é".repeat(13));
  await page.click("#save");
  await waitMsg(page, tx("msg_fix", "en"));
  ok(await visible(page, "#name-err"), "error shown");
  eq(await page.textContent("#name-err"), tx("err_name", "en"), "error text");
  eq(await page.getAttribute("#name", "aria-invalid"), "true", "marked");
  eq((await saves()).length, 0, "nothing sent");
  // A good one (spaces around removed)
  await page.fill("#name", "  Living room  ");
  await page.click("#save");
  await waitMsg(page, tx("msg_saved", "en"));
  ok(!(await visible(page, "#name-err")), "error gone");
  eq(new URLSearchParams((await saves())[0].body).get("name"), "Living room", "sent trimmed");
  eq((await deviceLog()).stored.name, "Living room", "stored");
  await page.waitForFunction(() => document.title === "Living room · ComfoSense Touch", null, { timeout: 5000 })
    .catch(() => { throw new Fail("title after the save: " + document.title); });
  eq(await page.inputValue("#name"), "Living room", "field after the save");
  // Typed, not saved, then an update: the field keeps what was typed
  await page.fill("#name", "Kitchen");
  await waitFw(page, tx("fw_new", "en", { v: "2.1.0" }));
  await pressUpdate(page, "2.1.0");
  await waitFw(page, tx("fw_done", "en", { v: "2.1.0" }), 30000);
  eq(await page.inputValue("#name"), "Kitchen", "typed name kept after the update");
  eq((await deviceLog()).stored.name, "Living room", "not saved by the update");
  await closePage();
  // The device refuses it: marked from the answer
  page = await open("home", { opts: { reject: ["name"] } });
  await page.fill("#name", "Hall");
  await page.click("#save");
  await waitMsg(page, tx("msg_fix", "de"));
  ok(await visible(page, "#name-err"), "refused by the device: marked");
});

test("devices and name: six languages, no overflow at 390 and 1280 px", async () => {
  const long = [{ id: "c0de", name: "Wohnzimmer Erdgeschoss 1", role: "client", rev: "Rev 4", fw: "2.0.0", ip: "192.168.100.241", host: "comfosense-c0de.local" },
                { id: "beef", name: "", role: "bridge", rev: "", fw: "2.0.0", ip: "192.168.100.242", host: "comfosense-bridge.local" }];
  for (const width of [390, 1280]) {
    for (const lang of LANGS) {
      const page = await open("home", { viewport: { width, height: 900 }, opts: { others: long, dev_name: "Salle de séjour étage 1" }, site: fwJson("2.1.0") });
      await page.selectOption("#ui-lang", String(LANGS.indexOf(lang)));
      await waitDevs(page);
      await waitFw(page, tx("fw_new", lang, { v: "2.1.0" }));
      await page.fill("#name", "é".repeat(20));   // 40 bytes
      await page.click("#save");
      await waitMsg(page, tx("msg_fix", lang));
      for (const [sel, k] of [["#sec-devs h2", "sec_devs"], ["label[for=name]", "dev_name"], ["#name-hint", "name_hint"], ["#name-err", "err_name"]])
        eq(await page.textContent(sel), tx(k, lang), `${lang} ${k}`);
      for (const k of ["sec_devs", "dev_this", "dev_open", "dev_name", "name_hint", "err_name"]) ok(T[k].length === 6 && T[k].every((x) => x.trim()), `${k}: six texts`);
      const r = await rows(page);
      eq(r[0].chip, tx("dev_this", lang), `${lang} chip`);
      eq(r[1].link, tx("dev_open", lang), `${lang} link`);
      const bad = await page.evaluate(() => {
        const out = [];
        if (document.documentElement.scrollWidth > window.innerWidth) out.push("wider than the window");
        for (const e of document.querySelectorAll("#sec-devs, #sec-devs *, #sec-device, #sec-device *, #sub")) {
          const r = e.getBoundingClientRect(), box = (e.closest("section") || document.body).getBoundingClientRect();
          if (r.width && !e.closest("[hidden]") && (r.right > box.right + 0.5 || e.scrollWidth > e.clientWidth + 1 && getComputedStyle(e).overflow !== "visible")) out.push("sticks out: " + (e.id || e.tagName + "." + e.className));
        }
        return out;
      });
      ok(bad.length === 0, `${lang} / ${width} px: ${bad.join("; ")}`);
      await closePage();
    }
  }
});

test("firmware: on the setup Wi-Fi, opened under the device's own mDNS name: the site is asked", async () => {
  const page = await open("home", { opts: { state: { ap: true, ip: "10.9.9.9" } } });
  await waitFw(page, tx("fw_ap", "de"));
  eq(current.site.length, 0, "under another name: no request");
  // The same page reached as comfosense-bridge.local (dev.host = the name in the address bar)
  await page.evaluate(() => { dev.host = location.hostname; look(); });
  await waitFw(page, tx("fw_current", "de"));
  eq(current.site.join(","), "firmware.json", "asked");
});

// ---------------------------------------------------------------------------

const filter = process.argv[2] || "";
let failed = 0, passed = 0;
for (const { name, fn } of tests) {
  if (filter && !name.includes(filter)) continue;
  const t0 = Date.now();
  try {
    await fn();
    if (current && current.problems.length) throw new Fail(current.problems.join("; "));
    passed++;
    console.log(`ok    ${name} (${((Date.now() - t0) / 1000).toFixed(1)} s)`);
  } catch (e) {
    failed++;
    console.log(`FAIL  ${name}: ${e instanceof Fail ? e.message : e.stack}`);
  }
  if (current) { await current.ctx.close().catch(() => {}); current = null; }
  await setDown(false);
}
await browser.close();
await mock.close();
console.log(`${passed} passed, ${failed} failed`);
process.exit(failed ? 1 : 0);
