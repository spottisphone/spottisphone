# Spottisphone phone firmware

This is the firmware that runs inside each converted phone, on the ESP32-S3 of the [rev B carrier board](../../hardware/board/README.md). It makes an old phone behave like a voice-message machine for a small private group:

- **Lift the handset** and any new messages play, each announced with who it's from and when.
- **Dial 0** to record a message. Hang up to send it to every other phone.
- **Dial 1–9** to hear a message again.
- **A light** shows whose message is waiting, and **the phone's own bell** plays each sender's ringtone when one arrives.

The phones talk over Wi-Fi to a small relay server ([`../../server/README.md`](../../server/README.md)). The same firmware is also a full self-test: every part of the phone can be tested from the phone itself, from a web page, or over USB serial, with the case closed.

Licence: PolyForm Noncommercial 1.0.0.

**In this folder**

| File | What it is |
|---|---|
| `spottisphone.ino` | The firmware |
| `web_page.h` | The phone's web page (plain HTML and JavaScript, no internet needed) |
| `adpcm.h` | IMA ADPCM, the 4:1 audio format messages and prompts are stored in |
| `fw_rollback.cpp` | One function that keeps a new build "on trial" after an update, so a bad one rolls back |
| `config.example.h` | Your own settings: copy it to `config.h` |
| `tools/make_prompts.py` | Makes the spoken prompts and uploads them to a phone |
| `tools/fw_release.py` | Signs builds and offers them to phones through the relay |

## What it does

### The call

