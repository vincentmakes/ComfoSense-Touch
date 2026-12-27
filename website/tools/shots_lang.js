#!/usr/bin/env node
// Screenshots and checks of the main page in one language, on the built site.
// Usage: bash build.sh && node tools/shots_lang.js <lang> <out dir>
//        node tools/shots_lang.js install <out dir>   (the install page's bar)
//   (needs Playwright with Chromium; <lang> en for the English page /)
// Serves _site/ on a local port (nothing from another host is allowed) and,
// for the page /<lang>/ (/ for en), at deviceScaleFactor 2:
//   - the top bar at BAR_WIDTHS (320 to 1440 px): every part the layout
//     table (barLayout()) puts in the bar is visible there, nothing else
//     is; with the menu open every part of the menu is visible under the
//     bar, the bar's parts stay in the bar, no part shows in both;
//     no visible part ends outside the window, the bar
//     is one row, the page has no horizontal scroll bar, the open menu and
//     the open language list stay inside the window, opening one closes
//     the other; pictures bar-<width>, menu-<width> and lang-<width> (open
//     menu, open language list: 390, 768, 1024); prints where the bar's
//     last part ends and the width the bar needs (parts packed) at 720,
//     744, 860 and 1200 px;
//   - with "install" instead of a language: the same bar check on
//     /install/ (no language button there; the 404 of firmware/manifest.json
//     of a site built without firmware is not an error), nothing else;
//   - the 3D waits for a visitor: at load the hero is its still with the
//     markers and no canvas on the page (picture hero-waiting-1440), a mouse
//     move starts the model; the checks after it open the page with
//     ?viewer-start=1 (the model at once);
//   - writes the pictures to <out dir>: hero-1440, page-1440 (full page),
//     screens-markers-1440 (Screens section with the numbered markers),
//     hero-markers-<page>-1440 (hero viewer with the named markers, the
//     picture as wide as the viewer and every label),
//     devices-1440, webapp-1440 (the web app: the viewer with bridge box and phone),
//     phone-webapp-390, features-1440 (every reveal-on-scroll card shown),
//     faq-1440 (all questions open), about-1440 (the author), bar-1081,
//     phone-hero-390, phone-menu-390 (phone menu open), phone-about-390,
//     footer-1440, and dark-* versions of hero, web app, FAQ and About;
//   - fails (exit 1, one line per problem) on: a console error or page
//     error, a request to another host, not exactly one <h1>, <html lang>
//     not the language, a page wider than the window (1440, 1280, 1200,
//     1081, 901, 900, 768, 390, 320 px, light and dark), a text cut by its box (an element with overflow hidden whose
//     text is wider than it), a marker name of the hero viewer cut or shown
//     as a number only where the English page shows it (every page of the
//     hero viewer; on the English page itself only the cut check), the hero and
//     Screens viewers not showing the screen in the language (texture or
//     still), the spoken hint of BOOST (device demo) not from the page's
//     table, the author's photo in the About section not loaded (500 px),
//     the web app's viewer (bridge box and phone) not with the still of the
//     language, that still not loaded, the phone of the drawn model not
//     showing the language's picture, or a part of the section wider than
//     its column (at every width of the layout check).
// Without WebGL the viewers show their stills: the checks of the drawn
// screen are then made on the still's address.
const http = require('http');
const fs = require('fs');
const path = require('path');
const { chromium } = require('playwright');

const ROOT = path.resolve(__dirname, '..');
const SITE = path.join(ROOT, '_site');
const [lang, outArg] = process.argv.slice(2);
const LANGS = (fs.readFileSync(path.join(ROOT, 'js', 'devices.js'), 'utf8')
  .match(/export const LANGS = \[([^\]]*)\]/) || [, ''])[1].match(/[a-z]+/g) || [];
const INSTALL = lang === 'install';
if (!lang || !outArg || !(LANGS.includes(lang) || INSTALL)) {
  console.error('usage: node tools/shots_lang.js <lang|install> <out dir>   (lang: ' + LANGS.join(' ') + ')');
  process.exit(2);
}
const OUT = path.resolve(outArg);
const PAGE = INSTALL ? '/install/' : lang === 'en' ? '/' : `/${lang}/`;
const BAR_WIDTHS = [320, 360, 375, 390, 430, 744, 768, 820, 834, 860, 1024, 1180, 1200, 1280, 1440];
const BAR_PICTURES = [390, 768, 1024];       // open menu and open language list
const BAR_REPORT = [720, 744, 860, 1200];    // widths printed (checked too)
const TYPES = { '.html': 'text/html; charset=utf-8', '.js': 'text/javascript', '.css': 'text/css', '.json': 'application/json',
  '.png': 'image/png', '.jpg': 'image/jpeg', '.webp': 'image/webp', '.svg': 'image/svg+xml', '.woff2': 'font/woff2', '.xml': 'application/xml' };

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
const fail = (msg) => problems.push(msg);

