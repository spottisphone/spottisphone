"""Second routing pass: export a finished board (routed.kicad_pcb) with all its tracks to Specctra, minus the poured
zones, so Freerouting can rip up and retry around whatever the first pass and the grid router left unconnected.
Then: java -jar fr-1.9.0.jar -de revB2.dsn -do revB2.ses -mp 50, and finish.py RUNDIR revB2.ses.
usage (KiCad Python): second_pass.py RUNDIR"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pcbnew  # noqa: E402

import build  # noqa: E402

run = sys.argv[1]
b = pcbnew.LoadBoard(os.path.join(run, "routed.kicad_pcb"))
for z in list(b.Zones()):
    if z.GetLayer() != pcbnew.In1_Cu:
        b.Remove(z)
# zero-length leftovers (from rip-ups) stop Freerouting normalising a net, and then it never starts routing
for t in [t for t in b.GetTracks() if t.Type() == pcbnew.PCB_TRACE_T and t.GetLength() < pcbnew.FromMM(0.01)]:
    b.Remove(t)
dsn = os.path.join(run, "revB2.dsn")
print("dsn export", pcbnew.ExportSpecctraDSN(b, dsn))
build.patch_dsn(dsn)
