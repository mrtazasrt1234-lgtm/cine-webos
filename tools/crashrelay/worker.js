// The crash relay: takes the app's sealed crash reports (POST /r) and Share logs (POST /l) and keeps them 30 days in
// Workers KV, on Cloudflare's free plan (no card). It cannot read them: the app seals each one to the developer's
// public key. What it does is keep the free quota safe from a bad release or from junk:
// - only well-formed reports: the app's headers, a sealed body ("SBL3", then an uncompressed P-256 point, at least
//   132 bytes, base64 throughout), at most 64 KB;
// - a few a minute from one address (an IPv6 address counted by its /64; the address itself is never stored); no
//   rate-limit binding: nothing is taken (503);
// - crashes: at most PER_SIG_FULL full reports a day for one signature on one platform and version, the rest only
//   counted (in the signature key's metadata, up to SIG_COUNT_CAP); PLATFORM_DAILY_MAX a day for one platform and
//   DAILY_MAX in all (then 503: the app tries again at its next start, never counting it as a try);
// - Share logs: the viewer's logs with the reason they picked and the 4-character code their device shows,
//   PLATFORM_LOGS_MAX a day for one platform and LOGS_DAILY_MAX in all; the same code from the same device and version
//   kept once (another device or version with that code: kept beside it). Past a limit the app shares its old way.
// - automatic reports come in four kinds (X-SB-Kind: crash, the default; hang; kill; start), kept with the kind in
//   their metadata and their signature starting with it for all but crash (hang:..., kill:..., start:...): one
//   group per kind and signature; every kind counts under the same daily caps.
// - STOP_VERSIONS ("1.1.3" every platform, "webos:1.1.3" one) are told to stop (410: they send nothing more).
// - playback summaries (POST /m, text/plain, at most 4 KB): anonymous lines "<topic> <text>" (tv, sink, audio, picture, usb, storage,
//   conv, film, playing, perf, net) about how USB caching, DTS/DV conversion and passthrough work per platform and TV model. They go to Workers
//   Analytics Engine, never to KV, so they cannot touch the KV write budget of /r and /l. Guards: its own rate-limit key
//   (m:<address>), a global ceiling (RLM), at most 11 lines, a link, address, mail or secret anywhere refuses the whole body,
//   no address or device id stored. Anything refused, full, stopped or switched off (METRICS_OFF=1) answers 204: the app drops
//   the summary; 429 and 503 mean later (the app keeps it up to 3 days); 202 kept.
// Every KV call can fail (the free quota spent): the answer is then 503, never a bare 500.
const MAX_BODY = 64 * 1024, MAX_LOGS = 64 * 1024, TTL = 30 * 24 * 3600, SIG_COUNT_CAP = 30;
const PLATFORMS = ['webos', 'tizen', 'androidtv', 'android', 'ios', 'windows', 'macos'];
const RE = {
  platform: /^(webos|tizen|androidtv|android|phone|ios|windows|macos)$/, version: /^\d+\.\d+(\.\d+){0,2}(-[a-z0-9.]{1,12})?$/, build: /^[0-9a-f.]{1,12}$/,
  sig: /^[A-Za-z0-9._+:-]{1,72}$/, kind: /^(crash|hang|kill|start)$/, code: /^[0-9A-Z]{4}$/, device: /^[A-Za-z0-9 ._+-]{0,63}$/, os: /^[A-Za-z0-9 ._+-]{0,40}$/,
  arch: /^[a-z0-9_]{0,16}$/, form: /^(tv|phone|tablet|desktop)?$/, reason: /^(crash|play|slow|subs|picture|menus|live|cast|other)$/, screen: /^[a-z]{1,16}$/,
};
const say = (status, text) => new Response(text + '\n', { status, headers: { 'content-type': 'text/plain' } });
const num = (v, d) => { const n = parseInt(v || '', 10); return Number.isFinite(n) && n >= 0 ? n : d; };
const plat = p => p === 'phone' ? 'android' : p; // (older phones said "phone")

