# Setting up the relay server

This page sets up the relay on a small Ubuntu server, from a fresh machine to a working HTTPS address that phones can use. It takes an afternoon or an evening.

Throughout, replace `relay.example.org` with your own name and `203.0.113.10` with your server's address. Commands marked "on your computer" run in this repository's `open/` folder; the rest run on the server.

What the relay is and does: [how-it-works.md](how-it-works.md). The program itself: [the server README](../server/README.md). The protocol: [protocol.md](protocol.md).

## The layout

| Part | Where | Owner and mode |
|---|---|---|
| Account | system user `spottisphone`, no login, no home | |
| Node 22 | `/opt/spottisphone/node/` (its own copy, checksum-verified) | root, read-only to the relay |
| Program | `/opt/spottisphone/app/server.mjs`, plus `tools/add-phone.mjs` | `root:root` 644 |
| Config | `/opt/spottisphone/app/config.json`: every phone's key and the passwords | `root:spottisphone` 640 |
| Data | `/opt/spottisphone/data/`: `spottisphone.db`, `audio/`, `firmware/` | `spottisphone:spottisphone` 750 |
| Service | `/etc/systemd/system/spottisphone.service`, from `server/deploy/` | |
| Web front | nginx with a Let's Encrypt certificate, from `server/deploy/nginx-site.conf` | |

The relay listens on 127.0.0.1 only. nginx in front of it does HTTPS. The relay can read its config but not change it, and can write nothing but its data folder.

## Choose a server

**Use a server of its own.** The relay holds every family voice (as plain audio files) and every phone's key. A break-in through any other service on the same machine (a web app, a game server, a shared login) could reach them, and the relay's own sandbox does nothing to stop that. A small server costs a few pounds or euros a month; that's the price of keeping the voices apart.

The smallest virtual server from any hosting company is plenty: 1 vCPU, 1 GB of memory, 10 GB or more of disk, a public IPv4 address, and Ubuntu 24.04 LTS. A message takes about 0.5 MB on average (a full 2 minutes is 3.8 MB), so 20 messages a day is roughly 4 GB a year. Nothing is deleted by default, so choose a disk with room, or plan to grow it.

A machine at home works too, but needs a fixed address or dynamic DNS and port forwarding, and is down whenever your broadband is. A rented server is simpler.

Turn on two-factor login for your hosting account and your domain registrar now. Whoever controls either one controls where the phones send their voices.

## 1. Point a name at the server

At your domain's DNS provider, add an **A record**:

```
relay.example.org.  300  IN  A  203.0.113.10
```

