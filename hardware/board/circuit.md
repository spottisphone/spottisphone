# Rev B carrier: circuit (15 Nov 2026)

The source of truth is [`netlist.py`](netlist.py): every part, value, footprint and connection. Run `python3 netlist.py` to check it (106 parts, 76 nets, no single-pin nets, no pin on two nets). This page explains it block by block. The board as a whole (what to order, fit and test) is in [README.md](README.md); stock and part numbers are in [`parts.md`](parts.md).

**Datasheets used** (read 15 Nov):
- ESP32-S3-WROOM-1/1U v1.8 (Espressif);
- MAX9814 and MAX98357A/B (Maxim; Adafruit's copies);
- DRV8833 SLVSAR1E (TI);
- MT3608 (Aerosemi);
- AP2112 (Diodes).

## Connectors (what the phone's wires plug into)

All JST GH (1.25 mm, latching). Each is a different size, so none fits another's socket.

| Connector | Pin 1 | Pin 2 | Pin 3 | Pin 4 | Pin 5 | Pin 6 |
|---|---|---|---|---|---|---|
| **J1 Power** (2) | +5 V from the line cord | Ground | | | | |
| **J3 Bell** (3) | Bell wire A | (empty) | Bell wire B | | | |
| **J4 Handset** (4) | Mic + | Mic − (mic ground) | Earpiece + | Earpiece − | | |
| **J5 LED** (5) | +5 V (LED common anode) | Red cathode | Green cathode | Blue cathode | (empty) | |
| **J6 Inputs** (6) | Hook | Dial pulse | Dial off-normal | Spare button | Ground | Ground |

Plus a **USB-C socket (J2)** for flashing and bench power, and **test pads** for TX, RX, 3V3, GND and a spare GPIO.

## GPIO map

The pins are chosen next to the circuit each one serves (15 Nov, at layout). For example, the mic's ADC pin is at the module's bottom-left corner, right beside the mic circuit, so its track is a few millimetres long instead of crossing the board. Changes from rev A are in bold. Each is one constant in the firmware.

| Signal | GPIO (module pad) | Rev A |
|---|---|---|
| **Hook** | **IO4 (4)** | IO21 |
| **Dial pulse** | **IO5 (5)** | IO47 (AUX) |
| **Dial off-normal** | **IO6 (6)** | — |
| **Spare button** | **IO7 (7)** | — |
| I2S BCLK / LRC / DIN | IO15 / IO16 / IO17 (8, 9, 10) | same |
| Amp on (high) / mute (low) | IO18 (11) | same |
| USB D− / D+ | IO19 / IO20 (13, 14) | same |
| **Mic ADC** | **IO9 (17)**, ADC1_CH8 | IO1 |
| **5 V monitor** | **IO10 (18)**, ADC1_CH9 | — |
| **Bell boost on** | **IO11 (19)** | — |
| **Bell IN1 / IN2** | **IO12 / IO13 (20, 21)** | IO4 / IO5 |
| **Bell driver fault** | **IO38 (31)** | — |
| LED red / green / blue (high = on) | IO40 / IO41 / IO42 (33, 34, 35) | same |
| BOOT button | IO0 (27) | — |
| Serial TX / RX test pads | IO43 / IO44 (37, 36) | — |
| Spare (test pad) | IO21 (23) | — |
| RESET button | EN (3) | — |

- **Gone:** the 7 keypad pins.
- **Left free:**
  - the strapping pins IO3, IO45 and IO46;
  - IO35–37, which the octal PSRAM uses (datasheet table 3-1, note b);
  - IO1, IO2, IO14, IO39, IO47 and IO48, as spares.
- **ADC1 for both analogue inputs:** ADC1 keeps working while Wi-Fi is on; ADC2 doesn't.

## Blocks

**Power in.**
- **From the line cord:** J1 feeds 5 V through an AO3401A P-MOSFET, which guards against reversed wires with almost no voltage loss.
- **From USB-C:** VBUS comes in through a B5819W Schottky diode, so a charger on the cord can't push current back into the computer.
- **Protection and storage:** a 5 V TVS diode, a 470 µF polymer tantalum capacitor (KEMET T520D, 3.1 mm tall; issue 14) and 10 µF.
  - The TVS only catches fast spikes, together with the 470 µF: it breaks down at about 7.5 V and clamps at 15.5 V. That's fine, because the cord's 5 V only ever comes from a charger.
- **5 V monitor:** a 100k/47k divider (net V5_SENSE) lets the firmware read the 5 V on IO10, to spot a weak charger or a long cord sagging.
- **Limits (independent review, 15 Nov):**
  - **Reverse protection works only with USB unplugged.** With USB in, Q1's gate is driven on and the board's ground is tied to the computer's. So test a newly made cord with USB disconnected.
  - **USB inrush:** about 520 µF sits on 5 V behind D1, well above the 10 µF USB expects. A computer's port usually copes. If it complains, flash with the board powered from the cord.

**3.3 V.** AP2112K-3.3: 600 mA, 250 mV dropout. Espressif asks for at least 0.5 A. 1 µF in; 22 µF + 100 nF at the module (datasheet figure 9-1).

**ESP32-S3-WROOM-1U-N16R8.**
- **Reset:** EN has a 10k pull-up and 1 µF (Espressif's recommended RC delay), plus a RESET button.
- **Boot:** IO0 has a 10k pull-up and a BOOT button.
- **Antenna:** u.FL on the module; the 1U needs no keep-out for a PCB antenna.

**USB-C.**
- **Rd resistors:** 5.1 kΩ from each of CC1 and CC2 to ground, so any USB-C host or charger switches VBUS on.
- **Data:** D+/D− go through a USBLC6-2SC6 ESD array to IO19/IO20 (the chip's own USB: flashing and serial without a USB-serial chip).

**Earpiece amp (MAX98357A).**
- **Supply:** 5 V, bypassed with 10 µF + 100 nF (datasheet).
- **Data lines:** 33 Ω resistors on BCLK, LRC and DIN, at the amp end, damp ringing at its inputs.
  - **Edge rate:** set at the source instead. The firmware sets the three I2S pins to the ESP32-S3's lowest drive strength (`gpio_set_drive_capability(..., GPIO_DRIVE_CAP_0)`). The independent review pointed out that resistors at the far end barely slow the edges on the line, and there's no room by the module for them (issue 23).
  - **Routing:** the I2S lines don't share a layer with the mic's ADC tracks (below).
- **Mute:** SD_MODE is driven from IO18 through 1 kΩ. High (above the 1.4 V trip) plays the left channel; low shuts the amp down, exactly as on rev A.
- **Gain:** a solder jumper, open = 9 dB (default), to GND = 12 dB, to VDD = 6 dB (datasheet table 8).
- **Outputs:** a ferrite bead and 470 pF on each, because the handset cord also carries the mic pair, and the amp switches at about 330 kHz.

**Mic amp (MAX9814)**, laid out apart from the amp, the boost and the I2S lines (issues 23, 24):
- **Supply:** from 3.3 V through a ferrite bead, with 10 µF + 100 nF.
- **Always on:** SHDN (pin 2) is tied to plain 3.3 V. It's a logic input that only has to sit high. On the board it's on the same side as VDD (pin 5), with CG and GND between them, so joining it to the filtered supply would have trapped CG. The chip's supply current all flows through VDD, which stays on the filtered rail.
- **Ground:** the main ground, like everything else (changed 15 Nov at layout). On a 4-layer board with a solid ground plane under every part, a separate mic ground joined at one point (rev A's idea, issue 24) buys nothing and costs routing room. What keeps the mic quiet is that its parts sit together in their own corner by the handset connector, away from the amp, the boost and the I2S lines, over unbroken plane.
- **Bias:** MICBIAS through 2.2 kΩ to the capsule. That's the usual value in the datasheet, and the PUI AOM-5024L-HD-F-R capsule's rated load.
- **Input:** the capsule feeds MICIN through 100 nF.
- **RF filter at the handset connector:** a ferrite bead and 47 pF C0G.
- **Gain:** a 0 Ω link (R60) ties GAIN to VDD = **40 dB** (D5). Remove R60 for 60 dB (GAIN floating). For 50 dB, remove R60 *and* bridge solder jumper JP2 (GAIN to GND). Never bridge JP2 with R60 still fitted: that shorts the mic supply. (A 0 Ω part replaced a pre-bridged 3-pad jumper because the assembler places it and it's easy to lift with an iron.)
- **Attack/release:** a jumper, open = 1:4000.
- **Timing:** CT 470 nF (attack 1.1 ms); CG 2.2 µF; BIAS 470 nF.
- **AGC threshold:** a 150k/100k divider from MICBIAS sets TH to 0.8 V, so the output is held to 1.6 V p-p, well inside the ADC's range.
- **Output to the ADC:** AC-coupled through 1 µF and re-biased to 1.49 V by 100k/82k (issue 25).
  - **Clean bias:** the 100k is fed from 3.3 V through 1 kΩ + 10 µF (R61, C26; a 16 Hz filter). Fed straight from the rail, 0.45 × the rail's Wi-Fi ripple would land on the ADC as signal.
  - **ADC capacitor:** 100 pF C0G at the ADC pin. Through the 1 µF it loads the MAX9814's output, which may drive at most 200 pF (datasheet: CLOAD_MAX), so 1 nF would have been too much.
  - **Routing:** the mic amp's output and the ADC node are routed on the top layer only, over the solid ground plane. The I2S and earpiece tracks run on the inner and bottom layers, with the ground plane between them and the mic (independent review, 15 Nov).

**Bell boost (MT3608).**
- **Output:** 5 V to **8.8 V** (FB 0.6 V × (1 + 150k/11k)). That leaves room under the DRV8833's 10.8 V for the bell coil's kick each time the drive reverses: 9.6 V, with tolerances, left too little (independent review, 15 Nov).
  - **Firmware:** brake (IN1 = IN2 = high) for 5 ms (`BRAKE_MS`) before each reversal.
  - **Bring-up:** scope VBELL while it rings.
- **Parts:** 10 µH inductor, B5819W diode, 22 µF in and out (datasheet).
- **Control:** EN on IO11 with a 100k pull-down, so it's off at boot and only switched on while ringing (D4, issue 34). When it's off the bell supply sits at about 4.7 V (5 V minus the diode), which some phones' bells ring on.

**Bell driver (DRV8833).**
- **Channel:** A only; the B inputs are grounded.
- **Supporting parts (TI's datasheet):** nSLEEP held high with 10k; VCP 10 nF to VM; VINT 2.2 µF; VM 10 µF/25 V; AISEN to ground (no current regulation).
- **Fault output:** nFAULT is open-drain with a 10k pull-up to IO38. The firmware can then tell a shorted bell or driver, which would have saved time on 13 Nov.

**LED.**
- **Wiring:** a common-anode RGB LED, anode on 5 V. Each cathode goes through 330 Ω (red) or 220 Ω (green, blue) to an AO3400A transistor, switched by the same GPIOs as rev A: 100 Ω in series, 100k pull-down.
- **Current:** about 9 mA per colour.

**Inputs** (IO4–IO7).
- **Each input:** a 10k pull-up to 3.3 V, 1k in series, and 10 nF at the GPIO, which filters out spikes faster than 10 µs. A rotary dial's pulses last 36–68 ms (Phone 02), so they pass untouched.
- **Ground:** pins 5 and 6 of J6 are ground for the phone's switches.

## The board (layout, 15 Nov)

- **Size:** 34 × 56 mm, 1.5 mm corner radius, two M2 mounting holes at the top corners. Fits Phone 02's ≥ 35 × 58 mm space.
- **Layers (4):**
  - top: all the parts, and tracks;
  - inner 1: solid ground plane;
  - inner 2: tracks, with 3.3 V poured in the space left;
  - bottom: tracks, with ground poured in the space left; test pads only, no parts.
- **Layout:**
  - the module is at the top, with its u.FL antenna socket at the top edge;
  - each connector opens outwards: inputs on the left, LED and bell on the right, handset, USB-C and power along the bottom;
  - the mic circuit is in the bottom-left corner beside the handset connector;
  - the bell boost and driver are on the right, as far from the mic as the board allows.
- **Design rules:** these are the build scripts' settings, written to `kicad/*.kicad_pro`. All are inside JLCPCB's standard 4-layer process, checked 15 Nov: 0.09 mm tracks and gaps; vias from 0.3 mm hole / 0.45 mm pad, or 0.2 mm hole on ≥ 0.45 mm pads; copper ≥ 0.2 mm from a routed edge.
  - signal tracks and gaps: 0.127 mm;
  - 5 V, USB, bell and 3.3 V tracks: 0.25 mm;
  - cord 5 V, boost output and boost switch node: 0.4 mm;
  - vias: 0.5 mm with a 0.3 mm hole;
  - copper to the board edge: ≥ 0.25 mm.
- **Exposed pads:** the amp, mic amp and bell driver use KiCad's thermal-via footprints. Their exposed pads drop straight to the ground plane through 0.2 mm vias, as the TI and Maxim datasheets recommend for heat and grounding. The DRV8833's footprint is the one drawn for TI's PWP0016C package.
- **How it's built:** `kicad/build.py` places the parts from `kicad/placement.py`, then Freerouting 1.9.0 routes. `kicad/finish.py` then:
  - imports the routes and pours the planes;
  - gives any ground pad that still doesn't reach the plane its own via;
  - routes anything else left over with a small grid router (`kicad/rest_route.py`);
  - writes the design rules.
  KiCad's design-rule check then has to pass with no errors.

## Still to settle before the order

- **Part numbers:** all chosen (15 Nov; see [`parts.md`](parts.md)). Check stock again just before ordering.
- **J1:** XYECONN XY-SM02B-GHS-TB, a copy of JST's SM02B-GHS-TB (JST's own had 3 in stock). When the boards arrive, check that a JST GHR-02V-S lead latches into it.
- **Part rotations:** check each part's orientation in JLCPCB's assembly preview when ordering. Their library's zero angle differs from KiCad's for some packages (SOT-23, QFN, the module, the connectors).
- **Firmware:** `firmware/spottisphone` for rev B:
  - the new pin map above;
  - boost on IO11 around each bell pulse;
  - dial off-normal on IO6;
  - fault on IO38;
  - 5 V monitor on IO10;
  - no keypad scan;
  - I2S pins at the lowest drive strength;
  - brake the bell between reversals.
