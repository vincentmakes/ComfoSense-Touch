// The four models of the site (wall, desktop, bridge, and the bridge box with a
// phone for the web app): which printed parts, how they are assembled,
// what is modelled in code, colours, start pose and feature markers.
// Units: millimetres. Axes: x right, y up, z towards the viewer.
// Wall and desktop: origin at the centre of the display, front of the glass at z = 0.
// Bridge and web app: origin at the centre of the box.
import * as THREE from './vendor/three.module.min.js';
import { t } from './i18n.js';

// ---------------------------------------------------------------------------
// Feature markers. Display points are pixels of the 480 x 480 screenshot
// (x right, y down); labels may lie outside 0..480 (outside the housing).
// ---------------------------------------------------------------------------
export const DISPLAY_MARKERS = {
  main: [
    { n: 1, id: 'controls', title: t('marker.controls'), anchor: [191, 432], label: [191, 575] },
    { n: 2, id: 'sensors', title: t('marker.sensors'), anchor: [6, 250], label: [-95, 250] },
    { n: 3, id: 'filter', title: t('marker.filter'), anchor: [462, 40], label: [360, -170] },
    { n: 4, id: 'time', title: t('marker.time'), anchor: [24, 40], label: [-95, 40] },
    { n: 5, id: 'mqtt', title: t('marker.mqtt'), anchor: [180, 18], label: [-10, -95] },
    { n: 6, id: 'mode', title: t('marker.mode'), anchor: [14, 108], label: [-95, 140] },
    // 7 night: no marker on the device (as on the owner's photo), last in the list
  ],
  performance: [
    { n: 1, id: 'airflow', title: t('marker.airflow'), anchor: [22, 150], label: [-95, 150] },
    { n: 2, id: 'power', title: t('marker.power'), anchor: [12, 283], label: [-95, 283] },
    { n: 3, id: 'bypass', title: t('marker.bypass'), anchor: [12, 357], label: [-95, 400] },
    { n: 4, id: 'balance', title: t('marker.balance'), anchor: [468, 283], label: [580, 283] },
    { n: 5, id: 'recovery', title: t('marker.recovery'), anchor: [240, 394], label: [240, 575] },
    { n: 6, id: 'energy', title: t('marker.energy'), anchor: [468, 431], label: [580, 431] },
  ],
  settings: [
    { n: 1, id: 'brightness', title: t('marker.brightness'), anchor: [14, 95], label: [-95, 95] },
    { n: 2, id: 'nightmode', title: t('marker.nightmode'), anchor: [462, 187], label: [580, 187] },
    { n: 3, id: 'language', title: t('marker.language'), anchor: [460, 334], label: [580, 334] },
    { n: 4, id: 'device', title: t('marker.device'), anchor: [14, 400], label: [-95, 400] },
  ],
  network: [
    { n: 1, id: 'wifi', title: t('marker.wifi'), anchor: [14, 106], label: [-95, 106] },
    { n: 2, id: 'portal', title: t('marker.portal'), anchor: [462, 260], label: [580, 260] },
    { n: 3, id: 'operation', title: t('marker.operation'), anchor: [14, 415], label: [-95, 415] },
  ],
};

export const PAGES = ['main', 'performance', 'settings', 'network'];
export const LANGS = ['en', 'de', 'fr', 'it', 'nl', 'es'];

// Display geometry shared by wall and desktop (4 inch, 480 x 480).
const DISPLAY_MM = 71.9;
const DISPLAY_Z = 0.03;          // picture plane, just in front of the glass surface
const LABEL_Z = 4;               // label points, a few mm in front of the glass
const GLASS = 85.0;              // cover glass, fills the frame opening (85.2 mm)
const GLASS_R = 4;               // rounded glass corners, as on the owner's photo

// display pixel -> display-local millimetres (before the device transform)
export function displayPoint(px, py, z = DISPLAY_Z) {
  return new THREE.Vector3((px / 480 - 0.5) * DISPLAY_MM, (0.5 - py / 480) * DISPLAY_MM, z);
}

