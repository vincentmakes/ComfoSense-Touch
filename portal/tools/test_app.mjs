// Browser tests of the web app (/app) against the mock device. Plain node and
// Playwright (installed globally; not part of CI, which has no browser).
//
//   node portal/tools/test_app.mjs [folder for screenshots] [name filter]
//
// Checks first that src/portal/app_page.h is the build of portal/app/ (the
// mock serves the header's bytes). With a folder: screenshots of both pages at
// 480 x 480 with the sample values, and how far they are from the firmware's
// own renders (website/assets/screens/); a figure to compare builds with, not
// a check: the browser draws letters differently. MANUAL with the clock is
// compared too when the folder holds the renders firmware-temp-<lang>.png
// (scripts/screen-render, a script with "call sample_state", "call wifi 3",
// "call temp"; see portal/README.md). Exits 1 when a test fails.
import { createRequire } from "node:module";
import { execFileSync } from "node:child_process";
import fs from "node:fs";
import http from "node:http";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { startMock, appBytes } from "./mock_device.mjs";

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
const SHOTS = process.argv[2] ? path.resolve(process.argv[2]) : "";
if (SHOTS) fs.mkdirSync(SHOTS, { recursive: true });
const PORTAL = JSON.parse(fs.readFileSync(path.join(ROOT, "portal", "web", "i18n.json"), "utf8"));
// The firmware's words, read again here without the build's reader
const TABLES = Object.fromEntries(LANGS.map((lang) => {
  const src = fs.readFileSync(path.join(ROOT, "src", "ui", "i18n", "strings.c"), "utf8");
  const body = src.slice(src.indexOf("strings_" + lang + " = {")).split("\n};")[0];
  return [lang, Object.fromEntries([...body.matchAll(/\[GUI_STR_(\w+)\]\s*=\s*"([^"]*)"/g)].map((m) => [m[1], m[2]]))];
}));

const mock = await startMock({ name: "box" });
const BASE = `http://127.0.0.1:${mock.port}`;
const browser = await chromium.launch();
const tests = [];
const test = (name, fn) => tests.push({ name, fn });
class Fail extends Error {}
const ok = (cond, text) => { if (!cond) throw new Fail(text); };
const eq = (a, b, text) => { if (a !== b) throw new Fail(`${text}: got ${JSON.stringify(a)}, expected ${JSON.stringify(b)}`); };
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));

async function device(p, body) {
  const r = await fetch(BASE + p, body === undefined ? {} : { method: "POST", body: JSON.stringify(body) });
  return r.json();
}
const setLive = (change) => device("/__test/live", change);
const setDown = (mode) => device("/__test/down", { mode });
const requests = async (p) => (await device("/__test/log")).requests.filter((r) => r.path === p);
const presses = async () => (await requests("/api/app/press")).map((r) => r.body);
// The same without the language a bridge box gets
const pressed = async () => (await presses()).map((b) => b.replace(/&lang=\w+$/, ""));

let current = null;
async function open(o = {}) {
  await device("/__test/scenario", Object.assign({ name: o.name || "box" }, o.opts));
  const ctx = await browser.newContext({ viewport: o.viewport || { width: 480, height: 720 }, locale: o.locale || "en-GB",
                                         hasTouch: !!o.touch, reducedMotion: "reduce" });
  if (o.init) await ctx.addInitScript(o.init);
  if (o.languages) await ctx.addInitScript((l) => Object.defineProperty(navigator, "languages", { get: () => l }), o.languages);
  const page = await ctx.newPage();
  const problems = [];
  page.on("pageerror", (e) => problems.push("page error: " + e.message));
  page.on("request", (r) => { if (!r.url().startsWith(BASE + "/")) problems.push("request to another place: " + r.url()); });
  current = { ctx, page, problems };
  await page.goto(BASE + "/app");
  await page.waitForFunction(() => live !== null);
  await page.evaluate(() => document.fonts.ready);
  return page;
}
const text = (page, id) => page.evaluate((i) => document.getElementById(i).textContent, id);
const fan = (page) => page.evaluate(() => document.getElementById("fan").dataset.s);
const busy = (page) => page.waitForFunction(() => !document.querySelector(".busy"));
const shownPage = (page) => page.evaluate(() => [...document.querySelectorAll(".page")].filter((p) => !p.hasAttribute("inert")).map((p) => p.id).join());
// The PERFORMANCE page as text, row by row
const perf = (page) => page.evaluate(() => ({
  cards: cards.map((c) => [c.flow, c.duty, c.rpm].map((e) => e.textContent).join(" | ")),
  tiles: tiles.map((t) => t.value.parentNode.textContent), arcs: cards.map((c) => c.arc.getAttribute("d")) }));

// ---------------------------------------------------------------------------

test("sample values on both pages", async () => {
  const page = await open();
  for (const [id, want] of Object.entries({ time: "14:32", date: "19 Dec. 2026", filter1: "Filter change", filter2: "in 87 days",
    in_t: "21.5°C", in_h: "45%", out_t: "8.3°C", out_h: "62%", left: "", mode: "AUTO", prof: "NORMAL", boost: "BOOST" })) {
    eq((await text(page, id)).trim(), want, id);
  }
  eq(await fan(page), "2", "fan");
  eq(await page.locator("#warn").isVisible(), false, "warning icon");
  const p = await perf(page);
  eq(p.cards.join(" / "), "204 | 42 % | 1920 / 198 | 39 % | 2030", "cards");
  eq(p.tiles.join(" "), "38W 0.19Wh/m3 +3% 0% open 87% 19.4°C 412W 186kWh 2140kWh", "tiles");
  eq(await page.title(), "ComfoSense Touch", "title");
});

test("minus, plus, BOOST: the answer is shown at once", async () => {
  const page = await open();
  for (const [id, want] of [["plus", "3"], ["plus", "3"], ["minus", "2"], ["minus", "1"], ["minus", "0"], ["minus", "0"], ["plus", "1"]]) {
    await page.click("#" + id); await busy(page);
    eq(await fan(page), want, "fan after " + id);
  }
  await page.click("#boost"); await busy(page);
  eq(await fan(page), "b", "boost"); eq(await text(page, "left"), "20'", "minutes");
  await page.click("#boost"); await busy(page);
  eq(await text(page, "left"), "40'", "20 more");
  for (let i = 0; i < 4; i++) await page.click("#boost");
  await busy(page);
  eq(await text(page, "left"), "99'", "at most 99");
  await page.click("#plus"); await busy(page);
  eq(await fan(page), "1", "a step ends the boost"); eq(await text(page, "left"), "", "no minutes");
  const r = (await requests("/api/app/press"))[0];
  eq(r.headers["x-requested-with"], "ComfoSense", "header");
  ok(r.headers["content-type"].startsWith("application/x-www-form-urlencoded"), "content type");
  eq((await presses()).slice(0, 3).join(" "), "b=plus&lang=en b=plus&lang=en b=minus&lang=en", "bodies");
});