async function readCapped(req, max) { // the body, refused past max whatever Content-Length says
  if (!req.body) return null;
  const reader = req.body.getReader(); const parts = []; let n = 0;
  for (;;) { const { done, value } = await reader.read(); if (done) break; n += value.length; if (n > max) { reader.cancel(); return null; } parts.push(value); }
  const out = new Uint8Array(n); let o = 0; for (const p of parts) { out.set(p, o); o += p.length; } return out;
}
// a sealed body: base64 only, "SBL3" then 0x04 (the ephemeral key's first byte), at least 132 bytes once decoded
function sealed(body) {
  if (body.length < 176) return false; const t = new TextDecoder().decode(body).replace(/\s+$/, '');
  if (!/^[A-Za-z0-9+/]+={0,2}$/.test(t) || t.length % 4) return false;
  let head; try { head = atob(t.slice(0, 8)); } catch (e) { return false; }
  return head.slice(0, 4) === 'SBL3' && head.charCodeAt(4) === 4 && t.length / 4 * 3 - (t.endsWith('==') ? 2 : t.endsWith('=') ? 1 : 0) >= 132;
}
async function sha16(bytes) { const d = new Uint8Array(await crypto.subtle.digest('SHA-256', bytes)); return [...d.slice(0, 8)].map(b => b.toString(16).padStart(2, '0')).join(''); }
async function sha4(s) { return (await sha16(new TextEncoder().encode(s))).slice(0, 4); }
function stopped(env, p, v) { return (env.STOP_VERSIONS || '').split(',').map(x => x.trim()).filter(Boolean).some(x => x === v || x === `${p}:${v}`); }
function ipKey(req) { const ip = req.headers.get('cf-connecting-ip') || 'unknown'; return ip.includes(':') ? ip.split(':').slice(0, 4).join(':') + '::/64' : ip; }
async function limited(env, req, pre) { if (!env.RL) return 'no limiter'; const { success } = await env.RL.limit({ key: pre + ipKey(req) }); return success ? '' : 'slow down'; }
// a counter: its value in the key's metadata (crashlist reads them from one listing)
async function count(kv, key) { const r = await kv.getWithMetadata(key); const n = num(r && r.metadata && r.metadata.n, 0); return n; }
async function setCount(kv, key, n, extra) { await kv.put(key, '', { expirationTtl: TTL, metadata: { n, ...(extra || {}) } }); }
async function dayTotal(kv, pre, day) { let t = 0; for (const p of PLATFORMS) t += await count(kv, `${pre}/${day}/${p}`); return t; }

export default {
  async fetch(req, env) {
    const url = new URL(req.url);
    if (req.method !== 'POST' || (url.pathname !== '/r' && url.pathname !== '/l' && url.pathname !== '/m')) return say(404, 'not found');
    const h = k => (req.headers.get(k) || '').trim();
    if (url.pathname === '/m') { try { return await metrics(req, env, h); } catch (e) { return drop('error'); } } // (a summary is never worth a 500: dropped)
    if (h('x-sb-app') !== 'stremio-origin') return say(400, 'not a report');
    try { return url.pathname === '/l' ? await logs(req, env, h) : await crash(req, env, h); }
    catch (e) { return say(503, 'try again later'); } // (KV refused: the quota spent, or down)
  },
};

