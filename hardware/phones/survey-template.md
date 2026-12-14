# Phone survey: template

Copy this file for each phone, and fill it in as you survey it.
The steps follow the [survey in the guide](README.md#step-by-step-survey).
Write `?` for anything you haven't checked yet, and come back to it.

Meter tips: touch the probes together first and subtract that reading. Free each pair from the old circuit before you trust it. `1` on the display means open.

## 1. The phone

| | |
|---|---|
| Make and model | |
| Markings on the base | |
| Country and year, if known | |
| Case material (plastic / metal shell / steel base) | |
| Dial type (rotary / pulse keypad / tone keypad) | |
| Extra buttons (recall, earth, blank) | |
| Ringer volume wheel or slider? | |
| How the case opens (screws, clips) | |
| Wiring diagram inside? Where? | |
| Anything loose once opened (bell, spacers) | |

## 2. Photos to take (for your own records)

Tick each one off.

- [ ] The outside: front, back, base and its label
- [ ] Inside, before anything is touched
- [ ] Every terminal row, close enough to read each colour
- [ ] Any wiring diagram inside the phone
- [ ] The hook switch's springs
- [ ] The dial's back, and its wires
- [ ] The bell: coils, armature, gongs
- [ ] The old network board, both sides if it comes out
- [ ] The handset opened: earpiece, mouthpiece, terminal plate
- [ ] The line cord where it enters the case, and its anchor
- [ ] The space left once the network parts are out, with a ruler in shot
- [ ] Where the board went, and how it's fixed (after the build)
- [ ] Where the light and antenna went (after the build)

## 3. Terminal map

One row per wire. Add rows as needed.

| Terminal | Wire colour | Goes to | Keep / free / remove |
|---|---|---|---|
| | | | |
| | | | |
| | | | |
| | | | |
| | | | |
| | | | |

Meter lead resistance: ______ Ω

## 4. Hook switch

| | |
|---|---|
| Where it is (own bracket / on the old board / through its terminals) | |
| Pair chosen (wire colours or terminals) | |
| Reading, handset lifted (200 Ω) | |
| Reading, handset resting | |
| Closed when lifted? (must be yes) | |
| How the wires are fixed (solder tags / screw terminals) | |

## 5. Dial

### Rotary dial

Number of wires: ______  Colours: ____________________

Measure every pair on 200 Ω, three ways. With 5 wires there are 10 pairs.

| # | Pair | At rest | Held at the finger stop | Running back |
|---|---|---|---|---|
| 1 | | | | |
| 2 | | | | |
| 3 | | | | |
| 4 | | | | |
| 5 | | | | |
| 6 | | | | |
| 7 | | | | |
| 8 | | | | |
| 9 | | | | |
| 10 | | | | |

| | |
|---|---|
| Pulse pair (about 0 Ω at rest, flickers running back) | |
| Off-normal pair (changes while off rest), if any | |
| Shared wire, if any (goes to GND) | |
| Any pair that closes during wind-up and once per pulse (not off-normal) | |
| Runs home on its own from 1 and from 0, ten times? | |
| Speed on the board (pulses a second, break %) | |

### Keypad

| | |
|---|---|
| Chip part number | |
| Row, column and common pins (from its datasheet) | |
| Key map confirmed with the meter? | |
| Extra keys | |

### Spare button

| | |
|---|---|
| Pair closed when pressed | |
| Use it (J6 pin 4), or use its hole for the light? | |

## 6. Bell

| | |
|---|---|
| One coil or two? Link between them? | |
| Outer wire colours | |
| Coil reading with wires freed (2k or 20k) | |
| Reading still in circuit, for comparison | |
| Magnet on the armature (polarised)? | |
| 9 V check: dings each way? | |
| Which gongs ring, and which thud | |
| Volume wheel or slider set to maximum? | |
| Ringer capacitor found (to remove) | |

### Pulse timings (measured on the board)

| | Left | Right |
|---|---|---|
| Shortest pulse that strikes every time (ms) | | |
| Strike setting (about 1.5 ×) | | |
| Quiet crossing range (ms) | | |
| Quiet crossing setting (middle of the range) | | |
| Recovery after a strike (ms) | | |
| Sound (`rings` / `muted` / `none`) | | |

Settle: ______ ms  Beat: ______ ms  Swap: yes / no

Profile saved with `POST /phone`? ______

## 7. Handset

| | |
|---|---|
| Handset cord cores (count at both ends) | |
| Each core checked end to end? | |
| Earpiece pair (colours) | |
| Earpiece reading (200 Ω) | |
| AA battery click? | |
| Second earpiece? Its reading | |
| Microphone type (carbon / electronic insert) | |
| Microphone reading | |
| Mouthpiece cup: diameter and depth | |
| Mic mounting (foam stack / holder / other) | |
| Volume level chosen (1–4) | |
| Speech above background, test 3 (dB) | |
| 4-core cord needed? | |

Cord cores to J4:

| J4 pin | Job | Core colour |
|---|---|---|
| 1 | Mic + | |
| 2 | Mic − | |
| 3 | Earpiece + | |
| 4 | Earpiece − | |

## 8. Line cord

| | |
|---|---|
| Number of cores, and colours | |
| Each core checked end to end? | |
| +5 V core(s) | |
| GND core(s) | |
| Spare cores: covered, or doubled up? | |
| USB-C lead reads +5 V in a charger (20 V DC)? | |
| Strain relief (cable tie / original anchor) | |
| Voltage at J1, board on cord power, USB unplugged | |
| Firmware's 5 V reading (about 0.5 V lower) | |

## 9. Old network board

| | |
|---|---|
| Does it carry the hook switch? | |
| Does it carry the bell? | |
| Decision (remove / keep and strip / keep, coil out) | |
| Wires freed from it | |
| Parts removed and bagged | |

## 10. Space and mounting

| | |
|---|---|
| Free space (length × width × height, mm) | |
| Where the board goes | |
| How it's fixed (nylon standoffs / foam / VHB) | |
| Anything metal under it? (must be no) | |
| Lead routes longer than about 13 cm (need extending) | |

## 11. Wi-Fi

| | |
|---|---|
| Antenna type and position | |
| Distance from steel base and gongs | |
| Signal, case open (dBm) | |
| Signal, case closed (dBm) | |
| Pings lost out of 30, case closed | |
| Signal where the phone will live (dBm) | |

## 12. Light

| | |
|---|---|
| Where it goes (existing hole / drilled) | |
| Seen across the room? | |
| Test 5: red, green, blue, white in order? | |

## 13. Decisions and results

| Decision | Choice | Why |
|---|---|---|
| Old board | | |
| Board position and mounting | | |
| Antenna | | |
| Light position | | |
| Handset cord | | |
| Spare button | | |
| Bell profile | | |
| Earpiece volume level | | |

| Test | Result |
|---|---|
| 1 Dial | |
| 2 Hook | |
| 3 Mic | |
| 4 Earpiece | |
| 5 Light | |
| 6 Bell | |
| 7 Wi-Fi | |
| 0 Run all, case closed | |

## 14. Problems and fixes

| Problem | Cause | Fix |
|---|---|---|
| | | |
| | | |