test("boost minutes with a leading zero, one minute left", async () => {
  const page = await open({ opts: { live: { boost: { until: Date.now() + 200000, prev: 1 }, speed: 3 } } });
  eq(await text(page, "left"), "04'", "rounded up");
});

test("mode button: AUTO, MANUAL, MODE", async () => {
  const page = await open();
  const look = () => page.evaluate(() => [mode.textContent.trim(), getComputedStyle(mode).backgroundColor, getComputedStyle(mode.querySelector("text")).fill].join(" "));
  eq(await look(), "AUTO rgb(255, 200, 2) rgb(0, 0, 0)", "auto");
  await page.click("#mode"); await busy(page);
  eq(await look(), "MANUAL rgb(0, 33, 56) rgb(255, 255, 255)", "manual");
  await page.click("#mode"); await busy(page);
  eq(await look(), "AUTO rgb(255, 200, 2) rgb(0, 0, 0)", "auto again");
  await setLive({ mode: "" });
  await page.waitForFunction(() => mode.textContent.trim() === "MODE");
  eq(await look(), "MODE rgb(0, 33, 56) rgb(255, 255, 255)", "not known");
  await page.click("#mode"); await busy(page);
  eq((await pressed()).join(" "), "b=mode&v=manual b=mode&v=auto b=mode&v=auto", "wanted modes");
});

// The look of the mode button: word, background, letters, clock
const modeLook = (page) => page.evaluate(() => [mode.textContent.trim(), getComputedStyle(mode).backgroundColor, getComputedStyle(mode.querySelector("text")).fill,
  document.getElementById("clock").getBoundingClientRect().width ? "clock" : "no clock"].join(" "));
const LOOK = { auto: "AUTO rgb(255, 200, 2) rgb(0, 0, 0) no clock", temp: "MANUAL rgb(0, 33, 56) rgb(255, 255, 255) clock",
  manual: "MANUAL rgb(0, 33, 56) rgb(255, 255, 255) no clock", unknown: "MODE rgb(0, 33, 56) rgb(255, 255, 255) no clock" };

test("mode button: MANUAL with the clock after minus, plus or BOOST in auto mode, one press back to AUTO", async () => {
  const page = await open(), seen = [];
  const press = async (id, want) => { await page.click("#" + id); await busy(page); eq(await modeLook(page), LOOK[want], "after " + [...seen, id].join(", ")); seen.push(id); };
  eq(await modeLook(page), LOOK.auto, "start");
  for (const id of ["minus", "plus"]) { await press(id, "temp"); await press("mode", "auto"); }
  await press("boost", "temp"); eq(await fan(page), "b", "boost");
  await press("mode", "auto"); eq(await fan(page), "2", "boost ended"); eq(await text(page, "left"), "", "no minutes");
  await press("boost", "temp"); await press("plus", "temp"); eq(await fan(page), "2", "a step ends the boost, the clock stays");
  await press("mode", "auto"); await press("mode", "manual");
  for (const id of ["plus", "minus", "boost"]) await press(id, "manual");   // lasting manual: never a clock
  eq((await pressed()).filter((b) => b.startsWith("b=mode")).join(" "), "b=mode&v=auto b=mode&v=auto b=mode&v=auto b=mode&v=auto b=mode&v=manual", "wanted modes");
});

test("mode button: the wanted mode in every look, by press and by key; the clock takes no press", async () => {
  const page = await open();
  const looks = { auto: { mode: "auto" }, temp: { mode: "manual", mode_temp: true }, manual: { mode: "manual" }, unknown: { mode: "" } };
  const want = [];
  for (const [name, state] of Object.entries(looks)) for (const how of ["press", "key"]) {
    await setLive(state);
    await page.waitForFunction(([m, t]) => live.mode === m && live.mode_temp === t, [state.mode, !!state.mode_temp]);
    eq(await modeLook(page), LOOK[name], name);
    if (how === "press") await page.click("#mode"); else await page.keyboard.press("m");
    await busy(page);
    want.push("b=mode&v=" + (name === "auto" ? "manual" : "auto"));
    eq((await pressed()).join(" "), want.join(" "), name + " by " + how);
    eq(await modeLook(page), LOOK[name === "auto" ? "manual" : "auto"], "after " + name + " by " + how);
  }
  await setLive(looks.temp); await page.waitForFunction(() => live.mode_temp);
  const c = await page.evaluate(() => { const g = document.getElementById("clock"), a = g.getBoundingClientRect(), b = g.getBBox(); return { x: a.x + a.width / 2, y: a.y + a.height / 2, box: [b.x, b.y, b.width, b.height].join() }; });
  await page.mouse.click(c.x, c.y); await sleep(200);
  eq((await pressed()).length, want.length, "a press on the clock does nothing");
  eq(await page.evaluate(() => document.getElementById("clock").textContent), "", "no text");
  eq(c.box, "145.5,98.5,21,21", "place on the screen, without the ring's half line (x 144 to 168, y 97 to 121)");
  await setDown("drop"); await page.waitForFunction(() => live === null);
  eq(await modeLook(page), LOOK.unknown, "no answer: MODE, no clock");
});

test("stand-in: the press rules of the device in every look", async () => {
  await device("/__test/scenario", { name: "box" });
  const send = async (b, v) => { const r = await fetch(BASE + "/api/app/press", { method: "POST", headers: { "X-Requested-With": "ComfoSense" }, body: new URLSearchParams(v ? { b, v } : { b }) }); return look(await r.json()); };
  const look = (s) => [s.mode || "-", s.mode_temp, s.speed, s.boost].join(" ");
  const state = async () => look(await device("/api/live"));
  const keys = Object.keys(await device("/api/live")); eq(keys[keys.indexOf("mode") + 1], "mode_temp", "key after mode");
  eq(await send("mode", "auto"), "auto false 2 false", "auto wanted in AUTO"); eq(await send("plus"), "manual true 3 false", "plus");
  eq(await send("mode", "manual"), "manual false 3 false", "manual wanted with the clock: lasting manual");
  eq(await send("mode", "manual"), "manual false 3 false", "manual again"); eq(await send("mode", "auto"), "auto false 3 false", "auto wanted in MANUAL");
  eq(await send("plus"), "auto false 3 false", "plus at 3: nothing is sent, no clock"); eq(await send("minus"), "manual true 2 false", "minus");
  eq(await send("mode", "auto"), "auto false 2 false", "auto wanted with the clock");
  eq(await send("boost"), "manual true 3 true", "boost"); eq(await send("profile", "1"), "auto false 2 false", "a boost from the schedule ends on it");
  eq(await send("minus"), "manual true 1 false", "minus"); eq(await send("boost"), "manual true 3 true", "boost with the clock");
  eq(await send("profile", "0"), "manual true 1 false", "ends at the speed set by hand"); eq(await send("mode", "auto"), "auto false 1 false", "auto");
  eq(await send("boost"), "manual true 3 true", "boost"); eq(await send("mode", "manual"), "manual false 3 true", "to lasting manual: the boost runs on");
  eq(await send("profile", "0"), "manual false 1 false", "and ends in manual");
  await setLive({ mode: "" }); eq(await send("plus"), "- false 2 false", "MODE: no clock before the unit's first report");
  await setLive({ mode: "manual", mode_temp: true }); eq(await state(), "manual true 2 false", "set by a test");
  await setLive({ mode: "manual" }); eq(await state(), "manual false 2 false", "mode alone: no clock");
});

