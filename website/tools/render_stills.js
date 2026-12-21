#!/usr/bin/env node
// Renders the still pictures of the viewers (used without WebGL and before the
// 3D model is loaded): each device at the viewer's start camera, 1040 x 1040,
// transparent background, to assets/stills/<name>.png.
// Usage: node tools/render_stills.js   (needs Playwright with Chromium)
// The PNGs are then re-compressed losslessly with Pillow when python3 has it.
const http = require('http');
const fs = require('fs');
const path = require('path');
const { execFileSync } = require('child_process');
const { chromium } = require('playwright');

const ROOT = path.resolve(__dirname, '..');
const OUT = path.join(ROOT, 'assets', 'stills');
const STILLS = [
  ['wall-main', 'wall', 'main'],
  ['wall-performance', 'wall', 'performance'],
  ['wall-settings', 'wall', 'settings'],
  ['wall-network', 'wall', 'network'],
  ['desktop-main', 'desktop', 'main'],
  ['bridge', 'bridge', 'main'],
];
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
  const page = await browser.newPage({ viewport: { width: 1040, height: 1040 }, deviceScaleFactor: 1 });
  page.on('pageerror', (e) => console.error('page error:', e.message));
  const files = [];
  for (const [name, device, p] of STILLS) {
    await page.goto(`http://127.0.0.1:${port}/tools/still.html?device=${device}&page=${p}`);
    await page.waitForFunction(() => window.__viewers.still && window.__viewers.still.state().ready, null, { timeout: 120000 });
    const live = await page.evaluate(() => window.__viewers.still.state().live);
    if (!live) throw new Error('no WebGL for ' + name);
    await page.evaluate(() => window.__viewers.still.frame());
    const file = path.join(OUT, name + '.png');
    await page.locator('#still canvas').screenshot({ path: file, omitBackground: true });
    files.push(file);
    console.log('wrote', path.relative(ROOT, file));
  }
  await browser.close();
  server.close();
  if (quantize(files)) console.log('re-compressed (lossless)');
  for (const f of files) console.log(path.basename(f), fs.statSync(f).size, 'bytes');
})().catch((e) => { console.error(e); process.exit(1); });