async function crash(req, env, h) {
  const m = { p: plat(h('x-sb-platform')), v: h('x-sb-version'), b: h('x-sb-build'), s: h('x-sb-sig'), c: h('x-sb-code'), d: h('x-sb-device'), os: h('x-sb-os'), a: h('x-sb-arch'), f: h('x-sb-form'), k: h('x-sb-kind') || 'crash' };
  if (!RE.kind.test(m.k) || (m.k !== 'crash' && !m.s.startsWith(m.k + ':'))) return say(400, 'bad headers'); // (a hang, kill or start report names its kind in its signature: one group each)
  if (!RE.platform.test(m.p) || !RE.version.test(m.v) || !RE.build.test(m.b) || !RE.sig.test(m.s) || !RE.code.test(m.c) || !RE.device.test(m.d) || !RE.os.test(m.os) || !RE.arch.test(m.a) || !RE.form.test(m.f)) return say(400, 'bad headers');
  if (stopped(env, m.p, m.v)) return say(410, 'this version sends no more reports');
  const lim = await limited(env, req, 'r:'); if (lim) return say(lim === 'slow down' ? 429 : 503, lim);
  const body = await readCapped(req, MAX_BODY);
  if (!body) return say(413, 'too large or empty');
  if (!sealed(body)) return say(400, 'not sealed');
  const kv = env.REPORTS, day = new Date().toISOString().slice(0, 10), sigKey = `s/${day}/${m.p}/${m.v}/${m.s}`;
  const seen = await count(kv, sigKey);
  if (seen >= num(env.PER_SIG_FULL, 3)) { if (seen < SIG_COUNT_CAP) await setCount(kv, sigKey, seen + 1, { p: m.p, v: m.v, s: m.s, k: m.k }); return say(202, 'counted'); } // (only counted: one write, none past the cap)
  const pk = `c/${day}/${m.p}`, pn = await count(kv, pk);
  if (pn >= num(env.PLATFORM_DAILY_MAX, 60) || (await dayTotal(kv, 'c', day)) >= num(env.DAILY_MAX, 250)) return say(503, 'full for today');
  await setCount(kv, pk, pn + 1); await setCount(kv, sigKey, seen + 1, { p: m.p, v: m.v, s: m.s, k: m.k });
  const key = `r/${day}/${m.p}/${m.v}/${await sha16(body)}`; // (the same report sent twice: one key)
  await kv.put(key, body, { expirationTtl: TTL, metadata: { ...m, t: Math.floor(Date.now() / 1000) } });
  return say(201, 'kept');
}

// Share logs: one sealed bundle the viewer chose to send, kept under its code
async function logs(req, env, h) {
  const m = { p: plat(h('x-sb-platform')), v: h('x-sb-version'), b: h('x-sb-build'), c: h('x-sb-code'), d: h('x-sb-device'), r: h('x-sb-reason'), sc: h('x-sb-screen'), os: h('x-sb-os'), a: h('x-sb-arch'), f: h('x-sb-form') };
  if (!RE.platform.test(m.p) || !RE.version.test(m.v) || !RE.build.test(m.b) || !RE.code.test(m.c) || !RE.device.test(m.d) || !RE.reason.test(m.r) || !RE.screen.test(m.sc) || !RE.os.test(m.os) || !RE.arch.test(m.a) || !RE.form.test(m.f)) return say(400, 'bad headers');
  if (stopped(env, m.p, m.v)) return say(410, 'this version sends no more reports');
  const lim = await limited(env, req, 'l:'); if (lim) return say(lim === 'slow down' ? 429 : 503, lim);
  const body = await readCapped(req, MAX_LOGS);
  if (!body) return say(413, 'too large or empty');
  if (!sealed(body)) return say(400, 'not sealed');
  const kv = env.REPORTS, day = new Date().toISOString().slice(0, 10); let key = `l/${day}/${m.p}/${m.v}/${m.c}`;
  const had = await kv.getWithMetadata(key, { type: 'stream' }); if (had && had.value) had.value.cancel();
  if (had && had.value) { const o = had.metadata || {}; if (o.d === m.d && o.b === m.b) return say(200, 'already kept'); key += '-' + await sha4(m.d + '|' + m.b); // (the same code from another device or build: beside it)
    const again = await kv.getWithMetadata(key, { type: 'stream' }); if (again && again.value) { again.value.cancel(); return say(200, 'already kept'); } }
  const pk = `cl/${day}/${m.p}`, pn = await count(kv, pk);
  if (pn >= num(env.PLATFORM_LOGS_MAX, 30) || (await dayTotal(kv, 'cl', day)) >= num(env.LOGS_DAILY_MAX, 100)) return say(503, 'full for today');
  await setCount(kv, pk, pn + 1);
  await kv.put(key, body, { expirationTtl: TTL, metadata: { ...m, n: body.length, t: Math.floor(Date.now() / 1000) } });
  return say(201, 'kept');
}

