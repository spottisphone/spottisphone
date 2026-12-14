# The relay protocol, v1

This is the exact contract between a phone and the relay: how requests are signed, every header, every endpoint, and the rules each side follows. It's taken from the relay (`server/server.mjs`) and the phone's relay client (`firmware/spottisphone/spottisphone.ino`, around `srvSign`, `srvSend` and `srvCheckIn`). Where this page and the code disagree, the code is right; please report it.

Phones in the field can never learn new calls, so **v1 is frozen**. New features add optional fields that old phones ignore, or come as `/v2/` beside `/v1/`.

## Overview

| Call | Purpose |
|---|---|
| `POST /v1/messages` | Upload one recording |
| `GET /v1/messages?after=<id>` | The check-in: newer messages, the settings, any firmware offer |
| `GET /v1/messages/<id>` | One message's audio |
| `GET /v1/firmware/<target>-<version>.bin` | A firmware build on offer |
| `GET /v1/senders` | The households, by name |

Every call is made by the phone, to one base URL such as `https://relay.example.org`. The relay never contacts a phone.

## Transport

- **HTTPS.** Phones check the certificate and host name against Let's Encrypt's ISRG Root X1 and X2, which are built into the firmware. In household mode a phone refuses `http://` relays, because the signature doesn't cover the body. Bench mode also allows plain HTTP, for testing on your own network.
- **HTTP/1.1, one request per connection** (`Connection: close`).
- **Replies must carry `Content-Length`.** The phone doesn't decode chunked transfer encoding or compressed bodies.
- **The request path must reach the relay unchanged.** It's part of the signature. A proxy may not add or remove a prefix, or re-encode the query.
- **Sizes.** The relay accepts upload bodies up to 6 MiB; the supplied nginx site allows 8 MB. A phone reads at most 16 KiB of a JSON reply and at most 125 s of audio from a message.
- The relay finds the phone's address in `X-Real-IP` when the request comes from a proxy on the same machine.

## Signing

Every request carries `X-Phone`, `X-Time` and `X-Sig`:

```
X-Sig = lowercase hex( HMAC-SHA256( key, METHOD "\n" PATH_AND_QUERY "\n" X-Time "\n" X-Msg-Id ) )
```

- **key:** the phone's 32-byte key. The relay's config holds it as 64 hex characters; the HMAC uses the 32 decoded bytes.
- **METHOD:** `GET` or `POST`.
- **PATH_AND_QUERY:** the request target exactly as sent, for example `/v1/messages?after=96`.
- **X-Time:** the same decimal Unix time as the `X-Time` header.
- **X-Msg-Id:** the `X-Msg-Id` header's value for an upload, otherwise the empty string. The string still has three `\n` separators, so a non-upload string ends in `\n`.
- The body is **not** signed. That's why the link must be HTTPS.

The relay looks the phone up by `X-Phone`, checks the time, recomputes the signature and compares it in constant time.

### Test vectors

Key `000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f`, `X-Time: 1765600000`:

| Request | String signed | `X-Sig` |
|---|---|---|
| `GET /v1/messages?after=0` | `GET\n/v1/messages?after=0\n1765600000\n` | `3aefc65bd9d6c00c5cab677fdde36e8ebe24c41b0cfc52f9d67d48d6ede7e88f` |
| `POST /v1/messages`, `X-Msg-Id: 17` | `POST\n/v1/messages\n1765600000\n17` | `65294c6f61089407f29a8504447cc43f84153c656011654037d4e3449b63b642` |

With `openssl`:

```bash
printf 'GET\n%s\n%s\n%s' '/v1/messages?after=0' 1765600000 '' \
  | openssl dgst -sha256 -mac HMAC -macopt hexkey:000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f -hex
```

## Request headers

| Header | Sent with | Meaning |
|---|---|---|
| `X-Phone` | every request | The phone's relay id, such as `p03` |
| `X-Time` | every request | The phone's clock, Unix seconds |
| `X-Sig` | every request | The signature above, 64 lowercase hex characters |
| `X-Msg-Id` | uploads | The phone's own number for this recording, a positive integer. Part of the signature |
| `X-Recorded` | uploads | When it was recorded, Unix seconds by the phone's clock (see "Clock rules") |
| `X-Fw` | every request | Firmware, for people: `v<version> <build date and time>`, plus ` household` in household mode. Example: `v8 Dec 20 2026 14:02:11 household` |
| `X-Fw-Target` | every request | The phone's update target, `P1` to `P9` |
| `X-Fw-Version` | every request | Its firmware version number, such as `8` |
| `X-Up` | every request | Seconds since the phone started. A lower value than last time means it restarted |
| `X-Rssi` | every request | Wi-Fi signal, dBm |
| `X-Queue` | every request | Recordings waiting to upload, including the one being sent |
| `X-Net` | every request | The phone's Wi-Fi, below |
| `Content-Type`, `Content-Length` | uploads | `audio/wav` and the body's length |

