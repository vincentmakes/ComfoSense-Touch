// Test of website/js/sim.js (the rules of the device demo).
// Plain node, no packages: node website/tools/test_sim.mjs (from any directory).
// One line per test group, a final count, exit code 1 on a failure.

import { fileURLToPath, pathToFileURL } from 'node:url';
import path from 'node:path';

const here = path.dirname(fileURLToPath(import.meta.url));
const globalsBefore = new Set(Object.getOwnPropertyNames(globalThis));
const { createSim, nightStepTime } = await import(pathToFileURL(path.join(here, '..', 'js', 'sim.js')).href);
const globalsAfter = Object.getOwnPropertyNames(globalThis).filter((k) => !globalsBefore.has(k));

// ---------------------------------------------------------------- harness
let groups = 0, failedGroups = 0, checks = 0;
function group(name, fn) {
  const fails = [];
  let n = 0;
  const check = (cond, msg) => { n++; checks++; if (!cond) fails.push(msg); };
  try { fn(check); } catch (e) { fails.push('threw: ' + (e && e.stack || e)); }
  groups++;
  if (fails.length) {
    failedGroups++;
    console.log('FAIL ' + name + ' (' + fails.length + ' of ' + n + ')');
    for (const f of fails.slice(0, 10)) console.log('     ' + f);
  } else {
    console.log('ok   ' + name + ' (' + n + ' checks)');
  }
}
const eq = (a, b) => JSON.stringify(a) === JSON.stringify(b);
const show = (v) => JSON.stringify(v);

// ---------------------------------------------------------------- piece keys of the contract
const range = (a, b) => Array.from({ length: b - a + 1 }, (_, i) => a + i);
const p2 = (n) => String(n).padStart(2, '0');
const p3 = (n) => String(n).padStart(3, '0');
const TIMES = range(0, 47).map((i) => p2(Math.floor(i / 2)) + (i % 2 ? '30' : '00'));
const COMMON_KEYS = [
  'fan0', 'fan1', 'fan2', 'fan3', 'fanboost',
  ...range(1, 99).map((m) => 'timer' + p2(m)),
  'minus_p', 'plus_p', 'boost_p',
  // the clock right of the mode button (a temporary speed)
  'modeclock',
  ...range(5, 100).map((v) => 'pct' + p3(v)),
  ...range(5, 100).map((v) => 'sl' + p3(v)),
  'sw_on', 'sw_off',
  ...TIMES.map((t) => 'time' + t), ...TIMES.map((t) => 'timeoff' + t),
  'startMinus_p', 'startPlus_p', 'endMinus_p', 'endPlus_p',
  // Wi-Fi icon of the main page; the open portal beside the message box
  'wifiicon_on', 'wifiicon_off', 'msgportalL', 'msgportalR',
];
const LANG_KEYS = [
  'mode_auto', 'mode_manual', 'mode_auto_p', 'mode_manual_p',
  'profile0', 'profile1', 'profile2', 'profile0_p', 'profile1_p', 'profile2_p',
  'list0', 'list1', 'list2', 'night_on', 'night_off', 'langbtn_p',
  // the pressed option of the open list: list<selected>_p<pressed>
  ...[0, 1, 2].flatMap((s) => [0, 1, 2].map((i) => 'list' + s + '_p' + i)),
  // DEVICE panel of the settings page; the NETWORK page
  'devinfo_on', 'devinfo_off', 'net_on', 'net_off', 'nettime_net', 'nettime_unit', 'portal',
  ...range(1, 10).map((m) => 'closes' + p2(m)), 'setup_start_p', 'setup_stop_p', 'msg', 'msg_cancel_p', 'msg_off_p',
];
const CONTRACT_KEYS = new Set([...COMMON_KEYS, ...LANG_KEYS]);

// ---------------------------------------------------------------- test manifest (made-up rectangles)
// Each piece gets its own source row (sy = index), so a drawImage call tells its key.
const TIME_END_DX = 230;
function table(keys) {
  const t = {};
  keys.forEach((k, i) => { t[k] = [0, i, 40, 1, 100, 100]; });
  return t;
}
const DOTS = [[216, 456, 16, 24], [232, 456, 16, 24], [248, 456, 16, 24], [264, 456, 16, 24]];
const PAGES = ['main', 'performance', 'settings', 'network'];
const MANIFEST = {
  version: 1,
  size: 480,
  langs: ['en', 'de', 'fr', 'it', 'nl', 'es'],
  atlases: {},
  pieces: { common: table(COMMON_KEYS), lang: table(LANG_KEYS) },
  hit: {
    main: {
      minus: [20, 400, 80, 50], boost: [200, 400, 80, 50], plus: [380, 400, 80, 50],
      mode: [20, 20, 110, 40], profile: [350, 20, 110, 40],
      list: [350, 60, 110, 130],
      listItems: [[355, 65, 100, 40], [355, 105, 100, 40], [355, 145, 100, 40]],
      dots: DOTS,
    },
    performance: { dots: DOTS },
    settings: {
      slider: [34, 37, 386, 52], sliderX: [70, 384], switch: [380, 170, 60, 32],
      startMinus: [30, 240, 40, 40], startPlus: [130, 240, 40, 40],
      endMinus: [260, 240, 40, 40], endPlus: [360, 240, 40, 40],
      lang: [300, 320, 140, 34], dots: DOTS,
    },
    network: {
      netswitch: [395, 61, 56, 30], setup: [301, 180, 150, 32],
      msgCancel: [54, 310, 178, 48], msgOff: [248, 310, 178, 48], dots: DOTS,
    },
  },
  draw: { timeEndDx: TIME_END_DX },
  start: { speed: 2, mode: 'auto', temp: false, profile: 0, brightness: 60, night: { on: true, start: 1320, end: 360 }, wifi: true },
};
const START = JSON.parse(JSON.stringify(MANIFEST.start));

const IMAGES = { base: { name: 'base' }, common: { name: 'common' }, lang: { name: 'lang' } };
const keyBySource = new Map();
for (const [atlas, keys] of [['common', COMMON_KEYS], ['lang', LANG_KEYS]]) {
  keys.forEach((k, i) => keyBySource.set(atlas + ':0,' + i, k));
}

// Recording canvas context: the picture is made of pieces only, so drawImage
// is the one call it has (any other call throws and fails the group)
function fakeCtx() {
  const ops = [];
  const ctx = {
    ops,
    drawImage(img, ...a) {
      if (img === IMAGES.base) ops.push({ op: 'base' });
      else ops.push({ op: 'piece', key: keyBySource.get(img.name + ':' + a[0] + ',' + a[1]) || '?', dx: a[4], dy: a[5] });
    },
  };
  return ctx;
}
function drawnKeys(sim, page, lang = 'en', now) {
  const ctx = fakeCtx();
  sim.draw(ctx, page, lang, IMAGES, now);
  return ctx.ops.filter((o) => o.op === 'base' || o.op === 'piece').map((o) => (o.op === 'base' ? 'base' : o.key));
}

// ---------------------------------------------------------------- helpers
const MIN = 60000;
const centre = (r) => [r[0] + Math.floor(r[2] / 2), r[1] + Math.floor(r[3] / 2)];
function rectOf(page, name) {
  const h = MANIFEST.hit[page];
  if (name.startsWith('dot')) return h.dots[Number(name.slice(3))];
  if (name.startsWith('item')) return h.listItems[Number(name.slice(4))];
  return h[name];
}
// down + up on the centre of a pressable thing
function click(sim, page, name, now = 0, lang = 'en') {
  const [x, y] = centre(rectOf(page, name));
  sim.down(page, x, y, now);
  return sim.up(page, x, y, now, lang);
}
function clickAt(sim, page, x, y, now = 0) {
  sim.down(page, x, y, now);
  return sim.up(page, x, y, now);
}
const newSim = () => createSim(MANIFEST);
// Input on nothing: keeps the 5-minute idle reset away during long timelines
const keepAlive = (sim, now) => { sim.down('performance', 0, 0, now); sim.up('performance', 0, 0, now); };

// ================================================================ tests

group('module: no globals touched, no window / document needed', (check) => {
  check(typeof globalThis.window === 'undefined' && typeof globalThis.document === 'undefined', 'window/document exist in node');
  check(globalsAfter.length === 0, 'new globals after import: ' + globalsAfter.join(', '));
  check(typeof createSim === 'function', 'createSim exported');
  const sim = newSim();
  check(eq(MANIFEST.start, START), 'manifest.start was changed by createSim');
  check(eq({ ...sim.state, night: { ...sim.state.night } },
    { speed: 2, boost: null, mode: 'auto', temp: false, schedule: null, profile: 0, listOpen: false, brightness: 60,
      night: { on: true, start: 1320, end: 360 }, wifi: true, portal: null, msg: false, pressed: null }), 'start state ' + show(sim.state));
});

