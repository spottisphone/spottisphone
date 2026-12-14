"""Greedy placement legaliser: keeps fixed parts where placement.py puts them, then moves every other part to the
nearest spot (spiral search, 0.2 mm steps, optional 90-degree turn) where its courtyard overlaps nothing and stays
inside the board. Used by build.py; prints what moved and how far."""
import math

import pcbnew
from pcbnew import FromMM, ToMM

FIXED = {"U1", "H1", "H2", "J1", "J2", "J3", "J4", "J5", "J6"}
FIRST = ["U5", "C16", "U4", "U7", "U6", "U2", "U3", "L1", "C1", "Q1", "D1", "D2", "D3", "Q2", "Q3", "Q4", "SW1", "SW2",
         "JP1", "JP2", "JP3", "C22", "C21", "C24", "C5", "C12", "C15", "C25", "C2", "C8"]
GAP = 0.1      # mm between courtyards
EDGE = 0.25    # mm from board edge for movable parts


def rel_box(fp):
    try:
        bb = fp.GetCourtyard(pcbnew.F_CrtYd).BBox()
        if bb.GetWidth() == 0:
            raise ValueError
    except Exception:
        bb = fp.GetBoundingBox(False)
    p = fp.GetPosition()
    return (ToMM(bb.GetX() - p.x), ToMM(bb.GetY() - p.y), ToMM(bb.GetRight() - p.x), ToMM(bb.GetBottom() - p.y))


def legalize(board, place, W, H, OX, OY, log=print):
    fps = {f.GetReference(): f for f in board.GetFootprints()}
    placed = []  # absolute boxes (x0, y0, x1, y1) in board mm

    def box_at(rb, x, y):
        return (x + rb[0], y + rb[1], x + rb[2], y + rb[3])

    def free(bx):
        if bx[0] < EDGE or bx[1] < EDGE or bx[2] > W - EDGE or bx[3] > H - EDGE:
            return False
        for o in placed:
            if bx[0] < o[2] + GAP and bx[2] > o[0] - GAP and bx[1] < o[3] + GAP and bx[3] > o[1] - GAP:
                return False
        return True

    for ref in FIXED:
        f = fps[ref]
        rb = rel_box(f)
        x, y, _ = place[ref]
        placed.append(box_at(rb, x, y))
    back = {r for r, f in fps.items() if f.IsFlipped()}
    order = [r for r in FIRST if r in fps and r not in FIXED and r not in back] + \
            [r for r in fps if r not in FIXED and r not in FIRST and r not in back]
    moved = []
    for ref in order:
        f = fps[ref]
        x0, y0, rot0 = place[ref]
        best = None
        for rot in (rot0, (rot0 + 90) % 360):
            f.SetOrientationDegrees(rot)
            f.SetPosition(pcbnew.VECTOR2I(FromMM(OX + x0), FromMM(OY + y0)))
            rb = rel_box(f)
            for r in [0] + [k * 0.2 for k in range(1, 60)]:
                n = max(1, int(2 * math.pi * r / 0.2)) if r else 1
                found = None
                for i in range(n):
                    a = 2 * math.pi * i / n
                    x, y = x0 + r * math.cos(a), y0 + r * math.sin(a)
                    if free(box_at(rb, x, y)):
                        found = (x, y)
                        break
                if found:
                    d = r + (0.3 if rot != rot0 else 0)   # small preference for the intended rotation
                    if best is None or d < best[0]:
                        best = (d, found[0], found[1], rot, rb)
                    break
        if best is None:
            log(f"  could not place {ref}")
            continue
        d, x, y, rot, rb = best
        f.SetOrientationDegrees(rot)
        f.SetPosition(pcbnew.VECTOR2I(FromMM(OX + x), FromMM(OY + y)))
        placed.append(box_at(rb, x, y))
        if d > 0.05:
            moved.append((ref, round(d, 1)))
    log(f"legaliser: {len(moved)} parts moved; furthest: {sorted(moved, key=lambda m: -m[1])[:8]}")
    return moved
