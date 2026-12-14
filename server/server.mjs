#!/usr/bin/env node
// Spottisphone relay server, protocol v1 (docs/protocol.md). Started 28 Nov 2026.
//
// One small program: SQLite for the records, a folder for the audio, plain Node 22 with no packages.
// Phones talk to it with these calls, each signed with the phone's own key (see README.md):
//   POST /v1/messages            upload one message (the phone's own message ID makes retries safe)
//   GET  /v1/messages?after=<id> the check-in: newer messages plus the current settings (and any firmware offer)
//   GET  /v1/messages/<id>       one message's audio
//   GET  /v1/firmware/<t>-<v>.bin a signed firmware build on offer
//   GET  /v1/senders             the households, by name
// People use two pages:
//   /        the status page (adminPassword, user "admin"): phones last seen, and every message with a player
//   /debug   the debug view (admin, or a login in debugUsers): each phone's recent requests, the relay's log,
//            holds and outages, with no audio; for whoever helps look after the network (docs/debugging.md)
//
// Not yet (the plan's later steps): HTTPS with your own certificate authority, end-to-end encryption of
// the audio, nightly archive copies, alert emails. Run it on any machine for testing (tools/fake-phone.mjs,
// test/); behind nginx with HTTPS for real phones (docs/relay-server-setup.md).

import http from 'node:http';
import fs from 'node:fs';
import path from 'node:path';
import crypto from 'node:crypto';
import { fileURLToPath } from 'node:url';
import { DatabaseSync } from 'node:sqlite';

const here = path.dirname(fileURLToPath(import.meta.url));
const cfgPath = process.env.SPOT_CONFIG || path.join(here, 'config.json');
const cfg = JSON.parse(fs.readFileSync(cfgPath, 'utf8'));
const settings = { poll: 30, retention_days: 30, quiet_start: 22, quiet_end: 7, ...(cfg.settings || {}) };
// Deleting old messages (9 Dec): off unless
// the config sets delete_after_days above 0. retention_days only limits how far back a phone is offered messages,
// so a phone that joins or rejoins fetches the last 30 days, not the whole history.
const deleteAfterDays = Number(cfg.delete_after_days) || 0;
const dataDir = path.resolve(here, cfg.dataDir || 'data');
const audioDir = path.join(dataDir, 'audio');
fs.mkdirSync(audioDir, { recursive: true });

const db = new DatabaseSync(path.join(dataDir, 'spottisphone.db'));
db.exec(`
CREATE TABLE IF NOT EXISTS messages (
  id INTEGER PRIMARY KEY AUTOINCREMENT,
  phone TEXT NOT NULL, phone_msg_id INTEGER NOT NULL, sender TEXT NOT NULL,
  recorded_at INTEGER NOT NULL, received_at INTEGER NOT NULL, secs REAL NOT NULL, bytes INTEGER NOT NULL,
  UNIQUE (phone, phone_msg_id, recorded_at));
CREATE TABLE IF NOT EXISTS phones (
  id TEXT PRIMARY KEY, last_seen INTEGER, fw TEXT, uptime INTEGER, rssi INTEGER, queue INTEGER, ip TEXT,
  last_after INTEGER);
CREATE TABLE IF NOT EXISTS outages (
  phone TEXT NOT NULL, start INTEGER NOT NULL, secs INTEGER NOT NULL, cause TEXT, seen INTEGER, tries INTEGER,
  PRIMARY KEY (phone, start));`);
// 1 Dec 2026: the phones' Wi-Fi details (X-Net), for the status page.
if (!db.prepare('PRAGMA table_info(phones)').all().some((c) => c.name === 'net')) db.exec('ALTER TABLE phones ADD COLUMN net TEXT');

const MAX_AUDIO = 6 * 1024 * 1024;  // 2 minutes of 16 kHz 16-bit mono is 3.84 MB
const now = () => Math.floor(Date.now() / 1000);
// Everything logged also goes into a ring buffer for the debug view (the journal keeps the full record).
const LOG_KEEP = 2000;
const logLines = [];  // { t, text }
const log = (...a) => {
  const stamp = new Date().toISOString().replace('T', ' ').slice(0, 19);
  console.log(stamp, ...a);
  logLines.push({ t: now(), text: a.map(String).join(' ') });
  if (logLines.length > LOG_KEEP) logLines.splice(0, logLines.length - LOG_KEEP);
};
const startedAt = now();
const programSha = crypto.createHash('sha256').update(fs.readFileSync(fileURLToPath(import.meta.url))).digest('hex');
const phoneById = (id) => (cfg.phones || []).find((p) => p.id === id);

