"""GND stitching: give every ground pad that doesn't reach the In1 ground plane its own via.

After the router and the pours, some GND pads sit in a pour island with no via, or have no pour around them at all
(a "starved" thermal). For each one this finds the nearest spot within 2.5 mm where a 0.5/0.3 mm via clears every
other net's copper on all four layers, every hole, every pad and the board edge, and where a short 0.2 mm track
from the pad to it clears other nets on the pad's layer, then adds the via and the track. Used by finish.py."""
import math

import pcbnew
from pcbnew import FromMM, ToMM, VECTOR2I

VIA_D, VIA_DRILL = 0.5, 0.3
TRACK_W = 0.2
CL = 0.127         # copper to other nets
PAD_GAP = 0.1      # via copper to any pad (no via-in-pad on small parts)
HOLE_CL = 0.25     # hole edge to hole edge
EDGE_CL = 0.3      # copper to board edge
SEARCH = 2.5       # mm around the pad
STEP = 0.1
CU = [pcbnew.F_Cu, pcbnew.In1_Cu, pcbnew.In2_Cu, pcbnew.B_Cu]
CONN_T = [pcbnew.PCB_TRACE_T, pcbnew.PCB_VIA_T, pcbnew.PCB_PAD_T, pcbnew.PCB_ZONE_T]


def reaches_plane(conn, item):
    """True if the item's copper cluster holds a via or a plated hole (both pass through the In1 GND plane)."""
    if item.Type() == pcbnew.PCB_PAD_T and item.GetAttribute() == pcbnew.PAD_ATTRIB_PTH:
        return True
    for it in conn.GetConnectedItems(item):
        if it.Type() == pcbnew.PCB_VIA_T:
            return True
        if it.Type() == pcbnew.PCB_PAD_T and it.GetAttribute() == pcbnew.PAD_ATTRIB_PTH:
            return True
    return False


def _near(item, c, r):
    bb = item.GetBoundingBox()
    return not (ToMM(bb.GetRight()) < c[0] - r or ToMM(bb.GetX()) > c[0] + r or
                ToMM(bb.GetBottom()) < c[1] - r or ToMM(bb.GetY()) > c[1] + r)


def _obstacles(b, gnd, c):
    r = SEARCH + 2
    other = {l: [] for l in CU}     # other-net copper shapes by layer
    pads = {pcbnew.F_Cu: [], pcbnew.B_Cu: []}   # all pads, any net
    holes, edges = [], []
    items = list(b.GetTracks()) + [p for f in b.GetFootprints() for p in f.Pads()]
    for it in items:
        if not _near(it, c, r):
            continue
        is_pad = it.Type() == pcbnew.PCB_PAD_T
        for l in CU:
            if not it.IsOnLayer(l):
                continue
            if is_pad and not it.IsOnCopperLayer():
                continue
            sh = it.GetEffectiveShape(l)
            if it.GetNetCode() != gnd.GetNetCode():
                other[l].append(sh)
            if is_pad and l in pads:
                pads[l].append(sh)
        if (is_pad and it.HasHole()) or it.Type() == pcbnew.PCB_VIA_T:
            holes.append(it.GetEffectiveHoleShape())
    for d in b.GetDrawings():
        if d.GetLayer() == pcbnew.Edge_Cuts:
            edges.append(d.GetEffectiveShape())
    return other, pads, holes, edges


def _via_ok(p, obs):
    other, pads, holes, edges = obs
    pos = VECTOR2I(FromMM(p[0]), FromMM(p[1]))
    ring = pcbnew.SHAPE_CIRCLE(pos, FromMM(VIA_D / 2))
    hole = pcbnew.SHAPE_CIRCLE(pos, FromMM(VIA_DRILL / 2))
    if any(e.Collide(ring, FromMM(EDGE_CL)) for e in edges):
        return False
    if any(h.Collide(hole, FromMM(HOLE_CL)) for h in holes):
        return False
    for l in CU:
        if any(s.Collide(ring, FromMM(CL)) for s in other[l]):
            return False
    for l in pads:
        if any(s.Collide(ring, FromMM(PAD_GAP)) for s in pads[l]):
            return False
    return True