// ---------------------------------------------------------------------------
// Materials
// ---------------------------------------------------------------------------
function plastic(color, roughness = 0.8) {
  return new THREE.MeshStandardMaterial({ color, roughness, metalness: 0, side: THREE.DoubleSide });
}
export function makeMaterials() {
  return {
    white: plastic(0xf1f0eb, 0.82),
    // the desktop stand: the same matt white, a shade darker so the edge
    // between stand and frame shows
    stand: plastic(0xe2e0da, 0.82),
    red: plastic(0xc81d24, 0.78),
    grey: plastic(0x5d6268, 0.8),
    black: plastic(0x16181b, 0.6),
    // black cover glass: almost no reflection of the room, so it reads black from
    // every angle (a strong environment reflection showed as a grey band)
    glass: new THREE.MeshStandardMaterial({
      color: 0x030405, roughness: 0.3, metalness: 0, envMapIntensity: 0.06,
    }),
    lcd: plastic(0x060708, 0.6),
    pcb: new THREE.MeshStandardMaterial({ color: 0x1c3b86, roughness: 0.45, metalness: 0.05 }),
    terminal: plastic(0x3cb867, 0.6),
    screw: new THREE.MeshStandardMaterial({ color: 0x9aa0a6, roughness: 0.35, metalness: 0.9 }),
    shield: new THREE.MeshStandardMaterial({ color: 0xc8ccd2, roughness: 0.32, metalness: 0.9 }),
    connector: plastic(0xeeeeea, 0.6),
    chip: plastic(0x1b1c1f, 0.5),
    fpc: plastic(0xd98a2b, 0.55),
    antenna: plastic(0x141516, 0.55),
    brass: new THREE.MeshStandardMaterial({ color: 0xc9a54a, roughness: 0.35, metalness: 0.9 }),
    led: new THREE.MeshBasicMaterial({ color: 0x3ad16a }),
    ledRed: new THREE.MeshBasicMaterial({ color: 0xff3b2f }),
    cable: plastic(0xf4f4f2, 0.7),
    phoneFrame: new THREE.MeshStandardMaterial({ color: 0xa9b0b7, roughness: 0.36, metalness: 0.85 }),
    phoneBack: plastic(0x39434d, 0.5),
    lens: new THREE.MeshStandardMaterial({ color: 0x0b1118, roughness: 0.15, metalness: 0.2, envMapIntensity: 0.5 }),
  };
}

// ---------------------------------------------------------------------------
// Mesh helpers
// ---------------------------------------------------------------------------
// Normals with a crease angle: flat across sharp CAD edges, smooth on curves.
// Works whatever the winding is (the materials are double sided).
export function creasedGeometry(positions, indices, creaseDeg = 32) {
  const nv = positions.length / 3, nt = indices.length / 3;
  const fn = new Float32Array(nt * 3);
  const vf = Array.from({ length: nv }, () => []);
  const a = new THREE.Vector3(), b = new THREE.Vector3(), c = new THREE.Vector3();
  for (let t = 0; t < nt; t++) {
    const i0 = indices[t * 3], i1 = indices[t * 3 + 1], i2 = indices[t * 3 + 2];
    a.fromArray(positions, i0 * 3); b.fromArray(positions, i1 * 3); c.fromArray(positions, i2 * 3);
    b.sub(a); c.sub(a); b.cross(c);       // area-weighted normal
    fn[t * 3] = b.x; fn[t * 3 + 1] = b.y; fn[t * 3 + 2] = b.z;
    vf[i0].push(t); vf[i1].push(t); vf[i2].push(t);
  }
  const cos = Math.cos(creaseDeg * Math.PI / 180);
  const pos = new Float32Array(nt * 9), nor = new Float32Array(nt * 9);
  const n0 = new THREE.Vector3(), n1 = new THREE.Vector3(), acc = new THREE.Vector3();
  for (let t = 0; t < nt; t++) {
    n0.set(fn[t * 3], fn[t * 3 + 1], fn[t * 3 + 2]).normalize();
    for (let k = 0; k < 3; k++) {
      const v = indices[t * 3 + k];
      acc.set(0, 0, 0);
      for (const f of vf[v]) {
        n1.set(fn[f * 3], fn[f * 3 + 1], fn[f * 3 + 2]);
        const len = n1.length();
        if (len === 0) continue;
        if (n1.dot(n0) / len >= cos) acc.add(n1);
      }
      if (acc.lengthSq() === 0) acc.copy(n0);
      acc.normalize();
      const o = (t * 3 + k) * 3;
      pos[o] = positions[v * 3]; pos[o + 1] = positions[v * 3 + 1]; pos[o + 2] = positions[v * 3 + 2];
      nor[o] = acc.x; nor[o + 1] = acc.y; nor[o + 2] = acc.z;
    }
  }
  const g = new THREE.BufferGeometry();
  g.setAttribute('position', new THREE.BufferAttribute(pos, 3));
  g.setAttribute('normal', new THREE.BufferAttribute(nor, 3));
  g.computeBoundingBox();
  g.computeBoundingSphere();
  return g;
}

