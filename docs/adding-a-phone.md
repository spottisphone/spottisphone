# Adding a phone

This page connects a built phone to your relay and gives it its place in the family. Do it with the phone in bench mode on your own Wi-Fi, before it's switched to household mode. It takes about 15 minutes per phone.

You need: the relay running ([relay-server-setup.md](relay-server-setup.md)); the phone flashed, on your Wi-Fi and reachable at `http://spottisphone-0N.local/` ([the firmware README](../firmware/spottisphone/README.md)); and the bench login from the phone's `config.h` (`BENCH_WEB_USER` and `BENCH_WEB_PASS`).

## What identifies a phone

| | Set where | Example |
|---|---|---|
| **Phone number** N, 1 to 9 | compiled in: `-DPHONE=N` | 3 |
| Network name, setup network, update target | follow from N | `spottisphone-03.local`, `Spottisphone-03`, `P3` |
| **Relay id** | the relay's config, and on the phone | `p03` |
| **Household name** | the relay's config, and every phone's family list | Household C |
| **Key**: 32 random bytes, as 64 hex characters | the relay's config, and on the phone | made by `add-phone.mjs` |

The relay id can be anything short (up to 16 letters, digits, `-` or `_`), but matching it to the phone number (`p03` for phone 3) keeps things simple. Each phone has its own key: it signs every request the phone makes, and removing it from the relay's config cuts that phone off.

## 1. Make the phone's key and add it to the relay

On the server:

```bash
sudo /opt/spottisphone/node/bin/node /opt/spottisphone/app/tools/add-phone.mjs \
    /opt/spottisphone/app/config.json p03 "Household C" --url https://relay.example.org
```

The tool:

- makes a new random 32-byte key;
- adds `{"id": "p03", "name": "Household C", "key": "..."}` to the config's `phones`, refusing an id or household name that's already there;
- keeps the old config as `config.json.bak`, with the same owner and permissions (so it stays `root:spottisphone` 640);
- prints the phone's settings (url, id, key) and a ready-made command to put them on the phone.

`--ip 203.0.113.10` adds the relay's address to that command as a fallback (see below). `--list` lists the phones already in the config.

The key is printed once. It goes on the phone and nowhere else: not in a chat, an email, a ticket or a repository. If you lose it before it's on the phone, remove the entry and run the tool again.

**The household name** is what the other phones announce ("From Household C") and how they find this household's ringtone and light. It must match the name in every phone's family list (step 5), letter case aside, and be at most 23 characters. Each message keeps the name its phone had when it was uploaded.

Without the tool, the same by hand: make a key with `openssl rand -hex 32`, add the entry to `phones` with `sudo nano`, and check the file's permissions afterwards (`root:spottisphone` 640).

## 2. Restart the relay

The relay reads its config only when it starts:

```bash
sudo systemctl restart spottisphone
journalctl -u spottisphone -n 5 --no-pager
```

The first log line lists the phones, now including `p03 = Household C`.

## 3. Put the relay's details on the phone

On a computer on the same Wi-Fi as the phone, run the command the tool printed. It looks like this (`curl -u admin` asks for the bench password):

```bash
curl -u admin -X POST http://spottisphone-03.local/server \
  --data-urlencode url=https://relay.example.org \
  --data-urlencode id=p03 \
  --data-urlencode key=<the 64 hex characters>
```

The phone replies `Server set: https://relay.example.org as p03`, and checks in within seconds. Press the up arrow afterwards and clear the line from your shell history if you like: the key is in it.

`POST /server` takes these fields, all optional, with the bench login:

| Field | What it does |
|---|---|
| `url` | The relay's address, `https://relay.example.org`. A port is allowed (`https://host:8443`). Household mode accepts only `https://` |
| `id` | The phone's relay id |
| `key` | Its key, exactly 64 hex characters. Left as it is if not given |
| `ip` | A fallback address for the relay, used only when the name can't be looked up. The phone also remembers the last address that worked by itself. An empty or invalid `ip` clears it |
| `reset=1` | Starts again from the relay's first message: the phone fetches the last `retention_days` of messages again. **It also empties the outbox,** so unsent recordings on the phone are never sent |
| `forget=1` | Forgets every relay setting on the phone |

The fallback address matters little: the certificate check still uses the name, so a stale address just fails, safely.

