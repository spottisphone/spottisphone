# Spottisphone carrier board, rev B

This is the board that goes inside each converted phone. It carries an ESP32-S3 module and everything the phone's own parts need: an amplifier for the earpiece, a preamp for an electret mic in the mouthpiece, inputs for the hook switch and rotary dial, a driver for an RGB light, and a boost converter and motor driver to ring the phone's own bell. It runs on 5 V from a USB charger, brought in through the phone's original line cord.

The board is 34 × 56 mm with four layers. Every part is surface-mount and sits on the top side, so a PCB assembly service such as JLCPCB can build it complete. You then only plug in the phone's wires, the LED and an antenna.

Licence: CC BY-NC-SA 4.0 (hardware files and these docs).

| Top | Back |
|---|---|
| ![Rev B board, top](renders/revB-3d-top.png) | ![Rev B board, back](renders/revB-3d-bottom.png) |

The back has the connector pinouts, the test-pad names and the mic-gain options printed on it, so you can wire a board without these docs to hand.

**In this folder**

| File | What it is |
|---|---|
| [`netlist.py`](netlist.py) | The circuit as data: every part, value, footprint, connection and LCSC part number. The source of truth for everything else. `python3 netlist.py` checks it |
| [`circuit.md`](circuit.md) | The circuit explained block by block, with the reasons for each value |
| [`parts.md`](parts.md) | The key parts, their LCSC numbers, and the stock check made before the first order |
| `kicad/` | The scripts that build the board from the netlist, and the finished board in `kicad/board/` |
| `order/` | Ready-made files for an assembly order: Gerbers, BOM and pick-and-place (CPL) |
| `renders/` | 3D views, each copper layer, and a card fit-check sheet |

## What it does

- **Controller:** an ESP32-S3-WROOM-1U-N16R8 module (16 MB flash, 8 MB PSRAM), soldered on. It has a u.FL socket for an external 2.4 GHz antenna, so the antenna can sit away from a metal case. RESET and BOOT buttons.
- **USB-C (J2):** for flashing, serial and bench power. It goes straight to the chip's own USB through an ESD protection array, so there's no USB-serial chip. 5.1 kΩ resistors on CC1 and CC2 let any USB-C host or charger switch its 5 V on.
- **Power in (J1):** 5 V from the line cord. A P-MOSFET guards against reversed wires, and a Schottky diode stops a charger on the cord pushing current back into a computer on USB-C. A 470 µF polymer tantalum capacitor and a TVS diode sit on the 5 V rail.
- **3.3 V:** an AP2112K low-dropout regulator (600 mA), which copes with 5 V sagging down a long cord.
- **5 V monitor:** a 100k/47k divider lets the firmware read the supply, to spot a weak charger or a long cord.
- **Earpiece:** a MAX98357A I2S class-D amp, run from 5 V, with ferrite beads and small capacitors on its outputs. The firmware mutes it except while a sound plays.
- **Mic:** a MAX9814 mic amp with automatic gain control, set to 40 dB. It has its own filtered supply and sits in its own corner, away from the amp and the bell boost. Its output is re-biased to about 1.5 V for the ESP32's ADC.
- **Bell:** an MT3608 boost converter makes 8.8 V, switched on only while the bell rings. A DRV8833 driver (one channel) pulses the bell coil both ways. Its fault output goes to a GPIO.
- **Light:** three AO3400A transistors switch a common-anode RGB LED, about 9 mA per colour.
- **Inputs:** four, each with a 10k pull-up, 1k in series and 10 nF at the GPIO: hook, dial pulse, dial off-normal and a spare button. A rotary dial's pulses (tens of milliseconds) pass untouched.

[`circuit.md`](circuit.md) has every value and why it was chosen.

## The board at a glance

