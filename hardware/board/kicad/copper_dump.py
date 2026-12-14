"""Dump a board's copper (zones, tracks, vias, pads), holes, outline and part labels as polygons to JSON, for
copper_draw.py. Run with KiCad's Python: copper_dump.py BOARD.kicad_pcb OUT.json"""
import json
import sys

import pcbnew
from pcbnew import FromMM, ToMM

OX, OY = 100.0, 100.0
LAYERS = {"F.Cu": pcbnew.F_Cu, "In1.Cu": pcbnew.In1_Cu, "In2.Cu": pcbnew.In2_Cu, "B.Cu": pcbnew.B_Cu}


def polys(ps):
    out = []
    for i in range(ps.OutlineCount()):
        ol = ps.Outline(i)
        holes = [ps.Hole(i, h) for h in range(ps.HoleCount(i))]
        pts = lambda c: [(round(ToMM(c.CPoint(k).x) - OX, 3), round(ToMM(c.CPoint(k).y) - OY, 3)) for k in range(c.PointCount())]
        out.append({"o": pts(ol), "h": [pts(h) for h in holes]})
    return out


def item_poly(it, layer):
    ps = pcbnew.SHAPE_POLY_SET()
    it.TransformShapeToPolygon(ps, layer, 0, FromMM(0.005), pcbnew.ERROR_INSIDE)
    return polys(ps)


b = pcbnew.LoadBoard(sys.argv[1])
d = {"layers": {}, "holes": [], "edge": [], "labels": []}
for name, l in LAYERS.items():
    items = []
    for z in b.Zones():
        if z.IsOnLayer(l) and not z.GetIsRuleArea():
            items.append({"k": "zone", "net": z.GetNetname(), "p": polys(z.GetFilledPolysList(l))})
    for t in b.GetTracks():
        if t.IsOnLayer(l):
            items.append({"k": "via" if t.Type() == pcbnew.PCB_VIA_T else "track", "net": t.GetNetname(), "p": item_poly(t, l)})
    for f in b.GetFootprints():
        for p in f.Pads():
            if p.IsOnLayer(l):
                items.append({"k": "pad", "net": p.GetNetname(), "p": item_poly(p, l)})
    d["layers"][name] = items
for t in b.GetTracks():
    if t.Type() == pcbnew.PCB_VIA_T:
        c = t.GetPosition()
        d["holes"].append((ToMM(c.x) - OX, ToMM(c.y) - OY, ToMM(t.GetDrillValue()) / 2))
for f in b.GetFootprints():
    for p in f.Pads():
        if p.HasHole():
            c = p.GetPosition()
            d["holes"].append((ToMM(c.x) - OX, ToMM(c.y) - OY, ToMM(min(p.GetDrillSize().x, p.GetDrillSize().y)) / 2))
    c = f.GetPosition()
    d["labels"].append((f.GetReference(), ToMM(c.x) - OX, ToMM(c.y) - OY, f.IsFlipped()))
for s in b.GetDrawings():
    if s.GetLayer() == pcbnew.Edge_Cuts:
        ps = pcbnew.SHAPE_POLY_SET()
        s.TransformShapeToPolygon(ps, pcbnew.Edge_Cuts, 0, FromMM(0.005), pcbnew.ERROR_INSIDE)
        d["edge"] += polys(ps)
json.dump(d, open(sys.argv[2], "w"))
print("dumped", sys.argv[2])
