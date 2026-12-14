# Ericsson rotary (cream; model not recorded)

A cream Ericsson rotary desk phone with a red dial centre.
Its exact model number wasn't recorded.
It's the tightest phone so far, its bell needs more than 5 V, and its handset cord had only three cores.

General method: [the guide](README.md).

## What it is

| | |
|---|---|
| Maker | Ericsson. Model not recorded. |
| Case | Plastic, opened by a single screw at the back. The base is steel (magnetic). |
| Dial | Rotary, 5 wires |
| Bell | One coil, two gongs with different notes, a min–max volume slider underneath |
| Handset cord | 3 cores (black, red, yellow): the mic and earpiece share black |
| Line cord | 3 cores (yellow, black, red). It had been cut. |
| Wiring diagram | Stuck inside the case |

## What's inside

- **The old network board,** with screw terminals 1–16, the induction coil (a red winding in a grey two-part core), a capacitor and resistors.
- **The hook switch:** a spring set under a clear cover, wired to the old board's terminals 9 and 10 through the board.
- **The bell coil,** a bare pink-copper winding beside the gongs, with black and yellow leads. Don't mistake it for the induction coil.
- **A button** inside, seen in the survey. It isn't used.
- **The dial,** on the front plate.

## Wire pairs and measurements

| Pair | Wires | Reading or test |
|---|---|---|
| Hook | Old-board terminals 9 and 10 | 20.2 Ω lifted, open resting, measured on the old board |
| Dial pulse | Red and blue | Every digit decodes |
| Dial white–blue | | Closes for the whole wind-up, then once per pulse. **Not off-normal.** |
| Dial yellow–brown | | A separate spring set at the dial's edge. Not used. |
| Bell | Black and yellow | Silent at 5 V. A 9 V battery dinged both gongs, one each way round. |
| Line cord | Red, black, yellow | Red and black used |

On the old board, the dial's red sat alone on terminal 15, and blue and yellow shared a tag on terminal 14.
That's how a pulse contact sits in a line, which pointed to red–blue as the pulse pair before the board confirmed it.

Dial speed, measured on the board: 7.3–8.3 pulses a second, breaks of 70–83 ms, makes of 51–58 ms (57 % break).
That's slow, probably a tired mainspring, but every digit decodes.

| Handset part | Size |
|---|---|
| Earpiece cup | 41.6 mm across, 29 mm deep at most. Cap 45.3 mm. |
| Mouthpiece cup | 45.4 mm across, with a plastic mount inside 26.7 mm across and 7.6 mm deep |

The earpiece's resistance wasn't measured.

### Space

The tightest of the four phones:

- **Space A:** with the old board and a coil at the front out, a thin space at least 12 mm high, 37 mm deep and about 91 mm across. (In the end the old board stayed.)
- **Space B:** on one side, about 40 × 40 × 35 mm.

The board went at the back, where the induction coil had been.
How it was fixed wasn't recorded.

## How it's wired

| Board | Pin | Phone wire |
|---|---|---|
| J1 Power | 1 +5 V | Line cord red |
| | 2 GND | Line cord black (yellow covered) |
| J6 Inputs | 1 Hook | Under the screw of old-board terminal 9 |
| | 2 Dial pulse | Dial red |
| | 3 Off-normal | Not connected |
| | 4 Button | Not connected |
| | 5 GND | Dial blue |
| | 6 GND | Under the screw of old-board terminal 10 |
| J4 Handset | 1 Mic + | New cord pink (capsule +) |
| | 2 Mic − | New cord white (capsule −) |
| | 3 Earpiece + | New cord blue |
| | 4 Earpiece − | New cord yellow |
| J3 Bell | 1 A | Bell black |
| | 3 B | Bell yellow |
| J5 LED | 1–4 | LED anode, red, green, blue |
| u.FL | | Stick-on antenna inside the case |

Dial white, yellow and brown are covered and not used.

## What was changed

### The dial: stalled short of rest

The dial stopped just before it was fully home, and needed a push for the last bit.
The off-normal spring's bent hook was catching on the lip of the cam disc.

1. Cleaning the meeting point with IPA didn't free it.
2. A trace of light machine oil on the lip's slope, wiped almost dry, didn't either.
3. **Bending the hook clear fixed it.** The hook's hanging part was bent with fine pliers, gripped below the spring blade. It was bent, not cut, so it can be undone.

After that it ran home on its own.
Keep an eye on it: if the hook still brushes the lip, the stall could come back with wear.
Off-normal isn't wired on this phone, so the bent hook costs nothing.

### The old board stays

The hook springs reach terminals 9 and 10 through the old board, so it can't come out.

- **The induction coil came out** for room. The hook still worked afterwards (5 presses, 5 releases), so the coil wasn't in its path.
- **The bell's black and yellow leads were freed** from the old board. Then the 8.8 V boost can't reach the hook input.
- **Nothing else leads from terminals 9 or 10.** That was checked before the bell went on.
- **The bell coil stays.** It's the bare pink-copper one.

### The hook joins: screw terminals

The hook wires run to terminals 9 and 10 from underneath the old board.
Soldering straight to them would have meant lifting the board out again.
So J6's two hook leads are clamped under those two screws:

1. Crimp pin cut off, 5–8 mm stripped, twisted and tinned.
2. Wrapped clockwise round the screw's shank, so tightening pulls it in.
3. A dab of solder on the terminal. It didn't take well. (For a retry: scrape the terminal bright, use flux, and a bigger tip at about 370 °C.)
4. Without solder, the clamp is enough with three things: the tinned wire wrapped clockwise, strain relief a few centimetres away, and a drop of nail varnish over each screw head so it can't turn.

### The handset cord: 3 cores to 4

The old cord's black was shared by the mic and the earpiece.
The board's earpiece amp drives both of its wires, so it can't share one with the mic.

1. A new 4-core coiled cord (an RJ10 handset cord) had both plugs cut off. Its cores are yellow, blue, pink and white.
2. At the handset: the earpiece gets blue and yellow on its two terminals, and nothing else.
3. Inside the handset there's a terminal plate, with two wires running on through the handle to the mouthpiece. The mic needs two wires of its own: pink and white, either joined to those two wires (freed from every other terminal) or run through the handle themselves.
4. At the base: the new cord anchored the same way as the old one, so a tug pulls on the anchor and not the joins.

### Microphone

An electret capsule, soldered before its first test.
The mouthpiece's own plastic mount and a foam stack were both options; exactly how it was finally mounted wasn't recorded.

| Mic test | Speech above background |
|---|---|
| Capsule loose | 38.6 dB |
| Mounted, case closed | 37.3 dB |

It passed on the first try, with the lowest background noise of the four phones.

### Line cord

Red to +5 V, black to GND, yellow covered.
4.95 V at the board.
The board stayed up through rings on the cord alone.

### Light

An LED through a hole in the shell.
Which hole wasn't recorded: an existing button hole was the first choice, otherwise a drilled 5 mm hole at the front.
All four colours showed in order.

## The bell

**Turn the volume slider underneath to maximum first.**
At its minimum, the hammer may not reach the gongs.

At 5 V the bell is silent.
At 9 V, from a battery, both gongs ding.
At the board's 8.8 V:

| Gong | Result |
|---|---|
| Left | Rings, 31–32 dB over the room, for 1–2 s |
| Right | Only clicks, even at 150 ms |

The profile:

| Side | Sound | Strike | Cross | Recover |
|---|---|---|---|---|
| Left | `rings` | 200 ms | 100 ms | 500 ms |
| Right | `none` | | | |

## What went wrong, and how it was solved

| Problem | Cause | Fix |
|---|---|---|
| The dial stalled just short of rest | The off-normal spring's hook caught on the cam disc's lip | Hook bent clear (not cut). Cleaning and oil didn't help. |
| White–blue looked like off-normal | It's the other side of the pulse springs: it closes during wind-up and once per pulse | White covered; J6 pin 3 left empty |
| Solder wouldn't take on the hook's screw terminals | Not known. For a retry: scrape the terminal bright, use flux and more heat. | Clamped joins with tinned wire, strain relief and nail varnish |
| The bell was silent at 5 V | This bell needs more voltage | The board's 8.8 V boost. Left gong rings. |
| The earpiece was silent at first | A wiring fault in the handset (what exactly wasn't recorded) | Fixed. Then level 3, the loudest needed so far. |
| A 3-core handset cord | Mic and earpiece share a wire | A new 4-core cord |

Before that wiring fault was found, these checks split the problem:

1. Is the earpiece a loose capsule on two spring contacts? Then it only connects with its cap screwed on.
2. Touch an AA battery across its own two terminals. A working earpiece clicks.
3. Hold a pair of wired earbuds' plug (tip and sleeve) on J4's earpiece leads, with the cord off. If the earbuds beep, the board is fine, and the fault is in the earpiece or the handset's wiring.

### Unresolved: the earpiece cuts in and out

After the phone was moved to its new home, the earpiece played about 2 s of perfect sound, then about 2 s of silence, over and over.
There was no crackle, and wiggling the cords made no difference.
It had played perfectly that morning.

**The cause isn't confirmed.**
The best guess is the earpiece amp protecting itself: it cuts its output when it overheats or sees too much current, and switches back on when it recovers.
Something partly shorting an earpiece wire to ground, or the two wires to each other, would do exactly that.
A knock in transit could cause it.

Places to look, most likely first:

1. **The board has shifted onto metal.** The base is steel and the mounting holes are tied to ground. Nothing metal may touch the board's underside or pins.
2. **A handset-cord join near the board:** insulation slid back, or a stray strand.
3. **The earpiece's two terminals in the handset:** a stray strand, or a terminal touching metal.
4. **The board itself.** Only if the first three find nothing.

A useful test: the dial tone is made by the processor, not read from storage.
If the dial tone also cuts out, the cause isn't a damaged message file.

## Result

- Every test passed with the case closed, on its own line cord: hook, all ten digits, ringtones, earpiece (level 3) and the microphone.
- Wi-Fi with the case closed: −38 to −48 dBm, 30 of 30 pings back, with a stick-on antenna inside the plastic case.
- The earpiece fault above appeared later and is still open.
