// The mounting animation of the main page: <div data-mounting> in #mounting.
// The steps and every pose are js/mounting_steps.js, the model is
// js/mounting_scene.js; this file loads, draws and plays them. The seven steps
// are plain HTML ([data-mount-step]) and read without it. Controls are made
// here, so nothing dead is on the page without JavaScript or without WebGL:
// then the still picture stays. Built when the section comes near the window.
import * as THREE from './vendor/three.module.min.js';
import { LANGS } from './devices.js';
import { DEG, MAX_DPR, hasWebgl, visitorHere, reduced, loadModel, loadScreen, makeRenderer, lightScene, applyEnv, renewEnv } from './viewer.js';
import { STEPS, TOTAL, stepAt, poseAt } from './mounting_steps.js';
import { buildMounting } from './mounting_scene.js';
import { t } from './i18n.js';

const FOV = 20;
const END = 0.001;             // s: "the end of step n" is just before the next one begins
const AMBIENT = 0.5;            // environment light on the parts (0.9 in the viewers)
const MAX_TILT = 45;           // deg, camera tilt and drag together
const RETURN_MS = 900;         // a turned model comes back to the camera's own view while it plays
const PAGE_LANG = LANGS.includes(document.documentElement.lang) ? document.documentElement.lang : 'en';

const clamp = (x, a, b) => Math.max(a, Math.min(b, x));
const endOf = (i) => STEPS[i].end - END;

function init(el) {
  const root = el.closest('section') || document;
  const v = {
    el, root, time: 0, step: 0, playing: false, stopAt: TOTAL, yaw: 0, pitch: 0, visible: true, frames: 0, waiters: [],
    items: STEPS.map((s) => root.querySelector(`[data-mount-step="${s.id}"]`)),
    controls: root.querySelector('[data-mount-controls]'),
  };
  window.__mounting = {
    // the time in seconds (paused there), a promise of the drawn frame, and the state: for tests
    seek(s) { pause(v); setTime(v, s); return window.__mounting.frame(); },
    frame: () => new Promise((r) => { if (!v.live) r(); else { v.waiters.push(r); invalidate(v); } }),
    state: () => ({ live: !!v.live, ready: !!v.ready, time: v.time, total: TOTAL, step: v.step, playing: v.playing,
      yaw: v.yaw, pitch: v.pitch, frames: v.frames, visible: v.visible, reduced: reduced.matches,
      pictures: (v.drawn || []).map((name) => v.pictures[name].src) }),
    steps: STEPS,
    context: () => v.renderer && v.renderer.getContext(),
  };
  if (!('IntersectionObserver' in window)) { mount(v); return; }
  const near = new IntersectionObserver((entries) => {
    if (!entries.some((e) => e.isIntersecting)) return;
    near.disconnect();
    mount(v);
  }, { rootMargin: '300px 0px' });
  near.observe(el);
  new IntersectionObserver((entries) => {
    v.visible = entries[entries.length - 1].isIntersecting;
    if (v.visible) invalidate(v);   // goes on where it was when it played
  }).observe(el);
}

// ---------------------------------------------------------------- build
async function mount(v) {
  // as the viewers: the 3D starts at the first sign of a visitor (js/viewer.js);
  // tools/still.html (data-still) has no visitor
  if (v.el.dataset.still !== 'true') await visitorHere;
  if (hasWebgl()) {
    try { await build(v); v.live = true; } catch (e) { console.error('mounting:', e.message); }
  }
  if (!v.live) {
    if (v.renderer) { v.renderer.dispose(); v.renderer.domElement.remove(); v.renderer = null; }
    v.el.classList.add('is-fallback');
    v.ready = true;
    return;
  }
  makeControls(v);
  bindSteps(v);
  bindTurn(v);
  new ResizeObserver(() => resize(v)).observe(v.el);
  resize(v);
  if (reduced.matches) v.time = endOf(v.step);
  reduced.addEventListener?.('change', () => {
    if (reduced.matches) { pause(v); v.yaw = v.pitch = 0; setTime(v, endOf(v.step), v.step); }
    showState(v);
  });
  showStep(v);
  showState(v);
  invalidate(v);
}

