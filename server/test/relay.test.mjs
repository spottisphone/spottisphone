// Tests for the relay, with fake phones against a throwaway copy (its own config and data in a temp folder).
// Run from open/server:  node --test test/
import { test, before, after } from 'node:test';
import assert from 'node:assert/strict';
import { spawn, execFileSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import net from 'node:net';
import { fileURLToPath } from 'node:url';
import { FakePhone, toneWav } from '../tools/fake-phone.mjs';

const here = path.dirname(fileURLToPath(import.meta.url));
const serverJs = path.join(here, '..', 'server.mjs');
const addPhone = path.join(here, '..', 'tools', 'add-phone.mjs');
let dir, relay, base, cfg;
const admin = 'Basic ' + Buffer.from('admin:adminpass').toString('base64');
const helper = 'Basic ' + Buffer.from('helper:helperpass').toString('base64');

const freePort = () => new Promise((ok) => { const s = net.createServer().listen(0, '127.0.0.1', () => { const p = s.address().port; s.close(() => ok(p)); }); });
const phone = (id, extra = {}) => new FakePhone({ url: base, id, key: cfg.phones.find((p) => p.id === id).key, ...extra });
const get = (p, auth) => fetch(base + p, { headers: auth ? { Authorization: auth } : {} });

before(async () => {
  dir = fs.mkdtempSync(path.join(os.tmpdir(), 'spot-relay-test-'));
  const port = await freePort();
  cfg = { port, host: '127.0.0.1', dataDir: path.join(dir, 'data'), adminPassword: 'adminpass', debugUsers: { helper: 'helperpass' },
    settings: { poll: 30, retention_days: 30, quiet_start: 22, quiet_end: 7 }, phones: [] };
  fs.writeFileSync(path.join(dir, 'config.json'), JSON.stringify(cfg));
  for (const [id, name] of [['p01', 'Household A'], ['p02', 'Household B']]) execFileSync('node', [addPhone, path.join(dir, 'config.json'), id, name]);
  cfg = JSON.parse(fs.readFileSync(path.join(dir, 'config.json'), 'utf8'));
  base = `http://127.0.0.1:${port}`;
  relay = spawn('node', ['--no-warnings', serverJs], { env: { ...process.env, SPOT_CONFIG: path.join(dir, 'config.json') } });
  await new Promise((ok, fail) => {
    let out = '';
    relay.stdout.on('data', (d) => { out += d; if (out.includes(`on 127.0.0.1:${port}`)) ok(); });
    relay.on('exit', (c) => fail(new Error(`relay exited ${c}: ${out}`)));
  });
});
after(() => { relay?.kill(); fs.rmSync(dir, { recursive: true, force: true }); });

test('add-phone made two phones with 64-hex keys, refuses a duplicate, and lists them', () => {
  assert.deepEqual(cfg.phones.map((p) => p.id), ['p01', 'p02']);
  for (const p of cfg.phones) assert.match(p.key, /^[0-9a-f]{64}$/);
  assert.throws(() => execFileSync('node', [addPhone, path.join(dir, 'config.json'), 'p01', 'Again'], { stdio: 'pipe' }));
  const list = execFileSync('node', [addPhone, path.join(dir, 'config.json'), '--list']).toString();
  assert.match(list, /p01\tHousehold A\tkey set/);
  assert.doesNotMatch(list, /[0-9a-f]{64}/);
});

test('refuses unknown phones, bad signatures and bad clocks', async () => {
  const stranger = new FakePhone({ url: base, id: 'p99', key: '00'.repeat(32) });
  assert.equal((await stranger.checkin()).status, 401);
  const bad = phone('p01'); bad.badSig = true;
  assert.deepEqual((await bad.checkin()).data, { error: 'signature' });
  const late = phone('p01'); late.clockSkew = 3600;
  assert.deepEqual((await late.checkin()).data, { error: 'clock' });
});

test('a message goes from one phone to the other, and a re-send is recognised', async () => {
  const a = phone('p01'), b = phone('p02');
  const c0 = await b.checkin(0);
  assert.equal(c0.status, 200);
  assert.equal(c0.data.settings.poll, 30);
  const wav = toneWav(1.5);
  const up = await a.send(wav, { msgId: 7, recorded: Math.floor(Date.now() / 1000) - 5 });
  assert.equal(up.status, 200);
  assert.equal(up.data.dup, false);
  const again = await a.send(wav, { msgId: 7, recorded: Math.floor(Date.now() / 1000) - 5 });
  assert.deepEqual(again.data, { id: up.data.id, dup: true });
  const c1 = await b.checkin(0);
  assert.equal(c1.data.messages.length, 1);
  assert.equal(c1.data.messages[0].from, 'Household A');
  const audio = await b.fetchMessage(up.data.id);
  assert.equal(audio.status, 200);
  assert.ok(audio.data.equals(wav));
  assert.equal((await a.send(Buffer.from('not a wav'))).status, 400);
});

test('a message recorded before the clock was set counts from its arrival', async () => {
  const a = phone('p01'), b = phone('p02');
  const up = await a.send(toneWav(0.5), { msgId: 8, recorded: 1234 });
  const m = (await b.checkin(0)).data.messages.find((x) => x.id === up.data.id);
  assert.ok(Math.abs(m.at - Date.now() / 1000) < 60);
});

test('a phone stuck on one message is held, shows on the debug view, and can be released there', async () => {
  const a = phone('p01'), stuck = phone('p02', { up: 5000 });
  const id = (await a.send(toneWav(0.5), { msgId: 9 })).data.id;
  const after = id - 1;
  for (let i = 0; i < 5; i++) {
    const c = await stuck.checkin(after);
    assert.ok(c.data.messages.some((m) => m.id === id), `try ${i + 1} offers it`);
    await stuck.fetchMessage(id);
  }
  assert.equal((await stuck.checkin(after)).data.messages.length, 0, 'held after 5 fetches');
  const dj = await (await get('/debug.json?phone=p02', helper)).json();
  assert.equal(dj.phones[0].hold.message, id);
  assert.ok(dj.phones[0].hold.held_since);
  assert.ok(dj.phones[0].requests.some((r) => r.path === `/v1/messages/${id}` && r.status === 200 && r.bytes > 44));
  assert.ok(dj.log.some((l) => l.text.includes('without saving it')));
  // release from the debug view: needs the page's token
  const page = await (await get('/debug?phone=p02', helper)).text();
  const token = page.match(/name="token" value="([0-9a-f]+)"/)[1];
  const refused = await fetch(base + '/debug/release', { method: 'POST', headers: { Authorization: helper, 'Content-Type': 'application/x-www-form-urlencoded' }, body: 'phone=p02&token=wrong' });
  assert.equal(refused.status, 403);
  const ok = await fetch(base + '/debug/release', { method: 'POST', headers: { Authorization: helper, 'Content-Type': 'application/x-www-form-urlencoded' }, body: `phone=p02&token=${token}` });
  assert.equal(ok.status, 200);
  assert.match(await ok.text(), /p02 released/);
  assert.ok((await stuck.checkin(after)).data.messages.some((m) => m.id === id), 'offered again after the release');
});

test('a restart (uptime going down) frees a held phone', async () => {
  const a = phone('p01'), stuck = phone('p02', { up: 9000 });
  const id = (await a.send(toneWav(0.5), { msgId: 10 })).data.id;
  for (let i = 0; i < 5; i++) { await stuck.checkin(id - 1); await stuck.fetchMessage(id); }
  assert.equal((await stuck.checkin(id - 1)).data.messages.length, 0);
  stuck.up = 20;
  assert.ok((await stuck.checkin(id - 1)).data.messages.some((m) => m.id === id));
  const dj = await (await get('/debug.json?phone=p02', admin)).json();
  assert.ok(dj.phones[0].restarts_seen >= 1);
});

test('logins: the status page is admin only; the debug view takes admin or a debug user, and has no audio', async () => {
  assert.equal((await get('/')).status, 401);
  assert.equal((await get('/', helper)).status, 401);
  assert.equal((await get('/', admin)).status, 200);
  assert.equal((await get('/audio/1.wav', helper)).status, 401);
  assert.equal((await get('/debug')).status, 401);
  assert.equal((await get('/debug', 'Basic ' + Buffer.from('helper:wrong').toString('base64'))).status, 401);
  assert.equal((await get('/debug', 'Basic ' + Buffer.from('admin:helperpass').toString('base64'))).status, 401);
  const page = await (await get('/debug', helper)).text();
  assert.match(page, /Signed in as helper/);
  assert.doesNotMatch(page, /<audio/);
  assert.equal((await get('/debug', admin)).status, 200);
});

test('refused requests show under the phone they claim to be', async () => {
  const bad = phone('p01'); bad.badSig = true;
  await bad.checkin();
  const dj = await (await get('/debug.json?phone=p01', helper)).json();
  assert.ok(dj.phones[0].requests.some((r) => r.status === 401 && r.err === 'signature'));
});

test('a firmware offer reaches the right phone and its file can be fetched', async () => {
  const fwDir = path.join(cfg.dataDir, 'firmware');
  fs.mkdirSync(fwDir, { recursive: true });
  const bin = Buffer.from('pretend firmware');
  fs.writeFileSync(path.join(fwDir, 'P2-3.bin'), bin);
  fs.writeFileSync(path.join(fwDir, 'P2-3.json'), JSON.stringify({ target: 'P2', version: 3, size: bin.length, sha256: 'x', sig: 'y' }));
  fs.writeFileSync(path.join(fwDir, 'offers.json'), JSON.stringify({ P2: 3 }));
  const p2 = phone('p02', { target: 'P2', version: 2 }), other = phone('p01', { target: 'P1', version: 2 }), current = phone('p02', { target: 'P2', version: 3 });
  assert.equal((await p2.checkin(1e9)).data.firmware.version, 3);
  assert.equal((await other.checkin(1e9)).data.firmware, undefined);
  assert.equal((await current.checkin(1e9)).data.firmware, undefined);
  const f = await p2.request('GET', '/v1/firmware/P2-3.bin');
  assert.ok(f.data.equals(bin));
});
