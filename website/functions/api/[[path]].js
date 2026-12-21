/* ============================================================
   ComfoSense Touch - install counter (Cloudflare Pages Function).

   Cloudflare Pages runs this file for every request under /api/
   (functions/ at the project root, website/; _routes.json limits the
   function to /api/*, so pages and files never run it). Plain ES module,
   no imports, no npm, no wrangler file (one would override the dashboard
   settings).

   Routes:
     POST /api/installed  {"kind": "install" | "update", "version": "x.y.z"}
                          sent by js/install.js when the installer shows
                          "Installation complete!" and when the update file
                          link is clicked. Counted only on the real host,
                          with the site's Origin, the header
                          X-Requested-With: ComfoSense, a JSON body of at
                          most 200 bytes and at most DAILY_CAP counts a day
                          in all. A version other than the site's own
                          (firmware/firmware.json) is counted as "other".
                          Answer 204 whether counted or not; 400 for a bad
                          body, 403 for a wrong Origin or header on the
                          real host, 405 for another method.
     GET  /api/installs   the shields.io "endpoint" badge JSON: all counts
                          plus the downloads of the versioned release files
                          on GitHub.
     GET  /api/stats      the numbers for the owner: totals, per version,
                          per day (the last 30 days that have a count).
   HEAD is answered like GET without a body; anything else under /api/ is
   404. onRequest never throws.

   What is stored (D1, SQLite): counts per kind, version and UTC day
   (table counts), and the last GitHub number with the time of the last
   attempt to get it (table cache). Nothing about the visitor: no IP
   address, no user agent, no cookie, nothing logged. The tables are
   created by the function itself (CREATE TABLE IF NOT EXISTS).

   What the owner sets up once, in the Cloudflare dashboard: a D1
   database, bound to this Pages project as DB, for the production
   environment (preview deployments never count anyway, see SITE_HOST).
   Without the binding the badge says "not set up" and nothing is counted.

   The rules of _headers do not apply to the answers of a function: the
   headers each answer needs are set here.

   No Access-Control header anywhere: only the site's own pages may send
   counts, and shields.io reads the badge from its server, not a browser.

   Test: tools/test_functions.mjs (plain node, a D1 stand-in on
   node:sqlite).
   ============================================================ */

export const SITE_HOST = 'comfosense-touch.verdet.me';
export const SITE_ORIGIN = 'https://' + SITE_HOST;
export const DAILY_CAP = 500;           // counts a day, all kinds and versions
export const MAX_BODY = 200;            // bytes
export const GITHUB_MAX_AGE = 3600;     // seconds between two attempts
export const GITHUB_TIMEOUT_MS = 3000;
export const GITHUB_RELEASES =
  'https://api.github.com/repos/vincentmakes/ComfoSense-Touch/releases?per_page=100';

const KINDS = ['install', 'update'];
const VERSION = /^\d{1,3}\.\d{1,3}\.\d{1,3}$/;
// Only the versioned release files count. The fixed-name files
// (comfosense-touch-factory.bin, -update.bin, firmware.json) are what the
// site's own builds download.
const RELEASE_FILE = /^comfosense-touch-\d+\.\d+\.\d+-(factory|update)\.bin$/;

const SCHEMA = [
  'CREATE TABLE IF NOT EXISTS counts (kind TEXT NOT NULL, version TEXT NOT NULL, ' +
    'day TEXT NOT NULL, n INTEGER NOT NULL, PRIMARY KEY (kind, version, day))',
  'CREATE TABLE IF NOT EXISTS cache (k TEXT PRIMARY KEY, v TEXT NOT NULL, t INTEGER NOT NULL)'
];

// Adds 1, only while the day's sum over all rows is below the cap.
const ADD_ONE =
  'INSERT INTO counts (kind, version, day, n) SELECT ?1, ?2, ?3, 1 ' +
  'WHERE (SELECT COALESCE(SUM(n), 0) FROM counts WHERE day = ?3) < ?4 ' +
  'ON CONFLICT (kind, version, day) DO UPDATE SET n = n + 1';

/* ---------- small helpers ---------- */

export function utcDay(nowMs) {
  return new Date(nowMs).toISOString().slice(0, 10);
}

function schema(db) {
  return SCHEMA.map(function (sql) { return db.prepare(sql); });
}

function json(status, value, cache) {
  return new Response(JSON.stringify(value), {
    status: status,
    headers: {
      'Content-Type': 'application/json; charset=utf-8',
      'Cache-Control': cache,
      'X-Content-Type-Options': 'nosniff'
    }
  });
}

function empty(status, extra) {
  const headers = { 'Cache-Control': 'no-store', 'X-Content-Type-Options': 'nosniff' };
  Object.assign(headers, extra || {});
  return new Response(null, { status: status, headers: headers });
}