async function build(v) {
  const [parts, network, main] = await Promise.all([loadModel('wall.json'), loadScreen('network-first', PAGE_LANG), loadScreen('main', PAGE_LANG)]);
  const renderer = makeRenderer();
  if (!renderer) throw new Error('no WebGL context');
  v.renderer = renderer;
  v.canvas = renderer.domElement;
  v.scene = new THREE.Scene();
  v.camera = new THREE.PerspectiveCamera(FOV, 1, 10, 3000);
  const { envTex, key } = lightScene(v.scene, renderer);
  v.envTex = envTex;
  // shadows, so the distance between the parts and the wall can be seen
  renderer.shadowMap.enabled = true;
  key.position.setLength(500);
  key.castShadow = true;
  key.shadow.mapSize.set(2048, 2048);
  key.shadow.normalBias = 0.6;
  key.shadow.radius = 3;
  Object.assign(key.shadow.camera, { left: -210, right: 210, top: 210, bottom: -210, near: 100, far: 1000 });

  // pivot as in the viewers: outer (pitch) > yaw > content, the point the
  // camera looks at in the middle
  v.model = buildMounting(parts);
  v.content = new THREE.Group();
  v.yawGroup = new THREE.Group();
  v.pitchGroup = new THREE.Group();
  v.content.add(v.model.root); v.yawGroup.add(v.content); v.pitchGroup.add(v.yawGroup); v.scene.add(v.pitchGroup);
  applyEnv(v.model.root, envTex);
  // less light from all sides and more from the lamp than in the viewers:
  // white parts in front of white parts need their shading
  v.model.root.traverse((o) => { if (o.material && o.material.envMap) o.material.envMapIntensity = Math.min(o.material.envMapIntensity, AMBIENT); });
  key.intensity = 2;
  v.model.root.traverse((o) => { if (o.isMesh && o !== v.model.screen) o.castShadow = o.receiveShadow = true; });

  // the screen: dark, then the NETWORK page as at the first start (setup
  // Wi-Fi, password and QR code), then the main page
  const c = document.createElement('canvas');
  c.width = c.height = 480;
  v.screenCtx = c.getContext('2d');
  v.pictures = { network, main };
  v.screenTex = new THREE.CanvasTexture(c);
  v.screenTex.colorSpace = THREE.SRGBColorSpace;
  v.screenTex.anisotropy = Math.min(8, renderer.capabilities.getMaxAnisotropy());
  v.model.screen.material.emissiveMap = v.screenTex;

  v.el.append(v.canvas);
  v.canvas.addEventListener('webglcontextlost', (e) => {
    e.preventDefault();
    v.lost = true;
    pause(v);
    v.cancelDrag();
    v.el.classList.remove('is-live');
    v.el.classList.add('is-lost');
    v.canvas.tabIndex = -1;
    showControls(v, false);
  });
  v.canvas.addEventListener('webglcontextrestored', () => {
    v.lost = false;
    v.envTex = renewEnv(v.scene, renderer, v.envTex);
    v.canvas.tabIndex = 0;
    v.el.classList.remove('is-lost');
    v.el.classList.add('is-live');
    showControls(v, true);
    invalidate(v);
  });
}