async function newPage(browser, base, width, height, scheme, extra = {}) {
  const ctx = await browser.newContext({ viewport: { width, height }, deviceScaleFactor: 2, colorScheme: scheme, ...extra });
  // the page's own theme switch: light unless 'dark' is stored
  if (scheme === 'dark') await ctx.addInitScript(() => { try { localStorage.setItem('comfosense-theme', 'dark'); } catch (e) {} });
  const page = await ctx.newPage();
  page.on('console', (m) => {
    if (m.type() !== 'error') return;
    // the install page asks for firmware/manifest.json: 404 on a site built without firmware
    if (INSTALL && /\/firmware\/manifest(-update)?\.json$/.test((m.location() || {}).url || '')) return;
    fail(`${width}px ${scheme}: console error: ${m.text()}`);
  });
  page.on('pageerror', (e) => fail(`${width}px ${scheme}: page error: ${e.message}`));
  page.on('request', (r) => {
    const u = new URL(r.url());
    if (!['127.0.0.1', 'localhost'].includes(u.hostname) && !u.protocol.startsWith('data')) fail(`${width}px: request to another host: ${r.url()}`);
  });
  return { ctx, page };
}

async function settle(page) {
  await page.evaluate(async () => {
    await document.fonts.ready;
    // every viewer ready (still or model)
    const ids = Object.keys(window.__viewers || {});
    for (let i = 0; i < 400; i++) {
      if (ids.every((id) => { const s = window.__viewers[id].state(); return s.ready || !s.visible; })) break;
      await new Promise((r) => setTimeout(r, 50));
    }
  });
}

// every reveal-on-scroll element shown, as js/main.js does when it scrolls
// into view (class visible), with the transition skipped: the pictures show
// the cards, and the text check covers them
async function revealAll(page) {
  await page.evaluate(async () => {
    const st = document.createElement('style');
    st.textContent = '.fade-in, .fade-in > * { transition: none !important; }';
    document.head.append(st);
    document.querySelectorAll('.fade-in').forEach((el) => el.classList.add('visible'));
    await new Promise((r) => requestAnimationFrame(() => requestAnimationFrame(r)));
  });
}

// The top bar's parts and where each one is at a width (css/shell.css):
// 'bar', 'menu' (behind the menu button) or 'none' (not shown at all).
const PARTS = {
  logo: '.nav-logo',
  sections: '.nav-sections .nav-link',
  docs: '.nav-actions > a.nav-utility:nth-of-type(1)',
  github: '.nav-actions > a.nav-utility:nth-of-type(2)',
  install: '.nav-actions > .nav-cta',
  theme: '#theme-toggle',
  lang: '.lang-menu > summary',
  toggle: '#nav-toggle',
};
function barLayout(width) {
  const at = (bar, menu) => Object.fromEntries(Object.keys(PARTS).map((k) =>
    [k, bar.includes(k) ? 'bar' : menu.includes(k) ? 'menu' : 'none']));
  if (width >= 1200) return at(['logo', 'sections', 'docs', 'github', 'install', 'theme', 'lang'], []);
  if (width >= 720) return at(['logo', 'docs', 'github', 'install', 'theme', 'lang', 'toggle'], ['sections']);
  return at(['logo', 'lang', 'toggle'], ['sections', 'docs', 'github', 'install', 'theme']);
}

