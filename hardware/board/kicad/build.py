"""Build the rev B board from ../netlist.py (circuit) and placement.py with KiCad's Python API, then optionally
autoroute with Freerouting, import the routes, pour ground, and save.

Run with KiCad's bundled Python (pcbnew), e.g.
  PY=~/Applications/KiCad/KiCad.app/Contents/Frameworks/Python.framework/Versions/3.9/bin/python3
  STAGE=place $PY build.py runN        # place only, for checking
  STAGE=dsn $PY build.py runN          # place + export the Specctra file, stop
  $PY build.py runN                    # place + route (Freerouting 1.9.0, opens its window) + finish.py
Freerouting 2.x ignores the pass limit and never saves, so 1.9.0 is the default (FR_JAR to change it); it needs a
display, so it isn't run headless. finish.py then imports the routes, pours, stitches GND and writes the .kicad_pro.
Stack-up: 4 layers. F.Cu parts and tracks; In1.Cu solid GND plane; In2.Cu tracks, with V3V3 poured in the rest;
B.Cu tracks (no parts), with GND poured in the rest.
"""
import math
import os
import re
import subprocess
import sys

import pcbnew
from pcbnew import VECTOR2I, FromMM

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
sys.path.insert(0, HERE)
import netlist as N  # noqa: E402
import placement as PL  # noqa: E402

OUT = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "out"))
os.makedirs(OUT, exist_ok=True)
PCB = os.path.join(OUT, "spottisphone-carrier-revB.kicad_pcb")
STAGE = os.environ.get("STAGE", "all")
FPLIB = os.path.expanduser(os.environ.get("KICAD_FP", "~/Applications/KiCad/KiCad.app/Contents/SharedSupport/footprints"))
OX, OY = 100.0, 100.0
W, H = PL.W, PL.H
# JLCPCB standard 4-layer: 0.09/0.09 mm tracks/gaps, vias from 0.3 mm hole / 0.45 mm pad at no extra cost (15 Nov 2026).
# 5 mil (0.127 mm) leaves a margin and lets the router finish the audio corner; vias 0.5/0.3.
CLEARANCE, DEFAULT_W = 0.127, 0.127
VIA_D, VIA_DRILL = 0.5, 0.3
# Track widths by net class. Nets that end on the 0.4-0.5 mm-pitch audio chips stay at the default.
NET_CLASSES = {"power": (0.4, ["V5_CORD", "VBELL", "BST_SW"]),
               "mid": (0.25, ["V5", "VBUS", "BELL_A", "BELL_B", "V3V3"])}
POWER_NETS = [n for _, (w, ns) in NET_CLASSES.items() for n in ns]
TOP_ONLY = ["MIC_OUT", "MIC_ADC"]   # routed on F.Cu only (the grid router may still use other layers as a last resort)


def P(x, y):
    return VECTOR2I(FromMM(OX + x), FromMM(OY + y))


def edge_outline(b, r=1.5):
    segs = [((r, 0), (W - r, 0)), ((W, r), (W, H - r)), ((W - r, H), (r, H)), ((0, H - r), (0, r))]
    for (x1, y1), (x2, y2) in segs:
        s = pcbnew.PCB_SHAPE(b)
        s.SetShape(pcbnew.SHAPE_T_SEGMENT)
        s.SetStart(P(x1, y1))
        s.SetEnd(P(x2, y2))
        s.SetLayer(pcbnew.Edge_Cuts)
        s.SetWidth(FromMM(0.1))
        b.Add(s)
    for cx, cy, a0 in [(r, r, 180), (W - r, r, 270), (W - r, H - r, 0), (r, H - r, 90)]:
        s = pcbnew.PCB_SHAPE(b)
        s.SetShape(pcbnew.SHAPE_T_ARC)
        pts = [(cx + r * math.cos(math.radians(a0 + d)), cy + r * math.sin(math.radians(a0 + d))) for d in (0, 45, 90)]
        s.SetArcGeometry(*[P(x, y) for x, y in pts])
        s.SetLayer(pcbnew.Edge_Cuts)
        s.SetWidth(FromMM(0.1))
        b.Add(s)