// ---------------------------------------------------------------- drawing
function draw(v) {
  const p = poseAt(v.time);
  v.model.setPose(p);
  v.content.position.set(-p.view.target[0], -p.view.target[1], -p.view.target[2]);
  v.yawGroup.rotation.y = (p.view.yaw + v.yaw) * DEG;
  v.pitchGroup.rotation.x = clamp(p.view.pitch + v.pitch, -MAX_TILT, MAX_TILT) * DEG;
  v.camera.position.z = p.view.width / 2 / Math.tan(FOV * DEG / 2);
  const s = p.screen, shown = s.network + '/' + s.main;
  if (shown !== v.shown) {
    v.shown = shown;
    const g = v.screenCtx;
    g.globalAlpha = 1;
    g.fillStyle = '#000';
    g.fillRect(0, 0, 480, 480);
    v.drawn = ['network', 'main'].filter((name) => s[name]);
    for (const name of v.drawn) {
      g.globalAlpha = s[name];
      g.drawImage(v.pictures[name], 0, 0, 480, 480);
    }
    v.screenTex.needsUpdate = true;
  }
  v.renderer.render(v.scene, v.camera);
  v.frames++;
}
function invalidate(v) {
  if (v.live && !v.raf && v.visible) v.raf = requestAnimationFrame((now) => tick(v, now));
}
function tick(v, now) {
  v.raf = 0;
  if (v.lost) { v.waiters.splice(0).forEach((r) => r()); return; }
  if (!v.visible) { v.last = null; return; }
  if (v.playing) {
    const dt = v.last == null ? 0 : Math.min(now - v.last, 100);
    if (!v.dragging && (v.yaw || v.pitch)) {
      const k = Math.exp(-dt / RETURN_MS);
      v.yaw = Math.abs(v.yaw) < 0.05 ? 0 : v.yaw * k;
      v.pitch = Math.abs(v.pitch) < 0.05 ? 0 : v.pitch * k;
    }
    const time = Math.min(v.time + dt / 1000, v.stopAt);
    if (time >= v.stopAt) v.playing = false;
    setTime(v, time);
  }
  draw(v);
  v.waiters.splice(0).forEach((r) => r());
  if (!v.ready) { v.ready = true; v.el.classList.add('is-live'); showControls(v, true); }
  v.last = v.playing ? now : null;
  if (v.playing) invalidate(v);
}
function resize(v) {
  const r = v.el.getBoundingClientRect();
  const w = Math.max(1, Math.round(r.width)), h = Math.max(1, Math.round(r.height));
  v.renderer.setPixelRatio(Math.min(window.devicePixelRatio || 1, MAX_DPR));
  v.renderer.setSize(w, h, false);
  v.camera.aspect = w / h;
  v.camera.updateProjectionMatrix();
  invalidate(v);
}

// ---------------------------------------------------------------- playing
function setTime(v, time) {
  v.time = clamp(time, 0, TOTAL);
  const step = stepAt(v.time);
  if (step !== v.step) { v.step = step; showStep(v, true); }
  showState(v);
  invalidate(v);
}
function pause(v) { v.playing = false; v.last = null; showState(v); }
function play(v, from, to) {
  v.yaw %= 360;                  // back the short way
  if (Math.abs(v.yaw) > 180) v.yaw -= Math.sign(v.yaw) * 360;
  v.stopAt = to;
  v.playing = true;
  v.last = null;
  setTime(v, from);
}
function toggle(v) {
  if (v.playing) pause(v);
  else play(v, v.time >= TOTAL - 2 * END ? 0 : v.time, TOTAL);
}
// To a step: while everything plays, go on from its start; else play that step
// alone. Without motion: its end at once.
function goTo(v, i) {
  if (i < 0 || i >= STEPS.length) return;
  if (reduced.matches) { v.yaw = v.pitch = 0; setTime(v, endOf(i)); return; }
  play(v, STEPS[i].start, v.playing && v.stopAt === TOTAL ? TOTAL : endOf(i));
}

