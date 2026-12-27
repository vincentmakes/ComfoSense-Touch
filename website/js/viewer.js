// 3D device viewers: <div data-viewer data-device data-page data-lang data-markers data-sway data-interactive>
// Mounted when near the viewport; a still picture stays without WebGL.
// data-interactive="true": the screen of the model can be pressed (device
// demo, js/sim.js and assets/sim/, loaded on the first hover, touch or focus).
// The exports are what the mounting animation (js/mounting.js) shares with the
// viewers: addresses, model and picture loading, renderer, light, environment.
import * as THREE from './vendor/three.module.min.js';
import { RoomEnvironment } from './vendor/RoomEnvironment.js';
import { DEVICES, PAGES, LANGS, markerSet, displayMatrixOf, makeMaterials } from './devices.js';
import { t, texts } from './i18n.js';

// Every address under assets/ is built here. The build (tools/stamp_assets.py)
// puts the site's asset version on <html data-asset-version>: ?v=<version> is
// added, so a changed file gets a new address. The unbuilt sources have none.
const ASSET_VERSION = document.documentElement.dataset.assetVersion || '';
export const asset = (p) => new URL('../assets/' + p, import.meta.url).href
  + (ASSET_VERSION ? '?v=' + encodeURIComponent(ASSET_VERSION) : '');
export const DEG = Math.PI / 180;
const SWAY_DEG = 18, SWAY_PERIOD = 11000, SLIDE_MS = 200;
export const MAX_DPR = 2;
const ENV_INTENSITY = 0.9;

export const reduced = window.matchMedia('(prefers-reduced-motion: reduce)');
const params = new URLSearchParams(location.search);
const FORCE_FALLBACK = params.get('viewer-fallback') === '1';

// The 3D starts at the first sign of a visitor, not while the page loads:
// until then every viewer shows its still picture with the markers. Making
// the WebGL context, the model and the shaders, and then drawing the turning
// model, is the heaviest work of the page; done at load it kept a slow phone
// (and every speed test) busy for seconds. A sign is the first pointer move,
// press, touch, key, wheel or scroll (a page opened at a #section scrolls by
// itself: the visitor asked for that place). The start then waits START_WAIT
// and for an idle moment, so it does not land on the gesture itself: a first
// tap on a button gets its answer before the model is built.
// ?viewer-start=1 starts at once: for tools that wait for the live model.
// With ?viewer-fallback=1 there is nothing to wait for.
const START_NOW = params.get('viewer-start') === '1';
const START_WAIT = 350;
export const visitorHere = new Promise((resolve) => {
  if (START_NOW || FORCE_FALLBACK) { resolve(); return; }
  const SIGNS = ['pointermove', 'pointerdown', 'touchstart', 'keydown', 'wheel', 'scroll'];
  const opts = { passive: true, capture: true };
  const seen = () => {
    SIGNS.forEach((s) => window.removeEventListener(s, seen, opts));
    setTimeout(() => {
      if (window.requestIdleCallback) window.requestIdleCallback(() => resolve(), { timeout: 1000 });
      else resolve();
    }, START_WAIT);
  };
  SIGNS.forEach((s) => window.addEventListener(s, seen, opts));
});
// Language of the page (<html lang>): the stills of the devices with a screen
// are <device>-<page>-<lang>.png on a language page (tools/build_pages.py also
// writes that address into the page), English keeps <device>-<page>.png
const PAGE_LANG = LANGS.includes(document.documentElement.lang) ? document.documentElement.lang : 'en';
const stillName = (dev, name) => ((dev.pages || dev.screen) && PAGE_LANG !== 'en' ? name.replace(/\.png$/, '-' + PAGE_LANG + '.png') : name);

const viewers = new Map();         // element -> state
window.__viewers = window.__viewers || {};

// ---------------------------------------------------------------- caches
const modelCache = new Map();
export function loadModel(file) {
  if (!modelCache.has(file)) {
    modelCache.set(file, fetch(asset('models/' + file)).then((r) => {
      if (!r.ok) throw new Error('model ' + file + ': ' + r.status);
      return r.json();
    }).then((data) => {
      const parts = {};
      for (const p of data.parts) parts[p.name] = p;
      return parts;
    }).catch((e) => {
      // not cached: the next viewer that needs it tries again
      modelCache.delete(file);
      console.warn('viewer: model ' + file + ' not loaded (' + e.message + ')');
      throw e;
    }));
  }
  return modelCache.get(file);
}
const imageCache = new Map();
// the screen picture of a page: assets/<folder>/<page>-<lang>.png
export function loadScreen(page, lang, folder = 'screens') {
  const key = folder + '/' + page + '-' + lang;
  if (!imageCache.has(key)) {
    imageCache.set(key, new Promise((resolve, reject) => {
      const img = new Image();
      img.decoding = 'async';
      img.onload = () => resolve(img);
      img.onerror = () => reject(new Error('screen ' + key));
      img.src = asset(key + '.png');
    }).catch((e) => {
      // not cached: the next page or language change tries again
      imageCache.delete(key);
      console.warn('viewer: screen picture ' + key + ' not loaded');
      throw e;
    }));
  }
  return imageCache.get(key);
}

function webglAvailable() {
  if (FORCE_FALLBACK) return false;
  try {
    const c = document.createElement('canvas');
    return !!(c.getContext('webgl2') || c.getContext('webgl'));
  } catch (e) { return false; }
}
// Asked when a viewer starts, not when the page loads: the test makes a WebGL
// context, which is slow where the browser draws 3D in software
let webgl = null;
export function hasWebgl() {
  if (webgl === null) webgl = webglAvailable();
  return webgl;
}

// ---------------------------------------------------------------- attributes
function readAttrs(v) {
  const d = v.el.dataset;
  v.device = DEVICES[d.device] ? d.device : 'wall';
  v.dev = DEVICES[v.device];
  v.page = PAGES.includes(d.page) ? d.page : 'main';
  v.lang = LANGS.includes(d.lang) ? d.lang : 'en';
  v.style = ['labels', 'numbers', 'none'].includes(d.markers) ? d.markers : 'none';
  v.swayWanted = d.sway === 'true';
  v.interactive = d.interactive === 'true';
}

function updateControls(v) {
  const id = v.el.id;
  if (!id) return;
  document.querySelectorAll(`[data-viewer-for="${CSS.escape(id)}"]`).forEach((b) => {
    if (b.dataset.setPage) b.setAttribute('aria-pressed', String(b.dataset.setPage === v.page));
    if (b.dataset.setLang) b.setAttribute('aria-pressed', String(b.dataset.setLang === v.lang));
  });
  lists(v).forEach((l) => { l.hidden = (l.dataset.page || 'main') !== v.page; });
}
function lists(v) {
  return v.el.id ? Array.from(document.querySelectorAll(`[data-features-for="${CSS.escape(v.el.id)}"]`)) : [];
}