- **Size:** 34 × 56 mm, 1.6 mm thick, 1.5 mm corner radius.
- **Mounting:** two M2 holes (2.2 mm), 3.2 mm in from the top corners. They're plated and joined to ground, so use **nylon** standoffs and screws: metal ones on a steel chassis would tie the board's ground to the case.
- **Height:** the GH connectors are the tallest parts at about 4.25 mm. The module is 3.3 mm and the 470 µF capacitor 3.1 mm. The back has no parts, only test pads, so it can sit on a piece of foam.
- **Layers:** top, parts and tracks; inner 1, a solid ground plane; inner 2, tracks with 3.3 V poured in the rest; bottom, tracks with ground poured in the rest.
- **Layout:** the module at the top, with its u.FL socket on the top edge. Each connector opens outwards: inputs on the left, LED and bell on the right, handset, USB-C and power along the bottom.

Leave about 10 mm beyond each connector's edge for the plug and the bend of its wires.

## Connectors

All the phone connectors are JST GH (1.25 mm pitch, latching). Each has a different number of pins, so no plug fits another's socket.

| Connector | Pin 1 | Pin 2 | Pin 3 | Pin 4 | Pin 5 | Pin 6 |
|---|---|---|---|---|---|---|
| **J1 Power** (2-pin) | +5 V from the line cord | Ground | | | | |
| **J3 Bell** (3-pin) | Bell wire A | (empty) | Bell wire B | | | |
| **J4 Handset** (4-pin) | Mic + | Mic − (mic ground) | Earpiece + | Earpiece − | | |
| **J5 LED** (5-pin) | +5 V (LED common anode) | Red cathode | Green cathode | Blue cathode | (empty) | |
| **J6 Inputs** (6-pin) | Hook | Dial pulse | Dial off-normal | Spare button | Ground | Ground |

**What goes on each:**

- **J1:** the two cores of the line cord. At the wall end, the cord needs a USB-C plug with a 5.1 kΩ resistor from CC to ground inside it, or a USB-C charger won't switch its 5 V on. The resistor can't go on this board: a 2-wire cord doesn't carry the CC line. [`../phones/README.md`](../phones/README.md) covers making the cord. Never plug a converted phone into a telephone socket: the cord now carries 5 V, and a telephone line's voltages would damage the board.
- **J3:** the bell coil's two wires. Which way round doesn't matter: the firmware sets the bell's sides (a "swap sides" setting).
- **J4:** the handset cord's four cores: the mic capsule on pins 1–2 (its case side to pin 2), the earpiece on pins 3–4. The amp drives both earpiece wires, so neither may connect to ground or to the mic. A handset with only three wires needs a 4-core cord.
- **J5:** a common-anode RGB LED, anode on pin 1. A common-cathode LED won't light.
- **J6:** each input is a switch to ground (pins 5 and 6). Closed reads as LOW. The firmware reads the hook as closed = handset lifted. The dial decoder learns whether the pulse contact rests open or closed, so either kind works. The spare button is optional: it opens test mode on a rotary phone. Without one, the board's BOOT button does the same job while the case is open.
- **J2 (USB-C):** flashing, the serial console and bench power.

**Test pads** on the back: TX (IO43), RX (IO44), GND, 3V3 and IO21 (a spare GPIO). There are no pin headers on the board. The firmware's serial console runs over USB-C, so you'll rarely need TX and RX.

**Pin 1 ends**, looking at the parts side with the module at the top: J1, the end nearer the USB-C; J4, the end nearer the left edge; J3 and J5, the bottom end; J6, the top end.

**Wire colours used on the prototypes** (any scheme works; this one keeps every phone the same): power red and black; otherwise the colour of the phone wire it joins, or the LED colour it drives; empty pins get no wire.

| Plug | Colours, pin 1 first |
|---|---|
| J1 | red, black |
| J3 | yellow, (empty), green |
| J4 | red, white, blue, yellow |
| J5 | white, red, green, blue, (empty) |
| J6 | green, white, blue, (empty or the button), black, black |

## GPIO map

