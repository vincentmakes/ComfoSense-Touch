#!/usr/bin/env node
// Renders the social picture from tools/og.html (the logo, one line and the
// wall still on the navy background, in Inter, installed locally):
//   assets/brand/og.png                  1200 x 630, og:image / twitter:image
//   ../design/logo/social-github.png     1280 x 640, GitHub's social preview
//                                        (uploaded by hand in its settings)
// Run after tools/render_stills.js.
// Usage: node tools/render_og.js   (needs Playwright with Chromium)
const fs = require('fs');
const path = require('path');
const { execFileSync } = require('child_process');
const { chromium } = require('playwright');

const ROOT = path.resolve(__dirname, '..');
const PICTURES = [
  { out: path.join(ROOT, 'assets', 'brand', 'og.png'), width: 1200, height: 630, github: false },
  { out: path.join(ROOT, '..', 'design', 'logo', 'social-github.png'), width: 1280, height: 640, github: true },
];
// smaller file: 256 colours with dithering, when python3 has Pillow
const QUANTIZE = 'import sys\nfrom PIL import Image\nim = Image.open(sys.argv[1]).convert("RGB")\nim.quantize(colors=256, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.FLOYDSTEINBERG).save(sys.argv[1], optimize=True)';

(async () => {
  const browser = await chromium.launch();
  for (const { out, width, height, github } of PICTURES) {
    const page = await browser.newPage({ viewport: { width, height }, deviceScaleFactor: 1 });
    await page.goto('file://' + path.join(ROOT, 'tools', 'og.html'));
    await page.evaluate((on) => document.documentElement.classList.toggle('github', on), github);
    await page.evaluate(() => document.fonts.ready);
    const inter = await page.evaluate(() => ['700 46px InterLocal', '500 20px InterLocal'].every((f) => document.fonts.check(f))
      && [...document.fonts].every((f) => f.status === 'loaded'));
    if (!inter) throw new Error('Inter is not installed: the picture would use another font');
    await page.waitForFunction(() => { const i = document.querySelector('.still img'); return i.complete && i.naturalWidth > 0; });
    await page.screenshot({ path: out });
    await page.close();
    console.log('wrote', path.relative(ROOT, out));
    try { execFileSync('python3', ['-c', QUANTIZE, out], { stdio: 'inherit' }); console.log('quantized'); } catch (e) { console.log('kept full colour (no Pillow)'); }
    console.log(fs.statSync(out).size, 'bytes');
  }
  await browser.close();
})().catch((e) => { console.error(e); process.exit(1); });
