// The mounting animation as numbers: the seven steps and poseAt(time), the
// place of every moving part, the camera view and the screen at that time.
// No DOM, no three.js, so it runs in plain node (tools/test_mounting.mjs).
// js/mounting_scene.js puts a pose on the model, js/mounting.js plays it.
//
// Units and axes as in js/devices.js: millimetres, x right, y up, z towards
// the viewer, origin at the centre of the mounted display, front of the glass
// at z = 0. A part's position is its way from its place in the finished
// assembly, so [0, 0, 0] is "mounted" for every part (the last pose is the
// wall device of js/devices.js). Angles in degrees.

// id: also the last word of the text keys of index.html, mount.<id>.title and
// mount.<id>.text (data-i18n) and of the list item, data-mount-step="<id>".
const LIST = [
  ['parts', 4],
  ['half', 8],
  ['plate', 6.5],
  ['cable', 6],
  ['turn', 6.5],
  ['frame', 4.5],
  ['start', 5.5],
];
let sum = 0;
export const STEPS = LIST.map(([id, duration]) => {
  const start = sum;
  sum += duration;
  return { id, key: 'mount.' + id, start, end: sum, duration };
});
export const TOTAL = sum;                // seconds

// The step at a time. A step boundary belongs to the step that begins there.
export function stepAt(time) {
  let i = 0;
  while (i < STEPS.length - 1 && time >= STEPS[i + 1].start) i++;
  return i;
}

// ---------------------------------------------------------------------------
// Tracks: [time, value] keys, a number or a list of numbers. Between two keys
// the value eases in and out; before the first and after the last it stays.
// at(step, share) is the time in a step, 1 = the first step, share 0 to 1.
// ---------------------------------------------------------------------------
const at = (n, u) => STEPS[n - 1].start + STEPS[n - 1].duration * u;
const ease = (u) => (u < 0.5 ? 4 * u * u * u : 1 - Math.pow(-2 * u + 2, 3) / 2);
const mix = (a, b, u) => (Array.isArray(a) ? a.map((x, i) => x + (b[i] - x) * u) : a + (b - a) * u);
function valueAt(keys, time) {
  if (time <= keys[0][0]) return keys[0][1];
  for (let i = 1; i < keys.length; i++) {
    const [t1, b] = keys[i];
    if (time < t1) {
      const [t0, a] = keys[i - 1];
      return mix(a, b, ease((time - t0) / (t1 - t0)));
    }
  }
  return keys[keys.length - 1][1];
}
// a part that takes `share` of a step, the i-th of a row a little later each
const staggered = (n, from, share, gap, i, a, b) => [[at(n, from + gap * i), a], [at(n, from + gap * i + share), b]];

// The quarter turn: the lugs of the display half go in at the sides of the
// cup and end at its top and bottom, so the display goes in turned by 90
// degrees. The printed parts have no stop and the same shape both ways round;
// clockwise seen from the front is the usual way (positive = anticlockwise).
const TURN = 90;
const BACK = 180;                        // display with its back to the viewer