// ---- Signed firmware updates (5 Dec; docs/remote-updates.md). data/firmware/ holds each build as
// <target>-<version>.bin with its signed description <target>-<version>.json ({target, version, size, sha256,
// sig}), both made on the builder's computer by firmware/spottisphone/tools/fw_release.py, and offers.json, e.g.
// {"P2": 3}: offer version 3 to a phone running target P2 while it reports a lower version (X-Fw-Target,
// X-Fw-Version). The server can't make or change a signature: each phone checks it against the builder's public key.
const fwDir = path.join(dataDir, 'firmware');
function fwOffers() {
  try { return JSON.parse(fs.readFileSync(path.join(fwDir, 'offers.json'), 'utf8')); } catch { return {}; }
}
function fwOffer(req) {
  const target = String(req.headers['x-fw-target'] || ''), have = Number(req.headers['x-fw-version'] || 0);
  const want = Number(fwOffers()[target] || 0);
  if (!/^P[1-9]$/.test(target) || !(want > have)) return undefined;
  try { return JSON.parse(fs.readFileSync(path.join(fwDir, `${target}-${want}.json`), 'utf8')); } catch { return undefined; }
}

// ---- signing: X-Sig = hex HMAC-SHA256(key, METHOD \n path?query \n X-Time \n X-Msg-Id)
function verify(req, url) {
  const id = req.headers['x-phone'], t = req.headers['x-time'], sig = String(req.headers['x-sig'] || '');
  const p = phoneById(id);
  if (!p || !t) return { err: 'unknown phone' };
  if (Math.abs(now() - Number(t)) > 600) return { err: 'clock' };
  const msg = `${req.method}\n${url.pathname}${url.search}\n${t}\n${req.headers['x-msg-id'] || ''}`;
  const want = crypto.createHmac('sha256', Buffer.from(p.key, 'hex')).update(msg).digest('hex');
  if (sig.length !== want.length || !crypto.timingSafeEqual(Buffer.from(sig), Buffer.from(want))) return { err: 'signature' };
  return { phone: p };
}

// The phone's address: behind nginx (on the same machine) it's in X-Real-IP.
function clientIp(req) {
  const a = req.socket.remoteAddress || '';
  return (a === '127.0.0.1' || a === '::1' || a === '::ffff:127.0.0.1') && req.headers['x-real-ip'] ? String(req.headers['x-real-ip']) : a;
}

// X-Net (phones from 1 Dec 2026): "ssid=<url-encoded>;ch=6;ap=<bssid>;drops=0;known=1;out=<start>,<secs>,<cause>,<seen dBm or 0>,<tries>".
// "out" is the phone's last Wi-Fi outage; each one is kept once, keyed by its start time.
function parseNet(s) {
  const o = {};
  for (const kv of String(s || '').split(';')) { const i = kv.indexOf('='); if (i > 0) o[kv.slice(0, i)] = kv.slice(i + 1); }
  try { if (o.ssid) o.ssid = decodeURIComponent(o.ssid); } catch { /* keep it as sent */ }
  return o;
}
const CAUSES = {
  notfound: 'network not found (router off, its 2.4 GHz Wi-Fi off, or out of range)',
  password: 'password rejected (or the router still starting up)',
  security: "the router's security setting doesn't suit the phone",
  noanswer: "the router didn't answer", noaddress: 'joined, but the router gave no address',
  dropped: 'connection dropped', server: 'Wi-Fi fine, server unreachable (the phone rejoined)',
  start: 'starting up', change: 'changing network',
  gap: "no check-ins (the relay's own record)",
};

function seen(p, req) {
  const h = req.headers;
  const net = String(h['x-net'] || '').slice(0, 300);
  // 13 Dec: the relay's own record of every phone, whatever its firmware: a check-in after a long quiet spell, and a
  // restart (its reported uptime went down). Phone 03 was silent for 6 h that morning and only the nginx log showed it.
  const prev = db.prepare('SELECT last_seen, uptime FROM phones WHERE id = ?').get(p.id);
  const t = now(), up = Number(h['x-up'] || 0);
  if (prev && prev.last_seen && t - prev.last_seen > Math.max(180, 6 * (settings.poll || 30))) {
    db.prepare('INSERT OR IGNORE INTO outages (phone, start, secs, cause, seen, tries) VALUES (?, ?, ?, ?, 0, 0)')
      .run(p.id, prev.last_seen, t - prev.last_seen, 'gap');
    log(`${p.id} (${p.name}) checked in after ${dur(t - prev.last_seen)} without one (last at ${new Date(prev.last_seen * 1000).toISOString()})`);
  }
  if (prev && up && prev.uptime && up < prev.uptime) restarts.set(p.id, (restarts.get(p.id) || 0) + 1);
  if (prev && up && prev.uptime && up < prev.uptime) log(`${p.id} (${p.name}) restarted: up ${dur(up)}, so it started at about ${new Date((t - up) * 1000).toISOString()}`);
  db.prepare(`INSERT INTO phones (id, last_seen, fw, uptime, rssi, queue, ip, net) VALUES (?, ?, ?, ?, ?, ?, ?, ?)
    ON CONFLICT(id) DO UPDATE SET last_seen=excluded.last_seen, fw=excluded.fw, uptime=excluded.uptime,
    rssi=excluded.rssi, queue=excluded.queue, ip=excluded.ip, net=excluded.net`)
    .run(p.id, now(), String(h['x-fw'] || ''), Number(h['x-up'] || 0), Number(h['x-rssi'] || 0),
      Number(h['x-queue'] || 0), clientIp(req), net);
  const out = parseNet(net).out;
  if (out) {
    const [start, secs, cause, seenDbm, tries] = out.split(',');
    if (Number.isInteger(Number(start)) && Number(start) > 1700000000 && Number.isInteger(Number(secs))) {
      const r = db.prepare('INSERT OR IGNORE INTO outages (phone, start, secs, cause, seen, tries) VALUES (?, ?, ?, ?, ?, ?)')
        .run(p.id, Number(start), Number(secs), String(cause || '').slice(0, 20), Number(seenDbm) || 0, Number(tries) || 0);
      if (r.changes) log(`${p.id} (${p.name}) was offline for ${secs} s from ${new Date(Number(start) * 1000).toISOString()}: ${CAUSES[cause] || cause}, ${Number(seenDbm) ? `network seen at ${seenDbm} dBm` : 'network not seen'}, ${tries} tries`);
    }
  }
}