test("profile list: open, choose, a press outside closes it and still acts", async () => {
  const page = await open();
  const isOpen = () => page.locator("#list").isVisible();
  eq(await isOpen(), false, "closed");
  await page.click("#prof"); eq(await isOpen(), true, "open");
  eq(await page.getAttribute("#prof", "aria-expanded"), "true", "aria-expanded");
  eq(await page.locator("#list [aria-selected=true]").textContent(), "NORMAL", "selected");
  await page.click("#list button:nth-child(3)"); await busy(page);
  eq(await isOpen(), false, "closed after a choice"); eq((await text(page, "prof")).trim(), "WARM", "profile");
  await page.click("#prof"); await page.click("#prof"); eq(await isOpen(), false, "the button closes it");
  await page.click("#prof"); await page.click("#plus"); await busy(page);
  eq(await isOpen(), false, "closed by plus"); eq(await fan(page), "3", "plus acted");
  await page.click("#prof"); await page.mouse.click(300, 300 + (await page.locator("#fit").boundingBox()).y);
  eq(await isOpen(), false, "closed by a press on the drawing");
  await page.click("#prof"); await page.keyboard.press("ArrowDown"); await page.keyboard.press("ArrowDown"); await page.keyboard.press("Enter"); await busy(page);
  eq((await text(page, "prof")).trim(), "COOL", "by keyboard");
  await page.click("#prof"); await page.keyboard.press("ArrowRight");
  eq(await isOpen(), false, "closed by a page change");
  eq((await pressed()).join(" "), "b=profile&v=2 b=plus b=profile&v=1", "presses");
});

test("keys, ignored with Ctrl / Meta / Alt and on the other page", async () => {
  const page = await open();
  for (const k of ["+", "=", "-", "_", "B", "b", "m", "M", "p", "P"]) { await page.keyboard.press(k); await busy(page); }
  const all = "b=plus b=plus b=minus b=minus b=boost b=boost b=mode&v=auto b=mode&v=manual b=profile&v=1 b=profile&v=2";
  eq((await pressed()).join(" "), all, "presses");
  for (const mod of ["Control", "Meta", "Alt"]) for (const k of ["b", "m", "-"]) await page.keyboard.press(mod + "+" + k);
  await page.keyboard.press("ArrowRight");
  for (const k of ["+", "b", "m", "p"]) await page.keyboard.press(k);
  await sleep(200);
  eq((await pressed()).join(" "), all, "nothing more");
});

test("pages: arrow keys, no page past the ends, no page dots", async () => {
  const page = await open();
  eq(await shownPage(page), "main", "start");
  eq(await page.locator(".page [data-page]").count(), 0, "no page buttons inside the square");
  await page.keyboard.press("ArrowLeft"); eq(await shownPage(page), "main", "nothing to the left");
  await page.keyboard.press("ArrowRight"); eq(await shownPage(page), "perf", "right");
  await page.keyboard.press("ArrowRight"); eq(await shownPage(page), "perf", "nothing to the right");
  eq(await page.locator("#plus").isVisible(), false, "the main page is not reachable");
  await page.keyboard.press("ArrowLeft"); eq(await shownPage(page), "main", "left");
});

test("a browser without inert: the page not shown has the attribute, is not visible and not in the tab order", async () => {
  const page = await open({ init: () => { delete HTMLElement.prototype.inert; } });
  eq(await page.evaluate(() => "inert" in document.body), false, "the property is gone");
  const state = () => page.evaluate(() => [...document.querySelectorAll(".page")].map((p) => p.id + " " + p.hasAttribute("inert") + " " + getComputedStyle(p).visibility).join(", "));
  const start = "main false visible, perf true hidden", other = "main true hidden, perf false visible";
  eq(await state(), start, "start");
  await page.click("#switch [data-page='1']"); eq(await state(), other, "PERFORMANCE");
  eq(await page.locator("#plus").isVisible(), false, "main's buttons"); eq(await page.locator("#perf-svg").isVisible(), true, "performance drawn");
  await page.evaluate(() => { document.activeElement.blur(); getSelection().removeAllRanges(); });
  for (let i = 0; i < 6; i++) { await page.keyboard.press("Tab"); eq(await page.evaluate(() => !!document.activeElement.closest("#main")), false, "Tab " + i); }
  await page.click("#switch [data-page='0']"); eq(await state(), start, "MAIN");
});

test("page switch: both ways, follows key and swipe", async () => {
  const page = await open();
  const state = () => page.evaluate(() => [...document.querySelectorAll("#switch button")].map((b) => b.getAttribute("aria-pressed")).join());
  const is = async (n, how) => { eq(await shownPage(page), ["main", "perf"][n], how); eq(await state(), ["true,false", "false,true"][n], how + ": switch"); };
  const names = () => page.evaluate(() => [...document.querySelectorAll("#switch button")].map((b) => b.getAttribute("aria-label")).join());
  await is(0, "start"); eq(await names(), "Main,PERFORMANCE", "names");
  await page.click("#prof"); await page.click("#switch [data-page='1']"); await is(1, "gauge");
  eq(await page.locator("#list").isVisible(), false, "the open list is closed");
  await page.click("#switch [data-page='1']"); await is(1, "gauge again");
  await page.click("#switch [data-page='0']"); await is(0, "house");
  await page.keyboard.press("ArrowRight"); await is(1, "key to the right");
  await page.keyboard.press("ArrowLeft"); await is(0, "key");
  const y = (await page.locator("#fit").boundingBox()).y + 200;
  await page.mouse.move(400, y); await page.mouse.down(); await page.mouse.move(300, y); await page.mouse.move(200, y); await page.mouse.up(); await is(1, "swipe");
  await page.focus("#switch [data-page='0']"); await page.keyboard.press("Enter"); await is(0, "keyboard on the switch");
  eq(await page.evaluate(() => getComputedStyle(document.activeElement).outlineStyle), "solid", "visible focus");
  eq((await presses()).length, 0, "no press");
  await current.ctx.close();
  const other = await open({ locale: "es-ES" });
  await other.waitForFunction(() => document.querySelector("#switch [data-page='1']").getAttribute("aria-label") === "RENDIMIENTO");
});