def _track_ok(a, p, layer, obs):
    seg = pcbnew.SHAPE_SEGMENT(VECTOR2I(FromMM(a[0]), FromMM(a[1])), VECTOR2I(FromMM(p[0]), FromMM(p[1])),
                               FromMM(TRACK_W))
    return not any(s.Collide(seg, FromMM(CL)) for s in obs[0][layer])


def _exits(pad):
    """Points just off each side of the pad, so a track can leave it straight before turning to the via."""
    bb = pad.GetBoundingBox()
    x0, y0, x1, y1 = ToMM(bb.GetX()), ToMM(bb.GetY()), ToMM(bb.GetRight()), ToMM(bb.GetBottom())
    cx, cy, d = (x0 + x1) / 2, (y0 + y1) / 2, CL + TRACK_W / 2 + 0.05
    return [(cx, y0 - d), (cx, y1 + d), (x0 - d, cy), (x1 + d, cy)]


def _add_track(b, path, layer, gnd, lock):
    for q0, q1 in zip(path, path[1:]):
        t = pcbnew.PCB_TRACK(b)
        t.SetStart(VECTOR2I(FromMM(q0[0]), FromMM(q0[1])))
        t.SetEnd(VECTOR2I(FromMM(q1[0]), FromMM(q1[1])))
        t.SetWidth(FromMM(TRACK_W))
        t.SetLayer(layer)
        t.SetNet(gnd)
        t.SetLocked(lock)
        b.Add(t)


def _to_epad(pad, layer, obs):
    """A chip's ground pin next to its exposed pad (which has thermal vias to the plane): a short stub inwards to the
    pad keeps the outside of the chip free for its signals. Returns the stub's end point or None."""
    fp = pad.GetParentFootprint()
    c = (ToMM(pad.GetPosition().x), ToMM(pad.GetPosition().y))
    for q in fp.Pads():
        if q.GetNetCode() != pad.GetNetCode() or q.GetNumber() == pad.GetNumber() or not q.IsOnLayer(layer):
            continue
        if q.GetAttribute() != pcbnew.PAD_ATTRIB_SMD:
            continue
        if not any(v.GetNumber() == q.GetNumber() and v.GetAttribute() == pcbnew.PAD_ATTRIB_PTH for v in fp.Pads()):
            continue   # only an exposed pad with its own thermal vias reaches the plane
        bb = q.GetBoundingBox()
        x0, y0, x1, y1 = ToMM(bb.GetX()), ToMM(bb.GetY()), ToMM(bb.GetRight()), ToMM(bb.GetBottom())
        e = (min(max(c[0], x0 + 0.15), x1 - 0.15), min(max(c[1], y0 + 0.15), y1 - 0.15))
        if math.hypot(e[0] - c[0], e[1] - c[1]) < 2.0 and _track_ok(c, e, layer, obs):
            return e
    return None


def stitch_pad(b, pad, gnd, lock=False):
    pos = pad.GetPosition()
    c = (ToMM(pos.x), ToMM(pos.y))
    layer = pcbnew.F_Cu if pad.IsOnLayer(pcbnew.F_Cu) else pcbnew.B_Cu
    obs = _obstacles(b, gnd, c)
    e = _to_epad(pad, layer, obs)
    if e:
        _add_track(b, [c, e], layer, gnd, lock)
        return e
    n = int(SEARCH / STEP)
    cands = sorted(((c[0] + i * STEP, c[1] + j * STEP) for i in range(-n, n + 1) for j in range(-n, n + 1)
                    if 0 < math.hypot(i, j) * STEP <= SEARCH), key=lambda q: math.hypot(q[0] - c[0], q[1] - c[1]))
    exits = _exits(pad)
    for p in cands:
        if not _via_ok(p, obs):
            continue
        path = None
        if _track_ok(c, p, layer, obs):
            path = [c, p]
        else:
            for e in exits:
                if _track_ok(c, e, layer, obs) and _track_ok(e, p, layer, obs):
                    path = [c, e, p]
                    break
        if path:
            v = pcbnew.PCB_VIA(b)
            v.SetPosition(VECTOR2I(FromMM(p[0]), FromMM(p[1])))
            v.SetWidth(FromMM(VIA_D))
            v.SetDrill(FromMM(VIA_DRILL))
            v.SetLayerPair(pcbnew.F_Cu, pcbnew.B_Cu)
            v.SetNet(gnd)
            v.SetLocked(lock)
            b.Add(v)
            _add_track(b, path, layer, gnd, lock)
            return p
    return None