// The body as text, or null when it is longer than max bytes.
async function readBody(request, max) {
  const length = request.headers.get('Content-Length');
  if (length !== null && Number(length) > max) return null;
  if (!request.body) return '';
  const reader = request.body.getReader();
  const parts = [];
  let size = 0;
  for (;;) {
    const step = await reader.read();
    if (step.done) break;
    size += step.value.byteLength;
    if (size > max) {
      try { await reader.cancel(); } catch (e) { /* nothing */ }
      return null;
    }
    parts.push(step.value);
  }
  const all = new Uint8Array(size);
  let at = 0;
  parts.forEach(function (p) { all.set(p, at); at += p.byteLength; });
  return new TextDecoder('utf-8', { fatal: true }).decode(all);
}

// {kind, version} from the body text, or null when it is malformed.
export function parseEvent(text) {
  let value;
  try { value = JSON.parse(text); } catch (e) { return null; }
  if (!value || typeof value !== 'object' || Array.isArray(value)) return null;
  if (KINDS.indexOf(value.kind) < 0) return null;
  if (typeof value.version !== 'string' || !VERSION.test(value.version)) return null;
  return { kind: value.kind, version: value.version };
}

// The site's own firmware version (firmware/firmware.json), or null.
export async function siteVersion(env, requestUrl) {
  try {
    if (!env.ASSETS || typeof env.ASSETS.fetch !== 'function') return null;
    const answer = await env.ASSETS.fetch(new URL('/firmware/firmware.json', requestUrl));
    if (!answer || answer.status !== 200) return null;
    const data = await answer.json();
    return data && typeof data.version === 'string' && VERSION.test(data.version)
      ? data.version : null;
  } catch (e) {
    return null;
  }
}

// Adds one count (kind, version, day of nowMs) unless the day is at the cap.
export async function addCount(db, kind, version, nowMs) {
  await db.batch(schema(db).concat([
    db.prepare(ADD_ONE).bind(kind, version, utcDay(nowMs), DAILY_CAP)
  ]));
}

/* ---------- GitHub number ---------- */

// Downloads of the versioned release files, from the releases list; throws
// on anything unexpected.
export function sumReleaseDownloads(releases) {
  if (!Array.isArray(releases)) throw new Error('not a list');
  let total = 0;
  releases.forEach(function (release) {
    if (!release || !Array.isArray(release.assets)) throw new Error('no assets');
    release.assets.forEach(function (asset) {
      if (!asset || typeof asset.name !== 'string') throw new Error('no name');
      if (!RELEASE_FILE.test(asset.name)) return;
      const n = asset.download_count;
      if (!Number.isInteger(n) || n < 0) throw new Error('no count');
      total += n;
    });
  });
  return total;
}

// Asks GitHub; the number, or null on any failure.
export async function fetchGithubNumber() {
  try {
    const answer = await fetch(GITHUB_RELEASES, {
      headers: { 'User-Agent': 'comfosense-touch-site', 'Accept': 'application/vnd.github+json' },
      signal: AbortSignal.timeout(GITHUB_TIMEOUT_MS)
    });
    if (!answer || answer.status !== 200) return null;
    return sumReleaseDownloads(await answer.json());
  } catch (e) {
    return null;
  }
}

async function refreshGithub(db) {
  const n = await fetchGithubNumber();
  if (n === null) return null; // t was set by the claim: next try in an hour
  await db.prepare("UPDATE cache SET v = ?1 WHERE k = 'github'").bind(String(n)).run();
  return n;
}

/* The cached GitHub number. The time of the last attempt is claimed in the
   database before GitHub is asked (one statement, so two requests never
   both ask): at most one attempt an hour, whatever its result. With no
   number cached yet the answer waits for the attempt; otherwise the
   refresh runs after the answer (waitUntil). */
export async function githubNumber(db, row, context, nowMs) {
  const now = Math.floor(nowMs / 1000);
  if (!row) {
    const claim = await db.prepare(
      "INSERT INTO cache (k, v, t) VALUES ('github', '0', ?1) ON CONFLICT (k) DO NOTHING RETURNING k"
    ).bind(now).first();
    if (!claim) {
      const again = await db.prepare("SELECT v FROM cache WHERE k = 'github'").first();
      return again ? toCount(again.v) : 0;
    }
    try {
      const n = await refreshGithub(db);
      return n === null ? 0 : n;
    } catch (e) {
      return 0;
    }
  }
  const cached = toCount(row.v);
  if (now - Number(row.t) >= GITHUB_MAX_AGE) {
    const claim = await db.prepare(
      "UPDATE cache SET t = ?1 WHERE k = 'github' AND t <= ?2 RETURNING k"
    ).bind(now, now - GITHUB_MAX_AGE).first();
    if (claim) {
      const work = refreshGithub(db).catch(function () { /* keep the old number */ });
      if (typeof context.waitUntil === 'function') context.waitUntil(work);
    }
  }
  return cached;
}

