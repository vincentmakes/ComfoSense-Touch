// Screenshots of the portal mock. node shoot.js <out-dir>
const { chromium } = require('playwright');
const path = require('path'), fs = require('fs');
const out = process.argv[2];
(async () => {
  fs.mkdirSync(out, { recursive: true });
  const browser = await chromium.launch();
  const file = 'file://' + path.join(__dirname, 'index.html');
  const errors = [];
  async function open(width, height, sample, lang, tz) {
    const ctx = await browser.newContext({ viewport: { width, height }, deviceScaleFactor: 2, locale: lang, timezoneId: tz || 'Europe/Zurich' });
    const page = await ctx.newPage();
    page.on('pageerror', (e) => errors.push(String(e)));
    page.on('console', (m) => { if (m.type() === 'error') errors.push(m.text()); });
    page.on('request', (r) => { if (!r.url().startsWith('file:')) errors.push('request to ' + r.url()); });
    await page.goto(file);
    await page.addStyleTag({ content: '#demo{display:none}' });
    await page.evaluate(async (s) => { window.__portal.api.sample = s; await window.__portal.start(); }, sample);
    await page.waitForTimeout(1200);   // the scan
    return { ctx, page };
  }
  const shot = async (page, name, full) => {
    // Whole page: the bar with Save goes to the end of the page, as when scrolled down
    const st = full !== false ? await page.addStyleTag({ content: 'footer{position:static!important}main{padding-bottom:12px!important}' }) : null;
    await page.screenshot({ path: path.join(out, name + '.png'), fullPage: full !== false });
    if (st) await st.evaluate((e) => e.remove());
  };

  // 1. First start, phone, English
  let { ctx, page } = await open(390, 844, 'first', 'en');
  await shot(page, '01-first-start-en');
  // 2. filled in and saving
  await page.selectOption('#ssid_sel', 'MyHome');
  await page.fill('#wifi_pass', 'correct horse');
  await page.fill('#mqtt_host', '192.168.1.10');
  await page.fill('#mqtt_user', 'ha');
  await page.fill('#mqtt_pass', 'secret123');
  await page.click('#save');
  await page.waitForTimeout(3200);
  await shot(page, '02-saved-joined-en', false);
  // 3. wrong password
  await page.fill('#wifi_pass', 'wrong');
  await page.click('#save');
  await page.waitForTimeout(3200);
  await shot(page, '03-wrong-password-en', false);
  // 4. missing fields
  await page.fill('#mqtt_host', '');
  await page.fill('#mqtt_prefix', 'comfo air');
  await page.click('#save');
  await page.waitForTimeout(300);
  await page.evaluate(() => document.getElementById('sec-mqtt').scrollIntoView());
  await shot(page, '04-check-fields-en', false);
  await ctx.close();

  // 5. Wi-Fi off warning
  ({ ctx, page } = await open(390, 844, 'home', 'en'));
  await page.evaluate(() => window.__portal.setLang('en'));
  await page.setChecked('#wifi_on', false, { force: true });
  await shot(page, '05-wifi-off-en', false);
  // 6. remote client chosen
  await page.setChecked('#wifi_on', true, { force: true });
  await page.check('input[name=mode][value=client]');
  await shot(page, '06-remote-client-en');
  // 7. erase dialog
  await page.click('#erase');
  await shot(page, '07-erase-dialog-en', false);
  await ctx.close();

  // 8. opened later on the home network: every language, full page
  for (const lang of ['en', 'de', 'fr', 'it', 'nl', 'es']) {
    ({ ctx, page } = await open(390, 844, 'home', lang));
    await page.evaluate((l) => window.__portal.setLang(l), lang);
    await shot(page, '08-home-' + lang);
    const wide = await page.evaluate(() => document.documentElement.scrollWidth > window.innerWidth);
    if (wide) errors.push('page wider than the phone in ' + lang);
    await ctx.close();
  }
  // 9. bridge box, 10. desktop, 11. small phone
  ({ ctx, page } = await open(390, 844, 'box', 'en')); await shot(page, '09-bridge-box-en'); await ctx.close();
  ({ ctx, page } = await open(1280, 900, 'home', 'en')); await page.evaluate(() => window.__portal.setLang('en')); await shot(page, '10-desktop-en', false); await ctx.close();
  ({ ctx, page } = await open(320, 640, 'home', 'de'));
  await page.evaluate(() => window.__portal.setLang('de'));
  await shot(page, '11-small-phone-de');
  if (await page.evaluate(() => document.documentElement.scrollWidth > window.innerWidth)) errors.push('wider than 320 px');
  await ctx.close();
  await browser.close();
  console.log(errors.length ? errors.join('\n') : 'no errors, no request to another host');
})();
