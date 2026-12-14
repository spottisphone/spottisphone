"""Back-side silkscreen legend: board name, test-pad names, each connector's pinout (behind its connector) and the
mic-gain options, so the board can be wired without the docs. Positions are in board mm as seen from the front
(the back is empty apart from the test pads). Called by finish.py."""
import json
import os

import pcbnew
from pcbnew import FromMM, VECTOR2I

LOGO = os.path.join(os.path.dirname(os.path.abspath(__file__)), "logo_silk.json")   # from logo_to_silk.py
LOGO_CENTRE = (17.0, 4.1)   # back, top edge, between the mounting holes (behind the module): about x 6-28, y 1-7

SIZE, THICK, LINE = 0.9, 0.15, 1.15   # JLCPCB legend: lines >= 0.15 mm

BLOCKS = [
    ((17.0, 19.9), "rev B  2026-11"),
    ((5.6, 21.6), "INPUTS J6\n1 HOOK\n2 PULSE\n3 OFF-NORM\n4 BUTTON\n5 6 GND"),
    ((28.6, 20.4), "LED J5\n1 +5V\n2 RED\n3 GREEN\n4 BLUE"),
    ((28.6, 43.0), "BELL J3\n1 A   3 B"),
    ((28.6, 46.6), "5V IN J1\n1 +5V  2 GND"),
    ((6.2, 44.0), "HANDSET J4\n1 MIC+\n2 MIC-\n3 EAR+\n4 EAR-"),
    ((17.0, 30.0), "MIC GAIN\nR60 on: 40dB\nR60 off: 60dB\nR60 off+JP2: 50dB"),
]
TP_NAMES = {"TP1": "TX", "TP2": "RX", "TP3": "GND", "TP4": "3V3", "TP5": "IO21"}


def _text(b, x, y, s, ox, oy, size=SIZE):
    t = pcbnew.PCB_TEXT(b)
    t.SetText(s)
    t.SetLayer(pcbnew.B_SilkS)
    t.SetTextSize(VECTOR2I(FromMM(size), FromMM(size)))
    t.SetTextThickness(FromMM(THICK))
    t.SetMirrored(True)
    t.SetHorizJustify(pcbnew.GR_TEXT_H_ALIGN_CENTER)
    t.SetVertJustify(pcbnew.GR_TEXT_V_ALIGN_TOP)
    t.SetPosition(VECTOR2I(FromMM(ox + x), FromMM(oy + y)))
    b.Add(t)


def add_logo(b, ox=100.0, oy=100.0):
    """The Spottisphone logo as filled polygons on the back silkscreen, mirrored so it reads right from the back."""
    if not os.path.exists(LOGO):
        return 0
    d = json.load(open(LOGO))
    cx, cy = LOGO_CENTRE
    P = lambda p: (FromMM(ox + cx - p[0]), FromMM(oy + cy + p[1]))   # x mirrored for the back
    n = 0
    for poly in d["polys"]:
        ps = pcbnew.SHAPE_POLY_SET()
        for k, ring in enumerate([poly["o"]] + poly["h"]):
            ch = pcbnew.SHAPE_LINE_CHAIN()
            for p in ring:
                ch.Append(*P(p))
            ch.SetClosed(True)
            if k == 0:
                ps.AddOutline(ch)
            else:
                ps.AddHole(ch)
        sh = pcbnew.PCB_SHAPE(b)
        sh.SetShape(pcbnew.SHAPE_T_POLY)
        sh.SetPolyShape(ps)
        sh.SetFilled(True)
        sh.SetWidth(0)
        sh.SetLayer(pcbnew.B_SilkS)
        b.Add(sh)
        n += 1
    return n


def add(b, ox=100.0, oy=100.0):
    add_logo(b, ox, oy)
    for (x, y), s in BLOCKS:
        _text(b, x, y, s, ox, oy)
    for k, (ref, name) in enumerate(TP_NAMES.items()):   # alternately below and above: the pads are 2.5 mm apart
        fp = b.FindFootprintByReference(ref)
        if fp:
            p = fp.GetPosition()
            dy = 0.9 if k % 2 == 0 else -1.9
            _text(b, pcbnew.ToMM(p.x) - ox, pcbnew.ToMM(p.y) - oy + dy, name, ox, oy, size=0.8)
