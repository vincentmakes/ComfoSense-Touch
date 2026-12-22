// The model of the mounting animation: the wall device of js/devices.js in its
// parts, and what is only needed here (a piece of wall with the wall box,
// screws, four wires). setPose() puts a pose of js/mounting_steps.js on it.
// three.js, but no DOM: tools/test_mounting.mjs builds it in node.
import * as THREE from './vendor/three.module.min.js';
import { Z, SPACER_XY, SHIFT, buildDisplayStack, partMesh, makeMaterials } from './devices.js';

const DEG = Math.PI / 180;

// The wall: its surface just behind the wall plate and the frame.
const WALL_Z = -22.35, WALL_W = 150, WALL_H = 146, WALL_T = 12;
// Wall box (Swiss size): round opening, a rim flush with the wall, four screw
// points 57 mm apart, 81 mm on the diagonals. The cup of the plate (51 mm)
// goes into the opening.
const BOX_R = 36, BOX_RIM = 44, BOX_DEPTH = 42, BOX_SCREW = 28.5;
const PLATE_FRONT = -20.97, EAR_BACK = -18.11;   // wall plate at the slots, display half at its ears

// Wires: four, all alike, side by side into the top of the terminal block.
// Closer together than its terminals on purpose: which wire goes where is not
// shown (owner's decision).
const WIRE_X = [-3.9, -1.3, 1.3, 3.9];
const WIRE_R = 0.8, WIRE_SEG = 48;
const BLOCK_TOP = 37.2, BLOCK_Z = Z.pcbBack - 4.2;
const FERRULE = 4.5;

// centred on the origin, corners rounded
function roundedRect(w, h, r) {
  const s = new THREE.Shape(), x = w / 2 - r, y = h / 2 - r;
  s.absarc(x, -y, r, -Math.PI / 2, 0);
  s.absarc(x, y, r, 0, Math.PI / 2);
  s.absarc(-x, y, r, Math.PI / 2, Math.PI);
  s.absarc(-x, -y, r, Math.PI, Math.PI * 1.5);
  s.closePath();
  return s;
}
const circle = (Kind, r, x = 0, y = 0) => new Kind().absarc(x, y, r, 0, Math.PI * 2, false);
function plate(shape, holes, front, depth, mat, parent) {
  shape.holes.push(...holes);
  const geo = new THREE.ExtrudeGeometry(shape, { depth, bevelEnabled: false, curveSegments: 32 });
  geo.translate(0, 0, front - depth);
  const m = new THREE.Mesh(geo, mat);
  parent.add(m);
  return m;
}

// A screw with its head towards +z, underside of the head at z = 0
function makeScrew(headR, headH, shankR, length, mats) {
  const g = new THREE.Group();
  const cyl = (r, h, z, mat) => {
    const m = new THREE.Mesh(new THREE.CylinderGeometry(r, r, h, 24), mat);
    m.rotation.x = Math.PI / 2;
    m.position.z = z;
    g.add(m);
  };
  cyl(headR, headH, headH / 2, mats.screw);
  cyl(shankR, length, -length / 2, mats.screw);
  for (const w of [[headR * 1.3, 0.8], [0.8, headR * 1.3]]) {   // cross slot
    const m = new THREE.Mesh(new THREE.PlaneGeometry(...w), mats.black);
    m.position.z = headH + 0.03;
    g.add(m);
  }
  return g;
}

// ---------------------------------------------------------------------------
// Wires. Each is a curve through five points: in the box, at its opening, two
// on the way, and the end. The two on the way are worked out from the place
// of the display, for a wire hanging free and for one lying flat behind it.
// ---------------------------------------------------------------------------
const _up = new THREE.Vector3(), _m = new THREE.Matrix4();
const smooth = (u) => { const x = Math.max(0, Math.min(1, u)); return x * x * (3 - 2 * x); };
const polar = (r, a, z) => new THREE.Vector3(r * Math.cos(a), r * Math.sin(a), z);