test("swipe: mouse and touch; a swipe or slow drag that starts on a button does not press it", async () => {
  const page = await open({ touch: true });
  const top = (await page.locator("#fit").boundingBox()).y;
  const drag = async (x0, y0, x1, y1, ms) => {
    await page.mouse.move(x0, top + y0); await page.mouse.down();
    for (let i = 1; i <= 5; i++) { await page.mouse.move(x0 + (x1 - x0) * i / 5, top + y0 + (y1 - y0) * i / 5); if (ms) await sleep(ms / 5); }
    await page.mouse.up();
  };
  await drag(300, 200, 100, 210); eq(await shownPage(page), "perf", "to the left");
  await drag(100, 200, 300, 190); eq(await shownPage(page), "main", "to the right");
  await drag(300, 200, 260, 200); eq(await shownPage(page), "main", "40 px are no swipe");
  await drag(300, 200, 200, 300); eq(await shownPage(page), "main", "a diagonal is no swipe");
  await drag(170, 430, 60, 430, 1800); eq(await shownPage(page), "main", "slow: no page");
  await drag(170, 430, 60, 430); eq(await shownPage(page), "perf", "from the minus button");
  await drag(100, 200, 300, 200);
  await sleep(100); eq((await presses()).length, 0, "no press");
  await page.click("#minus"); await busy(page); eq((await presses()).length, 1, "a plain press works after that");
  const cdp = await current.ctx.newCDPSession(page);
  const finger = (type, x) => cdp.send("Input.dispatchTouchEvent", { type, touchPoints: type === "touchEnd" ? [] : [{ x, y: top + 430 }] });
  await finger("touchStart", 320); for (const x of [300, 270, 240, 210, 180]) await finger("touchMove", x); await finger("touchEnd");
  eq(await shownPage(page), "perf", "finger from the plus button");
  await sleep(100); eq((await presses()).length, 1, "no press by the finger");
});

test("values that are not known: --", async () => {
  const none = Object.fromEntries(["in_temp_x10", "in_hum", "out_temp_x10", "out_hum", "filter_days"].map((k) => [k, null]));
  const page = await open({ opts: { live: { ...none, mode: "", time: "", perf: null } } });
  for (const id of ["in_t", "in_h", "out_t", "out_h", "time", "date", "filter2"]) eq(await text(page, id), "--", id);
  eq(await text(page, "filter1"), "Filter change", "filter line");
  const p = await perf(page);
  eq(p.cards.join(" / "), "-- | -- | -- / -- | -- | --", "cards"); eq(p.arcs.join(""), "", "no arcs");
  eq(p.tiles.join(" "), "--W --Wh/m3 --% --% open --% -- --W --kWh --kWh", "tiles");
  await setLive({ in_temp_x10: -4, perf: { flow_balance: 0, supply_air_temp_x10: -12, specific_power_x100: 5, supply_duty: 100 } });
  await page.waitForFunction(() => in_t.textContent === "-0.4°C");
  const q = await perf(page);
  eq(q.tiles.join(" "), "--W 0.05Wh/m3 0% --% open --% -1.2°C --W --kWh --kWh", "some known");
  await setLive({ perf: { flow_balance: -7 } });
  await page.waitForFunction(() => tiles[2].value.textContent === "-7");
  if (SHOTS) await page.keyboard.press("ArrowRight");
  if (SHOTS) await page.locator("#fit").screenshot({ path: path.join(SHOTS, "unknown-performance.png") });
});

test("warning icon: filter or error of the unit; Wi-Fi levels", async () => {
  const page = await open({ opts: { live: { filter_days: 1 } } });
  eq(await page.locator("#warn").isVisible(), true, "filter"); eq(await text(page, "filter2"), "in 1 day", "one day");
  await setLive({ filter_days: 87 }); await page.waitForFunction(() => warn.style.display === "none");
  await setLive({ error: true }); await page.waitForFunction(() => warn.style.display === "");
  for (const level of [0, 1, 2, 3]) {
    await setLive({ wifi: level });
    await page.waitForFunction((n) => document.querySelectorAll("#wifi .on").length === n + 1, level);
  }
});

test("a fault of the unit: its name in the filter line's place, then the filter line again", async () => {
  const page = await open();
  // Both lines: text, colour and place inside the screen; the icon
  const slot = () => page.evaluate(() => { const b = stage.getBoundingClientRect();
    return JSON.stringify([...[filter1, filter2].map((e) => { const r = e.getBoundingClientRect(), c = getComputedStyle(e);
      return [e.textContent, c.fill, c.font, e.getAttribute("x"), e.getAttribute("y"), r.left - b.left, r.top - b.top]; }), getComputedStyle(warn).display]); });
  const before = await slot();
  const fault = async (error_line) => {
    await setLive({ error: true, error_line });
    await page.waitForFunction((l) => live.error_line === l, error_line);
    return JSON.parse(await slot());
  };
  const free = () => page.evaluate(() => { const icon = warn.getBoundingClientRect(), bar = document.querySelector("#main rect").getBoundingClientRect();
    return [filter1, filter2].filter((e) => e.textContent).every((e) => { const r = e.getBoundingClientRect();
      return r.left >= icon.right && r.right <= bar.right - 2 && r.top >= bar.top && r.bottom <= bar.bottom; }); });
  const was = JSON.parse(before), two = await fault("SENSOR_ODA\nERROR");
  eq(two[0][0] + "/" + two[1][0], "SENSOR_ODA/ERROR", "lines"); eq(await page.locator("#warn").isVisible(), true, "icon");
  ok(!(await page.locator("#main").textContent()).includes("Filter change"), "the filter text is still shown");
  for (const i of [0, 1]) { eq(two[i][1], "rgb(255, 188, 9)", "colour"); ok(/^500 14px/.test(two[i][2]), "font: " + two[i][2]); eq(two[i][3], was[i][3], "middle of the lines"); }
  eq(two[0][4] + " " + two[1][4], "41 57", "baselines");
  eq(await page.evaluate(cut), "", "cut"); ok(await free(), "beside the icon, inside the bar");
  const long = await fault("GROUND_HEAT_\nCONNECT ERROR");
  eq(long[0][0] + "/" + long[1][0], "GROUND_HEAT_/CONNECT ERROR", "longest"); eq(await page.evaluate(cut), "", "longest: cut"); ok(await free(), "longest: beside the icon, inside the bar");
  const one = await fault("ERROR 1030");
  eq(one[0][0] + "/" + one[1][0], "ERROR 1030/", "one line"); eq(one[0][4], "49", "one line in the middle");
  const markup = await fault("<b>A</b>\n&amp;");
  eq(markup[0][0] + "/" + markup[1][0], "<b>A</b>/&amp;", "text only");
  await setLive({ error: false }); await page.waitForFunction(() => live.error === false);
  eq(await page.evaluate(() => "error_line" in live), false, "key without a fault"); eq(await slot(), before, "the filter line as before");
  await setLive({ error: true, error_line: 5 }); await page.waitForFunction(() => live.error_line === 5);
  eq(await text(page, "filter1"), "Filter change", "not a text"); eq(await page.locator("#warn").isVisible(), true, "icon without a name");
});