Check the phone's side at `http://spottisphone-03.local/status`: its `server` block shows `url`, `id`, whether a `key` is set, `ok` (seconds since the last good check-in, −1 for never), `err` (the last problem, in words), `outbox`, `after` (the last relay message it has) and `poll`.

## 4. Check it on the relay

Open the status page, `https://relay.example.org/`. Within a minute `p03` shows a check-in, its firmware version, uptime and Wi-Fi signal. If it doesn't, the debug view (`/debug?phone=p03`) shows whether its requests arrive and why any were refused (`unknown phone`, `signature`, `clock`). See [debugging.md](debugging.md).

A new phone fetches the messages the relay received in the last `retention_days` (30 by default), all marked new, so its light will show them and its bell may ring.

## 5. The family list

Each phone has its own copy of the family list: six slots, each with a name, a ringtone, a light colour and a flash pattern. Every phone in the network needs the same list, with names that match the relay's household names. A sender whose name isn't in a phone's list rings `A`, shows a warm orange pulse, and is announced "From someone".

Set it on the phone's web page, **Family: who is it from?** card, or in one go with `POST /senders`, fields numbered by slot from 0 to 5:

| Field | Meaning | Rules |
|---|---|---|
| `n0` to `n5` | name | must match the relay's household name; unique; up to 23 characters |
| `r0` to `r5` | ringtone | `A` (the bell's best sound), `B` (its second), `.` (a rest); up to 15 letters, at least one `A` or `B` |
| `c0` to `c5` | light colour | hex RGB, such as `00ff00` (`#` optional) |
| `p0` to `p5` | flash pattern | 0 steady, 1 slow pulse, 2 one blink, 3 two blinks, 4 three blinks, 5 flicker |

```bash
curl -X POST http://spottisphone-03.local/senders \
  --data-urlencode 'n0=Household A' -d r0=A    -d c0=00ff00 -d p0=1 \
  --data-urlencode 'n1=Household B' -d r1=AA   -d c1=00ffff -d p1=2 \
  --data-urlencode 'n2=Household C' -d r2=AAA  -d c2=ff00ff -d p2=3 \
  --data-urlencode 'n3=Household D' -d r3=A.AA -d c3=ffffff -d p3=4
```

Fields you leave out keep their values; unused slots keep placeholder names ("Sender 5"). Run the same command on every phone. `GET /senders` shows the list as JSON. On a phone whose second gong is muted, stick to `A` and rests.

## 6. Whose phone this is

Tell the phone which slot is its own household, so its own messages never light it up or ring it, and are announced "Your message". On the web page, **This phone** card, choose "This phone belongs to", then Save. Or:

```bash
curl -X POST http://spottisphone-03.local/phone -d me=2
```

`me` is the slot number (0 to 5), or −1 for nobody. The default comes from `DEFAULT_ME` in `config.h`.

## 7. Name clips

Each slot has a name clip, `from0` to `from5` ("From Household A"), plus `from_other` ("From someone") and `you` ("Your message"). After naming the households, record the clips and upload them to every phone, as in [build-your-own-network.md, step 8](build-your-own-network.md#8-record-the-spoken-prompts). A message from a household with no clip yet is announced by the "ding-dong" alone. After renaming a slot, record its clip again.

## 8. A message each way

Record a message on the new phone and check it reaches another phone, and the other way round. Once households have phones, every test message rings in every home and stays on the relay, so test before the network is live, or warn the others first.

Then the phone is ready for household mode: [household-setup.md](household-setup.md).

## Removing or replacing a phone

**A phone that's lost, stolen, given away or retired:** remove its entry from the relay's `phones` and restart the relay. From then on every request it makes is refused (`unknown phone`). Its saved Wi-Fi password and its key stay readable in its flash, so tell the household it may want to change its Wi-Fi password, and erase the phone's flash over USB before it goes anywhere else.

**A replacement phone for the same household:** give it a new id and key with `add-phone.mjs` (the tool refuses a household name that's already listed, so remove the old entry first, or add the new one by hand), set it up as above, and remove the old phone's entry. Messages already on the relay keep their sender's name.

**Renaming a household:** change its `name` in the relay's config and restart, change the name in every phone's family list, and record its name clip again. Messages uploaded before the change keep the old name, so on the phones they're announced "From someone" unless a slot still has the old name.
