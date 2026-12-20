#!/usr/bin/env node
// Renders assets/og.png (1200 x 630, the og:image / twitter:image) from
// tools/og.html: the wall still on the navy background with the name and
// one line, in Inter (installed locally). Run after tools/render_stills.js.
// Usage: node tools/render_og.js   (needs Playwright with Chromium)
const path = require('path');
const { execFileSync } = require('child_process');
const { chromium } = require('playwright');

const ROOT = path.resolve(__dirname, '..');
(async () => {
  const browser = await chromium.launch();
  const page = await browser.newPage({ viewport: { width: 1200, height: 630 }, deviceScaleFactor: 1 });
  await page.goto('file://' + path.join(ROOT, 'tools', 'og.html'));
  await page.evaluate(() => document.fonts.ready);
  const inter = await page.evaluate(() => document.fonts.check('800 72px InterLocal') && [...document.fonts].some((f) => f.status === 'loaded'));
  if (!inter) throw new Error('Inter is not installed: the picture would use another font');
  await page.waitForFunction(() => document.querySelector('.still img').complete);
  const out = path.join(ROOT, 'assets', 'og.png');
  await page.screenshot({ path: out });
  await browser.close();
  console.log('wrote', path.relative(ROOT, out));
  // smaller file: 256 colours with dithering, when python3 has Pillow
  const py = 'import sys\nfrom PIL import Image\nim = Image.open(sys.argv[1]).convert("RGB")\nim.quantize(colors=256, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.FLOYDSTEINBERG).save(sys.argv[1], optimize=True)';
  try { execFileSync('python3', ['-c', py, out], { stdio: 'inherit' }); console.log('quantized'); } catch (e) { console.log('kept full colour (no Pillow)'); }
  console.log(require('fs').statSync(out).size, 'bytes');
})().catch((e) => { console.error(e); process.exit(1); });