| Signal | GPIO (module pad) | Notes |
|---|---|---|
| Hook | IO4 (4) | LOW = closed |
| Dial pulse | IO5 (5) | LOW = closed |
| Dial off-normal | IO6 (6) | LOW = closed |
| Spare button | IO7 (7) | LOW = pressed |
| I2S BCLK / LRC / DIN | IO15 / IO16 / IO17 (8, 9, 10) | To the MAX98357A through 33 Ω |
| Amp on (high) / shut down (low) | IO18 (11) | MAX98357A SD_MODE, through 1 kΩ |
| USB D− / D+ | IO19 / IO20 (13, 14) | |
| Mic ADC | IO9 (17), ADC1 channel 8 | Biased to about 1.49 V |
| 5 V monitor | IO10 (18), ADC1 channel 9 | 100k/47k divider: 5.0 V reads 1.60 V |
| Bell boost enable | IO11 (19) | High = 8.8 V. 100k pull-down, so it's off at reset |
| Bell driver IN1 / IN2 | IO12 / IO13 (20, 21) | DRV8833 AIN1 / AIN2 |
| Bell driver fault | IO38 (31) | DRV8833 nFAULT, LOW = fault. 10k pull-up |
| LED red / green / blue | IO40 / IO41 / IO42 (33, 34, 35) | High = on. 100k pull-downs, so off at reset |
| BOOT button | IO0 (27) | 10k pull-up |
| Serial TX / RX (test pads) | IO43 / IO44 (37, 36) | |
| Spare (test pad) | IO21 (23) | |
| RESET button | EN (3) | 10k + 1 µF |

- **Left free:** the strapping pins IO3, IO45 and IO46; IO35–IO37, which the octal PSRAM uses; and IO1, IO2, IO14, IO39, IO47 and IO48 as spares (not brought out).
- **Both analogue inputs are on ADC1,** which keeps working while Wi-Fi is on. ADC2 doesn't.

## Options: solder jumpers and the gain link

All three solder jumpers come open, and the defaults suit a normal handset.

| Part | Sets | Default | Options |
|---|---|---|---|
| **R60** (0 Ω link) and **JP2** | Mic amp gain | R60 fitted: **40 dB** | R60 removed: 60 dB. R60 removed **and** JP2 bridged: 50 dB |
| **JP1** (3 pads) | Earpiece amp gain | Open: **9 dB** | Middle pad to the GND side: 12 dB. Middle pad to the VDD side: 6 dB |
| **JP3** (3 pads) | Mic amp attack/release ratio | Open: **1:4000** | Middle pad to the GND side: 1:500. Middle pad to the VDD side: 1:2000 |

**Never bridge JP2 with R60 still fitted.** That shorts the mic amp's supply.

The silkscreen doesn't say which outer pad of JP1 and JP3 is which. Find the GND side with a meter: it reads 0 Ω to the GND test pad.

R60, JP2 and JP3 are just below the BOOT button, at the top of the mic corner (lower left). JP1 is above the USB-C socket, a little to its left. The firmware also caps the earpiece volume, with four levels.

## Ordering boards

The `order/` folder has everything an assembly service needs:

- `spottisphone-revB-gerbers.zip`: Gerbers for the four copper layers, paste, mask, silkscreen and outline, plus the drill files.
- `spottisphone-revB-bom.csv`: the bill of materials in JLCPCB's format (Comment, Designator, Footprint, LCSC Part #). 50 lines, 96 parts, every one with an LCSC number.
- `spottisphone-revB-cpl.csv`: the pick-and-place file (Designator, Mid X, Mid Y, Layer, Rotation), top side only.

Not assembled: the test pads, the mounting holes and the solder jumpers. They're bare copper.

**What the first batch was ordered with** (November 2026, five boards):

- 4 layers, 1.6 mm, ENIG finish, top-side assembly.
- **Standard assembly, not Economic:** JLCPCB only places the ESP32-S3 module with Standard assembly. Standard boards come in a panel with break-off rails, which snap off by hand.
- **Minimum quantity:** five boards. Spares are worth having, since the module can't be swapped out of a board.
- **Vias:** the smallest holes in the files are 0.3 mm, to avoid JLCPCB's surcharge for smaller ones.

**Before you order:**