// ---- playback summaries (POST /m) ----
const M_ORDER = ['tv', 'sink', 'audio', 'picture', 'usb', 'storage', 'conv', 'film', 'playing', 'perf', 'net'], M_BODY = 4096, M_LINE = 300, M_LINES = M_ORDER.length;
const M_MODEL = /^[A-Za-z0-9 ._+-]{1,64}$/, M_OS = /^[A-Za-z0-9 ._+-]{1,32}$/;
// what must never be in a summary, so one is refused whole: a link, an address, a mail, a MAC, a secret word
const M_BAD = /https?:|\/\/|www\.|@|\b\d{1,3}(\.\d{1,3}){3}\b|\b[0-9a-f]{2}([:-][0-9a-f]{2}){5}\b|[0-9a-f]{0,4}(:[0-9a-f]{0,4}){3,7}|authkey|token|password|secret|apikey/i;
const drop = why => new Response(null, { status: 204, headers: { 'x-sb-why': why } });
async function metrics(req, env, h) {
  if (env.METRICS_OFF === '1') return drop('off');
  if (h('x-sb-app') !== 'stremio-origin') return drop('not a summary');
  const m = { p: plat(h('x-sb-platform')), v: h('x-sb-version'), b: h('x-sb-build'), f: h('x-sb-form'), a: h('x-sb-arch'), model: h('x-sb-model'), os: h('x-sb-os') };
  if (!RE.platform.test(m.p) || !RE.version.test(m.v) || !RE.build.test(m.b) || !RE.form.test(m.f) || !RE.arch.test(m.a) || !M_MODEL.test(m.model) || !M_OS.test(m.os)) return drop('bad headers');
  if ((req.headers.get('content-type') || '').split(';')[0].trim() !== 'text/plain') return drop('not text');
  if (stopped(env, m.p, m.v)) return drop('stopped');
  if (!env.RL || !env.MET) return say(503, 'not set up'); // (nothing is taken without its limiter and its store)
  const ip = ipKey(req);
  if (!(await env.RL.limit({ key: 'm:' + ip })).success) return say(429, 'slow down');
  if (env.RLM && !(await env.RLM.limit({ key: 'm:all' })).success) return drop('full'); // (a ceiling for all of them: past it the app drops the summary)
  const body = await readCapped(req, M_BODY);
  if (!body || body.length < 3) return drop('too large or empty');
  const text = new TextDecoder().decode(body);
  if (/[\x00-\x08\x0b-\x1f\x7f]/.test(text)) return drop('control characters');
  const lines = text.split('\n').map(x => x.trim()).filter(Boolean);
  if (!lines.length || lines.length > M_LINES) return drop('lines');
  const seen = new Set(), out = [];
  for (const l of lines) {
    const i = l.indexOf(' '), topic = i > 0 ? l.slice(0, i) : '', t = i > 0 ? l.slice(i + 1).trim() : '';
    if (!M_ORDER.includes(topic) || !t || t.length > M_LINE || seen.has(topic) || M_BAD.test(t)) return drop('line refused');
    seen.add(topic); out.push([topic, t]);
  }
  // one data point for the whole summary (a row per summary, a column per topic: simple to read, and one write, not nine)
  const by = Object.fromEntries(out);
  env.MET.writeDataPoint({ indexes: [m.p], blobs: [m.p, m.model, m.os, m.v, m.f, m.a, ...M_ORDER.map(k => by[k] || '')], doubles: [1] });
  return say(202, 'kept');
}
