#!/usr/bin/env python3
"""Proof that the device demo shows the firmware's own screen: base picture +
pieces drawn by js/sim.js = the frame the firmware renders, pixel for pixel.

Usage: python3 tools/check_sim_pixels.py [--lvgl DIR] [--work DIR] [--jobs N]

For the states of render_sim.proof_states() (every speed x mode x profile x
language, MANUAL with the clock of a temporary speed in every language with and
without a boost, with the mode button pressed and with the list open; boost
timers, the open list, every pressed piece in several states,
the settings page at several brightness values, switch positions and night
windows; the NETWORK page in every language with Wi-Fi on / off x the portal
closed or open at every minute value (10 .. 1), with and without the message
"Turn Wi-Fi off?", pressed START / STOP, CANCEL, TURN OFF and the switch;
Wi-Fi off on the main, performance and settings pages; 200 random states with
a fixed seed) it
1. renders the full frame with the PC renderer (scripts/screen-render),
2. composes the same state in headless Chromium with the real js/sim.js
   draw() from assets/screens/ and assets/sim/ (served by a local
   `python3 -m http.server`, nothing else loaded),
3. counts the differing pixels. Any difference fails (exit code 1); a cropped
   picture of each of the first differences is written to the work folder.
It first checks that Chromium decodes the base pictures and the atlases to the
same pixels as Pillow (no colour management in the way).

Needs what render_sim.py needs, plus node with Playwright and its Chromium
(require('playwright') must resolve).
"""
import argparse
import json
import os
import shutil
import socket
import subprocess
import sys
import tempfile
import time
from pathlib import Path

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
import render_sim as R  # noqa: E402
from PIL import Image  # noqa: E402

PAGE_HTML = """<!DOCTYPE html>
<html><head><meta charset="utf-8"><title>sim pixel check</title></head><body>
<script type="module">
import { createSim } from '/site/js/sim.js';
const load = (src) => new Promise((ok, bad) => { const i = new Image(); i.onload = () => ok(i); i.onerror = () => bad(new Error(src)); i.src = src; });
function pixels(img, w, h) {
  const c = document.createElement('canvas'); c.width = w; c.height = h;
  const x = c.getContext('2d', { willReadFrequently: true });
  x.imageSmoothingEnabled = false;
  x.drawImage(img, 0, 0);
  return x.getImageData(0, 0, w, h).data;
}
// FNV-1a over R, G, B of every pixel (alpha must be 255)
function hash(d) {
  let h = 0x811c9dc5 >>> 0, opaque = true;
  for (let i = 0; i < d.length; i += 4) {
    for (let k = 0; k < 3; k++) { h ^= d[i + k]; h = Math.imul(h, 0x01000193) >>> 0; }
    if (d[i + 3] !== 255) opaque = false;
  }
  return [h, opaque];
}
window.runCheck = async (states) => {
  const manifest = await (await fetch('/site/assets/sim/sim.json')).json();
  const sim = createSim(manifest);
  const base = {}, atlas = {}, decode = {};
  for (const lang of manifest.langs) {
    for (const page of manifest.pages) {
      const src = '/site/assets/screens/' + page + '-' + lang + '.png';
      base[page + '-' + lang] = await load(src);
      decode[src] = hash(pixels(base[page + '-' + lang], 480, 480));
    }
  }
  for (const [k, f] of Object.entries(manifest.atlases)) {
    const src = '/site/assets/sim/' + f;
    atlas[k] = await load(src);
    decode[src] = hash(pixels(atlas[k], atlas[k].naturalWidth, atlas[k].naturalHeight));
  }
  const canvas = document.createElement('canvas'); canvas.width = 480; canvas.height = 480;
  const ctx = canvas.getContext('2d', { willReadFrequently: true });
  ctx.imageSmoothingEnabled = false;
  const results = [];
  const NOW = 1000000;
  for (const st of states) {
    sim.reset();
    const s = sim.state;
    s.speed = st.speed; s.mode = st.mode; s.temp = st.temp; s.profile = st.profile; s.listOpen = st.list;
    s.boost = st.boost === null ? null : { until: NOW + st.boost * 60000, prev: 2 };
    s.brightness = st.bri;
    s.night.on = st.on; s.night.start = st.start; s.night.end = st.end;
    s.wifi = st.wifi; s.msg = st.msg;
    // minutes shown = the time left rounded up to minutes (js/sim.js portalMinutes())
    s.portal = st.portal === null ? null : { idleEnd: NOW + st.portal * 60000, joinEnd: null };
    s.pressed = st.pressed;
    ctx.clearRect(0, 0, 480, 480);
    sim.draw(ctx, st.page, st.lang, { base: base[st.page + '-' + st.lang], common: atlas.common, lang: atlas[st.lang] }, NOW);
    const got = ctx.getImageData(0, 0, 480, 480).data;
    const want = pixels(await load('/frames/' + st.frame), 480, 480);
    let n = 0, x1 = 480, y1 = 480, x2 = -1, y2 = -1;
    for (let i = 0; i < got.length; i += 4) {
      if (got[i] !== want[i] || got[i + 1] !== want[i + 1] || got[i + 2] !== want[i + 2] || got[i + 3] !== want[i + 3]) {
        n++;
        const p = i / 4, x = p % 480, y = (p - x) / 480;
        if (x < x1) x1 = x; if (y < y1) y1 = y; if (x > x2) x2 = x; if (y > y2) y2 = y;
      }
    }
    const r = { frame: st.frame, diff: n };
    if (n) { r.box = [x1, y1, x2 - x1 + 1, y2 - y1 + 1]; r.composed = canvas.toDataURL('image/png'); }
    results.push(r);
  }
  return { decode, results };
};
window.ready = true;
</script></body></html>
"""

