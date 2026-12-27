#!/usr/bin/env node
// Screenshots and checks of the mounting animation (#mounting of the main
// page, js/mounting.js), on the built site.
// Usage: bash build.sh && node tools/shots_mounting.js <out dir>
//   (needs Playwright with Chromium; WebGL in software)
// Serves _site/ on a local port (nothing from another host is allowed):
//   - pictures of the section at the end of every step: <lang>-<width>-<n>,
//     English and German, 1280 and 390 px wide; dark-1280-<n> (steps 1, 2, 5
//     and 7); start-1280 (as it loads), reduced-1280, still-1280, still-390;
//   - plays from start to end: the step, aria-current, the slider and the live
//     region follow, it stops at the end; nothing is drawn while it is paused
//     or off screen, and it goes on when it is back;
//   - a click on a step and Next play that step alone; a drag turns the model
//     and does not move the page; the controls by keyboard alone (focus order,
//     Space, Enter, arrows on the slider and on the model);
//   - a step plays by click, Enter and Space also while text is selected
//     elsewhere; marking a step's own text does not play it;
//   - PageUp, PageDown, Home, End and the arrows on the slider never move the
//     wrong way, from the start, middle and end of every step, with and
//     without reduced motion;
//   - the focus ring of the canvas is seen on all four sides, light and dark
//     (focus-1280-light, focus-1280-dark);
//   - step 7 shows network-first-<lang>.png, then main-<lang>.png, and
//     network-<lang>.png (a device already set up) is never asked for;
//   - reduced motion: no Play, every jump is an end pose, nothing plays;
//   - no WebGL (?viewer-fallback=1): the still, no controls, the list is text;
//     a lost context: the still, then live again;
//   - no page wider than the window at 320, 390, 768, 900, 1024, 1280, 1440 px,
//     no control outside its row.
// Fails (exit 1, one line per problem) on any of it, on a console error or
// page error, and on a request to another host.
const http = require('http');
const fs = require('fs');
const path = require('path');
const { chromium } = require('playwright');

const SITE = path.join(path.resolve(__dirname, '..'), '_site');
if (!process.argv[2]) { console.error('usage: node tools/shots_mounting.js <out dir>'); process.exit(2); }
const OUT = path.resolve(process.argv[2]);
const TYPES = { '.html': 'text/html; charset=utf-8', '.js': 'text/javascript', '.css': 'text/css', '.json': 'application/json',
  '.png': 'image/png', '.jpg': 'image/jpeg', '.jpeg': 'image/jpeg', '.svg': 'image/svg+xml', '.woff2': 'font/woff2' };

function serve() {
  const server = http.createServer((req, res) => {
    let file = path.join(SITE, path.normalize(decodeURIComponent(new URL(req.url, 'http://x').pathname)));
    if (!file.startsWith(SITE)) { res.writeHead(403); res.end(); return; }
    if (fs.existsSync(file) && fs.statSync(file).isDirectory()) file = path.join(file, 'index.html');
    if (!fs.existsSync(file)) { res.writeHead(404); res.end(); return; }
    res.writeHead(200, { 'Content-Type': TYPES[path.extname(file)] || 'application/octet-stream' });
    fs.createReadStream(file).pipe(res);
  });
  return new Promise((resolve) => server.listen(0, '127.0.0.1', () => resolve(server)));
}

const problems = [];
let checks = 0;
const check = (ok, msg) => { checks++; if (!ok) problems.push(msg); };

