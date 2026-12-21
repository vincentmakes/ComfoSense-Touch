// Tests the install counter, functions/api/[[path]].js (Cloudflare Pages
// Function), in plain node: no packages, no Cloudflare runtime.
//
// Stand-ins (not Cloudflare's code):
//   - D1: a small part of its API (prepare().bind().run() / .first() /
//     .all(), batch()) on node's own SQLite (node:sqlite, DatabaseSync
//     in memory), so the function's SQL runs on a real SQLite;
//   - env.ASSETS.fetch: answers firmware/firmware.json;
//   - global fetch: GitHub (good list, 403 rate limit, timeout, bad JSON);
//   - context.waitUntil: collects the promises, the test awaits them;
//   - Date.now: a clock the test sets.
// Node 22 or later (node:sqlite). It may print an "experimental" warning.
//
//   node tools/test_functions.mjs

import { DatabaseSync } from 'node:sqlite';
import { fileURLToPath, pathToFileURL } from 'node:url';
import path from 'node:path';

const here = path.dirname(fileURLToPath(import.meta.url));
const fn = await import(pathToFileURL(path.join(here, '..', 'functions', 'api', '[[path]].js')).href);

let checks = 0;
let failures = 0;
function ok(cond, what) {
  checks++;
  if (!cond) {
    failures++;
    console.error('FAIL: ' + what);
  }
}
function eq(a, b, what) {
  const sa = JSON.stringify(a);
  const sb = JSON.stringify(b);
  ok(sa === sb, what + ' (got ' + sa + ', expected ' + sb + ')');
}

/* ---------- D1 stand-in on node:sqlite ---------- */

class Stmt {
  constructor(db, sql, params) { this.db = db; this.sql = sql; this.params = params || []; }
  bind(...params) { return new Stmt(this.db, this.sql, params); }
  exec() {
    if (this.db.broken) throw new Error('D1_ERROR: stand-in broken');
    return this.db.sqlite.prepare(this.sql).all(...this.params).map((r) => ({ ...r }));
  }
  async all() { return { success: true, results: this.exec(), meta: {} }; }
  async run() { return { success: true, results: this.exec(), meta: {} }; }
  async first() { const rows = this.exec(); return rows.length ? rows[0] : null; }
}

class D1 {
  constructor() { this.sqlite = new DatabaseSync(':memory:'); this.broken = false; }
  prepare(sql) {
    if (this.broken) throw new Error('D1_ERROR: stand-in broken');
    return new Stmt(this, sql);
  }
  async batch(stmts) {
    // D1 runs a batch as one transaction
    this.sqlite.exec('BEGIN');
    try {
      const out = stmts.map((s) => ({ success: true, results: s.exec(), meta: {} }));
      this.sqlite.exec('COMMIT');
      return out;
    } catch (e) {
      this.sqlite.exec('ROLLBACK');
      throw e;
    }
  }
  rows() {
    try {
      return this.sqlite.prepare('SELECT kind, version, day, n FROM counts ORDER BY day, kind, version')
        .all().map((r) => ({ ...r }));
    } catch (e) {
      return [];
    }
  }
  cache() {
    try {
      const r = this.sqlite.prepare("SELECT v, t FROM cache WHERE k = 'github'").get();
      return r ? { ...r } : null;
    } catch (e) {
      return null;
    }
  }
}

/* ---------- other stand-ins ---------- */

let clock = Date.UTC(2026, 11, 21, 12, 0, 0);
Date.now = () => clock;
const HOUR = 3600 * 1000;

const SITE_VERSION = '2.0.0';
function assets(version, status) {
  return {
    fetch: async (url) => {
      eq(new URL(url).pathname, '/firmware/firmware.json', 'ASSETS asked for firmware/firmware.json');
      if (status && status !== 200) return new Response('no', { status });
      return new Response(JSON.stringify({ version, chip: 'ESP32-S3' }), { status: 200 });
    }
  };
}