function send(res, status, body, type = 'application/json') {
  const b = typeof body === 'string' || Buffer.isBuffer(body) ? body : JSON.stringify(body);
  res.spotBytes = Buffer.byteLength(b);  // for the debug view's request history
  res.writeHead(status, { 'Content-Type': type, 'Content-Length': res.spotBytes, 'X-Server-Time': now() });
  res.end(b);
}

function readBody(req, limit) {
  return new Promise((resolve, reject) => {
    const parts = []; let n = 0;
    req.on('data', (c) => { n += c.length; if (n > limit) { reject(new Error('too big')); req.destroy(); } else parts.push(c); });
    req.on('end', () => resolve(Buffer.concat(parts)));
    req.on('error', reject);
  });
}

// A 16 kHz mono 16-bit PCM WAV with the canonical 44-byte header (what the phones send and accept).
function wavOk(b) {
  return b.length >= 44 && b.toString('ascii', 0, 4) === 'RIFF' && b.toString('ascii', 8, 16) === 'WAVEfmt ' &&
    b.readUInt16LE(20) === 1 && b.readUInt16LE(22) === 1 && b.readUInt32LE(24) === 16000 && b.readUInt16LE(34) === 16 &&
    b.toString('ascii', 36, 40) === 'data';
}

// A phone that records before its clock is set (just plugged in, before its first check-in) stamps the time since
// it started, so before 2023. Such a message counts from when it arrived instead (9 Dec: #14 was lost this way on 6 Dec).
const CLOCK_SET = 1700000000;  // the firmware's own clockSet() test
const whenRecorded = (m) => (m.recorded_at >= CLOCK_SET && m.recorded_at <= m.received_at + 600 ? m.recorded_at : m.received_at);

