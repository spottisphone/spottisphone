"""Draw copper_dump.py's JSON as PNGs: one per copper layer, plus a combined front view with labels.
usage: python3 copper_draw.py DUMP.json OUTPREFIX [px_per_mm] [x0 y0 x1 y1 crop in mm]"""
import json
import sys

from PIL import Image, ImageDraw, ImageFont

d = json.load(open(sys.argv[1]))
pre = sys.argv[2]
S = float(sys.argv[3]) if len(sys.argv) > 3 else 30.0
crop = [float(v) for v in sys.argv[4:8]] if len(sys.argv) > 7 else [-1, -1, 35, 57]
X0, Y0, X1, Y1 = crop
BG = (24, 28, 34)
COL = {"F.Cu": (200, 60, 50), "In1.Cu": (200, 160, 40), "In2.Cu": (60, 170, 90), "B.Cu": (60, 110, 220)}
try:
    FONT = ImageFont.truetype("/System/Library/Fonts/Supplemental/Arial.ttf", max(10, int(S * 0.55)))
except OSError:
    FONT = ImageFont.load_default()


def tx(p):
    return ((p[0] - X0) * S, (p[1] - Y0) * S)


def fill_poly(dr, poly, col):
    if len(poly["o"]) > 2:
        dr.polygon([tx(p) for p in poly["o"]], fill=col)
    for h in poly["h"]:
        if len(h) > 2:
            dr.polygon([tx(p) for p in h], fill=BG)


def shade(c, k):
    return tuple(int(v * k) for v in c)


def layer_image(name, labels=False):
    im = Image.new("RGB", (int((X1 - X0) * S), int((Y1 - Y0) * S)), BG)
    dr = ImageDraw.Draw(im)
    col = COL[name]
    for e in d["edge"]:
        fill_poly(dr, e, (230, 230, 230))
    for it in d["layers"][name]:
        if it["k"] == "zone":
            for p in it["p"]:
                fill_poly(dr, p, shade(col, 0.45))
    for kind in ("track", "pad", "via"):
        for it in d["layers"][name]:
            if it["k"] == kind:
                c = col if kind != "pad" else tuple(min(255, int(v * 1.25) + 20) for v in col)
                for p in it["p"]:
                    fill_poly(dr, p, c)
    for x, y, r in d["holes"]:
        dr.ellipse([tx((x - r, y - r)), tx((x + r, y + r))], fill=(10, 10, 10))
    if labels:
        for ref, x, y, back in d["labels"]:
            if not back:
                dr.text(tx((x, y)), ref, fill=(255, 255, 255), font=FONT, anchor="mm", stroke_width=2, stroke_fill=(0, 0, 0))
    return im


for name in COL:
    layer_image(name, labels=(name == "F.Cu")).save(f"{pre}-{name.replace('.', '')}.png")
print("drew", pre)