// 4x4 from basis columns (images of the part's x, y, z axes) and a translation
function basis(ex, ey, ez, t = [0, 0, 0]) {
  return new THREE.Matrix4().set(
    ex[0], ey[0], ez[0], t[0],
    ex[1], ey[1], ez[1], t[1],
    ex[2], ey[2], ez[2], t[2],
    0, 0, 0, 1);
}
export const ROT_X_180 = (t) => basis([1, 0, 0], [0, -1, 0], [0, 0, -1], t);   // (x, -y, -z)
const ROT_Y_180 = (t) => basis([-1, 0, 0], [0, 1, 0], [0, 0, -1], t);   // (-x, y, -z)
export const SHIFT = (t) => basis([1, 0, 0], [0, 1, 0], [0, 0, 1], t);

export function box(w, h, d, mat, x, y, z, parent, round = 0) {
  let geo;
  if (round > 0) {
    const s = new THREE.Shape();
    const r = Math.min(round, w / 2, h / 2);
    s.moveTo(-w / 2 + r, -h / 2);
    s.lineTo(w / 2 - r, -h / 2); s.absarc(w / 2 - r, -h / 2 + r, r, -Math.PI / 2, 0);
    s.lineTo(w / 2, h / 2 - r); s.absarc(w / 2 - r, h / 2 - r, r, 0, Math.PI / 2);
    s.lineTo(-w / 2 + r, h / 2); s.absarc(-w / 2 + r, h / 2 - r, r, Math.PI / 2, Math.PI);
    s.lineTo(-w / 2, -h / 2 + r); s.absarc(-w / 2 + r, -h / 2 + r, r, Math.PI, Math.PI * 1.5);
    geo = new THREE.ExtrudeGeometry(s, { depth: d, bevelEnabled: false, curveSegments: 6 });
    geo.translate(0, 0, -d / 2);
  } else {
    geo = new THREE.BoxGeometry(w, h, d);
  }
  const m = new THREE.Mesh(geo, mat);
  m.position.set(x, y, z);
  parent.add(m);
  return m;
}

// ---------------------------------------------------------------------------
// Display stack (wall and desktop): glass, picture, LCD, board, back parts,
// spacers and the quarter-turn male half. All z values from the measured
// print parts:
//   frame 22.6 deep, front edge 0.3 mm in front of the glass, back at -22.3;
//   male half: ears flat on the spacers, boss in the female cup;
//   spacers 3.4 mm between the board and the male half.
// ---------------------------------------------------------------------------
export const Z = {
  frameFront: 0.3,
  glassBack: -1.2,
  lcdBack: -5.5,
  pcbFront: -10.22,
  pcbBack: -11.82,
  maleEars: -15.22,          // = pcbBack - 3.4 (spacer)
  maleZ0: -20.32,            // male local z = 0
  femaleZ0: -23.47,          // female local z = 0 (plate back flush with frame back)
};
export const SPACER_XY = [[33.3, 34.25], [-33.3, 34.25], [33.3, -34.25], [-33.3, -34.25]];

