# The relay server

The relay passes messages between the phones. It's one Node.js file ([`server.mjs`](server.mjs)) with no packages: Node 22's built-in SQLite holds the records, and a folder holds the audio. Phones check in every 30 seconds with requests signed by their own key; the relay answers with anything new, the current settings, and any firmware update on offer. Nothing is deleted unless you ask it to be.

The protocol is in [`../docs/protocol.md`](../docs/protocol.md). Setting it up on a server with HTTPS is in [`../docs/relay-server-setup.md`](../docs/relay-server-setup.md).

## Files

| File | What |
|---|---|
| `server.mjs` | The relay |
| `config.example.json` | The settings, with every field (copy it to `config.json`, which is git-ignored) |
| `tools/add-phone.mjs` | Adds a phone: makes its key, adds it to the config, prints what to set on the phone ([`../docs/adding-a-phone.md`](../docs/adding-a-phone.md)) |
| `tools/fake-phone.mjs` | A fake phone that signs requests exactly like the firmware, for testing and debugging without hardware |
| `test/relay.test.mjs` | Tests: messages between phones, re-sends, refusals, the stuck-phone hold, logins, firmware offers |
| `deploy/spottisphone.service`, `deploy/nginx-site.conf` | The systemd unit and nginx site for a real server |
| `deploy/helper-ssh/` | Optional: SSH access for a helper that can only see the relay's log, its status and restart it ([`../docs/debugging.md`](../docs/debugging.md)) |

## Try it on your own computer

You need Node 22 or later.

```bash
cd server
cp config.example.json config.json
node tools/add-phone.mjs config.json p01 "Household A"
node tools/add-phone.mjs config.json p02 "Household B"
```

Edit `config.json`: set `adminPassword` and a `debugUsers` login (or remove both while you're testing on your own machine), and set `host` to `0.0.0.0` if real phones on your Wi-Fi should reach it over plain HTTP. Then start it:

```bash
node server.mjs
```

Open http://127.0.0.1:8790/ for the status page and http://127.0.0.1:8790/debug for the debug view. Send a test message from one fake phone and fetch it with the other:

```bash
node tools/fake-phone.mjs --config config.json --id p01 send
node tools/fake-phone.mjs --config config.json --id p02 checkin
node tools/fake-phone.mjs --config config.json --id p02 fetch 1 --out first.wav
```

Run the tests (they start their own relay with a throwaway config and data folder):

```bash
node --test test/relay.test.mjs
```

## Settings (`config.json`)

| Setting | What |
|---|---|
| `port`, `host` | Where it listens. Behind nginx on the same machine: `127.0.0.1` and the port in nginx's `proxy_pass` (8790 in `deploy/nginx-site.conf`) |
| `dataDir` | Where the database (`spottisphone.db`) and the audio (`audio/<id>.wav`) go, and signed firmware (`firmware/`) |
| `timeZone` | For the times on the status page and debug view, e.g. `Europe/London` (default) |
| `adminPassword` | The status page's password (user `admin`). The status page plays every message, so treat it like the messages themselves |
| `debugUsers` | Logins for the debug view only: `{"name": "password"}`. No audio, no status page |
| `settings.poll` | Seconds between a phone's check-ins (30) |
| `settings.retention_days` | How far back a phone that joins or rejoins is offered messages (30). Messages aren't deleted |
| `settings.quiet_start`, `quiet_end` | Quiet hours, 0–23 in the phones' local time (equal means none): no bell for new messages, the light dimmed |
| `delete_after_days` | Optional. Above 0, messages that arrived longer ago than this are deleted, audio and all. Off by default |
| `phones` | `{id, name, key}` for each phone. `name` is what the others announce. Keys: 64 hex characters, made by `tools/add-phone.mjs` |

The relay reads its config when it starts: restart it after a change.

## Pages

- **Status page** (`/`, login `admin` and `adminPassword`): each phone's last check-in, firmware, uptime, Wi-Fi and anything waiting to send; Wi-Fi outages; every message with a player.
- **Debug view** (`/debug`, a `debugUsers` login or admin): for someone helping to look after the network, without the audio. For each phone: its last 60 requests and the relay's answers (status, size, time taken, the phone's uptime and signal), how far behind it is, restarts, outages, and whether it's held for being stuck on a message, with a button to release it. Also the relay's own log (the last 2,000 lines), refused requests from unknown or misconfigured phones, the latest messages (times and sizes only), and the program's SHA-256. `/debug?phone=p02` shows one phone; `/debug.json` gives the same as JSON. Requests and the log are kept in memory since the relay last started; the system journal has the full log.

## Updating

Copy the new `server.mjs` over the old one and restart the service. The phones retry by themselves, so a restart costs nothing but a missed check-in. Keep the previous copy until you've seen every phone check in again.
