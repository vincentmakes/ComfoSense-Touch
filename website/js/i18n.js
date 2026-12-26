// Texts the scripts put on the page (marker names, aria texts, the spoken
// hints of the device demo). No DOM at import time: js/sim.js imports it in
// node too (tools/test_sim.mjs).
//
// EN is the English text of every key, and the only place it is written.
// A language page (/de/, ...) carries its table as
// <script type="application/json" id="i18n">, written by tools/build_pages.py
// from the "js" object of website/i18n/<lang>.json; t() reads it once and
// falls back to EN. The build reads the keys of EN from this file (the block
// between the two marker lines must stay strict JSON) and fails on a language
// file whose "js" keys differ; tools/test_i18n.mjs checks that every key here
// is used by a script and every key a script uses is here.
// {name} in a text is filled in by fmt().

// BEGIN EN (strict JSON, read by tools/build_pages.py)
export const EN = {
  "viewer.markers": "Feature markers",
  "viewer.keys": "Arrow keys turn the model.",
  "viewer.demo_keys": "Plus and minus change the fan speed, B boost, M mode, P profile.",
  "device.wall": "Wall display",
  "device.desktop": "Desktop display",
  "device.bridge": "MQTT bridge",
  "device.webapp": "Bridge box and phone",
  "marker.controls": "Controls",
  "marker.sensors": "Sensors & data",
  "marker.filter": "Filter change alert",
  "marker.time": "Time sync",
  "marker.mqtt": "MQTT bridge embedded",
  "marker.mode": "Auto / manual",
  "marker.airflow": "Air flow",
  "marker.power": "Power",
  "marker.bypass": "Bypass",
  "marker.balance": "Flow balance",
  "marker.recovery": "Heat recovery",
  "marker.energy": "Energy this year",
  "marker.brightness": "Brightness",
  "marker.nightmode": "Night mode",
  "marker.language": "Language",
  "marker.device": "Device information",
  "marker.wifi": "Wi-Fi",
  "marker.portal": "Setup portal",
  "marker.operation": "Operation",
  "marker.remote": "Remote client",
  "marker.stand": "Desktop stand",
  "marker.antenna": "Wi-Fi and MQTT",
  "marker.box": "CAN bus to the ComfoAir Q",
  "marker.holder": "Wall holder",
  "mount.controls": "Animation",
  "mount.play": "Play",
  "mount.pause": "Pause",
  "mount.prev": "Previous step",
  "mount.next": "Next step",
  "mount.progress": "Progress",
  "mount.step": "Step {n} of {total}: {title}",
  "sim.boost": "Boost, {min} minutes",
  "sim.boost_ended": "Boost ended, fan speed {speed}",
  "sim.speed": "Fan speed {speed}",
  "sim.mode_auto": "Mode auto",
  "sim.mode_auto_speed": "Mode auto, fan speed {speed}",
  "sim.mode_auto_boost_ended": "Mode auto, boost ended, fan speed {speed}",
  "sim.mode_manual": "Mode manual",
  "sim.profile": "Profile {profile}",
  "sim.profile_boost_ended": "Profile {profile}, boost ended, fan speed {speed}",
  "sim.profile.normal": "normal",
  "sim.profile.cool": "cool",
  "sim.profile.warm": "warm",
  "sim.list_open": "Profile list open",
  "sim.list_closed": "Profile list closed",
  "sim.page": "Page {page}",
  "sim.page.main": "main",
  "sim.page.performance": "performance",
  "sim.page.settings": "settings",
  "sim.page.network": "network",
  "sim.brightness": "Brightness {value} percent",
  "sim.night_on": "Night mode on",
  "sim.night_off": "Night mode off",
  "sim.night_window": "Screen off from {start} until {end}",
  "sim.language": "Language {language}",
  "sim.wifi_question": "Turn Wi-Fi off?",
  "sim.wifi_on": "Wi-Fi on",
  "sim.wifi_off": "Wi-Fi off",
  "sim.portal_open": "Setup portal open, {min} minutes",
  "sim.portal_closed": "Setup portal closed"
};
// END EN

let table;   // the page's table, null when it has none (English page)

function pageTable() {
  if (table !== undefined) return table;
  table = null;
  try {
    const el = typeof document !== 'undefined' && document.getElementById('i18n');
    if (el) {
      const data = JSON.parse(el.textContent);
      if (data && typeof data === 'object') table = data;
    }
  } catch (e) {
    table = null;   // a broken table: English
  }
  return table;
}

// {name} -> vars.name (left as it is when vars has no such name)
export function fmt(text, vars) {
  if (!vars) return text;
  return text.replace(/\{(\w+)\}/g, (m, k) => (Object.prototype.hasOwnProperty.call(vars, k) ? String(vars[k]) : m));
}

// The page's text of `key` (English when the page has none), filled with vars
export function t(key, vars) {
  const tab = pageTable();
  const text = tab && typeof tab[key] === 'string' ? tab[key] : EN[key];
  return fmt(text === undefined ? key : text, vars);
}

// Every key with the page's text: the table js/sim.js is given
export function texts() {
  const out = { ...EN };
  const tab = pageTable();
  if (tab) for (const k of Object.keys(EN)) if (typeof tab[k] === 'string') out[k] = tab[k];
  return out;
}
