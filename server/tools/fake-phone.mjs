#!/usr/bin/env node
// A fake phone for testing and debugging a Spottisphone relay without hardware. It signs its requests exactly
// as the firmware does (docs/protocol.md), so the relay can't tell it from a real phone.
//
//   node tools/fake-phone.mjs [--url http://127.0.0.1:8790] (--config config.json --id p01 | --id p01 --key HEX) COMMAND
//
// Commands:
//   checkin [after]          one check-in: prints the reply (settings, messages after #after, any firmware offer)
//   send [--secs 3]          upload a test message (a tone), as the phone's next message ID
//   fetch ID [--out f.wav]   download message ID's audio
//   senders                  the households, by name
//   loop [--every 30] [--stuck] [--after N]
//                            behave like a phone: check in every N seconds and fetch each new message. With
//                            --stuck it never moves past the first message it fetches, like a phone whose storage
//                            can't save it, so you can watch the relay's hold (the debug view shows it).
// Options for every command: --up SECONDS (the uptime it reports; lower it to look like a restart), --fw TEXT.
//
// Use a test relay with its own config and data (see test/relay.test.mjs), or a test phone id on a real one:
// what it sends reaches the real phones like any other message.
import crypto from 'node:crypto';
import fs from 'node:fs';

export class FakePhone {
  constructor({ url, id, key, up = 1000, fw = 'v0 fake-phone', target = 'P9', version = 0, net = 'ssid=test;ch=6;drops=0' }) {
    Object.assign(this, { url: url.replace(/\/$/, ''), id, key: Buffer.from(key, 'hex'), up, fw, target, version, net });
    this.msgId = Math.floor(Date.now() / 1000) % 100000;
  }
  sign(method, pq, t, msgId = '') {
    return crypto.createHmac('sha256', this.key).update(`${method}\n${pq}\n${t}\n${msgId}`).digest('hex');
  }
  headers(method, pq, msgId, extra = {}) {
    const t = Math.floor(Date.now() / 1000) + (this.clockSkew || 0);
    return {
      'X-Phone': this.id, 'X-Time': String(t), 'X-Sig': this.badSig ? '0'.repeat(64) : this.sign(method, pq, t, msgId ?? ''),
      ...(msgId ? { 'X-Msg-Id': String(msgId) } : {}),
      'X-Fw': this.fw, 'X-Fw-Target': this.target, 'X-Fw-Version': String(this.version), 'X-Up': String(this.up),
      'X-Rssi': '-55', 'X-Queue': '0', 'X-Net': this.net, ...extra,
    };
  }
  async request(method, pq, { body, msgId, extra } = {}) {
    const res = await fetch(this.url + pq, { method, headers: this.headers(method, pq, msgId, extra), body });
    const type = res.headers.get('content-type') || '';
    const data = type.includes('json') ? await res.json() : Buffer.from(await res.arrayBuffer());
    return { status: res.status, data };
  }
  checkin(after = 0) { return this.request('GET', `/v1/messages?after=${after}`); }
  fetchMessage(id) { return this.request('GET', `/v1/messages/${id}`); }
  senders() { return this.request('GET', '/v1/senders'); }
  send(wav, { msgId = ++this.msgId, recorded = Math.floor(Date.now() / 1000) } = {}) {
    return this.request('POST', '/v1/messages', { body: wav, msgId, extra: { 'X-Recorded': String(recorded), 'Content-Type': 'audio/wav' } });
  }
}

// A 16 kHz mono 16-bit WAV (what the phones send): a 440 Hz tone.
export function toneWav(secs = 3, hz = 440) {
  const n = Math.round(secs * 16000), b = Buffer.alloc(44 + n * 2);
  b.write('RIFF', 0); b.writeUInt32LE(36 + n * 2, 4); b.write('WAVEfmt ', 8); b.writeUInt32LE(16, 16);
  b.writeUInt16LE(1, 20); b.writeUInt16LE(1, 22); b.writeUInt32LE(16000, 24); b.writeUInt32LE(32000, 28);
  b.writeUInt16LE(2, 32); b.writeUInt16LE(16, 34); b.write('data', 36); b.writeUInt32LE(n * 2, 40);
  for (let i = 0; i < n; i++) b.writeInt16LE(Math.round(8000 * Math.sin((2 * Math.PI * hz * i) / 16000)), 44 + i * 2);
  return b;
}

async function main(argv) {
  const opt = { url: 'http://127.0.0.1:8790' }, rest = [];
  for (let i = 0; i < argv.length; i++) {
    const a = argv[i];
    if (a.startsWith('--') && !['--stuck'].includes(a)) opt[a.slice(2)] = argv[++i]; else if (a === '--stuck') opt.stuck = true; else rest.push(a);
  }
  if (opt.config && opt.id && !opt.key) {
    const p = (JSON.parse(fs.readFileSync(opt.config, 'utf8')).phones || []).find((x) => x.id === opt.id);
    if (!p) throw new Error(`${opt.id} isn't in ${opt.config}`);
    opt.key = p.key;
  }
  const [cmd, arg] = rest;
  if (!cmd || !opt.id || !opt.key) {
    console.log(fs.readFileSync(new URL(import.meta.url), 'utf8').split('\n').filter((l) => l.startsWith('//')).map((l) => l.slice(3)).join('\n'));
    process.exit(cmd ? 1 : 0);
  }
  const phone = new FakePhone({ url: opt.url, id: opt.id, key: opt.key, up: Number(opt.up || 1000), fw: opt.fw || 'v0 fake-phone' });
  const show = (r) => console.log(r.status, Buffer.isBuffer(r.data) ? `${r.data.length} bytes` : JSON.stringify(r.data, null, 1));
  if (cmd === 'checkin') return show(await phone.checkin(Number(arg || 0)));
  if (cmd === 'senders') return show(await phone.senders());
  if (cmd === 'send') return show(await phone.send(toneWav(Number(opt.secs || 3))));
  if (cmd === 'fetch') {
    const r = await phone.fetchMessage(Number(arg));
    if (opt.out && r.status === 200) fs.writeFileSync(opt.out, r.data);
    return show(r);
  }
  if (cmd === 'loop') {
    let after = Number(opt.after || 0);
    const every = Number(opt.every || 30) * 1000, t0 = Date.now();
    for (;;) {
      phone.up = Number(opt.up || 1000) + Math.round((Date.now() - t0) / 1000);
      const r = await phone.checkin(after);
      const msgs = r.status === 200 ? r.data.messages : [];
      console.log(new Date().toISOString().slice(11, 19), `check-in after #${after}: ${r.status}, ${msgs.length} message(s)`);
      for (const m of msgs) {
        const f = await phone.fetchMessage(m.id);
        console.log(`  fetched #${m.id} from ${m.from}: ${f.status}, ${Buffer.isBuffer(f.data) ? f.data.length : 0} bytes${opt.stuck ? ' (not saved: --stuck)' : ''}`);
        if (opt.stuck) break;
        after = m.id;
      }
      await new Promise((ok) => setTimeout(ok, every));
    }
  }
  throw new Error(`unknown command ${cmd}`);
}

if (process.argv[1] && fs.realpathSync(process.argv[1]) === fs.realpathSync(new URL(import.meta.url))) {
  main(process.argv.slice(2)).catch((e) => { console.error(e.message); process.exit(1); });
}