group('fan speed: minus / plus, limits at 0 and 3', (check) => {
  const sim = newSim();
  let r = click(sim, 'main', 'plus');
  check(sim.state.speed === 3 && r.changed && r.say === 'Fan speed 3', 'plus 2->3 ' + show(r));
  r = click(sim, 'main', 'plus');
  check(sim.state.speed === 3 && r.say === undefined, 'plus at 3 does nothing ' + show(r));
  check(r.changed, 'release of plus at 3: pressed look removed');
  for (const want of [2, 1, 0]) {
    r = click(sim, 'main', 'minus');
    check(sim.state.speed === want && r.say === 'Fan speed ' + want, 'minus to ' + want);
  }
  r = click(sim, 'main', 'minus');
  check(sim.state.speed === 0 && r.say === undefined, 'minus at 0 does nothing');
});

group('boost: start, displayed minutes, end by time', (check) => {
  const sim = newSim();
  click(sim, 'main', 'minus');                      // speed 1, by hand: the clock
  const t0 = 1000000;
  const r = click(sim, 'main', 'boost', t0);
  check(r.changed && r.say === 'Boost, 20 minutes', 'boost say ' + show(r));
  check(sim.state.speed === 3 && sim.state.boost && sim.state.boost.prev === 1 && sim.state.boost.until === t0 + 20 * MIN,
    'boost state ' + show(sim.state.boost));
  // getRemainingBoostMinutes(): rounded up
  const cases = [[0, 20], [1, 20], [MIN - 1, 20], [MIN, 19], [MIN + 1, 19], [2 * MIN - 1, 19], [2 * MIN, 18],
    [19 * MIN - 1, 2], [19 * MIN, 1], [20 * MIN - 1, 1], [20 * MIN, 0]];
  for (const [dt, want] of cases) check(sim.minutesLeft(t0 + dt) === want, 'minutesLeft(+' + dt + ') = ' + sim.minutesLeft(t0 + dt) + ', want ' + want);
  check(!sim.tick(t0 + 30000), 'tick within the first minute changes nothing');
  check(drawnKeys(sim, 'main').join() === 'base,wifiicon_on,fanboost,timer20,mode_manual,modeclock,profile0', 'picture at +30 s ' + drawnKeys(sim, 'main'));
  check(sim.tick(t0 + MIN), 'tick at +1 min changes the picture');
  check(drawnKeys(sim, 'main')[3] === 'timer19', 'timer19 at +1 min');
  check(!sim.tick(t0 + MIN + 5000), 'no change within the minute');
  for (let m = 4; m < 20; m += 4) keepAlive(sim, t0 + m * MIN);
  check(sim.tick(t0 + 19 * MIN) && drawnKeys(sim, 'main')[3] === 'timer01', 'timer01 at +19 min');
  check(!sim.tick(t0 + 20 * MIN - 1) && sim.state.boost, 'still running 1 ms before the end');
  check(sim.tick(t0 + 20 * MIN), 'end of boost changes the picture');
  check(sim.state.boost === null && sim.state.speed === 1, 'after the end: speed from before ' + show(sim.state));
  check(drawnKeys(sim, 'main').join() === 'base,wifiicon_on,fan1,mode_manual,modeclock,profile0', 'picture after the end: still the clock');
});

group('boost: extension by a second press, 99 cap on the display', (check) => {
  const sim = newSim();
  const t0 = 5000;
  click(sim, 'main', 'boost', t0);
  const r = click(sim, 'main', 'boost', t0 + 5 * MIN);
  check(sim.state.boost.until === t0 + 40 * MIN && sim.state.boost.prev === 2, 'extended by 20 min ' + show(sim.state.boost));
  check(sim.minutesLeft(t0 + 5 * MIN) === 35 && r.say === 'Boost, 35 minutes', 'minutes after the extension ' + show(r));
  const sim2 = newSim();
  for (let i = 0; i < 5; i++) click(sim2, 'main', 'boost', t0);
  check(sim2.state.boost.until === t0 + 100 * MIN, 'five presses = 100 min real');
  // 100 min left -> 99 shown until 99 min are left, then 98 after one more minute
  check(sim2.minutesLeft(t0) === 99 && sim2.minutesLeft(t0 + MIN + 1) === 99 && sim2.minutesLeft(t0 + 2 * MIN) === 98,
    '99 cap: ' + [sim2.minutesLeft(t0), sim2.minutesLeft(t0 + MIN + 1), sim2.minutesLeft(t0 + 2 * MIN)]);
  sim2.tick(t0);
  check(drawnKeys(sim2, 'main')[3] === 'timer99', 'timer99 drawn');
  check(sim2.minutesLeft(t0 + 99 * MIN + 1) === 1 && sim2.state.boost, 'real end later than 99 min');
  for (let m = 4; m < 100; m += 4) keepAlive(sim2, t0 + m * MIN);
  sim2.tick(t0 + 99 * MIN + 1);
  check(sim2.state.boost && drawnKeys(sim2, 'main')[3] === 'timer01', 'still running after 99 min');
  check(sim2.tick(t0 + 100 * MIN) && sim2.state.boost === null && sim2.state.speed === 2, 'ends at 100 min');
});

group('boost: ended by minus, plus, auto, profile; goes on in manual', (check) => {
  for (const btn of ['minus', 'plus']) {
    const sim = newSim();
    click(sim, 'main', 'minus');                    // speed 1
    click(sim, 'main', 'boost', 0);
    const r = click(sim, 'main', btn, 1000);
    check(sim.state.boost === null && sim.state.speed === 1, btn + ' ends the boost at the speed from before, no step ' + show(sim.state));
    check(r.say === 'Boost ended, fan speed 1', btn + ' say ' + show(r));
  }
  {
    const sim = newSim();
    click(sim, 'main', 'mode');                     // manual
    click(sim, 'main', 'boost', 0);
    const r = click(sim, 'main', 'mode', 1000);     // -> auto
    check(sim.state.mode === 'auto' && sim.state.boost === null && sim.state.speed === 2, 'auto ends the boost ' + show(sim.state));
    check(r.say === 'Mode auto, boost ended, fan speed 2', 'auto say ' + show(r));
  }
  {
    // started in auto: the clock is shown, so the press is not "manual" but "auto"
    const sim = newSim();
    click(sim, 'main', 'boost', 0);
    const r = click(sim, 'main', 'mode', 1000);
    check(sim.state.mode === 'auto' && !sim.state.temp && sim.state.boost === null && sim.state.speed === 2,
      'the press ends the boost, back to the schedule ' + show(sim.state));
    check(r.say === 'Mode auto, boost ended, fan speed 2', 'say ' + show(r));
  }
  {
    const sim = newSim();
    click(sim, 'main', 'mode', 0);                  // lasting MANUAL
    click(sim, 'main', 'boost', 0);
    check(sim.state.mode === 'manual' && sim.state.boost && sim.state.speed === 3, 'boost in manual ' + show(sim.state));
    keepAlive(sim, 16 * MIN);
    sim.tick(20 * MIN);
    check(sim.state.boost === null && sim.state.speed === 2 && sim.state.mode === 'manual' && !sim.state.temp,
      'that boost ends by time, still manual ' + show(sim.state));
  }
  for (const item of [1, 0]) {
    const sim = newSim();
    click(sim, 'main', 'minus');                    // speed 1
    click(sim, 'main', 'boost', 0);
    click(sim, 'main', 'profile', 1000);
    const r = click(sim, 'main', 'item' + item, 2000);
    check(sim.state.boost === null && sim.state.speed === 1 && sim.state.profile === item && !sim.state.listOpen,
      'profile ' + item + ' ends the boost ' + show(sim.state));
    check(r.say === 'Profile ' + ['normal', 'cool'][item] + ', boost ended, fan speed 1', 'profile say ' + show(r));
  }
});

group('mode toggle', (check) => {
  const sim = newSim();
  let r = click(sim, 'main', 'mode');
  check(sim.state.mode === 'manual' && r.changed && r.say === 'Mode manual', 'auto -> manual');
  check(drawnKeys(sim, 'main').includes('mode_manual'), 'mode_manual drawn');
  r = click(sim, 'main', 'mode');
  check(sim.state.mode === 'auto' && r.say === 'Mode auto', 'manual -> auto');
  check(sim.state.speed === 2, 'speed unchanged by the mode');
});

// mode_button.h LOOK_TEMP: MANUAL and the clock
const look = (sim) => drawnKeys(sim, 'main').filter((k) => k.startsWith('mode')).join('+');
const CLOCK = 'mode_manual+modeclock';