// ---------------------------------------------------------------- scene
// Field of view for the viewer's marker style: the device is framed tighter
// without markers. Same camera position, so a still rendered at camera.stillFov
// matches any of them once scaled about its centre.
function fovFor(v) {
  const f = v.dev.camera.fov;
  if (v.el.dataset.still === 'true') return v.dev.camera.stillFov;   // tools/still.html
  return typeof f === 'number' ? f : (f[v.style] != null ? f[v.style] : v.dev.camera.stillFov);
}
// horizontal shift of the device in the box (fraction of the box width, to the
// right), per marker style: room for the pills on the left
function shiftFor(v) {
  const s = v.dev.camera.shift;
  if (!s || v.el.dataset.still === 'true') return 0;
  return typeof s === 'number' ? s : (s[v.style] || 0);
}
function applyView(v) {
  const w = v.w || 1, h = v.h || 1, sh = shiftFor(v);
  v.camera.fov = fovFor(v);
  v.camera.aspect = w / h;
  if (sh) v.camera.setViewOffset(w, h, -sh * w, 0, w, h); else v.camera.clearViewOffset();
  v.camera.updateProjectionMatrix();
}
function stillScale(v) {
  const t = (deg) => Math.tan(deg * DEG / 2);
  return t(v.dev.camera.stillFov) / t(fovFor(v));
}
function setupScene(v) {
  v.scene = new THREE.Scene();
  const cam = v.dev.camera;
  v.camera = new THREE.PerspectiveCamera(fovFor(v), 1, 10, 3000);
  applyView(v);
  const target = new THREE.Vector3(...cam.target);
  const el = cam.elevation * DEG;
  v.camera.position.set(target.x, target.y + Math.sin(el) * cam.distance, target.z + Math.cos(el) * cam.distance);
  v.camera.lookAt(target);
  v.camera.updateMatrixWorld();
  // pivot: outer (pitch) > yaw > content (device coordinates)
  v.pitchGroup = new THREE.Group();
  v.pitchGroup.position.set(...v.dev.pivot);
  v.yawGroup = new THREE.Group();
  v.content = new THREE.Group();
  v.content.position.set(-v.dev.pivot[0], -v.dev.pivot[1], -v.dev.pivot[2]);
  v.pitchGroup.add(v.yawGroup); v.yawGroup.add(v.content); v.scene.add(v.pitchGroup);
  v.yaw = v.dev.startYaw; v.pitch = v.dev.startPitch;
  v.displayMatrix = displayMatrixOf(v.device);
  applyPose(v);
}
function applyPose(v) {
  v.yawGroup.rotation.y = v.yaw * DEG;
  v.pitchGroup.rotation.x = v.pitch * DEG;
  v.pitchGroup.updateMatrixWorld(true);
}

function shadowTexture() {
  const c = document.createElement('canvas');
  c.width = c.height = 128;
  const g = c.getContext('2d');
  const grd = g.createRadialGradient(64, 64, 0, 64, 64, 64);
  grd.addColorStop(0, 'rgba(0,0,0,0.55)');
  grd.addColorStop(0.45, 'rgba(0,0,0,0.25)');
  grd.addColorStop(1, 'rgba(0,0,0,0)');
  g.fillStyle = grd; g.fillRect(0, 0, 128, 128);
  const t = new THREE.CanvasTexture(c);
  t.colorSpace = THREE.SRGBColorSpace;
  return t;
}

// Canvas and renderer of a viewer; null when the browser gives no context
export function makeRenderer() {
  const canvas = document.createElement('canvas');
  canvas.className = 'viewer-canvas';
  let renderer;
  try {
    renderer = new THREE.WebGLRenderer({ canvas, antialias: true, alpha: true, powerPreference: 'low-power' });
  } catch (e) {
    return null;
  }
  renderer.setClearColor(0x000000, 0);
  renderer.outputColorSpace = THREE.SRGBColorSpace;
  renderer.toneMapping = THREE.NeutralToneMapping;
  renderer.toneMappingExposure = 1.0;
  return renderer;
}
function makeEnv(renderer) {
  const pmrem = new THREE.PMREMGenerator(renderer);
  const room = new RoomEnvironment();
  const tex = pmrem.fromScene(room, 0.04).texture;
  room.dispose?.();
  pmrem.dispose();
  return tex;
}
// Environment map and the two lights of a scene. Returns the map and the key light.
export function lightScene(scene, renderer) {
  const envTex = makeEnv(renderer);
  scene.environment = envTex;
  scene.environmentIntensity = ENV_INTENSITY;
  const key = new THREE.DirectionalLight(0xffffff, 1.1);
  key.position.set(-120, 220, 260);
  scene.add(key);
  const fill = new THREE.HemisphereLight(0xffffff, 0x8a8f96, 0.35);
  scene.add(fill);
  return { envTex, key };
}
// explicit envMap so each material's envMapIntensity applies (scene.environment
// would use scene.environmentIntensity for all of them)
export function applyEnv(group, envTex) {
  group.traverse((o) => {
    const m = o.material;
    if (!m || !('envMapIntensity' in m)) return;
    if (m.envMapIntensity === 1) m.envMapIntensity = ENV_INTENSITY;
    m.envMap = envTex;
  });
}
// After a restored context: render targets lost their content, so the
// environment map is made again, and every texture is uploaded again.
// Returns the new map.
export function renewEnv(scene, renderer, envTex) {
  const env = makeEnv(renderer);
  scene.environment = env;
  scene.traverse((o) => {
    const m = o.material;
    if (!m) return;
    if (m.envMap === envTex) m.envMap = env;
    for (const k of ['map', 'emissiveMap', 'normalMap', 'roughnessMap']) if (m[k] && m[k] !== env) m[k].needsUpdate = true;
    m.needsUpdate = true;
  });
  envTex.dispose();
  return env;
}

