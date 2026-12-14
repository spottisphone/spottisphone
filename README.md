# Spottisphone

Old telephones turned into a private voice-message network for a family or a group of friends.

Lift the handset and your new messages play, each announced ("From Sam, this morning"). Dial 0 to leave a message for everyone. A light in the phone glows in the sender's colour when something new arrives, and the phone's own bell rings a short pattern for each sender. There are no screens, no apps and no accounts: each phone needs one USB-C cable and the household's Wi-Fi.

Inside each phone goes an ESP32-S3 on a small carrier board that drives the original earpiece, a new microphone, the dial or keypad, the hook switch, a light and the bell. The phones talk to a small relay server that you run yourself, which passes the messages between them.

The project was built for one family's households, and is shared so that others can build their own network, independently, and help improve it. It's designed to keep working for many years with as little looking after as possible.

## What's here

| Folder | What |
|---|---|
| [`docs/`](docs/README.md) | How it works, and the step-by-step guide to building your own network: start with [`docs/build-your-own-network.md`](docs/build-your-own-network.md) |
| [`hardware/phones/`](hardware/phones/README.md) | How to adapt almost any old telephone (rotary or push-button): surveying it, which wires do what, the bell, the handset, power. Worked examples from the phones built so far |
| [`hardware/board/`](hardware/board/README.md) | The carrier board (rev B): KiCad files made by script, ready-to-order Gerbers and assembly files, bring-up tests |
| [`firmware/spottisphone/`](firmware/spottisphone/README.md) | The phone's firmware (Arduino, ESP32-S3): call flow, recording, prompts, lights, ringtones, the self-tests, household mode and signed remote updates |
| [`server/`](server/README.md) | The relay server: one Node.js file with no packages, SQLite, a status page and a debug view, plus tools to add phones and to test with fake phones |

## Status

Four phones (a French push-button phone and three rotary phones from Belgium, the UK and Sweden) have been running in four households since December 2026. It works, and it's still a young project: expect rough edges, and read the [security notes](docs/security.md) before you rely on it. End-to-end encryption of the messages isn't built yet.

## Getting started

1. Read [how it works](docs/how-it-works.md).
2. Follow [build your own network](docs/build-your-own-network.md): boards, phones, firmware, the relay, then adding each phone.
3. If something goes wrong, see [debugging](docs/debugging.md).

## Licence

Free for non-commercial use: software under the PolyForm Noncommercial License 1.0.0, hardware and documentation under CC BY-NC-SA 4.0. See [LICENSE.md](LICENSE.md).