- **Check stock** for every part. The numbers in `parts.md` were checked in November 2026. The XYECONN 2-pin header for J1 is a copy of JST's SM02B-GHS-TB, chosen because JST's own was nearly out of stock. GH plugs from a lead kit latched into it on the boards built so far.
- **Check every part's rotation** in the service's placement preview, against the pin-1 marks on the board. JLCPCB's zero angle differs from KiCad's for some packages. On the first order their engineer corrected ten parts: Q1–Q4, C1 and U3–U7. **The CPL here is KiCad's export, not those corrections,** so expect to fix the same parts again. Where pin 1 belongs:
  - Q2–Q4, U3, U5, U6 and U7: top left;
  - Q1: bottom left;
  - U4: the top pad of its left side;
  - C1: + (the banded end) on the left;
  - U1, the diodes, the connectors, the switches and L1 needed no change.

## What you fit by hand

The assembled board has every chip, the module (with its u.FL socket) and all six connectors. You add:

- **JST GH plugs and leads** for each connector you use: 2-, 3-, 4-, 5- and 6-pin, 1.25 mm pitch. A kit of empty plugs and pre-crimped wires needs no crimping tool. Single-ended leads, or double-ended ones cut in half, work too.
- **A common-anode RGB LED** (5 mm or 3 mm, diffused), on the J5 lead. Check its leg order in its datasheet. The ones used so far ran red, anode (longest leg), green, blue.
- **A 2.4 GHz antenna with a u.FL plug** (also sold as IPEX or MHF1; not the smaller MHF4). In a plastic case a stick-on flexible antenna inside the shell works well. In a metal case, use one on a lead long enough to leave the case with the cords. Inside a closed metal phone a stick-on antenna lost most pings; one outside got a strong signal.
- **Two M2 nylon standoffs and screws,** or foam and tape where there's no room for standoffs.
- **The line-cord power lead** for J1 (see Connectors above).

## Building the board files

You don't need to rebuild anything to order boards: `kicad/board/` holds the finished board and `order/` the files made from it. Rebuild only if you change the circuit or the layout.

The board isn't drawn by hand. Scripts in `kicad/` place, route and check it from `netlist.py` and `kicad/placement.py`, using KiCad's Python API. It was built with **KiCad 10.0.8** and **Freerouting 1.9.0** on macOS.

| Script | Does | Runs in |
|---|---|---|
| `build.py RUNDIR` | Places every part from `netlist.py` and `placement.py`, exports a Specctra file, runs Freerouting, then calls `finish.py`. `STAGE=place` stops after placing; `STAGE=dsn` after exporting | KiCad's Python |
| `finish.py RUNDIR` | Imports the routes, pours the planes, gives any stranded ground pad its own via (`stitch.py`), routes anything left over with a small grid router (`rest.py`, `rest_route.py`), adds the back silkscreen (`silk.py`), and saves `RUNDIR/routed.kicad_pcb` with its design rules (`make_pro.py`) | KiCad's Python (calls the system Python for `rest_route.py`) |
| `second_pass.py RUNDIR` | Optional: exports a finished board for another Freerouting pass around whatever is still unconnected | KiCad's Python |
| `publish.py RUNDIR` | Copies the finished board into `kicad/board/`, runs KiCad's design-rule check (it refuses to go on unless there are no errors and nothing unconnected), then calls `fab.py` and redraws `renders/` | System Python (calls `kicad-cli` and KiCad's Python) |
| `fab.py BOARD OUTDIR` | Makes the order files: Gerbers and drill files (zipped), the CPL and the BOM, both in JLCPCB's columns. The BOM's values and LCSC numbers come from `netlist.py` | System Python (calls `kicad-cli`) |

The helper scripts: `placement.py` (where each part goes), `legalize.py` (nudges parts until no courtyards overlap), `copper_dump.py` and `copper_draw.py` (the copper-layer pictures), `fit_dump.py` and `fit_draw.py` (the card fit sheet), `render.py` and `draw.py` (a placement sketch), and `logo_to_silk.py` (turns the logo into `logo_silk.json`, already made, for `silk.py`).

A typical run:

```bash
cd kicad
PY=~/Applications/KiCad/KiCad.app/Contents/Frameworks/Python.framework/Versions/3.9/bin/python3   # KiCad's Python
$PY build.py run1          # place, route (Freerouting opens a window), finish
python3 publish.py run1    # check, copy into kicad/board/, make order/ and renders/
```

**Things to set up first:**