async function buildLive(v) {
  const renderer = makeRenderer();
  if (!renderer) return false;
  const canvas = renderer.domElement;
  v.renderer = renderer;
  v.canvas = canvas;
  v.el.insertBefore(canvas, v.markerLayer);
  v.envTex = lightScene(v.scene, renderer).envTex;

  const parts = await loadModel(v.dev.model);
  const mats = makeMaterials();
  const built = v.dev.build(parts, mats);
  v.content.add(built.group);
  applyEnv(built.group, v.envTex);
  v.displayMatrix = built.displayMatrix;
  if (built.display) {
    v.displayMesh = built.display;
    const c = document.createElement('canvas');
    [c.width, c.height] = v.dev.screen ? v.dev.screen.size : [480, 480];
    v.screenCtx = c.getContext('2d');
    v.screenTex = new THREE.CanvasTexture(c);
    v.screenTex.colorSpace = THREE.SRGBColorSpace;
    v.screenTex.anisotropy = Math.min(8, renderer.capabilities.getMaxAnisotropy());
    built.display.material.emissiveMap = v.screenTex;
    built.display.material.needsUpdate = true;
    v.screenImg = await loadScreen(v.page, v.lang, v.dev.screen?.folder);
    v.shown = { page: v.page, lang: v.lang };   // page and language of screenImg
    drawScreen(v, v.screenImg, null, 0, 0);
  }
  // soft contact shadow under the model (fixed in the scene)
  const bb = new THREE.Box3().setFromObject(v.pitchGroup);
  const size = bb.getSize(new THREE.Vector3());
  const sh = new THREE.Mesh(new THREE.PlaneGeometry(1, 1),
    new THREE.MeshBasicMaterial({ map: shadowTexture(), transparent: true, depthWrite: false, toneMapped: false }));
  sh.rotation.x = -Math.PI / 2;
  sh.scale.set(Math.max(size.x, 40) * 1.2, Math.max(size.z, 30) * 1.6, 1);
  sh.position.set((bb.min.x + bb.max.x) / 2, bb.min.y - 1.5, (bb.min.z + bb.max.z) / 2);
  sh.renderOrder = -1;
  v.scene.add(sh);

  canvas.addEventListener('webglcontextlost', (e) => {
    e.preventDefault();
    v.contextLost = true;
    // the still shows the start pose: put the model and the markers there
    if (v.cancelDrag) v.cancelDrag();
    v.slide = null;
    v.yaw = v.dev.startYaw; v.pitch = v.dev.startPitch;
    applyPose(v);
    v.el.classList.remove('is-live');
    v.el.classList.add('is-lost');   // the lost canvas is hidden (the browser paints an icon in it)
    if (document.activeElement === canvas) canvas.blur();
    updateStill(v);
    placeMarkers(v);
    canvas.tabIndex = -1;
  });
  canvas.addEventListener('webglcontextrestored', () => {
    v.contextLost = false;
    v.envTex = renewEnv(v.scene, v.renderer, v.envTex);
    if (v.sim) demoRedraw(v);
    else if (v.screenImg) drawScreen(v, v.screenImg, null, 0, 0);
    if (v.screenTex) v.screenTex.needsUpdate = true;
    canvas.tabIndex = 0;
    v.el.classList.remove('is-lost');
    v.el.classList.add('is-live');
    invalidate(v);
  });
  return true;
}

function drawScreen(v, a, b, offset, dir) {
  const g = v.screenCtx, { width: w, height: h } = g.canvas;
  g.fillStyle = '#000';
  g.fillRect(0, 0, w, h);
  if (!b) { g.drawImage(a, 0, 0, w, h); }
  else {   // the slide between two pages (a device with pages: 480 x 480)
    g.drawImage(a, -dir * offset, 0, 480, 480);
    g.drawImage(b, dir * (480 - offset), 0, 480, 480);
  }
  v.screenTex.needsUpdate = true;
}

// ---------------------------------------------------------------- markers
function buildMarkers(v) {
  const layer = v.markerLayer;
  layer.querySelectorAll('.viewer-marker').forEach((b) => b.remove());
  v.svg.replaceChildren();
  v.markers = [];
  if (v.style === 'none') { layer.hidden = true; return; }
  layer.hidden = false;
  const list = lists(v).find((l) => (l.dataset.page || 'main') === v.page);
  const items = list ? Array.from(list.querySelectorAll(':scope > li')) : [];
  // the device's own set (labels, or numbers with a legend that lists its ids)
  const devIds = (v.dev.labelMarkers || []).map((m) => m.id);
  const deviceSet = v.style === 'labels' || items.some((li) => devIds.includes(li.dataset.feature));
  const set = markerSet(v.device, v.page, deviceSet ? 'labels' : v.style, v.displayMatrix || displayMatrixOf(v.device), v.style);
  for (const m of set) {
    let n = m.n;
    if (v.style === 'numbers' && items.length) {
      const i = items.findIndex((li) => li.dataset.feature === m.id);
      if (i >= 0) n = i + 1;
    }
    const btn = document.createElement('button');
    btn.type = 'button';
    btn.className = 'viewer-marker ' + (v.style === 'labels' ? 'is-label' : 'is-number');
    btn.dataset.feature = m.id;
    btn.setAttribute('aria-label', `${n}: ${m.title}`);
    const num = document.createElement('span');
    num.className = 'viewer-marker-num';
    num.textContent = String(n);
    num.setAttribute('aria-hidden', 'true');
    btn.append(num);
    if (v.style === 'labels') {
      const t = document.createElement('span');
      t.className = 'viewer-marker-title';
      t.textContent = m.title;
      t.setAttribute('aria-hidden', 'true');
      btn.append(t);
    }
    // leader: thin white halo under the orange line, so it shows on the dark
    // display and on the light page; small dot on the anchor
    const halo = document.createElementNS('http://www.w3.org/2000/svg', 'line');
    const line = document.createElementNS('http://www.w3.org/2000/svg', 'line');
    const dot = document.createElementNS('http://www.w3.org/2000/svg', 'circle');
    halo.setAttribute('class', 'viewer-leader-halo');
    line.setAttribute('class', 'viewer-leader');
    dot.setAttribute('class', 'viewer-anchor');
    v.svg.append(halo, line, dot);
    btn.addEventListener('pointerenter', () => setHover(v, m.id, true));
    btn.addEventListener('pointerleave', () => setHover(v, m.id, false));
    btn.addEventListener('focus', () => { stopSway(v); setHover(v, m.id, true); });
    btn.addEventListener('blur', () => setHover(v, m.id, false));
    btn.addEventListener('click', () => { v.pinned = v.pinned === m.id ? null : m.id; refreshActive(v); });
    layer.append(btn);
    // a second marker of the same feature shows its number only (the first has the title)
    const dup = v.markers.some((o) => o.id === m.id);
    v.markers.push({ ...m, dup, nShown: n, btn, halo, line, dot, wa: new THREE.Vector3(), wl: new THREE.Vector3(), wn: new THREE.Vector3(), side: null, away: null });
  }
  refreshActive(v);
  placeMarkers(v);
}

function setHover(v, id, on) {
  if (on) v.hover = id; else if (v.hover === id) v.hover = null;
  refreshActive(v);
}
function refreshActive(v) {
  const id = v.hover || v.pinned;
  for (const m of v.markers || []) m.btn.classList.toggle('is-active', m.id === id);
  for (const m of v.markers || []) {
    for (const e of [m.halo, m.line, m.dot]) e.classList.toggle('is-active', m.id === id);
    setDotR(v, m);
  }
  lists(v).forEach((l) => l.querySelectorAll(':scope > li').forEach((li) => {
    li.classList.toggle('is-active', !!id && li.dataset.feature === id && !l.hidden);
  }));
  v.swayPaused = !!id;
  if (!id) invalidate(v);
}
function bindLists(v) {
  for (const l of lists(v)) {
    if (l._viewerBound) continue;
    l._viewerBound = true;
    const liOf = (e) => e.target.closest && e.target.closest('li[data-feature]');
    l.addEventListener('pointerover', (e) => { const li = liOf(e); if (li) setHover(v, li.dataset.feature, true); });
    l.addEventListener('pointerout', (e) => { const li = liOf(e); if (li && !li.contains(e.relatedTarget)) setHover(v, li.dataset.feature, false); });
    l.addEventListener('focusin', (e) => { const li = liOf(e); if (li) setHover(v, li.dataset.feature, true); });
    l.addEventListener('focusout', (e) => { const li = liOf(e); if (li) setHover(v, li.dataset.feature, false); });
    l.addEventListener('click', (e) => { const li = liOf(e); if (li) { v.pinned = v.pinned === li.dataset.feature ? null : li.dataset.feature; refreshActive(v); } });
  }
}

