"""Write the KiCad project file (design rules and net classes) next to a rev B board, from rev A's as a template.
KiCad 10 keeps the rules in the .kicad_pro, not the .kicad_pcb, and pcbnew.SaveBoard writes its own copy, so call
this after saving. usage: python3 make_pro.py BOARD.kicad_pcb   (finish.py calls write())"""
import copy
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
TEMPLATE = os.path.join(HERE, "../../carrier-board-revA/kicad/spottisphone-carrier.kicad_pro")
RULES = {"min_clearance": 0.127, "min_track_width": 0.127, "min_copper_edge_clearance": 0.25,  # JLCPCB: 0.2 routed edge
         "min_hole_clearance": 0.2, "min_hole_to_hole": 0.25, "min_through_hole_diameter": 0.3, "min_via_diameter": 0.45,
         "min_via_annular_width": 0.1, "min_resolved_spokes": 1, "min_silk_clearance": 0.0, "min_text_height": 0.6}
# name: (track width, nets); clearance 0.127 and via 0.5/0.3 for all (matches build.py)
CLASSES = [("Default", 0.127, []), ("power", 0.4, ["V5_CORD", "VBELL", "BST_SW"]),
           ("mid", 0.25, ["V5", "VBUS", "BELL_A", "BELL_B", "V3V3"])]


def write(pcb):
    d = copy.deepcopy(json.load(open(TEMPLATE)))
    d["board"]["design_settings"]["rules"].update(RULES)
    base = d["net_settings"]["classes"][0]
    classes = []
    for name, width, _ in CLASSES:
        c = copy.deepcopy(base)
        c.update({"name": name, "clearance": 0.127, "track_width": width, "via_diameter": 0.5, "via_drill": 0.3})
        classes.append(c)
    d["net_settings"]["classes"] = classes
    d["net_settings"]["netclass_patterns"] = [{"netclass": n, "pattern": net} for n, _, nets in CLASSES for net in nets]
    out = pcb.replace(".kicad_pcb", ".kicad_pro")
    d["meta"]["filename"] = os.path.basename(out)
    json.dump(d, open(out, "w"), indent=2)
    return out


if __name__ == "__main__":
    print("wrote", write(sys.argv[1]))