function toCount(v) {
  const n = Number(v);
  return Number.isInteger(n) && n >= 0 ? n : 0;
}

/* ---------- routes ---------- */

export async function handleInstalled(context, nowMs) {
  const request = context.request;
  const env = context.env || {};
  const type = request.headers.get('Content-Type') || '';
  if (!type.toLowerCase().startsWith('application/json')) return empty(400);
  let text;
  try { text = await readBody(request, MAX_BODY); } catch (e) { return empty(400); }
  if (text === null) return empty(400);
  const event = parseEvent(text);
  if (!event) return empty(400);

  if (new URL(request.url).hostname !== SITE_HOST) return empty(204); // previews never count
  if (request.headers.get('Origin') !== SITE_ORIGIN ||
      request.headers.get('X-Requested-With') !== 'ComfoSense') return empty(403);
  if (!env.DB) return empty(204);

  try {
    const own = await siteVersion(env, request.url);
    const version = own !== null && own === event.version ? own : 'other';
    await addCount(env.DB, event.kind, version, nowMs);
  } catch (e) {
    // never an error on the page because of the counter
  }
  return empty(204);
}

function badge(message, color) {
  return { schemaVersion: 1, label: 'installs', message: message, color: color, cacheSeconds: 3600 };
}

export async function handleInstalls(context, nowMs) {
  const db = (context.env || {}).DB;
  const cache = 'public, max-age=300';
  if (!db) return json(200, badge('not set up', 'lightgrey'), cache);
  try {
    const results = await db.batch(schema(db).concat([
      db.prepare('SELECT COALESCE(SUM(n), 0) AS n FROM counts'),
      db.prepare("SELECT v, t FROM cache WHERE k = 'github'")
    ]));
    const counted = toCount(results[2].results[0].n);
    const github = await githubNumber(db, results[3].results[0] || null, context, nowMs);
    return json(200, badge(String(counted + github), '00c6ff'), cache);
  } catch (e) {
    return json(200, badge('unavailable', 'lightgrey'), cache);
  }
}

export async function handleStats(context, nowMs) {
  const db = (context.env || {}).DB;
  const cache = 'no-store';
  if (!db) return json(503, { error: 'not set up' }, cache);
  try {
    const results = await db.batch(schema(db).concat([
      db.prepare('SELECT version, kind, SUM(n) AS n FROM counts GROUP BY version, kind ORDER BY version, kind'),
      db.prepare('SELECT day, kind, SUM(n) AS n FROM counts WHERE day IN ' +
        '(SELECT DISTINCT day FROM counts ORDER BY day DESC LIMIT 30) ' +
        'GROUP BY day, kind ORDER BY day DESC, kind'),
      db.prepare("SELECT v, t FROM cache WHERE k = 'github'")
    ]));
    const sums = { install: 0, update: 0 };
    const byVersion = {};
    results[2].results.forEach(function (r) {
      if (KINDS.indexOf(r.kind) < 0) return;
      const n = toCount(r.n);
      sums[r.kind] += n;
      if (!byVersion[r.version]) byVersion[r.version] = { install: 0, update: 0 };
      byVersion[r.version][r.kind] += n;
    });
    const byDay = [];
    results[3].results.forEach(function (r) {
      if (KINDS.indexOf(r.kind) < 0) return;
      let last = byDay[byDay.length - 1];
      if (!last || last.day !== r.day) {
        last = { day: r.day, install: 0, update: 0 };
        byDay.push(last);
      }
      last[r.kind] += toCount(r.n);
    });
    const github = await githubNumber(db, results[4].results[0] || null, context, nowMs);
    return json(200, {
      total: sums.install + sums.update + github,
      installs: sums.install,
      updates: sums.update,
      github: github,
      by_version: byVersion,
      by_day: byDay
    }, cache);
  } catch (e) {
    return json(503, { error: 'unavailable' }, cache);
  }
}

const ROUTES = {
  '/api/installed': { methods: ['POST'], run: handleInstalled },
  '/api/installs': { methods: ['GET', 'HEAD'], run: handleInstalls },
  '/api/stats': { methods: ['GET', 'HEAD'], run: handleStats }
};

export async function onRequest(context) {
  try {
    const request = context.request;
    const route = Object.prototype.hasOwnProperty.call(ROUTES, new URL(request.url).pathname)
      ? ROUTES[new URL(request.url).pathname] : null;
    if (!route) return json(404, { error: 'not found' }, 'no-store');
    const method = request.method.toUpperCase();
    if (route.methods.indexOf(method) < 0) {
      return empty(405, { 'Allow': route.methods.join(', ') });
    }
    const answer = await route.run(context, Date.now());
    if (method === 'HEAD') {
      return new Response(null, { status: answer.status, headers: answer.headers });
    }
    return answer;
  } catch (e) {
    return new Response(null, { status: 500 });
  }
}
