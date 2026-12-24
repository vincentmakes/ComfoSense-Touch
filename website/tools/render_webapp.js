#!/usr/bin/env node
// Takes the pictures of the web app (the bridge's page /app) for the phone in
// the section #web-app of the main page (the model "webapp" of js/devices.js):
// the MAIN page, one per language of
// LANGS (js/devices.js), to assets/webapp/main-<lang>.png.
// Real screenshots, nothing retouched: the page itself (portal/app/, the bytes
// of src/portal/app_page.h) from the stand-in device
// (../portal/tools/mock_device.mjs, scenario "box": a bridge box without a
// screen, the sample values of the docs pictures), in Chromium with the
// browser's language, 390 x 844 at deviceScaleFactor 2 (780 x 1688 pixels: the
// proportion of a current phone).
// Usage: node tools/render_webapp.js [LANG ...]   (needs Playwright with
// Chromium; no argument: every language)
// Run it again after a change of portal/app/index.html, of the screen words
// the page shows (src/ui/i18n/strings.c) or of the sample values.
// Then render the stills of that model again: node tools/render_stills.js en de ...
// The PNGs are then re-compressed losslessly with Pillow when python3 has it.
const fs = require('fs');
const path = require('path');
const { pathToFileURL } = require('url');
const { execFileSync } = require('child_process');
const { chromium } = require('playwright');

const ROOT = path.resolve(__dirname, '..');
const REPO = path.resolve(ROOT, '..');
const OUT = path.join(ROOT, 'assets', 'webapp');
// The size of the phone's screen in js/devices.js (DEVICES.webapp.screen,
// PHONE_SCREEN), and check_site.py: change them together.
const WIDTH = 390, HEIGHT = 844, SCALE = 2;
const LANGS = (fs.readFileSync(path.join(ROOT, 'js', 'devices.js'), 'utf8')
  .match(/export const LANGS = \[([^\]]*)\]/) || [, ''])[1].match(/[a-z]+/g) || [];
const wanted = process.argv.slice(2).length ? process.argv.slice(2) : LANGS;
for (const l of wanted) if (!LANGS.includes(l)) { console.error('unknown language', l, '(one of', LANGS.join(' ') + ')'); process.exit(2); }

// the smallest of zlib's strategies; the pixels are compared before writing
const RECOMPRESS = `
import io, sys
from PIL import Image
for f in sys.argv[1:]:
    im = Image.open(f).convert("RGB")
    best = None
    for strategy in range(4):
        out = io.BytesIO()
        im.save(out, "PNG", optimize=True, compress_type=strategy)
        if best is None or len(out.getvalue()) < len(best):
            best = out.getvalue()
    assert Image.open(io.BytesIO(best)).tobytes() == im.tobytes()
    open(f, "wb").write(best)
`;

(async () => {
  // the header must be the build of portal/app/ (the stand-in serves its bytes)
  execFileSync('python3', [path.join(REPO, 'scripts', 'portal', 'build.py'), '--check'], { stdio: 'inherit' });
  const { startMock } = await import(pathToFileURL(path.join(REPO, 'portal', 'tools', 'mock_device.mjs')).href);
  const mock = await startMock({ name: 'box' });
  const base = `http://127.0.0.1:${mock.port}`;
  const browser = await chromium.launch();
  fs.mkdirSync(OUT, { recursive: true });
  const files = [];
  for (const lang of wanted) {
    const ctx = await browser.newContext({ viewport: { width: WIDTH, height: HEIGHT }, deviceScaleFactor: SCALE,
      locale: lang, isMobile: true, hasTouch: true, reducedMotion: 'reduce' });
    const page = await ctx.newPage();
    const problems = [];
    page.on('pageerror', (e) => problems.push('page error: ' + e.message));
    page.on('request', (r) => { if (!r.url().startsWith(base + '/')) problems.push('request to another place: ' + r.url()); });
    await page.goto(base + '/app');
    // the first values, in the language, with the page's own fonts
    await page.waitForFunction((l) => live !== null && document.documentElement.lang === l, lang, { timeout: 10000 });
    await page.evaluate(() => document.fonts.ready);
    const state = await page.evaluate(() => ({
      temperature: document.getElementById('in_t').textContent,
      fonts: [...document.fonts].every((f) => f.status === 'loaded'),
      scroll: document.documentElement.scrollHeight - window.innerHeight,
    }));
    if (!/\d/.test(state.temperature)) problems.push(`no values shown (indoor temperature "${state.temperature}")`);
    if (!state.fonts) problems.push('a font of the page is not loaded');
    if (state.scroll > 0) problems.push(`the page is ${state.scroll} px taller than the window: a taller picture is needed`);
    if (problems.length) throw new Error(`${lang}: ${problems.join('; ')}`);
    const file = path.join(OUT, `main-${lang}.png`);
    await page.screenshot({ path: file });
    files.push(file);
    await ctx.close();
  }
  await browser.close();
  await mock.close();
  try { execFileSync('python3', ['-c', RECOMPRESS, ...files], { stdio: 'inherit' }); console.log('re-compressed (lossless)'); }
  catch (e) { console.log('not re-compressed (no Pillow)'); }
  for (const f of files) console.log('wrote', path.relative(ROOT, f), fs.statSync(f).size, 'bytes');
})().catch((e) => { console.error('FAIL:', e.message || e); process.exit(1); });
