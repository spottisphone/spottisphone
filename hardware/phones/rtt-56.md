# RTT 56

A Belgian rotary desk phone with a black metal shell and gilt scrollwork.
It was the first phone built on the rev B board.
Its metal shell made it the Wi-Fi test case.

General method: [the guide](README.md).

## What it is

| | |
|---|---|
| Model | "RTT 56 B", painted under the base plate. RTT was the Belgian state telephone service. |
| Maker | Probably the Bell Telephone Manufacturing Company, Antwerp (inferred from "Bell Telephone" in the scrollwork, not from a label) |
| Dial | Rotary, stamped `E 22786 A` and `B-61` |
| Case | Metal shell (not magnetic, so not steel), steel chassis and base plate |
| Extras | An ivory button on the front |
| Wiring diagram | Printed inside the base plate, with a wire-colour table |

Keep solvents and contact cleaner off the outside. Gilt like this rubs off easily.

## What's inside

It comes apart in three parts:

1. **The base plate:** perforated steel, with the circuit diagram printed inside.
2. **The chassis:** a grey-painted steel plate.
   - Underneath: a screw terminal block, a twin-coil bell with a long clapper rod, two gongs, and the hook switch (a stack of about eight leaf springs).
   - On top: the speech coil (`DQ 2260 A`), capacitors including a grey box (probably the ringer capacitor), and a laced wiring loom.
3. **The shell,** with the cradle and the dial. The dial stays in the shell, on a cloth-covered cord.

The printed diagram shows a 3-wire handset.
The fitted handset cord is a newer 4-core one, so go by what's fitted, not by the diagram.

## Wire pairs and measurements

The meter's leads read 0.7 Ω. It's subtracted below.

| Pair | Wires | Reading |
|---|---|---|
| Hook | Brown and grey, on the spring stack | Closed lifted, open resting |
| Dial pulse | Orange and yellow | About 0 Ω at rest, flickers to `1` running back |
| Dial off-normal | Blue and red | `1` at rest, about 0 Ω while pulled round |
| Ivory button | Light blue and brown | Not used |
| Bell | Orange and grey | 1008 Ω with its wires freed (160 Ω still in circuit) |
| Earpiece | Blue and yellow (handset cord) | 26 Ω. Marked `4042 H` and `4T M 60/1` |
| Microphone | Red and white (handset cord) | An electronic insert. It read open. |
| Line cord | Red and white | 2 cores |
| Each pair to the chassis | | `1` |

The bell has a magnet at its armature, so it's polarised.

Dial speed, measured on the board: 9.6–9.9 pulses a second, breaks of 65–68 ms, makes of 36–37 ms (63–65 % break).
A 0 runs home in 1.12–1.13 s.

## How it's wired