// state of every part: visible or not, its box; and the window
function barState(page) {
  return page.evaluate((parts) => {
    const vw = document.documentElement.clientWidth, vh = window.innerHeight;
    const bar = document.querySelector('.nav-inner').getBoundingClientRect();
    const out = { vw, vh, barTop: bar.top, barBottom: bar.bottom, scroll: document.documentElement.scrollWidth - vw, parts: {} };
    for (const [k, sel] of Object.entries(parts)) {
      out.parts[k] = [...document.querySelectorAll(sel)].map((el) => {
        const b = el.getBoundingClientRect();
        const shown = b.width > 0 && b.height > 0 && el.checkVisibility({ visibilityProperty: true, opacityProperty: true });
        return { shown, left: b.left, right: b.right, top: b.top, bottom: b.bottom, mid: (b.top + b.bottom) / 2,
          name: (el.getAttribute('aria-label') || el.textContent.replace(/\s+/g, ' ').trim()).slice(0, 30) };
      });
    }
    const box = (q) => { const el = document.querySelector(q); if (!el) return null; const b = el.getBoundingClientRect();
      return b.width > 0 && b.height > 0 ? { left: b.left, right: b.right, top: b.top, bottom: b.bottom } : null; };
    out.menuBox = box('#nav-links.open .nav-sections') && getComputedStyle(document.querySelector('.nav-sections')).position === 'absolute'
      ? box('.nav-sections') : box('#nav-links.open');
    out.langList = document.querySelector('.lang-menu[open]') ? box('.lang-menu[open] .lang-list') : null;
    out.menuOpen = !!document.querySelector('#nav-links.open');
    out.langOpen = !!document.querySelector('.lang-menu[open]');
    return out;
  }, PARTS);
}

const inWindow = (b, s) => b.left >= -0.5 && b.right <= s.vw + 0.5 && b.bottom <= s.vh + 0.5;