// The stack is put together from sub-assemblies, each a group of its own at the
// identity (the parts inside are at their assembled places): the frame, the
// board with glass, picture and components, one group per spacer (order of
// SPACER_XY) and the display half. js/mounting_scene.js moves these groups.
export function buildDisplayStack(root, parts, mats, frameName) {
  const sub = () => { const g = new THREE.Group(); root.add(g); return g; };
  // printed frame: rotated 180 deg about x (notches and openings to the back / left)
  const frame = sub();
  frame.add(partMesh(parts[frameName], mats.white, ROT_X_180([0, 0, -11.0])));
  const group = sub();   // the board and what sits on it
  // cover glass and LCD
  box(GLASS, GLASS, 1.2, mats.glass, 0, 0, -0.6, group, GLASS_R);
  box(84.4, 84.4, 4.3, mats.lcd, 0, 0, (Z.glassBack + Z.lcdBack) / 2, group, GLASS_R);
  // picture plane (texture set by the viewer)
  const display = new THREE.Mesh(
    new THREE.PlaneGeometry(DISPLAY_MM, DISPLAY_MM),
    // picture as is (emissive, not tone mapped) plus the faint reflection of the glass
    new THREE.MeshPhysicalMaterial({
      color: 0x000000, emissive: 0xffffff, emissiveIntensity: 1, roughness: 0.12, metalness: 0,
      envMapIntensity: 0, toneMapped: false,
    }));
  display.position.z = DISPLAY_Z;
  display.name = 'display';
  group.add(display);
  // board
  const pcbT = Z.pcbFront - Z.pcbBack;
  box(84, 84, pcbT, mats.pcb, 0, 0, (Z.pcbFront + Z.pcbBack) / 2, group, 2);
  const back = (h) => Z.pcbBack - h / 2;   // centre z of a part of height h on the board back
  // green terminal block (top) with its screws
  box(26, 7.6, 8.5, mats.terminal, 0, 33.4, back(8.5), group);
  for (let i = 0; i < 8; i++) {
    const s = new THREE.Mesh(new THREE.CylinderGeometry(1.1, 1.1, 0.6, 12), mats.screw);
    s.rotation.x = Math.PI / 2;
    s.position.set(-11.4 + i * 3.25, 34.6, Z.pcbBack - 8.5 - 0.2);
    group.add(s);
  }
  // radio module (ESP32-S3, metal shield)
  box(18, 25.5, 3.1, mats.shield, -21, 4, back(3.1), group, 0.6);
  // memory card holder, chips, flex cable
  box(14, 15, 1.8, mats.shield, 22, -14, back(1.8), group);
  box(6, 6, 1.0, mats.chip, 8, 12, back(1.0), group);
  box(4, 4, 1.0, mats.chip, 14, 4, back(1.0), group);
  box(5, 3, 1.0, mats.chip, -6, -14, back(1.0), group);
  box(20, 6, 0.5, mats.fpc, 18, -31, back(0.5), group);
  // white connectors at the bottom edge
  box(7.5, 5, 6, mats.connector, -8, -36.5, back(6), group);
  box(7.5, 5, 6, mats.connector, 6, -36.5, back(6), group);
  // USB-C on the front side of the board, behind the frame opening (left)
  box(7.4, 9, 3.2, mats.shield, -38.6, 10.9, Z.pcbFront + 1.6, group, 1.2);
  box(4, 4, 2, mats.chip, -40.5, -29, Z.pcbFront + 1, group);
  // spacers and the male half
  const spacers = SPACER_XY.map(([x, y]) => {
    const g = sub();
    g.add(partMesh(parts.Spacer, mats.white, SHIFT([x, y, Z.pcbBack - 1.7])));
    return g;
  });
  const half = sub();
  half.add(partMesh(parts.GarminMale, mats.white, ROT_X_180([0, 0, Z.maleZ0])));
  return { display, frame, board: group, spacers, half };
}

export function partMesh(part, mat, matrix) {
  if (!part) throw new Error('missing part');
  if (!part._geo) part._geo = creasedGeometry(part.positions, part.indices);
  const m = new THREE.Mesh(part._geo, mat);
  m.matrixAutoUpdate = false;
  m.matrix.copy(matrix);
  return m;
}

// ---------------------------------------------------------------------------
// Phone (web app): a generic current phone, modelled in code. On purpose no
// logo, no name and no detail of a brand. Origin at the centre of the body,
// the screen towards +z.
// ---------------------------------------------------------------------------
const PHONE = { w: 71.5, h: 147, d: 7.8, r: 11.5, edge: 1.1 };
// The screenshot of the web app (assets/webapp/, 780 x 1688 pixels), whole and
// in its own proportion: the page is black to its edges, so the black glass
// around it reads as the rest of the screen. The strip above it (5.5 mm) is
// room for the camera hole, nothing covers the page.
const PHONE_SCREEN = { w: 64.1, h: 64.1 * 1688 / 780, r: 4, top: 5.5 };

function roundedRect(w, h, r) {
  const s = new THREE.Shape(), x = w / 2 - r, y = h / 2 - r;
  s.absarc(x, -y, r, -Math.PI / 2, 0);
  s.absarc(x, y, r, 0, Math.PI / 2);
  s.absarc(-x, y, r, Math.PI / 2, Math.PI);
  s.absarc(-x, -y, r, Math.PI, Math.PI * 1.5);
  s.closePath();
  return s;
}
// A plate w x h x d with corners of radius r and rounded edges, centred
function roundedPlate(w, h, d, r, edge, mat, x, y, z, parent) {
  const g = new THREE.ExtrudeGeometry(roundedRect(w - 2 * edge, h - 2 * edge, r - edge),
    { depth: d - 2 * edge, bevelThickness: edge, bevelSize: edge, bevelSegments: 5, curveSegments: 20 });
  g.translate(0, 0, edge - d / 2);
  // one vertex per place, so the edges are shaded round
  const p = g.attributes.position, places = new Map(), pos = [], idx = [];
  for (let i = 0; i < p.count; i++) {
    const v = [p.getX(i), p.getY(i), p.getZ(i)], key = v.map((c) => Math.round(c * 1e4)).join();
    if (!places.has(key)) { places.set(key, pos.length / 3); pos.push(...v); }
    idx.push(places.get(key));
  }
  const m = new THREE.Mesh(creasedGeometry(pos, idx), mat);
  m.position.set(x, y, z);
  parent.add(m);
  return m;
}
function disc(r, d, mat, x, y, z, parent) {
  const m = new THREE.Mesh(new THREE.CylinderGeometry(r, r, d, 32), mat);
  m.rotation.x = Math.PI / 2;
  m.position.set(x, y, z);
  parent.add(m);
  return m;
}

