# Adapting a telephone

This guide shows how to turn an old telephone into a Spottisphone.
It works for most desk phones with a bell, a hook switch and a dial.
It explains how to survey a phone, and how to connect each of its parts to the board.

The board is the rev B carrier board: [`../board/README.md`](../board/README.md).
The firmware is in [`../../firmware/spottisphone/`](../../firmware/spottisphone/README.md).
For the whole system, see [`../../docs/how-it-works.md`](../../docs/how-it-works.md) and [`../../docs/build-your-own-network.md`](../../docs/build-your-own-network.md).

Four phones have been built so far.
Each has its own page with real wire colours, readings and mistakes:

- [Socotel S63](socotel-s63.md): the first build, a French push-button phone.
- [RTT 56](rtt-56.md): a Belgian rotary phone with a metal shell.
- [GPO 746](gpo-746.md): a British rotary phone.
- [Ericsson rotary](ericsson-rotary.md): a cream Ericsson rotary phone.

Use [`survey-template.md`](survey-template.md) to record your own phone as you go.

## Contents

- [Before you start](#before-you-start)
- [Step-by-step survey](#step-by-step-survey)
- [Which connector](#which-connector)
- [The hook switch](#the-hook-switch)
- [The dial](#the-dial)
- [The bell](#the-bell)
- [The handset](#the-handset)
- [The line cord as a USB-C power lead](#the-line-cord-as-a-usb-c-power-lead)
- [The old network board](#the-old-network-board)
- [Space and mounting](#space-and-mounting)
- [Metal cases and Wi-Fi](#metal-cases-and-wi-fi)
- [The light](#the-light)
- [Joining wires that last](#joining-wires-that-last)
- [Testing as you go](#testing-as-you-go)
- [Common problems and fixes](#common-problems-and-fixes)
- [The phones built so far](#the-phones-built-so-far)

## Before you start

### Tools

| Tool | What it's for |
|---|---|
| Digital multimeter | Finding wire pairs, measuring coils, checking voltages. A cheap one is fine. |
| Temperature-controlled soldering iron | Joins, and the microphone capsule (360 °C or less). |
| Solder, flux, a damp sponge or brass wool | Clean joints. |
| Heat-shrink sleeving: thin, and adhesive-lined | Insulating joins, and sealing cord splices. |
| Wire strippers and flush cutters | Old cords and new leads. |
| Small flat and cross-head screwdrivers | Case screws and terminal screws. |
| Hot glue gun | Holding the light, leads and microphone in place. |
| Isopropyl alcohol (IPA) and cotton buds | Cleaning contacts and old wire. |
| Light machine oil | Dial pivots only. |
| Masking tape, a drill, 2 mm and 5 mm bits | A hole for the light, if there isn't one. |
| String and a ruler or calipers | Measuring space and lead routes. |
| A 9 V battery and an AA battery | A quick bell check and an earpiece check, before anything is wired to the board. |
| A phone camera | Photos of every terminal before you undo it, for your own records. |

The parts for each phone are listed in [`../board/parts.md`](../board/parts.md).
Per phone you need the board and its leads, an electret capsule, some 3 mm closed-cell foam, a common-anode RGB LED, a 2.4 GHz antenna with a u.FL plug, and a USB-C lead.
Some phones also need a 4-core handset cord.

### Safety

- **Never plug a converted phone into a telephone socket.** Its cord carries 5 V. A telephone line's voltages would damage the board.
- **Don't plug an unconverted phone into a line while you survey it.** Ringing voltages can give you a shock.
- **Unplug power before you plug or unplug any connector.**
- **Never touch a battery to the bell while it's wired to the board.** Do the battery checks first, with the wires free.
- **Solder in a ventilated room.** Let joints cool before you handle them.

### Meter basics

| What you're checking | Meter setting | What you'll usually see |
|---|---|---|
| Hook, dial and button contacts | 200 Ω | About 0 Ω closed, `1` open |
| Earpiece | 200 Ω | A few tens of ohms |
| Bell coil | 2k or 20k | Several hundred ohms to about 1 kΩ |
| Carbon microphone | 2k | A few hundred ohms, wandering as you tap it |
| Each wire to the metal chassis | 20k | `1` (no leak) |
| Power from a USB-C lead | 20 V DC | +5 V with the red probe on +5 V |

- A `1` at the left of the display means over range. On the resistance ranges, that means open.
- Touch the probes together first. That reading is the leads' own resistance, often 0.5–0.7 Ω. Subtract it from small readings.
- **Free a pair's wires from the old circuit before you trust a reading.** Other parts in the path give odd results. One bell read 160 Ω in circuit and 1008 Ω with its wires freed.
- Tens of ohms on a closed contact is fine. The board's inputs only need "near zero" or "open".

### Keep, reuse, replace

| Keep and reuse | Replace | Remove |
|---|---|---|
| The case, bell, hook switch and dial | The microphone (always) | The induction coil (speech transformer) |
| The earpiece (usually) | The wall plug, with a USB-C lead | The ringer capacitor |
| The handset cord, if it has 4 cores | A 3-core handset cord | Any network board that doesn't carry the hook or bell |
| The line cord | | |

Don't cut anything until the survey is finished.
Bag and label every part you take out, with the phone.

## Step-by-step survey

Fill in [`survey-template.md`](survey-template.md) as you go.
Take photos of each step for your own records.

1. **The outside.** Note the model and any markings on the base. Look for a ringer volume wheel or slider, and any extra buttons. Find the case screws.
2. **Open the case.** Support the bell as you undo the base screws: on one phone, the bell and its spacers came loose. Note where each spacer went.
3. **Look for a wiring diagram.** Many phones have one printed inside the base or stuck inside the shell. Photograph it. It may not match what's fitted (one showed a 3-wire handset, but a 4-core cord had been fitted later).
4. **Map the terminals.** Photograph every terminal row before you touch it. Write down each wire colour and where it goes.
5. **Find the hook pair.** See [The hook switch](#the-hook-switch).
6. **Find the dial pairs.** See [The dial](#the-dial).
7. **Measure the bell.** Free its two outer wires and measure the coil. Try the 9 V check. See [The bell](#the-bell).
8. **Check the handset.** Count the cord's cores. Measure the earpiece. Note the microphone type and the mouthpiece's size. See [The handset](#the-handset).
9. **Check the line cord.** Count its cores and check each one end to end. See [The line cord](#the-line-cord-as-a-usb-c-power-lead).
10. **Decide about the old board.** Does it carry the hook switch or the bell? See [The old network board](#the-old-network-board).
11. **Measure the space** left once the network parts are out. See [Space and mounting](#space-and-mounting).
12. **Check the case material.** Plastic or metal decides the antenna. See [Metal cases and Wi-Fi](#metal-cases-and-wi-fi).
13. **Choose where the light goes.** See [The light](#the-light).
14. **Write down your decisions** at the end of the template. Then start building, one connector at a time.

## Which connector

All the board's connectors are JST GH, 1.25 mm pitch, with latches.
Each is a different size, so no plug fits another's socket.
The leads that come with the board are 15 cm long.

| Phone part | Board connector | Pins | Notes |
|---|---|---|---|
| Line cord (5 V from USB-C) | **J1 Power** | 1 = +5 V, 2 = GND | J2, the board's own USB-C socket, is for flashing and bench power only. |
| Hook switch | **J6 Inputs** | 1 = hook, 5 or 6 = GND | Closed = handset lifted. |
| Dial pulse contacts | **J6 Inputs** | 2 = dial pulse, 5 or 6 = GND | Closed or open at rest: both work. |
| Dial off-normal contacts | **J6 Inputs** | 3 = off-normal, 5 or 6 = GND | Optional. The firmware only logs it. |
| Spare button | **J6 Inputs** | 4 = button, 5 or 6 = GND | Optional. |
| Bell coil(s) | **J3 Bell** | 1 = A, 3 = B | Pin 2 is empty. |
| Microphone (electret) | **J4 Handset** | 1 = mic +, 2 = mic − | Mic − is ground. |
| Earpiece | **J4 Handset** | 3 = earpiece +, 4 = earpiece − | Neither wire goes to ground. |
| RGB light (common anode) | **J5 LED** | 1 = +5 V, 2 = red, 3 = green, 4 = blue | Pin 5 is empty. |
| Wi-Fi antenna | **u.FL socket** | | On the board's top edge. |

![Connection map: each phone part on the left is wired to its pins on the board's connectors on the right](diagrams/connection-map.svg)

**Where two contacts share a wire, that shared wire goes to GND.**
Every switch input has a 10 kΩ pull-up to 3.3 V, so a closed contact reads as "on".

**Check every plug's pin 1 before you push it in.**
With the board parts side up and the module at the top, pin 1 is:

| Connector | Pin 1 end |
|---|---|
| J1 | The end nearer the USB-C socket |
| J3, J5 | The bottom end |
| J4 | The end nearer the left edge |
| J6 | The top end |

On the first build, two plugs went in the wrong way round after a misleading photo.
Finding that took about two weeks.
A quick check: with the power off and the plugs in, the GND pins of J1, J6 and J4 pin 2 all read about 0 Ω to the board's GND pad.

## The hook switch

### What to look for

The hook switch is a stack of leaf springs, pushed by a plunger or lever in the cradle.
Each pair of springs is either closed or open when the handset rests.
You want a pair that is **closed when the handset is lifted**.

Where it lives varies:

- On its own bracket, with wires to a terminal strip (the most common).
- Built into the old network board, at the side (the GPO 746).
- Under a clear cover, wired through two of the old board's terminals (the Ericsson).

![Hook spring stack: with the handset resting, pair A is open and pair B closed; with it lifted, pair A closes and pair B opens](diagrams/hook-spring-stack.svg)

### Finding the pair

1. Free the wires of the pair you're testing from the old circuit, or test right at the springs.
2. Set the meter to 200 Ω.
3. Measure with the handset resting, then lifted. Press the plunger by hand if that's easier.
4. Pick the pair that reads about 0 Ω lifted and `1` resting.

Up to a few tens of ohms closed is fine.
One phone read 20.2 Ω through its old board, and it worked.

The firmware reads a closed hook contact as "lifted".
There is no setting to invert this.
If your phone only has a pair that opens when lifted, look for another pair first.
Failing that, it needs a one-line change in the firmware.

### Connecting

- One wire to **J6 pin 1**, the other to **J6 pin 5 or 6** (GND).
- Hook inputs are debounced in the firmware (30 ms), so spring bounce doesn't matter.

### Common problems

- **The hook always reads the same.** Check the GND wire at the hook end. On the first build, it had come loose.
- **Solder won't take on a screw terminal.** Some hook wires are clamped under screws. Wrap a tinned wire clockwise under the screw head, tighten it, add strain relief, and dab nail varnish on the screw.
- **The old board stays.** Make sure no 5 V or bell voltage can reach its terminals. Free every wire you use from the old circuit.

**Test:** test mode, test 2 (hang up, then lift again). Or watch the serial log for `HOOK closed` and `HOOK open`.

## The dial

### Rotary dials

A rotary dial has two sets of contacts:

- **Pulse contacts.** Closed at rest. They open once for each pulse as the dial runs home. A 3 gives three breaks; a 0 gives ten.
- **Off-normal contacts.** They change state while the dial is away from rest. On most dials they're open at rest.

![Rotary dial: the pulse contacts break once per pulse as the dial runs home, while the off-normal contact stays closed from wind-up until rest](diagrams/rotary-dial-contacts.svg)

A dial usually has 4 or 5 wires.
Some have extra spring sets: a second off-normal pair, or an edge spring set.

#### Finding the pairs

With 5 wires there are 10 pairs.
Measure each one on 200 Ω, three ways:

1. At rest.
2. Held round at the finger stop (a pencil in the 0 hole keeps it there).
3. Running back.

What you'll see:

| Pair | At rest | Held at the stop | Running back |
|---|---|---|---|
| Pulse | About 0 Ω | About 0 Ω | Flickers to `1` |
| Off-normal | `1` | Closed (0–30 Ω) | Closed |
| Unrelated wires | `1` | `1` | `1` |

On one dial, the off-normal pair read 24 Ω closed. That's fine.

**Watch for a pair that closes for the whole wind-up and once per pulse on the way back.**
That's the other side of the pulse springs, not off-normal.
On the Ericsson, that pair was first wired as off-normal by mistake.

#### Connecting

- Pulse pair: **J6 pin 2** and GND.
- Off-normal pair: **J6 pin 3** and GND. It's optional. Digits decode from the pulses alone.
- If the two pairs share a wire, that wire goes to GND.

The decoder learns which way the pulse contact rests, after 0.6 s.
So a pulse pair that is open at rest works too.

#### Dial speed

A standard dial gives 10 pulses a second.
The decoder accepts breaks of 20–150 ms, and ends a digit after 250 ms back at rest.
A contact held away from rest for more than 150 ms counts as held, not dialled.

The four built phones measured:

| Phone | Pulses a second | Break |
|---|---|---|
| RTT 56 | 9.6–9.9 | 63–65 % |
| GPO 746 | 9.2–9.3 | 72–74 % |
| Ericsson | 7.3–8.3 | 57 % |

The slow Ericsson dial (probably a tired mainspring) still decodes every digit.

The rotary decoder is on by default on rev B.
Turn it on or off with `POST /dial?on=1` or `on=0`, or serial `d`.

#### Servicing a dial

- One drop of light machine oil on each pivot.
- No oil on the contacts, and none in the governor's cup. The governor brakes by friction.
- No WD-40 and no grease.
- A dial faster than about 11 pulses a second probably has oil in its governor.
- Clean dirty contacts with IPA on a cotton bud.

#### A dial that stalls short of rest

On the Ericsson, the dial stopped just short of rest.
The off-normal spring's hook was catching on the lip of the cam disc.
Cleaning with IPA and a trace of oil didn't help.
Bending the hook clear of the lip fixed it.
Bend it gently. Don't cut it.

**Pass:** pulled round from 1 and from 0, the dial runs home on its own, ten times in a row.

**Test:** test mode, test 1 (dial 1–9 and 0 once each, then press the button). The serial log prints each digit with its pulse timing.

### Push-button keypads

**The rev B board reads a rotary dial. It has no keypad inputs.**

Push-button phones come in two kinds:

- **Pulse keypads.** A chip turns key presses into dial pulses. In principle its pulse output could drive J6 pin 2. This hasn't been tried. Such chips are usually powered from the telephone line, so they would need their own supply.
- **Tone (DTMF) keypads.** A chip turns key presses into tones. The keys form a matrix of rows and columns wired to that chip.

The first build (Socotel S63) has a tone keypad with a TCM5089 chip.
The chip was removed, and the keypad's seven lines plus common were tapped at its pads.
Each key pulls one row line and one column line to the common line.
So an earlier, hand-built board (rev A) could read the seven lines with pull-ups, without scanning.
Its board files aren't published.
The firmware still supports it with `REV_B 0`.

To survey a keypad anyway:

1. Find the keypad's chip and read its part number.
2. Look up its datasheet for the row, column and common pins.
3. Press each key and meter between pads to confirm the map.
4. Note any extra keys (recall, earth, a 13th key).

Converting a keypad phone today needs extra inputs.
That isn't covered by rev B.

### Spare buttons

Some phones have a recall or earth button, or a blank button.
It can go to **J6 pin 4** and GND.

- Find a pair that closes when the button is pressed.
- A short press acts as the keypad's `*` key.
- Held 2 s with the handset lifted, it opens test mode.
- In test mode it ends the dial test and repeats the last test.

It's optional.
None of the three rev B phones has one wired.
With the case open, the board's own BOOT button does the same job.
Hold BOOT 2 s with the handset down for bench test mode.
On the RTT 56, the button came out and its hole took the light.

## The bell

### What to look for

- **One coil or two.** Twin coils are joined in series by a short link. Use the two outer wires and leave the link.
- **An armature with a permanent magnet.** That makes it a polarised bell.
- **A clapper rod between two gongs.**
- **A volume wheel or slider.** At its minimum, it can stop the bell completely.
- **A ringer capacitor.** It may be a grey or metal box nearby. It comes out.

### Measuring the coil

1. Free the bell's two outer wires from the old circuit.
2. Set the meter to 2k (or 20k).
3. Expect several hundred ohms or more. The two bells measured so far read about 1 kΩ.

| Phone | Coil | Reading |
|---|---|---|
| Socotel S63 | One coil | 980 Ω |
| RTT 56 | Two coils, about 500 Ω each | 1008 Ω (160 Ω before its wires were freed) |
| GPO 746 | Two coils with a link | Not recorded |
| Ericsson | One coil | Not recorded |

A `1` means a broken lead or coil. Check the leads first.

### The 9 V check

Do this before anything is connected to the board.

1. Turn the volume wheel or slider to maximum.
2. Touch a 9 V battery across the two outer wires for a moment.
3. Swap the battery round and touch it again.

A polarised bell dings once each way.
Some bells are silent at 5 V and ring at 9 V.
That's why the board boosts the bell supply to about 8.8 V while it rings.

### How a polarised bell rings

![A polarised bell on an H-bridge: pulse A drives current one way and strikes the left gong, pulse B the other way and strikes the right; a short quiet pulse moves the rod back without a strike](diagrams/polarised-bell-h-bridge.svg)

- The magnet biases the armature. **The direction of the current picks the gong.**
- The bell **latches**: the rod stays on the side it was last driven to.
- A pulse towards the side it's already on does nothing.
- So to strike the same gong twice, the rod must first move back across.
- A short **quiet crossing** pulse moves the rod across without a strike.
- The firmware tracks which side the rod is on. It crosses quietly first when it needs to, so every strike sounds.

The board drives the bell with an H-bridge (a DRV8833).
A boost converter makes about 8.8 V for it, only while the bell rings.
Every pulse ends with a 5 ms brake.
Pulses are capped at 500 ms.

### Which gong rings

Often only one gong rings cleanly.
The other may thud, because the clapper rests on it, or it's choked, or it's bent.
For each side, you choose one of:

| Setting | Meaning |
|---|---|
| `rings` | A clear ring. Ringtone letter `A` uses the side that rings. |
| `muted` | A thud or click. Usable as a second sound, or just for moving the rod. |
| `none` | No gong, or it does nothing at all. |

On the built phones:

| Phone | Left gong | Right gong |
|---|---|---|
| Socotel S63 | Muted thud | Rings |
| RTT 56 | Rings | Muted thud |
| GPO 746 | Rings (about 2.45 kHz, about 1.5 s) | Rings (about 7 kHz, about 15 dB louder, about 0.7 s) |
| Ericsson | Rings (1–2 s) | Only clicks |

Before you give up on a quiet gong:

- Set the volume wheel or slider to maximum.
- Check nothing touches the gongs: wires, foam, the board.
- Check each gong is tight on its post.
- On many phones the gongs sit on off-centre mounts. Turning one moves it nearer the clapper. (Not tried on the built phones.)

### Measuring pulse timings

Every bell needs its own timings.
Measure them with raw pulses, then save them as the phone's **bell profile**.

Send raw pulses from the phone's web page (`/pulse`, `/seq`) or the serial monitor.
For example, `{L200 50 R30}` on serial (or `POST /seq?s=L200 50 R30`) means: left 200 ms, wait 50 ms, right 30 ms.
See the [firmware README](../../firmware/spottisphone/README.md) for the full list.

Decide which gong you call left; as seen from the front is easiest.
If a left pulse strikes the right gong, set `swap=1` in the profile (or swap the two J3 wires).

1. **Volume to maximum.**
2. **Shortest strike, each side.** Put the rod on the far side first with a long pulse. Then try a short pulse towards the gong. Go up 10 ms at a time until it strikes every time.
3. **Strike setting** = about 1.5 × that shortest strike.
4. **Quiet crossing, each side.** Find the range of pulses that move the rod across without a strike. Use the middle of that range.
5. **Recovery.** After a strike, how long before a pulse the other way works every time? The clapper can take 150–200 ms just to reach the far gong.
6. **Save the profile** with `POST /phone`, or on the web page.

The profile's fields:

| Field | Meaning |
|---|---|
| `lsound`, `rsound` | `rings`, `muted` or `none` |
| `lstrike`, `rstrike` | Strike pulse, ms |
| `lcross`, `rcross` | Quiet crossing pulse, ms (at least 10) |
| `lrecover`, `rrecover` | Wait after a strike on this side before striking the other, ms |
| `settle` | Wait after a quiet crossing, ms |
| `beat` | Time per ringtone letter, ms |
| `swap` | `1` if left and right are reversed |

Some bells have no quiet crossing.
On the RTT 56, every pulse from about 25 ms struck, and below about 15 ms nothing moved.
There, the right side is set to `muted`, and its short pulse moves the rod back with a soft thud.

The built phones' profiles:

| Phone | Left | Right | Settle, beat |
|---|---|---|---|
| Socotel S63 | muted: strike 200, cross 100, recover 500 | rings: strike 150, cross 50, recover 400 | 250, 450 |
| RTT 56 | rings: strike 60, cross 35, recover 500 | muted: strike 60, cross 35, recover 400 | 250, 450 |
| GPO 746 | The Socotel S63's timings (not measured) | | |
| Ericsson | rings: strike 200, cross 100, recover 500 | none | |

### Connecting

- The bell's two outer wires go to **J3 pin 1** and **J3 pin 3**. Pin 2 is empty.
- Either way round works. Use `swap` to fix left and right.
- If the old board stays, free the bell's wires from it. Then the boost voltage can't reach the hook circuit.

### Common problems

- **Silent.** Check the volume wheel. Reseat J3 and reflow the joints (that fixed the RTT 56's first try). Make sure the wires are freed from the old circuit.
- **Silent at 5 V, fine at 9 V.** Normal for some bells. The board's boost handles it.
- **Sounds muted once the case is closed.** Something may touch a gong. Move wires and foam away.
- **The bell came loose when the base was opened.** Refit it with all its spacers.

**Test:** serial `[` (right), `]` (left) and `p` (right, left, right), or test mode, test 6.

## The handset

### The earpiece

Old phones have moving-iron earpieces.
The two measured so far read 17 Ω and 26 Ω.

The board's earpiece amp (a MAX98357A) drives both wires: it's bridge-tied.
**Neither earpiece wire may go to ground**, or to the microphone's −.
The minimum load is 4 Ω.

**Checks:**

1. Meter the earpiece's two wires on 200 Ω. Expect a few tens of ohms.
2. Touch an AA battery across them. You should hear a click.
3. To test the board itself, hold a pair of wired earbuds' plug on J4's earpiece leads (tip on one, sleeve on the other), with the cord off them.

**Volume.** The firmware has four volume levels.
The RTT 56 and GPO 746 use level 1. The Ericsson uses level 3.

**Second earpieces.** Some phones have a listening earpiece for a second person.
The first build wired it in parallel with the main one: 17.0 Ω and 17.9 Ω gave about 8.7 Ω.
Keep the total at 4 Ω or more.

### The microphone

**Replace the microphone, always.**

- **Carbon microphones** read a few hundred ohms, and the reading jumps as you tap them. They need tens of milliamps from the line, and hiss.
- **Later electronic inserts** read open on a meter. They need line power too. One fitted to the RTT 56 gave no response on the board.

The replacement is a small electret capsule: PUI AOM-5024L-HD-F-R, 9.7 mm across, 5 mm deep.

- **Polarity.** The − pad is the one joined to the metal case by a track. It reads about 0 Ω to the rim.
- **− goes to J4 pin 2. + goes to J4 pin 1.**
- **Soldering.** 360 °C or less, 2 s a pad, no pressure on the front.
- **Leads.** Thin flexible wire, 8–10 cm, twisted together.

#### Mounting it in a foam stack

![Before: a large carbon capsule in the mouthpiece cup. After: the electret capsule in a stack of foam discs, face up, just under the cap](diagrams/electret-mic-replacement.svg)

1. Measure the mouthpiece cup: its diameter and depth.
2. Press a sheet of 3 mm closed-cell foam over the cup and trim a disc to a snug fit. Draw round it for the rest.
3. Cut a 10 mm hole in two discs, for the capsule. In one of them, also cut a 3 mm channel from the hole to the edge, for the leads.
4. Cut a notch at the edge of every other disc.
5. Stack the plain discs with their notches lined up. Then the one with the channel, then the one with just the hole.
6. Run the leads along the channel and down the notches.
7. Seat the capsule face up, flush with the top. The cap should sit about 1 mm clear. Nothing needs glue.
8. If the mic test shows no sound at all, swap + and −.

| Phone | Cup | Stack |
|---|---|---|
| RTT 56 | 54 mm across, 28 mm deep | 54 mm discs |
| GPO 746 | About 58 mm across, about 37 mm deep (from the cap's edge) | About 12 discs of 58 mm |
| Ericsson | 45.4 mm across | The mouthpiece's own plastic holder |

The first build mounted the capsule on the old centre spring, on an insulating spacer, with hot glue.
That worked, but the cap resonated near 900 Hz.
A firmware equaliser fixed it: −9 dB at 900 Hz and a +4 dB shelf at 1.8 kHz.

#### Noise

Test mode's test 3 reports how far your speech is above the background noise.
The built phones gave 22.5 to 48 dB, and all were accepted.

- **Solder every join.** Twisted joins passed the mic test once in eight tries on one phone. Soldered, they passed.
- **Try another charger.** A wall charger added hiss and a whine near 3 kHz on one phone.
- **Keep the mic leads twisted** and away from the bell wires.

### The handset cord: why four cores matter

![Handset cords: with three cores, the mic and earpiece share a wire, which can't go to both J4 pin 2 and pin 3; with four cores, the mic and earpiece each have their own pair](diagrams/handset-cord-3-vs-4-core.svg)

Many old handsets use 3 cores: the mic and earpiece share one.
That doesn't work with the board, because the earpiece amp drives both of its wires, and the mic's − is ground.

1. Count the cores at both ends of the cord.
2. Check each core end to end on 200 Ω.
3. Find the earpiece pair: a few tens of ohms. Every other pair reads `1`.
4. Don't trust the colours. Meter them.

If the cord has only 3 cores, fit a 4-core coiled cord.
A 4P4C (RJ10) handset cord with its plugs cut off works.
Inside the handset, give the mic two wires of its own.
The earpiece's two terminals must carry its two wires and nothing else.

**Test:** test mode, test 4 (earpiece) and test 3 (mic).

## The line cord as a USB-C power lead

The phone keeps its own line cord.
A short USB-C lead is spliced onto its wall end, in place of the old plug.

![The line cord as a USB-C lead: a USB-C charger, a plug with a 5.1 kΩ resistor inside, a staggered splice, the original line cord, a cable tie inside the case, and J1](diagrams/line-cord-usb-c.svg)

**A USB-C charger only switches its 5 V on when it sees a 5.1 kΩ resistor** from the plug's CC pin to ground.
That resistor can't go on the board, because a 2-core cord has no CC wire.
So it must be in the plug.
Use a USB-C lead or plug made with the resistor built in.
The first build used a USB-C breakout board at the wall end, which was awkward.

Steps:

1. **Cut off the old wall plug.** From now on the cord must never go into a telephone socket. Label it.
2. **Count the cores.** Check each end to end on 200 Ω: well under 1 Ω each.
3. **Find +5 V on the USB-C lead.** Plug it into a charger, meter on 20 V DC across its two cores. When the meter reads +5 V, the core under the red probe is +5 V.
4. **0 V means no resistor in the plug.** Use a different lead. Some USB-C pigtail leads have none, so look for one whose description says 5.1 kΩ.
5. **Splice.** Stagger the two joints 15–20 mm apart. Put small heat-shrink on each. Then put adhesive-lined heat-shrink over the whole join, 10–15 mm onto each cable.
6. **Spare cores.** Cut them back and cover each one. Or double them up with + and − if the voltage sags.
7. **Strain relief.** A cable tie inside the cord entry, or the phone's original cord anchor.
8. **Test with the board's own USB unplugged.** The board's reverse-polarity guard only works then.

**Aim for 4.8 V or more at J1.** A thin or long cord loses voltage.

| Phone | Cores | +5 V | GND | At J1 |
|---|---|---|---|---|
| Socotel S63 | 4 | White and pink | Yellow and blue | Not recorded |
| RTT 56 | 2 | Red | White | 4.80 V on a meter |
| GPO 746 | 6 | Red | Black | About 4.2–4.3 V (estimated) |
| Ericsson | 3 | Red | Black | 4.95 V |

The board's 5 V monitor reads about 0.5 V low on cord power.
The RTT 56 read 4.80 V on a meter and 4.31–4.33 V in the firmware.
The GPO 746 worked through rings at its lower voltage.

## The old network board

The network board holds the speech circuit: the induction coil, a capacitor, resistors and a terminal strip.
It usually comes out.
It stays if it carries the hook switch or the bell.

| Situation | What to do | Example |
|---|---|---|
| Nothing you need is on it | Remove it. Keep a terminal block as a cord anchor if it helps. | RTT 56 |
| The hook is built into it | It stays. The new board sits on top, on standoffs or foam. | GPO 746 |
| The hook is wired through its terminals | It stays. Take the hook wires from those terminals. Remove the induction coil for room. | Ericsson |

When the old board stays:

- **Free every wire you use from the old circuit.** Then nothing else is in the path.
- **5 V must never reach the old board's terminals.**
- **Free the bell's wires from it,** so the boost voltage can't reach the hook circuit.
- **Nothing on the old board may touch the back of the new one.**

The induction coil is usually the biggest part.
On the Ericsson it was a red winding in a grey core.
Its bell coil, with pink copper wire, stayed.
The hook still worked after the induction coil came out.

## Space and mounting

The board is 34 × 56 mm, and about 10 mm tall with the plugs in.
The plugs come off its edges, so leave room around it for the leads to bend.

- Measure the free space once the network parts are out.
- You need about 35 × 58 mm of floor. Allow about 20 mm of height if you use standoffs.
- Keep it clear of the clapper, the dial mechanism and the hook's moving parts.

| Phone | Space found |
|---|---|
| RTT 56 | At least 35 × 58 × 35 mm, after removing the speech coil and capacitor |
| Ericsson | The tightest of the four. The board went at the back, where the induction coil had been. |

### Mounting

- The board has two M2 holes at its top corners, 27.6 mm apart and 3.2 mm in from the corners.
- **The holes are tied to ground. Use nylon standoffs, not brass.** Many bases are steel.
- Put a foam pad under the other end.
- Or fix the whole board on 3 mm foam with VHB tape.
- **Nothing metal under the board.**
- Write down how you mounted it. On one build this wasn't recorded, which makes repairs harder.

### Lead lengths

The GH leads are 15 cm.
Lay string along each route: dial, hook, bell, handset cord, line cord, light.
Any route longer than about 13 cm needs a short extension of thin wire.

## Metal cases and Wi-Fi

The board has a u.FL socket for an external 2.4 GHz antenna.

- **Plastic case:** a stick-on antenna inside the shell.
- **Metal case:** the antenna outside, or it won't reach.

**Aim for −70 dBm or better with the case closed, and no lost pings.**
The phone's web page and serial status line show the signal strength.
To count lost pings, ping the phone 30 times from a computer on the same network.

| Phone | Case | Antenna | Signal, case closed |
|---|---|---|---|
| Socotel S63 | Plastic | Not recorded | About −47 dBm |
| RTT 56 | Metal shell, steel base | Stick-on inside | −67 to −69 dBm, with lost pings |
| RTT 56 | | A 2.4 GHz dipole on a 20 cm lead, out of the back beside the cords | −38 to −40 dBm, 0 of 30 lost |
| GPO 746 | Plastic | Stick-on inside the top | −47 to −54 dBm |
| Ericsson | Plastic, steel base | Stick-on inside | −38 to −48 dBm |

Placement tips:

- Keep the antenna at least 3 cm from a steel base and from the gongs.
- Stick it to the inside of the plastic top, not flat on the base.
- Route its lead away from the bell's wires.

**Check the signal where the phone will live.**
The GPO 746 read −47 to −54 dBm on the bench, but −81 to −87 dBm in its new home.
It once dropped offline for six hours there.

## The light

The light is a 5 mm common-anode RGB LED.
It shows whose message is waiting.

- **The longest leg is the anode.** It goes to **J5 pin 1** (+5 V).
- Red, green and blue go to pins 2, 3 and 4.
- On the LEDs used so far, the legs run red, anode, green, blue. Check yours.
- The board has the resistors. Each colour draws about 9 mA.
- Sleeve each leg up to the LED's body, so no two touch.
- In a metal case, meter each leg to the case afterwards: it must read open.

**Where it goes:**

1. **An existing hole first.** On the RTT 56, a spare button came out, and the LED went in its keyhole-shaped hole. It sits on top of the hole, with its legs sleeved and hot-glued from inside.
2. **Otherwise drill one.** Masking tape over the spot, a 2 mm pilot, then 5 mm, slowly, so the plastic doesn't crack. On the GPO 746 it's between the dial and the hook.
3. **Somewhere it's seen across a room.** The front of the phone is best.

A keypad window might take the light on a push-button phone.
That hasn't been tried.

**Test:** test mode, test 5, or serial `l`.
You should see red, green, blue, then white, in that order.
That also proves J5's plug is the right way round.

## Joining wires that last

- **Solder, don't twist.** Twisted joins on old wire failed on two phones.
- **Clean old wire to bright copper** before you solder it. Old copper tarnishes, and solder won't take.
- **Slide the heat-shrink on before you solder.**
- **Screw terminals where solder won't take:** a tinned wire wrapped clockwise under the screw, tightened, then nail varnish on the head.
- **Strain-relieve every cord** where it enters the case.
- **Cover each unused core** on its own.
- **Check each join** with the meter or a test before you close the case.

## Testing as you go

Connect one thing at a time, and test it before the next.
The [firmware README](../../firmware/spottisphone/README.md) covers test mode, the web page and the serial commands.
The [board README](../board/README.md) covers testing a new board.

1. **The board alone, on USB.** Follow the board's bring-up steps.
2. **J6: hook and dial.** Test 2 (hook), then test 1 (every digit, then the button or BOOT).
3. **J5: the light.** Test 5, or serial `l`.
4. **J4: the earpiece.** Test 4. Choose the volume level.
5. **J4: the microphone.** Test 3.
6. **J3: the bell.** Serial `[`, `]` and `p`. Then measure the timings and save the profile.
7. **J1: power from the line cord,** with the board's USB unplugged. Check the 5 V reading.
8. **Wi-Fi with the case closed.** Signal and pings.
9. **Close the case and run everything.** Test 0 runs all the tests. Its dial step needs a button: with the case closed and no spare button, run the tests from the web page instead.

Test mode: lift the handset and hold the spare button for 2 s.
With the case open, hold BOOT for 2 s with the handset down instead (bench test mode).

## Common problems and fixes

| Symptom | Likely cause | Fix |
|---|---|---|
| Rotary dial stops short of rest | The off-normal spring rubs or catches on the cam disc | Bend the spring's hook clear. Don't cut it. |
| Dial runs fast (over about 11 pulses a second) | Oil in the governor | Clean the governor. No oil there. |
| Dial runs slow (7–8 pulses a second) | A tired mainspring | Usually fine. The decoder accepts 20–150 ms breaks. |
| No digits at all | Wrong pair, or the decoder is off | Meter the pairs again. `POST /dial?on=1`. |
| A "digit" appears when you wind the dial up | A pair that closes during wind-up is on J6 pin 3 or 2 | Re-check the pairs three ways. |
| Hook always reads the same | A loose wire, or the wrong pair | Re-solder. Re-check the pair lifted and resting. |
| Hook works the wrong way round | A pair that opens when lifted | Use a pair that closes when lifted. |
| Keys or inputs do nothing | A plug in the wrong way round | Check pin 1 on every plug. |
| Bell silent | Volume at minimum, J3 not seated, or still wired through the old circuit | Volume up, reseat, free the wires. |
| One gong only thuds | The clapper rests on it, or it's choked | Check it's clear. Otherwise set that side to `muted`. |
| Every bell pulse strikes | No quiet crossing on this bell | Set one side to `muted`. |
| Left and right gongs reversed | Bell wires the other way round | `swap=1`, or swap the J3 wires. |
| Earpiece silent | A wiring fault, or a wire shared with the mic | Meter the earpiece pair at J4. Give it its own two cores. |
| Earpiece cuts in and out every couple of seconds | Possibly a partial short to ground, tripping the amp's protection (unconfirmed) | Check the earpiece wires' insulation and that neither touches metal or the mic's −. |
| Mic dead | An old carbon or electronic insert still fitted, or the capsule reversed | Fit the electret. − to J4 pin 2. |
| Mic hiss or whine | Twisted joins, a noisy charger, or leads near the bell wires | Solder. Try another charger. Reroute. |
| USB-C lead gives 0 V | No 5.1 kΩ resistor in its plug | Use a lead with the resistor built in. |
| 5 V low at J1 | A thin or long cord | Double up the spare cores, or shorten the cord. |
| Weak Wi-Fi or lost pings | A metal case, or the antenna near steel or the gongs | Move the antenna, or take it outside the case. |
| Light colours in the wrong order | J5 plug or LED legs mixed up | Check pin 1, and which leg is which. |

## The phones built so far

| | Socotel S63 | RTT 56 | GPO 746 | Ericsson rotary |
|---|---|---|---|---|
| Country | France (1987) | Belgium | UK | Not recorded |
| Dial | Tone keypad (rev A board) | Rotary | Rotary | Rotary |
| Case | Plastic | Metal shell, steel base | Plastic | Plastic, steel base |
| Old board | Stays (the hook contacts go into it) | Removed | Stays (carries the hook) | Stays (hook wired through it) |
| Handset cord | 4 cores | 4 cores | 4 cores | 3 cores, replaced |
| Line cord | 4 cores | 2 cores | 6 cores | 3 cores |
| Earpiece | 17 Ω, plus a second earpiece | 26 Ω | Not measured | Not measured |
| Bell | Right rings | Left rings | Both ring | Left rings |
| Wi-Fi, case closed | About −47 dBm | −38 to −40 dBm (antenna outside) | −47 to −54 dBm | −38 to −48 dBm |
| Page | [socotel-s63.md](socotel-s63.md) | [rtt-56.md](rtt-56.md) | [gpo-746.md](gpo-746.md) | [ericsson-rotary.md](ericsson-rotary.md) |

## Diagrams

The diagrams in [`diagrams/`](diagrams/) are made by [`diagrams/make_diagrams.py`](diagrams/make_diagrams.py).
It uses only Python's standard library.
Run `python3 make_diagrams.py` in that folder to rebuild them.
