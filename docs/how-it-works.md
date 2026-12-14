# How Spottisphone works

Spottisphone turns old telephones into a private voice-message network for a few households. Lift the handset and new messages play. Dial 0 to record one for everyone. A light shows when something new has arrived, and the phone's own bell rings a short pattern that tells you who it's from.

This page explains the system in plain words. For the step-by-step build, see [build-your-own-network.md](build-your-own-network.md).

![Diagram: phones in several households talk to one relay server; the relay keeps the messages, serves a status page and signed firmware, and is backed up off the server](diagrams/architecture.svg)

## The parts

**The phones.** Each phone is a secondhand telephone with a small custom board inside: an ESP32-S3 microcontroller, a microphone amplifier, an earpiece amplifier, a driver for the original bell, and an RGB light. It runs from a USB-C power supply and joins the household's own Wi-Fi (2.4 GHz). There is no operating system and no SD card. The dial or keypad, the hook switch and the bell are the phone's own; the microphone and earpiece inserts are replaced so that every phone sounds the same. See [the carrier board](../hardware/board/README.md) and [converting phones](../hardware/phones/README.md).

**The relay.** One small program (`server.mjs`, Node 22, no packages) on a small Linux server, behind a web address you own, such as `relay.example.org`. It keeps the messages in a SQLite database and a folder of WAV files. Phones never talk to each other: each one sends its recordings to the relay and asks it every 30 seconds for anything newer. See [relay-server-setup.md](relay-server-setup.md) and [the server README](../server/README.md).

**You, the builder.** You build and flash the firmware, give each phone its key, run the relay, and keep the private key that signs firmware updates. That key stays on your own computer.

Every phone runs the same firmware, built once per phone with its number (1 to 9) compiled in. Phone 3 is `spottisphone-03` on the network, offers a setup network called `Spottisphone-03`, and is `p03` on the relay by convention.

## Using a phone

The whole interface is one rule: lift the handset and new messages play; otherwise dial one digit.

| You do | The phone does |
|---|---|
| Lift the handset, something new waiting | A short pause and a soft "ding-dong", then each new message, oldest first, announced: "From Household A, this morning". Then a dial tone |
| Lift the handset, nothing new | A dial tone. After 20 s with nothing dialled, a spoken hint: "Dial 1 for the latest message, or 0 to record one" |
| Dial 1 | The most recent message (your own included) |
| Dial 2 to 9 | The 2nd to 9th most recent |
| Dial 0 | "Record your message after the tone", a beep, then up to 2 minutes. Hang up to send |
| Dial 0 while recording | Throws the recording away and starts again |
| Dial 999, 112 or 911 within 5 s | "This phone can't make calls or reach emergency services" |
| Hang up | Ends anything, at any time |

More detail:

- **A message counts as heard** only if it plays to the end. Hang up halfway and it stays new, and the light stays on.
- **Heard is per phone.** Once anyone in a household hears a message, that phone stops showing it. Others in the house can still dial it up.
- **Recording:** a double beep warns 10 s before the 2-minute limit. At the limit you hear an end tone and "Message sent". The clunk of the handset going down is trimmed off. After 15 s without speech the recording stops by itself. With less than about half a second of speech it is quietly thrown away, so a handset knocked off the hook sends nothing.
- **Your own messages** never light up or ring your own phone.
- **Offline:** if the phone can't reach the relay, you hear a 400 Hz on-off tone instead of the dial tone. You can still record: the message waits on the phone and goes when the connection is back.
- **The spoken prompts** ("From ...", "this morning", the hint, "Message sent") are short recordings stored on each phone. You record them yourself, so the phones speak in a familiar voice. A household with no name clip yet is announced by the "ding-dong" alone.
- **Rotary phones** work the same way: dialled digits behave exactly like keypad digits.

## When a message arrives

At its next check-in a phone sees the new message, downloads it and keeps it. Then, outside quiet hours:

- **the bell** rings the sender's ringtone once, a short pattern of single dings (no "ring ring"). Lifting the handset stops it;
- **the light** shows the sender's own colour and flash pattern until the message is heard.

Each household in the family list has its own ringtone, colour and flash pattern, so you can tell who it's from without lifting the handset. Ringtones are written in letters that work on any bell: `A` is the phone's best bell sound, `B` its second, and `.` a rest; for example `A.AA`. Each phone plays them with whatever its bell can do.

## The light

| Light | Meaning |
|---|---|
| Off | All good, nothing new |
| A sender's colour and flash pattern | A new message from them. With several senders, the light takes turns |
| Warm orange, slow fade in and out | A new message from someone not in this phone's family list |
| Amber, 1 s on, 1 s off | Offline: no Wi-Fi, or the relay hasn't answered for 2 minutes. Recordings wait on the phone |
| Blue, pulsing | Setup: no Wi-Fi saved yet. The phone's setup network is open |
| Blue, steady | A test or job is running (bench use) |
| Red, steady | Hardware fault: no sound or no storage. Needs a look |

