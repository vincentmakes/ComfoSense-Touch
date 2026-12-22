// Test of the mounting animation (website/js/mounting_steps.js, mounting_scene.js).
// Plain node, no packages: node website/tools/test_mounting.mjs (from any directory).
//
// Checks:
//   - seven steps, one after the other without a gap, about 40 s in all;
//   - poseAt() is held outside [0, TOTAL] and gives numbers only;
//   - no part jumps: between two times 10 ms apart nothing moves or turns
//     further than a fast hand would, and at a step boundary the pose just
//     before and at the boundary is the same;
//   - what a step is about happens in that step (nothing is mounted early);
//   - the last pose is the wall device of js/devices.js, mesh by mesh: the
//     same shapes at the same places, the wall plate and the frame included;
//   - every step has its title and text in index.html, in the order of STEPS,
//     and in every language file; the documentation page has the same words.
// One line per failure, a final line, exit code 1 on a failure.

import { readFileSync, readdirSync } from 'node:fs';
import { fileURLToPath, pathToFileURL } from 'node:url';
import path from 'node:path';

const here = path.dirname(fileURLToPath(import.meta.url));
const site = path.join(here, '..');
const load = (name) => import(pathToFileURL(path.join(site, 'js', name)).href);
const { STEPS, TOTAL, stepAt, poseAt } = await load('mounting_steps.js');
const { buildMounting } = await load('mounting_scene.js');
const { DEVICES, makeMaterials } = await load('devices.js');

const failures = [];
let checks = 0;
const check = (ok, msg) => { checks++; if (!ok) failures.push(msg); };

// every number of a pose with its path: 'display.position.0' -> 12.3
function flat(o, name = '', out = {}) {
  if (typeof o === 'object' && o !== null) for (const [k, x] of Object.entries(o)) flat(x, name ? name + '.' + k : k, out);
  else out[name] = o;
  return out;
}

// ---- the steps
check(STEPS.length === 7, `${STEPS.length} steps, expected 7`);
check(STEPS[0].start === 0 && STEPS[STEPS.length - 1].end === TOTAL, 'the steps do not run from 0 to TOTAL');
check(TOTAL >= 35 && TOTAL <= 50, `${TOTAL} s in all, expected about 40`);
STEPS.forEach((s, i) => {
  check(s.duration > 0 && Math.abs(s.end - s.start - s.duration) < 1e-9, `step ${s.id}: start, end and duration do not fit`);
  if (i) check(s.start === STEPS[i - 1].end, `gap before step ${s.id}`);
  check(stepAt(s.start) === i && stepAt(s.end - 1e-3) === i, `stepAt() in step ${s.id}`);
});
check(stepAt(-1) === 0 && stepAt(TOTAL + 1) === 6, 'stepAt() outside the animation');

// ---- the poses
const same = (a, b) => JSON.stringify(a) === JSON.stringify(b);
check(same(poseAt(-5), poseAt(0)), 'poseAt(-5) is not the first pose');
check(same(poseAt(TOTAL + 5), poseAt(TOTAL)), 'poseAt() after the end is not the last pose');
check(same(poseAt(NaN), poseAt(0)), 'poseAt(NaN) is not the first pose');

// fastest change per second of each kind of value
const LIMIT = [[/^(frame|display\.position|view\.target)/, 700], [/^display\.rotation|^view\.(yaw|pitch)/, 450],
  [/turn$/, 4500], [/^view\.width/, 200], [/back$/, 200], [/^(spacers|half|plate)/, 200], [/./, 12]];
const DT = 0.01;
let before = flat(poseAt(0));
const jumps = new Set();
for (let t = DT; t <= TOTAL + 1e-9; t += DT) {
  const now = flat(poseAt(t));
  for (const [k, x] of Object.entries(now)) {
    if (k === 'time') continue;
    if (!Number.isFinite(x)) { jumps.add(`${k} is ${x} at ${t.toFixed(2)} s`); continue; }
    const speed = Math.abs(x - before[k]) / DT, max = LIMIT.find(([re]) => re.test(k))[1];
    if (speed > max) jumps.add(`${k} jumps at ${t.toFixed(2)} s (${speed.toFixed(0)} per second, at most ${max})`);
  }
  before = now;
}
checks++;
failures.push(...[...jumps].slice(0, 10));
for (const s of STEPS.slice(1)) {
  const a = flat(poseAt(s.start - 1e-6)), b = flat(poseAt(s.start));
  for (const k of Object.keys(b)) check(Math.abs(a[k] - b[k]) < 1e-3, `${k} jumps where step ${s.id} begins: ${a[k]} -> ${b[k]}`);
}