group('clock look: minus / plus / BOOST in auto show it, nothing at the limits', (check) => {
  for (const [btn, speed, said] of [['minus', 1, 'Fan speed 1'], ['plus', 3, 'Fan speed 3'], ['boost', 3, 'Boost, 20 minutes']]) {
    const sim = newSim();
    const r = click(sim, 'main', btn, 0);
    check(sim.state.mode === 'auto' && sim.state.temp && sim.state.schedule === 2 && sim.state.speed === speed, btn + ' ' + show(sim.state));
    check(r.changed && r.say === said, btn + ': the spoken text as before ' + show(r));
    check(look(sim) === CLOCK, btn + ' drawn ' + look(sim));
  }
  for (const [btn, speed] of [['minus', 0], ['plus', 3]]) {
    const sim = createSim({ ...MANIFEST, start: { ...START, speed } });
    const r = click(sim, 'main', btn, 0);
    check(!sim.state.temp && sim.state.speed === speed && r.say === undefined && look(sim) === 'mode_auto', btn + ' at the limit: AUTO stays ' + show(sim.state));
  }
  // the picture order, and the pressed look: the MANUAL one, the clock stays
  const sim = newSim();
  click(sim, 'main', 'plus', 0);
  check(drawnKeys(sim, 'main').join() === 'base,wifiicon_on,fan3,mode_manual,modeclock,profile0', 'picture ' + drawnKeys(sim, 'main'));
  sim.down('main', ...centre(rectOf('main', 'mode')), 0);
  check(drawnKeys(sim, 'main').join() === 'base,wifiicon_on,fan3,mode_manual,modeclock,profile0,mode_manual_p', 'pressed ' + drawnKeys(sim, 'main'));
  check(sim.cancel() === true && sim.state.temp, 'a drag: no click, the clock stays');
  // a manifest that starts with the clock
  const st = createSim({ ...MANIFEST, start: { ...START, temp: true } });
  check(look(st) === CLOCK && st.nextChange(0) === Infinity, 'start with the clock ' + look(st));
});

group('clock look: one press goes back to auto and the speed from before', (check) => {
  const sim = newSim();
  click(sim, 'main', 'minus', 0);
  click(sim, 'main', 'minus', 0);                   // 2 -> 1 -> 0: the first speed counts
  let r = click(sim, 'main', 'mode', 0);
  check(sim.state.mode === 'auto' && !sim.state.temp && sim.state.schedule === null && sim.state.speed === 2, 'back to 2 ' + show(sim.state));
  check(r.changed && r.say === 'Mode auto, fan speed 2', 'say ' + show(r));
  check(look(sim) === 'mode_auto', 'AUTO drawn ' + look(sim));
  // from there a press is lasting MANUAL again
  r = click(sim, 'main', 'mode', 0);
  check(sim.state.mode === 'manual' && r.say === 'Mode manual' && look(sim) === 'mode_manual', 'then manual ' + show(r));
  // a speed stepped back to the schedule's is still set by hand
  const s2 = newSim();
  click(s2, 'main', 'plus', 0); click(s2, 'main', 'minus', 0);
  check(s2.state.speed === 2 && look(s2) === CLOCK, 'plus, minus: speed 2, still the clock');
  // boost on top of a speed set by hand: the press ends it, the schedule's speed (not the one before the boost)
  const s3 = newSim();
  click(s3, 'main', 'minus', 0); click(s3, 'main', 'boost', 0);
  r = click(s3, 'main', 'mode', 1000);
  check(s3.state.boost === null && !s3.state.temp && s3.state.speed === 2, 'boost ended ' + show(s3.state));
  check(r.say === 'Mode auto, boost ended, fan speed 2', 'say ' + show(r));
});

group('clock look: how a boost ends', (check) => {
  // started on the schedule: runs out -> schedule, no clock
  let sim = newSim();
  click(sim, 'main', 'boost', 0);
  click(sim, 'main', 'boost', 0);                   // extended: still from the schedule
  for (let m = 4; m < 40; m += 4) keepAlive(sim, m * MIN);
  sim.tick(40 * MIN - 1);
  check(sim.state.boost && look(sim) === CLOCK, 'the clock while it runs');
  check(sim.tick(40 * MIN) && sim.state.boost === null && !sim.state.temp && sim.state.schedule === null && sim.state.speed === 2,
    'ran out: schedule ' + show(sim.state));
  check(look(sim) === 'mode_auto', 'AUTO drawn ' + look(sim));
  // started with the clock shown: runs out -> the speed before, still the clock
  sim = newSim();
  click(sim, 'main', 'minus', 0); click(sim, 'main', 'boost', 0);
  for (let m = 4; m < 20; m += 4) keepAlive(sim, m * MIN);
  sim.tick(20 * MIN);
  check(sim.state.boost === null && sim.state.speed === 1 && sim.state.schedule === 2 && look(sim) === CLOCK, 'ran out: speed 1, clock ' + show(sim.state));
  // ended by minus / plus: the speed before, the clock stays also from the schedule
  for (const btn of ['minus', 'plus']) {
    sim = newSim();
    click(sim, 'main', 'boost', 0);
    const r = click(sim, 'main', btn, 0);
    check(sim.state.boost === null && sim.state.speed === 2 && look(sim) === CLOCK && r.say === 'Boost ended, fan speed 2', btn + ' ' + show(sim.state));
    // and the next boost is no longer one from the schedule
    click(sim, 'main', 'boost', 0);
    sim.down('main', ...centre(rectOf('main', 'minus')), 0);
    sim.tick(20 * MIN);
    check(sim.state.boost === null && look(sim) === CLOCK, btn + ', boost again, ran out: clock ' + show(sim.state));
  }
  // ended by a profile: as when it runs out (endBoost())
  sim = newSim();
  click(sim, 'main', 'boost', 0);
  sim.key('main', 'p', 0);
  check(sim.state.boost === null && look(sim) === 'mode_auto' && sim.state.speed === 2, 'profile, from the schedule: AUTO ' + show(sim.state));
  sim = newSim();
  click(sim, 'main', 'minus', 0); click(sim, 'main', 'boost', 0);
  sim.key('main', 'p', 0);
  check(sim.state.boost === null && look(sim) === CLOCK && sim.state.speed === 1, 'profile, with the clock: clock ' + show(sim.state));
});

group('clock look: never in lasting manual; a profile alone does not touch it', (check) => {
  const sim = newSim();
  click(sim, 'main', 'mode', 0);
  for (const btn of ['plus', 'minus', 'minus', 'boost', 'boost', 'minus', 'boost', 'plus']) {
    click(sim, 'main', btn, 0);
    check(!sim.state.temp && sim.state.schedule === null && look(sim) === 'mode_manual', btn + ' in manual ' + show(sim.state));
  }
  sim.key('main', 'p', 0);
  check(look(sim) === 'mode_manual', 'profile in manual');
  const r = click(sim, 'main', 'mode', 0);
  check(sim.state.speed === 1 && r.say === 'Mode auto' && look(sim) === 'mode_auto', 'manual -> auto: speed as it is ' + show(r));
  sim.key('main', 'p', 0);
  check(look(sim) === 'mode_auto', 'profile in auto: no clock');
  click(sim, 'main', 'plus', 0);
  sim.key('main', 'p', 0);
  check(look(sim) === CLOCK && sim.state.speed === 2, 'profile with the clock: it stays');
});

group('clock look: keys + - b m, idle reset, not pressable', (check) => {
  const sim = newSim();
  for (const k of ['+', '-', 'b']) {
    sim.reset();
    sim.key('main', k, 0);
    check(look(sim) === CLOCK, k + ' ' + look(sim));
    const r = sim.key('main', 'm', 0);
    check(look(sim) === 'mode_auto' && sim.state.speed === 2 && sim.state.boost === null, k + ' m ' + show(sim.state));
    check(r.say === (k === 'b' ? 'Mode auto, boost ended, fan speed 2' : 'Mode auto, fan speed 2'), k + ' m say ' + show(r));
  }
  // idle: also when only the clock differs from the start
  sim.reset();
  sim.key('main', '+', 0); sim.key('main', '-', 0);
  check(sim.state.speed === 2 && sim.nextChange(0) === 5 * MIN, 'only the clock differs: the reset is due ' + sim.nextChange(0));
  check(sim.tick(5 * MIN) && !sim.state.temp && sim.state.schedule === null && look(sim) === 'mode_auto', 'reset clears it ' + show(sim.state));
  // the clock takes no press of its own (right of the mode button)
  sim.key('main', '+', 0);
  const [x, y, w] = rectOf('main', 'mode');
  check(sim.hit('main', x + w + 12, y + 12) === null, 'nothing pressable right of the button');
});

