"""Grid router for the connections Freerouting left unfinished (see rest.py, which dumps the board and applies the
result). Runs in the system Python (numpy, scipy, PIL).

The board is rasterised at 0.05 mm per layer (F.Cu, In2.Cu, B.Cu; In1.Cu is the solid GND plane, so no tracks there).
For each task it measures, from every cell, the distance to other nets' copper, holes, pads and the board edge, so a
cell is usable for a track's centreline only if the track would keep the clearance (plus a margin for the raster),
and a via fits only where it clears everything on all layers and doesn't touch any pad. Then A* finds the shortest
path from the cluster to the rest of its net (or, for a GND cluster cut off from the plane, to the nearest spot a via
fits), with a via costing 1 mm of track. Paths are straightened (string-pulled), and each route is added to the map
before the next. usage: python3 rest_route.py DUMP.json OUT.json"""
import heapq
import json
import math
import sys

import numpy as np
from PIL import Image, ImageDraw
from scipy.ndimage import distance_transform_edt as edt

RES = 0.05
MARGIN = 0.04          # raster error allowance (half a cell diagonal is 0.035)
CL = 0.127             # copper to other nets
EDGE_CL = 0.3          # copper to board edge (rule is 0.25)
HOLE_CL = 0.2          # copper to unplated hole
HOLE2HOLE = 0.25
PAD_GAP = 0.1          # via copper to any pad
VIA_D, VIA_DRILL = 0.5, 0.3
VIA_COST = 1.0 / RES   # a via costs the same as 1 mm of track
DEFAULT_W, GND_W = 0.127, 0.2
ROUTE_LAYERS = ["F.Cu", "In2.Cu", "B.Cu"]

d = json.load(open(sys.argv[1]))
W, H, R = d["W"], d["H"], d["R"]
X0, Y0 = -0.5, -0.5
NX, NY = int((W + 1) / RES), int((H + 1) / RES)
NL = len(ROUTE_LAYERS)
items = d["items"]
nets = sorted({it["net"] for it in items if it["net"]})
NID = {n: i + 1 for i, n in enumerate(nets)}


def px(p):
    return ((p[0] - X0) / RES, (p[1] - Y0) / RES)


def to_mm(i, j):
    return (round(X0 + (i + 0.5) * RES, 4), round(Y0 + (j + 0.5) * RES, 4))


def blank(mode="I"):
    return Image.new(mode, (NX, NY), 0)


def arr(im):
    return np.array(im, dtype=np.int32)


# --- rasters
ripped = set()        # ids of items the router has ripped up
new_copper = []       # what it has added: ("track", L, a, b, w, nid) / ("via", p, nid)
NOT_RIPPABLE = {"GND", "V3V3", "V5", "VBUS", "V5_CORD", "VBELL", "BST_SW", "VMIC"}


def render(skip=lambda it: False, value=None):
    """Label raster per layer: net id per cell (unconnected pads: a unique id that blocks every net)."""
    out = {}
    for L in ROUTE_LAYERS:
        im = blank()
        dr = ImageDraw.Draw(im)
        for it in items:
            if it["id"] in ripped or skip(it):
                continue
            lid = value(it) if value else NID.get(it["net"], 100000 + it["id"])
            for poly in it["polys"].get(L, []):
                if len(poly) > 2:
                    dr.polygon([px(p) for p in poly], fill=lid, outline=lid)
        out[L] = arr(im)
    return out


lab = render()
pads = {}
for L in ("F.Cu", "B.Cu"):
    im = blank("L")
    dr = ImageDraw.Draw(im)
    for it in items:
        if it["kind"] == "pad":
            for poly in it["polys"].get(L, []):
                if len(poly) > 2:
                    dr.polygon([px(p) for p in poly], fill=1, outline=1)
    pads[L] = arr(im) > 0


def circles(lst):
    im = blank("L")
    dr = ImageDraw.Draw(im)
    for x, y, r in lst:
        a, b = px((x - r, y - r)), px((x + r, y + r))
        dr.ellipse([a, b], fill=1, outline=1)
    return arr(im) > 0


holes_new = []


def holes_now():
    return [tuple(it["hole"][:3]) for it in items if "hole" in it and it["id"] not in ripped] + holes_new
npth = circles([(x, y, r) for x, y, r, plated in d["holes"] if not plated])
yy, xx = np.mgrid[0:NY, 0:NX]
cx, cy = X0 + (xx + 0.5) * RES, Y0 + (yy + 0.5) * RES
qx, qy = np.clip(cx, R, W - R), np.clip(cy, R, H - R)
inside = ((cx >= 0) & (cx <= W) & (cy >= 0) & (cy <= H) & ((cx - qx) ** 2 + (cy - qy) ** 2 <= R * R))
d_edge = edt(inside) * RES
d_npth = edt(~npth) * RES
d_pad = {L: edt(~m) * RES for L, m in pads.items()}