Every request also carries `Host`. The relay uses `X-Fw-Target` and `X-Fw-Version` for firmware offers; the other reporting headers are stored for the status page and debug view, and are optional to the relay.

### X-Net

Semicolon-separated `key=value` pairs:

```
ssid=<url-encoded network name>;ch=<channel>;ap=<access point MAC>;drops=<since start-up>;known=<saved networks>[;out=<start>,<secs>,<cause>,<seen>,<tries>]
```

`out` is the phone's most recent Wi-Fi outage, sent once the phone knows the outage's start time: its start (Unix seconds), how long it lasted (s), the cause, the best signal seen from a saved network during it (dBm, or 0 if none was seen) and how many joins it tried. Causes:

| Code | Meaning |
|---|---|
| `notfound` | Network not found: router off, its 2.4 GHz Wi-Fi off, or out of range |
| `password` | Password rejected, or the router still starting up |
| `security` | The router's security setting doesn't suit the phone |
| `noanswer` | The router didn't answer |
| `noaddress` | Joined, but the router gave no address |
| `dropped` | Connection dropped |
| `server` | Wi-Fi fine, relay unreachable (the phone rejoined) |
| `start` | Starting up |
| `change` | Changing network |

The relay keeps the first 300 characters of `X-Net`, and stores each outage once, keyed by phone and start time, if the start is a plausible Unix time. Phones before firmware v7 don't send `out`.

## Responses

Every reply from the phone API is JSON (`application/json`) or a file, always with `Content-Length` and:

| Header | Meaning |
|---|---|
| `X-Server-Time` | The relay's clock, Unix seconds. Sent on every reply, refusals included |

### Errors

| Status | Body | When | What the phone does |
|---|---|---|---|
| 401 | `{"error":"unknown phone"}` | No such `X-Phone` in the config, or no `X-Time` | Retries at the next interval |
| 401 | `{"error":"clock"}` | `X-Time` more than 600 s from the relay's clock | Sets its clock from `X-Server-Time`; the retry succeeds |
| 401 | `{"error":"signature"}` | `X-Sig` doesn't match | Retries |
| 400 | `{"error":"X-Msg-Id"}` | Upload without a positive integer `X-Msg-Id` | Retries (see "Phone behaviour") |
| 400 | `{"error":"expected a 16 kHz mono 16-bit WAV"}` | Upload body isn't the expected WAV | Retries |
| 404 | `{"error":"no such message"}`, `{"error":"no such firmware"}`, `{"error":"not found"}` | Unknown message, build or path | Retries at the next check-in |
| 413 | (from nginx) | Body over nginx's limit | |
| 500 | `{"error":"server error"}` | Anything unexpected, including a body over 6 MiB | Retries |

Signature checks come before routing, so an unsigned request to any `/v1/` path gets a 401.

## Clock rules

- **Requests** must be within ±600 s of the relay's clock.
- **The phone sets its clock** from `X-Server-Time` on any reply when its clock isn't set yet, or is more than 60 s out. A phone that has just started with no clock is refused once over `clock`, then succeeds. (It also uses network time servers when it can.)
- **A phone's clock counts as set** from Unix time 1,700,000,000 (November 2023). A recording made before the clock was set carries a small `X-Recorded` (seconds since the phone started).
- **The relay dates such a message from its arrival.** A message's `at` is its `X-Recorded` if that is at least 1,700,000,000 and no more than 600 s after it arrived; otherwise its arrival time. The relay still stores the value the phone sent, so a re-sent upload is still recognised.
- **`retention_days` counts from arrival,** so a badly dated message still reaches the other phones.

## POST /v1/messages

Upload one recording.

Request headers: the common ones, plus `X-Msg-Id`, `X-Recorded`, `Content-Type: audio/wav` and `Content-Length`. Body: the WAV (see "Audio format").

```
POST /v1/messages HTTP/1.1
Host: relay.example.org
X-Phone: p01
X-Time: 1765600000
X-Sig: 65294c6f...
X-Msg-Id: 17
X-Recorded: 1765599940
X-Fw: v8 Dec 20 2026 14:02:11 household
X-Fw-Target: P1
X-Fw-Version: 8
X-Up: 86400
X-Rssi: -61
X-Queue: 1
X-Net: ssid=HomeNet;ch=6;ap=AA:BB:CC:DD:EE:FF;drops=0;known=1
Content-Type: audio/wav
Content-Length: 160044
```

