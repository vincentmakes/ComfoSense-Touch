// Test of the script texts (website/js/i18n.js and the scripts that use it).
// Plain node, no packages: node website/tools/test_i18n.mjs (from any directory).
//
// Checks:
//   - every key a script asks for with t('...') or say('...') is in EN;
//   - every key of EN is asked for by some script (no dead text that a
//     translator would translate for nothing);
//   - a key built from a prefix ('sim.page.' + page) is known here, and each
//     of its keys is in EN (PREFIXES below names the list it is built from);
//   - the {placeholders} of a text are the names the script passes
//     (say('sim.speed', { speed }) needs "{speed}" and nothing else);
//   - t() and fmt() in node: English without a page, a missing key is the key
//     itself, an unknown {name} stays as written.
// One line per failure, a final line, exit code 1 on a failure.

import { readFileSync, readdirSync } from 'node:fs';
import { fileURLToPath, pathToFileURL } from 'node:url';
import path from 'node:path';

const here = path.dirname(fileURLToPath(import.meta.url));
const js = path.join(here, '..', 'js');
const { EN, t, fmt, texts } = await import(pathToFileURL(path.join(js, 'i18n.js')).href);

const failures = [];
let checks = 0;
const check = (ok, msg) => { checks++; if (!ok) failures.push(msg); };

const read = (name) => readFileSync(path.join(js, name), 'utf8');
const array = (text, name) => {
  const m = text.match(new RegExp('const\\s+' + name + '\\s*=\\s*\\[([^\\]]*)\\]'));
  return m ? [...m[1].matchAll(/['"]([^'"]+)['"]/g)].map((x) => x[1]) : null;
};

// Keys built from a prefix: the list each one is built from
const devices = read('devices.js');
const sim = read('sim.js');
const PREFIXES = {
  'sim.profile.': array(sim, 'PROFILE_NAMES'),
  'sim.page.': array(devices, 'PAGES'),
};
for (const [prefix, list] of Object.entries(PREFIXES)) {
  check(Array.isArray(list) && list.length > 0, `the list of ${prefix} keys cannot be read`);
}

// Every call in the scripts (not js/vendor/)
const used = new Set();
const files = readdirSync(js).filter((n) => n.endsWith('.js'));
const PLACEHOLDER = /\{(\w+)\}/g;
for (const name of files) {
  const text = read(name);
  // t('key') / say('key', { a: ..., b }) with a literal key
  // (the rest of the call is read after the key, so a call inside the
  // arguments of another one is found too)
  for (const m of text.matchAll(/\b(t|say)\(\s*'([^']+)'/g)) {
    const [, fn, key] = m;
    const line = text.slice(0, m.index).split('\n').length;
    const after = text.slice(m.index + m[0].length).match(/^\s*(\)|,\s*\{([^{}]*?)\}\s*\)|\+)/);
    const tail = after && after[1][0] === ',' ? ',' : after && after[1];
    const vars = after && after[2];
    check(after !== null, `${name}:${line}: ${fn}('${key}' ...) cannot be read (a literal key, then ")" or ", { vars })" or " + list item")`);
    if (tail === '+') {
      const list = PREFIXES[key];
      check(list !== undefined, `${name}:${line}: ${fn}('${key}' + ...) builds a key from an unknown prefix (add it to PREFIXES)`);
      for (const item of list || []) {
        used.add(key + item);
        check(key + item in EN, `${name}:${line}: ${key + item} is not in EN`);
      }
      continue;
    }
    used.add(key);
    check(key in EN, `${name}:${line}: ${fn}('${key}') is not in EN`);
    if (!(key in EN)) continue;
    const want = new Set([...EN[key].matchAll(PLACEHOLDER)].map((x) => x[1]));
    const given = new Set((vars || '').split(',').map((s) => s.split(':')[0].trim()).filter(Boolean));
    check(want.size === given.size && [...want].every((v) => given.has(v)),
      `${name}:${line}: ${key} has {${[...want].join('}, {')}}, the script passes ${JSON.stringify([...given])}`);
  }
  // say(cond ? 'a' : 'b'): both keys, neither with a placeholder
  for (const m of text.matchAll(/\b(t|say)\(\s*[^'()]*\?\s*'([^']+)'\s*:\s*'([^']+)'\s*\)/g)) {
    const line = text.slice(0, m.index).split('\n').length;
    for (const key of [m[2], m[3]]) {
      used.add(key);
      check(key in EN, `${name}:${line}: ${m[1]}(... '${key}') is not in EN`);
      check(!/\{\w+\}/.test(EN[key] || ''), `${name}:${line}: ${key} has a placeholder, the script passes none`);
    }
  }
}
for (const key of Object.keys(EN)) {
  check(used.has(key), `EN key ${key} is used by no script (remove it, or the script lost its call)`);
}

// t() and fmt() in node: no page, so English
check(JSON.stringify(texts()) === JSON.stringify(EN) && texts() !== EN, 'texts() without a page: a copy of EN');
check(t('sim.speed', { speed: 2 }) === 'Fan speed 2', 't() without a page: English ' + t('sim.speed', { speed: 2 }));
check(t('no.such.key') === 'no.such.key', 'a missing key: the key itself');
check(fmt('A {a}, B {b}', { a: 1 }) === 'A 1, B {b}', 'fmt: an unknown {name} stays ' + fmt('A {a}, B {b}', { a: 1 }));

for (const f of failures) console.log('FAIL ' + f);
console.log(`test_i18n: ${failures.length ? failures.length + ' failed, ' : 'ok, '}${checks} checks, ${Object.keys(EN).length} keys, ${used.size} used`);
process.exit(failures.length ? 1 : 0);