// ---- every step does its own part
const end = (id) => poseAt(STEPS.find((s) => s.id === id).end - 1e-6);
const start = (id) => poseAt(STEPS.find((s) => s.id === id).start);
const near0 = (list) => list.every((x) => Math.abs(x) < 1e-3);
const tight = (list) => list.every((s) => Math.abs(s.back) < 1e-3 && s.scale === 1);
const done = {
  half: (p) => near0([p.half, ...p.spacers]) && tight(p.halfScrews),
  plate: (p) => near0([p.plate]) && tight(p.plateScrews),
  cable: (p) => p.wires.every((w) => w > 0.999),
  turn: (p) => near0([...p.display.position, ...p.display.rotation]),
  frame: (p) => near0(p.frame),
  start: (p) => p.screen.main > 0.999,
};
for (const [id, ok] of Object.entries(done)) {
  check(!ok(start(id)), `step ${id}: already done at its start`);
  check(ok(end(id)), `step ${id}: not done at its end`);
}
check(start('start').screen.network === 0, 'the screen is lit before the first start');
// the display goes in turned by 90 degrees and turns back clockwise only
{
  const s = STEPS.find((x) => x.id === 'turn');
  let deepest = null, last = Infinity, back = false;
  for (let t = s.start; t < s.end; t += 0.02) {
    const p = poseAt(t);
    if (deepest === null && p.display.position[2] < 1e-6) deepest = p.display.rotation[2];
    if (deepest !== null) { if (p.display.rotation[2] > last + 1e-9) back = true; last = p.display.rotation[2]; }
  }
  check(deepest === 90, `the display is at the wall at ${deepest} degrees, expected 90 (a quarter turn to go)`);
  check(!back, 'the quarter turn does not go one way only');
}

// ---- the last pose = the wall device
{
  const data = JSON.parse(readFileSync(path.join(site, 'assets', 'models', 'wall.json'), 'utf8'));
  const parts = Object.fromEntries(data.parts.map((p) => [p.name, p]));
  const meshes = (g) => { const out = []; g.updateMatrixWorld(true); g.traverse((o) => { if (o.isMesh) out.push(o); }); return out; };
  const model = buildMounting(parts);
  model.setPose(poseAt(TOTAL));
  model.root.updateMatrixWorld(true);
  const left = meshes(model.root);
  const wall = meshes(DEVICES.wall.build(parts, makeMaterials()).group);
  const shape = (m) => m.geometry.type + ':' + m.geometry.attributes.position.count;
  const at = (m) => m.matrixWorld.elements;
  for (const w of wall) {
    const i = left.findIndex((m) => shape(m) === shape(w) && at(m).every((x, k) => Math.abs(x - at(w)[k]) < 1e-6)
      && m.geometry.attributes.position.array.every((x, k) => x === w.geometry.attributes.position.array[k]));
    check(i >= 0, `the last pose has no ${shape(w)} at ${at(w).slice(12, 15).map((x) => x.toFixed(2))} (js/devices.js, wall)`);
    if (i >= 0) left.splice(i, 1);
  }
  // what is left is only the animation's own: wall 1, box 2, screws 8 x 4, wires 4 x 2
  check(left.length === 43, `${left.length} meshes besides the wall device, expected 43`);
  check(wall.length > 25, `only ${wall.length} meshes in the wall device`);
}

// ---- the words
{
  const text = (s) => s.replace(/&#8217;/g, '\u2019').trim();
  const html = readFileSync(path.join(site, 'index.html'), 'utf8');
  const items = [...html.matchAll(/<li data-mount-step="(\w+)">\s*<strong data-i18n="([\w.]+)">([^<]+)<\/strong>\s*<span data-i18n="([\w.]+)">([^<]+)<\/span>\s*<\/li>/g)];
  check(same(items.map((m) => m[1]), STEPS.map((s) => s.id)), `the steps of index.html are ${items.map((m) => m[1])}`);
  const docs = readFileSync(path.join(site, '..', 'docs', 'getting-started', 'mounting.md'), 'utf8');
  const languages = readdirSync(path.join(site, 'i18n')).filter((n) => n.endsWith('.json'))
    .map((n) => [n, JSON.parse(readFileSync(path.join(site, 'i18n', n), 'utf8'))]);
  items.forEach((m, i) => {
    const s = STEPS[i];
    check(s && m[2] === s.key + '.title' && m[4] === s.key + '.text', `index.html: step ${m[1]} has the keys ${m[2]}, ${m[4]}`);
    check(docs.includes(`${i + 1}. **${text(m[3])}.** ${text(m[5])}`), `docs/getting-started/mounting.md: step ${i + 1} is not "${m[3]}" with the words of index.html`);
    for (const [name, table] of languages) for (const k of [m[2], m[4]]) check(!!table[k], `i18n/${name}: no ${k}`);
  });
}

for (const f of failures) console.log('FAIL ' + f);
console.log(`test_mounting: ${failures.length ? failures.length + ' failed, ' : 'ok, '}${checks} checks, ${STEPS.length} steps, ${TOTAL} s`);
process.exit(failures.length ? 1 : 0);