function buildPhone(mats) {
  const g = new THREE.Group();
  const { w, h, d, r, edge } = PHONE;
  const front = d / 2, back = -d / 2;
  roundedPlate(w, h, d, r, edge, mats.phoneFrame, 0, 0, 0, g);
  // glass on the front and back plate: they fill the flat part inside the edge
  const plate = (mat, z) => roundedPlate(w - 2 * edge, h - 2 * edge, 0.5, r - edge, 0.2, mat, 0, 0, z, g);
  plate(mats.glass, front);
  plate(mats.phoneBack, back);
  const glass = front + 0.25;
  // screen picture (texture set by the viewer), the same kind of material as the
  // display of the other devices: the picture as is plus a faint reflection
  const geo = new THREE.ShapeGeometry(roundedRect(PHONE_SCREEN.w, PHONE_SCREEN.h, PHONE_SCREEN.r), 12);
  const p = geo.attributes.position, uv = geo.attributes.uv;
  for (let i = 0; i < p.count; i++) uv.setXY(i, p.getX(i) / PHONE_SCREEN.w + 0.5, p.getY(i) / PHONE_SCREEN.h + 0.5);
  const display = new THREE.Mesh(geo, new THREE.MeshPhysicalMaterial({
    color: 0x000000, emissive: 0xffffff, emissiveIntensity: 1, roughness: 0.12, metalness: 0,
    envMapIntensity: 0, toneMapped: false,
  }));
  display.position.set(0, h / 2 - PHONE_SCREEN.top - PHONE_SCREEN.h / 2, glass + DISPLAY_Z);
  display.name = 'display';
  g.add(display);
  disc(1.45, 0.1, mats.lens, 0, h / 2 - 3.7, glass, g);   // front camera, in the strip
  // side buttons
  box(0.9, 16, 2.6, mats.phoneFrame, w / 2, 22, 0, g, 0.4);
  box(0.9, 10, 2.6, mats.phoneFrame, -w / 2, 30, 0, g, 0.4);
  box(0.9, 10, 2.6, mats.phoneFrame, -w / 2, 17, 0, g, 0.4);
  // back: a small camera bump with two lenses and a light
  const cx = w / 2 - 15, cy = h / 2 - 21;
  roundedPlate(16, 29, 2.4, 8, 0.7, mats.phoneBack, cx, cy, back - 1, g);
  for (const y of [cy + 6.4, cy - 6.4]) {
    disc(5.2, 0.7, mats.phoneFrame, cx, y, back - 2.4, g);
    disc(4.4, 0.8, mats.lens, cx, y, back - 2.5, g);
  }
  disc(1.5, 0.4, mats.connector, cx - 13, cy + 6.4, back - 0.3, g);
  return { group: g, display };
}

// ---------------------------------------------------------------------------
// Devices
// ---------------------------------------------------------------------------
const TILT = 19.97 * Math.PI / 180;   // stand face, measured on Body12

