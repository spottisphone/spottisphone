import json, sys
from PIL import Image, ImageDraw, ImageFont
fps = json.load(open(sys.argv[1])); S = 24; W, H = 34, 56; M = 40
img = Image.new("RGB", (int(W * S) + 2 * M, int(H * S) + 2 * M), "white"); d = ImageDraw.Draw(img)
F = ImageFont.truetype("/System/Library/Fonts/Supplemental/Arial Bold.ttf", 15)
def X(x): return M + x * S
def Y(y): return M + y * S
d.rounded_rectangle((X(0), Y(0), X(W), Y(H)), radius=int(1.5 * S), outline=(0, 0, 0), width=3)
grp = {"U1": (180, 200, 255), "U5": (140, 230, 140), "U4": (255, 200, 120), "U7": (255, 150, 150), "U6": (255, 150, 150),
       "L1": (255, 150, 150)}
def colour(ref):
    if ref in grp: return grp[ref]
    if ref.startswith("J"): return (210, 210, 210)
    return (245, 245, 225)
mic = {"C12","C13","FB3","C14","C15","C16","R8","C17","R9","R10","JP2","JP3","FB4","C18","C19","R11","R12","C20","NT1"}
amp = {"C8","C9","R50","R51","R52","R7","JP1","FB1","FB2","C10","C11"}
bell = {"D3","C21","C22","R13","R14","R15","C23","C24","C25","R16","R17"}
for f in fps:
    c = colour(f["ref"])
    if f["ref"] in mic: c = (190, 240, 190)
    if f["ref"] in amp: c = (255, 225, 170)
    if f["ref"] in bell: c = (255, 200, 200)
    d.rectangle((X(f["x0"]), Y(f["y0"]), X(f["x1"]), Y(f["y1"])), fill=c, outline=(90, 90, 90))
for f in fps:
    for (px, py, sx, sy, rot) in f["pads"]:
        if int(rot) % 180 == 90: sx, sy = sy, sx
        d.rectangle((X(px - sx / 2), Y(py - sy / 2), X(px + sx / 2), Y(py + sy / 2)), fill=(200, 120, 60))
for f in fps:
    cx, cy = (f["x0"] + f["x1"]) / 2, (f["y0"] + f["y1"]) / 2
    t = f["ref"]; tw = d.textlength(t, font=F)
    d.text((X(cx) - tw / 2, Y(cy) - 9), t, font=F, fill=(0, 0, 0), stroke_width=2, stroke_fill=(255, 255, 255))
img.save(sys.argv[2]); print(sys.argv[2], img.size)
