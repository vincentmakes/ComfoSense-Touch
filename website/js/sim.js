// Device demo: the rules of the touch screen, ported from the firmware, and
// the picture of the screen composed from pieces of firmware renders.
// No DOM, no three.js, no globals: runs in the browser and in node
// (tested by tools/test_sim.mjs). The manifest is assets/sim/sim.json.
//
// The viewer owns the page and the language; the simulation only returns the
// wish to change them. Every `now` is milliseconds from the caller's clock.

// control_manager.h BOOST_DURATION_MS: one press = 20 minutes
const BOOST_MS = 20 * 60 * 1000;
// GUI_update_boost_timer_display() (control_manager.cpp): "%02d'" capped at 99
const BOOST_SHOWN_MAX = 99;
// night_window.h NIGHT_STEP_MINUTES, NIGHT_MINUTES_PER_DAY
const NIGHT_STEP = 30;
const DAY_MIN = 1440;
// brightness_limits.h BRIGHTNESS_MIN_PERCENT; lv_slider_set_range(slider, min, 100) in screen_settings.c
const BRIGHT_MIN = 5;
const BRIGHT_MAX = 100;
// LVGL lv_indev.c LV_INDEV_DEF_SCROLL_LIMIT: lv_slider.c update_knob_pos()
// moves the knob only after the finger has moved this far (a tap sets the
// value on release)
const SLIDER_DRAG_PX = 10;
// Site rule (not on the device): 5 minutes without input = start state
const IDLE_MS = 5 * 60 * 1000;

// strings.c lang_codes[] / GUI_lang_next(): the order of the language button
const LANGS = ['en', 'de', 'fr', 'it', 'nl', 'es'];
const LANG_NAMES = { en: 'English', de: 'Deutsch', fr: 'Français', it: 'Italiano', nl: 'Nederlands', es: 'Español' };
// Order of the profile button (control_manager.h setTempProfile: 0 normal, 1 cool, 2 warm)
const PROFILE_NAMES = ['normal', 'cool', 'warm'];
const PAGES = ['main', 'performance', 'settings'];

// Pressable things and their pressed piece (none: no pressed look on the device)
const PRESSED_PIECE = {
  minus: () => 'minus_p',
  plus: () => 'plus_p',
  boost: () => 'boost_p',
  mode: (s) => 'mode_' + s.mode + '_p',
  profile: (s) => 'profile' + s.profile + '_p',
  startMinus: () => 'startMinus_p',
  startPlus: () => 'startPlus_p',
  endMinus: () => 'endMinus_p',
  endPlus: () => 'endPlus_p',
  lang: () => 'langbtn_p',
};
const STEPPERS = ['startMinus', 'startPlus', 'endMinus', 'endPlus'];

const pad = (n, w) => String(n).padStart(w, '0');
const hhmm = (m) => pad(Math.floor(m / 60), 2) + pad(m % 60, 2);
const clock = (m) => pad(Math.floor(m / 60), 2) + ':' + pad(m % 60, 2);
const inRect = (r, x, y) => !!r && x >= r[0] && x < r[0] + r[2] && y >= r[1] && y < r[1] + r[3];

// night_window.h night_step_time(): one step of NIGHT_STEP_MINUTES, wrapping
// 23:30 <-> 00:00; a result equal to the other end is skipped by one more step
export function nightStepTime(value, delta, other) {
  const step = delta * NIGHT_STEP;
  let next = (((value + step) % DAY_MIN) + DAY_MIN) % DAY_MIN;
  if (next === other) next = (((next + step) % DAY_MIN) + DAY_MIN) % DAY_MIN;
  return next;
}