const RELEASES = [
  {
    tag_name: 'v2.0.0',
    assets: [
      { name: 'comfosense-touch-2.0.0-factory.bin', download_count: 10 },
      { name: 'comfosense-touch-2.0.0-update.bin', download_count: 5 },
      { name: 'comfosense-touch-factory.bin', download_count: 900 },
      { name: 'comfosense-touch-update.bin', download_count: 800 },
      { name: 'firmware.json', download_count: 700 }
    ]
  },
  {
    tag_name: 'v1.9.0',
    assets: [
      { name: 'comfosense-touch-1.9.0-update.bin', download_count: 2 },
      { name: 'firmware.bin', download_count: 50 }
    ]
  },
  { tag_name: 'v1.0.0', assets: [] }
];

let github = 'ok';       // ok | ratelimit | timeout | badjson | notlist
let githubCalls = 0;
let githubLast = null;
globalThis.fetch = async (url, init) => {
  githubCalls++;
  githubLast = { url: String(url), init };
  if (github === 'timeout') {
    const e = new Error('The operation was aborted due to timeout');
    e.name = 'TimeoutError';
    throw e;
  }
  if (github === 'ratelimit') return new Response('{"message":"API rate limit exceeded"}', { status: 403 });
  if (github === 'badjson') return new Response('<html>', { status: 200 });
  if (github === 'notlist') return new Response('{"message":"x"}', { status: 200 });
  return new Response(JSON.stringify(RELEASES), { status: 200 });
};

function context(request, env) {
  const waits = [];
  return { request, env, waits, waitUntil: (p) => { waits.push(p); } };
}

async function call(request, env) {
  const ctx = context(request, env);
  let answer;
  try {
    answer = await fn.onRequest(ctx);
  } catch (e) {
    ok(false, 'onRequest threw: ' + e);
    return { status: 0, headers: new Headers(), text: '', waits: ctx.waits };
  }
  ok(answer instanceof Response, 'onRequest answers a Response');
  await Promise.all(ctx.waits);
  const text = await answer.text();
  return { status: answer.status, headers: answer.headers, text, waits: ctx.waits };
}

const GOOD_HEADERS = {
  'Content-Type': 'application/json',
  'Origin': 'https://comfosense-touch.verdet.me',
  'X-Requested-With': 'ComfoSense'
};

function post(body, opts = {}) {
  const host = opts.host || 'comfosense-touch.verdet.me';
  const headers = { ...GOOD_HEADERS, ...(opts.headers || {}) };
  Object.keys(headers).forEach((k) => { if (headers[k] === null) delete headers[k]; });
  return new Request('https://' + host + '/api/installed', {
    method: opts.method || 'POST',
    headers,
    body: typeof body === 'string' ? body : JSON.stringify(body)
  });
}

function get(p, method = 'GET', host = 'comfosense-touch.verdet.me') {
  return new Request('https://' + host + p, { method });
}

function env(db, version = SITE_VERSION, status) {
  return { DB: db, ASSETS: assets(version, status) };
}

const today = () => new Date(clock).toISOString().slice(0, 10);

/* ---------- POST /api/installed ---------- */
{
  const db = new D1();
  const e = env(db);
  let r = await call(post({ kind: 'install', version: '2.0.0' }), e);
  eq(r.status, 204, 'good install: 204');
  eq(r.text, '', 'good install: no body');
  ok(!r.headers.has('Access-Control-Allow-Origin'), 'no CORS header');
  r = await call(post({ kind: 'update', version: '2.0.0' }), e);
  eq(r.status, 204, 'good update: 204');
  r = await call(post({ kind: 'install', version: '2.0.0' }), e);
  eq(db.rows(), [
    { kind: 'install', version: '2.0.0', day: today(), n: 2 },
    { kind: 'update', version: '2.0.0', day: today(), n: 1 }
  ], 'install and update counted under the current version');

  r = await call(post({ kind: 'install', version: '1.9.0' }), e);
  eq(r.status, 204, 'other version: 204');
  r = await call(post({ kind: 'update', version: '9.9.9' }), e);
  const other = db.rows().filter((x) => x.version === 'other');
  eq(other.map((x) => [x.kind, x.n]), [['install', 1], ['update', 1]], 'another version goes under other');
  ok(!db.rows().some((x) => x.version === '1.9.0' || x.version === '9.9.9'), 'no row for a made-up version');

  // the site's firmware.json cannot be read: other
  const db2 = new D1();
  await call(post({ kind: 'install', version: '2.0.0' }), env(db2, SITE_VERSION, 404));
  eq(db2.rows().map((x) => x.version), ['other'], 'firmware.json missing: other');
  const db3 = new D1();
  await call(post({ kind: 'install', version: '2.0.0' }), { DB: db3 });
  eq(db3.rows().map((x) => x.version), ['other'], 'no ASSETS binding: other');
}