test("three failed polls: no bars, every value --; back with the next good answer", async () => {
  const page = await open();
  await setDown("drop");
  await page.waitForFunction(() => failed === 2);
  eq(await text(page, "in_t"), "21.5°C", "kept after two");
  await page.waitForFunction(() => live === null);
  for (const id of ["in_t", "in_h", "out_t", "out_h", "time", "date", "filter2"]) eq(await text(page, id), "--", id);
  eq((await text(page, "prof")).trim(), "--", "profile"); eq((await text(page, "mode")).trim(), "MODE", "mode"); eq(await fan(page), "", "fan");
  eq(await page.locator("#wifi .on").count(), 0, "Wi-Fi"); eq((await perf(page)).cards[0], "-- | -- | --", "card");
  if (SHOTS) await page.locator("#fit").screenshot({ path: path.join(SHOTS, "no-answer-main.png") });
  await page.click("#plus"); await page.click("#plus"); await busy(page);
  await setDown(false);
  await page.waitForFunction(() => live !== null);
  eq(await text(page, "in_t"), "21.5°C", "back"); eq(await fan(page), "2", "a press without an answer is not sent later");
});

test("a device that does not answer: 4 s per poll, one at a time", async () => {
  const page = await open();
  const n = (await requests("/api/live")).length;
  await setDown("hang"); await sleep(3000);
  ok((await requests("/api/live")).length - n <= 2, "one poll waits");
  await page.waitForFunction(() => failed === 1, null, { timeout: 5000 });
  await setDown(false);
});

test("no poll while hidden, one at once when visible again", async () => {
  const page = await open();
  const hide = (state) => page.evaluate((s) => {
    Object.defineProperty(document, "visibilityState", { configurable: true, get: () => s });
    document.dispatchEvent(new Event("visibilitychange"));
  }, state);
  await hide("hidden"); await sleep(100);
  const n = (await requests("/api/live")).length;
  await sleep(2500); eq((await requests("/api/live")).length, n, "polls while hidden");
  await hide("visible"); await sleep(200); eq((await requests("/api/live")).length, n + 1, "at once");
  await sleep(2100); const m = (await requests("/api/live")).length - n;
  ok(m >= 3 && m <= 4, "once a second again: " + m);
});

test("pressed look while the request runs; an older poll does not undo a press", async () => {
  const page = await open({ opts: { press_ms: 700 } });
  await page.click("#plus"); await page.mouse.move(5, 5);
  const shadow = () => page.evaluate(() => getComputedStyle(plus).filter);
  eq(await shadow(), "brightness(0.87)", "pressed"); await busy(page); eq(await shadow(), "none", "released");
  eq(await fan(page), "3", "answer");
  await page.evaluate(() => { shown = asked + 5; });     // as if a later answer had been shown
  await setLive({ speed: 0 }); await sleep(1300); eq(await fan(page), "3", "an older answer is dropped");
});

// Nothing leaves its place: every text inside the stage, captions inside their tile, button texts inside the button
const cut = () => {
  const bad = [], s = document.getElementById("stage").getBoundingClientRect(), k = s.width / 480;
  const inside = (a, b, m) => a.left >= b.left + m * k - 0.5 && a.right <= b.right - m * k + 0.5 && a.top >= b.top - 0.5 && a.bottom <= b.bottom + 0.5;
  for (const t of document.querySelectorAll(".page text")) {
    if (!t.textContent || t.closest("[hidden]")) continue;
    const r = t.getBoundingClientRect(), b = t.closest("button");
    const page = t.closest(".page").getBoundingClientRect();
    if (!inside(r, page, 0) || (b && !inside(r, b.getBoundingClientRect(), 3))) bad.push(t.textContent);
  }
  const rects = [...document.querySelectorAll("#perf-svg > rect")].slice(2);
  [...document.querySelectorAll("#perf-svg > text.m")].forEach((t, i) => { if (t.getBoundingClientRect().right > rects[i].getBoundingClientRect().right - 2 * k) bad.push(t.textContent); });
  for (const t of document.querySelectorAll("#perf-svg svg text")) if (t.getBoundingClientRect().right > t.parentNode.getBoundingClientRect().right + 0.5) bad.push(t.textContent);
  return bad.join(", ");
};

test("six languages: the firmware's words, the device's language, everything fits", async () => {
  const page = await open({ name: "home", locale: "fr-FR" });
  for (const lang of LANGS) {
    await setLive({ lang, mode: "manual", profile: 0 });
    await page.waitForFunction((l) => document.documentElement.lang === l && live.mode === "manual" && live.profile === 0, lang);
    const T = TABLES[lang];
    const got = await page.evaluate(() => ({ s: Object.fromEntries([...document.querySelectorAll("[data-s]")].filter((e) => e.id !== "fan").map((e) => [e.dataset.s, e.textContent])),
      mode: mode.textContent.trim(), prof: prof.textContent.trim(), links: [...document.querySelectorAll("[data-p]")].map((e) => [e.dataset.p, e.getAttribute("aria-label"), e.getAttribute("title")]) }));
    ok(Object.keys(got.s).length >= 17, "texts found");
    for (const [id, t] of Object.entries(got.s)) eq(t, T[id], `${lang} ${id}`);
    eq(got.mode, T.MANUAL, lang + " mode"); eq(got.prof, T.PROFILE_NORMAL, lang + " profile");
    eq(got.links.map((l) => l[0]).join(), "setup,log_link", lang + " links");
    for (const [key, t, title] of got.links) { eq(t, PORTAL[key][LANGS.indexOf(lang)], `${lang} link ${key}`); eq(title, t, `${lang} title of link ${key}`); }
    for (const profile of [0, 1, 2]) { await setLive({ profile }); await page.waitForFunction((p) => live.profile === p, profile); eq(await page.evaluate(cut), "", lang + ": cut"); }
    await page.click("#prof"); eq(await page.evaluate(cut), "", lang + ": cut in the list"); await page.keyboard.press("Escape");
    // Every letter comes from the page's own fonts
    const other = await page.evaluate(() => [...document.querySelectorAll(".page text")].map((t) => t.textContent).join("").match(/[^ -~°·¿ÀÁÄÇÉÊÍÑÓÖÜàäçéíñóöûü]/g));
    eq(other, null, lang + ": letters outside the fonts");
  }
});