function setDotR(v, m) {
  const r = (v.dotR || 2.5) * (m.dot.classList.contains('is-active') ? 1.4 : 1);
  m.dot.setAttribute('r', r.toFixed(2));
}
const _p = new THREE.Vector3(), _c = new THREE.Vector3();
function toScreen(v, w, out) {
  _p.copy(w).project(v.camera);
  out.x = (_p.x + 1) / 2 * v.w;
  out.y = (1 - _p.y) / 2 * v.h;
  return out;
}
function placeMarkers(v) {
  if (!v.markers || !v.markers.length || !v.w) return;
  v.content.updateMatrixWorld(true);
  const mw = v.content.matrixWorld;
  const nm = new THREE.Matrix3().getNormalMatrix(mw);
  v.svg.setAttribute('viewBox', `0 0 ${v.w} ${v.h}`);
  // anchor dot: about 5 px across at a 520 px box, scaling with the box
  v.dotR = Math.max(1.8, 2.5 * v.w / 520);
  const a = {}, l = {};
  for (const m of v.markers) {
    m.wa.copy(m.anchor).applyMatrix4(mw);
    m.wl.copy(m.label).applyMatrix4(mw);
    m.wn.copy(m.normal).applyMatrix3(nm).normalize();
    toScreen(v, m.wa, a); toScreen(v, m.wl, l);
    const facing = m.wn.dot(_c.copy(v.camera.position).sub(m.wa).normalize());
    const op = m.always ? 1 : Math.max(0, Math.min(1, (facing - 0.03) / 0.17));
    m.screen = { ax: a.x, ay: a.y, lx: l.x, ly: l.y, opacity: op };
    const dx = l.x - a.x, dy = l.y - a.y;
    const side = Math.abs(dx) >= Math.abs(dy) ? (dx < 0 ? 'left' : 'right') : (dy < 0 ? 'top' : 'bottom');
    if (side !== m.side) { m.btn.classList.remove('side-' + m.side); m.btn.classList.add('side-' + side); m.side = side; }
    if (m.title && v.style === 'labels') {
      // keep the pill text inside the viewer box: wrap it when the side is short
      const r = v.compact ? 11 : 13;
      const room = side === 'left' ? l.x - r - 6 - 4 : v.w - l.x - r - 6 - 4;
      const pillW = Math.round(room);
      if (pillW !== m.maxW) {
        m.maxW = pillW;
        m.btn.style.setProperty('--viewer-pill-max', Math.max(pillW, 0) + 'px');
        // no room for the text inside the box: number only (the name stays in aria-label)
        m.btn.classList.toggle('is-bare', pillW < 56 || m.dup);
      }
    }
    m.btn.style.transform = `translate(${l.x.toFixed(1)}px, ${l.y.toFixed(1)}px)`;
    m.btn.style.opacity = op.toFixed(3);
    for (const ln of [m.halo, m.line]) {
      ln.setAttribute('x1', l.x.toFixed(1)); ln.setAttribute('y1', l.y.toFixed(1));
      ln.setAttribute('x2', a.x.toFixed(1)); ln.setAttribute('y2', a.y.toFixed(1));
      ln.style.opacity = op.toFixed(3);
    }
    m.dot.setAttribute('cx', a.x.toFixed(1)); m.dot.setAttribute('cy', a.y.toFixed(1));
    setDotR(v, m);
    m.dot.style.opacity = op.toFixed(3);
    const away = op < 0.1;
    if (away !== m.away) {
      m.away = away;
      m.btn.classList.toggle('is-away', away);
      if (away) { m.btn.tabIndex = -1; m.btn.setAttribute('aria-hidden', 'true'); }
      else { m.btn.removeAttribute('tabindex'); m.btn.removeAttribute('aria-hidden'); }
    }
  }
}

// ---------------------------------------------------------------- loop
function invalidate(v) {
  v.dirty = true;
  if (v.live && !v.raf && v.visible !== false) v.raf = requestAnimationFrame((t) => tick(v, t));
}
function swayOn(v) {
  return v.swayWanted && !v.swayStopped && !reduced.matches && v.live;
}
function stopSway(v) { v.swayStopped = true; }
function tick(v, now) {
  v.raf = 0;
  if (v.contextLost) {
    // no drawing until the context is back; frame() callers still get an answer
    v.lastTick = null;
    placeMarkers(v);
    const w = v.frameWaiters; v.frameWaiters = []; w.forEach((r) => r());
    return;
  }
  if (v.visible === false) { v.lastTick = null; return; }
  let more = false;
  if (swayOn(v)) {
    const dt = v.lastTick != null ? Math.min(now - v.lastTick, 50) : 0;
    if (!v.swayPaused) v.swayT += dt;
    v.yaw = v.dev.startYaw + SWAY_DEG * Math.sin(2 * Math.PI * v.swayT / SWAY_PERIOD);
    more = !v.swayPaused;
  }
  if (v.slide) {
    const s = v.slide;
    const t = Math.max(0, Math.min(1, (now - s.start) / SLIDE_MS));
    const e = 1 - Math.pow(1 - t, 3);
    drawScreen(v, s.from, s.to, e * 480, s.dir);
    if (t >= 1) {
      v.slide = null;
      // demo: the composed picture of the shown page (the demo may have loaded during the slide)
      drawScreen(v, (v.sim && composePage(v, v.shown.page, v.shown.lang, v.screenImg)) || s.to, null, 0, 0);
    } else more = true;
  }
  applyPose(v);
  v.renderer.render(v.scene, v.camera);
  v.frames = (v.frames || 0) + 1;
  placeMarkers(v);
  v.dirty = false;
  const waiters = v.frameWaiters; v.frameWaiters = [];
  waiters.forEach((r) => r());
  if (!v.ready) {
    v.ready = true;
    v.el.classList.add('is-live');
    v.el.dispatchEvent(new CustomEvent('viewer:ready', { bubbles: true, detail: { id: v.el.id, webgl: true } }));
  }
  v.lastTick = more ? now : null;
  if (more) v.raf = requestAnimationFrame((t2) => tick(v, t2));
}

function resize(v) {
  const r = v.el.getBoundingClientRect();
  const w = Math.max(1, Math.round(r.width)), h = Math.max(1, Math.round(r.height));
  if (w === v.w && h === v.h && v.dpr === Math.min(window.devicePixelRatio || 1, MAX_DPR)) return;
  v.w = w; v.h = h;
  v.compact = w < 480;
  v.el.classList.toggle('is-compact', v.compact);
  for (const m of v.markers || []) m.maxW = null;
  v.dpr = Math.min(window.devicePixelRatio || 1, MAX_DPR);
  applyView(v);
  if (v.renderer) {
    v.renderer.setPixelRatio(v.dpr);
    v.renderer.setSize(w, h, false);
    invalidate(v);
  } else placeMarkers(v);
}