Response, 200:

```json
{"id": 97, "dup": false}
```

- `id` is the relay's message number. Numbers only go up, and they're shared by all phones.
- The sender's name stored with the message is the phone's household `name` from the relay's config at that moment.
- `X-Recorded` missing means "now".

**Duplicates.** A message is identified by the phone's id, its `X-Msg-Id` and its `X-Recorded`, all three. An upload matching an earlier one gets the earlier number and stores nothing:

```json
{"id": 97, "dup": true}
```

So a phone can always retry an upload it isn't sure about. The time is part of the key because a phone whose storage was wiped starts numbering again from 1.

The relay doesn't refuse short messages; the phone throws away recordings with too little speech before they're queued.

## GET /v1/messages?after=\<id\>

The check-in. `after` is the highest relay message number the phone has dealt with (0 at first).

Response, 200:

```json
{
  "now": 1765600030,
  "settings": {"poll": 30, "retention_days": 30, "quiet_start": 22, "quiet_end": 7},
  "messages": [
    {"id": 97, "from": "Household A", "phone": "p01", "at": 1765599940, "secs": 5},
    {"id": 98, "from": "Household C", "phone": "p03", "at": 1765599990, "secs": 12.4}
  ],
  "firmware": {"target": "P2", "version": 8, "size": 1364032, "sha256": "9f2c...", "sig": "3045..."}
}
```

| Field | Meaning |
|---|---|
| `now` | The relay's clock |
| `settings` | The relay's current settings (below) |
| `messages` | Up to 20 messages with `id > after` that **arrived** within the last `retention_days`, oldest first. Each has `id`, `from` (the sender's household name), `phone` (the sender's relay id), `at` (when recorded, per "Clock rules") and `secs` (length, may have a fraction) |
| `firmware` | Present only when a build is on offer for this phone (below) |

The list includes the phone's own messages. The phone skips those (matching `phone` to its own id) but still moves `after` past them. With more than 20 waiting, the phone gets the rest at its next check-ins.

The relay records each phone's `after`, for the debug view. If the phone is held (see "The stuck-phone hold"), `messages` is empty, but `settings` and `firmware` are still sent.

### Settings

| Field | Default | The phone |
|---|---|---|
| `poll` | 30 | Seconds between check-ins; accepted between 10 and 3600 |
| `quiet_start`, `quiet_end` | 22, 7 | Quiet hours, whole hours 0–23 in the phone's local time; equal means none. Values outside 0–23 are ignored. Saved, so they apply while offline |
| `retention_days` | 30 | Used by the relay only: how far back messages are offered. The phone keeps its own messages 30 days |

The relay sends every key in its config's `settings`, so new settings can be added without a protocol change. The phone ignores fields it doesn't know.

### Firmware offers

The relay reads `firmware/offers.json` in its data folder, such as `{"P2": 8}`. If the phone's `X-Fw-Target` is `P1` to `P9`, an offer exists for it, and the offered version is higher than the phone's `X-Fw-Version`, the relay sends the build's signed description, the file `firmware/<target>-<version>.json`, unchanged:

| Field | Meaning |
|---|---|
| `target` | `P1` to `P9` |
| `version` | Integer |
| `size` | The `.bin`'s length in bytes |
| `sha256` | The `.bin`'s SHA-256, lowercase hex |
| `sig` | ECDSA P-256 signature, DER, as hex, over the SHA-256 of the ASCII string `spottisphone-fw <target> <version> <size> <sha256>` |

For example, the signed string for the offer above is `spottisphone-fw P2 8 1364032 9f2c...`. The release tool makes it with `openssl dgst -sha256 -sign`. The relay can't make or change a signature; it only passes it on.

The phone installs the offer only if `target` is its own, `version` is higher than its own and hasn't failed on it before, and the signature checks against `FW_SIGNING_PUBKEY` in its running firmware. It checks the signature before downloading. See [remote-updates.md](remote-updates.md).

## GET /v1/messages/\<id\>

One message's audio, exactly as uploaded: 200, `Content-Type: audio/wav`. 404 `{"error":"no such message"}` if there's no such audio.

The phone checks the WAV header, reads at most 125 s, and stores the message compressed (IMA ADPCM) in its own storage.

## GET /v1/firmware/\<target\>-\<version\>.bin

A build, signed like every other request: 200, `Content-Type: application/octet-stream`, `Content-Length` equal to the offer's `size`. 404 `{"error":"no such firmware"}` if it isn't there. `target` is `P1` to `P9`; `version` is digits.

The phone refuses a reply whose length differs from the signed `size`, and checks the SHA-256 as it writes.

