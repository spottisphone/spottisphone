#!/usr/bin/env node
// Add a phone to a Spottisphone relay's config: makes the phone's own random key, adds it to "phones", and prints
// the settings to put on the phone. See docs/adding-a-phone.md.
//
//   node tools/add-phone.mjs CONFIG ID "HOUSEHOLD NAME" [--url https://relay.example.org] [--ip 203.0.113.10]
//   node tools/add-phone.mjs CONFIG --list
//
// ID is short and unique, like p05 (letters, digits, - or _). The name is what the other phones announce
// ("From <name>") and show. The old config is kept as CONFIG.bak, and the file's owner and permissions are kept
// (run it with sudo on the server if the config belongs to root). Restart the relay afterwards to load it.
// The key is printed once: it goes on the phone and nowhere else (not in chat, email or a repository).
import crypto from 'node:crypto';
import fs from 'node:fs';

const argv = process.argv.slice(2);
const opt = {}, rest = [];
for (let i = 0; i < argv.length; i++) {
  if (argv[i] === '--list') opt.list = true;
  else if (argv[i].startsWith('--')) opt[argv[i].slice(2)] = argv[++i];
  else rest.push(argv[i]);
}
const [file, id, name] = rest;
const usage = () => { console.log(fs.readFileSync(new URL(import.meta.url), 'utf8').split('\n').filter((l) => l.startsWith('//')).map((l) => l.slice(3)).join('\n')); process.exit(1); };
if (!file) usage();
const text = fs.readFileSync(file, 'utf8');
const cfg = JSON.parse(text);
cfg.phones = cfg.phones || [];

if (opt.list) {
  for (const p of cfg.phones) console.log(`${p.id}\t${p.name}\t${/^[0-9a-f]{64}$/i.test(p.key || '') ? 'key set' : 'NO VALID KEY'}`);
  process.exit(0);
}
if (!id || !name) usage();
if (!/^[A-Za-z0-9_-]{1,16}$/.test(id)) { console.error(`"${id}": use up to 16 letters, digits, - or _ (like p05)`); process.exit(1); }
if (cfg.phones.some((p) => p.id === id)) { console.error(`${id} is already in ${file}`); process.exit(1); }
if (cfg.phones.some((p) => p.name.toLowerCase() === name.toLowerCase())) { console.error(`"${name}" is already a household in ${file}`); process.exit(1); }

const key = crypto.randomBytes(32).toString('hex');
cfg.phones.push({ id, name, key });

// Keep the file's owner and mode (on the server it's root:spottisphone 640, so the relay can read it but not change it).
const st = fs.statSync(file);
fs.writeFileSync(file + '.bak', text, { mode: st.mode & 0o777 });
const tmp = `${file}.tmp-${process.pid}`;
fs.writeFileSync(tmp, JSON.stringify(cfg, null, 1) + '\n', { mode: st.mode & 0o777 });
try { fs.chownSync(tmp, st.uid, st.gid); fs.chownSync(file + '.bak', st.uid, st.gid); } catch { /* not root: the file stays ours */ }
fs.renameSync(tmp, file);

const url = opt.url || 'https://relay.example.org';
console.log(`Added ${id} (${name}) to ${file}; the old one is ${file}.bak. Restart the relay to load it.

The phone's settings (its key goes on the phone and nowhere else):
  url  ${url}
  id   ${id}
  key  ${key}

On the phone, in bench mode on your own Wi-Fi (N is its PHONE number; the login is BENCH_WEB_USER and
BENCH_WEB_PASS from its config.h):

  curl -u admin -X POST http://spottisphone-0N.local/server \\
    --data-urlencode url=${url} --data-urlencode id=${id} --data-urlencode key=${key}${opt.ip ? ` --data-urlencode ip=${opt.ip}` : ''}

Then check that ${id} shows a check-in on the relay's status page or debug view within a minute.`);
