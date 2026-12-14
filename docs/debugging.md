# Debugging

What to look at when a phone misbehaves, and how to let someone help without giving them the whole server.

## Where to look first

| Question | Where |
|---|---|
| Is the phone reaching the relay? When did it last check in? | The relay's [debug view](#the-debug-view) or status page |
| What did the phone ask for, and what did the relay answer? | The debug view, the phone's request list |
| Why did the relay refuse it? | The debug view: refused requests show under the phone they claim to be, with the reason (`unknown phone`, `signature`, `clock`) |
| Has the relay itself had problems? | The relay's log: the debug view, or `journalctl -u spottisphone` on the server |
| What is the phone doing inside? | On the bench: its web page and log (`/log`) or the USB serial log. In household mode only USB serial works |

## The debug view

`https://relay.example.org/debug`, with a login from `debugUsers` in the relay's config (or the admin login). It has no audio and no way to change settings, so it's safe to give to whoever helps look after the network. Add a login to the config and restart the relay:

```json
"debugUsers": { "helper": "a long random password" }
```

For each phone it shows:

- its last check-in, firmware, uptime, Wi-Fi network, channel and signal, address, and how many of its own messages are waiting to go;
- **how far behind it is**: the newest message it says it has, against the newest on the relay;
- its **last 60 requests** with the relay's answers (status, bytes, time taken), and the uptime and signal it reported with each. A check-in that brings messages is followed by a fetch of each one;
- **restarts** the relay has seen (the phone's uptime going down) and Wi-Fi outages (the relay's own record of a gap of more than 3 minutes, and what the phone reports about its Wi-Fi once it's back);
- whether it's **held** (below), with a button to release it.

Below that are requests from unknown phones, the relay's log (newest first; `?phone=p02` keeps only lines mentioning that phone), and the latest messages with their recording and arrival times. `/debug.json` gives the same as JSON, for scripts.

The request lists and the log start afresh when the relay restarts. The system journal keeps the full log.

## Common problems

**The phone fetches the same message over and over.** The phone can't save it (its storage is full or failing, or it loses power while saving), so it never moves past it. Each try downloads the whole message (up to about 4 MB). After 5 fetches without moving on, the relay holds the phone: it's offered no messages for 2 hours, or until it restarts, then it gets 5 more tries. Its check-ins still get the settings and any firmware update, so a fix can reach it. The debug view shows "Held since…". Unplugging the phone and plugging it back in releases it (the relay sees the uptime go down), and so does the release button. If it gets held again straight away, the fault is in the phone.

**`clock` refusals.** The phone's time is more than 10 minutes from the relay's. A phone sets its clock from the relay's replies and from NTP; a phone that has just started may send one or two refused requests before its clock is set. If it keeps happening, check the relay server's own clock.

**`signature` refusals.** The phone's key doesn't match the relay's config for that phone id: the key was mistyped, the config was changed without restarting the relay, or the phone has another phone's id. Set the key again on the phone (bench mode) or with `tools/add-phone.mjs` make a new one.

**`unknown phone`.** The id isn't in the relay's config, or the relay hasn't been restarted since it was added.

**The phone has gone quiet.** The debug view shows when it last checked in, and the outages table shows gaps. A phone that comes back reports why it was offline (network not found, password rejected, connection dropped, and so on) and how strong the network looked. Nothing reaching the relay at all usually means power, the household's Wi-Fi, or the household's internet.

**A message has a strange date.** A phone that records before its clock is set stamps a time in the 1970s. The relay counts such a message from its arrival instead, so it still reaches the other phones; the debug view marks it "clock not set".

## Testing without phones

`server/tools/fake-phone.mjs` signs requests exactly as a phone does. Against a relay on your own computer:

```bash
cd server
node tools/fake-phone.mjs --config config.json --id p01 send --secs 5
node tools/fake-phone.mjs --config config.json --id p02 loop --every 10
node tools/fake-phone.mjs --config config.json --id p02 loop --every 10 --stuck
```

`loop` behaves like a phone: it checks in, then fetches each new message. With `--stuck` it never moves past the first one, so you can watch the hold happen on the debug view. `--up` sets the uptime it reports; a lower one than last time looks like a restart. The tests in `server/test/` use the same fake phone:

```bash
node --test test/relay.test.mjs
```

Don't point a fake phone at a real relay with a real phone's id and key: its messages reach every household like any other.

## Letting a helper reach the relay's server

The debug view covers most things. If the relay itself stops, though, the debug view stops with it, and a helper needs to see why and restart it. `server/deploy/helper-ssh/` gives a helper an SSH login that can do only that:

- `ssh helper@server status`: is it running, since when, memory, restarts, disk space;
- `ssh helper@server logs 200 p02`: the relay's log (optionally only lines with a word);
- `ssh helper@server since 2026-12-09T18:00 p02`: the log since a time;
- `ssh helper@server restart`: restart the relay;
- `ssh helper@server config`: the settings and phones, with keys and passwords hidden;
- `ssh helper@server version`: the running program's SHA-256, to compare with the repository.

There is no shell, no file access and no port forwarding. That matters most if the relay shares its server with anything else. To set it up, as root on the server (the helper sends you their **public** key, the `.pub` file):

```bash
install -o root -g root -m 755 spottisphone-helper /usr/local/bin/spottisphone-helper
install -o root -g root -m 755 spottisphone-admin /usr/local/sbin/spottisphone-admin
useradd --create-home --shell /bin/bash --comment "Spottisphone helper" helper
install -d -o root -g root -m 755 /home/helper/.ssh
echo 'restrict,command="/usr/local/bin/spottisphone-helper" ssh-ed25519 AAAA...their key... helper' > /home/helper/.ssh/authorized_keys
chown root:root /home/helper/.ssh/authorized_keys && chmod 644 /home/helper/.ssh/authorized_keys
echo 'helper ALL=(root) NOPASSWD: /usr/local/sbin/spottisphone-admin' > /tmp/spot-sudo
visudo -cf /tmp/spot-sudo && install -o root -g root -m 440 /tmp/spot-sudo /etc/sudoers.d/spottisphone-helper
```

`useradd` leaves the account's password locked, so only the key works. `restrict` turns off the terminal and all forwarding, and `command=` means whatever the helper types runs the helper script instead. The script allows only the commands above, and `spottisphone-admin` checks every argument again before it runs as root. Every use is in the system's auth log. Check it works before you send the helper their instructions:

```bash
sudo -u helper env SSH_ORIGINAL_COMMAND="status" /usr/local/bin/spottisphone-helper
```

To take the access away, delete the line in `authorized_keys` (or the account) and the sudoers file.

## On the phone

On the bench (your own Wi-Fi), the phone's web page has a log, test buttons, the family list and the message list; USB serial at 115200 baud gives the same log and single-letter commands (see [the firmware README](../firmware/spottisphone/README.md)). In household mode the phone runs no web page on the household's Wi-Fi, so remotely you only have what it sends the relay: its check-ins, the uptime, signal and network details with each, and its outage reports. Switching it back to bench mode needs USB serial, so the case has to be opened.