{
  // not counted, still 204
  const db = new D1();
  const e = env(db);
  let r = await call(post({ kind: 'install', version: '2.0.0' }, { host: 'abc123.comfosense-touch.pages.dev' }), e);
  eq(r.status, 204, 'preview host: 204');
  r = await call(post({ kind: 'install', version: '2.0.0' },
    { host: 'comfosense-touch.pages.dev', headers: { Origin: 'https://comfosense-touch.pages.dev' } }), e);
  eq(r.status, 204, 'pages.dev host with its own Origin: 204');
  eq(db.rows(), [], 'preview host: nothing stored');

  r = await call(post({ kind: 'install', version: '2.0.0' }), { ASSETS: assets(SITE_VERSION) });
  eq(r.status, 204, 'no DB binding: 204');

  // 403 on the real host
  r = await call(post({ kind: 'install', version: '2.0.0' }, { headers: { Origin: 'https://evil.example' } }), e);
  eq(r.status, 403, 'wrong Origin: 403');
  r = await call(post({ kind: 'install', version: '2.0.0' }, { headers: { Origin: null } }), e);
  eq(r.status, 403, 'no Origin: 403');
  r = await call(post({ kind: 'install', version: '2.0.0' }, { headers: { 'X-Requested-With': null } }), e);
  eq(r.status, 403, 'missing X-Requested-With: 403');
  r = await call(post({ kind: 'install', version: '2.0.0' }, { headers: { 'X-Requested-With': 'XMLHttpRequest' } }), e);
  eq(r.status, 403, 'wrong X-Requested-With: 403');
  eq(db.rows(), [], '403: nothing stored');

  // 400
  const bad = [
    ['bad kind', { kind: 'download', version: '2.0.0' }],
    ['no kind', { version: '2.0.0' }],
    ['bad version', { kind: 'install', version: '2.0' }],
    ['version with text', { kind: 'install', version: '2.0.0-beta' }],
    ['version too long', { kind: 'install', version: '1000.0.0' }],
    ['version a number', { kind: 'install', version: 2 }],
    ['not JSON', 'kind=install'],
    ['JSON list', '["install","2.0.0"]'],
    ['JSON null', 'null'],
    ['too long', { kind: 'install', version: '2.0.0', pad: 'x'.repeat(200) }]
  ];
  for (const [what, body] of bad) {
    r = await call(post(body), e);
    eq(r.status, 400, what + ': 400');
  }
  r = await call(post({ kind: 'install', version: '2.0.0' }, { headers: { 'Content-Type': 'text/plain' } }), e);
  eq(r.status, 400, 'wrong Content-Type: 400');
  r = await call(post({ kind: 'install', version: '2.0.0' }, { headers: { 'Content-Type': 'application/json; charset=utf-8' } }), e);
  eq(r.status, 204, 'Content-Type with charset: 204');
  const exactly = JSON.stringify({ kind: 'install', version: '2.0.0', p: '' });
  const pad = 'x'.repeat(200 - exactly.length);
  r = await call(post({ kind: 'update', version: '2.0.0', p: pad }), e);
  eq(r.status, 204, 'body of exactly 200 bytes: 204');
  eq(db.rows().map((x) => [x.kind, x.n]), [['install', 1], ['update', 1]], '400: nothing stored');

  r = await call(get('/api/installed'), e);
  eq(r.status, 405, 'GET /api/installed: 405');
  eq(r.headers.get('Allow'), 'POST', '405 says Allow: POST');
  r = await call(post({ kind: 'install', version: '2.0.0' }, { method: 'PUT' }), e);
  eq(r.status, 405, 'PUT /api/installed: 405');
}