// ---------------------------------------------------------------- changes
async function onAttrs(v) {
  const prev = { page: v.page, lang: v.lang, style: v.style, sway: v.swayWanted };
  readAttrs(v);
  updateControls(v);
  if (!v.mounted) return;
  if (v.style !== prev.style) { applyView(v); applyStillScale(v); invalidate(v); }
  if (v.style !== prev.style || (v.page !== prev.page && v.dev.pages)) buildMarkers(v);
  if (v.swayWanted !== prev.sway) { if (!v.swayWanted) stopSway(v); invalidate(v); }
  if (!v.live) { updateStill(v); return; }
  if (v.screenCtx && (v.page !== prev.page || v.lang !== prev.lang)) {
    // demo: the open profile list does not stay open over another page
    if (v.sim && v.page !== prev.page) v.sim.closeList();
    await showScreen(v, prev.page);
  }
}
// the screen picture of data-page / data-lang, with the 200 ms slide when the page changed
async function showScreen(v, prevPage) {
  const want = v.page + '-' + v.lang;
  v.wantScreen = want;
  const img = await loadScreen(v.page, v.lang, v.dev.screen?.folder).catch(() => null);
  // demo: switch only once the pieces of the new language are there
  if (img && v.sim && !(await demoAtlasReady(v, v.lang))) return;
  if (!img || v.wantScreen !== want) return;
  let from = v.slide ? v.slide.to : v.screenImg, to = img;
  if (v.sim && !v.slide) from = composePage(v, v.shown.page, v.shown.lang, v.screenImg) || from;
  v.screenImg = img;
  v.shown = { page: v.page, lang: v.lang };
  if (v.sim) to = composePage(v, v.page, v.lang, img) || img;
  const di = PAGES.indexOf(v.page) - PAGES.indexOf(prevPage);
  if (reduced.matches || di === 0 || !from) { v.slide = null; drawScreen(v, to, null, 0, 0); }
  else v.slide = { from, to, dir: Math.sign(di), start: performance.now() };
  invalidate(v);
}
// the still sits in a clipping box, so scaling it never widens the page
function wrapStill(v) {
  const img = v.el.querySelector('.viewer-still');
  if (!img || img.parentElement.classList.contains('viewer-still-clip')) return;
  const clip = document.createElement('div');
  clip.className = 'viewer-still-clip';
  img.replaceWith(clip);
  clip.append(img);
}
// the still is rendered at camera.stillFov: scale it to this viewer's framing
function applyStillScale(v) {
  const img = v.el.querySelector('.viewer-still');
  if (!img) return;
  const sh = v.dev ? shiftFor(v) : 0;
  img.style.transform = (sh ? `translateX(${(sh * 100).toFixed(2)}%) ` : '') + `scale(${stillScale(v).toFixed(4)})`;
}
function updateStill(v) {
  const img = v.el.querySelector('.viewer-still');
  if (!img) return;
  applyStillScale(v);
  const name = stillName(v.dev, v.dev.stills[v.page] || v.dev.stills.main);
  const url = asset('stills/' + name);
  if (img.src !== url && v.dev.stills[v.page]) {
    // another picture: srcset (the hero's two widths) names the first one
    // and would win over src
    img.removeAttribute('srcset'); img.removeAttribute('sizes');
    img.src = url;
  }
}

// ---------------------------------------------------------------- mount
function addOverlay(v) {
  v.markerLayer = document.createElement('div');
  v.markerLayer.className = 'viewer-markers';
  v.markerLayer.setAttribute('role', 'group');
  v.markerLayer.setAttribute('aria-label', t('viewer.markers'));
  v.svg = document.createElementNS('http://www.w3.org/2000/svg', 'svg');
  v.svg.setAttribute('class', 'viewer-leaders');
  v.svg.setAttribute('aria-hidden', 'true');
  v.markerLayer.append(v.svg);
  v.el.append(v.markerLayer);
}

async function mount(v) {
  if (v.mounted) return;
  v.mounted = true;
  setupScene(v);
  addOverlay(v);
  bindLists(v);
  new ResizeObserver(() => resize(v)).observe(v.el);
  // Part one, when the viewer comes near the window: the still picture
  // (rendered with the start camera at 1:1) with the markers on top
  v.live = false;
  resize(v);
  buildMarkers(v);
  updateStill(v);
  placeMarkers(v);
  // Part two, at the first sign of a visitor (see visitorHere): the 3D model.
  // tools/still.html (data-still) has no visitor: at once
  let live = false;
  if (v.el.dataset.fallback !== 'true') {
    if (v.el.dataset.still !== 'true') await visitorHere;
    if (hasWebgl()) {
      try { live = await buildLive(v); } catch (e) { console.error('viewer:', e.message, e.stack); live = false; }
    }
  }
  v.live = live;
  v.w = v.h = null;      // the size again: the renderer is new
  resize(v);             // (the markers stay: displayMatrixOf() is build()'s matrix)
  if (!live) {
    // no WebGL: the still stays
    v.el.classList.add('is-fallback');
    if (v.renderer) { v.renderer.dispose(); v.renderer = null; }
    if (v.canvas) v.canvas.remove();
    updateStill(v);
    placeMarkers(v);
    v.ready = true;
    v.el.dispatchEvent(new CustomEvent('viewer:ready', { bubbles: true, detail: { id: v.el.id, webgl: false } }));
    return;
  }
  bindDrag(v);
  bindKeys(v);
  if (v.interactive && v.displayMesh) bindDemo(v);
  invalidate(v);
}

// A drag turns the model. On an interactive viewer a press that starts on the
// display is a press of the demo (press.mode 'tap' or 'slider', see the device
// demo section): a tap until the pointer has moved TAP_SLOP px, then a drag
// that turns the model from the down position, as any other drag.
function bindDrag(v) {
  let drag = null;   // { id, x, y, yaw, pitch, press }
  v.cancelDrag = () => {
    if (!drag) return;
    try { v.el.releasePointerCapture(drag.id); } catch (e) { /* already released */ }
    if (drag.press) demoPressEnd(v, drag.press, false);
    drag = null;
    v.el.classList.remove('is-dragging');
  };
  v.isDragging = () => !!drag;
  v.el.addEventListener('pointerdown', (e) => {
    if (e.button !== 0 || v.contextLost || e.target.closest('.viewer-marker')) return;
    stopSway(v);
    drag = { id: e.pointerId, x: e.clientX, y: e.clientY, yaw: v.yaw, pitch: v.pitch,
      press: v.interactive ? demoPressStart(v, e) : null };
    v.el.setPointerCapture(e.pointerId);
    if (!drag.press) v.el.classList.add('is-dragging');
  });
  v.el.addEventListener('pointermove', (e) => {
    if (!drag || e.pointerId !== drag.id) return;
    const p = drag.press;
    if (p && p.mode === 'slider') { demoSliderMove(v, e); return; }
    if (p) {
      if (Math.hypot(e.clientX - drag.x, e.clientY - drag.y) <= (TAP_SLOP[e.pointerType] || TAP_SLOP.touch)) return;
      demoPressEnd(v, p, false);   // the press became a drag: no click
      drag.press = null;
      v.el.classList.add('is-dragging');
    }
    v.yaw = drag.yaw + (e.clientX - drag.x) * 0.45;
    v.pitch = Math.max(-30, Math.min(30, drag.pitch + (e.clientY - drag.y) * 0.3));
    invalidate(v);
  });
  const end = (e) => {
    if (!drag || e.pointerId !== drag.id) return;
    // the browser took the touch to scroll the page: undo the turn it started
    if (e.type === 'pointercancel') { v.yaw = drag.yaw; v.pitch = drag.pitch; invalidate(v); }
    if (drag.press) demoPressEnd(v, drag.press, e.type === 'pointerup');
    drag = null;
    v.el.classList.remove('is-dragging');
  };
  v.el.addEventListener('pointerup', end);
  v.el.addEventListener('pointercancel', end);
}

