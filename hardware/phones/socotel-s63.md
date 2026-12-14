# Socotel S63 (the first build)

A French push-button desk phone, and the first phone converted.
It was the test bed for everything that followed.

It's the only built phone with a keypad.
It runs on the earlier, hand-built **rev A** board, not rev B.
Rev A's board files aren't published, so read this page for the lessons rather than as a recipe.
The firmware still supports rev A with `REV_B 0`.

General method: [the guide](README.md).

## What it is

| | |
|---|---|
| Maker | Matra Communication, for the French state telephone service |
| Date | About 1987 (inferred from its circuit card's markings) |
| Version | FV, the tone-dialling version |
| Case | Plastic |
| Dial | 12-key tone keypad, plus a 13th white key beside `#` |
| Earpieces | The handset's, plus a second listening earpiece on its own cord |
| Bell | One polarised coil, two gongs, a toothed volume wheel |
| Line cord | 4 cores, with a UK plug fitted at some point |

## What's inside

- **The keypad board,** marked `MATRA S63 FV P4`. It carries a TCM5089 tone chip, a 3.579545 MHz crystal and a CD4538. Four wires join it to the main circuit card.
- **The main circuit card,** with screw terminals in groups. It carries capacitors, resistors, diodes, the speech transformer, and the hook switch's leaf contacts, whose tails go straight down into the card.
- **The hook switch:** a clear plastic slider pushes a stack of bronze leaf springs.
- **The bell:** one paper-wrapped coil with two pink wires, a pivoting armature, and a striker rod between two brass gongs.

## The terminals

| Terminal | Goes to | Wire |
|---|---|---|
| A1 | Mic, centre spring | Light blue |
| A2 | Earpiece T2 | Blue |
| A3 | Earpiece T1 | Red |
| A4 | Mic, rim spring | Light blue |
| Group B | Line cord | |
| C1 | Second earpiece T2 | Blue |
| C2 | Second earpiece T1 | Red |

The handset cord has four cores: two for the mic, two for the earpiece.

## Measurements

The meter's leads read 0.7 Ω. It's subtracted below.

| Part | Reading | Notes |
|---|---|---|
| Earpiece | 17.0 Ω | Cup 44.9 mm across, 34.9 mm deep |
| Second earpiece | 17.9 Ω | |
| Carbon microphone | 290 Ω, wandering to about 1 kΩ | Capsule 54.6 mm across, 18.2 mm thick. Cup 50.3 mm across, 16.8 mm from rim to springs |
| Bell coil | 980 Ω | Two pink wires |
| Hook, handset lifted | Closed | Released slider = closed |
| Hook, handset resting | Open | |

## What was changed

### Keypad

1. The four wires from the keypad board to the main card were disconnected.
2. The TCM5089 was removed.
3. Leads were soldered to its pads:

| Chip pad | Keypad line |
|---|---|
| 3, 4, 5 | Columns C1, C2, C3 |
| 14, 13, 12, 11 | Rows R1, R2, R3, R4 |
| 6 | Common |

Each key pulls one row line and one column line to common.
So the board reads the seven lines with pull-ups, and needs no scanning.
All twelve keys decode.

The 13th white key is probably recall.
Its contact was never traced, and it isn't used.

### Hook

Two leads were soldered to the hook's contacts under the card.
On rev A, the hook went through an inline 1 kΩ resistor.
The firmware reads closed as lifted, which suits this switch.

### Handset

- **Earpieces:** the main and second earpieces are wired in parallel: about 8.7 Ω together. That's above the amp's 4 Ω minimum.
- **Microphone:** the carbon capsule came out. An electret capsule sits on the old centre spring, on an insulating spacer, held with hot glue.
- **Mic gain:** this board ran its mic amp at 60 dB (rev B uses 40 dB).

### Bell

The bell was measured at 5 V (rev A has no boost converter).

| | Right gong | Left gong |
|---|---|---|
| Sound | Rings | A muted thud (probably the clapper resting on it) |
| Shortest strike | 80 ms | 120 ms |
| Quiet crossing | 45–55 ms | 90–110 ms |

- The clapper takes 150–200 ms to reach the left gong.
- Right then left needs a gap of at least 400 ms. Left then right needs 300–500 ms.
- A 9 V battery across the coil dings once each way.
- At its minimum, the toothed volume wheel silences the bell.

The saved profile, which is also the firmware's default:

| Side | Sound | Strike | Cross | Recover |
|---|---|---|---|---|
| Left | `muted` | 200 ms | 100 ms | 500 ms |
| Right | `rings` | 150 ms | 50 ms | 400 ms |

Settle 250 ms, beat 450 ms.

### Line cord

All four cores are used, doubled up:

| Job | Cores |
|---|---|
| +5 V | White and pink |
| GND | Yellow and blue |

A USB-C breakout board went on the wall end.
That was awkward. Later builds use a USB-C lead with the 5.1 kΩ resistor built into its plug.

### Mounting

Rev A is much bigger than rev B: 80 × 90 mm.
It's taped under the keypad board, component side down, with insulation between the two boards' solder sides.

## What went wrong, and how it was solved

| Problem | Cause | Fix |
|---|---|---|
| All the keys went silent | The two keypad plugs had been refitted the wrong way round, following an earlier photo that showed the opposite orientation | Plugs turned round. About two weeks of fault-finding went into this. The lessons: keyed connectors (rev B has them), and a photo of each plug's orientation on every build. |
| The hook stopped working | Its GND lead had come loose at the hook end | Re-soldered |
| A peak in the voice near 900 Hz | The mouthpiece cap resonates there | A firmware equaliser: −9 dB at 900 Hz, +4 dB shelf at 1.8 kHz |
| A carbon microphone is noisy and needs line current | Its design | Replaced by an electret capsule |

## Result

- All twelve keys decode, and the hook works.
- The right gong rings; the left gives a soft thud, so ringtones use the right.
- Wi-Fi about −47 dBm. Whether the case was closed for that reading wasn't recorded.

## Not recorded

- Where the light went.
- Which antenna it uses.
- How much of the main circuit card was stripped. It carries the hook contacts, so it stays.
- The voltage at the board on cord power.