export const DEVICES = {
  wall: {
    title: t('device.wall'),
    model: 'wall.json',
    pages: true,
    startYaw: 20, startPitch: 0,
    // fov per marker style: device about 66 % of the box width with pills,
    // 62 % with numbers, about 69 % without markers (model and shadow stay at
    // least 2.5 % inside the box at every yaw with tilt up to +-30 deg);
    // stills are rendered at stillFov
    // with pills (hero) the device sits a little right of centre and the
    // leaders are shorter, so the left pills fit on one line at 620 px
    camera: { fov: { labels: 24.0, numbers: 25.6, none: 23.0 }, stillFov: 25.6, elevation: 8, distance: 330, target: [0, 0, -11],
      shift: { labels: 0.075 }, leader: { labels: 0.75 } },
    pivot: [0, 0, -11],
    stills: { main: 'wall-main.png', performance: 'wall-performance.png', settings: 'wall-settings.png', network: 'wall-network.png' },
    build(parts, mats) {
      const g = new THREE.Group();
      const { display } = buildDisplayStack(g, parts, mats, 'Frame');
      // wall plate (female half): plate in the frame notches, cup towards the wall
      g.add(partMesh(parts.GarminFemale, mats.white, SHIFT([0, 0, Z.femaleZ0])));
      return { group: g, display, displayMatrix: new THREE.Matrix4() };
    },
  },
  desktop: {
    // stand Body12 printed in white, like the frame (owner)
    title: t('device.desktop'),
    model: 'wall.json',
    pages: true,
    startYaw: 20, startPitch: 0,
    camera: { fov: { labels: 22.3, numbers: 22.3, none: 19.2 }, stillFov: 22.3, elevation: 8, distance: 420, target: [0, -9, -22] },
    pivot: [0, -9, -22],
    stills: { main: 'desktop-main.png' },
    // the short set of the Devices section (data-markers="labels")
    labelMarkers: [
      { n: 1, id: 'remote', title: t('marker.remote'), display: true, anchor: [466, 200], label: [575, 150] },
      { n: 2, id: 'stand', title: t('marker.stand'), anchor: [-24, -51.5, -4.4], label: [-52, -68, -4], normal: [0, 0, 1] },
    ],
    build(parts, mats) {
      const g = new THREE.Group();
      // display group tilted back as the stand holds it
      const dg = new THREE.Group();
      const { display } = buildDisplayStack(dg, parts, mats, 'Frame Mounr');
      dg.rotation.x = -TILT;
      dg.updateMatrix();
      g.add(dg);
      // Stand (Body12, socket and slab in one part). Plate frame: x right, y back, z up.
      // Socket centre on the slab: 2.0 mm along the slab's up axis, 24.3 mm along its
      // normal; it takes the place of the female half (local z 0 at Z.femaleZ0).
      const n = new THREE.Vector3(0, -Math.cos(TILT), Math.sin(TILT));   // slab normal (plate frame)
      const up = new THREE.Vector3(0, Math.sin(TILT), Math.cos(TILT));   // slab up (plate frame)
      const socket = up.clone().multiplyScalar(2.0).addScaledVector(n, 24.3);
      // display point p -> plate frame: socket + Rd (p - F0); world = Q * plate.
      // With the display centre as origin: Body12 at  -Q (socket - Rd F0).
      const F0 = new THREE.Vector3(0, 0, Z.femaleZ0);
      const Rd_F0 = new THREE.Vector3(0, 0, 0).addScaledVector(up, F0.y).addScaledVector(n, F0.z);
      const s = socket.clone().sub(Rd_F0);
      const Q = (v) => new THREE.Vector3(v.x, v.z, -v.y);   // plate (z up) -> world (y up)
      const t = Q(s).multiplyScalar(-1);
      g.add(partMesh(parts.Body12, mats.stand, basis([1, 0, 0], [0, 0, -1], [0, 1, 0], [t.x, t.y, t.z])));
      return { group: g, display, displayMatrix: dg.matrix.clone() };
    },
  },
  bridge: {
    title: t('device.bridge'),
    model: 'bridge.json',
    pages: false,
    startYaw: -25, startPitch: 0,   // seen from the right, as on the owner's photo
    camera: { fov: { labels: 30, numbers: 30, none: 30 }, stillFov: 30, elevation: 8, distance: 700, target: [0, 40, 0] },
    pivot: [0, 0, 0],
    stills: { main: 'bridge.png' },
    labelMarkers: [
      { n: 1, id: 'antenna', title: t('marker.antenna'), anchor: [0, 150, 0], label: [34, 150, 10], normal: [0, 0, 1], always: true },
      { n: 2, id: 'box', title: t('marker.box'), anchor: [6, 42, 16.7], label: [40, 42, 16.6], normal: [0, 0, 1] },
      { n: 3, id: 'holder', title: t('marker.holder'), anchor: [-19.8, -62, 19.1], label: [-46, -62, 19], normal: [0, 0, 1] },
    ],
    build(parts, mats) {
      const g = new THREE.Group();
      // How the two bodies nest (measured on the meshes, names from the print file):
      // Body2 ("box_RS485") is the box: 40 x 161.9 x 28, walls 1.5 mm, floor 2 mm,
      // one open face; antenna hole (6.8 mm) in the top end wall, RJ45 opening
      // (17 x 13.5 mm) and two screw holes in the bottom end wall, board posts on
      // the floor. Body5 ("lid2") is the lid: a 2.6 mm plate, 40.2 x 162.2, with a
      // 1.4 mm plug that fits the box opening (37 x 157.5) and a cradle that holds
      // the board down. On the owner's photos the box is white with a red top
      // edge and the lid red; the lid is the front, the box floor on the wall.
      g.add(partMesh(parts.Body2, mats.white, SHIFT([0, 0, 0])));
      // red top edge of the box walls (printed in red, seen on the open box)
      const rim = new THREE.Shape(), r2 = 1.9;
      const rr = (sh, w, h, r, hole) => {
        const x0 = -w / 2, y0 = -h / 2;
        sh.moveTo(x0 + r, y0); sh.lineTo(-x0 - r, y0); sh.absarc(-x0 - r, y0 + r, r, -Math.PI / 2, 0, false);
        sh.lineTo(-x0, -y0 - r); sh.absarc(-x0 - r, -y0 - r, r, 0, Math.PI / 2, false);
        sh.lineTo(x0 + r, -y0); sh.absarc(x0 + r, -y0 - r, r, Math.PI / 2, Math.PI, false);
        sh.lineTo(x0, y0 + r); sh.absarc(x0 + r, y0 + r, r, Math.PI, Math.PI * 1.5, false);
        return sh;
      };
      rr(rim, 40.06, 161.96, r2);
      rim.holes.push(rr(new THREE.Path(), 37.2, 157.7, 0.6));
      const rimGeo = new THREE.ExtrudeGeometry(rim, { depth: 1.4, bevelEnabled: false, curveSegments: 6 });
      const rimMesh = new THREE.Mesh(rimGeo, mats.red);
      rimMesh.position.z = 14 - 1.4;
      g.add(rimMesh);
      // lid: turned over (plug and cradle into the box), plate on the box rim
      g.add(partMesh(parts.Body5, mats.red, ROT_X_180([0, 0, 5.6])));
      // window on the front with the board's terminals and LEDs
      const front = 16.6;
      box(15, 44, 0.8, mats.black, 0, 4, front + 0.4, g, 1.5);
      for (const y of [22, -14]) for (const x of [-4.5, 0, 4.5]) {
        const d = new THREE.Mesh(new THREE.CircleGeometry(1.5, 16), mats.led);
        d.position.set(x, y, front + 0.82); g.add(d);
      }
      // the board's two LEDs, raised into the two holes of the lid (docs: mounting)
      for (const x of [-5.5, 5.5]) {
        const d = new THREE.Mesh(new THREE.CircleGeometry(1.2, 14), mats.ledRed);
        d.position.set(x, 18.8, front + 0.82); g.add(d);
      }
      // antenna: brass nut, thick base, hinge, rod
      const top = 81;
      const cyl = (r1, r2, h, mat, y) => {
        const m = new THREE.Mesh(new THREE.CylinderGeometry(r1, r2, h, 28), mat);
        m.position.y = y; g.add(m); return m;
      };
      cyl(4.6, 4.6, 2.2, mats.brass, top + 1.1);
      cyl(5.2, 5.2, 13, mats.antenna, top + 2.2 + 6.5);
      const hinge = new THREE.Mesh(new THREE.CylinderGeometry(4.4, 4.4, 9.6, 24), mats.antenna);
      hinge.rotation.z = Math.PI / 2; hinge.position.y = top + 2.2 + 13 + 3.2; g.add(hinge);
      cyl(4.3, 4.6, 6, mats.antenna, top + 2.2 + 13 + 6.4 + 3);
      const rodLen = 88;
      cyl(3.5, 4.3, rodLen, mats.antenna, top + 2.2 + 13 + 6.4 + 6 + rodLen / 2);
      const tip = new THREE.Mesh(new THREE.SphereGeometry(3.5, 20, 10, 0, Math.PI * 2, 0, Math.PI / 2), mats.antenna);
      tip.position.y = top + 2.2 + 13 + 6.4 + 6 + rodLen; g.add(tip);
      // wall holder: U channel around the lower third, open at the bottom
      const holder = new THREE.Group();
      const yb = -82, hBack = 62, hFront = 50, t = 2.4;
      const zBack = -14 - t, zFront = 16.6 + t;        // outside of the back plate / front lips
      box(46 + 2 * t, hBack, t, mats.grey, 0, yb + hBack / 2, zBack + t / 2, holder);
      for (const sx of [-1, 1]) {
        const sh = new THREE.Shape();                 // side wall profile in (z, y)
        sh.moveTo(zBack, yb); sh.lineTo(zFront, yb); sh.lineTo(zFront, yb + hFront);
        sh.lineTo(zBack, yb + hBack); sh.closePath();
        const geo = new THREE.ExtrudeGeometry(sh, { depth: t, bevelEnabled: false });
        const wall = new THREE.Mesh(geo, mats.grey);
        // extrude runs along +z of the shape; turn it so the depth runs along x
        wall.rotation.y = -Math.PI / 2;
        wall.position.x = sx > 0 ? 20.4 + t : -20.4;
        holder.add(wall);
        box(6, hFront, t, mats.grey, sx * (20.4 + t - 3), yb + hFront / 2, zFront - t / 2, holder);
      }
      g.add(holder);
      // short white cable out of the bottom
      const curve = new THREE.CatmullRomCurve3([
        new THREE.Vector3(0, -78, 0.8), new THREE.Vector3(0, -90, 0.8),
        new THREE.Vector3(0, -104, -2), new THREE.Vector3(0, -118, -8)]);
      g.add(new THREE.Mesh(new THREE.TubeGeometry(curve, 24, 2.3, 12, false), mats.cable));
      return { group: g, display: null, displayMatrix: null };
    },
  },
  // The bridge box as above and a phone that shows the web app (section
  // #web-app), both at their real size. A tall viewer: css/viewer.css gives
  // this device its aspect ratio.
  webapp: {
    title: t('device.webapp'),
    model: 'bridge.json',
    pages: false,
    // the picture on the phone: assets/webapp/main-<lang>.png, its size
    screen: { folder: 'webapp', size: [780, 1688] },
    startYaw: -22, startPitch: 0,
    camera: { fov: { labels: 28.5, numbers: 28.5, none: 28.5 }, stillFov: 28.5, elevation: 8, distance: 700, target: [36, 40, 0] },
    pivot: [36, 0, 0],
    stills: { main: 'webapp-main.png' },
    build(parts, mats) {
      const g = new THREE.Group();
      g.add(DEVICES.bridge.build(parts, mats).group);
      const { group: phone, display } = buildPhone(mats);
      // lower edges level, the phone a little in front and turned towards the box
      phone.position.set(84, -8.5, 14);
      phone.rotation.y = 10 * Math.PI / 180;
      g.add(phone);
      return { group: g, display, displayMatrix: null };
    },
  },
};

