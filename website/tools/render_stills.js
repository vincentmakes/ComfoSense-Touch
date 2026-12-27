#!/usr/bin/env node
// Renders the still pictures of the viewers (used without WebGL and before the
// 3D model is loaded): each device at the viewer's start camera, 1040 x 1040,
// transparent background, to assets/stills/<name>.png (the bridge box with
// the phone is taller: 1040 x 1560, its aspect ratio in css/viewer.css).
// Usage: node tools/render_stills.js [LANG ...]   (needs Playwright with Chromium)
//   no argument or en: the seven English stills and the one of the mounting
//   animation, the same for every language (<name>.png)
//   de, fr, ...: the stills that show a screen, with the screen in that
//   language (<name>-<lang>.png), for the main page in that language
//   (tools/build_pages.py puts them on /<lang>/ and fails while one is missing)
// The PNGs are then re-compressed losslessly with Pillow when python3 has it,
// and tools/make_small_stills.py makes the smaller copy of the hero's still
// (wall-main*-700.png, for srcset).
const http = require('http');
const fs = require('fs');
const path = require('path');
const { execFileSync } = require('child_process');
const { chromium } = require('playwright');

const ROOT = path.resolve(__dirname, '..');
const OUT = path.join(ROOT, 'assets', 'stills');
// [name, device, page, shows a screen (one still per language)]
const STILLS = [
  ['wall-main', 'wall', 'main', true],
  ['wall-performance', 'wall', 'performance', true],
  ['wall-settings', 'wall', 'settings', true],
  ['wall-network', 'wall', 'network', true],
  ['desktop-main', 'desktop', 'main', true],
  ['bridge', 'bridge', 'main', false],
  ['webapp-main', 'webapp', 'main', true],   // the bridge box and a phone with the web app
  ['mounting', 'mounting', 'main', false],   // the mounting animation at its start, screen dark
];
// the languages of the screen: LANGS of js/devices.js
const LANGS = (fs.readFileSync(path.join(ROOT, 'js', 'devices.js'), 'utf8')
  .match(/export const LANGS = \[([^\]]*)\]/) || [, ''])[1].match(/[a-z]+/g) || [];
const wanted = process.argv.slice(2).length ? process.argv.slice(2) : ['en'];
for (const l of wanted) if (!LANGS.includes(l)) { console.error('unknown language', l, '(one of', LANGS.join(' ') + ')'); process.exit(2); }
const JOBS = [];
for (const lang of wanted) {
  for (const [name, device, page, screen] of STILLS) {
    if (lang === 'en') JOBS.push([name, device, page, 'en']);
    else if (screen) JOBS.push([name + '-' + lang, device, page, lang]);
  }
}
const TYPES = { '.html': 'text/html', '.js': 'text/javascript', '.css': 'text/css', '.json': 'application/json', '.png': 'image/png' };

function serve() {
  const server = http.createServer((req, res) => {
    const p = path.normalize(decodeURIComponent(new URL(req.url, 'http://x').pathname));
    const file = path.join(ROOT, p);
    if (!file.startsWith(ROOT) || !fs.existsSync(file) || fs.statSync(file).isDirectory()) { res.writeHead(404); res.end(); return; }
    res.writeHead(200, { 'Content-Type': TYPES[path.extname(file)] || 'application/octet-stream' });
    fs.createReadStream(file).pipe(res);
  });
  return new Promise((resolve) => server.listen(0, '127.0.0.1', () => resolve(server)));
}

function quantize(files) {
  const py = `
import sys
from PIL import Image
for f in sys.argv[1:]:
    im = Image.open(f)
    im.load()
    im.save(f, optimize=True)
`;
  try { execFileSync('python3', ['-c', py, ...files], { stdio: 'inherit' }); return true; } catch (e) { return false; }
}

(async () => {
  fs.mkdirSync(OUT, { recursive: true });
  const server = await serve();
  const port = server.address().port;
  let browser = await chromium.launch();
  const probe = await browser.newPage();
  const gl = await probe.evaluate(() => !!document.createElement('canvas').getContext('webgl2'));
  if (!gl) {
    await browser.close();
    browser = await chromium.launch({ args: ['--use-gl=angle', '--use-angle=swiftshader', '--enable-unsafe-swiftshader'] });
  }
  const page = await browser.newPage({ viewport: { width: 1040, height: 1560 }, deviceScaleFactor: 1 });
  page.on('pageerror', (e) => console.error('page error:', e.message));
  const files = [];
  for (const [name, device, p, lang] of JOBS) {
    await page.goto(`http://127.0.0.1:${port}/tools/still.html?device=${device}&page=${p}&lang=${lang}`);
    // the test API of js/viewer.js, or the one of js/mounting.js
    const api = device === 'mounting' ? 'window.__mounting' : 'window.__viewers.still';
    await page.waitForFunction(`${api} && ${api}.state().ready`, null, { timeout: 120000 });
    const live = await page.evaluate(`${api}.state().live`);
    if (!live) throw new Error('no WebGL for ' + name);
    await page.evaluate(`${api}.frame()`);
    const file = path.join(OUT, name + '.png');
    await page.locator('#still canvas').screenshot({ path: file, omitBackground: true });
    files.push(file);
    console.log('wrote', path.relative(ROOT, file));
  }
  await browser.close();
  server.close();
  if (quantize(files)) console.log('re-compressed (lossless)');
  // the hero's still also has a smaller copy (srcset of the main page)
  if (files.some((f) => /^wall-main(-[a-z]{2})?\.png$/.test(path.basename(f)))) {
    try { execFileSync('python3', [path.join(__dirname, 'make_small_stills.py')], { stdio: 'inherit' }); }
    catch (e) { console.error('the smaller copies of the hero still were not made: run python3 tools/make_small_stills.py (needs Pillow)'); process.exitCode = 1; }
  }
  for (const f of files) console.log(path.basename(f), fs.statSync(f).size, 'bytes');
})().catch((e) => { console.error(e); process.exit(1); });
