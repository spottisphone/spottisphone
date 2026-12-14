"""Import a Freerouting SES into a placed board, pour GND on F/B and V3V3 on In2, stitch unconnected GND pads to
the In1 plane with vias, fill, and save RUNDIR/routed.kicad_pcb with its .kicad_pro (design rules).
usage: finish.py RUNDIR   (build.py calls it after routing)"""
import os
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pcbnew  # noqa: E402

import build  # noqa: E402
import make_pro  # noqa: E402
import rest  # noqa: E402
import silk  # noqa: E402
import stitch  # noqa: E402

HERE = os.path.dirname(os.path.abspath(__file__))
SYS_PY = os.environ.get("SYS_PY", "/opt/homebrew/bin/python3")   # has numpy and scipy, for rest_route.py


def finish(run, ses="revB.ses"):
    b = pcbnew.LoadBoard(os.path.join(run, "spottisphone-carrier-revB.kicad_pcb"))
    build.refresh_footprints(b)
    build.widen_small_holes(b)
    print("ses import (tracks, vias):", build.import_ses(b, os.path.join(run, ses)))
    for layer in (pcbnew.F_Cu, pcbnew.B_Cu):
        build.plane(b, layer, "GND", inset=0.5)
    build.plane(b, pcbnew.In2_Cu, "V3V3", inset=0.5)
    stitch.stitch(b, build.fill)
    stitch.stitch_islands(b, build.fill)
    stitch.stitch(b, build.fill)
    # whatever is still unconnected goes to the grid router
    widths = {n: w for _, (w, ns) in build.NET_CLASSES.items() for n in ns}
    dump, res = os.path.join(run, "rest_dump.json"), os.path.join(run, "rest_out.json")
    tasks = rest.dump(b, dump, widths=widths)
    if tasks:
        subprocess.run([SYS_PY, "-I", os.path.join(HERE, "rest_route.py"), dump, res], check=True)
        print("rest applied (tracks, vias, failed):", rest.apply(b, res))
    silk.add(b)
    # drill/place origin at the bottom-left corner: Gerbers, drill and CPL all in positive mm from there (fab.py)
    b.GetDesignSettings().SetAuxOrigin(pcbnew.VECTOR2I(pcbnew.FromMM(build.OX), pcbnew.FromMM(build.OY + build.H)))
    build.fill(b)
    out = os.path.join(run, "routed.kicad_pcb")
    pcbnew.SaveBoard(out, b)
    make_pro.write(out)   # after SaveBoard, which writes a project file of its own
    print("saved", out)


if __name__ == "__main__":
    finish(sys.argv[1], *(sys.argv[2:3]))
