# Security

A Spottisphone sits on other people's home networks and carries their voices. This page sets out what we protect, from whom, what the design does about it, what it doesn't do yet, and what you should do when you run a network.

## The short version

- **On a household's network, a phone in household mode listens for nothing.** It only makes outgoing HTTPS requests to your relay (plus DNS and network time). It opens no ports and asks the router for none.
- **Each phone has its own key** and signs every request. Remove a key from the relay and that phone is cut off.
- **Firmware changes only by USB, or by an update signed with your private key,** which never leaves your computer. A break-in at the relay can't take over the phones.
- **The weak point is the relay.** It holds every message as a plain audio file, every phone's key, and details of each household's network. Run it on a server of its own, look after it, and back it up.

## What we protect, and from whom

| What | Why it matters |
|---|---|
| The households' networks | A phone holds the Wi-Fi password and lives inside the network for years. It must never become a way in |
| The households' privacy at home | A phone has a microphone. It must never become a listening device |
| The messages | Family voices, kept for years |
| The phones' integrity | Only you should be able to change what a phone runs |
| The service | Messages should keep flowing through router changes and power cuts |

| Who | Could try to |
|---|---|
| Someone on a household's Wi-Fi: a guest, a lodger, a compromised smart TV or camera | Reach the phone over the local network |
| Someone in Wi-Fi range, such as a neighbour | Join the phone's setup network |
| Anyone on the internet | Attack the relay, or pose as a phone |
| Someone who breaks into the relay's server | Read the voices, send fake messages or settings, offer firmware |
| Someone who takes over your domain or DNS | Pose as the relay |
| Someone who takes a phone away | Read what's stored on it |

## What's done

### Household mode

A phone starts in **bench mode**, which is wide open on purpose: a test web page with no login on most routes (including downloading stored messages and recording through the handset), a firmware upload page, Arduino network upload, a `.local` name, and the bench passwords from `config.h`. That's fine on your bench and **never acceptable in someone else's home**.

**Household mode** is switched on as the last step before a phone leaves ([household-setup.md](household-setup.md)):

- on the household's Wi-Fi: no web server, no network upload, no mDNS announcements; nothing listens at all;
- the setup network uses the phone's own random 12-character password, made on the phone and written on its card. It offers only the Wi-Fi form, answers only devices on the setup network, opens only when the phone has no working Wi-Fi, and closes once it's back;
- the relay must be `https://`;
- firmware changes only by USB or by a signed update;
- going back to bench mode needs the serial command `B` over the board's USB port, so the case has to be opened.

### Per-phone keys and signed requests

- Each phone has its own random 32-byte key, made by `tools/add-phone.mjs` and stored only in the relay's config and on the phone.
- Every request is signed with HMAC-SHA256 over the method, path, time and message number ([protocol.md](protocol.md)). The relay refuses unknown phones, bad signatures, and clocks more than 10 minutes out, and compares signatures in constant time.
- Removing a phone's entry from the relay's config cuts it off at once.
- Uploads are idempotent, so a replayed upload can't create a duplicate message.

### HTTPS with roots built in

- The phones check the relay's certificate and name against Let's Encrypt's two root certificates (ISRG Root X1 and X2), built into the firmware. They don't carry the whole public list of certificate authorities, so a certificate from any other authority is refused.
- In household mode, plain HTTP is refused, because the request signature doesn't cover the audio.

### Hardened replies

From the relay, a phone accepts only message audio (header checked, length capped at about 2 minutes), a sender name (cut to 24 characters), the poll interval and quiet hours (range-checked), and a firmware offer that must carry your signature. JSON replies are size-capped and parsed with ArduinoJson. Nothing in a reply can run code on a phone except a build signed with your key.

### Signed updates with rollback

- Builds are signed with ECDSA P-256 on your computer. The private key never goes on the relay.
- A phone installs a build only if the signature checks against the public key in its running firmware, the build is for that phone, and the version is higher than its own. It checks the signature before downloading, and the hash while writing.
- A new version runs on trial and goes back to the previous one by itself if it crashes, can't check in, or can't join Wi-Fi.
- A build with no public key refuses every remote update.

Details: [remote-updates.md](remote-updates.md).

### The relay, boxed in