{
  // daily cap: 498 today, then three requests: two counted, one not
  const db = new D1();
  const e = env(db);
  await call(post({ kind: 'install', version: '2.0.0' }), e); // creates the tables
  db.sqlite.prepare("UPDATE counts SET n = 400").run();
  db.sqlite.prepare("INSERT INTO counts VALUES ('update', 'other', ?, 98)").run(today());
  db.sqlite.prepare("INSERT INTO counts VALUES ('update', '2.0.0', '2026-12-20', 1000)").run();
  let r = await call(post({ kind: 'install', version: '2.0.0' }), e);
  eq(r.status, 204, 'below the cap: 204');
  const sumToday = () => db.rows().filter((x) => x.day === today()).reduce((a, x) => a + x.n, 0);
  eq(sumToday(), 499, 'below the cap: counted (499)');
  r = await call(post({ kind: 'update', version: '2.0.0' }), e);
  eq(sumToday(), 500, 'one below the cap: counted (500, a new row)');
  r = await call(post({ kind: 'update', version: '2.0.0' }), e);
  eq(r.status, 204, 'at the cap: still 204');
  eq(sumToday(), 500, 'at the cap: not counted');
  eq(fn.DAILY_CAP, 500, 'DAILY_CAP is 500');

  // next day: counted again, days add up
  clock += 24 * HOUR;
  await call(post({ kind: 'install', version: '2.0.0' }), e);
  eq(sumToday(), 1, 'next day: counted again');
  clock -= 24 * HOUR;
}

{
  // storage error: 204
  const db = new D1();
  db.broken = true;
  const r = await call(post({ kind: 'install', version: '2.0.0' }), env(db));
  eq(r.status, 204, 'storage exception: 204');
}