function wireCurve(i, pose, displayMatrix) {
  const x = WIRE_X[i], k = pose.wires[i], s = pose.seated;
  const A = new THREE.Vector3(x, 29, WALL_Z - 30), B = new THREE.Vector3(x, 31, WALL_Z - 1.5);
  // the end while it is loose: it sticks out of the box, in the gap between
  // two arms of the wall plate
  const looseEnd = new THREE.Vector3(x * 1.7, 34 - Math.abs(x) * 0.3, WALL_Z + 24);
  const loose1 = new THREE.Vector3(x * 1.1, 31.3, WALL_Z + 6), loose2 = new THREE.Vector3(x * 1.4, 32.4, WALL_Z + 15);
  // the end in the terminal block; up = the display's own up
  const T = new THREE.Vector3(x, BLOCK_TOP, BLOCK_Z).applyMatrix4(displayMatrix);
  const up = _up.set(0, 1, 0).transformDirection(displayMatrix).clone();
  // it comes from above and goes in with the last quarter
  const end = looseEnd.clone().lerp(T.clone().addScaledVector(up, 13), smooth(k / 0.72)).lerp(T, smooth((k - 0.72) / 0.28));
  const back = new THREE.Vector3(0, 0, -1).lerp(up, smooth(k / 0.72)).normalize();   // from the end back along the wire
  // free: out of the box in an arch, down into the block. With the display's
  // back to the viewer the row of wires is turned over: spread it upwards there
  const d = B.distanceTo(end);
  const over = (1 - _m.copy(displayMatrix).elements[10]) / 2;
  const w1 = B.clone().add(new THREE.Vector3(0, 5 + 0.08 * d + x * 1.1 * over, 8 + 0.22 * d));
  const w2 = end.clone().addScaledVector(back, 7 + 0.3 * d).add(new THREE.Vector3(0, x * 1.1 * over, 0));
  // flat: over the arm of the wall plate, round the outside of the block
  if (s > 0) {
    const roll = pose.display.rotation[2] * DEG, top = Math.PI / 2;
    const off = -x / 40;                                    // side by side on the way round
    const low = smooth(1 - pose.display.rotation[2] / 25);  // straight behind the block at the end
    const f1 = polar(38, top + roll * 0.55 + off, -19.3 - 2 * low);
    const f2 = polar(41.2, top + roll + off, BLOCK_Z);
    w1.lerp(f1, s); w2.lerp(f2, s);
  }
  const p1 = loose1.lerp(w1, smooth(k)), p2 = loose2.lerp(w2, smooth(k));
  return { curve: new THREE.CatmullRomCurve3([A, B, p1, p2, end], false, 'centripetal'), end, back };
}

