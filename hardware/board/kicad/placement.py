"""Rev B placement: ref -> (x, y, rotation_deg) in mm, KiCad orientation (origin = board top-left, x right, y down).
Board 34 x 56 mm. Module at the top (u.FL at the top edge); connectors on the left, right and bottom edges, each
opening outwards; mic in the bottom-left corner, bell boost and driver in the right-hand middle, far from the mic.
JST GH footprints open towards their MP pads (+y at rotation 0): rot 0 = opens down, 90 = right, 270 = left.
"""
W, H = 34.0, 56.0

P = {
    # --- top: module, mounting holes, side connectors
    "U1": (17.0, 10.4, 0),
    "H1": (3.2, 3.2, 0), "H2": (30.8, 3.2, 0),
    "C5": (3.4, 6.55, 0), "C6": (6.2, 9.0, 90),          # 22uF + 100nF at module 3V3 (pin 2, top-left)
    "J6": (3.3, 13.8, 270),                              # inputs, opens left
    "J5": (30.7, 12.9, 90),                              # LED, opens right
    # --- band under the module (y 21-34)
    # inputs RC (left)
    "R30": (1.6, 21.6, 90), "R31": (3.0, 21.6, 90), "C30": (4.4, 21.6, 90),
    "R33": (5.8, 21.6, 90), "R34": (7.2, 21.6, 90), "C31": (8.6, 21.6, 90),
    "R36": (1.6, 24.4, 90), "R37": (3.0, 24.4, 90), "C32": (4.4, 24.4, 90),
    "R39": (5.8, 24.4, 90), "R40": (7.2, 24.4, 90), "C33": (8.6, 24.4, 90),
    # EN / BOOT
    "SW1": (3.4, 28.3, 0), "SW2": (3.4, 32.4, 0),
    "R5": (7.4, 27.4, 0), "C7": (7.4, 28.7, 0), "R6": (7.4, 31.4, 0),
    # 3.3 V regulator
    "U2": (12.0, 23.0, 0), "C4": (12.0, 26.0, 0),
    # V5 monitor divider
    "R1": (10.4, 29.6, 90), "R2": (11.8, 29.6, 90), "C3": (13.2, 29.6, 90),
    # test pads: on the back (see BACK)
    "TP1": (12.0, 12.0, 0), "TP2": (14.5, 12.0, 0), "TP3": (17.0, 12.0, 0), "TP4": (19.5, 12.0, 0), "TP5": (22.0, 12.0, 0),
    # LED drivers (middle band)
    "Q2": (16.0, 23.0, 0), "R18": (19.2, 22.2, 0), "R19": (19.2, 23.6, 0), "RLR": (21.0, 23.0, 90),
    "Q3": (16.0, 27.2, 0), "R20": (19.2, 26.4, 0), "R21": (19.2, 27.8, 0), "RLG": (21.0, 27.2, 90),
    "Q4": (16.0, 31.4, 0), "R22": (19.2, 30.6, 0), "R23": (19.2, 32.0, 0), "RLB": (21.0, 31.4, 90),
    # --- right band: bell boost in a tight loop (U6 SW -> L1 / D3 -> C22), bell driver below, J3 on the edge
    "U6": (25.0, 23.6, 0), "C21": (29.0, 20.8, 0), "L1": (29.5, 24.4, 0), "D3": (25.0, 28.4, 0), "C22": (29.5, 28.8, 0),
    "R13": (32.9, 23.0, 90), "R14": (32.9, 26.0, 90), "R15": (23.4, 26.2, 0),
    "U7": (21.4, 38.6, 0), "C24": (25.0, 31.6, 0),
    # VCP (pin 11) and VINT (pin 14) are on U7's right-hand side (run 11 had them on the left and couldn't route them)
    "C23": (26.5, 39.6, 0), "C25": (27.0, 37.5, 0),
    "R16": (18.0, 42.4, 90), "R17": (19.4, 42.4, 90),
    "J3": (30.75, 37.8, 90),                             # bell, opens right
    # --- bottom: handset (left), USB-C (centre), power (right)
    "J4": (5.6, 52.75, 0),
    "J2": (17.0, 52.4, 0),
    "J1": (29.5, 52.75, 0),
    # power in (above J1)
    "Q1": (24.2, 51.6, 90), "D2": (27.5, 48.4, 0), "C1": (29.0, 45.0, 0), "C2": (31.0, 48.5, 0), "D1": (23.2, 44.5, 90),
    # USB: ESD + CC resistors (above J2)
    "U3": (17.0, 45.2, 0), "R3": (13.2, 46.2, 90), "R4": (20.6, 46.6, 90),
    # earpiece amp (centre, above USB)
    "U4": (13.4, 39.6, 0), "C8": (10.6, 36.3, 90), "C9": (12.0, 36.3, 90),
    "R50": (13.4, 34.4, 0), "R51": (13.4, 35.6, 0), "R52": (15.8, 36.4, 90), "R7": (16.6, 41.2, 90),
    "JP1": (13.4, 43.3, 0),
    "FB1": (10.2, 41.6, 90), "FB2": (11.4, 44.6, 90), "C10": (8.8, 41.6, 90), "C11": (10.0, 46.4, 90),
    # mic amp (bottom-left corner, above J4)
    "U5": (4.6, 41.4, 0), "C12": (1.4, 38.0, 90), "C13": (2.8, 38.0, 90), "FB3": (9.6, 39.6, 0),
    "C14": (1.2, 41.4, 90), "C15": (1.2, 44.6, 90),
    # BIAS cap straight out from pin 12, between MICBIAS/TH (leaving above) and GAIN/A-R/MICIN (leaving below):
    # with it anywhere else BIAS and MICBIAS have to cross (runs 9-10)
    "C16": (7.8, 41.2, 0),
    "R8": (7.6, 43.4, 90), "C17": (6.2, 45.2, 0), "R9": (3.2, 45.2, 0), "R10": (3.2, 46.4, 0),
    "JP2": (5.2, 35.2, 0), "R60": (3.0, 36.4, 0), "JP3": (9.0, 35.2, 90),
    "FB4": (8.6, 47.2, 0), "C18": (6.2, 47.2, 0),
    "C19": (7.6, 37.2, 90), "R11": (9.0, 38.4, 90), "R61": (10.4, 36.6, 0), "C26": (11.8, 37.0, 90), "R12": (10.4, 38.4, 90), "C20": (6.4, 35.2, 90),
}

BACK = {"TP1", "TP2", "TP3", "TP4", "TP5"}   # test pads on the underside (no assembly needed)