group('profile list: open, select, close', (check) => {
  const sim = newSim();
  let r = click(sim, 'main', 'profile');
  check(sim.state.listOpen && r.changed && r.say === 'Profile list open', 'opens ' + show(r));
  check(drawnKeys(sim, 'main').join() === 'base,wifiicon_on,fan2,mode_auto,profile0,list0', 'list drawn last ' + drawnKeys(sim, 'main'));
  r = click(sim, 'main', 'item2');
  check(sim.state.profile === 2 && !sim.state.listOpen && r.say === 'Profile warm', 'select item 2 ' + show(r));
  // A click on the closed button again closes it, no change
  click(sim, 'main', 'profile');
  r = click(sim, 'main', 'profile');
  check(!sim.state.listOpen && sim.state.profile === 2 && r.say === 'Profile list closed', 'button closes the list');
  // Outside click on nothing: closes, nothing else
  click(sim, 'main', 'profile');
  const before = JSON.stringify({ ...sim.state, listOpen: false });
  const changed = sim.down('main', 240, 250, 0);
  check(changed && !sim.state.listOpen && sim.state.pressed === null, 'press outside closes the list at once, nothing pressed');
  r = sim.up('main', 240, 250, 0);
  check(!r.changed && JSON.stringify(sim.state) === before, 'release outside: nothing else ' + show(sim.state));
  // Press inside the list's frame but between items: the nearest item by height
  click(sim, 'main', 'profile');
  check(sim.hit('main', 352, 62) === 'item0' && sim.hit('main', 352, 188) === 'item2', 'list frame -> nearest item');
  r = clickAt(sim, 'main', 352, 188);
  check(sim.state.profile === 2 && !sim.state.listOpen, 'frame click selects the nearest item');
  // With the list closed, list items are not pressable
  check(sim.hit('main', 400, 125) === null, 'closed list: no item hit');
  // Firmware (LVGL focus): a press on another button closes the list and the button acts
  click(sim, 'main', 'profile');
  r = click(sim, 'main', 'plus');
  check(!sim.state.listOpen && sim.state.speed === 3 && r.say === 'Fan speed 3', 'plus with the list open: list closed, plus works');
});

group('profile list: closed on a page change wish', (check) => {
  const sim = newSim();
  click(sim, 'main', 'profile');
  const closed = sim.down('main', ...centre(DOTS[2]), 0);
  let r = sim.up('main', ...centre(DOTS[2]), 0);
  check(closed && r.page === 'settings' && !sim.state.listOpen, 'dot closes the list ' + show(r));
  click(sim, 'main', 'profile');
  check(sim.closeList() === true && !sim.state.listOpen, 'closeList() closes it');
  check(sim.closeList() === false, 'closeList() on a closed list');
  click(sim, 'main', 'profile');
  sim.down('settings', 5, 5, 0);
  check(!sim.state.listOpen, 'input on another page closes it');
  click(sim, 'main', 'profile');
  r = sim.key('main', '+', 0);
  check(!sim.state.listOpen && sim.state.speed === 3, 'a key closes it and acts');
});

group('dots: page wishes', (check) => {
  const sim = newSim();
  const pages = PAGES;
  for (const from of pages) {
    for (let i = 0; i < 4; i++) {
      const r = click(sim, from, 'dot' + i);
      if (pages[i] === from) check(r.page === undefined && !r.changed, from + ': own dot asks nothing');
      else check(r.page === pages[i] && r.say === 'Page ' + pages[i], from + ' dot' + i + ' -> ' + show(r));
    }
  }
  check(sim.hit('performance', 300, 300) === null, 'performance: only dots');
  check(drawnKeys(sim, 'performance').join() === 'base', 'performance draws the base only');
});

group('slider: mapping, ends, clamping, drag threshold', (check) => {
  const sim = newSim();
  const slide = (x0, xs) => {
    check(sim.sliderStart('settings', x0, 63, 0), 'sliderStart at ' + x0);
    for (const x of xs) sim.sliderMove(x, 0);
    return sim.sliderEnd(0);
  };
  let r = slide(70, []);
  check(sim.state.brightness === 5 && r.say === 'Brightness 5 percent', 'tap at x(5%) ' + show(r));
  r = slide(384, []);
  check(sim.state.brightness === 100 && r.say === 'Brightness 100 percent', 'tap at x(100%)');
  slide(0 + 40, [0]);
  check(sim.state.brightness === 5, 'clamped at 5');
  slide(419, [479]);
  check(sim.state.brightness === 100, 'clamped at 100');
  // lv_slider.c: (dx * 95 + 157) / 314 + 5
  for (const x of [70, 71, 73, 74, 100, 227, 300, 383, 384]) {
    slide(x, []);
    const want = Math.max(5, Math.min(100, Math.floor(((x - 70) * 95 + 157) / 314) + 5));
    check(sim.state.brightness === want, 'x ' + x + ' -> ' + sim.state.brightness + ', want ' + want);
  }
  // A move under 10 px does not move the knob; then it follows
  slide(227, []);
  const v = sim.state.brightness;
  sim.sliderStart('settings', 227, 63, 0);
  check(!sim.sliderMove(236, 0) && sim.state.brightness === v, 'move of 9 px: no change');
  check(sim.sliderMove(237, 0) && sim.state.brightness !== v, 'move of 10 px: follows');
  sim.sliderEnd(0);
  check(!sim.sliderStart('settings', 240, 300, 0), 'not on the slider');
  check(!sim.sliderStart('main', 227, 63, 0), 'not on the main page');
  check(sim.sliderStart('settings', 227, 40, 0), 'extended press area');
  sim.sliderEnd(0);
  // The slider band is a piece per value, after the value text
  slide(227, []);
  check(drawnKeys(sim, 'settings').slice(-2).join() === 'pct' + p3(sim.state.brightness) + ',sl' + p3(sim.state.brightness),
    'pct + sl pieces ' + drawnKeys(sim, 'settings'));
  check(sim.down('settings', 227, 63, 0) === false && sim.state.pressed === null, 'down() leaves the slider to sliderStart()');
  sim.up('settings', 227, 63, 0);
  const s2 = newSim();
  check(s2.sliderMove(100, 0) === false && eq(s2.sliderEnd(0), { changed: false }), 'move / end without start');
  // Slider input counts as activity at its own time
  const s3 = newSim();
  s3.sliderStart('settings', 100, 63, 0);
  s3.sliderMove(200, 2 * MIN);
  s3.sliderEnd(4 * MIN);
  check(!s3.tick(9 * MIN - 1) && s3.state.brightness !== 60, 'no idle reset before 5 min after sliderEnd');
  check(s3.tick(9 * MIN) && s3.state.brightness === 60, 'idle reset 5 min after sliderEnd');
});

group('settings: switch, steppers disabled when off', (check) => {
  const sim = newSim();
  let r = click(sim, 'settings', 'startPlus');
  check(sim.state.night.start === 1350 && r.say === 'Screen off from 22:30 until 06:00', 'start + ' + show(r));
  r = click(sim, 'settings', 'switch');
  check(!sim.state.night.on && r.say === 'Night mode off' && r.changed, 'switch off');
  const keys = drawnKeys(sim, 'settings');
  check(keys.join() === 'base,devinfo_on,night_off,timeoff2230,timeoff0600,sw_off,pct060,sl060', 'off look ' + keys);
  for (const s of ['startMinus', 'startPlus', 'endMinus', 'endPlus']) {
    const [x, y] = centre(rectOf('settings', s));
    check(sim.hit('settings', x, y) === null, s + ' not pressable while off');
    r = click(sim, 'settings', s);
    check(!r.changed && sim.state.night.start === 1350 && sim.state.night.end === 360, s + ' does nothing while off');
  }
  r = click(sim, 'settings', 'switch');
  check(sim.state.night.on && r.say === 'Night mode on', 'switch on');
  r = click(sim, 'settings', 'endMinus');
  check(sim.state.night.end === 330, 'end - works again');
});

// Second transcription of night_step_time() (src/screen/night_window.h), written apart from sim.js
function refStep(value, delta, other) {
  let next = value + delta * 30;
  while (next < 0) next += 1440;
  while (next >= 1440) next -= 1440;
  if (next === other) {
    next += delta * 30;
    while (next < 0) next += 1440;
    while (next >= 1440) next -= 1440;
  }
  return next;
}

group('night steppers: every start x end x direction x field', (check) => {
  const sim = newSim();
  let bad = 0, n = 0;
  for (let s = 0; s < 1440; s += 30) {
    for (let e = 0; e < 1440; e += 30) {
      for (const [name, field, delta] of [['startMinus', 'start', -1], ['startPlus', 'start', 1], ['endMinus', 'end', -1], ['endPlus', 'end', 1]]) {
        sim.state.night.on = true;
        sim.state.night.start = s;
        sim.state.night.end = e;
        click(sim, 'settings', name);
        const want = field === 'start' ? { start: refStep(s, delta, e), end: e } : { start: s, end: refStep(e, delta, s) };
        const got = { start: sim.state.night.start, end: sim.state.night.end };
        n++;
        if (!eq(got, want) || nightStepTime(field === 'start' ? s : e, delta, field === 'start' ? e : s) !== want[field]) {
          if (bad++ < 5) check(false, name + ' at ' + s + '/' + e + ': ' + show(got) + ' want ' + show(want));
        }
      }
    }
  }
  check(n === 48 * 48 * 4, 'cases ' + n);
  check(bad === 0, bad + ' mismatches');
  // Spot checks from the header's comment
  check(refStep(1410, 1, 600) === 0 && refStep(0, -1, 600) === 1410 && refStep(1320, 1, 1350) === 1380, 'reference spot checks');
});