def plane(b, layer, netname, inset=0.5, name=None):
    z = pcbnew.ZONE(b)
    z.SetLayer(layer)
    z.SetNet(b.FindNet(netname))
    z.SetZoneName(name or f"{netname}_{b.GetLayerName(layer)}")
    z.SetLocalClearance(FromMM(0.2))
    z.SetMinThickness(FromMM(0.2))
    z.SetPadConnection(pcbnew.ZONE_CONNECTION_THERMAL)
    z.SetThermalReliefGap(FromMM(0.25))
    z.SetThermalReliefSpokeWidth(FromMM(0.3))
    z.SetIslandRemovalMode(pcbnew.ISLAND_REMOVAL_MODE_ALWAYS)
    ol = z.Outline()
    ol.NewOutline()
    k = 2.0  # chamfer so the plane stays inside the rounded corners
    for x, y in [(inset + k, inset), (W - inset - k, inset), (W - inset, inset + k), (W - inset, H - inset - k),
                 (W - inset - k, H - inset), (inset + k, H - inset), (inset, H - inset - k), (inset, inset + k)]:
        pt = P(x, y)
        ol.Append(pt.x, pt.y)
    b.Add(z)
    return z


def build_board():
    b = pcbnew.BOARD()
    b.SetCopperLayerCount(4)
    ds = b.GetDesignSettings()
    nc = ds.m_NetSettings.GetDefaultNetclass() if hasattr(ds.m_NetSettings, "GetDefaultNetclass") else ds.m_NetSettings.m_DefaultNetClass
    nc.SetClearance(FromMM(CLEARANCE))
    nc.SetTrackWidth(FromMM(DEFAULT_W))
    nc.SetViaDiameter(FromMM(VIA_D))
    nc.SetViaDrill(FromMM(VIA_DRILL))
    ds.m_TrackMinWidth = FromMM(0.127)
    ds.m_ViasMinSize = FromMM(0.45)
    ds.m_MinThroughDrill = FromMM(0.3)
    ds.m_CopperEdgeClearance = FromMM(0.25)  # JLCPCB minimum 0.2 mm (routed edge)
    ds.SetBoardThickness(FromMM(1.6))
    b.SetLayerType(pcbnew.In1_Cu, pcbnew.LT_POWER)
    b.SetLayerType(pcbnew.In2_Cu, pcbnew.LT_SIGNAL)

    nets = {}
    for n in sorted({n for c in N.C for n in c["pins"].values()}):
        ni = pcbnew.NETINFO_ITEM(b, n)
        b.Add(ni)
        nets[n] = ni

    missing = [c["ref"] for c in N.C if c["ref"] not in PL.P]
    if missing:
        raise SystemExit(f"no placement for {missing}")
    for c in N.C:
        lib, name = c["footprint"].split(":")
        fp = pcbnew.FootprintLoad(os.path.join(FPLIB, lib + ".pretty"), name)
        assert fp is not None, c["footprint"]
        fp.SetReference(c["ref"])
        fp.SetValue(c["value"])
        fp.SetFPID(pcbnew.LIB_ID(lib, name))
        b.Add(fp)
        x, y, rot = PL.P[c["ref"]]
        fp.SetPosition(P(x, y))
        fp.SetOrientationDegrees(rot)
        if c["ref"] in getattr(PL, "BACK", set()):
            fp.Flip(fp.GetPosition(), pcbnew.FLIP_DIRECTION_TOP_BOTTOM if hasattr(pcbnew, 'FLIP_DIRECTION_TOP_BOTTOM') else False)
        if fp.GetLocalClearance():  # the DRV8833 footprint sets its own 0.2 mm; the board rule applies
            fp.SetLocalClearance(None)
        if c["ref"] == "U1":  # drop the module footprint's 0.2 mm thermal vias (EPAD soldering is optional, datasheet 9)
            for pad in [p for p in fp.Pads() if p.GetAttribute() == pcbnew.PAD_ATTRIB_PTH]:
                fp.Remove(pad)
        for pad in fp.Pads():
            n = c["pins"].get(pad.GetNumber())
            if n:
                pad.SetNet(nets[n])
        fp.Reference().SetTextSize(VECTOR2I(FromMM(0.6), FromMM(0.6)))
        fp.Reference().SetTextThickness(FromMM(0.1))
        fp.Reference().SetVisible(False)
    widen_small_holes(b)
    edge_outline(b)
    from legalize import legalize
    legalize(b, PL.P, W, H, OX, OY)
    return b


def inset_boundary(txt, d=0.15, r=1.5, seg=8):
    """Freerouting keeps only its track clearance (0.127) from the outline; shrink the outline it sees by d so tracks
    stay >= 0.25 mm from the real edge (KiCad's rule). No pad is within 0.55 mm of the edge."""
    x0, y0, x1, y1, rr = OX + d, OY + d, OX + W - d, OY + H - d, r - d
    pts = []
    for cx, cy, a0 in [(x1 - rr, y0 + rr, -90), (x1 - rr, y1 - rr, 0), (x0 + rr, y1 - rr, 90), (x0 + rr, y0 + rr, 180)]:
        for k in range(seg + 1):
            a = math.radians(a0 + 90 * k / seg)
            pts.append((cx + rr * math.cos(a), cy + rr * math.sin(a)))
    pts.append(pts[0])
    path = " ".join(f"{round(x * 1000)} {round(-y * 1000)}" for x, y in pts)
    return re.sub(r"\(boundary\s*\(path pcb 0[^)]*\)\s*\)", f"(boundary\n      (path pcb 0  {path})\n    )", txt, count=1)


