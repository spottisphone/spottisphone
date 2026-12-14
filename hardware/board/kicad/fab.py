"""Make the JLCPCB order files from a finished rev B board: Gerbers + drill (zipped), the pick-and-place file (CPL)
and the BOM, both in JLCPCB's column format. The BOM comes from ../netlist.py (values and LCSC numbers).
Runs in the system Python (it calls kicad-cli). usage: python3 fab.py BOARD.kicad_pcb OUTDIR"""
import csv
import io
import contextlib
import os
import subprocess
import sys
import zipfile
from collections import OrderedDict

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
with contextlib.redirect_stdout(io.StringIO()):
    import netlist as N  # noqa: E402

KC = os.path.expanduser("~/Applications/KiCad/KiCad.app/Contents/MacOS/kicad-cli")
LAYERS = "F.Cu,In1.Cu,In2.Cu,B.Cu,F.Paste,B.Paste,F.Silkscreen,B.Silkscreen,F.Mask,B.Mask,Edge.Cuts"
NOT_ASSEMBLED = ("TP", "H", "JP")   # test pads, mounting holes, solder jumpers: bare copper, nothing to place
NAME = "spottisphone-revB"


def run(*args):
    r = subprocess.run([KC, *args], capture_output=True, text=True)
    if r.returncode:
        raise SystemExit(r.stdout + r.stderr)
    return r.stdout


def assembled(ref):
    return not any(ref.startswith(p) and ref[len(p):].isdigit() for p in NOT_ASSEMBLED)


def main(pcb, out):
    g = os.path.join(out, "gerbers")
    os.makedirs(g, exist_ok=True)
    for f in os.listdir(g):
        os.remove(os.path.join(g, f))
    run("pcb", "export", "gerbers", "--layers", LAYERS, "--subtract-soldermask", "--no-x2", "--no-netlist",
        "--check-zones", "--use-drill-file-origin", "-o", g + "/", pcb)
    run("pcb", "export", "drill", "--format", "excellon", "--excellon-units", "mm", "--excellon-zeros-format", "decimal",
        "--excellon-oval-format", "alternate", "--excellon-separate-th", "--generate-map", "--map-format", "gerberx2",
        "--drill-origin", "plot",
        "-o", g + "/", pcb)
    zpath = os.path.join(out, f"{NAME}-gerbers.zip")
    with zipfile.ZipFile(zpath, "w", zipfile.ZIP_DEFLATED) as z:
        for f in sorted(os.listdir(g)):
            z.write(os.path.join(g, f), f)
    # pick and place
    pos = os.path.join(out, "pos-raw.csv")
    run("pcb", "export", "pos", "--format", "csv", "--units", "mm", "--side", "both", "--use-drill-file-origin",
        "-o", pos, pcb)
    rows = list(csv.DictReader(open(pos)))
    cpl = os.path.join(out, f"{NAME}-cpl.csv")
    placed = set()
    with open(cpl, "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(["Designator", "Mid X", "Mid Y", "Layer", "Rotation"])
        for r in rows:
            if not assembled(r["Ref"]):
                continue
            placed.add(r["Ref"])
            w.writerow([r["Ref"], f'{float(r["PosX"]):.3f}mm', f'{float(r["PosY"]):.3f}mm',
                        "Top" if r["Side"] == "top" else "Bottom", f'{float(r["Rot"]) % 360:.1f}'])
    os.remove(pos)
    # BOM
    groups = OrderedDict()
    for c in N.C:
        if not assembled(c["ref"]):
            continue
        key = (c["value"], c["footprint"].split(":")[1], c.get("lcsc") or "")
        groups.setdefault(key, []).append(c["ref"])
    bom = os.path.join(out, f"{NAME}-bom.csv")
    missing = []
    with open(bom, "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(["Comment", "Designator", "Footprint", "LCSC Part #"])
        for (value, fp, lcsc), refs in groups.items():
            w.writerow([value, ",".join(refs), fp, lcsc])
            if not lcsc:
                missing.append(f"{value} {fp} ({','.join(refs)})")
    in_bom = {r for refs in groups.values() for r in refs}
    print(f"gerbers: {zpath} ({len(os.listdir(g))} files)")
    print(f"cpl: {cpl} ({len(placed)} parts)  bom: {bom} ({len(groups)} lines, {len(in_bom)} parts)")
    if in_bom != placed:
        print("  BOM/CPL mismatch:", sorted(in_bom ^ placed))
    if missing:
        print(f"  {len(missing)} BOM lines without an LCSC number:", "; ".join(missing))


if __name__ == "__main__":
    main(os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2]))