// ---------------------------------------------------------------- controls
const icon = (name) => `<svg class="icon" aria-hidden="true" focusable="false"><use href="#i-${name}"/></svg>`;
function makeControls(v) {
  if (!v.controls) return;       // tools/still.html
  const button = (cls, name, label, act) => {
    const b = document.createElement('button');
    b.type = 'button';
    b.className = 'mount-btn ' + cls;
    b.innerHTML = icon(name);
    if (label) { b.setAttribute('aria-label', label); b.title = label; }
    b.addEventListener('click', () => { if (b.getAttribute('aria-disabled') !== 'true') act(); });
    return b;
  };
  const now = document.createElement('p');
  now.className = 'mount-now';
  now.setAttribute('aria-hidden', 'true');       // the live region and the slider say the same
  v.now = now;
  v.playBtn = button('mount-play', 'play', '', () => toggle(v));
  v.playBtn.append(document.createElement('span'));
  v.prevBtn = button('mount-prev', 'arrow', t('mount.prev'), () => goTo(v, v.step - 1));
  v.nextBtn = button('mount-next', 'arrow', t('mount.next'), () => goTo(v, v.step + 1));
  v.range = document.createElement('input');
  Object.assign(v.range, { type: 'range', className: 'mount-range', min: 0, max: TOTAL, step: 'any', value: 0 });
  v.range.setAttribute('aria-label', t('mount.progress'));
  // without motion the slider goes from step to step
  const slide = (time) => { pause(v); setTime(v, reduced.matches ? endOf(stepAt(time)) : time); };
  v.range.addEventListener('input', () => slide(+v.range.value));
  // steps on or back by key; past the first or last step: the very start or
  // end, so a key never moves the slider the other way
  const toStep = (by) => {
    const i = v.step + by;
    pause(v);
    setTime(v, i < 0 ? 0 : i >= STEPS.length ? TOTAL : reduced.matches ? endOf(i) : STEPS[i].start);
  };
  v.range.addEventListener('keydown', (e) => {
    if (e.altKey || e.ctrlKey || e.metaKey) return;
    const one = { ArrowRight: 1, ArrowUp: 1, ArrowLeft: -1, ArrowDown: -1 }[e.key];
    const page = { PageUp: 1, PageDown: -1 }[e.key];
    if (page || (one && reduced.matches)) toStep(page || one);
    else if (one) slide(v.time + one);
    else if (e.key === 'Home') { pause(v); setTime(v, 0); }
    else if (e.key === 'End') { pause(v); setTime(v, TOTAL); }
    else return;
    e.preventDefault();
  });
  v.say = document.createElement('p');
  v.say.className = 'sr-only';
  v.say.setAttribute('aria-live', 'polite');
  const row = document.createElement('div');
  row.className = 'mount-row';
  row.append(v.playBtn, v.prevBtn, v.nextBtn, v.range);
  v.controls.setAttribute('role', 'group');
  v.controls.setAttribute('aria-label', t('mount.controls'));
  v.controls.append(now, row, v.say);
}
const titleOf = (v, i) => { const s = v.items[i] && v.items[i].querySelector('strong'); return s ? s.textContent : ''; };
function stepText(v) {
  const n = v.step + 1, total = STEPS.length, title = titleOf(v, v.step);
  return t('mount.step', { n, total, title });
}