export function createSim(manifest) {
  const hit = manifest.hit;
  const pieces = manifest.pieces || { common: {}, lang: {} };
  const drawCfg = manifest.draw || {};
  const start = manifest.start;

  let state;
  let lastActivity = null;   // time of the last down / key / slider input, null = idle
  let lastNow = 0;           // latest time seen: draw() without `now` shows the boost minutes of then
  let slider = null;         // { x0, x, moved } while a finger is on the slider

  function startState() {
    return {
      speed: start.speed,
      boost: null,
      mode: start.mode,
      profile: start.profile,
      listOpen: false,
      brightness: start.brightness,
      night: { on: start.night.on, start: start.night.start, end: start.night.end },
      pressed: null,
    };
  }

  function reset() {
    state = startState();
    lastActivity = null;
    slider = null;
  }
  reset();

  function activity(now) {
    lastNow = now;
    lastActivity = now;
  }

  // ------------------------------------------------------------ boost

  // control_manager.cpp getRemainingBoostMinutes(): (remaining_ms + 59999) / 60000,
  // shown capped at 99 (GUI_update_boost_timer_display)
  function minutesLeft(now) {
    if (!state.boost || now >= state.boost.until) return 0;
    return Math.min(BOOST_SHOWN_MAX, Math.floor((state.boost.until - now + 59999) / 60000));
  }

  // control_manager.cpp endBoost() / toggleMode(): the speed from before the boost
  function endBoost() {
    state.speed = state.boost.prev;
    state.boost = null;
  }

  // control_manager.cpp activateBoost(): start (remember the speed, speed 3)
  // or extend the end by BOOST_DURATION_MS
  function boost(now) {
    if (state.boost) {
      state.boost.until += BOOST_MS;
    } else {
      state.boost = { until: now + BOOST_MS, prev: state.speed };
      state.speed = 3;
    }
    return 'Boost, ' + Math.floor((state.boost.until - now + 59999) / 60000) + ' minutes';
  }

  // control_manager.cpp increaseFanSpeed() / decreaseFanSpeed(): during a
  // boost the press only ends it (endBoost(false), no step); else 0..3,
  // nothing at the limits
  function step(delta) {
    if (state.boost) {
      endBoost();
      return 'Boost ended, fan speed ' + state.speed;
    }
    const next = state.speed + delta;
    if (next < 0 || next > 3) return undefined;
    state.speed = next;
    return 'Fan speed ' + next;
  }

  // control_manager.cpp toggleMode(): to auto drops a running boost (previous
  // speed); to manual keeps it running
  function toggleMode() {
    if (state.mode === 'manual') {
      state.mode = 'auto';
      if (state.boost) {
        endBoost();
        return 'Mode auto, boost ended, fan speed ' + state.speed;
      }
      return 'Mode auto';
    }
    state.mode = 'manual';
    return 'Mode manual';
  }

  // control_manager.cpp setTempProfile(): ends a boost (also for the profile
  // already shown: LVGL lv_dropdown.c list_release_handler() always sends
  // VALUE_CHANGED); the list closes (GUI_Events.c modedropdown Value_Changed)
  function setProfile(p) {
    state.listOpen = false;
    state.profile = p;
    let say = 'Profile ' + PROFILE_NAMES[p];
    if (state.boost) {
      endBoost();
      say += ', boost ended, fan speed ' + state.speed;
    }
    return say;
  }

  // ------------------------------------------------------------ settings

  // lv_slider.c update_knob_pos(): value = (dx * range + w / 2) / w + min,
  // C integer division, clamped to the range
  function sliderValue(x) {
    const [x5, x100] = hit.settings.sliderX;
    const w = x100 - x5;
    const v = Math.trunc(((x - x5) * (BRIGHT_MAX - BRIGHT_MIN) + Math.trunc(w / 2)) / w) + BRIGHT_MIN;
    return Math.max(BRIGHT_MIN, Math.min(BRIGHT_MAX, v));
  }

  // screen_settings.c night_step_event_cb(): start steps against end and the other way round
  function nightStep(which) {
    const n = state.night;
    const delta = which.endsWith('Plus') ? 1 : -1;
    if (which.startsWith('start')) n.start = nightStepTime(n.start, delta, n.end);
    else n.end = nightStepTime(n.end, delta, n.start);
    return 'Screen off from ' + clock(n.start) + ' until ' + clock(n.end);
  }

  // ------------------------------------------------------------ hit testing

  // Item of the open list under y: LVGL lv_dropdown.c get_id_on_point()
  // picks the option by the height alone, so a press on the list's border
  // counts for the nearest item
  function listItemAt(y) {
    const items = hit.main.listItems;
    let best = 0;
    let bestDist = Infinity;
    items.forEach((r, i) => {
      const d = y < r[1] ? r[1] - y : y >= r[1] + r[3] ? y - (r[1] + r[3] - 1) : 0;
      if (d < bestDist) { best = i; bestDist = d; }
    });
    return 'item' + best;
  }

  function hitTest(page, x, y) {
    const h = hit[page];
    if (!h) return null;
    if (page === 'main') {
      // The list lies on LVGL's top layer, over everything else
      if (state.listOpen && inRect(h.list, x, y)) return listItemAt(y);
      for (const name of ['minus', 'plus', 'boost', 'mode', 'profile']) {
        if (inRect(h[name], x, y)) return name;
      }
    } else if (page === 'settings') {
      if (inRect(h.slider, x, y)) return 'slider';
      if (inRect(h.switch, x, y)) return 'switch';
      if (inRect(h.lang, x, y)) return 'lang';
      // screen_settings.c show_night_enabled(): steppers LV_STATE_DISABLED
      // while the switch is off (a disabled object gets no press)
      if (state.night.on) {
        for (const name of STEPPERS) if (inRect(h[name], x, y)) return name;
      }
    }
    const dot = (h.dots || []).findIndex((r) => inRect(r, x, y));
    return dot >= 0 ? 'dot' + dot : null;
  }

  // ------------------------------------------------------------ picture

  // The pieces of `page` in drawing order: [key, x offset]. The end time is
  // the start time's picture moved right by draw.timeEndDx. `now` decides the
  // boost minutes shown.
  function pieceList(page, now) {
    const s = state;
    const keys = [];
    const push = (...ks) => ks.forEach((k) => keys.push([k, 0]));
    if (page === 'main') {
      if (s.boost) {
        push('fanboost');
        const m = minutesLeft(now);
        if (m > 0) push('timer' + pad(m, 2));
      } else {
        push('fan' + s.speed);
      }
      push('mode_' + s.mode, 'profile' + s.profile);
      if (s.pressed && PRESSED_PIECE[s.pressed]) push(PRESSED_PIECE[s.pressed](s));
      if (s.listOpen) {
        push('list' + s.profile);
        // lv_dropdown.c draw_list(): the option under the finger in the pressed look
        if (s.pressed && s.pressed.startsWith('item')) push('list' + s.profile + '_p' + s.pressed.slice(4));
      }
    } else if (page === 'settings') {
      const n = s.night;
      // Switch off: captions, times and steppers in the dimmed look
      push(n.on ? 'night_on' : 'night_off');
      const t = n.on ? 'time' : 'timeoff';
      push(t + hhmm(n.start));
      if (typeof drawCfg.timeEndDx === 'number') keys.push([t + hhmm(n.end), drawCfg.timeEndDx]);
      // Value text, then the slider band (track, bar and knob) for that value
      push(n.on ? 'sw_on' : 'sw_off', 'pct' + pad(s.brightness, 3), 'sl' + pad(s.brightness, 3));
      if (s.pressed && PRESSED_PIECE[s.pressed]) push(PRESSED_PIECE[s.pressed](s));
    }
    return keys;
  }

  // What the two pressable pages look like now (to tell whether a call changed the picture)
  const picture = () => JSON.stringify([pieceList('main', lastNow), pieceList('settings', lastNow)]);

  function drawPiece(ctx, images, key, dxOffset) {
    let rect = pieces.common && pieces.common[key];
    let img = images.common;
    if (!rect) {
      rect = pieces.lang && pieces.lang[key];
      img = images.lang;
    }
    if (!rect || !img) return;
    const [sx, sy, w, h, dx, dy] = rect;
    ctx.drawImage(img, sx, sy, w, h, dx + dxOffset, dy, w, h);
  }

  // `lang` only names the atlas the caller passes as images.lang
  function draw(ctx, page, lang, images, now = lastNow) {
    if (images.base) ctx.drawImage(images.base, 0, 0);
    for (const [key, dx] of pieceList(page, now)) drawPiece(ctx, images, key, dx);
  }

  // ------------------------------------------------------------ input

  // A press on anything but the list closes the open list: LVGL
  // lv_indev.c indev_click_focus() sends LV_EVENT_DEFOCUSED to the dropdown,
  // which closes it (lv_dropdown_event), and the press goes on as usual
  function closeListFor(page, name) {
    if (!state.listOpen) return;
    if (page !== 'main' || !(name === 'profile' || (name && name.startsWith('item')))) {
      state.listOpen = false;
    }
  }

  function down(page, x, y, now) {
    const before = picture();
    activity(now);
    const name = hitTest(page, x, y);
    closeListFor(page, name);
    state.pressed = name === 'slider' ? null : name;
    return picture() !== before;
  }

  // A click: what the firmware's LV_EVENT_CLICKED handler of `name` does
  function click(page, name, y, lang) {
    if (name.startsWith('dot')) {
      const target = PAGES[Number(name.slice(3))];
      if (target === page) return {};
      // GUI_Navigation.c show_page(): the list is closed before leaving the main page
      state.listOpen = false;
      return { page: target, say: 'Page ' + target };
    }
    switch (name) {
      case 'minus': return { say: step(-1) };
      case 'plus': return { say: step(1) };
      case 'boost': return { say: boost(lastNow) };
      case 'mode': return { say: toggleMode() };
      case 'profile':
        // lv_dropdown.c btn_release_handler(): open, or close an open list without a change
        state.listOpen = !state.listOpen;
        return { say: state.listOpen ? 'Profile list open' : 'Profile list closed' };
      case 'switch':
        // screen_settings.c night_switch_event_cb()
        state.night.on = !state.night.on;
        return { say: state.night.on ? 'Night mode on' : 'Night mode off' };
      case 'lang': {
        // screen_settings.c lang_button_event_cb(): GUI_lang_next()
        const next = LANGS[(Math.max(0, LANGS.indexOf(lang)) + 1) % LANGS.length];
        return { lang: next, say: 'Language ' + LANG_NAMES[next] };
      }
      default:
        if (name.startsWith('item')) {
          if (!state.listOpen) return {};
          return { say: setProfile(Number(listItemAt(y).slice(4))) };
        }
        if (STEPPERS.includes(name) && state.night.on) return { say: nightStep(name) };
        return {};
    }
  }

  // Release: LVGL sets LV_OBJ_FLAG_PRESS_LOCK on every child object, so the
  // pressed object is clicked wherever the finger is lifted (lv_indev.c
  // indev_proc_release()); only a press turned into a drag (cancel()) is no click.
  // The list picks its item by the release height (list_release_handler()).
  function up(page, x, y, now, lang) {
    const before = picture();
    lastNow = now;
    const name = state.pressed;
    if (!name) return { changed: picture() !== before };
    state.pressed = null;
    const res = click(page, name, y, lang);
    const out = { changed: picture() !== before };
    if (res.page) out.page = res.page;
    if (res.lang) out.lang = res.lang;
    if (res.say) out.say = res.say;
    return out;
  }

  function cancel() {
    const p = state.pressed;
    const changed = p !== null && (!!PRESSED_PIECE[p] || (p.startsWith('item') && state.listOpen));
    state.pressed = null;
    return changed;
  }

  // Keyboard on the focused canvas, main page only: + - b m, and p for the
  // next profile without opening the list
  function key(page, k, now) {
    if (page !== 'main') return { changed: false };
    const actions = {
      '+': () => step(1),
      '-': () => step(-1),
      b: () => boost(now),
      m: () => toggleMode(),
      p: () => setProfile((state.profile + 1) % PROFILE_NAMES.length),
    };
    const act = actions[k];
    if (!act) return { changed: false };
    const before = picture();
    activity(now);
    state.listOpen = false;
    const say = act();
    const out = { changed: picture() !== before };
    if (say) out.say = say;
    return out;
  }

  function sliderStart(page, x, y, now) {
    if (page !== 'settings' || hitTest(page, x, y) !== 'slider') return false;
    activity(now);
    slider = { x0: x, x, moved: false, before: state.brightness };
    return true;
  }

  // Returns true when the picture changed
  function sliderMove(x, now) {
    if (!slider) return false;
    activity(now);
    slider.x = x;
    if (!slider.moved && Math.abs(x - slider.x0) < SLIDER_DRAG_PX) return false;
    slider.moved = true;
    const v = sliderValue(x);
    if (v === state.brightness) return false;
    state.brightness = v;
    return true;
  }

  // Release on the slider: value at the last finger position (lv_slider.c
  // LV_EVENT_RELEASED -> update_knob_pos(obj, false)). Same return as up()
  function sliderEnd(now) {
    if (!slider) return { changed: false };
    activity(now);
    const v = sliderValue(slider.x);
    slider = null;
    const changed = v !== state.brightness;
    state.brightness = v;
    return { changed, say: 'Brightness ' + v + ' percent' };
  }

  // The press on the slider was taken by something else (the browser
  // scrolls the page): slider mode ends, the value from before sliderStart()
  // is back. True when the picture changed
  function sliderCancel() {
    if (!slider) return false;
    const changed = state.brightness !== slider.before;
    state.brightness = slider.before;
    slider = null;
    return changed;
  }

  // Same values as the start state (the press does not count)
  function atStart() {
    const s = state, st = startState();
    return s.speed === st.speed && !s.boost && s.mode === st.mode && s.profile === st.profile && !s.listOpen
      && s.brightness === st.brightness && s.night.on === st.night.on && s.night.start === st.night.start
      && s.night.end === st.night.end;
  }

  // The time at which tick() will next change the picture by itself:
  // the next boost minute shown (rounded up, capped at 99) or the boost end,
  // or the idle reset when the state is not the start state and no finger is
  // down. Infinity when nothing is pending
  function nextChange(now) {
    let next = Infinity;
    if (state.boost) {
      const left = state.boost.until - now;
      if (left <= 0) next = now;
      else {
        // shown m (1..99) becomes m - 1 when the time left reaches (m - 1) minutes
        const m = Math.min(BOOST_SHOWN_MAX, Math.floor((left + 59999) / 60000));
        next = state.boost.until - (m - 1) * 60000;
      }
    }
    if (lastActivity !== null && !state.pressed && !slider && !atStart()) {
      next = Math.min(next, lastActivity + IDLE_MS);
    }
    return next;
  }

  // Boost countdown and end (control_manager.cpp updateBoostTimer()), idle reset
  function tick(now) {
    const before = picture();
    lastNow = now;
    if (state.boost && now >= state.boost.until) endBoost();
    if (lastActivity !== null && !state.pressed && !slider && now - lastActivity >= IDLE_MS) {
      state = startState();
      lastActivity = null;
    }
    return picture() !== before;
  }

  // The viewer changed the page by other means: the list does not stay open
  // over the other page (GUI_Navigation.c show_page()). True when the picture changed
  function closeList() {
    const changed = state.listOpen;
    state.listOpen = false;
    return changed;
  }

  return {
    get state() { return state; },
    hit: hitTest,
    down,
    up,
    cancel,
    key,
    sliderStart,
    sliderMove,
    sliderEnd,
    sliderCancel,
    tick,
    nextChange,
    reset,
    closeList,
    minutesLeft,
    draw,
  };
}
