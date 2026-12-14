# Build your own network

This is the master guide: from nothing to a working Spottisphone network of a few households, each with a converted telephone, all talking to a relay server you run. Each step links to the page with the detail.

Read [how-it-works.md](how-it-works.md) first if you haven't. It explains the parts and the words used here.

## What you'll end up with

- Two to nine phones, each in a different home on that home's Wi-Fi, with up to six households announced by name.
- A relay server at an address you own, such as `relay.example.org`, keeping every message.
- A status page where you, and any household without a phone, can see the phones and listen to messages.
- A signing key on your own computer that lets you update the phones' firmware remotely, safely.

Every network is independent. There is no central service: you run the relay, and your phones only talk to it.

## What you need

### Skills

- **Soldering and wiring** at a careful-hobbyist level: crimped connectors, a few soldered joints in each phone, drilling a small hole for the light if the phone has no window. The carrier board arrives assembled.
- **A multimeter**, for finding which wires in an old phone go where, and checking polarity before power.
- **A terminal:** copying files over SSH, editing a JSON file, running `curl`, `python3` and `openssl`.
- **Basic Linux server care:** installing packages, systemd services, nginx, a firewall. [relay-server-setup.md](relay-server-setup.md) gives every command.
- **The Arduino toolchain** (Arduino IDE or `arduino-cli`) for the ESP32-S3.

### Tools

- Soldering iron, multimeter, wire strippers, screwdrivers, a small drill.
- A computer running macOS or Linux (the release tool uses `ssh`, `scp`, `openssl` and `python3`; `ffmpeg` helps with the spoken prompts).
- A USB-C data cable, for the first flash of each board.
- A mobile phone, to test the setup network as a household would.

### Accounts and services

- **A small Linux server** with a public IPv4 address: the smallest virtual server from any hosting company is plenty (1 vCPU, 1 GB of memory, a few GB of disk). Ubuntu 24.04 LTS is assumed. Use a server of its own, not one shared with other services (see [security.md](security.md)).
- **A domain name** you control, for a name like `relay.example.org`. The phones depend on that name for as long as they run, so pick a domain you'll keep, register it for as long as you can, and turn on auto-renew.
- **A PCB maker** that assembles boards, for the carrier board (see [the board README](../hardware/board/README.md)).
- Two-factor login on the domain registrar and the hosting account. Whoever controls those controls where your phones send their voices.

### Per phone

- A secondhand telephone, rotary or push-button.
- A carrier board, replacement microphone and earpiece inserts, an RGB LED, a u.FL Wi-Fi antenna, leads and connectors. The board and phone READMEs have the parts lists.
- A branded 5 V USB-C charger (1 A or more). The phone's own line cord, fitted with a USB-C plug, usually becomes its power lead (see the phone and board READMEs).

### Rough effort

These are rough guides for a first network of three or four phones.

| Step | Effort |
|---|---|
| Planning the households | An hour |
| Ordering boards | An hour or two, then two to four weeks' wait |
| Converting each phone | One to three evenings, depending on the phone |
| Firmware toolchain and first build | An evening; minutes per phone after that |
| Relay server | An afternoon or an evening |
| Adding each phone | 15 minutes |
| Recording the spoken prompts | One to two hours |
| Testing | An evening, plus a day or two of phones running on your bench |

## 1. Plan the households

Write down, for each household:

| | Example |
|---|---|
| Household name, as it will be announced ("From ...") | Household A |
| Phone number (1 to 9), compiled into its firmware | 1 |
| Relay id | `p01` |
| Its slot in the family list (0 to 5) | 0 |
| Ringtone (letters `A`, `B`, `.`) | `A.AA` |
| Light colour and flash pattern | green, slow pulse |
| Time zone, if not the same as yours | |
| Phone model, and rotary or keypad | |

Things to decide now:

- **Names.** The household name on the relay is what each phone announces and how it finds the sender's ringtone and colour. It must match the name in every phone's family list (letter case doesn't matter), be unique, and be at most 23 characters. Write names as they should be spoken; "&" is read as "and".
- **How many.** Each phone's family list has six slots, so six named households. Phone numbers go up to 9. A household beyond the six can still have a phone, but is announced "From someone" with a default ringtone and light.
- **Households without a phone.** They can listen on the relay's status page, but can't send yet. The status page shows everything, so only give its password to people you'd give the whole picture to.
- **Ringtones and colours that are easy to tell apart.** Avoid warm orange (it means "someone not in the list") and amber (it means "offline"). Ringtones of different lengths (`A`, `AA`, `AAA`) are easier to tell apart than different rhythms.
- **Time zones.** Announcements ("this morning") and quiet hours use the phone's local time, which is set when its firmware is built. A phone for a household in another time zone needs a build with that zone.
- **Wi-Fi.** Each household needs 2.4 GHz Wi-Fi. A guest network is fine and keeps the phone apart from their computers.
- **Quiet hours** for the whole network (22:00 to 07:00 by default).

## 2. Get the boards made

Order the carrier boards assembled, with spares: a dead board then becomes a swap rather than a repair. Order a couple more than you have phones. Files, parts list and ordering notes: [the board README](../hardware/board/README.md).

## 3. Adapt each phone

Strip the old electronics, keeping the bell, the hook switch and the dial or keypad. Fit the board, the new microphone and earpiece inserts, the light, the antenna, and a USB-C plug on the line cord for power. Survey each phone before cutting anything, and note what its bell can do (which gongs ring). Model notes and the step-by-step: [converting phones](../hardware/phones/README.md).

## 4. Make your signing key

Do this before you build the firmware that will go out, because the public half is built into it.

On your own computer:

```bash
cd firmware/spottisphone
python3 tools/fw_release.py keygen
```

The private key stays at `~/.spottisphone/fw-signing-key.pem` and never goes on the server. Paste the public key into `config.h` as `FW_SIGNING_PUBKEY`. Back the private key up somewhere safe and offline, such as a password manager: without it, the only way to update a phone is a visit with a USB cable. Details, and how to make the pair by hand with `openssl`: [remote-updates.md](remote-updates.md).

## 5. Build and flash the firmware

Copy `config.example.h` to `config.h` and set your board, time zone, Wi-Fi country and dial tone, your bench-mode passwords (change them from the defaults) and your public key. Then build once per phone with its number, for example `-DPHONE=3`, and flash each board over USB. The first flash must be over USB because it sets the partition layout.

Toolchain, board settings and build commands: [the firmware README](../firmware/spottisphone/README.md).

After flashing, a phone with no Wi-Fi saved opens its setup network `Spottisphone-0N` (light pulsing blue). Join it with the bench setup password from `config.h`, open `http://192.168.4.1/wifi`, and give it your own Wi-Fi. From then on its bench web page is at `http://spottisphone-0N.local/`.

Bench test each phone's parts from its web page or the handset test mode (see the firmware README): earpiece, microphone, hook, dial or keys, light and bell.

## 6. Set up the relay

Rent the server, point a DNS name at it, and install the relay with HTTPS, a systemd service, a firewall and backups: [relay-server-setup.md](relay-server-setup.md).

Set a long `adminPassword` before any phone connects.

## 7. Add each phone

For each phone: make a new key and add it to the relay's config with `tools/add-phone.mjs`, restart the relay, set the relay's address, the phone's id and its key on the phone, and check it appears on the status page. Then set the phone's family list, whose phone it is, and its name clips: [adding-a-phone.md](adding-a-phone.md).

All phones need the same family list, and every household name must match the relay's config exactly.

## 8. Record the spoken prompts

The phones speak 30 short clips. Record them yourself so the phones sound familiar.

| Key | Says |
|---|---|
| `hint` | Dial 1 for the latest message, or 0 to record one. |
| `record` | Record your message after the tone, then hang up to send it. |
| `sent` | Message sent. |
| `none` | There's no message there. |
| `emergency` | This phone can't make calls or reach emergency services. |
| `you` | Your message |
| `from0` to `from5` | From (each household's name, in family-list order) |
| `from_other` | From someone |
| `t_now` | just now |
| `t_morning`, `t_afternoon`, `t_evening` | this morning, this afternoon, this evening |
| `t_lastnight` | last night |
| `t_ymorning`, `t_yafternoon`, `t_yevening` | yesterday morning, yesterday afternoon, yesterday evening |
| `t_sun` to `t_sat` | on Sunday ... on Saturday |
| `t_lastweek` | last week |
| `t_older` | a while ago |

A message is announced as a name clip followed by a time clip ("From Household A" + "this morning"), so say the time phrases as the end of that sentence.

Record at least `emergency`: without it, dialling 999 plays nothing.

**Recording.** A quiet room with soft furnishings is best. A mobile's voice-memo app is fine: hold it about 20 cm away, a little to the side of your mouth, and keep the same distance and voice throughout. Read the whole list in one go, each line twice with a pause before and after, then cut out the better take of each as its own file named after its key (`hint.m4a`, `from0.m4a` and so on) in one folder.

**Uploading.** With the phone in bench mode on your Wi-Fi, `tools/make_prompts.py` (it needs `curl` and `ffmpeg`) prints the script with your household names filled in, then takes your recordings from the folder, cuts each to the telephone band, trims the silence, evens out the level and uploads it:

```bash
cd firmware/spottisphone
python3 tools/make_prompts.py spottisphone-01.local --list                 # the script, with your names
python3 tools/make_prompts.py spottisphone-01.local --from ~/my-prompts    # upload your recordings
```

Run the upload for every phone. Listen on each one: lift the handset, dial a digit with no message behind it, and wait for the hint. Any prompt can also be replaced on the phone's web page ("Spoken prompts" card). On a Mac, `--voice` with the name of one of the system's voices makes placeholder prompts for testing; those files are for your own use, not for sharing. More options: [the firmware README](../firmware/spottisphone/README.md#making-the-spoken-prompts).

**By hand,** `POST /prompt?key=<key>` takes a multipart field `audio` holding a 16 kHz mono 16-bit WAV with the plain 44-byte header, peaking at about −3 dBFS. If you make the files with `ffmpeg`, add `-map_metadata -1 -fflags +bitexact`, or it adds an extra header chunk that the phone refuses.

## 9. Test

Before anything leaves your bench, with every phone on your own Wi-Fi:

1. **A message each way** between two phones: record on one, and check the other rings with the right ringtone and light within a minute, and announces the right name and time on lift.
2. **Your own message** doesn't light up or ring the phone that sent it, but plays with "Your message" when you dial 1.
3. **Offline:** switch your Wi-Fi off. Within a couple of minutes the light blinks amber and the handset gives the offline tone. Record a message, switch the Wi-Fi back on, and check it arrives.
4. **A remote update,** once, on one phone: build the same code with a higher `FW_VERSION`, publish and offer it, and watch the phone install it and confirm on the status page ([remote-updates.md](remote-updates.md)).
5. **Household mode on trial** (`trial=15`, see [household-setup.md](household-setup.md)): nothing answers on the phone's address on your Wi-Fi, the setup network asks for the phone's own password, and check-ins carry on.
6. **A day or two of running:** leave the phones on and look at the status page and the debug view for gaps, restarts and outages.

Once households have phones, a test message reaches everyone and rings in every home, and the relay keeps it. Do your end-to-end testing before the first phone is delivered, or warn the others first.

## 10. Household mode and delivery

For each phone, last of all: switch it to household mode, write its card with the setup network name and the password the phone gives you, and pack it with its power plug. Optionally save the household's Wi-Fi in the same step, so it just works when plugged in. At the household, they plug it in and, if needed, give it their Wi-Fi from a mobile. The checklist, the household's instructions and what household mode turns off: [household-setup.md](household-setup.md).

## 11. Keep it running

- **Watch the status page** now and then: every phone should have checked in within the last minute or so. The debug view shows each phone's recent requests, restarts and outages.
- **When something goes wrong,** ask what the light is doing and what the handset sounds like, then see [debugging.md](debugging.md).
- **Back up the relay's data** off the server, regularly, and test a restore once a year ([relay-server-setup.md](relay-server-setup.md#backups)).
- **Updates:** relay changes are a file copy and a restart. Firmware changes go out as signed updates, one phone first ([remote-updates.md](remote-updates.md)).
- **Once a year:** check the domain's renewal date, the server's disk space and security updates, that the certificate renews (`certbot renew --dry-run`), and that you can still find the private signing key.
- **Plan for someone else:** write down where the server, domain, backups and signing key are, so another person could take over if you can't.