def widen_small_holes(b, drill=0.3, log=print):
    """KiCad's thermal-via footprints use 0.2 mm holes. JLCPCB charges about $37 extra for holes under 0.3 mm (and
    adds high-Tg material and a 4-wire test), so open them to 0.3 mm on the same 0.5 mm pads (15 Nov, at ordering)."""
    n = 0
    for f in b.GetFootprints():
        for p in f.Pads():
            if p.GetAttribute() == pcbnew.PAD_ATTRIB_PTH and 0 < pcbnew.ToMM(p.GetDrillSize().x) < drill - 1e-6:
                p.SetDrillSize(VECTOR2I(FromMM(drill), FromMM(drill)))
                n += 1
    log(f"widened {n} holes to {drill} mm")
    return n


def refresh_footprints(b, log=print):
    """Swap in a footprint the netlist has changed since placement, if its pads are identical (same numbers, places
    and sizes), so the routing stays valid: e.g. C1 V-case -> D-case tantalum (same 7343 land pattern)."""
    want = {c["ref"]: c for c in N.C}

    def sig(f):
        return sorted((p.GetNumber(), round(pcbnew.ToMM(p.GetFPRelativePosition().x), 3),
                       round(pcbnew.ToMM(p.GetFPRelativePosition().y), 3), round(pcbnew.ToMM(p.GetSize().x), 3),
                       round(pcbnew.ToMM(p.GetSize().y), 3)) for p in f.Pads())
    for fp in list(b.GetFootprints()):
        c = want.get(fp.GetReference())
        if not c:
            continue
        lib, name = c["footprint"].split(":")
        if fp.GetFPID().GetLibItemName() == name:
            continue
        new = pcbnew.FootprintLoad(os.path.join(FPLIB, lib + ".pretty"), name)
        if sig(new) != sig(pcbnew.FootprintLoad(os.path.join(FPLIB, str(fp.GetFPID().GetLibNickname()) + ".pretty"),
                                                 str(fp.GetFPID().GetLibItemName()))):
            log(f"refresh: {fp.GetReference()} -> {name}: pads differ, needs a new placement and route")
            continue
        # Same pads: rename in place and take the new 3D model (removing and re-adding a footprint confuses KiCad's
        # Python bindings for the rest of the run).
        fp.SetFPID(pcbnew.LIB_ID(lib, name))
        fp.SetValue(c["value"])
        models = [m.m_Filename for m in new.Models()]
        for k, m in enumerate(fp.Models()):
            if k < len(models):
                m.m_Filename = models[k]
        log(f"refresh: {fp.GetReference()} -> {name}")


def patch_dsn(path):
    """Give power nets wider tracks in the Specctra file Freerouting reads, and pull its outline in from the edge."""
    txt = inset_boundary(open(path).read())
    m = re.search(r"\(class kicad_default(.*?)\(circuit", txt, re.S)
    if not m:
        return
    start, depth, i = m.start(), 0, m.start()
    while True:
        ch = txt[i]
        depth += ch == "("
        depth -= ch == ")"
        if ch == ")" and depth == 0:
            end = i + 1
            break
        i += 1
    block = txt[start:end]
    names = re.findall(r'"([^"]+)"|\b([A-Za-z_0-9\-\+/]+)\b', block[len("(class kicad_default"):block.find("(circuit")])
    allnets = [a or c for a, c in names if (a or c)]
    via = re.search(r"\(use_via ([^\)]+)\)", block).group(1)
    um = lambda mm: int(round(mm * 1000))

    def cls(name, members, wmm, layers=None):
        use = f"\n        (use_layer {' '.join(layers)})" if layers else ""
        return (f"(class {name} {' '.join(members)}\n      (circuit\n        (use_via {via}){use}\n      )\n"
                f"      (rule\n        (width {um(wmm)})\n        (clearance {um(CLEARANCE)})\n      )\n    )")
    rest = [n for n in allnets if n not in POWER_NETS and n not in TOP_ONLY]
    blocks = [cls("kicad_default", rest, DEFAULT_W)]
    mic = [n for n in allnets if n in TOP_ONLY]
    if mic:   # the mic amp's output and the ADC node stay on top, over the ground plane, away from I2S (review 15 Nov)
        blocks.append(cls("top_only", mic, DEFAULT_W, ["F.Cu"]))
    for cname, (wmm, members) in NET_CLASSES.items():
        mem = [n for n in allnets if n in members]
        if mem:
            blocks.append(cls(cname, mem, wmm))
    open(path, "w").write(txt[:start] + "\n    ".join(blocks) + txt[end:])