def cluster_masks(net):
    """Per layer: cluster id raster (-1 = none) for this net's copper."""
    out = {}
    for L in ROUTE_LAYERS:
        im = blank()
        dr = ImageDraw.Draw(im)
        for it in items:
            if it["net"] == net:
                for poly in it["polys"].get(L, []):
                    if len(poly) > 2:
                        dr.polygon([px(p) for p in poly], fill=it["cluster"] + 1, outline=it["cluster"] + 1)
        out[L] = arr(im) - 1
    return out


def draw_track(L, a, b, w, nid, record=True):
    if record:
        new_copper.append(("track", L, a, b, w, nid))
    im = Image.fromarray(lab[L].astype(np.int32), mode="I")
    dr = ImageDraw.Draw(im)
    pa, pb = px(a), px(b)
    r = w / 2 / RES
    dr.line([pa, pb], fill=nid, width=max(1, int(round(w / RES))))
    for p in (pa, pb):
        dr.ellipse([p[0] - r, p[1] - r, p[0] + r, p[1] + r], fill=nid, outline=nid)
    lab[L] = arr(im)


def draw_via(p, nid, record=True):
    if record:
        new_copper.append(("via", p, nid))
    for L in ROUTE_LAYERS:
        im = Image.fromarray(lab[L].astype(np.int32), mode="I")
        dr = ImageDraw.Draw(im)
        q, r = px(p), VIA_D / 2 / RES
        dr.ellipse([q[0] - r, q[1] - r, q[0] + r, q[1] + r], fill=nid, outline=nid)
        lab[L] = arr(im)
    holes_new.append((p[0], p[1], VIA_DRILL / 2))


def maps(nid, hw, labs):
    """Usable cells for a track centreline (per layer) and via spots, given label rasters."""
    vr = VIA_D / 2
    d_hole = edt(~circles(holes_now())) * RES
    free, d_other = [], []
    for L in ROUTE_LAYERS:
        other = (labs[L] != 0) & (labs[L] != nid)
        do = edt(~other) * RES
        d_other.append(do)
        f = (do >= CL + hw + MARGIN) & (d_edge >= EDGE_CL + hw + MARGIN) & (d_npth >= HOLE_CL + hw + MARGIN)
        f |= (labs[L] == nid) & (do >= CL + hw)
        free.append(f)
    via_ok = (d_edge >= EDGE_CL + vr + MARGIN) & (d_hole >= HOLE2HOLE + VIA_DRILL / 2 + MARGIN)
    for do in d_other:
        via_ok &= do >= CL + vr + MARGIN
    for L in d_pad:
        via_ok &= d_pad[L] >= PAD_GAP + vr + MARGIN
    return free, via_ok


def width(net):
    return GND_W if net == "GND" else d["widths"].get(net, DEFAULT_W)