// one width: closed bar, open menu, open language list
async function barMatrix(browser, base, width) {
  const label = `${width}px top bar`;
  const { ctx, page } = await newPage(browser, base, width, 900, 'light', width < 720 ? { isMobile: true, hasTouch: true } : {});
  await page.goto(base + PAGE + (INSTALL ? '' : '?viewer-fallback=1'));
  await page.evaluate(() => document.fonts.ready);
  const want = barLayout(width);
  const hasLang = await page.locator('.lang-menu').count() > 0;
  if (INSTALL && hasLang) fail(`${label}: the install page has a language menu`);
  if (!INSTALL && !hasLang) fail(`${label}: no language menu`);
  const expect = (k) => (k === 'lang' && !hasLang ? 'none' : want[k]);
  const name = (k, p) => `${k} "${p.name}"`;
  // a click as a reader makes it; a button that cannot be clicked (outside
  // the window, covered) is a problem, then it is clicked from the page
  const press = async (sel) => {
    try { await page.click(sel, { timeout: 3000 }); } catch (e) {
      fail(`${label}: ${sel} cannot be clicked (${e.message.split('\n')[0]})`);
      await page.evaluate((q) => document.querySelector(q).click(), sel);
    }
    await page.waitForTimeout(50);
  };

  // closed
  let s = await barState(page);
  if (s.scroll > 0) fail(`${label}: the page scrolls sideways (${s.scroll} px)`);
  const mids = [];
  for (const k of Object.keys(PARTS)) {
    for (const p of s.parts[k]) {
      if (p.shown && (p.left < -0.5 || p.right > s.vw + 0.5)) fail(`${label}: ${name(k, p)} spans ${Math.round(p.left)}..${Math.round(p.right)} px, the window is ${s.vw} px`);
      if (expect(k) === 'bar') {
        if (!p.shown || p.top < s.barTop - 0.5 || p.bottom > s.barBottom + 0.5) fail(`${label}: ${name(k, p)} is not visible in the bar`);
        else mids.push(p.mid);
      } else if (p.shown) fail(`${label}: ${name(k, p)} is visible with the menu closed, the layout puts it ${expect(k) === 'menu' ? 'in the menu' : 'nowhere'}`);
    }
  }
  if (mids.length && Math.max(...mids) - Math.min(...mids) > 6) fail(`${label}: the bar is not on one row`);
  if (BAR_REPORT.includes(width) || width === BAR_WIDTHS[0]) {
    const shown = Object.keys(PARTS).flatMap((k) => s.parts[k].filter((p) => p.shown));
    const right = Math.max(...shown.map((p) => p.right));
    // the parts packed (no free space before the actions, the language button)
    const packed = await page.evaluate(() => {
      const st = document.createElement('style');
      st.textContent = '.nav-actions, .lang-menu { margin-left: 0 !important; } .nav-links { flex: none !important; }';
      document.head.append(st);
      const inner = document.querySelector('.nav-inner');
      const els = [...inner.querySelectorAll('.nav-logo, .nav-links > * > *, .lang-menu > summary, #nav-toggle')]
        .filter((el) => { const b = el.getBoundingClientRect(); return b.width > 0 && b.height > 0 && b.top < 64 && el.checkVisibility(); });
      const r = Math.max(...els.map((el) => el.getBoundingClientRect().right));
      const pad = parseFloat(getComputedStyle(inner).paddingRight);
      st.remove();
      return { right: r, need: r + pad };
    });
    console.log(`${PAGE} ${width}px: bar's last part ends at ${Math.round(right)} px; packed it ends at ${Math.round(packed.right)} px, the bar needs ${Math.round(packed.need)} px`);
  }
  await page.screenshot({ path: path.join(OUT, `bar-${width}.png`), clip: { x: 0, y: 0, width, height: 64 } });

  // menu open
  if (want.toggle === 'bar') {
    await press('#nav-toggle');
    s = await barState(page);
    if (!s.menuOpen) fail(`${label}: the menu button does not open the menu`);
    for (const k of Object.keys(PARTS)) {
      for (const p of s.parts[k]) {
        const where = expect(k);
        if (where === 'bar' && !(p.shown && p.top >= s.barTop - 0.5 && p.bottom <= s.barBottom + 0.5)) fail(`${label}, menu open: ${name(k, p)} is not visible in the bar`);
        if (where === 'menu' && !(p.shown && p.top >= s.barBottom - 0.5)) fail(`${label}, menu open: ${name(k, p)} is not visible in the menu`);
        if (where === 'none' && p.shown) fail(`${label}, menu open: ${name(k, p)} is visible, the layout puts it nowhere`);
        if (p.shown && (p.left < -0.5 || p.right > s.vw + 0.5)) fail(`${label}, menu open: ${name(k, p)} spans ${Math.round(p.left)}..${Math.round(p.right)} px, the window is ${s.vw} px`);
      }
    }
    if (!s.menuBox) fail(`${label}, menu open: no menu box`);
    else if (!inWindow(s.menuBox, s)) fail(`${label}, menu open: the menu (${Math.round(s.menuBox.left)}..${Math.round(s.menuBox.right)} x ${Math.round(s.menuBox.top)}..${Math.round(s.menuBox.bottom)}) leaves the window`);
    if (BAR_PICTURES.includes(width)) await page.screenshot({ path: path.join(OUT, `menu-${width}.png`) });
    if (hasLang) {
      await press('.lang-menu > summary');
      s = await barState(page);
      if (s.menuOpen) fail(`${label}: opening the language list leaves the menu open`);
    } else {
      await page.keyboard.press('Escape');
    }
  } else if (hasLang) {
    await press('.lang-menu > summary');
  }

  // language list open
  if (hasLang) {
    s = await barState(page);
    if (!s.langOpen || !s.langList) fail(`${label}: the language list does not open`);
    else if (!inWindow(s.langList, s)) fail(`${label}: the open language list (${Math.round(s.langList.left)}..${Math.round(s.langList.right)} px) leaves the window`);
    if (BAR_PICTURES.includes(width)) await page.screenshot({ path: path.join(OUT, `lang-${width}.png`), clip: { x: 0, y: 0, width, height: 420 } });
    if (want.toggle === 'bar') {
      await press('#nav-toggle');
      s = await barState(page);
      if (s.langOpen) fail(`${label}: opening the menu leaves the language list open`);
    }
  }
  await ctx.close();
}

// text cut by its box, page wider than the window
async function layoutChecks(page, label) {
  const r = await page.evaluate(() => {
    const out = { wide: document.documentElement.scrollWidth - window.innerWidth, cut: [] };
    for (const el of document.querySelectorAll('body *')) {
      if (!el.offsetParent || el.closest('.viewer, svg, .sr-only, .skip-link, code')) continue;
      const cs = getComputedStyle(el);
      if (!['hidden', 'clip'].includes(cs.overflowX) && cs.textOverflow !== 'ellipsis') continue;
      if (!el.textContent.trim()) continue;
      if (el.scrollWidth > el.clientWidth + 1) out.cut.push(`${el.tagName.toLowerCase()}.${[...el.classList].join('.')}: "${el.textContent.trim().slice(0, 40)}"`);
    }
    return out;
  });
  if (r.wide > 0) fail(`${label}: page ${r.wide}px wider than the window`);
  for (const c of r.cut) fail(`${label}: text cut: ${c}`);
}