test("language: a device with a display decides, no lang is sent", async () => {
  const page = await open({ name: "home", locale: "fr-FR" });     // home = German
  eq(await page.evaluate(() => document.documentElement.lang), "de", "lang"); eq(await text(page, "date"), "19. Dez. 2026", "date");
  await page.click("#plus"); await busy(page); await sleep(1100);
  eq([...new Set((await requests("/api/live")).map((r) => r.query))].join(), "", "polls"); eq((await presses()).join(), "b=plus", "press");
});

test("language: a bridge box follows the browser and gets lang with every request", async () => {
  const page = await open({ locale: "nl-BE" });
  await page.waitForFunction(() => date.textContent === "19 dec. 2026");
  eq((await text(page, "filter1")) + " " + (await text(page, "filter2")), "Filters vervangen over 87 dagen", "filter line");
  eq((await text(page, "prof")).trim(), "NORMAAL", "words");
  await page.click("#plus"); await busy(page);
  eq(await text(page, "date"), "19 dec. 2026", "date of a press's answer"); eq((await presses()).join(), "b=plus&lang=nl", "press");
  await sleep(1200);
  const q = (await requests("/api/live")).map((r) => r.query);
  // Only the very first poll cannot know yet that it is a box
  eq(q[0], "", "first poll"); ok(q.length >= 3 && q.slice(1).every((x) => x === "?lang=nl"), "polls: " + q);
  for (const [languages, want] of [[["ja-JP", "pt-BR", "it-CH", "de"], "it"], [["ja-JP"], "en"], [["ES"], "es"]]) {
    await current.ctx.close();
    const other = await open({ languages });
    await other.waitForFunction((l) => live.lang === l, want);
    eq(await other.evaluate(() => document.documentElement.lang), want, languages.join());
  }
});

test("nothing heard of the ventilation unit (unit false): its values are --, the rest stays", async () => {
  const page = await open({ opts: { live: { unit: false, filter_days: 1 } } });
  for (const id of ["in_t", "in_h", "out_t", "out_h", "filter2"]) eq(await text(page, id), "--", id);
  const p = await perf(page);
  eq(p.cards.join(" / "), "-- | -- | -- / -- | -- | --", "cards"); ok(p.tiles.every((t) => t.startsWith("--")), "tiles");
  eq(await text(page, "time"), "14:32", "time"); eq(await fan(page), "2", "fan"); eq(await page.locator("#warn").isVisible(), false, "warning");
  eq(await page.locator("#wifi .on").count(), 4, "Wi-Fi");
  await setLive({ unit: true }); await page.waitForFunction(() => in_t.textContent === "21.5°C");
});

test("a device name with markup is text", async () => {
  const name = '<b>Hall</b> & "x"';
  const page = await open({ opts: { dev_name: name } });
  eq(await page.title(), name + " · ComfoSense Touch", "title");
  eq(await page.evaluate(() => document.querySelectorAll("body b").length), 0, "no element made of it");
});

test("head tags, manifest, icons and fonts", async () => {
  const page = await open();
  const meta = (n) => page.getAttribute(`meta[name="${n}"]`, "content");
  for (const [n, want] of [["apple-mobile-web-app-capable", "yes"], ["mobile-web-app-capable", "yes"], ["apple-mobile-web-app-title", "ComfoSense Touch"],
    ["apple-mobile-web-app-status-bar-style", "black-translucent"], ["theme-color", "#000d17"]]) eq(await meta(n), want, n);
  ok((await meta("viewport")).includes("viewport-fit=cover"), "viewport-fit");
  const get = async (p) => { const r = await fetch(BASE + p); eq(r.status, 200, p); eq(r.headers.get("cache-control"), "public, max-age=31536000, immutable", p); return r; };
  const png = async (p) => { const b = Buffer.from(await (await get(p)).arrayBuffer()); eq(b.toString("latin1", 1, 4), "PNG", p); return b.readUInt32BE(16) + "x" + b.readUInt32BE(20); };
  const href = (rel) => page.getAttribute(`link[rel="${rel}"]`, "href");
  eq(await png(await href("apple-touch-icon")), "180x180", "apple-touch-icon");
  eq(await page.getAttribute('link[rel="icon"]', "type"), "image/svg+xml", "icon type");
  eq((await get(await href("icon"))).headers.get("content-type"), "image/svg+xml", "icon served as");
  const r = await get(await href("manifest")), m = await r.json();
  eq(r.headers.get("content-type"), "application/manifest+json", "manifest type");
  eq([m.name, m.short_name, m.start_url, m.scope, m.display, m.background_color, m.theme_color].join(" | "),
    "ComfoSense Touch | ComfoSense Touch | /app | /app | standalone | #000d17 | #000d17", "manifest");
  eq(m.icons.map((i) => i.sizes + (i.purpose || "")).join(" "), "192x192 512x512 512x512maskable", "icons");
  for (const i of m.icons) eq(await png(i.src), i.sizes, i.src);
  eq(await page.evaluate(() => [...document.fonts].map((f) => f.weight + f.status).sort().join(" ")), "400loaded 500loaded 700loaded", "fonts");
  for (const p of appBytes().assets.keys()) ok(/^\/app\/[fi]\/[a-z0-9-]+\.[0-9a-f]{8}\.\w+$/.test(p), p);
});

test("credit line and links", async () => {
  const page = await open();
  eq((await page.textContent(".credit")).trim(), "ComfoSense Touch · Vincent Verdet · comfosense-touch.verdet.me", "credit");
  eq(await page.getAttribute("#credit", "href"), "https://comfosense-touch.verdet.me", "link"); eq(await page.getAttribute("#credit", "target"), "_blank", "new tab");
  await page.locator(".credit").scrollIntoViewIfNeeded(); ok(await page.locator(".credit").isVisible(), "visible");
  eq((await page.evaluate(() => [...document.querySelectorAll(".links a")].map((a) => a.getAttribute("href")))).join(" "), "/setup /?log=1", "links");
  // The two links are icon buttons: finger-sized, one drawing, no text, a name
  // (upright round with a small drawing, wide the halves of a pill with that of the page switch)
  for (const wide of [false, true]) {
    if (wide) await page.setViewportSize({ width: 1280, height: 800 });
    const icons = await page.evaluate(() => [...document.querySelectorAll(".links a")].map((a) => { const r = a.getBoundingClientRect(), s = a.querySelector("svg").getBoundingClientRect();
      return { w: r.width, h: r.height, svgs: a.querySelectorAll("svg").length, text: a.textContent.trim(), name: a.getAttribute("aria-label"),
        icon: [s.width, s.height].join(), off: Math.max(Math.abs(s.x + s.width / 2 - r.x - r.width / 2), Math.abs(s.y + s.height / 2 - r.y - r.height / 2)) }; }));
    eq(icons.length, 2, "two icon links");
    for (const i of icons) {
      ok(i.w >= 44 && i.h >= 44, "icon link at least 44 x 44: " + JSON.stringify(i)); eq(i.svgs, 1, "one drawing"); eq(i.text, "", "no visible text"); ok(i.name, "a name");
      eq(i.icon, wide ? "32,32" : "24,24", "icon size"); ok(i.off <= 0.5, "icon in the middle of its button: " + i.off);
    }
  }
  eq(await page.evaluate(() => [...document.querySelectorAll("button")].filter((b) => !(b.getAttribute("aria-label") || b.textContent.trim())).length), 0, "buttons without a name");
});