group('language button: order and wrap', (check) => {
  const sim = newSim();
  const order = ['en', 'de', 'fr', 'it', 'nl', 'es'];
  const names = ['English', 'Deutsch', 'Français', 'Italiano', 'Nederlands', 'Español'];
  for (let i = 0; i < 6; i++) {
    const r = click(sim, 'settings', 'lang', 0, order[i]);
    const next = (i + 1) % 6;
    check(r.lang === order[next] && r.say === 'Language ' + names[next], order[i] + ' -> ' + show(r));
  }
  check(click(sim, 'settings', 'lang', 0, 'es').lang === 'en' && click(sim, 'settings', 'lang', 0, 'nl').lang === 'es',
    'from the lang argument, not from what was drawn');
  const [x, y] = centre(rectOf('settings', 'lang'));
  sim.down('settings', x, y, 0);
  check(drawnKeys(sim, 'settings').at(-1) === 'langbtn_p', 'pressed language button drawn last');
  sim.cancel();
});

group('press, cancel, release', (check) => {
  const sim = newSim();
  const [px, py] = centre(rectOf('main', 'plus'));
  check(sim.down('main', px, py, 0) === true && sim.state.pressed === 'plus', 'down shows the pressed piece');
  check(drawnKeys(sim, 'main').join() === 'base,wifiicon_on,fan2,mode_auto,profile0,plus_p', 'plus_p drawn ' + drawnKeys(sim, 'main'));
  check(sim.cancel() === true && sim.state.pressed === null, 'cancel clears it');
  let r = sim.up('main', px, py, 0);
  check(!r.changed && sim.state.speed === 2, 'up after cancel: no click');
  // Release elsewhere: LVGL press lock, the pressed button is clicked
  sim.down('main', px, py, 0);
  r = sim.up('main', 240, 250, 0);
  check(r.changed && sim.state.speed === 3, 'release off the button still clicks it (press lock) ' + show(r));
  check(sim.down('main', 240, 250, 0) === false && sim.state.pressed === null, 'down on nothing');
  r = sim.up('main', 240, 250, 0);
  check(!r.changed, 'up on nothing');
  sim.reset();
  const [mx, my] = centre(rectOf('main', 'mode'));
  sim.down('main', mx, my, 0);
  check(drawnKeys(sim, 'main').join() === 'base,wifiicon_on,fan2,mode_auto,profile0,mode_auto_p', 'mode pressed ' + drawnKeys(sim, 'main'));
  sim.cancel();
  check(sim.down('main', ...centre(DOTS[1]), 0) === false, 'a dot has no pressed look');
  check(sim.cancel() === false, 'cancel without a pressed piece');
  const [sx, sy] = centre(rectOf('settings', 'startPlus'));
  sim.down('settings', sx, sy, 0);
  check(drawnKeys(sim, 'settings').at(-1) === 'startPlus_p', 'stepper pressed drawn last');
  sim.cancel();
  check(sim.state.night.start === 1320, 'cancelled stepper did nothing');
});

group('idle reset after 5 minutes', (check) => {
  const sim = newSim();
  const t0 = 100000;
  click(sim, 'main', 'mode', t0);                   // manual
  click(sim, 'main', 'plus', t0);
  click(sim, 'main', 'item1', t0);                  // list closed: nothing
  click(sim, 'main', 'profile', t0);
  click(sim, 'settings', 'switch', t0);             // closes the list too
  click(sim, 'main', 'boost', t0);
  sim.sliderStart('settings', 100, 63, t0); sim.sliderMove(200, t0); sim.sliderEnd(t0);
  click(sim, 'main', 'profile', t0);
  sim.tick(t0 + 5 * MIN - 1);                       // the boost minutes change, nothing else
  check(sim.state.listOpen && sim.state.boost && sim.state.speed === 3 && sim.state.mode === 'manual' && !sim.state.night.on,
    'no reset before 5 min ' + show(sim.state));
  const r = sim.tick(t0 + 5 * MIN);
  check(r === true, 'reset changes the picture');
  check(typeof r === 'boolean', 'tick returns only a boolean (no page / language wish)');
  check(eq({ ...sim.state, night: { ...sim.state.night } },
    { speed: 2, boost: null, mode: 'auto', temp: false, schedule: null, profile: 0, listOpen: false, brightness: 60,
      night: { on: true, start: 1320, end: 360 }, wifi: true, portal: null, msg: false, pressed: null }), 'back to start ' + show(sim.state));
  check(!sim.tick(t0 + 20 * MIN), 'nothing later');
  // A key counts as input
  sim.key('main', '+', 0);
  sim.key('main', 'p', 4 * MIN);
  check(!sim.tick(8 * MIN) && sim.state.speed === 3, 'key restarted the idle time');
  check(sim.tick(9 * MIN) && sim.state.speed === 2, 'reset 5 min after the last key');
  // Not while a finger is down
  const s2 = newSim();
  s2.down('main', ...centre(rectOf('main', 'plus')), 0);
  check(!s2.tick(10 * MIN) && s2.state.pressed === 'plus', 'no reset while pressed');
  // reset()
  s2.cancel();
  click(s2, 'main', 'plus', 0);
  s2.reset();
  check(s2.state.speed === 2 && s2.state.pressed === null, 'reset()');
});

group('keys on the main page', (check) => {
  const sim = newSim();
  let r = sim.key('main', '+', 0);
  check(sim.state.speed === 3 && r.changed && r.say === 'Fan speed 3', '+');
  r = sim.key('main', '-', 0);
  check(sim.state.speed === 2 && r.say === 'Fan speed 2', '-');
  r = sim.key('main', 'b', 0);
  check(sim.state.boost && sim.state.boost.until === 20 * MIN && r.say === 'Boost, 20 minutes', 'b ' + show(r));
  r = sim.key('main', 'm', 0);
  check(sim.state.mode === 'auto' && !sim.state.boost && r.say === 'Mode auto, boost ended, fan speed 2', 'm during a boost: back to auto ' + show(r));
  r = sim.key('main', 'm', 0);
  check(sim.state.mode === 'manual' && r.say === 'Mode manual', 'm in auto: manual ' + show(r));
  sim.key('main', 'b', 0);
  r = sim.key('main', 'p', 0);
  check(sim.state.profile === 1 && !sim.state.listOpen && sim.state.boost === null && r.say === 'Profile cool, boost ended, fan speed 2', 'p ' + show(r));
  sim.key('main', 'p', 0);
  sim.key('main', 'p', 0);
  check(sim.state.profile === 0, 'p wraps');
  r = sim.key('main', 'x', 0);
  check(!r.changed && r.say === undefined, 'other key');
  r = sim.key('settings', '+', 0);
  check(!r.changed && sim.state.speed === 2, 'keys do nothing on settings');
  r = sim.key('performance', 'b', 0);
  check(!r.changed && sim.state.boost === null, 'keys do nothing on performance');
});

group('draw: piece order for a few states', (check) => {
  const sim = newSim();
  check(drawnKeys(sim, 'main').join() === 'base,wifiicon_on,fan2,mode_auto,profile0', 'main start ' + drawnKeys(sim, 'main'));
  const ctx = fakeCtx();
  sim.draw(ctx, 'settings', 'en', IMAGES);
  const pieces = ctx.ops.filter((o) => o.op === 'piece');
  check(pieces.map((o) => o.key).join() === 'devinfo_on,night_on,time2200,time0600,sw_on,pct060,sl060', 'settings start ' + pieces.map((o) => o.key));
  check(pieces[2].dx === 100 && pieces[3].dx === 100 + TIME_END_DX, 'end time moved by timeEndDx ' + pieces[3].dx);
  // Stepper pressed: after the slider piece
  const sp = newSim();
  sp.down('settings', ...centre(rectOf('settings', 'endPlus')), 0);
  check(drawnKeys(sp, 'settings').slice(-2).join() === 'sl060,endPlus_p', 'pressed piece after the slider ' + drawnKeys(sp, 'settings'));
  // Boost minutes from draw()'s own `now`, else from the latest time seen
  const sb = newSim();
  click(sb, 'main', 'boost', 0);
  check(drawnKeys(sb, 'main', 'en', 5 * MIN)[3] === 'timer15', 'draw at +5 min shows 15 without a tick');
  check(drawnKeys(sb, 'main', 'en', 5 * MIN - 1)[3] === 'timer16', 'draw 1 ms earlier shows 16');
  check(drawnKeys(sb, 'main')[3] === 'timer20', 'no now: the latest time seen (the press)');
  sb.tick(3 * MIN);
  check(drawnKeys(sb, 'main')[3] === 'timer17', 'no now: the latest tick');
  check(drawnKeys(sb, 'main', 'en', 30 * MIN).join() === 'base,wifiicon_on,fanboost,mode_manual,modeclock,profile0', 'past the end, not ticked: no timer piece');
  // Boost, manual, profile 1 pressed, list open
  const t0 = 0;
  click(sim, 'main', 'mode', t0);
  click(sim, 'main', 'boost', t0);
  sim.key('main', 'p', t0);                         // profile 1 ends the boost
  click(sim, 'main', 'boost', t0);
  sim.tick(t0 + 3 * MIN);
  click(sim, 'main', 'profile', t0 + 3 * MIN);
  sim.down('main', ...centre(rectOf('main', 'profile')), t0 + 3 * MIN);
  check(drawnKeys(sim, 'main').join() === 'base,wifiicon_on,fanboost,timer17,mode_manual,profile1,profile1_p,list1',
    'boost + manual + pressed + list ' + drawnKeys(sim, 'main'));
  sim.cancel();
  // Boost pressed piece drawn after the state pieces
  sim.down('main', ...centre(rectOf('main', 'boost')), t0 + 3 * MIN);
  check(drawnKeys(sim, 'main').join() === 'base,wifiicon_on,fanboost,timer17,mode_manual,profile1,boost_p', 'boost_p ' + drawnKeys(sim, 'main'));
  // Missing pieces are skipped without an error
  const bare = createSim({ ...MANIFEST, pieces: { common: {}, lang: {} }, draw: {} });
  const c2 = fakeCtx();
  bare.draw(c2, 'settings', 'en', IMAGES);
  bare.draw(c2, 'main', 'en', IMAGES);
  bare.draw(c2, 'network', 'en', IMAGES);
  check(c2.ops.length === 3 && c2.ops.every((o) => o.op === 'base'), 'empty manifest: base only ' + show(c2.ops));
});