(async () => {
  fs.mkdirSync(OUT, { recursive: true });
  const server = await serve();
  const base = `http://127.0.0.1:${server.address().port}`;
  const browser = await chromium.launch({ args: ['--use-gl=swiftshader', '--enable-unsafe-swiftshader', '--ignore-gpu-blocklist'] });

  async function open(name, url, width, opt = {}) {
    const ctx = await browser.newContext({ viewport: { width, height: width < 600 ? 844 : 900 }, deviceScaleFactor: 1,
      reducedMotion: opt.reduced ? 'reduce' : 'no-preference', javaScriptEnabled: opt.js !== false, hasTouch: !!opt.touch });
    if (opt.dark) await ctx.addInitScript(() => { try { localStorage.setItem('comfosense-theme', 'dark'); } catch (e) {} });
    const page = await ctx.newPage();
    page.on('console', (m) => { if (m.type() === 'error') problems.push(`${name}: console error: ${m.text()}`); });
    page.on('pageerror', (e) => problems.push(`${name}: page error: ${e.message}`));
    page.on('request', (r) => {
      const u = new URL(r.url());
      if (/\/network-[a-z]{2}\.png$/.test(u.pathname)) problems.push(`${name}: asks for ${u.pathname}, the animation needs network-first`);
      if (!['127.0.0.1', 'localhost'].includes(u.hostname) && !['data:', 'blob:'].includes(u.protocol)) problems.push(`${name}: request to another host: ${r.url()}`);
    });
    // the 3D waits for a sign of a visitor (js/viewer.js): ?viewer-start=1 starts it
    // at once (with ?viewer-fallback=1 there is nothing to wait for)
    await page.goto(base + url + (url.includes('?') ? '' : '?viewer-start=1'));
    if (opt.js === false) return { ctx, page };
    await page.addStyleTag({ content: 'html { scroll-behavior: auto !important; }' });
    check(await page.evaluate(() => !window.__mounting.state().ready) , `${name}: built before the section was near`);
    await page.evaluate(() => document.getElementById('mounting').scrollIntoView());
    await page.waitForFunction(() => window.__mounting.state().ready, null, { timeout: 120000 });
    return { ctx, page };
  }
  const state = (page) => page.evaluate(() => {
    const s = window.__mounting.state();
    const li = [...document.querySelectorAll('#mounting [data-mount-step]')];
    const r = document.querySelector('.mount-range');
    return { ...s, items: li.length, current: li.findIndex((x) => x.getAttribute('aria-current') === 'step'),
      currents: li.filter((x) => x.hasAttribute('aria-current')).length,
      title: s.step >= 0 && li[s.step].querySelector('strong').textContent,
      range: r && +r.value, valuetext: r && r.getAttribute('aria-valuetext'),
      now: (document.querySelector('.mount-now') || {}).textContent, said: (document.querySelector('.mount-controls [aria-live]') || {}).textContent };
  });
  const shot = (page, name) => page.locator('#mounting').screenshot({ path: path.join(OUT, name + '.png') });
  const seekEnd = (page, i) => page.evaluate((n) => window.__mounting.seek(window.__mounting.steps[n].end - 0.001), i);
  const agree = (s, name) => check(s.current === s.step && s.currents === 1 && Math.abs(s.range - s.time) < 0.01 && s.valuetext === s.now
    && s.now.includes(s.title) && s.now.includes(String(s.step + 1)), `${name}: list, slider and text do not agree: ${JSON.stringify(s)}`);
  // the pictures on the model's screen at a time: file names, last on top
  const pictures = (page, time) => page.evaluate(async (x) => {
    await window.__mounting.seek(x);
    return (window.__mounting.state().pictures || []).map((p) => p.replace(/^.*\//, '').replace(/\?.*$/, '')).join();
  }, time);
  // the slider's keys from the start, middle and end of every step
  async function sliderKeys(page, name) {
    await page.locator('.mount-range').focus();
    const times = await page.evaluate(() => window.__mounting.steps.flatMap((s) => [s.start, (s.start + s.end) / 2, s.end - 0.001]).concat(41));
    for (const [key, dir] of [['PageUp', 1], ['ArrowRight', 1], ['ArrowUp', 1], ['End', 1], ['PageDown', -1], ['ArrowLeft', -1], ['ArrowDown', -1], ['Home', -1]]) {
      for (const from of times) {
        await page.evaluate((x) => window.__mounting.seek(x), from);
        await page.keyboard.press(key);
        const to = (await state(page)).time;
        const edge = dir > 0 ? 41 : 0;
        check((to - from) * dir >= 0 && (to !== from || Math.abs(from - edge) < 1e-6), `${name}: ${key} on the slider goes from ${from} to ${to}`);
        if (key === 'End' || key === 'Home') check(to === edge, `${name}: ${key} on the slider goes to ${to}`);
      }
    }
  }
  // the ring in the middle of each side of the focused canvas
  async function ring(page, name) {
    await page.locator('#mounting .lead a').focus();
    await page.keyboard.press('Tab');
    await page.evaluate(() => window.__mounting.frame());
    const png = (await page.locator('[data-mounting]').screenshot({ path: path.join(OUT, name + '.png') })).toString('base64');
    const r = await page.evaluate(async (data) => {
      const img = new Image();
      img.src = 'data:image/png;base64,' + data;
      await img.decode();
      const c = Object.assign(document.createElement('canvas'), { width: img.width, height: img.height }), g = c.getContext('2d');
      const px = () => [...g.getImageData(0, 0, 1, 1).data].slice(0, 3);
      g.fillStyle = getComputedStyle(document.querySelector('[data-mounting]')).getPropertyValue('--viewer-focus').trim();
      g.fillRect(0, 0, 1, 1);
      const want = px();
      g.drawImage(img, 0, 0);
      const w = img.width, h = img.height;
      const off = [[2, h >> 1], [w - 3, h >> 1], [w >> 1, 2], [w >> 1, h - 3]].map(([x, y]) => Math.max(...g.getImageData(x, y, 1, 1).data.slice(0, 3).map((n, i) => Math.abs(n - want[i]))));
      return { on: document.activeElement.className, want, off };
    }, png);
    check(r.on === 'viewer-canvas' && r.off.every((d) => d < 40), `${name}: the focus ring is not seen: ${JSON.stringify(r)}`);
  }
  // time goes by in the page: wait for a condition on the state
  const until = (page, fn, arg, ms = 60000) => page.waitForFunction(fn, arg, { timeout: ms }).then(() => true, () => false);

  // ---- every step, two languages, two widths, dark
  for (const [lang, url] of [['en', '/'], ['de', '/de/']]) {
    for (const width of [1280, 390]) {
      const name = `${lang}-${width}`;
      const { ctx, page } = await open(name, url, width);
      const s0 = await state(page);
      check(s0.live && !s0.playing && s0.step === 0 && s0.time === 0 && s0.items === 7, `${name}: starts as ${JSON.stringify(s0)}`);
      if (lang === 'en' && width === 1280) await shot(page, 'start-1280');
      for (let i = 0; i < 7; i++) {
        await seekEnd(page, i);
        const s = await state(page);
        check(s.step === i, `${name}: end of step ${i + 1} is step ${s.step + 1}`);
        agree(s, `${name} step ${i + 1}`);
        await shot(page, `${name}-${i + 1}`);
      }
      // step 7: dark, the first start, the main page
      const shown = [await pictures(page, 36), await pictures(page, 38.5), await pictures(page, 41)];
      check(shown[0] === '' && shown[1] === `network-first-${lang}.png` && shown[2].endsWith(`main-${lang}.png`), `${name}: pictures of step 7: ${shown.join(' | ')}`);
      await pictures(page, 38.5);
      await shot(page, `${name}-7-first`);
      await ctx.close();
    }
  }
  {
    const { ctx, page } = await open('dark', '/', 1280, { dark: true });
    for (const i of [0, 1, 4, 6]) { await seekEnd(page, i); await shot(page, `dark-1280-${i + 1}`); }
    await ring(page, 'focus-1280-dark');
    await ctx.close();
  }

  // ---- playing, clicks, drag
  {
    const { ctx, page } = await open('play', '/', 1280);
    const n0 = (await state(page)).frames;
    await page.waitForTimeout(400);
    check((await state(page)).frames - n0 <= 1, 'play: draws while paused');
    // through the whole time by the test API
    for (let time = 0; time <= 41; time += 0.5) {
      await page.evaluate((x) => window.__mounting.seek(x), time);
      agree(await state(page), `seek ${time}`);
    }
    // in real time over the last boundary to the end
    await page.evaluate(() => window.__mounting.seek(window.__mounting.steps[6].start - 0.5));
    await page.click('.mount-play');
    check((await state(page)).playing, 'play: Play does not play');
    check(await until(page, () => window.__mounting.state().step === 6), 'play: does not reach step 7');
    await page.waitForTimeout(60);
    let s = await state(page);
    agree(s, 'play in step 7');
    check(s.said === s.now, `play: the live region says "${s.said}"`);
    // off screen: stands still, then goes on
    await page.evaluate(() => window.scrollTo(0, 0));
    await until(page, () => !window.__mounting.state().visible);
    const a = await state(page);
    await page.waitForTimeout(400);
    const b = await state(page);
    check(b.frames === a.frames && b.time === a.time, 'play: draws while off screen');
    await page.evaluate(() => document.getElementById('mounting').scrollIntoView());
    check(await until(page, () => !window.__mounting.state().playing), 'play: does not stop at the end');
    s = await state(page);
    check(s.time === s.total && s.step === 6, `play: ends at ${s.time}, step ${s.step + 1}`);
    // Play at the end starts again
    await page.click('.mount-play');
    await until(page, () => window.__mounting.state().time > 0.05);
    check((await state(page)).step === 0, 'play: Play at the end does not start again');
    await page.click('.mount-play');
    check(!(await state(page)).playing, 'play: Pause does not pause');
    // a click on a step plays that step alone; Next the one after it
    await page.click('[data-mount-step="frame"] span');
    check(await until(page, () => window.__mounting.state().step === 5 && !window.__mounting.state().playing), 'click: step 6 does not play to its end');
    s = await state(page);
    check(s.time > 35.4 && s.time < 35.5, `click: step 6 stops at ${s.time}`);
    await page.click('.mount-next');
    check((await state(page)).step === 6 && (await state(page)).playing, 'click: Next does not play step 7');
    await page.click('.mount-play');
    await page.click('.mount-prev');
    check((await state(page)).step === 5, 'click: Previous does not go to step 6');
    await page.evaluate(() => window.__mounting.seek(10));
    // drag
    const box = await page.locator('[data-mounting]').boundingBox(), y0 = await page.evaluate(() => scrollY);
    await page.mouse.move(box.x + 200, box.y + 200); await page.mouse.down();
    await page.mouse.move(box.x + 300, box.y + 250, { steps: 4 }); await page.mouse.up();
    s = await state(page);
    check(Math.abs(s.yaw - 45) < 1 && s.pitch > 10 && (await page.evaluate(() => scrollY)) === y0, `drag: yaw ${s.yaw}, pitch ${s.pitch}`);
    // a lost context, and back
    const lost = await page.evaluate(async () => {
      const ext = window.__mounting.context().getExtension('WEBGL_lose_context');
      const seen = () => ['.viewer-still', '.mount-row', '.mount-btn'].map((q) => getComputedStyle(document.querySelector('#mounting ' + q)).visibility).join(' ');
      const wait = (ms) => new Promise((r) => setTimeout(r, ms));
      const n = () => document.querySelectorAll('.mount-steps button').length;
      ext.loseContext(); await wait(200);
      const off = seen() + ' ' + n();
      ext.restoreContext(); await wait(400);
      await window.__mounting.frame();
      return [off, seen() + ' ' + n()];
    });
    check(lost[0] === 'visible hidden hidden 0' && lost[1] === 'hidden visible visible 7', `context: ${lost}`);
    await shot(page, 'restored-1280');
    await ctx.close();
  }

  // ---- text selected
  {
    const { ctx, page } = await open('selection', '/', 1280);
    const select = (q) => page.evaluate((x) => { const s = getSelection(); s.removeAllRanges(); const r = document.createRange(); r.selectNodeContents(document.querySelector(x)); s.addRange(r); window.__mounting.seek(0); }, q);
    const plays = async (what) => { const s = await state(page); check(s.step === 4 && s.playing, `selection: ${what} does not play step 5`); };
    const li = '[data-mount-step="turn"]';
    await select('#mounting h2'); await page.click(li + ' button'); await plays('a click on the title with the heading selected');
    await select('#mounting h2'); await page.click(li + ' span'); await plays('a click on the text with the heading selected');
    for (const where of ['#mounting h2', li + ' span']) for (const key of ['Enter', 'Space']) {
      await select(where);
      await page.locator(li + ' button').focus();
      await page.keyboard.press(key);
      await plays(`${key} with ${where} selected`);
    }
    // marking the step's own text with the mouse is not a click on it
    await page.evaluate(() => { getSelection().removeAllRanges(); window.__mounting.seek(0); });
    const b = await page.locator(li + ' span').boundingBox();
    await page.mouse.move(b.x + 4, b.y + 8); await page.mouse.down();
    await page.mouse.move(b.x + 120, b.y + 8, { steps: 4 }); await page.mouse.up();
    const marked = await page.evaluate(() => String(getSelection()));
    const s = await state(page);
    check(marked && s.step === 0 && !s.playing, `selection: marking text ("${marked}") plays the step`);
    await ctx.close();
  }

  // ---- keyboard alone
  {
    const { ctx, page } = await open('keys', '/', 1280);
    await ring(page, 'focus-1280-light');
    await sliderKeys(page, 'keys');
    await page.evaluate(() => window.__mounting.seek(0));
    await page.locator('#mounting .lead a').focus();
    const order = [];
    const focused = () => page.evaluate(() => { const e = document.activeElement; return (e.className || e.parentElement.parentElement.dataset.mountStep || e.tagName) + (e.matches(':focus-visible') ? '' : ' (no visible focus)'); });
    for (let i = 0; i < 12; i++) { await page.keyboard.press('Tab'); order.push(await focused()); }
    check(order.join() === 'viewer-canvas,mount-btn mount-play,mount-btn mount-prev,mount-btn mount-next,mount-range,parts,half,plate,cable,turn,frame,start', 'keys: focus order ' + order);
    const names = await page.evaluate(() => [...document.querySelectorAll('.mount-controls button, .mount-range, #mounting canvas')].map((e) => e.getAttribute('aria-label') || e.textContent.trim()));
    check(names.length === 5 && names.every(Boolean), 'keys: a control without a name: ' + JSON.stringify(names));
    await page.locator('#mounting canvas').focus();
    await page.keyboard.press('ArrowRight'); await page.keyboard.press('ArrowDown');
    let s = await state(page);
    check(s.yaw === 15 && s.pitch === 10, `keys: the arrows turn by ${s.yaw}, ${s.pitch}`);
    await page.keyboard.press('Home');
    s = await state(page);
    check(s.yaw === 0 && s.pitch === 0, 'keys: Home does not turn back');
    await page.keyboard.press('Tab'); await page.keyboard.press('Space');
    check((await state(page)).playing, 'keys: Space on Play');
    await page.keyboard.press('Enter');
    check(!(await state(page)).playing, 'keys: Enter on Pause');
    await page.locator('.mount-range').focus();
    await page.keyboard.press('Home'); await page.keyboard.press('ArrowRight'); await page.keyboard.press('ArrowRight');
    s = await state(page);
    check(Math.abs(s.time - 2) < 0.01, `keys: two arrows on the slider: ${s.time} s`);
    await page.keyboard.press('PageDown');
    await page.keyboard.press('PageUp');
    check((await state(page)).step === 1, 'keys: PageUp on the slider');
    await page.keyboard.press('End');
    check((await state(page)).time === 41, 'keys: End on the slider');
    await page.locator('[data-mount-step="cable"] button').focus();
    await page.keyboard.press('Enter');
    s = await state(page);
    check(s.step === 3 && s.playing, 'keys: Enter on a step');
    await ctx.close();
  }

  // ---- reduced motion
  {
    const { ctx, page } = await open('reduced', '/', 1280, { reduced: true });
    check(await page.locator('.mount-play').isHidden(), 'reduced: Play is shown');
    for (let i = 1; i < 7; i++) {
      await page.click('.mount-next');
      const s = await state(page);
      const end = await page.evaluate((n) => window.__mounting.steps[n].end, i);
      check(s.step === i && !s.playing && Math.abs(s.time - end) < 0.01, `reduced: Next goes to ${s.time}, step ${s.step + 1}`);
      agree(s, `reduced step ${i + 1}`);
    }
    await page.click('.mount-prev');
    await page.click('[data-mount-step="plate"] button');
    let s = await state(page);
    check(s.step === 2 && !s.playing, 'reduced: a click on step 3');
    await page.locator('.mount-range').focus(); await page.keyboard.press('ArrowRight');
    s = await state(page);
    check(s.step === 3 && !s.playing && s.time > 24.4, `reduced: an arrow on the slider goes to ${s.time}`);
    await page.evaluate(() => window.__mounting.frame());
    await shot(page, 'reduced-1280');
    await sliderKeys(page, 'reduced');
    await ctx.close();
  }

  // ---- no WebGL, no JavaScript
  for (const width of [1280, 390]) {
    const { ctx, page } = await open('still', '/?viewer-fallback=1', width);
    const r = await page.evaluate(() => ({ live: window.__mounting.state().live, still: document.querySelector('#mounting .viewer-still').naturalWidth,
      vis: getComputedStyle(document.querySelector('#mounting .viewer-still')).visibility, controls: getComputedStyle(document.querySelector('.mount-controls')).display,
      buttons: document.querySelectorAll('#mounting button').length, current: document.querySelectorAll('#mounting [aria-current]').length }));
    check(!r.live && r.still === 1040 && r.vis === 'visible' && r.controls === 'none' && !r.buttons && !r.current, 'still: ' + JSON.stringify(r));
    await shot(page, `still-${width}`);
    await ctx.close();
  }
  {
    const { ctx, page } = await open('no JavaScript', '/', 1280, { js: false });
    check(await page.locator('[data-mount-step]').count() === 7 && await page.locator('.mount-controls').isHidden(), 'no JavaScript: the list or the controls');
    await ctx.close();
  }

  // ---- layout
  for (const [lang, url] of [['en', '/'], ['de', '/de/'], ['es', '/es/']]) {
    const { ctx, page } = await open('layout ' + lang, url, 1440);
    for (const width of [320, 390, 768, 900, 1024, 1280, 1440]) {
      await page.setViewportSize({ width, height: 900 });
      await page.waitForTimeout(80);
      const r = await page.evaluate(() => {
        const row = document.querySelector('.mount-row').getBoundingClientRect();
        const kids = [...document.querySelectorAll('.mount-row > *')].map((e) => e.getBoundingClientRect());
        const cut = [...document.querySelectorAll('.mount-btn')].filter((e) => e.scrollWidth > e.clientWidth + 1).length;
        return { page: document.documentElement.scrollWidth - innerWidth, out: kids.some((k) => k.right > row.right + 1 || k.top < row.top - 1 || k.bottom > row.bottom + 1), cut, range: kids[3].width };
      });
      check(r.page <= 0 && !r.out && !r.cut && r.range > 60, `layout ${lang} ${width}: ${JSON.stringify(r)}`);
    }
    await ctx.close();
  }

  await browser.close();
  server.close();
  for (const p of problems) console.log('FAIL ' + p);
  console.log(`shots_mounting: ${problems.length ? problems.length + ' problem(s)' : 'ok'}, ${checks} checks, pictures in ${OUT}`);
  process.exit(problems.length ? 1 : 0);
})().catch((e) => { console.error(e); process.exit(1); });