def route(task, cm=None, soft=False):
    """Route one task. soft=True: cells blocked only by rippable signal tracks/vias cost extra instead of being
    walls; returns the ids of the items in the way instead of routing."""
    net = task["net"]
    nid = NID[net]
    w = width(net)
    hw = w / 2
    free, via_ok = maps(nid, hw, lab)
    if soft:
        hard = render(skip=lambda it: it["kind"] != "pad" and it["net"] and it["net"] not in NOT_RIPPABLE and it["net"] != net)
        for c in new_copper:   # what this run added stays hard
            for L in ([c[1]] if c[0] == "track" else ROUTE_LAYERS):
                im = Image.fromarray(hard[L].astype(np.int32), mode="I")
                if c[0] == "track":
                    _, _, a, b, ww, n = c
                    ImageDraw.Draw(im).line([px(a), px(b)], fill=n, width=max(1, int(round(ww / RES))))
                else:
                    q, rr = px(c[1]), VIA_D / 2 / RES
                    ImageDraw.Draw(im).ellipse([q[0] - rr, q[1] - rr, q[0] + rr, q[1] + rr], fill=c[2])
                hard[L] = arr(im)
        free_h, via_h = maps(nid, hw, hard)
        pen = np.stack([(free_h[k] & ~free[k]).astype(np.float32) * 40 for k in range(NL)])
        via_pen = (via_h & ~via_ok).astype(np.float32) * 400
        free, via_ok = free_h, via_h
    cm = cm if cm is not None else cluster_masks(net)
    have = set(task["clusters"][:1])
    want = set(task["clusters"][1:])
    plane = set(d["plane_clusters"])
    all_tracks, all_vias = [], []
    while True:
        src = np.stack([np.isin(cm[L], list(have)) for L in ROUTE_LAYERS]) & np.stack(free)
        if task["kind"] == "plane":
            tgt = np.stack([np.isin(cm[L], list(plane)) for L in ROUTE_LAYERS]) | np.stack([via_ok & free[k] for k in range(NL)])
        else:
            tgt = np.stack([np.isin(cm[L], list(want)) for L in ROUTE_LAYERS])
        tgt &= np.stack(free) & ~src
        if not tgt.any() or not src.any():
            return None
        h = edt(~tgt.any(axis=0)) if task["kind"] == "connect" else np.zeros((NY, NX))
        path = astar(src, tgt, np.stack(free), via_ok, h, *((pen, via_pen) if soft else ()))
        if path is None:
            return None
        if soft:
            return in_the_way(path, nid, hw)
        # turn the cell path into tracks and vias
        tracks, vias, runs, cur = [], [], [], [path[0]]
        for st in path[1:]:
            if st[0] != cur[-1][0]:
                runs.append(cur)
                vias.append(to_mm(st[2], st[1]))
                cur = [st]
            else:
                cur.append(st)
        runs.append(cur)
        end = path[-1]
        end_cluster = int(cm[ROUTE_LAYERS[end[0]]][end[1], end[2]])
        if task["kind"] == "plane" and end_cluster not in plane:
            vias.append(to_mm(end[2], end[1]))
        for run in runs:
            k = run[0][0]
            pts = straighten([(s[1], s[2]) for s in run], free[k])
            for p0, p1 in zip(pts, pts[1:]):
                a_mm, b_mm = to_mm(p0[1], p0[0]), to_mm(p1[1], p1[0])
                tracks.append((net, ROUTE_LAYERS[k], *a_mm, *b_mm, w))
                draw_track(ROUTE_LAYERS[k], a_mm, b_mm, w, nid)
        for v in vias:
            draw_via(v, nid)
        all_tracks += tracks
        all_vias += [(net, x, y, VIA_D, VIA_DRILL) for x, y in vias]
        if task["kind"] == "plane":
            return all_tracks, all_vias
        have.add(end_cluster)
        want.discard(end_cluster)
        if not want:
            return all_tracks, all_vias
        for L in ROUTE_LAYERS:   # the new copper joins the source cluster
            cm[L][(lab[L] == nid) & (cm[L] == -1)] = min(have)


def astar(src, tgt, free, via_ok, h, pen=None, via_pen=None):
    NL_, ny, nx = free.shape
    g = np.full(free.shape, np.inf, dtype=np.float32)
    prev = np.full(free.shape, -1, dtype=np.int64)
    heap = []
    for k, y, x in zip(*np.nonzero(src)):
        g[k, y, x] = 0
        heapq.heappush(heap, (h[y, x], 0.0, int(k), int(y), int(x)))
    steps = [(-1, 0, 1.0), (1, 0, 1.0), (0, -1, 1.0), (0, 1, 1.0),
             (-1, -1, math.sqrt(2)), (-1, 1, math.sqrt(2)), (1, -1, math.sqrt(2)), (1, 1, math.sqrt(2))]
    while heap:
        f, gc, k, y, x = heapq.heappop(heap)
        if gc > g[k, y, x]:
            continue
        if tgt[k, y, x]:
            path = [(k, y, x)]
            p = prev[k, y, x]
            while p >= 0:
                k2, rem = divmod(int(p), ny * nx)
                y2, x2 = divmod(rem, nx)
                path.append((k2, y2, x2))
                p = prev[k2, y2, x2]
            return path[::-1]
        me = (k * ny + y) * nx + x
        for dy, dx, c in steps:
            y2, x2 = y + dy, x + dx
            if 0 <= y2 < ny and 0 <= x2 < nx and free[k, y2, x2]:
                if dy and dx and not (free[k, y, x2] or free[k, y2, x]):
                    continue
                ng = gc + c + (pen[k, y2, x2] if pen is not None else 0)
                if ng < g[k, y2, x2]:
                    g[k, y2, x2] = ng
                    prev[k, y2, x2] = me
                    heapq.heappush(heap, (ng + h[y2, x2], ng, k, y2, x2))
        if via_ok[y, x]:
            for k2 in range(NL_):
                if k2 != k and free[k2, y, x]:
                    ng = gc + VIA_COST + (via_pen[y, x] if via_pen is not None else 0)
                    if ng < g[k2, y, x]:
                        g[k2, y, x] = ng
                        prev[k2, y, x] = me
                        heapq.heappush(heap, (ng + h[y, x], ng, k2, y, x))
    return None