// Marker set for a device, page and marker style. Each entry gets world-space
// (device-space) anchor, label and normal vectors.
export function markerSet(deviceName, page, style, displayMatrix, viewStyle) {
  const dev = DEVICES[deviceName];
  let list;
  if (style === 'labels' && dev.labelMarkers) list = dev.labelMarkers;
  else if (dev.pages) list = (DISPLAY_MARKERS[page] || DISPLAY_MARKERS.main).map((m) => ({ ...m, display: true }));
  else list = dev.labelMarkers || [];
  const nrm = new THREE.Matrix3();
  if (displayMatrix) nrm.getNormalMatrix(displayMatrix);
  return list.map((m) => {
    let anchor, label, normal;
    if (m.display) {
      // shorter leaders for the pills (camera.leader[style], 1 = as listed)
      const lf = dev.camera.leader ? (dev.camera.leader[viewStyle || style] || 1) : 1;
      const lx = m.anchor[0] + (m.label[0] - m.anchor[0]) * lf, ly = m.anchor[1] + (m.label[1] - m.anchor[1]) * lf;
      anchor = displayPoint(m.anchor[0], m.anchor[1]).applyMatrix4(displayMatrix);
      label = displayPoint(lx, ly, LABEL_Z).applyMatrix4(displayMatrix);
      normal = new THREE.Vector3(0, 0, 1).applyMatrix3(nrm).normalize();
    } else {
      anchor = new THREE.Vector3(...m.anchor);
      label = new THREE.Vector3(...m.label);
      normal = new THREE.Vector3(...(m.normal || [0, 0, 1])).normalize();
    }
    return { n: m.n, id: m.id, title: m.title, anchor, label, normal, always: !!m.always };
  });
}

// display matrix without loading the meshes (still fallback): same as build()
export function displayMatrixOf(deviceName) {
  if (deviceName === 'wall') return new THREE.Matrix4();
  if (deviceName === 'desktop') return new THREE.Matrix4().makeRotationX(-TILT);
  return null;
}