- It runs as its own system user with no login, listens on 127.0.0.1 only, with nginx in front doing HTTPS.
- systemd makes the whole system read-only to it except its data folder, hides home folders, gives it a private `/tmp`, and stops it gaining privileges.
- It can read its config (keys and passwords) but not change it (`root:spottisphone` 640).
- It has no packages: Node's own modules only, and its own checksum-verified copy of Node.
- The status page (every message's audio) needs `adminPassword`; the debug view (no audio) needs that or a `debugUsers` login. Both over HTTPS.

### Hardware

On the rev B design, the power lead that leaves the phone carries only 5 V and ground; the board's data lines can only be reached with the case open. See [the board README](../hardware/board/README.md).

## What's not done yet

- **No end-to-end encryption.** The relay stores every message as a plain WAV file, and so do your backups. Anyone with access to the server, its disk, its backups or the hosting account can listen to everything. The plan is to encrypt audio on the phone with a key shared by the family's phones (AES-256-GCM), so the relay only ever holds ciphertext. Until then, the relay is as private as the server it runs on.
- **No certificate pinning or own certificate authority.** The phones accept any Let's Encrypt certificate for the relay's name. Someone who took over your domain or its DNS could get one and pose as the relay: hear uploads, and send fake messages or settings. They couldn't take over a phone (firmware needs your signature), so it isn't a route into the households' networks. The plan is for phones to trust only your own long-lived certificate authority.
- **No flash encryption or secure boot on the phones.** Someone who takes a phone away and connects to its board can read its relay key and the household's Wi-Fi password. Both are irreversible to turn on and complicate repairs; for a handful of family phones, revoking a lost phone's key is the chosen answer.
- **One shared status-page password.** A household that listens on the status page sees everything an administrator sees: every phone's details, including each household's Wi-Fi network name and public IP address, and the debug view. There's no lockout after wrong guesses, so long random passwords matter. A debug-view login sees the same phone details (but no audio and no status page), so give one only to someone every household would trust with them.
- **The relay knows a lot.** Besides the audio, it records each phone's public IP address, Wi-Fi network name, access point and signal, and when each phone fetched each message ([how-it-works.md](how-it-works.md#what-the-relay-sees)).
- **No alerts.** Nothing emails you when a phone goes quiet; you notice on the status page.

## Advice for running a network

**The relay's server**

- **Give the relay a server of its own.** Don't share it with other services, websites or other people's accounts: a break-in through any of them could reach the voices and keys, and the relay's sandbox doesn't protect against that.
- SSH keys only, no password logins. A firewall that allows only 22, 80 and 443. Automatic security updates.
- Set long random `adminPassword` and `debugUsers` passwords before any phone connects. Empty means no login at all.
- Keep the certificate from Let's Encrypt and don't put a proxy or CDN in front, or the phones will refuse it.
- See [relay-server-setup.md](relay-server-setup.md).

**Accounts**

- **Turn on two-factor login** at your domain registrar and your hosting company. Taking over either lets someone redirect or read the phones' traffic.
- Turn on the registrar's transfer lock, register the domain for as long as you can, and turn on auto-renew. If the name lapses, the phones lose their relay.
- Give a second trusted person access, or at least written instructions, in case you're not around.

**Backups**

- Back up the relay's data folder and config off the server, regularly. They hold every voice and every key in plain form, so keep backups private: root-only on the server, an encrypted disk at home.
- Test a restore once a year.

**The signing key**

- Keep the private key on your own computer, with an offline copy (a password manager is fine). Never put it on the relay, in a repository or in a chat.
- Lost: phones can only be updated by USB from then on. Leaked: make a new pair and send a build with the new public key, signed with the old one, as soon as you can.

**The phones**

- Never let a phone leave in bench mode. Change the bench passwords in `config.h` from the published defaults anyway.
- Suggest households put the phone on their guest network if they have one: it needs only the internet.
- Get households' Wi-Fi passwords privately, and type them only into your own terminal; never into chats, notes or repositories.

## When something goes wrong

**A phone is lost, stolen, given away or retired.** Remove its entry from the relay's config and restart the relay. Tell the household its Wi-Fi password was stored on the phone, so it may want to change it. Erase the phone's flash over USB before it goes anywhere else.

**You suspect the relay's server was broken into.** Assume the voices, the phones' keys and the passwords were read. Build a fresh server from your backups and the published code, give every phone a new key (which needs each phone in bench mode, so a visit), change the passwords, and check your hosting and registrar accounts. The phones' firmware is safe as long as your private key never touched the server.

**You suspect your domain was taken over.** Get it back through the registrar, turn on two-factor login, and check the DNS records. Until then, someone may have been able to pose as the relay and hear uploads, but not change the phones' firmware.

**Your signing key leaked.** See "The signing key" above, and [remote-updates.md](remote-updates.md#the-key-pair).