// keyboard on the live canvas: Left / Right turn by 15 deg, Up / Down tilt
// by 10 deg (same +-30 deg limit as a drag), Home back to the start pose
function bindKeys(v) {
  const c = v.canvas;
  const alt = (v.el.querySelector('.viewer-still') || {}).alt || v.dev.title;
  c.tabIndex = 0;
  c.setAttribute('role', 'img');
  c.setAttribute('aria-label', alt.replace(/\.?\s*$/, '') + '. ' + t('viewer.keys')
    + (v.interactive ? ' ' + t('viewer.demo_keys') : ''));
  c.addEventListener('keydown', (e) => {
    if (v.contextLost || e.altKey || e.ctrlKey || e.metaKey) return;
    let yaw = v.yaw, pitch = v.pitch;
    switch (e.key) {
      case 'ArrowLeft': yaw -= 15; break;
      case 'ArrowRight': yaw += 15; break;
      case 'ArrowUp': pitch -= 10; break;
      case 'ArrowDown': pitch += 10; break;
      case 'Home': yaw = v.dev.startYaw; pitch = v.dev.startPitch; break;
      default:
        if (v.interactive && demoKey(v, e.key)) { e.preventDefault(); stopSway(v); }
        return;
    }
    e.preventDefault();
    stopSway(v);
    v.yaw = yaw;
    v.pitch = Math.max(-30, Math.min(30, pitch));
    invalidate(v);
  });
}

// ---------------------------------------------------------------- device demo
// Interactive viewers only (data-interactive="true"). The rules and the
// picture are js/sim.js; this section maps the pointer to screen pixels,
// loads the demo files on the first intent, composes the screen texture and
// runs the timers. Non-interactive viewers never reach any of it.
//
// Press: pointerdown -> demoPressStart() casts a ray through the pointer; only
// when the display is the first thing hit, the hit becomes screen pixels
// (0..480, the texture's own mapping, so the desktop tilt is included).
// 'slider': sim.sliderStart() took it, the pointer moves the slider (projected
// on the display plane, also off the display), the model does not turn.
// 'tap': sim.down() (pressed look); bindDrag() turns it into a drag after
// TAP_SLOP px (sim.cancel()), a release before that is sim.up().

const TAP_SLOP = { mouse: 6, pen: 8, touch: 10 };   // px before a press on the screen becomes a drag
const BRIGHT_MIN = 5, BRIGHT_MAX = 100;               // slider range (sim.js, firmware)
const SIM_DIR = 'sim/';                               // under assets/: sim.json and the atlases

let demoLib = null;              // Promise of { createSim, manifest }
const atlasCache = new Map();    // key ('common' | lang) -> Promise of the image
const atlasImages = new Map();   // key -> loaded image (synchronous access while drawing)

function loadDemo() {
  if (!demoLib) {
    demoLib = Promise.all([
      import('./sim.js'),
      fetch(asset(SIM_DIR + 'sim.json')).then((r) => {
        if (!r.ok) throw new Error('sim.json: ' + r.status);
        return r.json();
      }),
    ]).then(([mod, manifest]) => ({ createSim: mod.createSim, manifest })).catch((e) => {
      // not cached: the next hover, touch or focus tries again
      demoLib = null;
      console.warn('viewer: device demo not loaded (' + e.message + ')');
      throw e;
    });
  }
  return demoLib;
}
function loadAtlas(manifest, key) {
  if (!atlasCache.has(key)) {
    atlasCache.set(key, new Promise((resolve, reject) => {
      const file = manifest.atlases && manifest.atlases[key];
      if (!file) { reject(new Error('no atlas ' + key)); return; }
      const img = new Image();
      img.decoding = 'async';
      img.onload = () => { atlasImages.set(key, img); resolve(img); };
      img.onerror = () => reject(new Error('atlas ' + key));
      img.src = asset(SIM_DIR + file);
    }).catch((e) => {
      atlasCache.delete(key);
      console.warn('viewer: demo picture ' + key + ' not loaded');
      throw e;
    }));
  }
  return atlasCache.get(key);
}
// true once the atlas of `lang` is there (loads it), false when it failed
function demoAtlasReady(v, lang) {
  return loadAtlas(v.demoManifest, lang).then(() => true, () => false);
}

// first hover, touch or focus: manifest, sim.js, common atlas, atlas of the shown language
function ensureDemo(v) {
  if (v.sim || v.demoLoading || !v.live) return;
  v.demoLoading = true;
  loadDemo().then(({ createSim, manifest }) => {
    v.demoManifest = manifest;
    return Promise.all([loadAtlas(manifest, 'common'), loadAtlas(manifest, v.shown.lang)])
      .then(() => createSim(manifest, { texts: texts() }));
  }).then((sim) => {
    v.demoLoading = false;
    v.sim = sim;
    v.brightStart = v.demoManifest.start.brightness;
    demoRedraw(v);
    // a tap or key made while loading
    const q = v.demoQueued;
    v.demoQueued = null;
    if (q && q.page === v.shown.page) q.key ? demoKey(v, q.key) : demoTap(v, q.page, q.x, q.y);
  }, () => { v.demoLoading = false; });
}

const demoNow = (v) => performance.now() + (v.demoSkew || 0);

// brightness on the model: 0.35 at 5 %, 1 at 100 %, normalised so that the
// start value (the brightness the screen pictures were made at) is the picture
// as it is; never above 1 (a brighter value than the start shows as the start)
function brightFactor(b) { return 0.35 + 0.65 * (b - BRIGHT_MIN) / (BRIGHT_MAX - BRIGHT_MIN); }
function applyBrightness(v) {
  const k = Math.min(1, brightFactor(v.sim.state.brightness) / brightFactor(v.brightStart));
  const m = v.displayMesh.material;
  if (m.emissiveIntensity !== k) m.emissiveIntensity = k;
}

// the picture of `page` in the current state, on that page's own canvas;
// null while the atlas of `lang` is missing (it is loaded, then redrawn)
function composePage(v, page, lang, base) {
  const common = atlasImages.get('common'), atlas = atlasImages.get(lang);
  if (!common || !atlas) {
    loadAtlas(v.demoManifest, lang).then(() => demoRedraw(v), () => {});
    return null;
  }
  v.pageCanvas = v.pageCanvas || {};
  let c = v.pageCanvas[page];
  if (!c) { c = v.pageCanvas[page] = document.createElement('canvas'); c.width = c.height = 480; }
  const g = c.getContext('2d');
  g.imageSmoothingEnabled = false;   // pieces 1:1: the firmware frame pixel for pixel
  g.fillStyle = '#000';
  g.fillRect(0, 0, 480, 480);
  v.sim.draw(g, page, lang, { base, common, lang: atlas }, demoNow(v));
  return c;
}
// the state changed: compose the shown page again (a running slide picks up
// its canvas on the next frame), brightness, timers
function demoRedraw(v) {
  if (!v.sim || !v.screenCtx || !v.screenImg) return;
  applyBrightness(v);
  const pic = composePage(v, v.shown.page, v.shown.lang, v.screenImg);
  if (pic && !v.slide) drawScreen(v, pic, null, 0, 0);
  invalidate(v);
  scheduleDemo(v);
}