def in_the_way(path, nid, hw):
    """Ids of rippable items whose copper is too close to the soft path."""
    rid = render(skip=lambda it: it["kind"] == "pad" or not it["net"] or it["net"] in NOT_RIPPABLE or NID[it["net"]] == nid,
                 value=lambda it: it["id"] + 1)
    ids = set()
    prev_k = path[0][0]
    for k, y, x in path:
        layers = [ROUTE_LAYERS[k]] if k == prev_k else ROUTE_LAYERS   # a layer change is a via: all layers
        rad = (CL + (hw if k == prev_k else VIA_D / 2) + MARGIN) / RES
        n = int(math.ceil(rad))
        for L in layers:
            win = rid[L][max(0, y - n):y + n + 1, max(0, x - n):x + n + 1]
            yy_, xx_ = np.nonzero(win)
            for a, b_ in zip(yy_, xx_):
                if (a + max(0, y - n) - y) ** 2 + (b_ + max(0, x - n) - x) ** 2 <= rad * rad:
                    ids.add(int(win[a, b_]) - 1)
        prev_k = k
    return {"rip": ids}


def components(net):
    """Cluster raster for a net from its copper as it is now (after rip-ups): connected areas per layer, joined
    across layers by its vias and plated pads."""
    from scipy.ndimage import label
    nid = NID[net]
    comp, base, parent = {}, 0, {}
    for L in ROUTE_LAYERS:
        c, n = label(lab[L] == nid, structure=np.ones((3, 3)))
        comp[L] = np.where(c > 0, c + base, 0)
        for i in range(1, n + 1):
            parent[base + i] = base + i
        base += n

    def find(a):
        while parent[a] != a:
            parent[a] = parent[parent[a]]
            a = parent[a]
        return a
    joins = [it["hole"][:2] for it in items if it["net"] == net and "hole" in it and it["id"] not in ripped]
    joins += [c[1] for c in new_copper if c[0] == "via" and c[2] == nid]
    for x, y in joins:
        i, j = int((x - X0) / RES), int((y - Y0) / RES)
        ids = [comp[L][j, i] for L in ROUTE_LAYERS if comp[L][j, i]]
        for a in ids[1:]:
            parent[find(a)] = find(ids[0])
    lut = np.array([0] + [find(i) for i in range(1, base + 1)], dtype=np.int64)
    cm = {L: lut[comp[L]] - 1 for L in ROUTE_LAYERS}
    roots = sorted({int(v) for L in ROUTE_LAYERS for v in np.unique(cm[L]) if v >= 0})
    return cm, roots


def rip_and_route(task, depth=0):
    """Find what's in the way, rip it up, route the task, then reconnect each net that lost copper."""
    global lab
    r = route(task, soft=True)
    if not r or not r["rip"]:
        return None
    rip = r["rip"]
    hit = sorted({items[i]["net"] for i in rip})
    ripped.update(rip)
    lab = render()
    for c in new_copper:
        (draw_track(*c[1:], record=False) if c[0] == "track" else draw_via(*c[1:], record=False))
    out = route(task)
    if out is None:
        return None
    tracks, vias = list(out[0]), list(out[1])
    for net in hit:
        cm, roots = components(net)
        if len(roots) > 1:
            t2 = {"net": net, "kind": "connect", "clusters": roots}
            o2 = route(t2, cm=cm)
            if o2 is None and depth < 1:
                o2 = rip_and_route(t2, depth + 1)
            if o2 is None:
                failed.append(f"{net} (after rip-up)")
                continue
            tracks += o2[0]
            vias += o2[1]
    print(f"  rip-up for {task['net']}: removed {len(rip)} pieces of {hit}")
    return tracks, vias


def clear_line(a, b, free_k):
    n = int(max(abs(b[0] - a[0]), abs(b[1] - a[1])) * 2) + 1
    for t in range(n + 1):
        y = a[0] + (b[0] - a[0]) * t / n
        x = a[1] + (b[1] - a[1]) * t / n
        if not free_k[int(round(y)), int(round(x))]:
            return False
    return True


def straighten(cells, free_k):
    """String-pull a cell path: keep the fewest points whose straight joins stay on usable cells."""
    out = [cells[0]]
    i = 0
    while i < len(cells) - 1:
        j = len(cells) - 1
        while j > i + 1 and not clear_line(cells[i], cells[j], free_k):
            j -= 1
        out.append(cells[j])
        i = j
    return out


tracks, vias, failed = [], [], []
order = [t for t in d["tasks"] if t["kind"] == "connect"] + [t for t in d["tasks"] if t["kind"] == "plane"]
for t in order:
    r = route(t)
    if r is None and t["kind"] == "connect":
        r = rip_and_route(t)
    if r is None:
        failed.append(t["net"] + ("" if t["kind"] == "connect" else f" (cluster {t['clusters'][0]})"))
        continue
    tracks += r[0]
    vias += r[1]
remove = [items[i]["uuid"] for i in sorted(ripped)]
json.dump({"tracks": tracks, "vias": vias, "failed": failed, "remove": remove}, open(sys.argv[2], "w"))
print(f"rest_route: {len(order)} tasks, {len(tracks)} tracks, {len(vias)} vias, {len(remove)} ripped; failed: {failed}")
