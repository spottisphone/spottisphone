"""Draw the card fit-check sheet from fit_dump.py's JSON: the outline, holes and connector/tall-part bodies with every
position dimensioned in mm, for marking out on card with a ruler (no printer needed).
usage: python3 fit_draw.py FIT.json OUT.png"""
import json
import sys

from PIL import Image, ImageDraw, ImageFont

d = json.load(open(sys.argv[1]))
W, H = d["W"], d["H"]
S = 16          # px per mm
M = 150         # margin px
img = Image.new("RGB", (int(W * S + 2 * M + 420), int(H * S + 2 * M)), "white")
dr = ImageDraw.Draw(img)


def font(sz):
    try:
        return ImageFont.truetype("/System/Library/Fonts/Supplemental/Arial.ttf", sz)
    except OSError:
        return ImageFont.load_default()


F, FS, FB = font(17), font(14), font(22)


def P(x, y):
    return (M + x * S, M + y * S)


def dim_h(x0, x1, y, label, off):
    a, b = P(x0, y), P(x1, y)
    yy = a[1] + off
    dr.line([a[0], a[1], a[0], yy], fill="grey")
    dr.line([b[0], b[1], b[0], yy], fill="grey")
    dr.line([a[0], yy, b[0], yy], fill="black", width=2)
    for x, s in ((a[0], 1), (b[0], -1)):
        dr.polygon([(x, yy), (x + 9 * s, yy - 5), (x + 9 * s, yy + 5)], fill="black")
    dr.text(((a[0] + b[0]) / 2, yy - 4), label, fill="black", font=F, anchor="mb")


def dim_v(y0, y1, x, label, off):
    a, b = P(x, y0), P(x, y1)
    xx = a[0] + off
    dr.line([a[0], a[1], xx, a[1]], fill="grey")
    dr.line([b[0], b[1], xx, b[1]], fill="grey")
    dr.line([xx, a[1], xx, b[1]], fill="black", width=2)
    for y, s in ((a[1], 1), (b[1], -1)):
        dr.polygon([(xx, y), (xx - 5, y + 9 * s), (xx + 5, y + 9 * s)], fill="black")
    dr.text((xx + (6 if off > 0 else -6), (a[1] + b[1]) / 2), label, fill="black", font=F,
            anchor="lm" if off > 0 else "rm")


# outline
r = 1.5
dr.rounded_rectangle([P(0, 0), P(W, H)], radius=r * S, outline="black", width=3, fill=(236, 246, 236))
dim_h(0, W, 0, f"{W:.1f} mm", -70)
dim_v(0, H, W, f"{H:.1f} mm", 110)
# holes
for k, (x, y, dia) in enumerate(sorted(d["holes"])):
    rr = dia / 2
    dr.ellipse([P(x - rr, y - rr), P(x + rr, y + rr)], outline="black", width=2, fill="white")
    dr.text(P(x, y + rr + 0.4), f"hole {dia:.1f}", fill="black", font=FS, anchor="mt")
    if k == 0:
        dim_h(0, x, y, f"{x:.1f}", -int((y + 1) * S) - 20)
        dim_v(0, y, 0, f"{y:.1f}", -40)
# parts
edge_rows = []
for p in d["parts"]:
    x0, y0, x1, y1 = p["box"]
    is_conn = p["ref"].startswith("J")
    col = (60, 110, 200) if is_conn else (150, 150, 150)
    dr.rectangle([P(x0, y0), P(x1, y1)], outline=col, width=3 if is_conn else 2,
                 fill=(215, 228, 250) if is_conn else (238, 238, 238))
    label = p["name"] + (f"\n{p['h']} mm tall" if p.get("h") else "")
    dr.multiline_text(P((x0 + x1) / 2, (y0 + y1) / 2), label, fill="black", font=FS, anchor="mm", align="center")
    if is_conn:
        # the edge it opens on: whichever its body is nearest
        dist = {"left": x0, "right": W - x1, "top": y0, "bottom": H - y1}
        side = min(dist, key=dist.get)
        if side in ("left", "right"):
            edge_rows.append((p["name"], side, f"{y0:.1f} to {y1:.1f} mm down from the top edge",
                              f"body {x1 - x0:.1f} mm in from the edge"))
        else:
            edge_rows.append((p["name"], side, f"{x0:.1f} to {x1:.1f} mm from the left edge",
                              f"body {y1 - y0:.1f} mm in from the edge"))
# notes
tx = M + W * S + 190
lines = ["Spottisphone rev B: card fit check", "",
         f"1. Cut card {W:.0f} x {H:.0f} mm; round the", "    corners a little (1.5 mm radius).",
         "2. Punch the two holes (2.2 mm, for M2)", "    3.2 mm in from the top and the side.",
         "3. Mark each connector from the table;", "    the plugs go in from the board edge.",
         "4. Try it in each phone: leave ~10 mm", "    beyond each connector edge for the", "    plug and the cable's bend.",
         "", "Heights above the board:", "  connectors 4.25 mm (tallest)", "  ESP32 module 3.3 mm, 470uF 3.1 mm,",
         "  USB-C 3.2 mm; board 1.6 mm thick.", "  Antenna cable (u.FL) at the top edge.", "", "Connector positions:"]
y = M
for ln in lines:
    dr.text((tx, y), ln, fill="black", font=FB if y == M else F)
    y += 26
for name, side, span, depth in edge_rows:
    dr.text((tx, y), f"{name}: {side} edge", fill="black", font=F)
    dr.text((tx + 16, y + 22), span, fill="black", font=FS)
    dr.text((tx + 16, y + 40), depth, fill="black", font=FS)
    y += 66
dr.text((M, M + H * S + 30), "Drawn to 16 px per mm; measure with the numbers, not the picture.", fill="grey", font=FS)
img.save(sys.argv[2])
print("fit sheet", sys.argv[2])