// ---------------------------------------------------------------------------
export function buildMounting(parts) {
  const mats = makeMaterials();
  // the dark screen has no picture to show it for most of the time: a glass a
  // little lighter than in the viewers, so its edge is seen on a dark page
  mats.glass.color.setHex(0x101316);
  mats.glass.envMapIntensity = 0.4;
  mats.wall = new THREE.MeshStandardMaterial({ color: 0xaab6bf, roughness: 0.95, metalness: 0 });
  mats.wallBox = new THREE.MeshStandardMaterial({ color: 0x6f7981, roughness: 0.85, metalness: 0, side: THREE.DoubleSide });
  mats.wire = new THREE.MeshStandardMaterial({ color: 0x7d868d, roughness: 0.55, metalness: 0 });
  const root = new THREE.Group();

  // wall with the box in it
  plate(roundedRect(WALL_W, WALL_H, 10), [circle(THREE.Path, BOX_RIM)], WALL_Z, WALL_T, mats.wall, root);
  plate(circle(THREE.Shape, BOX_RIM),
    [circle(THREE.Path, BOX_R), ...[[1, 1], [-1, 1], [-1, -1], [1, -1]].map(([sx, sy]) => circle(THREE.Path, 1.7, sx * BOX_SCREW, sy * BOX_SCREW))],
    WALL_Z, BOX_DEPTH, mats.wallBox, root);
  const floor = new THREE.Mesh(new THREE.CircleGeometry(BOX_RIM, 48), mats.wallBox);
  floor.position.z = WALL_Z - BOX_DEPTH;
  root.add(floor);

  // the wall device in its parts: the frame on its own, the rest of the stack
  // moves as the display, spacers and display half also along it
  const device = new THREE.Group();
  root.add(device);
  const stack = buildDisplayStack(device, parts, mats, 'Frame');
  const display = new THREE.Group();
  display.rotation.order = 'YXZ';                      // roll, then tilt, then spin
  device.add(display);
  display.add(stack.board, ...stack.spacers, stack.half);
  const wallPlate = new THREE.Group();
  wallPlate.add(partMesh(parts.GarminFemale, mats.white, SHIFT([0, 0, Z.femaleZ0])));
  device.add(wallPlate);

  // screws of the display half: from the back, through its ears and the
  // spacers. Their place is a group turned to the back, they move along its z
  const halfScrews = SPACER_XY.map(([x, y]) => {
    const g = new THREE.Group(), s = makeScrew(2.7, 1.5, 1.4, 6, mats);
    g.position.set(x, y, EAR_BACK);
    g.rotation.y = Math.PI;
    g.add(s);
    display.add(g);
    return s;
  });
  // screws of the wall plate, in the middle of its slots. Flat heads: the
  // terminal block passes just in front of them
  const plateScrews = [[1, 1], [-1, 1], [-1, -1], [1, -1]].map(([sx, sy]) => {
    const g = new THREE.Group(), s = makeScrew(2.7, 0.7, 1.4, 12, mats);
    g.position.set(sx * BOX_SCREW, sy * BOX_SCREW, PLATE_FRONT);
    g.add(s);
    root.add(g);
    return s;
  });
  const wires = WIRE_X.map(() => {
    const line = new THREE.LineCurve3(new THREE.Vector3(), new THREE.Vector3(0, 0, 1));
    const tube = new THREE.Mesh(new THREE.TubeGeometry(line, WIRE_SEG, WIRE_R, 8), mats.wire);
    tube.frustumCulled = false;                        // its shape changes with every pose
    const tip = new THREE.Mesh(new THREE.CylinderGeometry(0.55, 0.55, FERRULE, 10), mats.screw);
    root.add(tube, tip);
    return { tube, tip };
  });

  const screen = stack.display;
  const put = (s, p) => {
    s.position.z = p.back;
    s.rotation.z = p.turn * DEG;                       // clockwise while it goes in
    s.scale.setScalar(Math.max(p.scale, 1e-4));
    s.visible = p.scale > 0;
  };
  const Y = new THREE.Vector3(0, 1, 0);
  function setPose(pose) {
    stack.frame.position.fromArray(pose.frame);
    display.position.fromArray(pose.display.position);
    display.rotation.set(...pose.display.rotation.map((a) => a * DEG));
    stack.spacers.forEach((g, i) => { g.position.z = pose.spacers[i]; });
    stack.half.position.z = pose.half;
    halfScrews.forEach((s, i) => put(s, pose.halfScrews[i]));
    wallPlate.position.z = pose.plate;
    plateScrews.forEach((s, i) => put(s, pose.plateScrews[i]));
    display.updateMatrix();
    wires.forEach(({ tube, tip }, i) => {
      const { curve, end, back } = wireCurve(i, pose, display.matrix);
      // same number of points every time: only the numbers change
      const geo = new THREE.TubeGeometry(curve, WIRE_SEG, WIRE_R, 8);
      for (const name of ['position', 'normal']) {
        tube.geometry.attributes[name].array.set(geo.attributes[name].array);
        tube.geometry.attributes[name].needsUpdate = true;
      }
      tip.position.copy(end).addScaledVector(back, -FERRULE / 2);
      tip.quaternion.setFromUnitVectors(Y, back);
    });
  }
  return { root, device, screen, setPose, wall: { z: WALL_Z } };
}