(async () => {
  fs.mkdirSync(OUT, { recursive: true });
  const server = await serve();
  const base = `http://127.0.0.1:${server.address().port}`;
  let browser = await chromium.launch();
  {
    const probe = await browser.newPage();
    const gl = await probe.evaluate(() => !!document.createElement('canvas').getContext('webgl2'));
    await probe.close();
    if (!gl) {
      await browser.close();
      browser = await chromium.launch({ args: ['--use-gl=angle', '--use-angle=swiftshader', '--enable-unsafe-swiftshader'] });
    }
  }
  const shot = (page, name, opts) => page.screenshot({ path: path.join(OUT, name + '.png'), ...opts });

  // ---------- top bar at every width
  for (const width of [...new Set([...BAR_WIDTHS, ...BAR_REPORT])].sort((x, y) => x - y)) await barMatrix(browser, base, width);
  if (INSTALL) {
    for (const scheme of ['light', 'dark']) {
      const { ctx, page } = await newPage(browser, base, 390, 900, scheme, { isMobile: true, hasTouch: true });
      await page.goto(base + PAGE);
      await page.evaluate(() => document.fonts.ready);
      await layoutChecks(page, `install 390px ${scheme}`);
      await ctx.close();
    }
  }

  // box of an element in page coordinates (for a full-page clip)
  // (scrolled to the top first: the sticky top bar would cover the section)
  // a viewer and every marker of it (labels stick out of the viewer), in page
  // coordinates, with a margin of 12 px
  const markerClip = (page, sel) => page.evaluate((q) => {
    const boxes = [document.querySelector(q), ...document.querySelectorAll(q + ' .viewer-marker')]
      .map((e) => e.getBoundingClientRect()).filter((b) => b.width > 0 && b.height > 0);
    const m = 12, sx = window.scrollX, sy = window.scrollY;
    const x0 = Math.max(0, Math.min(...boxes.map((b) => b.left)) - m + sx);
    const y0 = Math.max(0, Math.min(...boxes.map((b) => b.top)) - m + sy);
    const x1 = Math.min(document.documentElement.scrollWidth, Math.max(...boxes.map((b) => b.right)) + m + sx);
    const y1 = Math.max(...boxes.map((b) => b.bottom)) + m + sy;
    return { x: x0, y: y0, width: x1 - x0, height: y1 - y0 };
  }, sel);
  const pageBox = (page, sel) => page.evaluate((q) => {
    window.scrollTo(0, 0);
    const r = document.querySelector(q).getBoundingClientRect();
    return { x: r.left + window.scrollX, y: r.top + window.scrollY, width: r.width, height: r.height };
  }, sel);
  // the About section (the author): its photo loaded (lazy, so scrolled to first), then the picture
  const aboutShot = async (page, name) => {
    await page.locator('#about').scrollIntoViewIfNeeded();
    const photo = await page.evaluate(async () => {
      const img = document.querySelector('#about img.about-photo');
      if (!img) return 0;
      for (let i = 0; i < 100 && !(img.complete && img.naturalWidth); i++) await new Promise((r) => setTimeout(r, 50));
      return img.naturalWidth;
    });
    if (photo !== 500) fail(`${name}: the author's photo in #about is not loaded (natural width ${photo}, expected 500)`);
    await shot(page, name, { clip: await pageBox(page, '#about'), fullPage: true });
  };

  // the web app section: the viewer ready, its still loaded, still and phone
  // in the language, nothing sticks out of the stage or the window
  const webappCheck = async (page, label) => {
    await page.locator('#web-app').scrollIntoViewIfNeeded();
    const r = await page.evaluate(async () => {
      const still = document.querySelector('#web-app .viewer-still'), v = window.__viewers['webapp-viewer'];
      still.loading = 'eager';
      for (let i = 0; i < 400 && !(still.complete && still.naturalWidth && v.state().ready); i++) await new Promise((f) => setTimeout(f, 50));
      const st = v.state();
      const stage = document.querySelector('#web-app .webapp-stage').getBoundingClientRect();
      const out = [];
      for (const el of document.querySelectorAll('#web-app .webapp-stage *')) {
        const b = el.getBoundingClientRect();
        if (!b.width) continue;   // the empty marker layer (hidden)
        if (b.left < stage.left || b.right > stage.right || b.top < stage.top || b.bottom > stage.bottom) out.push('.' + (el.className || el.tagName));
      }
      for (const el of document.querySelectorAll('#web-app *')) {
        const b = el.getBoundingClientRect();
        if (b.left < 0 || b.right > document.documentElement.clientWidth + 0.5) out.push(el.className || el.tagName);
      }
      const el = document.getElementById('webapp-viewer');
      return { out, ready: st.ready, live: st.live, lang: st.lang, shown: v.demo().shownLang, device: el.dataset.device,
        size: `${still.naturalWidth}x${still.naturalHeight}`, src: new URL(still.src).pathname };
    });
    const want = `/assets/stills/webapp-main${lang === 'en' ? '' : '-' + lang}.png`;
    if (!r.ready || r.device !== 'webapp') fail(`${label}: #webapp-viewer (device ${r.device}) is not ready`);
    if (r.size !== '1040x1560') fail(`${label}: the still in #web-app is ${r.size}, expected 1040x1560`);
    if (r.src !== want) fail(`${label}: the still in #web-app is ${r.src}, expected ${want}`);
    if (r.lang !== lang || (r.live && r.shown !== lang)) fail(`${label}: the phone in #web-app is in ${r.live ? r.shown : r.lang}, expected ${lang}`);
    if (r.out.length) fail(`${label}: #web-app: outside the stage or the window: ${[...new Set(r.out)].join(', ')}`);
  };

  // ---------- desktop, light
  if (!INSTALL) {
    // The 3D waits for a sign of a visitor (js/viewer.js, visitorHere): at
    // load the hero is its still with the markers and no canvas; a mouse move
    // starts the model
    {
      const { ctx, page } = await newPage(browser, base, 1440, 900, 'light');
      await page.goto(base + PAGE);
      await page.evaluate(() => document.fonts.ready);
      await page.waitForTimeout(1500);
      const hero = () => page.evaluate(() => {
        const el = document.getElementById('hero-viewer'), s = window.__viewers['hero-viewer'].state();
        const img = el.querySelector('.viewer-still');
        return { live: s.live, canvas: document.querySelectorAll('canvas').length, markers: el.querySelectorAll('.viewer-marker').length,
          still: img.complete && img.naturalWidth > 0 && getComputedStyle(img).visibility === 'visible' };
      });
      const before = await hero();
      if (before.live || before.canvas) fail(`the 3D started without a visitor (live ${before.live}, ${before.canvas} canvas)`);
      if (!before.still || !before.markers) fail(`before the 3D starts: still shown ${before.still}, ${before.markers} markers`);
      await shot(page, 'hero-waiting-1440');
      await page.mouse.move(400, 400); await page.mouse.move(420, 410);
      const started = await page.waitForFunction(() => window.__viewers['hero-viewer'].state().ready, null, { timeout: 120000 }).then(() => true, () => false);
      const after = await hero();
      if (!started || !after.live) fail('the 3D did not start after a mouse move');
      await ctx.close();
    }
    const { ctx, page } = await newPage(browser, base, 1440, 900, 'light');
    await page.goto(base + PAGE + '?viewer-start=1');   // the model at once: the checks below wait for it
    await settle(page);
    await revealAll(page);
    const info = await page.evaluate(() => ({ h1: document.querySelectorAll('h1').length, lang: document.documentElement.lang }));
    if (info.h1 !== 1) fail(`${info.h1} <h1> elements`);
    if (info.lang !== lang) fail(`<html lang="${info.lang}">, expected ${lang}`);
    await shot(page, 'hero-1440', { clip: { x: 0, y: 0, width: 1440, height: 900 } });

    // the screen in the language: hero and Screens viewers (texture, or the still)
    for (const id of ['hero-viewer', 'screens-viewer']) {
      await page.locator('#' + id).scrollIntoViewIfNeeded();
      await settle(page);
      const s = await page.evaluate((vid) => {
        const v = window.__viewers[vid], st = v.state();
        const img = document.querySelector('#' + vid + ' .viewer-still');
        return { live: st.live, lang: st.lang, still: img && img.getAttribute('src') };
      }, id);
      if (s.lang !== lang) fail(`#${id}: data-lang ${s.lang}, expected ${lang}`);
      const want = lang === 'en' ? /wall-main\.png/ : new RegExp(`wall-main-${lang}\\.png`);
      if (!want.test(s.still || '')) fail(`#${id}: still ${s.still}, expected the ${lang} still`);
      if (s.live) {
        const shown = await page.evaluate((vid) => new Promise((r) => {
          const f = () => { const d = window.__viewers[vid].demo(); if (d.shownLang) r(d.shownLang); else setTimeout(f, 50); };
          setTimeout(() => r(null), 8000); f();
        }), id);
        if (shown !== lang) fail(`#${id}: the drawn screen is ${shown}, expected ${lang}`);
      }
    }

    // markers of the hero viewer (named pills) on every page: none cut, and
    // a name shown in English is shown here too (a marker with too little
    // room shows its number only, by design: the same on the English page)
    const probe = async (pg) => {
      const out = {};
      for (const p of ['main', 'performance', 'settings', 'network']) {
        await pg.evaluate((name) => { document.getElementById('hero-viewer').dataset.page = name; window.__viewers['hero-viewer'].setYaw(20); }, p);
        await pg.waitForTimeout(400);
        await pg.evaluate(() => window.__viewers['hero-viewer'].frame());
        out[p] = await pg.evaluate(() => [...document.querySelectorAll('#hero-viewer .viewer-marker')].map((b) => {
          const t = b.querySelector('.viewer-marker-title'), box = document.getElementById('hero-viewer').getBoundingClientRect();
          const bare = b.classList.contains('is-bare');
          const r = (bare || !t ? b : t).getBoundingClientRect();
          return { id: b.dataset.feature, name: b.getAttribute('aria-label'), bare, away: b.style.opacity === '0',
            cut: !bare && !!t && t.scrollWidth > t.clientWidth + 1, out: r.left < box.left - 1 || r.right > box.right + 1 };
        }));
      }
      await pg.evaluate(() => { document.getElementById('hero-viewer').dataset.page = 'main'; });
      return out;
    };
    await page.locator('#hero-viewer').scrollIntoViewIfNeeded();
    const marks = await probe(page);
    let english = null;
    if (lang !== 'en') {
      const en = await newPage(browser, base, 1440, 900, 'light');
      await en.page.goto(base + '/?viewer-start=1');
      await settle(en.page);
      await en.page.locator('#hero-viewer').scrollIntoViewIfNeeded();
      english = await probe(en.page);
      await en.ctx.close();
    }
    for (const [p, list] of Object.entries(marks)) {
      for (const x of list) {
        if (x.away) continue;
        const e = english && english[p].find((m) => m.id === x.id);
        if (x.bare && english && e && !e.bare) fail(`hero markers, ${p} page: "${x.name}" shows its number only, the English page shows its name`);
        if (x.cut || x.out) fail(`hero markers, ${p} page: "${x.name}" is cut or outside the viewer`);
      }
    }
    for (const p of ['main', 'performance', 'settings', 'network']) {
      await page.evaluate((name) => { document.getElementById('hero-viewer').dataset.page = name; window.__viewers['hero-viewer'].setYaw(20); }, p);
      await page.waitForTimeout(400);
      await page.evaluate(() => window.__viewers['hero-viewer'].frame());
      await shot(page, `hero-markers-${p}-1440`, { clip: await markerClip(page, '#hero-viewer'), fullPage: true });
    }
    await page.evaluate(() => { document.getElementById('hero-viewer').dataset.page = 'main'; });

    // Screens section with the numbered markers
    await page.locator('#screens').scrollIntoViewIfNeeded();
    await settle(page);
    await shot(page, 'screens-markers-1440', { clip: await pageBox(page, '#screens'), fullPage: true });
    await shot(page, 'devices-1440', { clip: await pageBox(page, '#devices'), fullPage: true });
    await webappCheck(page, '1440px light');
    await shot(page, 'webapp-1440', { clip: await pageBox(page, '#web-app'), fullPage: true });
    await shot(page, 'features-1440', { clip: await pageBox(page, '#features'), fullPage: true });

    // spoken hint of BOOST on the hero screen (device demo, needs WebGL):
    // a click on the BOOST button, found through the test API
    const live = await page.evaluate(() => window.__viewers['hero-viewer'].state().live);
    if (live) {
      await page.locator('#hero-viewer').scrollIntoViewIfNeeded();
      await page.evaluate(() => window.__viewers['hero-viewer'].setYaw(0));
      await page.evaluate(() => window.__viewers['hero-viewer'].frame());
      await page.locator('#hero-viewer canvas').focus();   // loads the demo
      const at = await page.evaluate(async () => {
        const v = window.__viewers['hero-viewer'];
        for (let i = 0; i < 200 && !v.sim; i++) await new Promise((r) => setTimeout(r, 50));
        if (!v.sim) return null;
        const sim = await (await fetch(location.origin + '/assets/sim/sim.json')).json();
        const [x, y, w, h] = sim.hit.main.boost;
        return v.screenToClient(x + w / 2, y + h / 2);
      });
      if (!at) fail('device demo did not load');
      else {
        await page.mouse.click(at.x, at.y);
        // the text comes with the next frame: up to 5 s on a busy machine (software WebGL)
        await page.waitForFunction(() => [...document.querySelectorAll('#hero-viewer [aria-live]')].some((e) => e.textContent.trim()),
          null, { timeout: 5000 }).catch(() => {});
        const said = await page.evaluate(() => {
          const text = [...document.querySelectorAll('#hero-viewer [aria-live]')].map((e) => e.textContent).join(' ').trim();
          const table = document.getElementById('i18n');
          return { text, want: table ? JSON.parse(table.textContent)['sim.boost'] : 'Boost, {min} minutes' };
        });
        const esc = said.want.replace(/[.*+?^$()|[\]\\]/g, '\\$&').replace('{min}', '\\d+');
        if (!new RegExp('^' + esc + '$').test(said.text)) fail(`spoken hint after BOOST: "${said.text}", expected "${said.want}"`);
        else console.log(`spoken hint after BOOST: "${said.text}"`);
      }
    }

    // FAQ: every question open
    await page.evaluate(() => document.querySelectorAll('[data-faq] details').forEach((d) => { d.open = true; }));
    await shot(page, 'faq-1440', { clip: await pageBox(page, '#alternative'), fullPage: true });
    await aboutShot(page, 'about-1440');
    await shot(page, 'footer-1440', { clip: await pageBox(page, 'footer'), fullPage: true });
    await page.evaluate(() => document.querySelectorAll('[data-faq] details').forEach((d, i) => { d.open = i === 0; }));
    await page.evaluate(() => window.scrollTo(0, 0));
    await shot(page, 'page-1440', { fullPage: true });
    await layoutChecks(page, '1440px light');
    await ctx.close();
  }

  // ---------- top bar and layout at every width, light and dark
  for (const width of INSTALL ? [] : [1440, 1280, 1200, 1081, 901, 900, 768, 390, 320]) {
    for (const scheme of ['light', 'dark']) {
      const { ctx, page } = await newPage(browser, base, width, 900, scheme, width <= 390 ? { isMobile: true, hasTouch: true } : {});
      await page.goto(base + PAGE + '?viewer-fallback=1');
      await settle(page);
      await revealAll(page);
      await webappCheck(page, `${width}px ${scheme}`);
      if (scheme === 'dark' && width === 1440) await shot(page, 'dark-webapp-1440', { clip: await pageBox(page, '#web-app'), fullPage: true });
      if (scheme === 'light' && width === 390) await shot(page, 'phone-webapp-390', { clip: await pageBox(page, '#web-app'), fullPage: true });
      await page.evaluate(() => window.scrollTo(0, 0));
      if (scheme === 'light' && width === 1081) await shot(page, `bar-${width}`, { clip: { x: 0, y: 0, width, height: 64 } });
      if (scheme === 'dark' && width === 1440) {
        await shot(page, 'dark-hero-1440', { clip: { x: 0, y: 0, width, height: 900 } });
        await page.locator('#alternative').scrollIntoViewIfNeeded();
        await shot(page, 'dark-faq-1440', { clip: await pageBox(page, '#alternative'), fullPage: true });
        await aboutShot(page, 'dark-about-1440');
      }
      if (width === 390 && scheme === 'light') {
        await shot(page, 'phone-hero-390', { clip: { x: 0, y: 0, width, height: 900 } });
        await page.click('#nav-toggle');
        await page.waitForTimeout(100);
        await shot(page, 'phone-menu-390', { clip: { x: 0, y: 0, width, height: 900 } });
        await page.keyboard.press('Escape');
        await aboutShot(page, 'phone-about-390');
      }
      await page.evaluate(() => document.querySelectorAll('[data-faq] details').forEach((d) => { d.open = true; }));
      await layoutChecks(page, `${width}px ${scheme}`);
      await ctx.close();
    }
  }

  await browser.close();
  server.close();
  if (problems.length) {
    console.error(`shots_lang ${lang}: ${problems.length} problem(s):`);
    for (const p of [...new Set(problems)]) console.error('  ' + p);
    process.exit(1);
  }
  console.log(`shots_lang ${lang}: ok, pictures in ${OUT}`);
})().catch((e) => { console.error(e); process.exit(1); });
