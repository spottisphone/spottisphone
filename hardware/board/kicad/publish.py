"""Publish a finished run: copy its board into kicad/board/ (with its design rules), check it, and make the order
files (../order/) and the review pictures (../renders/). Runs in the system Python.
usage: python3 publish.py RUNDIR"""
import json
import os
import shutil
import subprocess
import sys
from collections import Counter

HERE = os.path.dirname(os.path.abspath(__file__))
REVB = os.path.dirname(HERE)
KC = os.path.expanduser("~/Applications/KiCad/KiCad.app/Contents/MacOS/kicad-cli")
KPY = os.path.expanduser("~/Applications/KiCad/KiCad.app/Contents/Frameworks/Python.framework/Versions/3.9/bin/python3")
NAME = "spottisphone-carrier-revB"


def sh(*cmd):
    r = subprocess.run(cmd, capture_output=True, text=True, cwd=HERE)
    if r.returncode:
        raise SystemExit(f"{cmd[0]} failed:\n{r.stdout[-1500:]}\n{r.stderr[-1500:]}")
    return r.stdout


def main(run):
    board_dir, order, renders = os.path.join(HERE, "board"), os.path.join(REVB, "order"), os.path.join(REVB, "renders")
    for d in (board_dir, order, renders):
        os.makedirs(d, exist_ok=True)
    pcb = os.path.join(board_dir, NAME + ".kicad_pcb")
    shutil.copyfile(os.path.join(run, "routed.kicad_pcb"), pcb)
    sh(KPY, "make_pro.py", pcb)
    # design-rule check: must be clean
    rep = os.path.join(board_dir, "drc.json")
    sh(KC, "pcb", "drc", "--format", "json", "-o", rep, pcb)
    d = json.load(open(rep))
    errors = [v for v in d["violations"] if v["severity"] == "error"]
    warn = Counter(v["type"] for v in d["violations"] if v["severity"] != "error")
    print(f"DRC: {len(errors)} errors, {len(d['unconnected_items'])} unconnected; warnings {dict(warn)}")
    if errors or d["unconnected_items"]:
        raise SystemExit("not clean: not publishing the order files")
    print(sh(sys.executable, "fab.py", pcb, order).strip())
    shutil.rmtree(os.path.join(order, "gerbers"), ignore_errors=True)   # the zip holds them
    # pictures
    for side in ("top", "bottom"):
        sh(KC, "pcb", "render", "--side", side, "--width", "1000", "--height", "1500", "--quality", "high",
           "--background", "opaque", "-o", os.path.join(renders, f"revB-3d-{side}.png"), pcb)
    tmp = os.path.join(HERE, "out")
    os.makedirs(tmp, exist_ok=True)
    sh(KPY, "copper_dump.py", pcb, os.path.join(tmp, "final.json"))
    sh(sys.executable, "copper_draw.py", os.path.join(tmp, "final.json"), os.path.join(renders, "revB-copper"), "30")
    sh(KPY, "fit_dump.py", pcb, os.path.join(tmp, "fit.json"))
    sh(sys.executable, "fit_draw.py", os.path.join(tmp, "fit.json"), os.path.join(renders, "revB-card-fit-sheet.png"))
    print("published:", os.path.relpath(pcb, REVB), "order/", "renders/")


if __name__ == "__main__":
    main(os.path.abspath(sys.argv[1]))