const TRACKS = {
  // the frame: last in the row, waits beside the wall, then on from the front
  frame: [[at(2, 0.02), [0, 0, 200]], [at(2, 0.24), [250, 0, 215]],
    [at(6, 0), [250, 0, 215]], [at(6, 0.38), [0, 0, 78]], [at(6, 0.44), [0, 0, 78]], [at(6, 0.86), [0, 0, 0]]],
  // the display (board with screen; spacers and display half move with it)
  x: [[at(3, 0), 0], [at(3, 0.26), 230], [at(4, 0), 230], [at(4, 0.3), 88], [at(5, 0), 88], [at(5, 0.36), 0]],
  y: [[at(3, 0), 0], [at(3, 0.26), -8], [at(5, 0), -8], [at(5, 0.36), 0]],
  z: [[at(2, 0.04), 132], [at(2, 0.26), 160], [at(3, 0), 160], [at(3, 0.26), 60], [at(4, 0), 60], [at(4, 0.3), 42],
    [at(5, 0), 42], [at(5, 0.2), 92], [at(5, 0.36), 46], [at(5, 0.4), 46], [at(5, 0.58), 0]],
  tilt: [[at(4, 0), 0], [at(4, 0.3), -14], [at(5, 0), -14], [at(5, 0.2), 0]],
  spin: [[at(2, 0.08), 0], [at(2, 0.32), BACK], [at(4, 0), BACK], [at(4, 0.3), BACK - 22], [at(5, 0), BACK - 22], [at(5, 0.33), 0]],
  roll: [[at(5, 0.08), 0], [at(5, 0.36), TURN], [at(5, 0.62), TURN], [at(5, 0.9), 0]],
  half: [[at(2, 0.5), -48], [at(2, 0.68), 0]],
  // the wall plate and its place in the row
  plate: [[at(3, 0.02), 42], [at(3, 0.24), 48], [at(3, 0.5), 0]],
  // the camera: turn, tilt, the point it looks at, the width it shows there
  yaw: [[0, 54], [at(1, 1), 58], [at(2, 0.32), 27], [at(3, 0), 27], [at(3, 0.28), 34], [at(4, 0), 34], [at(4, 0.3), 27],
    [at(5, 0), 27], [at(5, 0.36), 62], [at(5, 0.52), 62], [at(5, 0.8), 28], [at(5, 1), 26], [at(6, 0), 26], [at(6, 0.4), 38], [at(6, 0.86), 30],
    [at(7, 0), 30], [at(7, 0.3), 14]],
  pitch: [[0, 14], [at(2, 0), 14], [at(2, 0.32), 9], [at(3, 0), 9], [at(3, 0.28), 11], [at(4, 0), 11], [at(4, 0.3), 14],
    [at(5, 0), 14], [at(5, 0.36), 10], [at(7, 0), 10], [at(7, 0.3), 5]],
  target: [[at(2, 0), [0, 0, 74]], [at(2, 0.32), [-11, 0, 160]], [at(3, 0), [-11, 0, 160]], [at(3, 0.28), [-4, 0, -20]],
    [at(4, 0), [-4, 0, -20]], [at(4, 0.3), [44, 4, 10]], [at(5, 0), [44, 4, 10]], [at(5, 0.36), [0, 0, 12]],
    [at(5, 0.95), [0, 0, -20]], [at(6, 0), [0, 0, -20]], [at(6, 0.36), [0, 0, 18]], [at(6, 0.86), [0, 0, -20]]],
  width: [[at(2, 0), 300], [at(2, 0.32), 182], [at(3, 0), 182], [at(3, 0.28), 186], [at(4, 0), 186], [at(4, 0.3), 232],
    [at(5, 0), 232], [at(5, 0.36), 210], [at(5, 0.62), 210], [at(5, 0.95), 184], [at(6, 0), 184], [at(6, 0.36), 214], [at(6, 0.86), 184],
    [at(7, 0), 184], [at(7, 0.3), 168]],
  // the screen: dark, NETWORK page, main page
  network: [[at(7, 0.3), 0], [at(7, 0.42), 1]],
  main: [[at(7, 0.7), 0], [at(7, 0.82), 1]],
};
const FOUR = [0, 1, 2, 3];
const SPACERS = FOUR.map((i) => staggered(2, 0.34, 0.12, 0.025, i, -20, 0));
const HALF_SCREWS = FOUR.map((i) => staggered(2, 0.68, 0.14, 0.045, i, 1, 0));
const PLATE_SCREWS = FOUR.map((i) => staggered(3, 0.52, 0.18, 0.07, i, 1, 0));
const WIRES = FOUR.map((i) => staggered(4, 0.34, 0.3, 0.09, i, 0, 1));

const SCREW_WAY = 34, SCREW_TURNS = 3;   // mm, whole turns while it goes in
// 1 = on its way in, 0 = tight: distance, turn, and it grows in at the start
function screw(keys, time) {
  const way = valueAt(keys, time);
  const u = (time - keys[0][0]) / (keys[1][0] - keys[0][0]);
  return { back: way * SCREW_WAY, turn: way * SCREW_TURNS * 360, scale: Math.max(0, Math.min(1, u / 0.15)) };
}

// The whole picture at a time in seconds (held at the two ends):
//   frame     position
//   display   position, rotation [tilt x, spin y, roll z], applied roll first,
//             then tilt, then spin
//   spacers   4 x way along the display's z axis (0 = on the board)
//   half      the same for the display half
//   halfScrews, plateScrews  4 x { back: mm out of its hole, turn, scale }
//   plate     way in front of the wall
//   wires     4 x 0 (loose end) to 1 (in the terminal block)
//   seated    0 to 1: how far the wires lie flat behind the display
//   view      yaw, pitch, target, width
//   screen    network, main: 0 to 1, how far each picture is up
export function poseAt(time) {
  const t = Math.max(0, Math.min(TOTAL, Number.isFinite(time) ? time : 0));
  const v = (name) => valueAt(TRACKS[name], t);
  const z = v('z');
  return {
    time: t,
    frame: v('frame'),
    display: { position: [v('x'), v('y'), z], rotation: [v('tilt'), v('spin'), v('roll')] },
    spacers: SPACERS.map((k) => valueAt(k, t)),
    half: v('half'),
    halfScrews: HALF_SCREWS.map((k) => screw(k, t)),
    plate: v('plate'),
    plateScrews: PLATE_SCREWS.map((k) => screw(k, t)),
    wires: WIRES.map((k) => valueAt(k, t)),
    seated: t < at(5, 0.36) ? 0 : 1 - Math.min(1, z / 46),
    view: { yaw: v('yaw'), pitch: v('pitch'), target: v('target'), width: v('width') },
    screen: { network: v('network'), main: v('main') },
  };
}