def import_ses(board, path):
    tok = re.findall(r'\(|\)|"[^"]*"|[^\s()]+', open(path).read())
    stack = [[]]
    for t in tok:
        if t == "(":
            stack.append([])
        elif t == ")":
            x = stack.pop()
            stack[-1].append(x)
        else:
            stack[-1].append(t.strip('"'))
    tree = stack[0][0]
    find = lambda node, key: (c for c in node if isinstance(c, list) and c and c[0] == key)
    routes = next(find(tree, "routes"))
    res = next(find(routes, "resolution"))
    per_mm = 1000 * float(res[2]) if res[1] == "um" else float(res[2]) / 25.4 * 1000
    to_iu = lambda v: pcbnew.FromMM(float(v) / per_mm)
    layers = {"F.Cu": pcbnew.F_Cu, "B.Cu": pcbnew.B_Cu, "In1.Cu": pcbnew.In1_Cu, "In2.Cu": pcbnew.In2_Cu}
    pads = {}
    lib = next(find(routes, "library_out"), None)
    if lib:
        for ps in find(lib, "padstack"):
            m = re.search(r"_(\d+):(\d+)_um", ps[1])
            pads[ps[1]] = (int(m.group(1)), int(m.group(2))) if m else (600, 300)
    nt = nv = 0
    for net in find(next(find(routes, "network_out")), "net"):
        ni = board.FindNet(net[1])
        for w in find(net, "wire"):
            p = next(find(w, "path"))
            pts = p[3:]
            xy = [(to_iu(pts[i]), -to_iu(pts[i + 1])) for i in range(0, len(pts), 2)]
            for (x1, y1), (x2, y2) in zip(xy, xy[1:]):
                t = pcbnew.PCB_TRACK(board)
                t.SetStart(VECTOR2I(x1, y1))
                t.SetEnd(VECTOR2I(x2, y2))
                t.SetWidth(to_iu(p[2]))
                t.SetLayer(layers[p[1]])
                t.SetNet(ni)
                board.Add(t)
                nt += 1
        for v in find(net, "via"):
            dia, drill = pads.get(v[1], (600, 300))
            via = pcbnew.PCB_VIA(board)
            via.SetPosition(VECTOR2I(to_iu(v[2]), -to_iu(v[3])))
            via.SetWidth(pcbnew.FromMM(dia / 1000))
            via.SetDrill(pcbnew.FromMM(drill / 1000))
            via.SetLayerPair(pcbnew.F_Cu, pcbnew.B_Cu)
            via.SetNet(ni)
            board.Add(via)
            nv += 1
    return nt, nv


def fill(b):
    b.BuildConnectivity()
    pcbnew.ZONE_FILLER(b).Fill(b.Zones())


def main():
    b = build_board()
    plane(b, pcbnew.In1_Cu, "GND")
    fill(b)
    if os.environ.get("FANOUT", "1") == "1":
        # Fan every ground pad out to the plane first, on the empty board, and lock it; otherwise the router walls
        # some ground pads in with signal tracks and they can't reach the plane (runs 4-7).
        import stitch
        stitch.stitch(b, fill, rounds=1, lock=True)
    pcbnew.SaveBoard(PCB, b)
    if STAGE == "place":
        print("saved", PCB)
        return
    dsn, ses = os.path.join(OUT, "revB.dsn"), os.path.join(OUT, "revB.ses")
    print("dsn export", pcbnew.ExportSpecctraDSN(b, dsn))
    patch_dsn(dsn)
    if os.path.exists(ses):
        os.remove(ses)
    jar = os.path.expanduser(os.environ.get("FR_JAR", "~/tools/fr-1.9.0.jar"))
    cmd = ["java", "-jar", jar, "-de", dsn, "-do", ses, "-mp", os.environ.get("FR_PASSES", "100")] + \
        os.environ.get("FR_ARGS", "").split()
    print(" ".join(cmd))
    if STAGE == "dsn":
        return
    r = subprocess.run(cmd, capture_output=True, text=True, timeout=3600, cwd=OUT)
    open(os.path.join(OUT, "freerouting.log"), "w").write(r.stdout + "\n" + r.stderr)
    if not os.path.exists(ses):
        print(r.stdout[-2000:], r.stderr[-2000:])
        raise SystemExit("freerouting produced no SES")
    import finish
    finish.finish(OUT)

if __name__ == "__main__":
    main()