## GET /v1/senders

The households, from the relay's config:

```json
{"senders": [{"phone": "p01", "name": "Household A"}, {"phone": "p02", "name": "Household B"}]}
```

The current firmware doesn't call it; each phone keeps its own family list. It's there so a later firmware can learn new households, and their name clips, from the relay.

## The stuck-phone hold

A phone whose storage fails can download the same message over and over without saving it, costing the household's broadband up to about 4 MB a time, every 30 seconds. The relay guards against this:

- It counts a phone's downloads of the same message. If the phone has fetched it **5 times** and its check-in still hasn't moved past it, the relay offers it **no messages for 2 hours**.
- The hold ends early when the phone restarts (its `X-Up` goes down), when its `after` moves past the message, or when someone releases it on the debug view. Then it gets 5 more tries.
- Held check-ins still get `settings` and any `firmware` offer, so a fix can reach the phone.
- Holds are kept in memory: restarting the relay clears them all.

## Audio format

- **WAV, 16 kHz, mono, 16-bit signed little-endian PCM,** with the canonical 44-byte header: `RIFF`, size, `WAVEfmt `, a 16-byte `fmt ` chunk (format 1, 1 channel, 16000 Hz, 32000 bytes/s, block align 2, 16 bits), then `data` at byte 36 and its size at byte 40, then the samples.
- The relay checks `RIFF`, `WAVEfmt `, format 1, 1 channel, 16000 Hz, 16 bits and `data` at byte 36. Any other layout, including an extra chunk before `data`, is refused.
- **Length:** up to 2 minutes (3.84 MB). The length is computed as (bytes − 44) / 32000 s.
- The relay stores the file as `audio/<id>.wav`, unchanged.

## Phone behaviour

These are the client's rules, for anyone writing another client or a relay.

- **One loop, when idle.** At each interval, and only when no call, ring, test or recording is going on, the phone: looks up the relay's address; uploads everything in its outbox, oldest first; checks in; downloads each new message from another phone; and, if an offer is waiting, may install it. If the handset is lifted, the rest waits.
- **Outbox first.** If an upload fails for any reason (including a 400), the phone stops there and doesn't check in, then tries again later. So a relay that permanently refuses one phone's upload also stops that phone receiving messages. Refuse uploads only for passing reasons.
- **Downloads in order.** The phone saves `after` after each message it has dealt with. If a download fails, it stops and tries that message again at the next check-in.
- **Ringing.** After a check-in that brought new messages, outside quiet hours, the phone rings once, with the last sender's ringtone.
- **Retries.** After a failure it tries again sooner, after about 10, 20, then 40 s, capped at the poll interval. After 2 minutes of failures its light shows amber. After 15 minutes without reaching the relay it rejoins the Wi-Fi.
- **Address fallback.** The phone keeps the last address that worked (and optionally one set by hand) and uses it only when the name lookup fails. The certificate check still uses the name.
- **Unknown fields are ignored,** in the check-in reply and in `settings`.
- **What a phone accepts from the relay:** message audio (header checked, length capped), a sender name (cut to 24 characters), the settings (range-checked) and a signed firmware offer. Nothing in a reply can run code on a phone unless it's a build signed with your key.

## Not part of the protocol

The relay also serves pages for people, outside `/v1/`, with ordinary browser logins:

- `/` and `/audio/<id>.wav`: the status page and its audio, user `admin` with `adminPassword`.
- `/debug`, `/debug.json` and `POST /debug/release`: the debug view, its data as JSON, and releasing a held phone; `admin` or a `debugUsers` login. See [debugging.md](debugging.md).

These can change at any time; phones never use them.

## Testing without a phone

`server/tools/fake-phone.mjs` signs requests exactly as the firmware does:

```bash
node tools/fake-phone.mjs --url http://127.0.0.1:8790 --config config.json --id p09 checkin
node tools/fake-phone.mjs --url http://127.0.0.1:8790 --config config.json --id p09 send --secs 3
```

Run it against a test relay with its own config and data. On a real relay, a fake phone's messages reach every real phone, and its check-ins change what the status page shows for that id, so use a spare test id at most. A single signed request with `curl`:

```bash
KEY=<64 hex characters>; ID=p09; T=$(date +%s); PQ='/v1/messages?after=0'
SIG=$(printf 'GET\n%s\n%s\n' "$PQ" "$T" | openssl dgst -sha256 -mac HMAC -macopt hexkey:$KEY -hex | awk '{print $NF}')
curl -s -H "X-Phone: $ID" -H "X-Time: $T" -H "X-Sig: $SIG" "https://relay.example.org$PQ"
```