group('draw: the pressed option of the open list', (check) => {
  const sim = newSim();
  click(sim, 'main', 'profile');
  const [x, y] = centre(rectOf('main', 'item1'));
  check(sim.down('main', x, y, 0), 'press on an option changes the picture');
  check(drawnKeys(sim, 'main').join() === 'base,wifiicon_on,fan2,mode_auto,profile0,list0,list0_p1', 'pressed option after the list ' + drawnKeys(sim, 'main'));
  check(sim.cancel() === true, 'cancel clears the pressed option');
  check(drawnKeys(sim, 'main').join() === 'base,wifiicon_on,fan2,mode_auto,profile0,list0', 'list without the pressed option ' + drawnKeys(sim, 'main'));
  sim.down('main', x, y, 0);
  sim.up('main', x, y, 0);
  check(drawnKeys(sim, 'main').join() === 'base,wifiicon_on,fan2,mode_auto,profile1', 'after the click: list closed, profile 1 ' + drawnKeys(sim, 'main'));
});

group('draw: every key the module can draw is a contract key', (check) => {
  // Pieces that answer every key, so the module's lookups can be recorded
  const asked = new Set();
  const any = () => new Proxy({}, { get(_, k) { if (typeof k === 'string') asked.add(k); return [0, 0, 1, 1, 0, 0]; } });
  const sim = createSim({ ...MANIFEST, pieces: { common: any(), lang: any() } });
  const ctx = { drawImage() {} };
  const s = sim.state;
  const pressable = { main: ['minus', 'plus', 'boost', 'mode', 'profile', 'item0', 'item1', 'item2', 'dot0'], settings: ['startMinus', 'startPlus', 'endMinus', 'endPlus', 'lang', 'switch', 'dot1'],
    network: ['netswitch', 'setup', 'msgCancel', 'msgOff', 'dot2'] };
  for (const wifi of [true, false]) {
    s.wifi = wifi;
    sim.draw(ctx, 'main', 'en', IMAGES);
    sim.draw(ctx, 'settings', 'en', IMAGES);
    for (let m = 0; m <= 10; m++) {
      for (const msg of [false, true]) {
        for (const pressed of [null, ...pressable.network]) {
          Object.assign(s, { msg, pressed, portal: m ? { idleEnd: m * MIN, joinEnd: null } : null });
          sim.draw(ctx, 'network', 'en', IMAGES, 0);
        }
      }
    }
  }
  Object.assign(s, { wifi: true, msg: false, portal: null, pressed: null });
  for (const speed of [0, 1, 2, 3]) {
    for (const [mode, temp] of [['auto', false], ['auto', true], ['manual', false]]) {
      for (const profile of [0, 1, 2]) {
        for (const listOpen of [false, true]) {
          for (const pressed of [null, ...pressable.main]) {
            Object.assign(s, { speed, mode, temp, profile, listOpen, pressed, boost: null });
            sim.draw(ctx, 'main', 'en', IMAGES);
          }
        }
      }
    }
  }
  s.pressed = null;
  s.listOpen = false;
  for (let m = 1; m <= 120; m++) {
    s.boost = { until: m * MIN, prev: 2 };
    sim.tick(0);
    sim.draw(ctx, 'main', 'en', IMAGES);
  }
  s.boost = null;
  for (const on of [true, false]) {
    for (let t = 0; t < 1440; t += 30) {
      for (const pressed of [null, ...pressable.settings]) {
        Object.assign(s, { pressed, brightness: 5 + (t / 30) * 2 });
        Object.assign(s.night, { on, start: t, end: (t + 690) % 1440 });
        sim.draw(ctx, 'settings', 'en', IMAGES);
      }
    }
  }
  for (let v = 5; v <= 100; v++) { s.brightness = v; sim.draw(ctx, 'settings', 'en', IMAGES); }
  const extra = [...asked].filter((k) => !CONTRACT_KEYS.has(k));
  const unused = [...CONTRACT_KEYS].filter((k) => !asked.has(k));
  check(extra.length === 0, 'keys not in the contract: ' + extra.slice(0, 10).join(', '));
  check(unused.length === 0, 'contract keys never drawn: ' + unused.slice(0, 10).join(', '));
  check(CONTRACT_KEYS.size === 5 + 99 + 3 + 1 + 96 + 96 + 2 + 96 + 4 + 4 + 16 + 9 + 7 + 10 + 5, 'contract key count ' + CONTRACT_KEYS.size);
});

group('slider cancel: the value from before sliderStart', (check) => {
  const sim = newSim();
  check(sim.sliderCancel() === false, 'no slider mode: false');
  check(sim.sliderStart('settings', 227, 63, 0), 'start');
  sim.sliderMove(100, 0);
  check(sim.state.brightness !== 60, 'moved ' + sim.state.brightness);
  check(sim.sliderCancel() === true && sim.state.brightness === 60, 'cancel puts 60 back, picture changed');
  check(eq(sim.sliderEnd(0), { changed: false }) && !sim.sliderMove(300, 0), 'slider mode ended');
  check(sim.sliderStart('settings', 227, 63, 0) && sim.sliderCancel() === false && sim.state.brightness === 60,
    'cancel without a move: no change');
  check(sim.nextChange(0) === Infinity, 'start state after cancel: nothing pending');
});

// nextChange() is right when tick() changes nothing just before it and changes the picture at it
function walk(check, sim, t, name, steps = 400) {
  let n = 0;
  for (; n < steps; n++) {
    const next = sim.nextChange(t);
    if (next === Infinity) break;
    if (next > t) check(!sim.tick(next - 1), name + ': no change 1 ms before ' + next);
    check(sim.tick(next), name + ': change at ' + next);
    t = next;
  }
  return { t, n };
}

group('nextChange: boost minutes, end, 99 cap, idle', (check) => {
  // start state, no input: nothing pending
  let sim = newSim();
  check(sim.nextChange(0) === Infinity, 'fresh: Infinity');
  // input that leaves the start state unchanged: no idle time
  click(sim, 'main', 'profile', 0); click(sim, 'main', 'profile', 0);   // open, close
  check(sim.nextChange(0) === Infinity, 'start state after input: Infinity');
  // idle: 5 min after the last input
  click(sim, 'main', 'plus', 1000);
  check(sim.nextChange(1000) === 1000 + 5 * MIN, 'idle at +5 min ' + sim.nextChange(1000));
  check(sim.tick(1000 + 5 * MIN) && sim.nextChange(1000 + 5 * MIN) === Infinity, 'after the reset: Infinity');
  // while pressed / sliding: no idle time
  click(sim, 'main', 'plus', 0);
  sim.down('main', ...centre(rectOf('main', 'minus')), 0);
  check(sim.nextChange(0) === Infinity, 'pressed: no idle time');
  sim.cancel();
  check(sim.nextChange(0) === 5 * MIN, 'released: idle again');
  sim.sliderStart('settings', 227, 63, 0);
  check(sim.nextChange(0) === Infinity, 'sliding: no idle time');
  sim.sliderEnd(0);
  // boost: minute by minute, last minute, end
  sim = newSim();
  const t0 = 777;
  click(sim, 'main', 'boost', t0);
  check(sim.nextChange(t0) === t0 + MIN, 'first change at +1 min ' + (sim.nextChange(t0) - t0));
  keepAlive(sim, t0 + 19 * MIN);
  check(sim.nextChange(t0 + 19 * MIN) === t0 + 20 * MIN, 'last minute: the end');
  check(sim.nextChange(t0 + 19 * MIN + 59999) === t0 + 20 * MIN, 'last ms of the last minute: the end');
  check(sim.nextChange(t0 + 20 * MIN + 5) === t0 + 20 * MIN + 5, 'overdue end: now');
  // with idle input every 4 min: 20 changes, the last one the end
  const s2 = newSim();
  click(s2, 'main', 'boost', t0);
  let t = t0, changes = 0;
  for (let k = 0; k < 40 && s2.nextChange(t) !== Infinity; k++) {
    const next = s2.nextChange(t);
    keepAlive(s2, Math.max(t, next - 1));
    check(!s2.tick(next - 1) && s2.tick(next), 'boost change at +' + (next - t0));
    changes++; t = next;
  }
  check(changes === 20 && s2.state.boost === null, 'boost: 20 changes, then ended ' + changes);
  // above 99 minutes: 99 shown until 98 minutes are left
  const s3 = newSim();
  for (let i = 0; i < 6; i++) click(s3, 'main', 'boost', t0);     // 120 min
  check(s3.minutesLeft(t0) === 99, '99 shown');
  check(s3.nextChange(t0) === t0 + 5 * MIN, 'the idle reset comes first');
  s3.down('main', ...centre(rectOf('main', 'minus')), t0);   // a finger held down: no idle time
  check(s3.nextChange(t0) === t0 + 120 * MIN - 98 * MIN, 'next change when 98 min are left ' + (s3.nextChange(t0) - t0) / MIN);
  s3.cancel();
  // without input: the idle reset comes first and ends everything
  const r = walk(check, s3, t0, 'boost 120 min, no input');
  check(r.n === 1 && s3.state.boost === null && s3.nextChange(r.t) === Infinity, 'idle reset at +5 min, then nothing ' + show(r));
  // a finger held down (no idle reset): every change is announced exactly
  const s4 = newSim();
  for (let i = 0; i < 6; i++) click(s4, 'main', 'boost', t0);
  s4.down('main', ...centre(rectOf('main', 'minus')), t0);   // held down: boost changes only
  const r4 = walk(check, s4, t0, 'long boost, held');
  const n4 = r4.n, t4 = r4.t;
  check(s4.state.boost === null, 'long boost ended while held');
  check(n4 === 99 && t4 === t0 + 120 * MIN, 'long boost: 98 minute changes + the end at 120 min ' + n4 + ' ' + (t4 - t0) / MIN);
});

