"""Draw the placement as a labelled, colour-coded picture (run with KiCad's Python; PIL from system python not needed:
writes a JSON of boxes, then plain python3 draws it)."""
import json, os, sys
import pcbnew
b = pcbnew.LoadBoard(sys.argv[1])
OX, OY = 100.0, 100.0
out = []
for f in b.GetFootprints():
    try:
        bb = f.GetCourtyard(pcbnew.F_CrtYd).BBox()
        if bb.GetWidth() == 0: raise ValueError
    except Exception:
        bb = f.GetBoundingBox(False)
    pads = [(pcbnew.ToMM(p.GetPosition().x) - OX, pcbnew.ToMM(p.GetPosition().y) - OY, pcbnew.ToMM(p.GetSize().x), pcbnew.ToMM(p.GetSize().y),
             p.GetOrientationDegrees()) for p in f.Pads()]
    out.append(dict(ref=f.GetReference(), x0=pcbnew.ToMM(bb.GetX()) - OX, y0=pcbnew.ToMM(bb.GetY()) - OY,
                    x1=pcbnew.ToMM(bb.GetRight()) - OX, y1=pcbnew.ToMM(bb.GetBottom()) - OY, pads=pads))
json.dump(out, open(sys.argv[2], "w"))