| Board | Pin | Phone wire |
|---|---|---|
| J1 Power | 1 +5 V | Line cord red |
| | 2 GND | Line cord white |
| J6 Inputs | 1 Hook | Hook brown |
| | 2 Dial pulse | Dial orange |
| | 3 Off-normal | Dial blue |
| | 4 Button | Not connected |
| | 5 GND | Dial yellow and red, joined |
| | 6 GND | Hook grey (not the bell's grey) |
| J4 Handset | 1 Mic + | Handset red (capsule +) |
| | 2 Mic − | Handset white (capsule −) |
| | 3 Earpiece + | Handset blue |
| | 4 Earpiece − | Handset yellow |
| J3 Bell | 1 A | Bell orange |
| | 3 B | Bell grey |
| J5 LED | 1–4 | LED anode, red, green, blue |
| u.FL | | External antenna, out of the back |

## What was changed

- **Removed:** the speech coil and the grey box beside it. Bagged and labelled with the phone.
- **Kept:** the terminal block, as the anchor for the cords.
- **The ivory button** came out with its guide block (marked `13`). Its hole took the light. No other button was fitted; the board's BOOT button opens test mode with the case open.
- **Microphone:** the old electronic insert came out. It needs line power, and gave no response on the board. An electret capsule went in, in a stack of 54 mm foam discs.
- **Line cord:** spliced to a USB-C lead with the 5.1 kΩ resistor in its plug.
- **Antenna:** a copper-tube dipole on a 20 cm lead, out of the back with the cords.

### Space

At least 35 × 58 × 35 mm, where the speech coil and the grey box were.
The dial sits above that space, so check nothing touches it with the shell on.
How the board was finally fixed wasn't recorded.

### The light

The 5 mm LED jams partway into the keyhole-shaped button hole from inside, and is then only visible from some angles.
So it sits on top of the hole instead.
Each leg is sleeved in thin heat-shrink up to the LED's base, which also insulates the legs from the metal shell.
The legs are hot-glued from inside.
Meter each leg to the shell afterwards: it must read open.

### The microphone

The mouthpiece cup is 54 mm across and 28 mm deep.
The stack, from the bottom:

1. About seven plain discs, each notched at the edge, notches lined up.
2. One disc with a 10 mm hole and a 3 mm channel to the edge.
3. One disc with just the hole.

The capsule sits face up, flush with the top, with the cap about 1 mm clear. Nothing is glued.

Inside the handset, the insert's wire colours don't match the cord's.
Meter from the cord's red core to each of the insert's two wires to find which is which.

| Test | Speech above background |
|---|---|
| Capsule loose | 36 dB |
| In the foam stack, cap on | 48 dB |

## The bell

At the board's 8.8 V, the left gong rings and the right one thuds.
Every pulse from about 25 ms strikes.
Below about 15 ms the rod doesn't move.
So there's no quiet crossing.

The fix is to set the right side to `muted`.
Its short pulse moves the rod back with a soft thud, and the left gong does the ringing.
With 20 ms crossings the repeated-ring ringtones were silent.
With 35 ms every ringtone plays all its rings, each with a small thud before it.

| Side | Sound | Strike | Cross | Recover |
|---|---|---|---|---|
| Left | `rings` | 60 ms | 35 ms | 500 ms |
| Right | `muted` | 60 ms | 35 ms | 400 ms |

Settle 250 ms, beat 450 ms.

## What went wrong, and how it was solved

| Problem | Cause | Fix |
|---|---|---|
| The hook read `resting` all the time | Twisted joins on the old wire didn't hold | Old wire cleaned to bright copper, and every join soldered |
| The bell was silent on the first try, with no driver fault | A bell join or the J3 plug wasn't making contact | It sounded later, once the joins and plug had been handled. Reflow the joins and check J3 is fully in. (The boost's output read 4.69 V at rest and about 8.7 V during pulses, so the board was fine.) |
| No sound from the old microphone | A line-powered electronic insert | Replaced by an electret capsule |
| Weak Wi-Fi with the case closed: −67 to −69 dBm, two of three pings lost | The metal shell | An external dipole out of the back (below) |
| Hiss and a whine near 3 kHz in recordings | The wall charger | Find a quieter charger. On the same cord, the wall charger gave hiss of 33 against 11–15 on a laptop's USB-C port. |
| The bell sounds a little muted | Its position once the case is closed | Accepted |

## Wi-Fi in a metal case

The stick-on antenna inside the closed shell gave −67 to −69 dBm, and lost pings.

The fix:

- A copper-tube dipole antenna on a 20 cm lead.
- The lead goes out of the back beside the cords.
- It's cable-tied inside at the cord exit, so a tug can't reach the u.FL socket.
- The last 5–6 cm, the part that radiates, hangs clear of the metal and the line cord.
- Put the board's top edge (where the u.FL socket is) within about 10 cm of the cord exit, so the 20 cm lead reaches.

| Antenna | Case | Signal | Pings lost |
|---|---|---|---|
| Stick-on inside | Closed | −67 to −69 dBm | 2 of 3 |
| Dipole outside | Open | −47 to −48 dBm | 0 of 20 |
| Dipole outside | Closed, on its own cord | −38 to −40 dBm | 0 of 30 |

## Result

- Power from the line cord: 4.80 V at J1 on a meter. The firmware's own 5 V reading said 4.31–4.33 V, about 0.5 V low.
- Every test passed with the case closed: hook, all ten digits, ringtones, earpiece (level 1) and the microphone.
- A 2-minute message recorded with no gaps, clicks or clipping. The wall charger's background noise was the one thing left to fix.