// ---------------------------------------------------------------- NETWORK page (screen_network.c)
const netKeys = (sim, now) => drawnKeys(sim, 'network', 'en', now).join();

group('network: start state and its picture', (check) => {
  const sim = newSim();
  check(netKeys(sim) === 'base,net_on,nettime_net', 'start ' + netKeys(sim));
  check(sim.hit('network', ...centre(rectOf('network', 'netswitch'))) === 'netswitch', 'switch hit');
  check(sim.hit('network', ...centre(rectOf('network', 'setup'))) === 'setup', 'START hit');
  check(sim.hit('network', ...centre(rectOf('network', 'msgCancel'))) === null, 'message buttons not there while closed');
  check(sim.hit('network', 240, 420) === null, 'OPERATION panel: nothing pressable');
  const ws = createSim({ ...MANIFEST, start: { ...MANIFEST.start, wifi: false } });
  check(!ws.state.wifi && netKeys(ws) === 'base,net_off,nettime_unit', 'a manifest starting with Wi-Fi off');
  const old = createSim({ ...MANIFEST, start: { speed: 2, mode: 'auto', profile: 0, brightness: 60, night: { on: true, start: 1320, end: 360 } } });
  check(old.state.wifi === true, 'no wifi in the manifest: on');
});

group('network: Wi-Fi switch, the question, CANCEL, TURN OFF, on again', (check) => {
  const sim = newSim();
  let r = click(sim, 'network', 'netswitch', 1000);
  check(sim.state.msg && sim.state.wifi && r.changed && r.say === 'Turn Wi-Fi off?', 'on -> the question ' + show(r));
  check(netKeys(sim) === 'base,net_on,nettime_net,msg', 'message drawn last ' + netKeys(sim));
  // CANCEL: closes, Wi-Fi stays on
  check(sim.down('network', ...centre(rectOf('network', 'msgCancel')), 1000) === true, 'CANCEL has a pressed look');
  check(netKeys(sim) === 'base,net_on,nettime_net,msg,msg_cancel_p', 'CANCEL pressed ' + netKeys(sim));
  r = sim.up('network', ...centre(rectOf('network', 'msgCancel')), 1000);
  check(!sim.state.msg && sim.state.wifi && r.changed && r.say === 'Wi-Fi on', 'CANCEL ' + show(r));
  check(netKeys(sim) === 'base,net_on,nettime_net', 'back to the page ' + netKeys(sim));
  // TURN OFF
  click(sim, 'network', 'netswitch', 1000);
  sim.down('network', ...centre(rectOf('network', 'msgOff')), 1000);
  check(netKeys(sim) === 'base,net_on,nettime_net,msg,msg_off_p', 'TURN OFF pressed ' + netKeys(sim));
  r = sim.up('network', ...centre(rectOf('network', 'msgOff')), 1000);
  check(!sim.state.msg && !sim.state.wifi && r.changed && r.say === 'Wi-Fi off', 'TURN OFF ' + show(r));
  check(netKeys(sim) === 'base,net_off,nettime_unit', 'off: status off, time from the unit ' + netKeys(sim));
  check(drawnKeys(sim, 'main')[1] === 'wifiicon_off', 'main page: icon without signal ' + drawnKeys(sim, 'main'));
  check(drawnKeys(sim, 'settings')[1] === 'devinfo_off', 'settings page: DEVICE offline ' + drawnKeys(sim, 'settings'));
  // off -> on at once, no question
  r = click(sim, 'network', 'netswitch', 1000);
  check(sim.state.wifi && !sim.state.msg && r.changed && r.say === 'Wi-Fi on', 'off -> on at once ' + show(r));
  check(netKeys(sim) === 'base,net_on,nettime_net' && drawnKeys(sim, 'main')[1] === 'wifiicon_on', 'on: connected, internet');
  // the switch has no pressed look
  check(sim.down('network', ...centre(rectOf('network', 'netswitch')), 1000) === false, 'switch: no pressed look');
  sim.cancel();
  check(!sim.state.msg, 'cancelled press on the switch: no question');
  // release elsewhere still clicks (press lock)
  sim.down('network', ...centre(rectOf('network', 'netswitch')), 1000);
  sim.up('network', 10, 470, 1000);
  check(sim.state.msg, 'release off the switch: the question');
});

group('network: the shade takes every press while the message is shown', (check) => {
  const sim = newSim();
  click(sim, 'network', 'netswitch', 0);
  for (const name of ['netswitch', 'setup', 'dot0', 'dot1', 'dot2']) {
    const [x, y] = centre(rectOf('network', name));
    check(sim.hit('network', x, y) === null, name + ' under the shade: no hit');
    check(sim.down('network', x, y, 0) === false, name + ': no pressed look');
    const r = sim.up('network', x, y, 0);
    check(!r.changed && r.page === undefined && r.say === undefined && sim.state.msg && sim.state.wifi && !sim.state.portal,
      name + ': nothing happens ' + show(r));
  }
  for (let y = 0; y < 480; y += 20) {
    for (let x = 0; x < 480; x += 20) {
      const h = sim.hit('network', x, y);
      if (h !== null && h !== 'msgCancel' && h !== 'msgOff') check(false, 'hit ' + h + ' at ' + x + ',' + y);
    }
  }
  // the site's page buttons: closeList() closes the message
  check(sim.closeList() === true && !sim.state.msg && sim.state.wifi, 'page change by the site closes the message');
  check(sim.closeList() === false, 'nothing to close');
  // a message button clicked after the message was closed does nothing
  click(sim, 'network', 'netswitch', 0);
  sim.down('network', ...centre(rectOf('network', 'msgOff')), 0);
  sim.closeList();
  const r = sim.up('network', ...centre(rectOf('network', 'msgOff')), 0);
  check(sim.state.wifi && !r.say, 'TURN OFF after the page was left: nothing ' + show(r));
});