- The scripts look for KiCad, `kicad-cli` and the footprint library at macOS paths under `~/Applications/KiCad/KiCad.app`. Change `KC` and `KPY` in `publish.py` and `fab.py`, or set `KICAD_FP` for `build.py`, to match your install.
- Freerouting 1.9.0 is expected at `~/tools/fr-1.9.0.jar` (set `FR_JAR` to change it). It needs Java and a display. Freerouting 2.x ignores the pass limit and never saves, so stay on 1.9.0.
- `finish.py` runs `rest_route.py` with the Python named in `SYS_PY`, which needs numpy, scipy and Pillow. `logo_to_silk.py` also needs contourpy; you only need it to change the logo.
- `make_pro.py` writes the design rules into the `.kicad_pro`, starting from a template file. Its `TEMPLATE` path points at the rev A project, which isn't published here. Point it at `kicad/board/spottisphone-carrier-revB.kicad_pro` instead.

**Design rules** (all inside JLCPCB's standard 4-layer process): 0.127 mm signal tracks and gaps; 0.25 mm for 5 V, USB, bell and 3.3 V; 0.4 mm for the cord's 5 V, the boost output and the boost switch node; vias 0.5 mm with a 0.3 mm hole; copper at least 0.25 mm from the board edge. The published board passes KiCad's check with no errors and nothing unconnected. The remaining warnings are footprint-library differences and two silkscreen items near the edge.

## Renders

| File | Shows |
|---|---|
| `revB-3d-top.png`, `revB-3d-bottom.png` | KiCad's 3D views of each side |
| `revB-copper-FCu.png`, `-In1Cu.png`, `-In2Cu.png`, `-BCu.png` | Each copper layer, for checking the routing |
| `revB-card-fit-sheet.png` | The outline, holes and connector bodies with every position dimensioned in mm. Mark it out on card with a ruler, cut it out and try it in your phone before you order, to plan the mounting and the cable runs |

## Bring-up: testing a new board

Do steps 1–4 on every board as soon as it arrives, spares included, so a faulty one shows up before it's inside a phone. Steps 5–7 need the plugs, an LED and an antenna. Each step has a pass mark: don't move on until it passes.

You need a multimeter, a computer with a USB-C port, and the firmware built for this board ([`../../firmware/spottisphone/README.md`](../../firmware/spottisphone/README.md)).

**Two rules for the whole bench session:**

- **Unplug USB before a plug goes in or out.** With USB connected, J5 pin 1 carries 5 V, and so does J1 pin 1 (USB switches the cord-input guard on). A loose wire from either touching ground shorts the computer's USB port. One board dropped off USB for a moment when J5 went in live.
- **Never hold BOOT while the board starts** (plugging in, RESET or a restart). That puts the chip into download mode, and the board looks dead until it's restarted without BOOT held.

1. **Look (5 min).** With a magnifier or a phone camera zoomed in, check both sides against the renders. Look for solder bridges on the module's pads and the small chips, and for missing parts. Check that the u.FL socket is on the module, the three solder jumpers are open and C1's band (its + end) is on the left. Write a number on the back of each board.
2. **Short check, unpowered (5 min).** Meter on the 20 kΩ range, black probe on the GND test pad. Red on the 3V3 pad, then on C1's + end (5 V). **Pass:** above about 1 kΩ, often climbing as the capacitors charge. Anything that stays below about 50 Ω is a short: stop and find it.
3. **First power (5 min).** Plug the board's USB-C into a computer. Within 10 s, touch the module and the small chips: nothing should be hot. Meter across the 3V3 and GND pads. **Pass:** 3.25–3.35 V, and a new USB serial port appears (the chip's own "USB JTAG/serial debug unit"). If the computer complains about the USB device, see Known issues (inrush).
4. **Flash the firmware (10 min)** over that port, as the firmware README says. If the upload can't connect: hold BOOT, press and release RESET, release BOOT, and try again. The boards so far flashed without it. Then open the serial monitor (115200 baud) and send `s`. **Pass:** the status line shows:
   - 5 V at about 4.6–4.9 V (it comes through a diode on USB);
   - mic at about 1.45–1.49 V DC (the ADC bias);
   - I2S running with the amp muted;
   - hook, dial, off-normal and button idle;
   - the bell boost off and the bell driver reporting no fault.
   Leave Wi-Fi setup until an antenna is on (step 7). A few minutes on the bench without one is fine.