When there are new messages and the phone is also offline, amber takes a turn with the senders' colours.

"What colour is the light?" is the first question to ask when someone says their phone isn't working. See [debugging.md](debugging.md).

## Quiet hours

During quiet hours the bell stays silent for new messages and the light dims to 15 %. Messages still arrive and still show. The relay sets the hours for every phone (`quiet_start` and `quiet_end`, whole hours, 22 and 7 by default), and each phone applies them in its own local time. Equal values mean no quiet hours. A phone keeps the last hours it was given, so it behaves the same while offline.

## Store and forward

Recording never waits for the network, and nothing is lost when the network goes away.

1. **A recording is saved on the phone first,** with the phone's own message number, and put in an outbox that survives a restart or a power cut.
2. **At its next check-in** (as soon as the phone is idle) it uploads everything in its outbox, oldest first. The relay recognises a repeat of the same upload, so a retry never makes a duplicate.
3. **Then it asks the relay** for messages newer than the last one it has. The reply also carries the current settings (poll interval, quiet hours) and any firmware update on offer.
4. **It downloads each new message** from the other phones and keeps it in its own storage (up to 30 messages, kept 30 days; the oldest heard ones go first). So playback is instant on lift, and still works if the internet drops later.
5. **If the relay can't be reached,** the phone keeps trying, sooner at first, then at the poll interval. Messages for it wait on the relay.

Nothing network-related happens during a call, a ring or a test, so playback never stutters. If someone lifts the handset during a check-in, the rest waits.

A phone that joins the network late, or comes back after a long outage, fetches the messages the relay received in the last 30 days (`retention_days`), all marked new.

## Wi-Fi

A phone remembers up to three networks and joins the strongest access point it can see, which suits mesh systems and extenders. It never forgets a network because it failed. When the Wi-Fi goes away it retries for ever, more slowly over time (up to once a minute). After 10 minutes offline (or 2 minutes after power-up if it hasn't joined yet) it also opens its own setup network, so a household with a new router or password can enter the new details from a mobile without pressing anything. New details are tried before they are saved. When the phone is back, it tells the relay how long the outage lasted and why.

The ESP32-S3 only uses 2.4 GHz Wi-Fi. Almost every home router offers it alongside 5 GHz.

## Bench mode and household mode

A phone starts in **bench mode**: a test web page, a firmware upload page and network upload, all on your own Wi-Fi, for building and testing. That is not safe in someone else's home. Before a phone leaves you switch it to **household mode**: nothing listens on the household's network at all, the setup network uses the phone's own random password (written on its card), and the phone will only talk to an `https://` relay. Firmware then changes only by USB or by a signed update from the relay. See [household-setup.md](household-setup.md) and [security.md](security.md).

## Updates

Most changes never need new firmware: the poll interval, quiet hours, how long messages are offered, the households on the relay, and the relay itself can all change without touching a phone. For the rest, a phone can fetch new firmware through the relay, but installs it only if it carries your signature, is built for that phone, and has a higher version number. A new version runs on trial and goes back to the old one by itself if it doesn't work. See [remote-updates.md](remote-updates.md).

## What the relay does

- Accepts messages from known phones, each request signed with that phone's own key, and numbers them in order.
- Answers each phone's regular "anything newer than message N?" with up to 20 messages at a time, plus the settings.
- Serves the audio, and signed firmware builds when you offer one.
- Keeps every message. Nothing is deleted unless you set `delete_after_days`.
- Notices a phone that keeps downloading the same message without saving it, and holds it back for a while to spare the household's broadband.
- Shows a **status page** (password protected): each phone's last check-in, firmware, Wi-Fi signal and outages, and every message with a player. A household without a phone can listen here.
- Shows a **debug view** (its own logins) for whoever helps you look after the network: each phone's recent requests and the relay's log, without the audio.

## What the relay sees

The relay is the one place that sees everything, so run it somewhere you trust (see [security.md](security.md)). It holds:

- **every message's audio,** stored as plain WAV files (end-to-end encryption is planned but not built);
- who sent each message (the household name of the phone that uploaded it), when it was recorded and how long it is;
- for each phone: its public IP address, firmware version, uptime, Wi-Fi signal, the name of the household's Wi-Fi network, its channel and access point, how many networks it knows, its Wi-Fi outages, how many messages are waiting to send, and which message it has reached;
- in its log: every upload, download and refused request.

It never sees the household's Wi-Fi password, and it doesn't know whether or when anyone listened to a message.

## Limits worth knowing

- 2 minutes per message.
- Up to nine phones per network (numbers 1 to 9), and six named households in each phone's family list. Anyone else is announced as "From someone".
- 30 messages on each phone, kept 30 days. The relay keeps everything.
- 2.4 GHz Wi-Fi only.
- It can't make or receive phone calls, including emergency calls.
- No sending from a web page yet: a household without a phone can listen on the status page but not reply.