/* ---------- GET /api/installs ---------- */
{
  const db = new D1();
  const e = env(db);
  github = 'ok';
  githubCalls = 0;
  const day1 = clock;
  await call(post({ kind: 'install', version: '2.0.0' }), e);
  await call(post({ kind: 'update', version: '2.0.0' }), e);
  clock += 24 * HOUR;
  await call(post({ kind: 'install', version: '2.0.0' }), e);
  await call(post({ kind: 'install', version: '1.0.0' }), e);
  eq(db.rows().length, 4, 'two days: four rows');

  let r = await call(get('/api/installs'), e);
  eq(r.status, 200, 'badge: 200');
  eq(r.headers.get('Content-Type'), 'application/json; charset=utf-8', 'badge: Content-Type');
  eq(r.headers.get('Cache-Control'), 'public, max-age=300', 'badge: Cache-Control');
  eq(r.headers.get('X-Content-Type-Options'), 'nosniff', 'badge: nosniff');
  ok(![...r.headers.keys()].some((k) => k.startsWith('access-control')), 'badge: no CORS header');
  const b = JSON.parse(r.text);
  eq(Object.keys(b), ['schemaVersion', 'label', 'message', 'color', 'cacheSeconds'], 'badge: exactly the five keys');
  eq(b, { schemaVersion: 1, label: 'installs', message: '21', color: '00c6ff', cacheSeconds: 3600 },
    'badge: 4 counts + 17 GitHub downloads (versioned files only)');
  eq(githubCalls, 1, 'first GET with no cache: GitHub asked once');
  eq(r.waits.length, 0, 'first GET with no cache: waited for the fetch (nothing left for waitUntil)');
  eq(githubLast.url, fn.GITHUB_RELEASES, 'GitHub releases address');
  eq(githubLast.url, 'https://api.github.com/repos/vincentmakes/ComfoSense-Touch/releases?per_page=100', 'GitHub address exact');
  const h = new Headers(githubLast.init.headers);
  eq(h.get('User-Agent'), 'comfosense-touch-site', 'GitHub User-Agent');
  eq(h.get('Accept'), 'application/vnd.github+json', 'GitHub Accept');
  ok(!h.has('Authorization'), 'GitHub: no token');
  ok(githubLast.init.signal instanceof AbortSignal, 'GitHub fetch has a timeout signal');
  eq(db.cache(), { v: '17', t: Math.floor(clock / 1000) }, 'GitHub number cached with the time');

  // within the hour: no fetch
  clock += 59 * 60 * 1000;
  r = await call(get('/api/installs'), e);
  eq(JSON.parse(r.text).message, '21', 'within the hour: same number');
  eq(githubCalls, 1, 'within the hour: GitHub not asked');

  // after the hour: answer with the cached number, refresh after the answer
  RELEASES[0].assets[0].download_count = 20;
  clock += 2 * 60 * 1000;
  r = await call(get('/api/installs'), e);
  eq(JSON.parse(r.text).message, '21', 'after the hour: answer with the cached number');
  eq(githubCalls, 2, 'after the hour: GitHub asked');
  eq(r.waits.length, 1, 'after the hour: refresh through waitUntil');
  eq(db.cache().v, '27', 'refresh stored the new number');
  r = await call(get('/api/installs'), e);
  eq(JSON.parse(r.text).message, '31', 'next GET shows the new number');
  eq(githubCalls, 2, 'next GET: GitHub not asked');

  // failed refreshes keep the old number and still wait an hour
  for (const mode of ['ratelimit', 'timeout', 'badjson', 'notlist']) {
    github = mode;
    clock += HOUR;
    const before = githubCalls;
    r = await call(get('/api/installs'), e);
    eq(JSON.parse(r.text).message, '31', mode + ': old number kept');
    eq(githubCalls, before + 1, mode + ': GitHub asked once');
    eq(db.cache(), { v: '27', t: Math.floor(clock / 1000) }, mode + ': old number, time of the attempt');
    clock += 30 * 60 * 1000;
    r = await call(get('/api/installs'), e);
    eq(githubCalls, before + 1, mode + ': not asked again within the hour');
  }
  github = 'ok';

  // HEAD like GET without a body
  r = await call(get('/api/installs', 'HEAD'), e);
  eq(r.status, 200, 'HEAD badge: 200');
  eq(r.text, '', 'HEAD badge: no body');
  eq(r.headers.get('Content-Type'), 'application/json; charset=utf-8', 'HEAD badge: Content-Type');

  r = await call(new Request('https://comfosense-touch.verdet.me/api/installs', { method: 'POST', body: '{}' }), e);
  eq(r.status, 405, 'POST /api/installs: 405');
  eq(r.headers.get('Allow'), 'GET, HEAD', 'POST /api/installs: Allow GET, HEAD');

  /* ---------- GET /api/stats ---------- */
  r = await call(get('/api/stats'), e);
  eq(r.status, 200, 'stats: 200');
  eq(r.headers.get('Cache-Control'), 'no-store', 'stats: no-store');
  eq(r.headers.get('Content-Type'), 'application/json; charset=utf-8', 'stats: Content-Type');
  const s = JSON.parse(r.text);
  const d1 = new Date(day1).toISOString().slice(0, 10);
  const d2 = new Date(day1 + 24 * HOUR).toISOString().slice(0, 10);
  eq(s, {
    total: 31,
    installs: 3,
    updates: 1,
    github: 27,
    by_version: { '2.0.0': { install: 2, update: 1 }, other: { install: 1, update: 0 } },
    by_day: [{ day: d2, install: 2, update: 0 }, { day: d1, install: 1, update: 1 }]
  }, 'stats: shape and numbers');
  r = await call(get('/api/stats', 'HEAD'), e);
  eq([r.status, r.text], [200, ''], 'HEAD stats: 200, no body');

  // by_day: only the last 30 days that have a row, newest first
  for (let i = 0; i < 40; i++) {
    const day = new Date(Date.UTC(2025, 0, 1) + i * 24 * HOUR).toISOString().slice(0, 10);
    db.sqlite.prepare("INSERT INTO counts VALUES ('install', 'other', ?, 1)").run(day);
  }
  r = await call(get('/api/stats'), e);
  const s2 = JSON.parse(r.text);
  eq(s2.by_day.length, 30, 'stats: 30 days');
  eq(s2.by_day[0].day, d2, 'stats: newest first');
  ok(s2.by_day.every((x, i) => i === 0 || x.day < s2.by_day[i - 1].day), 'stats: days in order');
  eq(s2.installs, 43, 'stats: totals over every day');
}

