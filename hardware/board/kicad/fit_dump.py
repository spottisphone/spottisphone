"""Dump what a card fit-check needs from a board: outline size, mounting holes, and each connector's and tall part's
body box (fab layer, else courtyard) with its 3D-model height where known. KiCad Python: fit_dump.py BOARD OUT.json"""
import json
import sys

import pcbnew
from pcbnew import ToMM

OX, OY = 100.0, 100.0
# body heights above the board (mm), from the datasheets / KiCad 3D models
HEIGHT = {"J1": 4.25, "J3": 4.25, "J4": 4.25, "J5": 4.25, "J6": 4.25, "J2": 3.16, "U1": 3.3, "C1": 3.1, "L1": 1.8,
          "SW1": 1.9, "SW2": 1.9}
NAMES = {"J1": "5V IN", "J2": "USB-C", "J3": "BELL", "J4": "HANDSET", "J5": "LED", "J6": "INPUTS", "U1": "ESP32 module",
         "C1": "470uF", "L1": "10uH", "SW1": "RESET", "SW2": "BOOT"}


def body_box(fp):
    xs, ys = [], []
    for g in fp.GraphicalItems():
        if g.GetLayer() == pcbnew.F_Fab:
            bb = g.GetBoundingBox()
            xs += [bb.GetX(), bb.GetRight()]
            ys += [bb.GetY(), bb.GetBottom()]
    if not xs:
        bb = fp.GetCourtyard(pcbnew.F_CrtYd).BBox()
        xs, ys = [bb.GetX(), bb.GetRight()], [bb.GetY(), bb.GetBottom()]
    return [round(ToMM(min(xs)) - OX, 2), round(ToMM(min(ys)) - OY, 2), round(ToMM(max(xs)) - OX, 2),
            round(ToMM(max(ys)) - OY, 2)]


b = pcbnew.LoadBoard(sys.argv[1])
bb = b.GetBoardEdgesBoundingBox()
lw = 0.1   # the outline is drawn with a 0.1 mm line, which the bounding box includes
out = {"W": round(ToMM(bb.GetWidth()) - lw, 2), "H": round(ToMM(bb.GetHeight()) - lw, 2), "holes": [], "parts": []}
for f in b.GetFootprints():
    ref = f.GetReference()
    if ref.startswith("H"):
        p = f.GetPosition()
        out["holes"].append([round(ToMM(p.x) - OX, 2), round(ToMM(p.y) - OY, 2),
                             round(ToMM(f.Pads()[0].GetDrillSize().x), 2)])
    if ref in NAMES:
        out["parts"].append({"ref": ref, "name": NAMES[ref], "box": body_box(f), "h": HEIGHT.get(ref)})
json.dump(out, open(sys.argv[2], "w"), indent=1)
print("fit dump", sys.argv[2])