5. **Make the plugs (40 min).** USB unplugged. Push each empty plug into its socket, latch on top, until it clicks, and tug gently: it shouldn't come out without pressing the latch. While it's in, put a marker dot on the plug's pin-1 end (see Connectors). Press the latch and pull it out. Then fill each plug from the dot: one wire per pin, the terminal's tab towards the plug's row of windows, pushed in until it clicks.
6. **Inputs and light (15 min).** Only the plug being tested goes in.
   - **Inputs:** J6 in, then USB. Send `d` to turn the dial decoder off, so the pulse contact shows as plain on and off. Touch the pin 1, 2 and 3 wires in turn to a ground wire (pin 5 or 6) for a second, then part them. **Pass:** the log shows `HOOK closed` / `open`, `AUX pressed` / `released`, and `DIAL off rest` / `back at rest`. If a button is wired to pin 4, pressing it logs `BUTTON pressed`. Send `d` again to turn the decoder back on.
   - **Light:** USB out, J6 out, J5 in, USB in. Tape an LED's legs to the J5 wires: anode to pin 1, then red, green and blue to pins 2–4. Send `l`. **Pass:** red, green, blue, then white, in that order. The right order also proves the plug was filled from the right end.
7. **Antenna and Wi-Fi (10 min).** Press the antenna's u.FL plug straight down onto the socket until it clicks. To remove it, lever it up from underneath; never pull on the cable. Join your Wi-Fi through the board's setup network (firmware README, "First boot and Wi-Fi"). **Pass:** `http://spottisphone-0N.local/` opens and shows "rev B" and the 5 V reading. From here on you can update the firmware and run tests over Wi-Fi.

**Then, in the phone:** the earpiece (test 4, or serial `e`), the bell (`[`, `]` and `p`, then measure the bell's timings), the mic (test 3, or `r`), power from the line cord with USB unplugged, and Wi-Fi with the case closed. [`../phones/README.md`](../phones/README.md) takes you through those stages.

## Known issues

- **The reverse-polarity guard works only with USB unplugged.** With USB connected, the guard is switched on and J1 pin 1 carries 5 V. Test a newly made line cord with USB disconnected.
- **USB inrush.** About 520 µF sits on the 5 V rail behind the USB diode, far above the 10 µF USB expects. Computers have coped on every board so far. If yours complains, power the board from the line cord while you flash it.
- **The 5 V reading is low on cord power.** On USB it agrees with a meter. On the line cord the firmware's figure read about 0.5 V below a meter at J1 (4.3 V against 4.8 V). The cause hasn't been found. Phones work with it, bell included: one read 3.7 V on its cord and charger. If yours reads much lower, or the board restarts when the bell rings, double up the cord's cores or use a shorter cord.
- **Some USB chargers add noise to recordings.** On one wall charger a recorded message had about 16 dB more background hiss than on a laptop's USB port, with extra tones near 2.8–2.95 kHz. Try a few chargers and keep the quietest.

## Ideas for the next revision

From testing the first boards. None of these is designed yet.

- **Filter the mic amp's supply and the ADC bias harder** against ripple on the 5 V rail, for example an extra RC or LC stage after the 3.3 V regulator for the MAX9814 and the bias network, and find out how charger ripple gets in.
- **Find out why the 5 V monitor reads low on cord power** (still an open question), and fix it if it's the board.

## See also

- [`circuit.md`](circuit.md): the circuit block by block. [`parts.md`](parts.md): part numbers and the stock check.
- [`../phones/README.md`](../phones/README.md): adapting a phone and fitting the board.
- [`../../firmware/spottisphone/README.md`](../../firmware/spottisphone/README.md): building, flashing and testing the firmware.
- [`../../docs/build-your-own-network.md`](../../docs/build-your-own-network.md): the whole project, start to finish.
- [`../../docs/debugging.md`](../../docs/debugging.md): when something doesn't work.
