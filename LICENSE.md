# Licence

Spottisphone is free to use, copy, change and share for **non-commercial** purposes. Commercial use is not allowed.

This makes it "source-available" rather than "open source" in the strict sense: the Open Source Definition doesn't allow a non-commercial condition.

| What | Folders | Licence |
|---|---|---|
| Software: the firmware, the relay server and the tools | `firmware/`, `server/`, and any `*.py`, `*.mjs`, `*.sh` or `*.ino` file elsewhere (such as the board's build scripts) | [PolyForm Noncommercial License 1.0.0](https://polyformproject.org/licenses/noncommercial/1.0.0/) |
| Hardware designs: the board files, netlist, Gerbers, parts lists, phone wiring notes and diagrams | `hardware/` (apart from scripts) | [Creative Commons Attribution-NonCommercial-ShareAlike 4.0 International (CC BY-NC-SA 4.0)](https://creativecommons.org/licenses/by-nc-sa/4.0/) |
| Documentation and the Spottisphone name and logo as used here | `docs/` and every `README.md` | [CC BY-NC-SA 4.0](https://creativecommons.org/licenses/by-nc-sa/4.0/) |

Required Notice: Copyright (c) 2026 the Spottisphone authors (https://github.com/spottisphone/spottisphone)

## What this means in practice

- You may build phones and a relay for yourself, your family, your friends, a school, a club or a charity, and change anything you like.
- You may share your changes. Hardware and documentation changes must be shared under the same licence (CC BY-NC-SA 4.0). Software you pass on must carry the PolyForm Noncommercial terms (or a link to them) and the notice above.
- You may not sell Spottisphone phones, boards, kits or a relay service, or use any of this in a commercial product or service, without permission. Ask if you'd like to.
- Credit the project when you share it (a link to this repository is enough).

The full licence texts at the links above are the binding terms; this summary isn't.

## Things that are not covered

- **Spoken prompts.** No voice recordings are included. Make your own with `firmware/spottisphone/tools/make_prompts.py` (it can use your computer's text-to-speech or your own recordings); you're responsible for the licence of whatever voice you use.
- **Third-party parts.** The ESP32 Arduino core, ArduinoJson, KiCad's libraries, Node.js and the Let's Encrypt root certificates built into the firmware keep their own licences.