test("layout: the stage is square, whole and as large as it can be", async () => {
  const warned = [];
  // The side: upright the width; wide the height above the footer (0), in a low window all of it, but always 72 px
  // left at each side for the links and the switch (800 - 144)
  for (const [width, height, side] of [[320, 568, 320], [390, 844, 390], [844, 390, 390], [568, 320, 320], [800, 780, 656], [1440, 900, 0]]) {
    const page = await open({ viewport: { width, height }, opts: { live: { error: true } } }), at = `${width} x ${height}`;
    const r = await page.evaluate(() => { const a = stage.getBoundingClientRect(), f = foot.getBoundingClientRect();
      return { x: a.x, y: a.y, w: a.width, h: a.height, foot: f.height, footTop: f.top, over: document.documentElement.scrollWidth - innerWidth }; });
    eq(Math.round(r.w * 10), Math.round(r.h * 10), at + " square");
    eq(Math.round(r.w), side || height - Math.ceil(r.foot), at + " size");
    ok(r.x >= 0 && r.y >= 0 && r.x + r.w <= width + 0.01 && r.y + r.h <= height + 0.01, at + " fully visible: " + JSON.stringify(r));
    ok(r.over <= 0, at + " no scrolling sideways"); ok(r.footTop >= r.y + r.h - 0.01, at + " footer under it");
    // Upright: at the top of the window (no safe-area inset here), the footer at its bottom. Else in the middle
    if (height > width) { eq(r.y, 0, at + " top"); ok(Math.abs(r.footTop + r.foot - height) < 1, at + " footer at the bottom"); }
    else ok(Math.abs(r.y - Math.max(0, height - r.foot - r.h) / 2) <= 1, at + " in the middle: " + r.y);
    ok(Math.abs(r.x - (width - r.w) / 2) <= 1, at + " centred sideways");
    // Page switch: outside the square, under it (upright) or right of it in its middle, finger-sized, nothing on top of it
    const sw = await page.evaluate(() => { const a = document.getElementById("switch").getBoundingClientRect();
      return { x: a.x, y: a.y, r: a.right, b: a.bottom, small: [...document.querySelectorAll("#switch button")].some((b) => { const c = b.getBoundingClientRect(); return c.width < 44 || c.height < 44; }),
        free: [...document.querySelectorAll("#switch button")].every((b) => { const c = b.getBoundingClientRect(); return b.contains(document.elementFromPoint(c.x + c.width / 2, c.y + c.height / 2)); }) }; });
    ok(!sw.small, at + " switch: at least 44 x 44"); ok(sw.free, at + " switch: nothing over it");
    ok(sw.x >= 0 && sw.r <= width && sw.b <= height, at + " switch fully visible: " + JSON.stringify(sw));
    if (height > width) ok(sw.y >= r.y + r.h && sw.y <= r.y + r.h + 20 && sw.b <= r.footTop && Math.abs((sw.x + sw.r) / 2 - width / 2) <= 1, at + " switch under the square");
    else ok(sw.x >= r.x + r.w && sw.x <= r.x + r.w + 24 && Math.abs((sw.y + sw.b) / 2 - (r.y + r.h / 2)) <= 1, at + " switch right of the square");
    // The two icon links: whole and free without scrolling, finger-sized. Upright: under the square and the switch, above
    // the credit line, beside each other. Wide: one pill left of the square in its middle, as the switch on the right
    const li = await page.evaluate(() => { const box = (e) => { const c = e.getBoundingClientRect(); return { x: c.x, y: c.y, r: c.right, b: c.bottom }; };
      return { scrolled: scrollY, credit: box(document.querySelector(".credit")), pill: box(document.querySelector(".links")),
        links: [...document.querySelectorAll(".links a")].map((a) => { const c = box(a); return { ...c, free: a.contains(document.elementFromPoint((c.x + c.r) / 2, (c.y + c.b) / 2)) }; }) }; });
    eq(li.scrolled, 0, at + " scrolled"); eq(li.links.length, 2, at + " icon links");
    const [l1, l2] = li.links, near = (a, b, d) => Math.abs(a - b) <= d;
    for (const c of li.links) {
      ok(c.x >= 0 && c.y >= 0 && c.r <= width && c.b <= height, at + " icon link fully visible: " + JSON.stringify(c)); ok(c.free, at + " icon link: nothing over it");
      ok(c.r - c.x >= 43.99 && c.b - c.y >= 43.99, at + " icon link at least 44 x 44");
      if (height > width) ok(c.y >= sw.b && c.b <= li.credit.y, at + " icon link under the switch, above the credit line");
    }
    if (height > width) ok(near((l1.x + l2.r) / 2, width / 2, 1) && Math.round(l2.x - l1.r) === 16 && near(l1.y, l2.y, 0.01), at + " icon links centred, 16 px apart");
    else {
      ok(near(li.pill.r, r.x - 16, 0.01) && near(l1.r, li.pill.r, 0.01), at + " icon links 16 px left of the square: " + JSON.stringify(li.pill));
      ok(near(l1.x, l2.x, 0.01) && near(l2.y, l1.b, 0.01), at + " icon links in one pill, the second under the first");
      ok(near((l1.y + l2.b) / 2, r.y + r.h / 2, 1), at + " icon links in the middle of the square's height");
      ok(near(r.x - li.pill.x, sw.r - (r.x + r.w), 0.01) && near(li.pill.y, sw.y, 0.01) && near(li.pill.b, sw.b, 0.01), at + " icon links: the mirror image of the switch");
    }
    eq(await page.evaluate(cut), "", at + " cut");
    // The warning icon: only the answer decides, never the window. Its place on the screen is the same too
    const icon = () => page.evaluate(() => { const a = warn.getBoundingClientRect(), b = stage.getBoundingClientRect();
      return a.width ? [(a.x - b.x) / b.width, (a.y - b.y) / b.width, a.width / b.width].map((v) => Math.round(v * 480)).join() : "hidden"; });
    warned.push(await icon());
    if (SHOTS) await page.screenshot({ path: path.join(SHOTS, `window-${width}x${height}.png`) });
    for (const [change, want] of [[{ error: false }, "hidden"], [{ filter_days: 5 }, warned[0]], [{ filter_days: 87 }, "hidden"]]) {
      await setLive(change); await sleep(1100); eq(await icon(), want, at + " warning icon after " + JSON.stringify(change));
    }
    await page.click("#plus"); await busy(page); eq(await fan(page), "3", at + " plus works at this size");
    await current.ctx.close();
  }
  current = null;
  ok(warned[0] !== "hidden" && new Set(warned).size === 1, "warning icon at every size: " + warned.join(" / "));
});

