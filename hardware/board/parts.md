# Rev B: key parts and JLCPCB/LCSC stock (checked 15 Nov 2026, about 00:40)

JLCPCB assembles from LCSC's stock, so these are the part numbers for the assembly order. Stock was read from the LCSC product pages, and is a snapshot: check again just before ordering. Passives (resistors, capacitors, ferrites) come from JLCPCB's basic library: see [Passives and the last few parts](#passives-and-the-last-few-parts-picked-15-nov-at-bom-time) below.

| Function | Part (MPN) | LCSC # | Package | LCSC stock (15 Nov) | Notes |
|---|---|---|---|---|---|
| Controller | Espressif ESP32-S3-WROOM-1U-N16R8 | C3013946 | Module, u.FL | 21,429 | D1. 16 MB flash, 8 MB PSRAM, as on Phone 01 |
| Earpiece amp | Maxim MAX98357AETE+T | C910544 | TQFN-16 3×3 | 27,822 | As on the rev A module |
| Mic amp | Maxim MAX9814ETD+T | C41714 | TDFN-14 3×3 | 6,402 | D5 |
| Bell driver | TI DRV8833PWPR | C50506 | HTSSOP-16 | 37,333 | As on the rev A module |
| Bell boost (5 V to about 9 V) | Aerosemi MT3608 | C84817 | SOT-23-6 | 83,206 | D4. Has an enable pin. When it's off, the bell driver still sees about 4.6 V through the diode, which is fine |
| 3.3 V regulator | Diodes AP2112K-3.3TRG1 | C51118 | SOT-23-5 | 30,360 | 600 mA, low dropout: copes with 5 V sagging down a long line cord |
| USB-C (flashing, bench power) | Korean Hroparts TYPE-C-31-M-12 | C165948 | 16-pin SMD | 514,185 | With 5.1 kΩ CC resistors on the board |
| USB protection | ST USBLC6-2SC6 | C7519 | SOT-23-6 | 37,325 | |
| LED drivers (3) | AOS AO3400A N-MOSFET | C20917 | SOT-23 | 402,100 | **Change:** the 74AHCT125 buffer used on rev A is **out of stock** (TI SN74AHCT125PWR C36365 and Nexperia 74AHCT125PW C148198, both 15 Nov). So the LED becomes **common-anode**, switched by three transistors (see below) |
| Connectors | JST GH SM03B / SM04B / SM05B / SM06B-GHS-TB | C514175 / C189895 / C189896 / C133065 | SMD right-angle | 6,455 / 30,475 / 12,015 / 27,835 | D3 |
| Connector, 2-pin | XYECONN XY-SM02B-GHS-TB (a copy of JST SM02B-GHS-TB) | C54582897 | SMD right-angle | 3,923 (JLCPCB) | Changed 15 Nov from G-Switch GT-A1257WRS-102SBT01 (C22472754), whose land pattern couldn't be checked. JST's own (C189893) had **only 3** in stock, on pre-order |

## Connector plan: every connector a different size, so none can be swapped

| Connector | Pins | Carries |
|---|---|---|
| Power | 2 | 5 V and ground from the line cord |
| Bell | 3 | Bell driver OUT1, (empty), OUT2: up to about 9 V |
| Handset | 4 | Mic +, mic −, earpiece +, earpiece −: the handset cord's 4 cores |
| LED | 5 | +5 V (common anode), red, green, blue, (empty) |
| Inputs | 6 | Hook, dial pulse, dial off-normal, spare button, ground, ground |

## The LED change (15 Nov)

- **Why:** rev A drives a common-cathode RGB LED through a 74AHCT125 buffer at 5 V. That buffer is out of stock at LCSC in the small package.
- **The replacement:** a **common-anode** RGB LED with its anode on 5 V. Each colour is switched to ground by an AO3400A transistor driven by a GPIO, with the same 330/220 Ω resistors. All the parts are cheap and always in stock.
- **What's needed:** a few common-anode RGB LEDs (5 mm or 3 mm), not common-cathode ones.

## Passives and the last few parts (picked 15 Nov, at BOM time)

Every assembled part now has an LCSC number. The numbers live in [`netlist.py`](netlist.py), in the `LCSC` and `CHOSEN` tables at the end, and `kicad/fab.py` writes them into the BOM.

Each was checked on its jlcpcb.com part page on 15 Nov, for the right value and package and for its library class. Basic parts carry no setup fee. "Promotional Extended" parts carry no loading fee for Economic assembly. Extended parts cost a one-off setup fee each.

| Part | Choice | LCSC # | Class | Stock (15 Nov) | Why |
|---|---|---|---|---|---|
| C1, 470 µF bulk on 5 V | KEMET T520D477M006ATE030, polymer tantalum, 30 mΩ | C232382 | Extended | 871 | Low ESR for the bell's current pulses (issue 14). Polymer, which copes with a hot-plugged cord better than an MnO2 tantalum. 7343 D case, 3.1 mm tall. Its land pattern is the same as the V case first drawn |
| D2, 5 V TVS | Prisemi PTVSHC3D5VU, unidirectional, SOD-323 | C918844 | Extended | 2,441 | Clamps cord surges on 5 V |
| L1, boost inductor | Sunlord SWPA4018S100MT, 10 µH, 4 × 4 × 1.8 mm, 1.6 A | C83442 | Extended | 3,737 | Fits the 4 × 4 footprint, with current to spare for the bell boost |
| SW1, SW2 (RESET, BOOT) | C&K KMR221NGLFS, 4.2 × 2.8 mm | C269272 | Extended | 4,504 | Matches the KMR2 footprint |
| Resistors, 0402 | UNI-ROYAL 0402WGF series | e.g. 10k C25744 | Basic | (large) | All Basic, except 150k (C25755, Promotional), 82k (C4142, Extended) and 11k (C25749, Extended; sets the bell boost to 8.8 V) |
| Capacitors | Samsung CL / FH series | e.g. 100 nF C1525 | Basic | (large) | All Basic, except 470 pF (C1537) and 470 nF (C47339), both Promotional. The ADC capacitor is 100 pF C0G (C1546, Basic) |
| Ferrite beads | Sunlord GZ1608D601TF, 600 Ω, 0603 | C1002 | Basic | 1,449,521 | |

Not assembled: the test pads (TP1–TP5), the mounting holes and the solder jumpers (JP1–JP3). They're bare copper on the board.

**Order extras:** M2 standoffs and screws (the board has two M2 holes, not M2.5), and a few common-anode RGB LEDs.