- A short time-to-live (300 s) makes mistakes quick to fix. You can raise it later.
- **Only an A record.** The supplied nginx site listens on IPv4. If you add an AAAA (IPv6) record, also add `listen [::]:80;` and `listen [::]:443 ssl;` to the site, or the certificate check may fail.
- **No proxy or CDN** in front (for example a provider's "proxied" or orange-cloud setting). The phones trust only Let's Encrypt's root certificates, so the certificate they see must be the one on your server.
- **Create the record before any phone looks the name up.** Home routers can cache a "no such name" answer for hours.

Check it from your computer:

```bash
dig +short relay.example.org
```

## 2. Secure the basics

Log in with your SSH key, then bring the system up to date and turn on automatic security updates:

```bash
sudo apt update && sudo apt upgrade -y
sudo apt install -y nginx certbot ufw unattended-upgrades rsync
sudo dpkg-reconfigure -plow unattended-upgrades
```

**SSH keys only.** Once your key login works, turn password logins off:

```bash
echo 'PasswordAuthentication no' | sudo tee /etc/ssh/sshd_config.d/10-no-passwords.conf
sudo systemctl reload ssh
```

**Firewall: only SSH (22), HTTP (80) and HTTPS (443).** Allow SSH first, so you don't lock yourself out:

```bash
sudo ufw default deny incoming
sudo ufw default allow outgoing
sudo ufw allow OpenSSH
sudo ufw allow 80/tcp
sudo ufw allow 443/tcp
sudo ufw enable
sudo ufw status
```

Port 80 is needed for certificate renewals and redirects everything else to HTTPS. If your host has its own firewall in its control panel, set the same three ports there too.

## 3. Make the account and folders

```bash
sudo useradd --system --user-group --no-create-home --home-dir /nonexistent --shell /usr/sbin/nologin spottisphone
sudo mkdir -p /opt/spottisphone/app/tools /opt/spottisphone/data /opt/spottisphone/node
sudo chown root:root /opt/spottisphone /opt/spottisphone/app /opt/spottisphone/app/tools /opt/spottisphone/node
sudo chown spottisphone:spottisphone /opt/spottisphone/data
sudo chmod 750 /opt/spottisphone/data
```

## 4. Install Node 22

The relay needs Node 22 (22.13 or newer, where the built-in SQLite module works without a flag) and nothing else. It gets its own copy, so system updates can't change it under the relay.

Find the newest 22.x release at `https://nodejs.org/dist/latest-v22.x/`, then download it with its checksum file and check it:

```bash
cd /tmp
NODE=v22.22.0      # the newest 22.x release
ARCH=linux-x64     # linux-arm64 on an Arm server
curl -fsSLO "https://nodejs.org/dist/$NODE/node-$NODE-$ARCH.tar.xz"
curl -fsSLO "https://nodejs.org/dist/$NODE/SHASUMS256.txt"
grep " node-$NODE-$ARCH.tar.xz\$" SHASUMS256.txt | sha256sum -c -
```

It must say `OK`. If it doesn't, stop and download again. (For more assurance, also check the signature on `SHASUMS256.txt` against the Node.js release keys, as described in the Node.js README under "Verifying binaries".)

Unpack it, owned by root:

```bash
sudo tar -xJf "node-$NODE-$ARCH.tar.xz" -C /opt/spottisphone/node --strip-components=1 --no-same-owner
/opt/spottisphone/node/bin/node --version
rm "node-$NODE-$ARCH.tar.xz" SHASUMS256.txt
```

## 5. Install the program and its config

On your computer, copy the files up:

```bash
scp server/server.mjs server/tools/add-phone.mjs server/config.example.json \
    server/deploy/spottisphone.service server/deploy/nginx-site.conf \
    you@relay.example.org:/tmp/
```

On the server:

```bash
sudo install -o root -g root -m 644 /tmp/server.mjs /opt/spottisphone/app/server.mjs
sudo install -o root -g root -m 644 /tmp/add-phone.mjs /opt/spottisphone/app/tools/add-phone.mjs
sudo install -o root -g spottisphone -m 640 /tmp/config.example.json /opt/spottisphone/app/config.json
```

Make two long random passwords:

```bash
openssl rand -base64 24
openssl rand -base64 24
```

Then edit the config with `sudo nano /opt/spottisphone/app/config.json` so it looks like this, with your passwords and an empty phone list (`add-phone.mjs` fills it in later):

```json
{
  "port": 8790,
  "host": "127.0.0.1",
  "dataDir": "/opt/spottisphone/data",
  "timeZone": "Europe/London",
  "adminPassword": "<first password>",
  "debugUsers": { "helper": "<second password>" },
  "settings": { "poll": 30, "retention_days": 30, "quiet_start": 22, "quiet_end": 7 },
  "phones": []
}
```

Two settings must match the other files:

- **`port`** must be the port in the nginx site's `proxy_pass` line (8790 in the supplied file). Change one or the other.
- **`dataDir`** must be the absolute path `/opt/spottisphone/data`. The service may only write there; a relative path would point inside `app/`, which is read-only to it, and the relay wouldn't start.

Check the file is still valid JSON, and its permissions:

```bash
sudo /opt/spottisphone/node/bin/node -e 'JSON.parse(require("fs").readFileSync("/opt/spottisphone/app/config.json", "utf8")); console.log("valid")'
ls -l /opt/spottisphone/app/config.json    # -rw-r----- root spottisphone
```

### The config, key by key

| Key | Default | What it does |
|---|---|---|
| `port`, `host` | 8790, `0.0.0.0` | Where the relay listens. Behind nginx: `127.0.0.1` and the port in `proxy_pass` |
| `dataDir` | `data` next to `server.mjs` | The database, audio and firmware folder |
| `timeZone` | `Europe/London` | Time zone (an IANA name such as `Europe/Paris`) for times on the status page and debug view. The phones use their own |
| `adminPassword` | none | The status page's password, user `admin`. Gives every message's audio, and the debug view. **Empty means no login at all** |
| `debugUsers` | none | Logins for the debug view only, as `{"name": "password"}`: phones, requests, the log and holds, no audio. The name `admin` isn't allowed here |
| `settings.poll` | 30 | Seconds between each phone's check-ins (the phone accepts 10 to 3600) |
| `settings.retention_days` | 30 | How far back a phone that joins or catches up is offered messages. It doesn't delete anything |
| `settings.quiet_start`, `quiet_end` | 22, 7 | Quiet hours, whole hours 0–23 in each phone's local time. Equal values mean none |
| `delete_after_days` | 0 | Above 0, the relay deletes messages (record and audio) that arrived more than this many days ago, hourly. 0 keeps everything |
| `phones` | | `[{"id", "name", "key"}]`: each phone's id, household name and 64-hex-character key. Use `tools/add-phone.mjs` ([adding-a-phone.md](adding-a-phone.md)) |

The relay reads its config only when it starts. Restart it after every change.

### The two passwords

- **`adminPassword`** (user `admin`) opens the status page, which plays every message, and the debug view. Give it only to people you'd give everything to: you, and perhaps a household without a phone that listens there.
- **`debugUsers`** are for whoever helps you look after the network. The debug view shows each phone's recent requests, Wi-Fi details, outages and the relay's log, and can release a held phone, but plays no audio. See [debugging.md](debugging.md).

If neither is set, both pages are open to anyone who finds the address. There's no lockout after wrong guesses, so make both long and random. They travel over HTTPS as ordinary browser logins.

## 6. Start the service

```bash
sudo install -o root -g root -m 644 /tmp/spottisphone.service /etc/systemd/system/spottisphone.service
sudo systemctl daemon-reload
sudo systemctl enable --now spottisphone
systemctl status spottisphone --no-pager
journalctl -u spottisphone -n 20 --no-pager
```

The log's first line names the address, the data folder and the phones. Check it answers locally (401 means "password needed", which is right):

```bash
curl -s -o /dev/null -w '%{http_code}\n' http://127.0.0.1:8790/
```

What the unit does: it runs `server.mjs` with the relay's own Node as the `spottisphone` user, restarts it if it fails, and boxes it in: `ProtectSystem=strict` makes the whole system read-only to it except `ReadWritePaths=/opt/spottisphone/data`, `ProtectHome` hides home folders, `PrivateTmp` gives it its own `/tmp`, and `NoNewPrivileges` stops it gaining any. Node's `--no-warnings` hides the notice that the built-in SQLite module is still marked experimental.

## 7. HTTPS with nginx and Let's Encrypt

The full site file refers to a certificate that doesn't exist yet, so get the certificate first with a small temporary site that only answers the certificate check:

```bash
sudo mkdir -p /var/www/spottisphone-acme
sudo tee /etc/nginx/sites-available/relay-acme >/dev/null <<'EOF'
server {
    listen 80;
    server_name relay.example.org;
    location ^~ /.well-known/acme-challenge/ { root /var/www/spottisphone-acme; }
}
EOF
sudo ln -s /etc/nginx/sites-available/relay-acme /etc/nginx/sites-enabled/relay-acme
sudo rm -f /etc/nginx/sites-enabled/default
sudo nginx -t && sudo systemctl reload nginx
sudo certbot certonly --webroot -w /var/www/spottisphone-acme -d relay.example.org
```

certbot asks for an email address (for expiry warnings) and to accept Let's Encrypt's terms. Then swap the temporary site for the real one:

```bash
sudo rm /etc/nginx/sites-enabled/relay-acme /etc/nginx/sites-available/relay-acme
sudo cp /tmp/nginx-site.conf /etc/nginx/sites-available/relay.example.org
sudo nano /etc/nginx/sites-available/relay.example.org    # your name in place of relay.example.org, four times
sudo ln -s /etc/nginx/sites-available/relay.example.org /etc/nginx/sites-enabled/
sudo nginx -t && sudo systemctl reload nginx
```

The site redirects plain HTTP to HTTPS (except the certificate check), allows uploads up to 8 MB (a 2-minute message is about 3.8 MB), passes the phone's address to the relay in `X-Real-IP`, and passes every request path through unchanged. Don't add a path to `proxy_pass`: the phones sign the exact path, and a rewritten one fails the signature.

**Renewals.** Ubuntu's certbot package renews certificates by itself (`certbot.timer`), using the same webroot. Make nginx reload after each renewal, and try a renewal:

```bash
printf '#!/bin/sh\nsystemctl reload nginx\n' | sudo tee /etc/letsencrypt/renewal-hooks/deploy/reload-nginx >/dev/null
sudo chmod 755 /etc/letsencrypt/renewal-hooks/deploy/reload-nginx
sudo certbot renew --dry-run
systemctl list-timers certbot.timer --no-pager
```

Keep the certificate from Let's Encrypt. The phones have Let's Encrypt's two root certificates (ISRG Root X1 and X2) built in and trust nothing else, so a certificate from another authority would cut them off.

## 8. Check it from outside

On your computer:

```bash
curl -sI https://relay.example.org/ | head -1           # HTTP/1.1 401 Unauthorized
curl -s https://relay.example.org/v1/senders; echo      # {"error":"unknown phone"}
curl -sI http://relay.example.org/ | head -1            # HTTP/1.1 301 Moved Permanently
```

Then open `https://relay.example.org/` in a browser and log in as `admin` with `adminPassword`. The status page says "0 phones" until you add some ([adding-a-phone.md](adding-a-phone.md)). The debug view is at `https://relay.example.org/debug`.

On the server, check that only nginx and SSH face the outside, and the relay listens on 127.0.0.1 only:

```bash
sudo ss -tlnp
```

## Backups

**Nothing is deleted by default,** so the relay's data folder is the family's voice archive. Keep a copy somewhere else, and test a restore once a year.

What to keep: `data/spottisphone.db` (the messages' records), `data/audio/` (one WAV per message), `data/firmware/` (signed builds and offers) and `app/config.json` (the phones' keys and the passwords). A backup holds every voice and every key in plain form, so keep it private: root-only on the server, and on an encrypted disk at home.

This script makes a consistent copy on the server every night. It stops the relay for a moment while it copies the database (the phones simply retry), then copies any new audio, which is written once and never changed. Save it as `/usr/local/sbin/spottisphone-backup`:

```bash
#!/bin/sh
# Spottisphone relay: a consistent copy of the data and config in /var/backups/spottisphone (root only).
set -eu
umask 077
dest=/var/backups/spottisphone
mkdir -p "$dest/audio" "$dest/firmware"
systemctl stop spottisphone
trap 'systemctl start spottisphone' EXIT
cp /opt/spottisphone/data/spottisphone.db "$dest/spottisphone.db"
cp /opt/spottisphone/app/config.json "$dest/config.json"
systemctl start spottisphone
trap - EXIT
rsync -a /opt/spottisphone/data/audio/ "$dest/audio/"
if [ -d /opt/spottisphone/data/firmware ]; then rsync -a /opt/spottisphone/data/firmware/ "$dest/firmware/"; fi
```

```bash
sudo chmod 700 /usr/local/sbin/spottisphone-backup
sudo /usr/local/sbin/spottisphone-backup
echo '17 3 * * * root /usr/local/sbin/spottisphone-backup' | sudo tee /etc/cron.d/spottisphone-backup
```

Then copy it **off the server** regularly, from your own computer or a home NAS, with an account that can read the folder:

```bash
rsync -a root@relay.example.org:/var/backups/spottisphone/ ~/spottisphone-backup/
```

A restart clears the relay's in-memory records (stuck-phone holds and the debug view's request history), which is harmless.