test("a remote client has none of it; Host and header rules; bad presses", async () => {
  await device("/__test/scenario", { name: "client" });
  for (const p of ["/app", "/api/live", ...appBytes().assets.keys()]) eq((await fetch(BASE + p)).status, 404, p);
  const post = async (body, headers) => { const r = await fetch(BASE + "/api/app/press", { method: "POST", body: new URLSearchParams(body), headers }); return r.status + " " + await r.text(); };
  const h = { "X-Requested-With": "ComfoSense" };
  eq((await post({ b: "plus" }, h)).slice(0, 3), "404", "press on a client");
  await device("/__test/scenario", { name: "home" });
  eq((await post({ b: "plus" }, {})).slice(0, 3), "403", "no header");
  for (const bad of [{}, { b: "x" }, { b: "mode" }, { b: "mode", v: "1" }, { b: "profile", v: "3" }, { b: "profile" }]) eq(await post(bad, h), '400 {"ok":false}', JSON.stringify(bad));
  const status = (host) => new Promise((done, bad) => http.get({ port: mock.port, host: "127.0.0.1", path: "/api/live", headers: { Host: host } }, (r) => { r.resume(); done(r.statusCode); }).on("error", bad));
  eq(await status("evil.example"), 403, "another Host"); eq(await status("comfosense-bridge.local"), 200, "own name");
  eq((await (await fetch(BASE + "/api/live?lang=it")).json()).date, "19 dic 2026", "lang");
  eq((await (await fetch(BASE + "/api/live?lang=xx")).json()).lang, "de", "unknown lang: the device's");
});

// How far a screenshot is from a render, both 480 x 480: mean difference, share of
// pixels far off, both without the place of the page dots; most: the largest difference in the clock's square
const distance = (page, shot, ref, dots) => page.evaluate(async ([a, b, dots]) => {
    const px = async (s) => { const i = new Image(); i.src = "data:image/png;base64," + s; await i.decode();
      const c = new OffscreenCanvas(480, 480).getContext("2d"); c.drawImage(i, 0, 0); return c.getImageData(0, 0, 480, 480).data; };
    const p = await px(a), q = await px(b); let sum = 0, far = 0, most = 0;
    for (let i = 0; i < p.length; i += 4) {
      const x = i / 4 % 480, y = Math.floor(i / 4 / 480);
      if (x >= dots[0] && x < dots[2] && y >= dots[1] && y < dots[3]) continue;
      const e = [0, 1, 2].map((k) => Math.abs(p[i + k] - q[i + k]));
      sum += e[0] + e[1] + e[2]; if (Math.max(...e) > 64) far++;
      if (x >= 143 && x < 169 && y >= 96 && y < 122) most = Math.max(most, ...e);
    }
    return { most, mean: sum / 3 / 480 / 480, far: far / 480 / 480 * 100 };
  }, [shot.toString("base64"), ref.toString("base64"), dots]);

// The firmware's renders show the warning icon and four page dots. The app has no dots: their place is not counted
if (SHOTS) test("screenshots and their distance from the firmware's renders", async () => {
  const page = await open({ name: "home", opts: { live: { error: true } } });
  for (const [name, lang] of LANGS.flatMap((l) => [["main", l], ["performance", l]])) {
    await setLive({ lang }); await page.waitForFunction((l) => document.documentElement.lang === l, lang);
    await page.keyboard.press(name === "main" ? "ArrowLeft" : "ArrowRight"); await page.mouse.move(1, 1);
    const box = await page.locator("#fit").boundingBox();
    eq([box.width, box.height].join(), "480,480", "size");
    const shot = await page.screenshot({ path: path.join(SHOTS, `${name}-${lang}.png`), clip: box });
    const ref = fs.readFileSync(path.join(ROOT, "website", "assets", "screens", `${name}-${lang}.png`));
    const d = await distance(page, shot, ref, name === "main" ? [205, 368, 275, 388] : [398, 16, 466, 36]);
    console.log(`      ${name}-${lang}: mean difference ${d.mean.toFixed(2)} of 255, ${d.far.toFixed(2)} % of the pixels differ by more than 64 (without the place of the page dots, which only the firmware has)`);
    ok(d.mean < 6, `${name}-${lang}: far from the firmware's render`);
  }
  // MANUAL with the clock
  await page.keyboard.press("ArrowLeft"); await page.mouse.move(1, 1);
  for (const lang of LANGS) {
    await setLive({ lang, mode: "manual", mode_temp: true });
    await page.waitForFunction((l) => document.documentElement.lang === l && live.mode_temp, lang);
    const shot = await page.screenshot({ path: path.join(SHOTS, `main-temp-${lang}.png`), clip: await page.locator("#fit").boundingBox() });
    const file = path.join(SHOTS, `firmware-temp-${lang}.png`);
    if (!fs.existsSync(file)) { console.log(`      main-temp-${lang}: not compared, no ${file}`); continue; }
    const d = await distance(page, shot, fs.readFileSync(file), [205, 368, 275, 388]);
    console.log(`      main-temp-${lang}: mean difference ${d.mean.toFixed(2)} of 255, ${d.far.toFixed(2)} % of the pixels differ by more than 64; clock: at most ${d.most} of 255`);
    // Only the smoothed edges differ (up to 80); one pixel aside gives 255
    ok(d.mean < 6, `main-temp-${lang}: far from the firmware's render`); ok(d.most <= 96, `main-temp-${lang}: the clock differs from the firmware's`);
  }
});

// ---------------------------------------------------------------------------

const filter = process.argv[3] || "";
let failures = 0, passed = 0;
for (const { name, fn } of tests) {
  if (filter && !name.includes(filter)) continue;
  const t0 = Date.now();
  let error = null;
  try { await fn(); } catch (e) { error = e instanceof Fail ? e.message : e.stack; }
  if (!error && current && current.problems.length) error = current.problems.join("; ");
  if (error) { failures++; console.log(`FAIL  ${name}: ${error}`); }
  else { passed++; console.log(`ok    ${name} (${((Date.now() - t0) / 1000).toFixed(1)} s)`); }
  if (current) { await current.ctx.close().catch(() => {}); current = null; }
  await setDown(false);
}
await browser.close();
await mock.close();
console.log(`${passed} passed, ${failures} failed`);
process.exit(failures ? 1 : 0);