// ---- Stuck phones (9 Dec). A phone downloaded the same message every 30 s for hours without saving it (a write
// to its own storage failed), about 290 MB an hour of the household's broadband. A phone that fetches the same message
// STUCK_TRIES times without its check-in moving past it is offered no messages for HOLD_S, or until it restarts
// (its reported uptime goes down: unplugged and plugged back in), when it gets STUCK_TRIES more tries. Check-in
// replies still carry settings and firmware offers, so a fix can reach it. Kept in memory: a server restart clears it.
const STUCK_TRIES = 5, HOLD_S = 2 * 3600;
const stuck = new Map();   // phone id -> { sid, tries, held (unix time or 0) }
const lastUp = new Map();  // phone id -> its last reported uptime (s)
function noteUptime(p, req) {
  const up = Number(req.headers['x-up'] || 0), prev = lastUp.get(p.id);
  lastUp.set(p.id, up);
  if (prev !== undefined && up < prev && stuck.has(p.id)) {
    const s = stuck.get(p.id);
    stuck.delete(p.id);
    log(`${p.id} (${p.name}) restarted: offering messages again${s.held ? ` (it was held, stuck on #${s.sid})` : ''}`);
  }
}
function noteFetch(p, sid) {
  let s = stuck.get(p.id);
  if (!s || s.sid !== sid) s = { sid, tries: 0, held: 0 };
  s.tries++;
  stuck.set(p.id, s);
}
// true when this phone should be offered nothing at this check-in
function heldAt(p, after) {
  const s = stuck.get(p.id);
  if (!s) return false;
  if (after >= s.sid) { stuck.delete(p.id); if (s.held) log(`${p.id} (${p.name}) moved past #${s.sid}: offering messages again`); return false; }
  if (s.held && now() - s.held >= HOLD_S) { log(`${p.id} (${p.name}) held for ${HOLD_S / 3600} h: ${STUCK_TRIES} more tries of #${s.sid}`); stuck.set(p.id, { sid: s.sid, tries: 0, held: 0 }); return false; }
  if (s.tries < STUCK_TRIES) return false;
  if (!s.held) { s.held = now(); log(`${p.id} (${p.name}) fetched #${s.sid} ${s.tries} times without saving it: no messages offered until it restarts, or for ${HOLD_S / 3600} h`); }
  return true;
}
function heldNote(id) {
  const s = stuck.get(id);
  if (!s || !s.held) return '';
  const t = new Date((s.held + HOLD_S) * 1000).toLocaleTimeString('en-GB', { timeZone: cfg.timeZone || 'Europe/London', hour: '2-digit', minute: '2-digit' });
  return `held: can't save #${s.sid}; offered again when it restarts, or at ${t}`;
}

function messageJson(m) {
  return { id: m.id, from: m.sender, phone: m.phone, at: whenRecorded(m), secs: m.secs };
}

function expire() {
  if (!(deleteAfterDays > 0)) return;  // the default: keep every message
  const cutoff = now() - deleteAfterDays * 86400;
  const old = db.prepare('SELECT id FROM messages WHERE received_at < ?').all(cutoff);
  for (const m of old) { fs.rmSync(path.join(audioDir, `${m.id}.wav`), { force: true }); }
  if (old.length) { db.prepare('DELETE FROM messages WHERE received_at < ?').run(cutoff); log(`expired ${old.length} message(s)`); }
}

// ---- the status page (the owner's dashboard, with every message's audio; login: admin / adminPassword)
function ago(t) {
  if (!t) return 'never';
  const s = now() - t;
  return s < 90 ? `${s} s ago` : s < 5400 ? `${Math.round(s / 60)} min ago` : s < 129600 ? `${Math.round(s / 3600)} h ago` : `${Math.round(s / 86400)} days ago`;
}
function dur(s) { return s < 90 ? `${s} s` : s < 5400 ? `${Math.round(s / 60)} min` : `${Math.floor(s / 3600)} h ${Math.round((s % 3600) / 60)} min`; }
function esc(s) { return String(s).replace(/[&<>"]/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' }[c])); }
function statusPage() {
  const phones = (cfg.phones || []).map((p) => ({ ...p, ...(db.prepare('SELECT * FROM phones WHERE id = ?').get(p.id) || {}) }));
  const msgs = db.prepare('SELECT * FROM messages ORDER BY id DESC LIMIT 50').all();
  const outs = db.prepare('SELECT * FROM outages ORDER BY start DESC LIMIT 20').all();
  const nameOf = (id) => (phoneById(id) || {}).name || id;
  const wifi = (p) => {
    const n = parseNet(p.net);
    return [p.rssi ? `${p.rssi} dBm` : '', n.ssid ? esc(n.ssid) : '', n.ch ? `ch ${esc(n.ch)}` : '',
      n.drops && n.drops !== '0' ? `${esc(n.drops)} drops since restart` : ''].filter(Boolean).join(' · ');
  };
  const fmt = (t) => new Date(t * 1000).toLocaleString('en-GB', { timeZone: cfg.timeZone || 'Europe/London' });
  return `<!doctype html><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<meta http-equiv="refresh" content="30"><title>Spottisphone server</title>
<style>body{font:15px/1.5 system-ui,sans-serif;margin:24px;max-width:960px;color:#222}table{border-collapse:collapse;width:100%;margin:8px 0 24px}
td,th{text-align:left;padding:6px 10px;border-bottom:1px solid #ddd;vertical-align:middle}th{font-weight:600;color:#555}
.late{color:#b00}audio{height:32px;width:260px}@media(prefers-color-scheme:dark){body{background:#111;color:#ddd}td,th{border-color:#333}}</style>
<h1>Spottisphone server</h1><p><a href="/debug">Debug view</a> · Protocol v1 · ${phones.length} phones · poll every ${settings.poll} s · messages kept ${deleteAfterDays > 0 ? `${deleteAfterDays} days` : 'for good'} (phones offered the last ${settings.retention_days} days) · page refreshes every 30 s</p>
<h2>Phones</h2><table><tr><th>Phone</th><th>Household</th><th>Last check-in</th><th>Firmware</th><th>Up</th><th>Wi-Fi</th><th>Waiting to send</th><th>Note</th></tr>
${phones.map((p) => `<tr><td>${esc(p.id)}</td><td>${esc(p.name)}</td><td class="${p.last_seen && now() - p.last_seen < 3 * settings.poll ? '' : 'late'}">${ago(p.last_seen)}</td>
<td>${esc(p.fw || '')}</td><td>${p.uptime ? Math.round(p.uptime / 60) + ' min' : ''}</td><td>${wifi(p)}</td><td>${p.queue ?? ''}</td><td class="late">${esc(heldNote(p.id))}</td></tr>`).join('')}
</table><p>Firmware offered: ${Object.entries(fwOffers()).map(([t, v]) => `${esc(t)} v${esc(v)}`).join(', ') || 'none'}</p>
<h2>Wi-Fi outages</h2><p>The last 20. "No check-ins" is the relay's own record of a phone going quiet for more than 3 minutes (every phone); the others are what a phone reports about its Wi-Fi once it's back (firmware v7 on).</p>
<table><tr><th>Phone</th><th>From</th><th>For</th><th>Why</th><th>Network seen</th><th>Tries</th></tr>
${outs.map((o) => `<tr><td>${esc(nameOf(o.phone))}</td><td>${fmt(o.start)}</td><td>${dur(o.secs)}</td><td>${esc(CAUSES[o.cause] || o.cause)}</td>
<td>${o.cause === 'gap' ? '' : o.seen ? `${o.seen} dBm` : 'no'}</td><td>${o.cause === 'gap' ? '' : o.tries}</td></tr>`).join('') || '<tr><td colspan="6">None yet</td></tr>'}</table>
<h2>Messages</h2><table><tr><th>#</th><th>From</th><th>Recorded</th><th>Length</th><th></th></tr>
${msgs.map((m) => `<tr><td>${m.id}</td><td>${esc(m.sender)}</td><td>${fmt(whenRecorded(m))}</td><td>${m.secs.toFixed(1)} s</td>
<td><audio controls preload="none" src="/audio/${m.id}.wav"></audio></td></tr>`).join('') || '<tr><td colspan="5">No messages yet</td></tr>'}</table>`;
}
function adminOk(req) {
  if (!cfg.adminPassword) return true;
  const h = String(req.headers.authorization || '');
  const want = 'Basic ' + Buffer.from(`admin:${cfg.adminPassword}`).toString('base64');
  return h.length === want.length && crypto.timingSafeEqual(Buffer.from(h), Buffer.from(want));
}

// ---- The debug view (13 Dec): for whoever helps look after the network, without the audio or the status page.
// Logins: debugUsers in the config ({"name": "password"}), or admin with adminPassword. Kept in memory, so a
// restart starts them afresh: each phone's last TRACE_KEEP requests (signed or refused), and the log above.
const TRACE_KEEP = 200;
const traces = new Map();  // phone id (as claimed in X-Phone) -> [{ t, method, path, status, bytes, ms, up, rssi, queue, fw, err }]
const restarts = new Map();  // phone id -> restarts seen since the relay started
const formToken = crypto.randomBytes(16).toString('hex');  // the release form's token (no cross-site posts)
function trace(req, res, url, claimed, extra = {}) {
  const t0 = Date.now(), h = req.headers;
  res.on('finish', () => {
    const id = String(claimed || '').slice(0, 24);
    if (!id) return;
    const list = traces.get(id) || [];
    list.push({ t: now(), method: req.method, path: (url.pathname + url.search).slice(0, 80), status: res.statusCode,
      bytes: res.spotBytes || 0, ms: Date.now() - t0, up: Number(h['x-up'] || 0),
      rssi: Number(h['x-rssi'] || 0), queue: h['x-queue'] === undefined ? null : Number(h['x-queue']),
      fw: String(h['x-fw'] || '').slice(0, 60), ...extra });
    if (list.length > TRACE_KEEP) list.splice(0, list.length - TRACE_KEEP);
    traces.set(id, list);
  });
}
function basicUser(req) {
  const h = String(req.headers.authorization || '');
  if (!h.startsWith('Basic ')) return null;
  const s = Buffer.from(h.slice(6), 'base64').toString('utf8'), i = s.indexOf(':');
  return i < 0 ? null : { user: s.slice(0, i), pass: s.slice(i + 1) };
}
function same(a, b) {
  const x = Buffer.from(String(a)), y = Buffer.from(String(b));
  return x.length === y.length && crypto.timingSafeEqual(x, y);
}
// The login's name when it may see the debug view, else null.
function debugUser(req) {
  const u = basicUser(req);
  if (!u) return !cfg.adminPassword && !Object.keys(cfg.debugUsers || {}).length ? 'admin' : null;
  if (u.user === 'admin' && cfg.adminPassword && same(u.pass, cfg.adminPassword)) return 'admin';
  const want = (cfg.debugUsers || {})[u.user];
  return u.user !== 'admin' && typeof want === 'string' && want && same(u.pass, want) ? u.user : null;
}
function holdState(id) {
  const s = stuck.get(id);
  if (!s) return null;
  return { message: s.sid, tries: s.tries, held_since: s.held || null, held_until: s.held ? s.held + HOLD_S : null };
}
function debugData(only) {
  const newest = (db.prepare('SELECT MAX(id) AS n FROM messages').get() || {}).n || 0;
  const phones = (cfg.phones || []).filter((p) => !only || p.id === only).map((p) => {
    const r = db.prepare('SELECT * FROM phones WHERE id = ?').get(p.id) || {};
    return { id: p.id, name: p.name, last_seen: r.last_seen || null, fw: r.fw || '', uptime: r.uptime || 0, rssi: r.rssi || 0,
      queue: r.queue ?? null, ip: r.ip || '', net: parseNet(r.net), after: r.last_after ?? null,
      behind: r.last_after == null ? null : Math.max(0, newest - r.last_after), hold: holdState(p.id),
      restarts_seen: restarts.get(p.id) || 0, requests: (traces.get(p.id) || []).slice(-60).reverse(),
      outages: db.prepare('SELECT * FROM outages WHERE phone = ? ORDER BY start DESC LIMIT 10').all(p.id) };
  });
  const unknown = [...traces.keys()].filter((id) => !phoneById(id)).map((id) => ({ id, requests: traces.get(id).slice(-20).reverse() }));
  const lines = logLines.filter((l) => !only || l.text.includes(only)).slice(-300).reverse();
  const messages = db.prepare('SELECT id, phone, sender, recorded_at, received_at, secs, bytes FROM messages ORDER BY id DESC LIMIT 30').all()
    .map((m) => ({ ...m, counted_from: whenRecorded(m) }));
  return {
    relay: { now: now(), started: startedAt, program_sha256: programSha, node: process.version, port: cfg.port || 8790,
      settings, delete_after_days: deleteAfterDays, stuck_tries: STUCK_TRIES, hold_hours: HOLD_S / 3600,
      messages: (db.prepare('SELECT COUNT(*) AS n FROM messages').get() || {}).n || 0, newest, firmware_offers: fwOffers() },
    phones, unknown, log: lines, messages,
  };
}
function debugPage(user, only, note) {
  const d = debugData(only);
  const fmt = (t) => (t ? new Date(t * 1000).toLocaleString('en-GB', { timeZone: cfg.timeZone || 'Europe/London' }) : '');
  const tm = (t) => (t ? new Date(t * 1000).toLocaleTimeString('en-GB', { timeZone: cfg.timeZone || 'Europe/London' }) : '');
  const q = (id) => `/debug?phone=${encodeURIComponent(id)}`;
  const reqRows = (list) => list.map((r) => `<tr><td>${tm(r.t)}</td><td>${esc(r.method)} ${esc(r.path)}</td><td class="${r.status >= 400 ? 'late' : ''}">${r.status}${r.err ? ` ${esc(r.err)}` : ''}</td>
<td>${r.bytes}</td><td>${r.ms} ms</td><td>${r.up ? dur(r.up) : ''}</td><td>${r.rssi || ''}</td><td>${r.queue ?? ''}</td></tr>`).join('');
  const phone = (p) => `<h2 id="${esc(p.id)}">${esc(p.id)} · ${esc(p.name)}</h2>
<p>Last check-in ${ago(p.last_seen)} (${fmt(p.last_seen)}) · ${esc(p.fw || 'no firmware reported')} · up ${p.uptime ? dur(p.uptime) : '?'} ·
${p.rssi ? `${p.rssi} dBm` : ''} ${p.net.ssid ? `on ${esc(p.net.ssid)}` : ''} ${p.net.ch ? `ch ${esc(p.net.ch)}` : ''} ${p.net.drops ? `· ${esc(p.net.drops)} drops since its restart` : ''}
· from ${esc(p.ip)} · ${p.queue ?? '?'} waiting to send · has up to #${p.after ?? '?'}${p.behind ? `, <b>${p.behind} behind</b>` : ''}
· ${p.restarts_seen} restart(s) seen since the relay started</p>
${p.hold ? `<p class="late">${p.hold.held_since ? `Held since ${tm(p.hold.held_since)}: fetched #${p.hold.message} ${STUCK_TRIES} times without moving past it, so it's offered no messages until it restarts or ${tm(p.hold.held_until)}.` : `Fetching #${p.hold.message}: ${p.hold.tries} of ${STUCK_TRIES} tries before it's held.`}</p>
<form method="post" action="/debug/release"><input type="hidden" name="phone" value="${esc(p.id)}"><input type="hidden" name="token" value="${formToken}">
<button>Release ${esc(p.id)} now (offer #${p.hold.message} again)</button></form>` : ''}
<details${only ? ' open' : ''}><summary>Its last ${p.requests.length} requests (newest first)</summary><table><tr><th>Time</th><th>Request</th><th>Answer</th><th>Bytes</th><th>Took</th><th>Phone up</th><th>dBm</th><th>To send</th></tr>
${reqRows(p.requests) || '<tr><td colspan="8">None since the relay started</td></tr>'}</table></details>
<details${only ? ' open' : ''}><summary>Wi-Fi outages (last 10)</summary><table><tr><th>From</th><th>For</th><th>Why</th></tr>
${p.outages.map((o) => `<tr><td>${fmt(o.start)}</td><td>${dur(o.secs)}</td><td>${esc(CAUSES[o.cause] || o.cause)}</td></tr>`).join('') || '<tr><td colspan="3">None</td></tr>'}</table></details>`;
  return `<!doctype html><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Spottisphone relay: debug</title>
<style>body{font:14px/1.5 system-ui,sans-serif;margin:24px;max-width:1100px;color:#222}table{border-collapse:collapse;width:100%;margin:6px 0 16px}
td,th{text-align:left;padding:4px 8px;border-bottom:1px solid #ddd;vertical-align:top}th{font-weight:600;color:#555}.late{color:#b00}
pre{white-space:pre-wrap;font:12px/1.45 ui-monospace,monospace;background:#f6f6f6;padding:10px}.note{background:#efe;padding:8px}
summary{cursor:pointer;margin:6px 0}@media(prefers-color-scheme:dark){body{background:#111;color:#ddd}td,th{border-color:#333}pre{background:#1b1b1b}.note{background:#132}}</style>
<h1>Spottisphone relay: debug</h1>
${note ? `<p class="note">${esc(note)}</p>` : ''}
<p>Signed in as ${esc(user)} · relay up ${dur(now() - d.relay.started)} (since ${fmt(d.relay.started)}) · program ${d.relay.program_sha256.slice(0, 12)} · Node ${esc(d.relay.node)}
· ${d.relay.messages} messages, newest #${d.relay.newest} · poll ${settings.poll} s · quiet ${settings.quiet_start}–${settings.quiet_end}
· phones offered the last ${settings.retention_days} days · firmware offered: ${Object.entries(d.relay.firmware_offers).map(([t, v]) => `${esc(t)} v${esc(v)}`).join(', ') || 'none'}</p>
<p>Show: <a href="/debug">all phones</a> · ${(cfg.phones || []).map((p) => `<a href="${q(p.id)}">${esc(p.id)}</a>`).join(' · ')} · <a href="/debug.json${only ? `?phone=${encodeURIComponent(only)}` : ''}">as JSON</a>
· requests and the log are kept since the relay last started</p>
${d.phones.map(phone).join('')}
${d.unknown.length ? `<h2>Requests from unknown phones</h2>${d.unknown.map((u) => `<h3>${esc(u.id)}</h3><table>${reqRows(u.requests)}</table>`).join('')}` : ''}
<h2>Relay log${only ? ` (lines mentioning ${esc(only)})` : ''}, newest first</h2>
<pre>${d.log.map((l) => `${fmt(l.t)}  ${esc(l.text)}`).join('\n') || 'Nothing yet'}</pre>
<h2>Latest messages (no audio here)</h2><table><tr><th>#</th><th>From</th><th>Phone</th><th>Recorded</th><th>Arrived</th><th>Length</th><th>Bytes</th></tr>
${d.messages.map((m) => `<tr><td>${m.id}</td><td>${esc(m.sender)}</td><td>${esc(m.phone)}</td><td>${fmt(m.recorded_at)}${m.counted_from !== m.recorded_at ? ' (clock not set: counted from arrival)' : ''}</td>
<td>${fmt(m.received_at)}</td><td>${m.secs.toFixed(1)} s</td><td>${m.bytes}</td></tr>`).join('') || '<tr><td colspan="7">None</td></tr>'}</table>`;
}

const server = http.createServer(async (req, res) => {
  const url = new URL(req.url, 'http://x');
  try {
    // ---- the status page and audio player
    if (req.method === 'GET' && (url.pathname === '/' || url.pathname.startsWith('/audio/'))) {
      if (!adminOk(req)) { res.writeHead(401, { 'WWW-Authenticate': 'Basic realm="Spottisphone"' }); return res.end(); }
      if (url.pathname === '/') return send(res, 200, statusPage(), 'text/html; charset=utf-8');
      const id = Number(url.pathname.slice(7).replace('.wav', ''));
      const f = path.join(audioDir, `${id}.wav`);
      if (!Number.isInteger(id) || !fs.existsSync(f)) return send(res, 404, { error: 'no such message' });
      return send(res, 200, fs.readFileSync(f), 'audio/wav');
    }
    // ---- the debug view
    if (url.pathname === '/debug' || url.pathname === '/debug.json' || url.pathname === '/debug/release') {
      const user = debugUser(req);
      if (!user) { res.writeHead(401, { 'WWW-Authenticate': 'Basic realm="Spottisphone debug"' }); return res.end(); }
      const only = url.searchParams.get('phone') || '';
      if (req.method === 'GET' && url.pathname === '/debug') return send(res, 200, debugPage(user, only), 'text/html; charset=utf-8');
      if (req.method === 'GET' && url.pathname === '/debug.json') return send(res, 200, debugData(only));
      if (req.method === 'POST' && url.pathname === '/debug/release') {
        const form = new URLSearchParams((await readBody(req, 4096)).toString('utf8'));
        if (!same(form.get('token') || '', formToken)) return send(res, 403, { error: 'stale form: reload the page' });
        const id = form.get('phone') || '', s = stuck.get(id);
        if (!phoneById(id)) return send(res, 404, { error: 'no such phone' });
        stuck.delete(id);
        const note = s ? `${id} released: it's offered #${s.sid} again at its next check-in (${STUCK_TRIES} more tries before it's held again).` : `${id} wasn't held.`;
        if (s) log(`${id} (${phoneById(id).name}) released from its hold on #${s.sid} by ${user} on the debug view`);
        return send(res, 200, debugPage(user, id, note), 'text/html; charset=utf-8');
      }
      return send(res, 404, { error: 'not found' });
    }
    if (!url.pathname.startsWith('/v1/')) return send(res, 404, { error: 'not found' });

    // ---- the phones' calls
    const v = verify(req, url);
    if (!v.phone) {
      log(`refused ${req.method} ${url.pathname} from ${clientIp(req)}${req.headers['x-phone'] ? ` (says it's ${String(req.headers['x-phone']).slice(0, 24)})` : ''}: ${v.err}`);
      trace(req, res, url, req.headers['x-phone'], { err: v.err });
      return send(res, 401, { error: v.err });
    }
    const p = v.phone;
    trace(req, res, url, p.id);
    seen(p, req);
    noteUptime(p, req);

    if (req.method === 'POST' && url.pathname === '/v1/messages') {
      const pid = Number(req.headers['x-msg-id']), at = Number(req.headers['x-recorded'] || now());
      if (!Number.isInteger(pid) || pid <= 0) return send(res, 400, { error: 'X-Msg-Id' });
      const dup = db.prepare('SELECT id FROM messages WHERE phone = ? AND phone_msg_id = ? AND recorded_at = ?').get(p.id, pid, at);
      if (dup) { await readBody(req, MAX_AUDIO).catch(() => {}); log(`${p.id} re-sent its message ${pid}: already #${dup.id}`); return send(res, 200, { id: dup.id, dup: true }); }
      const body = await readBody(req, MAX_AUDIO);
      if (!wavOk(body)) return send(res, 400, { error: 'expected a 16 kHz mono 16-bit WAV' });
      const secs = (body.length - 44) / 32000;
      const r = db.prepare('INSERT INTO messages (phone, phone_msg_id, sender, recorded_at, received_at, secs, bytes) VALUES (?, ?, ?, ?, ?, ?, ?)')
        .run(p.id, pid, p.name, at, now(), secs, body.length);
      const id = Number(r.lastInsertRowid);
      const tmp = path.join(audioDir, `${id}.tmp`);
      fs.writeFileSync(tmp, body); fs.renameSync(tmp, path.join(audioDir, `${id}.wav`));
      log(`#${id} from ${p.name} (${p.id}, its message ${pid}): ${secs.toFixed(1)} s${at < CLOCK_SET ? ' (recorded before its clock was set: counted from arrival)' : ''}`);
      return send(res, 200, { id, dup: false });
    }
    if (req.method === 'GET' && url.pathname === '/v1/messages') {
      const after = Number(url.searchParams.get('after') || 0);
      db.prepare('UPDATE phones SET last_after = ? WHERE id = ?').run(after, p.id);
      if (heldAt(p, after)) return send(res, 200, { now: now(), settings, messages: [], firmware: fwOffer(req) });
      const rows = db.prepare('SELECT * FROM messages WHERE id > ? AND received_at >= ? ORDER BY id LIMIT 20')
        .all(after, now() - settings.retention_days * 86400);
      return send(res, 200, { now: now(), settings, messages: rows.map(messageJson), firmware: fwOffer(req) });
    }
    const fw = url.pathname.match(/^\/v1\/firmware\/(P[1-9])-(\d+)\.bin$/);
    if (req.method === 'GET' && fw) {
      const f = path.join(fwDir, `${fw[1]}-${fw[2]}.bin`);
      if (!fs.existsSync(f)) return send(res, 404, { error: 'no such firmware' });
      log(`${p.id} (${p.name}) fetched firmware ${fw[1]} v${fw[2]}`);
      return send(res, 200, fs.readFileSync(f), 'application/octet-stream');
    }
    const m = url.pathname.match(/^\/v1\/messages\/(\d+)$/);
    if (req.method === 'GET' && m) {
      const f = path.join(audioDir, `${m[1]}.wav`);
      if (!fs.existsSync(f)) return send(res, 404, { error: 'no such message' });
      noteFetch(p, Number(m[1]));
      log(`${p.id} (${p.name}) fetched #${m[1]}`);
      return send(res, 200, fs.readFileSync(f), 'audio/wav');
    }
    if (req.method === 'GET' && url.pathname === '/v1/senders') {
      return send(res, 200, { senders: (cfg.phones || []).map((x) => ({ phone: x.id, name: x.name })) });
    }
    return send(res, 404, { error: 'not found' });
  } catch (e) {
    log('error', e.message);
    if (!res.headersSent) send(res, 500, { error: 'server error' });
  }
});

const port = cfg.port || 8790, host = cfg.host || '0.0.0.0';  // behind nginx: host 127.0.0.1
server.listen(port, host, () => {
  log(`Spottisphone server v1 on ${host}:${port}; data in ${dataDir}; phones: ${(cfg.phones || []).map((p) => `${p.id} = ${p.name}`).join(', ')}`);
  if (!cfg.adminPassword) log('WARNING: no adminPassword in the config: the status page, with every message\'s audio, is open to anyone who can reach this relay.');
  expire();
  setInterval(expire, 3600 * 1000);
});