- **Lift the handset.** With something new, there's a 0.7 s pause (time to bring the handset to your ear), a soft "ding-dong", then each new message, oldest first. Each is announced with who it's from and when: "From" and their name, then "this morning".
- **Then the dial tone.** If nothing is dialled for 20 s, a spoken hint ("Dial 1 for the latest message, or 0 to record one"), then 20 s more dial tone, then silence. When the phone is offline (no Wi-Fi, or the relay hasn't answered for 2 minutes) you hear a 400 Hz on-off tone instead of the dial tone.
- **Dial 1–9:** that message, 1 being the latest, your own included. "There's no message there" if there isn't one.
- **Dial 0:** "Record your message after the tone, then hang up to send it", a beep, then up to 2 minutes.
  - **Hang up to send.** The clunk of the handset going down is trimmed off.
  - A double beep warns 10 s before the limit. At the limit you hear an end tone and "Message sent".
  - Dial 0 while recording to start again.
  - After 15 s without speech it stops and sends what it has. With less than about half a second of speech, the recording is quietly discarded.
- **Dial 999, 112 or 911** (within 5 s): "This phone can't make calls or reach emergency services."
- **Any digit** interrupts a prompt or message. **Hanging up** ends anything.
- A message only counts as heard if it plays to the end.

On a rotary phone the dialled digits work exactly like keypad digits. The dial makes its own clicks, so there are no key tones. On a keypad phone, each key plays its DTMF tone while held. `*` and `#` do nothing in a call.

### Messages

- Every recording goes into an outbox and up to the relay. The phone checks in every 30 s (the relay sets the interval), downloads messages from the other phones, rings, and lights up.
- Messages are stored on the phone's flash as IMA ADPCM: up to 30 messages, about 20 minutes in all. Messages expire after 30 days. Your own messages never light up your own phone.
- Audio travels to and from the relay as 16 kHz mono WAV. Requests are signed with the phone's own key (HMAC-SHA256). See [`../../docs/protocol.md`](../../docs/protocol.md).
- Recording: the mic is read at 64 kHz, filtered to the telephone band (250 Hz–3.6 kHz), reduced to 16 kHz, equalised for the handset's mouthpiece, and a noise gate turns the hiss down between words. The earpiece amp is switched off while recording, because its clocks put a tone into the mic.

### Spoken prompts

The phone speaks short prompts: the hint, "Message sent", the emergency message, "From …" for each person, and time words such as "this morning" or "on Tuesday". **No prompt recordings come with the firmware** (the voices' licences don't allow it). Make your own: see [Spoken prompts](#making-the-spoken-prompts) below. Until then the phone still works: an announcement falls back to the ding-dong, and any other missing prompt is skipped.

### The light

| Light | Means |
|---|---|
| Blue pulse | Setup mode: no Wi-Fi saved yet |
| A sender's colour and flash pattern | A new message from them. Several senders take turns, 2.4 s each |
| Amber slow blink | Offline: no Wi-Fi, or the relay hasn't answered for 2 minutes (it takes a turn alongside new-message colours) |
| Steady blue | Test mode, or a test running |
| Red | Hardware fault: no sound output or no message storage |
| Off | Online, nothing new |

During quiet hours (22:00–07:00 by default; the relay can change them) everything dims to 15 % and new messages don't ring the bell.

### Ringtones and the bell

- **The family list** holds six people, each with a name, a ringtone, a light colour and a flash pattern (steady, slow pulse, 1, 2 or 3 blinks, flicker). The names must match the phone names set on the relay, because that's how the phone knows who a message is from. Anyone not on the list gets ringtone `A` and a warm orange pulse.
- **Ringtones are letters,** so they work on any phone: `A` = the phone's best bell sound, `B` = its second sound, `.` = a one-beat rest. Up to 15 letters, with at least one strike. The defaults are `A`, `AA`, `AAA`, `A.AA`, `AA.A` and `A..A`.
- **The phone profile** says what this phone's bell can do. For each gong: whether it rings, is muted or is missing; the strike pulse; a shorter "quiet crossing" pulse that moves the clapper across without a sound; and the wait after a strike. Plus a settle time and the beat.
  - The bell latches: the clapper stays on the side it was last driven to. The firmware tracks which side it's on and moves it across quietly before a strike when it has to, so every strike sounds.
  - The defaults are the first prototype's values. **Measure your own bell** with raw pulses from the web page (`/pulse`, `/seq`) or serial (`{L200 50 R30}`), then save its profile. [`../../hardware/phones/README.md`](../../hardware/phones/README.md) explains how.
- **On the rev B board** the bell runs from the 8.8 V boost. It switches on 30 ms before the first pulse and off 2 s after the bell goes quiet, so it never hums while someone's talking. Every pulse ends with a 5 ms brake, and the bell driver's fault line is logged and shown on the web page.

### Testing

- **Test mode on the phone:** a menu of tests you run from the handset and dial. See [Test mode](#test-mode-on-the-phone).
- **The web page** (bench mode): live status, every test, quick tools, messages, prompts, the family list and the phone profile. See [The web page](#the-web-page).
- **Serial commands** over USB at 115200 baud. See [Serial commands](#serial-commands).

## Building it

**You need:**

- Arduino IDE 2.3.x or arduino-cli;
- the esp32 core by Espressif, **version 3.2.1**;
- the **ArduinoJson** library, version 7.x (7.3.1 tested).

### 1. Your settings: `config.h`

Copy `config.example.h` to `config.h` in this folder and edit it. `config.h` is git-ignored, so your settings stay out of the repository. Without a `config.h` the build uses `config.example.h` and prints a warning.

| Setting | What it is |
|---|---|
| `REV_B` | `1` for the rev B carrier board (rotary dial, bell boost, 5 V monitor). `0` for the rev A prototype (a hand-built carrier with a 12-key keypad; its board files aren't published) |
| `TIME_ZONE` | Your time zone as a POSIX TZ string, e.g. `"GMT0BST,M3.5.0/1,M10.5.0"` for the UK or `"CET-1CEST,M3.5.0,M10.5.0/3"` for central Europe. Used for quiet hours and for "this morning" in announcements |
| `WIFI_COUNTRY` | Two-letter Wi-Fi country code, which decides the 2.4 GHz channels the phone may use: `"GB"` and most of Europe allow 1–13, `"US"` 1–11 |
| `DIAL_TONE_A`, `DIAL_TONE_B` | The dial tone in Hz: UK 350 + 450, North America 350 + 440, most of Europe 425 with `DIAL_TONE_B` 0 (a single tone) |
| `DEFAULT_QUIET_START`, `DEFAULT_QUIET_END` | Quiet hours (0–23; equal means none) until the relay sets them at the first check-in |
| `BENCH_SETUP_PASS` | The setup network's password in bench mode (8 characters or more) |
| `BENCH_OTA_PASS` | The Arduino IDE network-upload password |
| `BENCH_WEB_USER`, `BENCH_WEB_PASS` | The login for `/update`, `/server` and `/household` |
| `DEFAULT_ME` | Whose phone this is (0–5, a place in the family list) until it's set on the web page |
| `FW_SIGNING_PUBKEY` | Your firmware-signing public key (PEM). Empty means the phone refuses every remote update. See [Signed remote updates](#signed-remote-updates) |

**Change the bench passwords.** The example's `spottisphone` is shared with everyone who has read this page.

### 2. The phone's number: `PHONE`

Each phone has a number, 1–9, set at build time with `-DPHONE=N`. It gives the phone:

- its name on the network, `spottisphone-0N` (so `http://spottisphone-0N.local/`);
- its setup network, `Spottisphone-0N`;
- its update target, `PN`, so a build for one phone can't be installed on another.

Without the flag the build is phone 1.

### 3. Compile

With arduino-cli, for a rev B board (here phone 2):

```bash
arduino-cli core install esp32:esp32@3.2.1 --additional-urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
arduino-cli lib install ArduinoJson@7.3.1
cd firmware/spottisphone
cp config.example.h config.h      # then edit config.h
arduino-cli compile -b "esp32:esp32:esp32s3:USBMode=hwcdc,CDCOnBoot=cdc,FlashSize=16M,PSRAM=opi,PartitionScheme=app3M_fat9M_16MB" --build-property "compiler.cpp.extra_flags=-DPHONE=2" --output-dir build .
```

Builds so far have been about 1.3 MB, under half of the 3 MB slot. `build/spottisphone.ino.bin` is the file for Wi-Fi updates.

In the Arduino IDE, set these in the Tools menu:

| Setting | Value |
|---|---|
| Board | ESP32S3 Dev Module |
| USB CDC On Boot | **Enabled** for rev B (the module's own USB is its only port). Disabled for the rev A prototype |
| Flash Size | 16MB (128Mb) |
| PSRAM | OPI PSRAM |
| Partition Scheme | **16M Flash (3MB APP/9.9MB FATFS)**: two 3 MB slots for updates, and the rest for messages |

The IDE has no box for build flags, so to build a phone other than 1 there, change the default `#define PHONE 1` near the top of `spottisphone.ino`.

### 4. Flash it over USB

The first upload has to be over USB, because it sets the partition scheme. Plug the board's USB-C into your computer and find its port with `arduino-cli board list` (the chip's own "USB JTAG/serial debug unit"). Then:

```bash
arduino-cli upload -b "esp32:esp32:esp32s3:USBMode=hwcdc,CDCOnBoot=cdc,FlashSize=16M,PSRAM=opi,PartitionScheme=app3M_fat9M_16MB" -p PORT --input-dir build .
```

If the upload can't connect: hold BOOT, press and release RESET, release BOOT, and try again. Then open a serial monitor at 115200 baud and send `h` for help, or `s` for a status line. On a new rev B board, `s` should show 5 V at about 4.6–4.9 V (on USB), the mic at about 1.45–1.49 V DC, the inputs idle, the bell boost off and no bell-driver fault. The [board README](../../hardware/board/README.md#bring-up-testing-a-new-board) has the whole bring-up sequence.

**Never hold BOOT while the board starts.** That puts the chip into download mode, and the phone looks dead until it's restarted without BOOT held.

### Updating over Wi-Fi (bench mode)

Once a phone is on your Wi-Fi in bench mode, you don't need USB again:

- **Arduino IDE:** Tools → Port → the network port `spottisphone-0N`, then Upload. The password is `BENCH_OTA_PASS`.
- **Browser:** open `http://spottisphone-0N.local/update`, log in with `BENCH_WEB_USER` / `BENCH_WEB_PASS`, and choose `spottisphone.ino.bin`. Not the merged, bootloader or partitions file. The phone restarts by itself.
- **curl:**

  ```bash
  curl -u admin:YOUR_WEB_PASS -F "firmware=@build/spottisphone.ino.bin" http://spottisphone-02.local/update
  ```

A build installed over Wi-Fi starts on trial, like a remote update. Wait for `Firmware vN confirmed` in the log (at its first check-in with the relay, or after 2 minutes if no relay is set) before you restart it or switch it to household mode. Otherwise it goes back to the previous version.

Tip: on some computers `curl` waits about 5 s on a `.local` name before it tries IPv4. `curl -4`, or the phone's IP address, avoids the wait.

## First boot and Wi-Fi

The ESP32-S3 uses 2.4 GHz Wi-Fi only.

1. **Power the phone.** With no saved network it starts its own setup network straight away: `Spottisphone-0N`, password `BENCH_SETUP_PASS`. The light pulses blue.
2. **Join that network** from a phone or laptop. A sign-in page should open by itself. If it doesn't, go to `http://192.168.4.1/wifi`.
3. **Pick your network,** type its password, and press Connect. The phone tries the details before it saves them, and the page says whether they worked, or why not (network not found, password rejected, and so on).
4. **Join your own network again** and open `http://spottisphone-0N.local/`. The setup network closes a minute after the phone joins. If `.local` names don't work on your network, dial test 7 in test mode to hear the last number of the phone's IP address, or look in your router's device list for `spottisphone-0N`.

**When the Wi-Fi goes away,** a phone with a saved network never drops back into setup-only mode. It keeps trying for ever: a scan, then the strongest access point of any network it knows (up to three, newest first), waiting 2, 5, 10, 20, 30 s and then 60 s between tries. The light blinks amber while it's offline.

- After 10 minutes offline, or 2 minutes after power-up if it hasn't joined yet, the setup network opens alongside the retries, so new details can be entered without pressing anything. It closes a minute after the phone is back.
- On a weak signal (below −75 dBm) it looks for a stronger access point of the same network every 10 minutes while idle. If the relay hasn't answered for 15 minutes, it rejoins.
- `/wifi`, `/status` and serial `w` say why it's offline, whether it can see the network, and how the last outage went. Each outage is also reported to the relay, which lists it on its status page.

**To forget every saved network:** test 9 then 9 again, the "Forget all saved Wi-Fi" button on `/wifi`, or serial `!`.

## Connecting it to the relay

Give the phone the relay's address, the phone's ID on the relay, and its key (64 hex characters, the same as in the relay's config). Use the bench login:

```bash
curl -u admin:YOUR_WEB_PASS -X POST "http://spottisphone-02.local/server" \
  --data-urlencode "url=https://relay.example.org" --data-urlencode "id=p02" --data-urlencode "key=$KEY"
```

- `http://` works for testing at home. **Household mode needs `https://`**, because over plain HTTP the signature doesn't cover the audio.
- For `https://`, the firmware trusts Let's Encrypt's root certificates (ISRG Root X1 and X2), so the relay needs a certificate that chains to one of them.
- Optional: `ip=` gives an address to use if the name can't be looked up (the phone also remembers the last address it found); `reset=1` clears the outbox and the last message seen; `forget=1` removes all relay settings.
- The phone's clock is set from the relay's replies and from NTP.

[`../../docs/adding-a-phone.md`](../../docs/adding-a-phone.md) walks through adding a phone to a network, and [`../../server/README.md`](../../server/README.md) covers the relay side.

## The web page

In bench mode, open `http://spottisphone-0N.local/` on your Wi-Fi, or `http://192.168.4.1/` from the setup network. The page shows:

- **Live status:** hook, dial or keys, the button, the 5 V supply, the bell driver and boost (rev B), mic level, Wi-Fi and signal, the relay link, uptime, memory, firmware build and the reason for the last restart.
- **Self-checking tests:** the same tests as test mode on the phone. When the phone asks "was that OK?", press Good, Bad or Stop.
- **Quick tools:** three beeps, a 5 s tone, 10 s of silence (to hear hiss), record and play back, a mic meter, the light cycle, the bell (right, left, R-L-R), a raw bell pulse, and the volume (four capped levels). Download the last recording as `/last.wav` (16 kHz) or `/last-raw.wav` (64 kHz, unfiltered).
- **Messages:** send a test message "from" anyone on the family list, recorded in the browser or chosen as a file, optionally "sent" hours or days ago and with their ringtone. Lists every message on the phone, to play there or in the browser, mark as new or delete. Browsers only allow the microphone on secure pages, and this page is plain http, so choose a file instead. In Chrome you can also add the phone's address at `chrome://flags/#unsafely-treat-insecure-origin-as-secure`.
- **Spoken prompts:** each prompt, whether it's recorded, a button to hear it, and Replace (any audio file; the browser converts it).
- **Last results** of each test, kept across restarts.
- **Family:** each person's name, ringtone, colour and flash pattern, with ▶ to hear and see one.
- **This phone:** the bell profile, and whose phone this is.
- **Event log:** the same lines as the serial monitor, updated every second.
- **Firmware and Wi-Fi:** upload firmware, the Wi-Fi page, restart.

## The web API

The page is built on these routes, and you can use them from scripts. In bench mode only `/update`, `/server` and `/household` need the login. The phone doesn't answer web requests while it's recording, so expect a pause. In household mode none of them exist on the home Wi-Fi (see [Household mode](#household-mode)).

| Route | Does |
|---|---|
| `GET /` | The web page |
| `GET /status` | Everything on the status card, as JSON |
| `GET /log?since=N` | Log lines after line N, as JSON (`next` is the N for the next call) |
| `POST /run?t=NAME` | Starts a test or tool: `keys` (the dial test on rev B), `hook`, `mic`, `ear`, `led`, `bell`, `wifi`, `all`, `beeps`, `tone5`, `silence`, `record`, `meter`, `ledcycle`, `bellR`, `bellL`, `bellRLR` |
| `POST /stop` | Stops whatever is running |
| `POST /answer?v=1` or `v=2` | Answers "was that OK?" (1 = yes, 2 = no) |
| `POST /level?l=1`–`4` | Volume level |
| `POST /dial?on=1` or `on=0` | Rotary dial decoder on or off (saved) |
| `POST /sim?hook=1`, `hook=0`, `key=5` | A virtual handset: lift, hang up, dial (send `#` as `%23`) |
| `GET /messages` | The message list and free space, as JSON |
| `GET /msg?id=N` | Message N as a WAV file |
| `POST /message?from=NAME&ago=S&ding=1` | Upload a message (multipart field `audio`): "from" a family name, optionally `ago` seconds earlier, `ding=1` to ring |
| `POST /msgplay?id=N` | Play message N on the phone |
| `POST /msgnew?id=N` | Mark message N as new |
| `POST /msgdel?id=N` | Delete message N |
| `POST /msgweb?id=N` | Mark message N heard in the web inbox |
| `GET /prompts` | Each prompt's key, text, whether it's recorded and its length, as JSON |
| `GET /prompt?key=K` | Prompt K as a WAV file |
| `POST /prompt?key=K` | Replace prompt K (multipart field `audio`) |
| `POST /promptplay?key=K` | Play prompt K on the phone |
| `GET /last.wav`, `GET /last-raw.wav` | The last test recording |
| `GET /phone`, `POST /phone` | The bell profile: `lsound`/`rsound` (`rings`, `muted`, `none`), `lstrike`, `lcross`, `lrecover`, `rstrike`, `rcross`, `rrecover`, `settle`, `beat` (ms), `swap=1`, and `me` (whose phone, 0–5) |
| `POST /phone/reset` | Back to the default profile |
| `GET /senders`, `POST /senders` | The family list: `n0`–`n5` names, `r0`–`r5` ringtones, `c0`–`c5` colours (hex, e.g. `ff9020`), `p0`–`p5` patterns (0 steady, 1 slow pulse, 2–4 one to three blinks, 5 flicker) |
| `POST /ring?s=0`–`5` | Play a sender's ringtone and light (`s=-1` for someone not on the list) |
| `POST /seq?s=L200 50 R30` | An exact bell sequence: left 200 ms, wait 50 ms, right 30 ms (pulses up to 500 ms, 24 items, 6 s in all) |
| `POST /pulse?side=L&ms=100` | One raw bell pulse |
| `POST /restart` | Restart |
| `GET /wifi`, `POST /save`, `GET /wifi/try` | The Wi-Fi page; new details (`ssid`, `pass`), tried before saving; how the try went |
| `POST /forget` | Forget every saved network and restart into the setup network |
| `GET /update`, `POST /update` | Firmware upload (login) |
| `POST /server` | Relay settings (login): `url`, `id`, `key`, `ip`, `reset=1`, `forget=1` |
| `POST /household` | Switch to household mode (login): `trial`, `ssid`, `pass` |

Audio uploads must be **16 kHz, mono, 16-bit WAV with the plain 44-byte header**, up to 2 minutes. The web page converts any file for you. With ffmpeg:

```bash
ffmpeg -i input.m4a -ac 1 -ar 16000 -c:a pcm_s16le -map_metadata -1 -fflags +bitexact -flags:a +bitexact out.wav
curl -F "audio=@out.wav;type=audio/wav" "http://spottisphone-02.local/message?from=Sender%201&ding=1"
```

The `-map_metadata -1` and `+bitexact` options stop ffmpeg adding extra header chunks, which the phone rejects.

## Test mode on the phone

Copy this card and tape it inside the phone's base.

**Rotary phone (rev B):**

```
SPOTTISPHONE 0N - TEST MODE
Lift the handset, hold the button 2 s   -> jingle, light magenta, then "ready" pip-pip
(case open, no button: hold BOOT 2 s with the handset down = bench test mode)

  1  Dial      dial 1-9 and 0 once each, any order, then press the button (60 s)
  2  Hook      hang up, then lift again (15 s)
  3  Mic       stay quiet 1 s, BEEP, speak 3 s          PASS / FAIL, then plays you back
  4  Earpiece  30 s, pitch changes every 2 s            then BEEP: dial 1 = OK, 2 = not OK
  5  Light     red, green, blue, white                  then BEEP: 1 = OK, 2 = not OK
  6  Bell      right, left, R-L-R                       then BEEP: 1 = OK, 2 = not OK
  7  Wi-Fi     2 high beeps = on Wi-Fi, then the last number of its IP address,
               digit by digit (10 beeps = 0); 1 low beep = not connected; 3 = setup network on
  8  Echo      each digit plays its tone; the button ends it
  9  Forget Wi-Fi: dial 9 again within 5 s to confirm
  0  Run all: hook, dial, mic, earpiece, light, bell, then one sound per test
  button = repeat the last test                  hang up = leave test mode

SOUNDS   rising two-tone = PASS (light green)   low buzz = FAIL (light red)
         single beep = now do something (light blue)   short blip = no answer
         pip-pip = ready for a number (repeats every 10 s)
```

**Keypad phone (rev A):** lift the handset and dial `* # * #`. Test 1 is the keys test (press all 12 keys, any order, within 30 s; a fail is followed by one beep per missing key). `*` repeats the last test, and `#` stops a test, or leaves test mode at the menu. In the keys test `#` counts as a key, so hang up to abort it.

**Notes:**

- In **bench test mode** (BOOT held 2 s with the handset down, or serial `k`) the hook is ignored, so you can run tests with the handset on the cradle. Hold BOOT 2 s again, or send `k`, to leave.
- The mic test checks the mic's DC level first and fails at once if it's far off. It passes if at least 0.2 s of the recording is clearly louder than the quiet second: at least 3× the quiet level and at least 150 mV more.
- Earpiece, light and bell results are your own answer. "No answer" means nothing was pressed for 15 s.
- The web page shows the measured numbers for every test.

## Serial commands

115200 baud, single letters. While the handset is lifted the phone is in a call, and it ignores these (except `m`, `x`, `y` and `n`). So hold the hook down, or use bench test mode, when you test from the serial monitor.

| Key | Does |
|---|---|
| `h` | Help |
| `s` | Status line (rev B: also the 5 V reading, off-normal, button, boost and bell driver) |
| `w` | Wi-Fi status: network, channel, access point, IP, signal, why it's offline, the last outage, the mode and the household setup password |
| `t` | Three beeps |
| `e` | 30 s earpiece test |
| `c` | Steady 1 kHz tone, 20 s |
| `z` | 10 s of silence with the amp on (to hear hiss) |
| `1`–`4` | Volume level (start at 1) |
| `m` or `x` | Mute and stop whatever is running |
| `v` | Mic meter, 15 s |
| `r` | Record 3 s, then play it back |
| `l` | Light: red, green, blue, white |
| `[` / `]` / `p` | Bell: right / left / R-L-R (every strike sounds) |
| `{L200 50 R30}` | An exact bell sequence, as `POST /seq`: here left 200 ms, wait 50 ms, right 30 ms |
| `a` | Run all self-tests |
| `d` | Rotary dial decoder on or off (saved). On, it prints each digit with its pulse timing. Off, the pulse contact shows as `AUX pressed` / `released`, for checking wiring. Turn it back on afterwards |
| `k` | Bench test mode on or off (hook ignored) |
| `y` / `n` | Answer a "was that OK?" prompt |
| `!` | Forget Wi-Fi and restart into the setup network |
| `q` | Restart |
| `B` | Back to bench mode from household mode, then restart (capital B; the only way back) |

## Making the spoken prompts

The firmware knows these prompts. Each is a 16 kHz mono WAV stored on the phone.

| Key | Says |
|---|---|
| `hint` | "Dial 1 for the latest message, or 0 to record one." |
| `record` | "Record your message after the tone, then hang up to send it." |
| `sent` | "Message sent." |
| `none` | "There's no message there." |
| `emergency` | "This phone can't make calls or reach emergency services." |
| `you` | "Your message" |
| `from0`–`from5` | "From …" with each name in the family list |
| `from_other` | "From someone" |
| `t_now`, `t_morning`, `t_afternoon`, `t_evening`, `t_lastnight` | "just now", "this morning", "this afternoon", "this evening", "last night" |
| `t_ymorning`, `t_yafternoon`, `t_yevening` | "yesterday morning", "yesterday afternoon", "yesterday evening" |
| `t_sun` … `t_sat` | "on Sunday" … "on Saturday" |
| `t_lastweek`, `t_older` | "last week", "a while ago" |

Record at least `emergency`: without it, dialling 999 plays nothing.

**With the script.** `tools/make_prompts.py` reads the prompt list (with your family's names) from a phone in bench mode, makes each prompt, and uploads it. It needs `curl` and `ffmpeg`.

```bash
python3 tools/make_prompts.py spottisphone-02.local --list                    # print each key and its text: a script to record from
python3 tools/make_prompts.py spottisphone-02.local --from ~/my-prompts       # your own recordings, named <key>.wav, .m4a, .mp3, .aiff or .caf
python3 tools/make_prompts.py spottisphone-02.local --voice Daniel            # or a macOS text-to-speech voice (needs macOS `say`)
python3 tools/make_prompts.py spottisphone-02.local --only from2              # just one prompt, e.g. after renaming someone
python3 tools/make_prompts.py spottisphone-02.local --missing                 # only the prompts the phone doesn't have yet
```

Each prompt is filtered to the telephone band (250 Hz–3.6 kHz), trimmed of silence at both ends, and normalised to a peak of 0.7. A copy is kept in `prompts/<voice or folder name>/` next to the sketch, which is git-ignored: keep those files to yourself.

**On the web page.** The Spoken prompts card has Replace on every prompt: choose any audio file and the browser converts it.

**By hand:** `POST /prompt?key=K` with a 16 kHz mono WAV, as in [The web API](#the-web-api).

After renaming someone in the family list, remake their `from` prompt.

## Household mode

Everything above is **bench mode**, the default: the web page, `/update` and Arduino network upload on the home Wi-Fi, with no login on most routes. That's fine on your own bench and not safe in anyone else's home. **Household mode** is what a phone is switched to before it leaves.

| | Bench mode | Household mode |
|---|---|---|
| On the home Wi-Fi | The web page, `/update`, Arduino network upload, mDNS | **Nothing listening**: no web page, no network upload, no mDNS |
| Setup network password | `BENCH_SETUP_PASS` | **The phone's own:** 12 random characters (`xxxx-xxxx-xxxx`), made once and kept, for a card that goes with the phone |
| Setup network offers | The whole web page | **Only the Wi-Fi form,** and only to devices on the setup network. It runs alongside the retries when the phone is offline, and stops when it closes |
| Relay | `http://` or `https://` | **`https://` only** |
| Firmware updates | USB, Arduino network upload, `/update` | **USB, or a signed update from the relay** |

The call flow, the relay link, the light, the bell and test mode work the same in both. Serial `w` shows the mode and the household setup password.

**Switching a phone over** (bench mode, with the login):

```bash
curl -u admin:YOUR_WEB_PASS -X POST http://spottisphone-02.local/household
```

The reply gives the setup password to write on the phone's card. The phone restarts in household mode. From then on, only `B` over USB serial brings bench mode back, which needs the case open.

- **To save the household's Wi-Fi in the same step,** add `ssid` and `pass`. This replaces the saved networks, so your own Wi-Fi doesn't go with the phone. Type the password without it showing or staying in your shell history (zsh):

  ```bash
  read -s "P?Household Wi-Fi password: "; curl -u admin:YOUR_WEB_PASS -X POST http://spottisphone-02.local/household --data-urlencode 'ssid=TheirNetwork' --data-urlencode "pass=$P"; unset P
  ```

  At your place it won't find that network, so it keeps trying (amber blink) and opens its setup network after 2 minutes. That's expected: unplug it and pack it.
- **To try household mode for a while,** add `trial=10` (1–60 minutes). The phone runs in household mode until its first idle moment after that many minutes, then restarts in bench mode by itself. A restart before then also ends the trial. Useful for testing with the case closed. `trial` can't be combined with `ssid`.

[`../../docs/household-setup.md`](../../docs/household-setup.md) covers getting a phone onto a household's Wi-Fi.

## Signed remote updates

A phone in household mode can only be updated through the relay, and only with a build you've signed. The phone installs an offered build only if:

- it carries a valid ECDSA P-256 signature from your private key, checked against `FW_SIGNING_PUBKEY` in its current firmware;
- it's for its own target (`PN`);
- its `FW_VERSION` is higher than its own.

**Set up once:** make a key pair with `python3 tools/fw_release.py keygen`. The private key stays on your computer (`~/.spottisphone/fw-signing-key.pem`): keep a copy somewhere safe, because without it you can't update your phones remotely. Paste the public key it prints into `config.h` as `FW_SIGNING_PUBKEY`, and build and flash every phone with it **before** they leave. A phone can only learn to take remote updates from firmware it already has.

**For each release:** raise `FW_VERSION` near the top of the sketch, build each phone's `.bin`, then sign and offer them with `tools/fw_release.py publish ... --offer`. [`../../docs/remote-updates.md`](../../docs/remote-updates.md) has the full procedure and the tool's settings.

**On the phone,** the update waits for a quiet moment (handset down, nothing playing), downloads over the relay link, checks its hash as it's written to the spare slot, and restarts into it. The new version is **on trial** until its first good check-in with the relay (or 2 minutes, if no relay is set). It goes back to the previous version by itself if:

- it crashes or restarts before it's confirmed;
- it's online for 15 minutes without a good check-in;
- it never joins Wi-Fi: after 30 minutes if a saved network is in range but won't join (marked bad, never tried again), or after 3 hours if no saved network is seen at all (the router may be off; it's tried again when next offered).

The boot log and the relay's status page show each phone's version.

**Test switches** (never in a build you send out): `-DFW_TEST_NO_CONFIRM` never confirms and gives up after 1 minute online; `-DFW_TEST_RESTART_ON_TRIAL` restarts once, 20 s into its trial; `-DFW_TEST_NEVER_ONLINE` shortens the never-joined rollbacks to 2 and 4 minutes.

## Safety

- **Switch every phone to household mode before it leaves your bench.** In bench mode, anyone on the same Wi-Fi can use the web page without a login: download messages, record through `/sim`, ring the bell. `/update` and network upload are protected only by the bench passwords, and the setup network opens with its password whenever the phone has been offline for a while.
- **At power-up** the bell outputs are set low and the bell boost off before anything else, so the bell never rings at start-up. On rev B a pull-down resistor also holds the boost off during reset.
- **The earpiece amp is muted** except while a sound plays, and the volume is capped at four quiet levels.
- **Bell pulses are capped at 500 ms.** The 8.8 V boost runs only while the bell rings.
- **The phone can't call anyone.** Dialling 999, 112 or 911 plays a message saying so. Make sure the `emergency` prompt is recorded, and that everyone who uses the phone knows it isn't a telephone.
- **Never plug a converted phone into a telephone socket.** Its line cord carries 5 V from a USB charger.

## Limitations and things to know

- **Country:** the Wi-Fi country and the dial tone are in `config.h` (`WIFI_COUNTRY`, `DIAL_TONE_A`/`B`). The offline tone (400 Hz on and off) and the spoken prompts' wording aren't settings yet.
- **The mouthpiece EQ** (−9 dB at 900 Hz, +4 dB above 1.8 kHz) was tuned by ear for the first prototype's handset. Other handsets resonate differently: the `EQ_*` constants set it.
- **No sidetone:** you don't hear yourself while recording, because the earpiece amp is off then.
- **End-to-end encryption isn't built yet.** The relay link is signed, and HTTPS in household mode, but the relay can hear the messages.
- **Six people** in the family list, and **30 messages** on a phone.
- **Rev A** (`REV_B 0`) still builds, for the keypad prototype, but only rev B boards are documented here.

## See also

- [`../../hardware/board/README.md`](../../hardware/board/README.md): the carrier board and its bring-up.
- [`../../hardware/phones/README.md`](../../hardware/phones/README.md): adapting a phone.
- [`../../docs/build-your-own-network.md`](../../docs/build-your-own-network.md): the whole project, start to finish.
- [`../../docs/adding-a-phone.md`](../../docs/adding-a-phone.md), [`../../docs/household-setup.md`](../../docs/household-setup.md), [`../../docs/remote-updates.md`](../../docs/remote-updates.md).
- [`../../docs/protocol.md`](../../docs/protocol.md): how phones talk to the relay. [`../../server/README.md`](../../server/README.md): the relay.
- [`../../docs/debugging.md`](../../docs/debugging.md): when something doesn't work.