// One timer, for the next change the picture makes by itself (sim.nextChange():
// the next boost minute or its end, the idle reset). Nothing is pending otherwise.
function scheduleDemo(v) {
  clearTimeout(v.demoTimer);
  v.demoTimer = 0;
  const now = demoNow(v), next = v.sim.nextChange(now);
  if (next === Infinity) return;
  v.demoTimer = setTimeout(() => { v.demoTimer = 0; demoTick(v); }, Math.max(0, next - now) + 20);
}
function demoTick(v) {
  const now = demoNow(v);
  if (v.sim.tick(now)) { demoRedraw(v); return; }
  // nothing changed: a change still due now would only fire again at once, no timer for it
  if (v.sim.nextChange(now) > now) scheduleDemo(v);
}

// result of sim.up() / key() / sliderEnd(): picture, page and language wishes, live region
function demoApply(v, res) {
  if (res.changed) demoRedraw(v); else scheduleDemo(v);
  if (res.say) {
    const r = v.sayEl;
    r.textContent = '';
    // set after a moment, so the same text twice is announced twice
    setTimeout(() => { r.textContent = res.say; }, 30);
  }
  if (res.page && PAGES.includes(res.page) && res.page !== v.page) v.el.dataset.page = res.page;
  if (res.lang && LANGS.includes(res.lang) && res.lang !== v.lang) v.el.dataset.lang = res.lang;
}
// a whole tap at once (one made while the demo was loading)
function demoTap(v, page, x, y) {
  const now = demoNow(v);
  if (v.sim.sliderStart(page, x, y, now)) { demoApply(v, v.sim.sliderEnd(now)); return; }
  v.sim.down(page, x, y, now);
  demoApply(v, v.sim.up(page, x, y, now, v.lang));
}

// pointer -> ray through the camera (client coordinates)
const _ray = new THREE.Raycaster(), _ndc = new THREE.Vector2(), _plane = new THREE.Plane(),
  _hitP = new THREE.Vector3(), _nrm = new THREE.Vector3(), _inv = new THREE.Matrix4();
function rayAt(v, cx, cy) {
  const r = v.el.getBoundingClientRect();
  _ndc.set((cx - r.left) / r.width * 2 - 1, -((cy - r.top) / r.height) * 2 + 1);
  v.pitchGroup.updateMatrixWorld(true);
  _ray.setFromCamera(_ndc, v.camera);
  _ray.far = Infinity;
  return _ray;
}
// screen pixel under the pointer, or null when the display is not the first thing hit
function screenPixelAt(v, cx, cy) {
  const ray = rayAt(v, cx, cy);
  const d = ray.intersectObject(v.displayMesh, false)[0];
  if (!d || !d.uv) return null;
  ray.far = d.distance;
  const front = ray.intersectObject(v.content, true).some((h) => h.object !== v.displayMesh);
  ray.far = Infinity;
  if (front) return null;
  return { x: d.uv.x * 480, y: (1 - d.uv.y) * 480 };
}
// screen x of the pointer projected on the display plane (slider), or null
function screenXOnPlane(v, cx, cy) {
  const ray = rayAt(v, cx, cy);
  const m = v.displayMesh.matrixWorld;
  _plane.setFromNormalAndCoplanarPoint(_nrm.set(0, 0, 1).transformDirection(m), _hitP.setFromMatrixPosition(m));
  if (!ray.ray.intersectPlane(_plane, _hitP)) return null;
  _hitP.applyMatrix4(_inv.copy(m).invert());
  return (_hitP.x / v.displayMesh.geometry.parameters.width + 0.5) * 480;
}
// client coordinates of a screen pixel at the current pose (tests)
function screenPixelToClient(v, px, py) {
  v.pitchGroup.updateMatrixWorld(true);
  const g = v.displayMesh.geometry.parameters;
  const p = new THREE.Vector3((px / 480 - 0.5) * g.width, (0.5 - py / 480) * g.height, 0).applyMatrix4(v.displayMesh.matrixWorld).project(v.camera);
  const r = v.el.getBoundingClientRect();
  return { x: r.left + (p.x + 1) / 2 * r.width, y: r.top + (1 - p.y) / 2 * r.height };
}

// pointerdown (from bindDrag): a press object when it starts on the display, else null
function demoPressStart(v, e) {
  if (!v.displayMesh) return null;   // a device without a screen (data-device="bridge")
  const p = screenPixelAt(v, e.clientX, e.clientY);
  if (!p) return null;
  ensureDemo(v);
  const press = { mode: 'tap', page: v.shown.page, x: p.x, y: p.y, sim: !!v.sim };
  if (v.sim) {
    const now = demoNow(v);
    if (v.sim.sliderStart(press.page, p.x, p.y, now)) press.mode = 'slider';
    else if (v.sim.down(press.page, p.x, p.y, now)) demoRedraw(v);
    else scheduleDemo(v);
  }
  return press;
}
function demoSliderMove(v, e) {
  const x = screenXOnPlane(v, e.clientX, e.clientY);
  if (x == null) return;
  if (v.sim.sliderMove(x, demoNow(v))) demoRedraw(v);
}
// release (click = true) or cancel (drag, scroll, context lost)
function demoPressEnd(v, press, click) {
  if (!press.sim) {
    // pressed before the demo was there: a tap is applied now or when it arrives
    if (!click) return;
    if (v.sim) demoTap(v, press.page, press.x, press.y);
    else v.demoQueued = { page: press.page, x: press.x, y: press.y };
    return;
  }
  const now = demoNow(v);
  if (press.mode === 'slider') {
    // a cancel (the browser took the touch to scroll): the value from before
    demoApply(v, click ? v.sim.sliderEnd(now) : { changed: v.sim.sliderCancel() });
  } else if (click) demoApply(v, v.sim.up(press.page, press.x, press.y, now, v.lang));
  else if (v.sim.cancel()) demoRedraw(v); else scheduleDemo(v);
}

// keys on the focused canvas (main page): + / =, - / _, b, m, p; true when taken
const DEMO_KEYS = { '+': '+', '=': '+', '-': '-', _: '-', b: 'b', m: 'm', p: 'p' };
function demoKey(v, key) {
  const k = DEMO_KEYS[key.length === 1 ? key.toLowerCase() : ''];
  if (!k || !v.shown || v.shown.page !== 'main') return false;
  if (!v.sim) { ensureDemo(v); v.demoQueued = { page: 'main', key: k }; return true; }
  demoApply(v, v.sim.key('main', k, demoNow(v)));
  return true;
}