NODE = r"""
const { chromium } = require('playwright');
(async () => {
  const [url, statesFile, outFile] = process.argv.slice(2);
  const states = JSON.parse(require('fs').readFileSync(statesFile, 'utf8'));
  const browser = await chromium.launch();
  try {
    const page = await browser.newPage();
    const errors = [];
    page.on('pageerror', (e) => errors.push(String(e)));
    page.on('requestfailed', (r) => errors.push('request failed ' + r.url()));
    await page.goto(url);
    await page.waitForFunction(() => window.ready === true);
    const out = await page.evaluate((s) => window.runCheck(s), states);
    out.errors = errors;
    require('fs').writeFileSync(outFile, JSON.stringify(out));
  } finally {
    await browser.close();
  }
})().catch((e) => { console.error(e); process.exit(2); });
"""


def fnv(im):
    h = 0x811c9dc5
    for b in im.convert('RGB').tobytes():
        h ^= b
        h = (h * 0x01000193) & 0xffffffff
    return h


def free_port():
    s = socket.socket()
    s.bind(('127.0.0.1', 0))
    p = s.getsockname()[1]
    s.close()
    return p


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--lvgl', help='folder of the LVGL 9.1.0 sources (default: the renderer\'s own default)')
    ap.add_argument('--work', help='work folder (default: a temporary folder, removed when all passed)')
    ap.add_argument('--jobs', type=int, default=os.cpu_count() or 2)
    args = ap.parse_args(argv)
    work = Path(args.work or tempfile.mkdtemp(prefix='check_sim-'))
    work.mkdir(parents=True, exist_ok=True)
    try:
        ok = run(args, work)
    except R.Fail as e:
        print('check_sim_pixels: FAIL: %s' % e, file=sys.stderr)
        ok = False
    if ok and not args.work:
        shutil.rmtree(work, ignore_errors=True)
    elif not ok:
        print('work folder kept: %s' % work, file=sys.stderr)
    return 0 if ok else 1


