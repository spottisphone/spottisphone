"""Finish what the autorouter left: KiCad side of a small grid router (rest_route.py does the routing).

dump(board, path): every copper item (tracks, vias, pads; not zones, which are refilled afterwards) as polygons with
its net and connectivity cluster, the holes and the outline, plus the tasks: nets split into more than one cluster,
and GND clusters that don't reach the In1 plane (no via, no plated hole).
apply(board, path): remove the tracks/vias rest_route.py ripped up and add the ones it found.
Run under KiCad's Python; finish.py calls both, with rest_route.py in the system Python (numpy, scipy) in between."""
import json

import pcbnew
from pcbnew import FromMM, ToMM, VECTOR2I

LAYERS = {"F.Cu": pcbnew.F_Cu, "In1.Cu": pcbnew.In1_Cu, "In2.Cu": pcbnew.In2_Cu, "B.Cu": pcbnew.B_Cu}


def _polys(ps, ox, oy):
    out = []
    for i in range(ps.OutlineCount()):
        ol = ps.Outline(i)
        out.append([(round(ToMM(ol.CPoint(k).x) - ox, 4), round(ToMM(ol.CPoint(k).y) - oy, 4)) for k in range(ol.PointCount())])
    return out


def _item_polys(it, layer, ox, oy):
    ps = pcbnew.SHAPE_POLY_SET()
    it.TransformShapeToPolygon(ps, layer, 0, FromMM(0.005), pcbnew.ERROR_INSIDE)
    return _polys(ps, ox, oy)


def _on(it, l):
    if it.Type() == pcbnew.PCB_PAD_T:
        return it.IsOnLayer(l) and it.FlashLayer(l)
    return it.IsOnLayer(l)


def dump(b, path, ox=100.0, oy=100.0, W=34.0, H=56.0, R=1.5, widths=None):
    b.BuildConnectivity()
    conn = b.GetConnectivity()
    items = list(b.GetTracks()) + [p for f in b.GetFootprints() for p in f.Pads()]
    uid = {it.m_Uuid.AsString(): k for k, it in enumerate(items)}
    out_items, holes = [], []
    for k, it in enumerate(items):
        polys = {n: _item_polys(it, l, ox, oy) for n, l in LAYERS.items() if _on(it, l)}
        out_items.append({"id": k, "net": it.GetNetname(), "polys": polys, "uuid": it.m_Uuid.AsString(),
                          "kind": "via" if it.Type() == pcbnew.PCB_VIA_T else ("pad" if it.Type() == pcbnew.PCB_PAD_T else "track")})
        if it.Type() == pcbnew.PCB_VIA_T:
            c = it.GetPosition()
            out_items[-1]["hole"] = (ToMM(c.x) - ox, ToMM(c.y) - oy, ToMM(it.GetDrillValue()) / 2, True)
        elif it.Type() == pcbnew.PCB_PAD_T and it.HasHole():
            c = it.GetPosition()
            out_items[-1]["hole"] = (ToMM(c.x) - ox, ToMM(c.y) - oy, ToMM(min(it.GetDrillSize().x, it.GetDrillSize().y)) / 2,
                                     it.GetAttribute() == pcbnew.PAD_ATTRIB_PTH)
        if "hole" in out_items[-1]:
            holes.append(out_items[-1]["hole"])
    # clusters per net
    cluster = {}
    plane_ok = {}
    for k, it in enumerate(items):
        if k in cluster or not it.GetNetname():
            continue
        members = [k]
        reach = it.Type() == pcbnew.PCB_VIA_T or (it.Type() == pcbnew.PCB_PAD_T and it.GetAttribute() == pcbnew.PAD_ATTRIB_PTH)
        for o in conn.GetConnectedItems(it):
            j = uid.get(o.m_Uuid.AsString())
            if o.Type() == pcbnew.PCB_VIA_T or (o.Type() == pcbnew.PCB_PAD_T and o.GetAttribute() == pcbnew.PAD_ATTRIB_PTH):
                reach = True
            if j is not None and items[j].GetNetCode() == it.GetNetCode():
                members.append(j)
        cid = k
        for j in members:
            cluster[j] = cid
        plane_ok[cid] = reach
    for k, o in enumerate(out_items):
        o["cluster"] = cluster.get(k, -1)
    tasks = []
    by_net = {}
    for k, o in enumerate(out_items):
        if o["net"]:
            by_net.setdefault(o["net"], set()).add(o["cluster"])
    for net, cl in sorted(by_net.items()):
        if net == "GND":
            for c in sorted(cl):
                if not plane_ok[c]:
                    tasks.append({"net": net, "kind": "plane", "clusters": [c]})
        elif len(cl) > 1:
            tasks.append({"net": net, "kind": "connect", "clusters": sorted(cl)})
    json.dump({"W": W, "H": H, "R": R, "items": out_items, "holes": holes, "tasks": tasks,
               "plane_clusters": [c for c, ok in plane_ok.items() if ok], "widths": widths or {}}, open(path, "w"))
    return tasks


def apply(b, path, ox=100.0, oy=100.0):
    d = json.load(open(path))
    gone = set(d.get("remove", []))
    for t in [t for t in b.GetTracks() if t.m_Uuid.AsString() in gone]:   # tracks/vias the router ripped up
        b.Remove(t)
    nets = {}
    P = lambda x, y: VECTOR2I(FromMM(ox + x), FromMM(oy + y))
    for net, layer, x1, y1, x2, y2, w in d["tracks"]:
        if abs(x1 - x2) < 1e-4 and abs(y1 - y2) < 1e-4:
            continue
        t = pcbnew.PCB_TRACK(b)
        t.SetStart(P(x1, y1))
        t.SetEnd(P(x2, y2))
        t.SetWidth(FromMM(w))
        t.SetLayer(LAYERS[layer])
        t.SetNet(nets.setdefault(net, b.FindNet(net)))
        b.Add(t)
    for net, x, y, dia, drill in d["vias"]:
        v = pcbnew.PCB_VIA(b)
        v.SetPosition(P(x, y))
        v.SetWidth(FromMM(dia))
        v.SetDrill(FromMM(drill))
        v.SetLayerPair(pcbnew.F_Cu, pcbnew.B_Cu)
        v.SetNet(nets.setdefault(net, b.FindNet(net)))
        b.Add(v)
    return len(d["tracks"]), len(d["vias"]), len(gone), d.get("failed", [])