group('network: setup portal START / STOP, minutes rounded up, close at 10 min', (check) => {
  const sim = newSim();
  const t0 = 5000;
  sim.down('network', ...centre(rectOf('network', 'setup')), t0);
  check(netKeys(sim) === 'base,net_on,nettime_net,setup_start_p', 'START pressed ' + netKeys(sim));
  let r = sim.up('network', ...centre(rectOf('network', 'setup')), t0);
  check(sim.state.portal && r.changed && r.say === 'Setup portal open, 10 minutes', 'START ' + show(r));
  check(netKeys(sim, t0) === 'base,net_on,nettime_net,portal,closes10', 'open: 10 min ' + netKeys(sim, t0));
  // (seconds + 59) / 60 with the seconds rounded up: 10 until 9 min are left
  for (let m = 10; m >= 1; m--) {
    const at = t0 + (10 - m) * MIN;
    check(sim.portalMinutes(at) === m && sim.portalMinutes(at + MIN - 1) === m, m + ' min shown for a whole minute');
    check(netKeys(sim, at + 30000).endsWith('closes' + p2(m)), 'closes' + p2(m) + ' drawn');
  }
  sim.down('network', ...centre(rectOf('network', 'setup')), t0 + 2 * MIN);
  check(netKeys(sim, t0 + 2 * MIN) === 'base,net_on,nettime_net,portal,closes08,setup_stop_p', 'STOP pressed ' + netKeys(sim, t0 + 2 * MIN));
  sim.cancel();
  // closes by itself at 10 min (a finger held elsewhere keeps the idle reset away)
  sim.down('main', ...centre(rectOf('main', 'minus')), t0);
  sim.tick(t0 + 10 * MIN - 1);
  check(sim.state.portal && netKeys(sim).endsWith('closes01'), 'open 1 ms before 10 min, 1 min shown');
  check(sim.tick(t0 + 10 * MIN) && sim.state.portal === null, 'closed at 10 min');
  check(netKeys(sim) === 'base,net_on,nettime_net', 'closed picture');
  sim.cancel();
  // STOP closes it
  click(sim, 'network', 'setup', t0);
  r = click(sim, 'network', 'setup', t0 + 3 * MIN);
  check(sim.state.portal === null && r.changed && r.say === 'Setup portal closed', 'STOP ' + show(r));
  // START with Wi-Fi off
  click(sim, 'network', 'netswitch', t0);
  click(sim, 'network', 'msgOff', t0);
  r = click(sim, 'network', 'setup', t0);
  check(sim.state.portal && !sim.state.wifi && netKeys(sim, t0) === 'base,net_off,nettime_unit,portal,closes10', 'START with Wi-Fi off ' + netKeys(sim, t0));
  // the message over an open portal: the portal beside the box
  click(sim, 'network', 'netswitch', t0);   // on again (joins: rule 5)
  click(sim, 'network', 'netswitch', t0);   // the question
  check(netKeys(sim, t0) === 'base,net_on,nettime_net,portal,closes01,msg,msgportalL,msgportalR', 'message over the portal ' + netKeys(sim, t0));
});

group('network: rule 5, joining while the portal is open closes it 60 s later', (check) => {
  const sim = newSim();
  const t0 = 0;
  click(sim, 'network', 'netswitch', t0);
  click(sim, 'network', 'msgOff', t0);
  click(sim, 'network', 'setup', t0);                 // open, Wi-Fi off
  click(sim, 'network', 'netswitch', t0 + 2 * MIN);   // on: joins
  check(sim.portalMinutes(t0 + 2 * MIN) === 1, 'closes in 1 min after the join ' + sim.portalMinutes(t0 + 2 * MIN));
  sim.down('main', ...centre(rectOf('main', 'minus')), t0 + 2 * MIN);
  check(sim.nextChange(t0 + 2 * MIN) === t0 + 3 * MIN, 'next change: the close 60 s after the join');
  check(!sim.tick(t0 + 3 * MIN - 1) && sim.tick(t0 + 3 * MIN) && sim.state.portal === null, 'closed 60 s after the join');
  sim.cancel();
  // a drop within the 60 s keeps it open: the 10 minutes count again
  const s2 = newSim();
  click(s2, 'network', 'netswitch', t0);
  click(s2, 'network', 'msgOff', t0);
  click(s2, 'network', 'setup', t0);
  click(s2, 'network', 'netswitch', t0 + MIN);        // join
  click(s2, 'network', 'netswitch', t0 + MIN + 10000); // the question
  click(s2, 'network', 'msgOff', t0 + MIN + 20000);   // drop
  check(s2.portalMinutes(t0 + MIN + 20000) === 9, 'after the drop: the idle limit again ' + s2.portalMinutes(t0 + MIN + 20000));
  // joined before START (the usual case): START gives the full 10 minutes
  const s3 = newSim();
  click(s3, 'network', 'setup', t0);
  check(s3.portalMinutes(t0 + 30000) === 10, 'START while connected: 10 min');
});

group('network: language, keys, dots, idle reset', (check) => {
  const sim = newSim();
  click(sim, 'network', 'setup', 0);
  click(sim, 'network', 'netswitch', 0);
  // the language changes only the atlas: the same pieces in every language
  const en = netKeys(sim, 0);
  for (const l of MANIFEST.langs) check(drawnKeys(sim, 'network', l, 0).join() === en, 'same pieces in ' + l);
  // keys are for the main page only
  for (const k of ['+', '-', 'b', 'm', 'p']) check(!sim.key('network', k, 0).changed, 'key ' + k + ' does nothing here');
  check(sim.state.msg && sim.state.speed === 2, 'state kept');
  click(sim, 'network', 'msgCancel', 0);
  // dots work while no message is shown
  const r = click(sim, 'network', 'dot0', 0);
  check(r.page === 'main' && r.say === 'Page main', 'dot0 -> main ' + show(r));
  // idle reset: start state, portal closed, Wi-Fi on
  click(sim, 'network', 'netswitch', 0);
  click(sim, 'network', 'msgOff', 0);
  check(sim.nextChange(0) === MIN, 'next: the portal minute ' + sim.nextChange(0));
  check(sim.tick(4 * MIN) && sim.state.portal && !sim.state.wifi, 'portal and Wi-Fi off kept for 4 min');
  check(sim.tick(5 * MIN) && sim.state.wifi && !sim.state.portal && !sim.state.msg, 'idle reset ' + show(sim.state));
  check(sim.nextChange(5 * MIN) === Infinity, 'nothing pending after the reset');
  // the message alone is not the start state
  const s2 = newSim();
  click(s2, 'network', 'netswitch', 0);
  check(s2.nextChange(0) === 5 * MIN && s2.tick(5 * MIN) && !s2.state.msg, 'message closed by the idle reset');
});

group('nextChange: the portal minutes (every change announced, none before)', (check) => {
  const sim = newSim();
  const t0 = 1234;
  click(sim, 'network', 'setup', t0);
  // idle reset first: then nothing
  check(sim.nextChange(t0) === t0 + MIN, 'first: 10 -> 9 at +1 min ' + (sim.nextChange(t0) - t0));
  // held down: 9 minute changes and the close
  sim.down('main', ...centre(rectOf('main', 'minus')), t0);
  const r = walk(check, sim, t0, 'portal');
  check(r.n === 10 && r.t === t0 + 10 * MIN && sim.state.portal === null, 'portal: 10 changes, closed at 10 min ' + show(r));
  sim.cancel();
  // boost and portal together: every change of both
  const s2 = newSim();
  click(s2, 'main', 'boost', t0);
  click(s2, 'network', 'setup', t0 + 30000);
  s2.down('main', ...centre(rectOf('main', 'minus')), t0 + 30000);
  const r2 = walk(check, s2, t0 + 30000, 'boost + portal');
  check(r2.n === 20 + 10 && s2.state.boost === null && s2.state.portal === null, 'boost + portal: 30 changes ' + show(r2));
  // overdue close: now
  const s3 = newSim();
  click(s3, 'network', 'setup', 0);
  s3.down('main', ...centre(rectOf('main', 'minus')), 0);
  check(s3.nextChange(11 * MIN) === 11 * MIN, 'overdue close: now');
});

group('texts: a translated table, English for a key it lacks', (check) => {
  const texts = {
    'sim.speed': 'L\u00fcftungsstufe {speed}',
    'sim.boost': 'BOOST, {min} Minuten',
    'sim.profile': 'Profil {profile}',
    'sim.profile.cool': 'k\u00fchl',
    'sim.page': 'Seite {page}',
    'sim.page.settings': 'Einstellungen',
  };
  const sim = createSim(MANIFEST, { texts });
  let r = sim.key('main', 'm', 0);
  check(r.say === 'Mode manual', 'a key the table lacks: English ' + show(r));
  r = sim.key('main', '+', 0);
  check(r.say === 'L\u00fcftungsstufe 3', '+ ' + show(r));
  r = sim.key('main', 'b', 0);
  check(r.say === 'BOOST, 20 Minuten', 'b ' + show(r));
  r = sim.key('main', 'p', 0);
  check(r.say === 'Profile k\u00fchl, boost ended, fan speed 3', 'a sentence the table lacks: English, with the translated name ' + show(r));
  sim.key('main', 'p', 0);
  sim.key('main', 'p', 0);
  r = sim.key('main', 'p', 0);
  check(r.say === 'Profil k\u00fchl', 'translated sentence with a translated name ' + show(r));
  r = click(sim, 'main', 'dot2', 0);
  check(r.page === 'settings' && r.say === 'Seite Einstellungen', 'page wish ' + show(r));
  // the rules are the same: same state as an English simulation after the same input
  const en = newSim();
  for (const k of ['m', '+', 'b', 'p', 'p', 'p', 'p']) en.key('main', k, 0);
  check(eq(en.state, sim.state), 'same state as in English');
  // a second simulation without texts stays English (no shared table)
  check(newSim().key('main', '+', 0).say === 'Fan speed 3', 'other simulation: English');
});

console.log((groups - failedGroups) + ' of ' + groups + ' groups passed, ' + checks + ' checks');
process.exit(failedGroups ? 1 : 0);