def run(args, work):
    r = R.Renderer(args.lvgl, work / 'render', max(1, args.jobs))
    (work / 'render').mkdir(exist_ok=True)
    print('building the renderer')
    r.build()
    r.read_setup()
    start, base = r.site_check()
    r.coords = r.read_coords('en')
    states = R.proof_states(start)
    uniq = {}
    for st in states:
        uniq.setdefault(R.state_id(st), st)
    print('rendering %d states (%d distinct)' % (len(states), len(uniq)))
    frames = r.render(list(uniq.values()))

    root = work / 'root'
    if root.exists():
        shutil.rmtree(root)
    (root / 'frames').mkdir(parents=True)
    os.symlink(R.WEBSITE, root / 'site')
    (root / 'check.html').write_text(PAGE_HTML)
    js_states = []
    for i, (k, st) in enumerate(uniq.items()):
        name = '%04d.png' % i
        frames[k].save(root / 'frames' / name, compress_level=1)
        s = dict(st)
        s['frame'] = name
        # the demo never marks the slider as pressed (js/sim.js down())
        if s['pressed'] == 'slider':
            s['pressed'] = None
        js_states.append(s)
    (work / 'states.json').write_text(json.dumps(js_states))
    (work / 'check.cjs').write_text(NODE)

    port = free_port()
    srv = subprocess.Popen([sys.executable, '-m', 'http.server', str(port), '--bind', '127.0.0.1', '--directory', str(root)],
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        for _ in range(100):
            try:
                socket.create_connection(('127.0.0.1', port), timeout=0.2).close()
                break
            except OSError:
                time.sleep(0.05)
        print('composing in Chromium with js/sim.js')
        p = subprocess.run(['node', str(work / 'check.cjs'), 'http://127.0.0.1:%d/check.html' % port,
                            str(work / 'states.json'), str(work / 'result.json')], cwd=str(work))
        if p.returncode != 0:
            raise R.Fail('the browser run failed (exit %d)' % p.returncode)
    finally:
        srv.terminate()
        srv.wait()
    res = json.loads((work / 'result.json').read_text())
    ok = True
    if res['errors']:
        print('page errors: %s' % res['errors'][:5])
        ok = False
    # colour management: Chromium must decode the PNGs to Pillow's pixels
    for src, (h, opaque) in sorted(res['decode'].items()):
        path = R.WEBSITE / src[len('/site/'):]
        if fnv(Image.open(path)) != h or not opaque:
            print('decode differs from Pillow: %s' % src)
            ok = False
    print('decoding: %d pictures, Chromium = Pillow: %s' % (len(res['decode']), 'yes' if ok else 'NO'))
    bad = [x for x in res['results'] if x['diff']]
    total = sum(x['diff'] for x in res['results'])
    by_frame = {s['frame']: s for s in js_states}
    for x in bad[:10]:
        st = by_frame[x['frame']]
        print('  %s: %d pixels differ in %s, state %s' % (x['frame'], x['diff'], x['box'], R.state_id(st)))
        # cropped pictures: firmware frame | composed, around the difference
        import base64
        import io
        comp = Image.open(io.BytesIO(base64.b64decode(x['composed'].split(',', 1)[1]))).convert('RGB')
        fw = Image.open(root / 'frames' / x['frame']).convert('RGB')
        bx = x['box']
        box = (max(0, bx[0] - 8), max(0, bx[1] - 8), min(480, bx[0] + bx[2] + 8), min(480, bx[1] + bx[3] + 8))
        a, b = fw.crop(box), comp.crop(box)
        out = Image.new('RGB', (a.width * 2 + 4, a.height), (255, 0, 255))
        out.paste(a, (0, 0))
        out.paste(b, (a.width + 4, 0))
        out = out.resize((out.width * 3, out.height * 3), Image.NEAREST)
        out.save(work / ('diff-%s' % x['frame']))
    print('states: %d (%d distinct), differing states: %d, differing pixels: %d'
          % (len(states), len(res['results']), len(bad), total))
    return ok and not bad


if __name__ == '__main__':
    sys.exit(main())