// hand cursor over pressable things (mouse): at most one ray per frame, none while a drag runs
function demoHover(v, e) {
  if (e.pointerType !== 'mouse') return;
  v.hoverAt = e.target.closest('.viewer-marker') ? null : { x: e.clientX, y: e.clientY };
  if (v.hoverRaf) return;
  v.hoverRaf = requestAnimationFrame(() => {
    v.hoverRaf = 0;
    let on = false;
    if (v.hoverAt && v.sim && !v.contextLost && !v.isDragging()) {
      const p = screenPixelAt(v, v.hoverAt.x, v.hoverAt.y);
      on = !!(p && v.sim.hit(v.shown.page, p.x, p.y));
    }
    v.el.classList.toggle('is-pressable', on);
  });
}

function bindDemo(v) {
  v.sayEl = document.createElement('div');
  v.sayEl.className = 'sr-only';
  v.sayEl.setAttribute('aria-live', 'polite');
  v.el.append(v.sayEl);
  const intent = () => {
    ensureDemo(v);
    // a language whose pieces failed to load: try again, then show it
    if (v.sim && v.shown && v.lang !== v.shown.lang && !atlasImages.has(v.lang) && !v.screenRetry) {
      v.screenRetry = true;
      demoAtlasReady(v, v.lang).then((ok) => { v.screenRetry = false; if (ok) showScreen(v, v.shown.page); });
    }
  };
  v.el.addEventListener('pointerenter', intent);
  v.el.addEventListener('touchstart', intent, { passive: true });
  v.el.addEventListener('focusin', intent);
  v.el.addEventListener('pointermove', (e) => { if (!v.isDragging()) demoHover(v, e); });
  v.el.addEventListener('pointerleave', () => { v.hoverAt = null; v.el.classList.remove('is-pressable'); });
}

// ---------------------------------------------------------------- init
const nearObserver = 'IntersectionObserver' in window ? new IntersectionObserver((entries) => {
  for (const en of entries) if (en.isIntersecting) {
    nearObserver.unobserve(en.target);
    mount(viewers.get(en.target));
  }
}, { rootMargin: '300px 0px' }) : null;
const visObserver = 'IntersectionObserver' in window ? new IntersectionObserver((entries) => {
  for (const en of entries) {
    const v = viewers.get(en.target);
    v.visible = en.isIntersecting;
    if (v.visible && v.mounted && v.live) invalidate(v);
  }
}, { rootMargin: '50px 0px' }) : null;

function init(el) {
  if (viewers.has(el)) return;
  const v = { el, frameWaiters: [], swayT: 0, lastTick: null, markers: [] };
  viewers.set(el, v);
  readAttrs(v);
  updateControls(v);
  wrapStill(v);
  applyStillScale(v);
  new MutationObserver(() => onAttrs(v)).observe(el, { attributes: true, attributeFilter: ['data-page', 'data-lang', 'data-markers', 'data-sway'] });
  if (el.id) {
    window.__viewers[el.id] = {
      setYaw(deg) { stopSway(v); v.yaw = deg; v.live ? invalidate(v) : (applyPose(v), placeMarkers(v)); },
      setPitch(deg) { stopSway(v); v.pitch = Math.max(-30, Math.min(30, deg)); v.live ? invalidate(v) : (applyPose(v), placeMarkers(v)); },
      frame() {
        if (!v.live) { if (v.mounted) { applyPose(v); placeMarkers(v); } return Promise.resolve(); }
        return new Promise((r) => { v.frameWaiters.push(r); invalidate(v); });
      },
      state: () => ({ live: !!v.live, ready: !!v.ready, yaw: v.yaw, pitch: v.pitch, page: v.page, lang: v.lang,
        frames: v.frames || 0, sliding: !!v.slide, swaying: swayOn(v) && !v.swayPaused, visible: v.visible }),
      markers: () => (v.markers || []).map((m) => {
        const r = m.btn.getBoundingClientRect(), box = v.el.getBoundingClientRect();
        return { id: m.id, n: m.nShown, ...m.screen, domX: r.left + r.width / 2 - box.left, domY: r.top + r.height / 2 - box.top,
          numX: (() => { const q = m.btn.querySelector('.viewer-marker-num').getBoundingClientRect(); return q.left + q.width / 2 - box.left; })(),
          numY: (() => { const q = m.btn.querySelector('.viewer-marker-num').getBoundingClientRect(); return q.top + q.height / 2 - box.top; })() };
      }),
      // bounding boxes of the model's meshes in device coordinates, for tests
      boxes() {
        const out = [];
        v.content.updateMatrixWorld(true);
        const inv = new THREE.Matrix4().copy(v.content.matrixWorld).invert();
        v.content.traverse((o) => {
          if (!o.isMesh) return;
          const b = new THREE.Box3().setFromObject(o).applyMatrix4(inv);
          out.push({ name: o.name, mat: o.material.color && o.material.color.getHexString(), min: b.min.toArray().map((x) => +x.toFixed(1)), max: b.max.toArray().map((x) => +x.toFixed(1)) });
        });
        return out;
      },
      // device demo (interactive viewers): the simulation (null until loaded),
      // client coordinates of a screen pixel at the current pose, demo state,
      // and a clock jump for timer tests (runs the timer check at once)
      get sim() { return v.sim || null; },
      screenToClient(px, py) { return v.displayMesh ? screenPixelToClient(v, px, py) : null; },
      demo: () => ({ interactive: !!v.interactive, loaded: !!v.sim, loading: !!v.demoLoading, queued: !!v.demoQueued,
        timer: !!v.demoTimer, brightness: v.displayMesh ? v.displayMesh.material.emissiveIntensity : null,
        shownPage: v.shown && v.shown.page, shownLang: v.shown && v.shown.lang, now: demoNow(v) }),
      advance(ms) { v.demoSkew = (v.demoSkew || 0) + ms; if (v.sim) demoTick(v); },
      // projection of a point in device coordinates (mm) to viewer pixels, for tests
      project(x, y, z) {
        applyPose(v); v.content.updateMatrixWorld(true);
        const p = new THREE.Vector3(x, y, z).applyMatrix4(v.content.matrixWorld);
        return toScreen(v, p, {});
      },
    };
  }
  if (nearObserver) { nearObserver.observe(el); visObserver.observe(el); }
  else mount(v);
}

document.addEventListener('click', (e) => {
  const b = e.target.closest && e.target.closest('[data-viewer-for]');
  if (!b) return;
  const el = document.getElementById(b.dataset.viewerFor);
  if (!el || !viewers.has(el)) return;
  if (b.dataset.setPage && PAGES.includes(b.dataset.setPage)) el.dataset.page = b.dataset.setPage;
  if (b.dataset.setLang && LANGS.includes(b.dataset.setLang)) el.dataset.lang = b.dataset.setLang;
});
reduced.addEventListener?.('change', () => viewers.forEach((v) => {
  // a slide stopped half way: show its final picture
  if (reduced.matches && v.slide) { const to = v.slide.to; v.slide = null; if (v.screenCtx) drawScreen(v, to, null, 0, 0); }
  if (v.mounted && v.live) invalidate(v);
}));

function scan() { document.querySelectorAll('[data-viewer]').forEach(init); }
if (document.readyState === 'loading') document.addEventListener('DOMContentLoaded', scan);
else scan();
