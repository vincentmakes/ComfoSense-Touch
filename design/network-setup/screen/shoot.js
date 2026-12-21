// Renders every state and language of the NETWORK screen mock.
// node shoot.js <out-dir> [scale]
const { chromium } = require('playwright');
const path = require('path');
const fs = require('fs');

const out = process.argv[2];
const scale = Number(process.argv[3] || 1);
const LANGS = ['en', 'de', 'fr', 'it', 'nl', 'es'];
const STATES = ['idle', 'portal', 'first', 'off', 'dialog', 'client', 'client-dialog'];

(async () => {
  fs.mkdirSync(out, { recursive: true });
  const browser = await chromium.launch();
  const page = await browser.newPage({ viewport: { width: 480, height: 480 }, deviceScaleFactor: scale });
  const file = 'file://' + path.join(__dirname, 'network.html');
  let problems = 0;
  for (const state of STATES) for (const lang of LANGS) {
    await page.goto('about:blank');
    await page.goto(`${file}#state=${state}&lang=${lang}`);
    await page.waitForFunction('window.__ready === true');
    const over = await page.evaluate('window.__over');
    for (const o of over) { console.log(`${state}-${lang}: ${o}`); problems++; }
    await page.screenshot({ path: path.join(out, `network-${state}-${lang}.png`) });
  }
  await browser.close();
  console.log(`done, ${problems} fit problem(s)`);
})();