{
  // the first GET with no cache and GitHub failing: 0, then an hour of quiet
  const db = new D1();
  github = 'ratelimit';
  githubCalls = 0;
  let r = await call(get('/api/installs'), env(db));
  eq(JSON.parse(r.text).message, '0', 'no counts, GitHub limited: 0');
  eq(githubCalls, 1, 'GitHub asked once');
  eq(db.cache().v, '0', 'cached 0');
  r = await call(get('/api/stats'), env(db));
  eq(JSON.parse(r.text), { total: 0, installs: 0, updates: 0, github: 0, by_version: {}, by_day: [] }, 'empty stats');
  eq(githubCalls, 1, 'stats within the hour: GitHub not asked');
  github = 'ok';
}

{
  // not set up, unavailable
  let r = await call(get('/api/installs'), { ASSETS: assets(SITE_VERSION) });
  eq(r.status, 200, 'not set up: 200');
  eq(JSON.parse(r.text), { schemaVersion: 1, label: 'installs', message: 'not set up', color: 'lightgrey', cacheSeconds: 3600 },
    'badge without DB: not set up');
  r = await call(get('/api/stats'), {});
  eq([r.status, JSON.parse(r.text)], [503, { error: 'not set up' }], 'stats without DB: 503');
  const db = new D1();
  db.broken = true;
  r = await call(get('/api/installs'), env(db));
  eq(r.status, 200, 'unavailable: 200');
  eq(JSON.parse(r.text), { schemaVersion: 1, label: 'installs', message: 'unavailable', color: 'lightgrey', cacheSeconds: 3600 },
    'badge on a storage error: unavailable');
  r = await call(get('/api/stats'), env(db));
  eq(r.status, 503, 'stats on a storage error: 503');
}

{
  // 404, and onRequest never throws
  let r = await call(get('/api/nothing'), {});
  eq(r.status, 404, 'unknown path: 404');
  eq(JSON.parse(r.text), { error: 'not found' }, 'unknown path: JSON body');
  r = await call(get('/api'), {});
  eq(r.status, 404, '/api: 404');
  r = await call(get('/api/installs/'), {});
  eq(r.status, 404, 'trailing slash: 404');
  for (const ctx of [{}, { request: null }, { request: { url: 'not a url', method: 'GET' } }, { request: get('/api/installs') }]) {
    let answer;
    try {
      answer = await fn.onRequest(ctx);
      ok(answer instanceof Response, 'broken context: a Response');
    } catch (e) {
      ok(false, 'onRequest threw on a broken context: ' + e);
    }
  }
  const throwing = { prepare() { throw new Error('x'); }, batch() { throw new Error('y'); } };
  r = await call(post({ kind: 'install', version: '2.0.0' }), { DB: throwing, ASSETS: { fetch() { throw new Error('z'); } } });
  eq(r.status, 204, 'everything throwing: POST 204');
  r = await call(get('/api/installs'), { DB: throwing });
  eq(JSON.parse(r.text).message, 'unavailable', 'everything throwing: badge unavailable');
}

{
  // helpers
  eq(fn.sumReleaseDownloads(RELEASES), 27, 'sumReleaseDownloads: versioned files only');
  let threw = false;
  try { fn.sumReleaseDownloads([{ assets: [{ name: 'comfosense-touch-1.0.0-update.bin' }] }]); } catch (e) { threw = true; }
  ok(threw, 'sumReleaseDownloads: a missing count is an error');
  eq(fn.parseEvent('{"kind":"update","version":"10.20.30"}'), { kind: 'update', version: '10.20.30' }, 'parseEvent');
  eq(fn.utcDay(Date.UTC(2026, 0, 2, 23, 59)), '2026-01-02', 'utcDay');
  eq(fn.SITE_HOST, 'comfosense-touch.verdet.me', 'SITE_HOST');
}

if (failures) {
  console.error(`test_functions: ${failures} of ${checks} checks failed`);
  process.exit(1);
}
console.log(`test_functions: ok, ${checks} checks passed`);
