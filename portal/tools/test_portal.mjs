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

// Opens the page in a fresh browser context. Every request must go to the device,
// no page error, and no answer of the device may hold a password.
let current = null;
async function open(scenario, o = {}) {
  await setScenario(scenario, Object.assign({ scan_ms: 300 }, o.opts));
  if (o.down) await setDown(o.down);
  const ctx = await browser.newContext({ viewport: o.viewport || { width: 390, height: 844 }, locale: o.locale || "en-GB",
                                         timezoneId: o.tz || "Europe/Zurich" });
  const page = await ctx.newPage();
  const problems = [], bodies = [];
  page.on("request", (r) => { const u = new URL(r.url()); if (u.host !== `127.0.0.1:${mock.port}` && u.protocol !== "data:") problems.push("request to " + r.url()); });
  page.on("pageerror", (e) => problems.push("page error: " + e.message));
  page.on("console", (m) => { if (m.type() === "error" && !/Failed to load resource|ERR_EMPTY_RESPONSE|ERR_CONNECTION/.test(m.text())) problems.push("console: " + m.text()); });
  page.on("response", async (r) => { if (r.url().includes("/api/")) { try { bodies.push(await r.text()); } catch (e) { /* gone */ } } });
  current = { ctx, page, problems, bodies };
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
  eq(Object.keys(f).sort().join(","), "brightness,dim_on,filter_days,lang,mode,mqtt_host,mqtt_on,mqtt_pass,mqtt_port,mqtt_prefix,mqtt_user,night_always,night_end,night_on,night_start,ssid,tz,wake_s,wifi_on,wifi_pass", "fields sent");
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
  eq(Object.keys(f).sort().join(","), "mqtt_host,mqtt_on,mqtt_pass,mqtt_port,mqtt_prefix,mqtt_user,ssid,tz,wifi_pass", "fields sent by a bridge box");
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

test("six languages: every text there, never wider than 320 px", async () => {
  const states = [
    ["home", null], ["first", null], ["box", null],
    ["home", async (p) => { await setSwitch(p, "#wifi_on", false); }],
    ["home", async (p) => { await p.click("label[for=mode_client]"); }],
    ["first", async (p) => { await p.fill("#mqtt_prefix", "a b"); await p.fill("#mqtt_port", ""); await p.click("#save"); }],
    ["home", async (p) => { await p.click("#erase"); }],
  ];
  for (const lang of LANGS) {
    for (const [sc, act] of states) {
      const page = await open(sc, { viewport: { width: 320, height: 640 } });
      await page.selectOption("#ui-lang", String(LANGS.indexOf(lang)));
      if (act) await act(page);
      eq(await page.getAttribute("html", "lang"), lang, "html lang");
      const want = Object.fromEntries(Object.keys(T).map((k) => [k, tx(k, lang)]));
      const rawKeys = Object.keys(T).filter((k) => !T[k].includes(k));
      const bad = await page.evaluate(([keys, want]) => {
        const out = [];
        for (const e of document.querySelectorAll("[data-t]")) if (!e.textContent.trim() || e.textContent !== want[e.dataset.t]) out.push("empty or wrong: " + e.dataset.t);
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
  ok(!/https?:|\/\/[a-z]/i.test(html.replace(/\/\/ .*$/gm, "")), "no address of another host in the page");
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
  await page.waitForSelector("#weblog");
  const u = new URL(page.url());
  eq(u.pathname + u.search, "/?log=1", "same tab, path /?log=1");
});

test("on the setup Wi-Fi: / is the setup page, /?log=1 the web log", async () => {
  await setScenario("first");
  let r = await fetch(BASE + "/", { redirect: "manual" });
  eq(r.status, 302, "/ redirected"); eq(r.headers.get("location"), "/setup", "to /setup");
  r = await fetch(BASE + "/?log=1", { redirect: "manual" });
  eq(r.status, 200, "/?log=1 served");
  const page = await open("first");
  await page.click("#log-link");
  await page.waitForSelector("#weblog");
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