def stitch(b, fill, log=print, rounds=4, lock=False):
    gnd = b.FindNet("GND")
    added, failed, tried = [], [], set()
    for _ in range(rounds):
        fill(b)
        conn = b.GetConnectivity()
        todo = [p for f in b.GetFootprints() for p in f.Pads()
                if p.GetNetCode() == gnd.GetNetCode() and not reaches_plane(conn, p)]
        if not todo:
            break
        done_any = False
        for pad in todo:
            conn = b.GetConnectivity()
            if reaches_plane(conn, pad):   # an earlier via this round may have joined it already (after refill)
                continue
            name = f"{pad.GetParentFootprint().GetReference()}.{pad.GetNumber()}"
            key = (name, pad.GetPosition().x, pad.GetPosition().y)
            if key in tried:
                continue
            tried.add(key)
            p = stitch_pad(b, pad, gnd, lock)
            if p:
                added.append((name, round(p[0], 2), round(p[1], 2)))
                done_any = True
                fill(b)
            elif name not in failed:
                failed.append(name)
        if not done_any:
            break
    log(f"stitch: {len(added)} GND vias added {added}; no room: {failed}")
    return added, failed


def _island_connected(polys, i, anchors):
    return any(polys.Contains(a, i) for a in anchors)


def stitch_islands(b, fill, log=print):
    """Put a via inside every GND pour island on F.Cu/B.Cu that holds no via (and no plated GND hole)."""
    gnd = b.FindNet("GND")
    fill(b)
    added = []
    for z in [z for z in b.Zones() if z.GetNetCode() == gnd.GetNetCode() and z.GetLayer() in (pcbnew.F_Cu, pcbnew.B_Cu)]:
        layer = z.GetLayer()
        anchors = [t.GetPosition() for t in b.GetTracks() if t.Type() == pcbnew.PCB_VIA_T and t.GetNetCode() == gnd.GetNetCode()]
        for f in b.GetFootprints():
            for p in f.Pads():
                if p.GetNetCode() == gnd.GetNetCode() and p.GetAttribute() == pcbnew.PAD_ATTRIB_PTH:
                    c, r = p.GetPosition(), max(p.GetSize().x, p.GetSize().y) // 2 + FromMM(0.4)
                    anchors += [VECTOR2I(c.x + dx, c.y + dy) for dx, dy in ((r, 0), (-r, 0), (0, r), (0, -r))]
        polys = z.GetFilledPolysList(layer)
        for i in range(polys.OutlineCount()):
            if _island_connected(polys, i, anchors):
                continue
            bb = polys.Outline(i).BBox()
            x0, y0, x1, y1 = ToMM(bb.GetX()), ToMM(bb.GetY()), ToMM(bb.GetRight()), ToMM(bb.GetBottom())
            cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
            obs = _obstacles(b, gnd, (cx, cy))
            pts = sorted(((x0 + k * STEP, y0 + j * STEP) for k in range(int((x1 - x0) / STEP) + 1)
                          for j in range(int((y1 - y0) / STEP) + 1)), key=lambda q: math.hypot(q[0] - cx, q[1] - cy))
            for q in pts:
                pos = VECTOR2I(FromMM(q[0]), FromMM(q[1]))
                if polys.Contains(pos, i) and _via_ok(q, obs):
                    v = pcbnew.PCB_VIA(b)
                    v.SetPosition(pos)
                    v.SetWidth(FromMM(VIA_D))
                    v.SetDrill(FromMM(VIA_DRILL))
                    v.SetLayerPair(pcbnew.F_Cu, pcbnew.B_Cu)
                    v.SetNet(gnd)
                    b.Add(v)
                    anchors.append(pos)
                    added.append((b.GetLayerName(layer), round(q[0], 2), round(q[1], 2)))
                    break
    log(f"stitch islands: {len(added)} vias {added}")
    return added