**Restoring,** on the same or a new server: set the server up as in steps 2 to 7, stop the relay, put `spottisphone.db`, `audio/` and `firmware/` back in `/opt/spottisphone/data/` (owned by `spottisphone`), and `config.json` in `/opt/spottisphone/app/` (`root:spottisphone` 640), then start it and check the status page.

## Updating the program

Take a backup first. Then, on your computer:

```bash
scp server/server.mjs you@relay.example.org:/tmp/
```

On the server:

```bash
sudo cp -p /opt/spottisphone/app/server.mjs /opt/spottisphone/app/server.mjs.old
sudo install -o root -g root -m 644 /tmp/server.mjs /opt/spottisphone/app/server.mjs
sudo systemctl restart spottisphone
journalctl -u spottisphone -n 20 --no-pager
```

The phones retry by themselves, so a restart costs nothing but a few seconds. Within a minute every phone should show a fresh check-in on the status page. To go back, copy `server.mjs.old` into place and restart. A newer program may add columns or tables to the database on its first start; old phones keep working.

**Updating Node:** download and check the new 22.x release as in step 4, unpack it into a new folder such as `/opt/spottisphone/node-new`, swap the folders, and restart.

## Moving to another server

The phones only know the name, so moving is invisible to them:

1. A day before, lower the A record's time-to-live to 300 s.
2. Set up the new server as in sections 2 to 6 of this page. For HTTPS (section 7), either copy `/etc/letsencrypt/` across from the old server, or get a new certificate once the name points at the new server.
3. Stop the old relay, take a final backup, restore it on the new server, and change the A record to the new address.
4. Watch the status page: phones move over as their DNS answers expire.

Each phone also keeps the last address that worked, and uses it only when a name lookup fails. Because the phone checks the certificate's name, an old address that no longer serves your relay simply fails, and the phone keeps trying the name.

## Day-to-day commands

| Task | Command |
|---|---|
| Is it running? | `systemctl status spottisphone` |
| Its log | `journalctl -u spottisphone -f` (or `-n 100`) |
| Restart (after a config change) | `sudo systemctl restart spottisphone` |
| Add a phone | `sudo /opt/spottisphone/node/bin/node /opt/spottisphone/app/tools/add-phone.mjs /opt/spottisphone/app/config.json p05 "Household E" --url https://relay.example.org` |
| List the phones | `sudo /opt/spottisphone/node/bin/node /opt/spottisphone/app/tools/add-phone.mjs /opt/spottisphone/app/config.json --list` |
| Free a held phone | the debug view's release button, or restart the relay |
| Disk space | `df -h /` and `sudo du -sh /opt/spottisphone/data` |
| Certificate | `sudo certbot certificates` |
