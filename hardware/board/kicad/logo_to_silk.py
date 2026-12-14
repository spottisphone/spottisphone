"""Turn the Spottisphone logo (media/2026-11-06-logo/spottisphone-logo-black.svg: one filled path, even-odd) into
silkscreen polygons for the board: flatten the Béziers, apply the even-odd fill, scale to WIDTH mm, centre on (0, 0),
and write logo_silk.json (outlines with holes) for silk.py. Also checks the thinnest strokes against JLCPCB's 0.15 mm
minimum legend line. Runs in the system Python (numpy, PIL, scipy, contourpy). The even-odd fill is done by XOR-ing
each outline's bitmap at 10 um, then traced back to outlines with contourpy (no shapely needed).
usage: python3 logo_to_silk.py [WIDTH_MM]"""
import json
import os
import re
import sys

import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage
import contourpy

HERE = os.path.dirname(os.path.abspath(__file__))
SVG = os.path.join(HERE, "../../../media/2026-11-06-logo/spottisphone-logo-black.svg")
WIDTH = float(sys.argv[1]) if len(sys.argv) > 1 else 22.0
MIN_LINE = 0.15


def rings(d):
    tok = re.findall(r"[MCLZ]|-?\d*\.?\d+(?:e-?\d+)?", d)
    out, cur, i, pos = [], [], 0, None
    while i < len(tok):
        t = tok[i]
        if t == "M":
            if cur:
                out.append(cur)
            pos = (float(tok[i + 1]), float(tok[i + 2]))
            cur, i = [pos], i + 3
        elif t == "L":
            pos = (float(tok[i + 1]), float(tok[i + 2]))
            cur.append(pos)
            i += 3
        elif t == "C":
            p1, p2, p3 = [(float(tok[i + k]), float(tok[i + k + 1])) for k in (1, 3, 5)]
            for s in np.linspace(0, 1, 13)[1:]:
                u = 1 - s
                cur.append((u ** 3 * pos[0] + 3 * u * u * s * p1[0] + 3 * u * s * s * p2[0] + s ** 3 * p3[0],
                            u ** 3 * pos[1] + 3 * u * u * s * p1[1] + 3 * u * s * s * p2[1] + s ** 3 * p3[1]))
            pos = p3
            i += 7
        elif t == "Z":
            if cur:
                out.append(cur)
            cur, i = [], i + 1
        else:
            i += 1   # implicit repeat isn't used in this file
    if cur:
        out.append(cur)
    return out


svg = open(SVG).read()
d = re.search(r'<path[^>]*\sd="([^"]+)"', svg).group(1)
assert not re.search(r"[mclhvsqtaHVSQTA]", d), "only absolute M/C/L/Z handled"
rs = [r for r in rings(d) if len(r) >= 3]
xs = [x for r in rs for x, _ in r]
ys = [y for r in rs for _, y in r]
x0, y0, x1, y1 = min(xs), min(ys), max(xs), max(ys)
s = WIDTH / (x1 - x0)
H = (y1 - y0) * s
res = 0.01                                   # mm per pixel
pad = 20
nx, ny = int(WIDTH / res) + 2 * pad, int(H / res) + 2 * pad
P = lambda r: [((x - x0) * s / res + pad, (y - y0) * s / res + pad) for x, y in r]
acc = np.zeros((ny, nx), bool)
for r in rs:                                 # even-odd: XOR every ring
    im = Image.new("1", (nx, ny), 0)
    ImageDraw.Draw(im).polygon(P(r), fill=1)
    acc ^= np.array(im, bool)
smooth = ndimage.gaussian_filter(acc.astype(float), 1.2)
gen = contourpy.contour_generator(z=smooth, fill_type=contourpy.FillType.OuterOffset)
pts, offs = gen.filled(0.5, 2.0)
polys = []
for p, o in zip(pts, offs):
    ringsxy = [p[o[k]:o[k + 1]] for k in range(len(o) - 1)]
    mm = lambda c: [(round((x - pad) * res - WIDTH / 2, 4), round((y - pad) * res - H / 2, 4)) for x, y in c[::2]]
    outer = mm(ringsxy[0])
    if len(outer) < 3:
        continue
    area = 0.5 * abs(sum(a[0] * b[1] - b[0] * a[1] for a, b in zip(outer, outer[1:] + outer[:1])))
    if area < 0.002:                         # specks
        continue
    polys.append({"o": outer, "h": [mm(h) for h in ringsxy[1:] if len(h) >= 6]})
json.dump({"width": WIDTH, "height": round(H, 3), "polys": polys}, open(os.path.join(HERE, "logo_silk.json"), "w"))

# thinnest strokes: rasterise at 10 um, find what an opening with a 0.15 mm-wide line would lose
a = smooth > 0.5
dist = ndimage.distance_transform_edt(a) * res * 2          # local stroke width at each pixel (2 x distance to edge)
ridge = a & (ndimage.maximum_filter(dist, size=3) <= dist + 1e-9)
w = dist[ridge]
print(f"logo {WIDTH:.1f} x {H:.2f} mm, {len(polys)} shapes; stroke widths: min {w.min():.3f}, 5th pct {np.percentile(w, 5):.3f}, "
      f"median {np.median(w):.3f} mm; ridge below {MIN_LINE} mm: {100 * (w < MIN_LINE).mean():.1f}%")
Image.fromarray((~a * 255).astype(np.uint8)).save(os.path.join(HERE, "out", "logo-silk-check.png"))