// Controls and step buttons only while the model is there
function showControls(v, on) {
  if (v.controls) v.controls.classList.toggle('is-on', on);
  v.items.forEach((li, i) => {
    const s = li && li.querySelector('strong');
    if (!s) return;
    if (on && !s.querySelector('button')) {
      const b = document.createElement('button');
      b.type = 'button';
      b.append(...s.childNodes);
      s.append(b);
    } else if (!on) { const b = s.querySelector('button'); if (b) b.replaceWith(...b.childNodes); }
    li.classList.toggle('is-link', on);
    if (on && i === v.step) li.setAttribute('aria-current', 'step'); else li.removeAttribute('aria-current');
  });
}
// a click anywhere on a step (its title is the button for the keyboard)
function bindSteps(v) {
  v.items.forEach((li, i) => li && li.addEventListener('click', (e) => {
    if (!li.classList.contains('is-link')) return;
    // the end of marking this step's text with the mouse is not a click on it
    // (on its button, by mouse or key, it always is)
    const sel = window.getSelection();
    if (!e.target.closest('button') && sel && !sel.isCollapsed && li.contains(sel.anchorNode)) return;
    goTo(v, i);
    // one column: the list is under the model, bring the model back into view
    const r = v.el.getBoundingClientRect();
    if (r.top < 0 || r.top + r.height * 0.7 > window.innerHeight) v.el.scrollIntoView({ block: 'center' });
  }));
}
function showStep(v, say) {
  v.items.forEach((li, i) => {
    if (!li || !li.classList.contains('is-link')) return;
    if (i === v.step) li.setAttribute('aria-current', 'step'); else li.removeAttribute('aria-current');
  });
  if (!v.controls || !v.now) return;
  v.now.textContent = stepText(v);
  if (say) v.say.textContent = stepText(v);
  v.range.setAttribute('aria-valuetext', stepText(v));
  v.prevBtn.setAttribute('aria-disabled', String(v.step === 0));
  v.nextBtn.setAttribute('aria-disabled', String(v.step === STEPS.length - 1));
}
function showState(v) {
  if (!v.range) return;
  v.range.value = v.time;
  v.range.style.setProperty('--done', (v.time / TOTAL * 100).toFixed(2) + '%');
  v.playBtn.hidden = reduced.matches;
  if (v.shownPlaying === v.playing) return;
  v.shownPlaying = v.playing;
  v.playBtn.querySelector('use').setAttribute('href', v.playing ? '#i-pause' : '#i-play');
  v.playBtn.querySelector('span').textContent = t(v.playing ? 'mount.pause' : 'mount.play');
}

// ---------------------------------------------------------------- turning
// Drag and arrow keys as in the viewers (js/viewer.js bindDrag, bindKeys). The
// turn is added to the camera's own view; while it plays it fades out again.
function bindTurn(v) {
  const c = v.canvas;
  const turn = (yaw, pitch) => {
    const own = poseAt(v.time).view.pitch;
    v.yaw = yaw;
    v.pitch = clamp(pitch, -MAX_TILT - own, MAX_TILT - own);
    invalidate(v);
  };
  let drag = null;
  const stop = () => { drag = null; v.dragging = false; v.el.classList.remove('is-dragging'); };
  v.cancelDrag = stop;
  v.el.addEventListener('pointerdown', (e) => {
    if (e.button !== 0 || v.lost || drag) return;
    drag = { id: e.pointerId, x: e.clientX, y: e.clientY, yaw: v.yaw, pitch: v.pitch };
    v.dragging = true;
    v.el.setPointerCapture(e.pointerId);
    v.el.classList.add('is-dragging');
  });
  v.el.addEventListener('pointermove', (e) => {
    if (drag && e.pointerId === drag.id) turn(drag.yaw + (e.clientX - drag.x) * 0.45, drag.pitch + (e.clientY - drag.y) * 0.3);
  });
  const end = (e) => {
    if (!drag || e.pointerId !== drag.id) return;
    // the browser took the touch to scroll the page: undo the turn it started
    if (e.type === 'pointercancel') turn(drag.yaw, drag.pitch);
    stop();
  };
  v.el.addEventListener('pointerup', end);
  v.el.addEventListener('pointercancel', end);
  const alt = (v.el.querySelector('.viewer-still') || {}).alt || '';
  c.tabIndex = 0;
  c.setAttribute('role', 'img');
  c.setAttribute('aria-label', alt.replace(/\.?\s*$/, '') + '. ' + t('viewer.keys'));
  c.addEventListener('keydown', (e) => {
    if (v.lost || e.altKey || e.ctrlKey || e.metaKey) return;
    switch (e.key) {
      case 'ArrowLeft': turn(v.yaw - 15, v.pitch); break;
      case 'ArrowRight': turn(v.yaw + 15, v.pitch); break;
      case 'ArrowUp': turn(v.yaw, v.pitch - 10); break;
      case 'ArrowDown': turn(v.yaw, v.pitch + 10); break;
      case 'Home': turn(0, 0); break;
      default: return;
    }
    e.preventDefault();
  });
}

document.querySelectorAll('[data-mounting]').forEach(init);
