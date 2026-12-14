#!/usr/bin/env python3
"""Draw the SVG diagrams for the phone-adaptation guide (../README.md).

Standard library only. Run it from anywhere:

    python3 make_diagrams.py

It rewrites every diagram in this folder, then checks that each file parses as XML.
Every drawing has a solid white background, so it reads in GitHub's dark mode too.
"""
import math
import os
import xml.dom.minidom
from xml.sax.saxutils import escape

HERE = os.path.dirname(os.path.abspath(__file__))
FONT = "Helvetica, Arial, sans-serif"

INK = "#222222"
GREY = "#666666"
PALE = "#f3f3f3"
BOARD_FILL = "#e8f0fb"
BOARD_LINE = "#1f5fa8"
PART_FILL = "#fdf3e3"
PART_LINE = "#a8650a"
RED = "#c62828"
BLUE = "#1565c0"
GREEN = "#2e7d32"
BLACK = "#222222"
FOAM = "#d9e7d3"
COPPER = "#b5651d"


class Svg:
    """A tiny SVG writer: shapes and text, plus arrowheads in any colour used."""

    def __init__(self, w, h, title):
        self.w, self.h, self.title = w, h, title
        self.items = []
        self.markers = set()

    def _style(self, stroke, sw, fill, dash):
        s = f'stroke="{stroke}" stroke-width="{sw}" fill="{fill}"'
        if dash:
            s += f' stroke-dasharray="{dash}"'
        return s

    def rect(self, x, y, w, h, fill="none", stroke=INK, sw=1.5, rx=0, dash=None):
        self.items.append(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="{rx}" '
                          f'{self._style(stroke, sw, fill, dash)}/>')

    def line(self, x1, y1, x2, y2, stroke=INK, sw=1.5, dash=None, arrow=False):
        m = ""
        if arrow:
            self.markers.add(stroke)
            m = f' marker-end="url(#arrow{stroke[1:]})"'
        self.items.append(f'<line x1="{x1}" y1="{y1}" x2="{x2}" y2="{y2}" '
                          f'{self._style(stroke, sw, "none", dash)} stroke-linecap="round"{m}/>')

    def poly(self, pts, stroke=INK, sw=1.5, fill="none", dash=None, arrow=False, closed=False):
        m = ""
        if arrow:
            self.markers.add(stroke)
            m = f' marker-end="url(#arrow{stroke[1:]})"'
        tag = "polygon" if closed else "polyline"
        p = " ".join(f"{x},{y}" for x, y in pts)
        self.items.append(f'<{tag} points="{p}" {self._style(stroke, sw, fill, dash)} '
                          f'stroke-linejoin="round"{m}/>')

    def path(self, d, stroke=INK, sw=1.5, fill="none", dash=None):
        self.items.append(f'<path d="{d}" {self._style(stroke, sw, fill, dash)} stroke-linejoin="round"/>')

    def circle(self, cx, cy, r, fill="none", stroke=INK, sw=1.5, dash=None):
        self.items.append(f'<circle cx="{cx}" cy="{cy}" r="{r}" {self._style(stroke, sw, fill, dash)}/>')

    def text(self, x, y, s, size=14, weight="normal", anchor="start", fill=INK, italic=False):
        st = ' font-style="italic"' if italic else ""
        self.items.append(f'<text x="{x}" y="{y}" font-size="{size}" font-weight="{weight}" '
                          f'text-anchor="{anchor}" fill="{fill}"{st}>{escape(s)}</text>')

    def lines(self, x, y, rows, size=13, lh=17, **kw):
        for i, r in enumerate(rows):
            self.text(x, y + i * lh, r, size, **kw)

    def render(self):
        defs = []
        for c in sorted(self.markers):
            defs.append(f'<marker id="arrow{c[1:]}" viewBox="0 0 10 10" refX="9" refY="5" '
                        f'markerWidth="7" markerHeight="7" orient="auto-start-reverse">'
                        f'<path d="M0,0 L10,5 L0,10 z" fill="{c}"/></marker>')
        out = ['<?xml version="1.0" encoding="UTF-8"?>',
               f'<svg xmlns="http://www.w3.org/2000/svg" width="{self.w}" height="{self.h}" '
               f'viewBox="0 0 {self.w} {self.h}" font-family="{FONT}">',
               f'<title>{escape(self.title)}</title>']
        if defs:
            out.append("<defs>" + "".join(defs) + "</defs>")
        out.append(f'<rect x="0" y="0" width="{self.w}" height="{self.h}" fill="#ffffff"/>')
        out.extend(self.items)
        out.append("</svg>")
        return "\n".join(out) + "\n"


def heading(s, title, sub=None):
    s.text(20, 34, title, 20, "bold")
    if sub:
        s.text(20, 56, sub, 13, fill=GREY)


def switch(s, x1, y, x2, closed, stroke=INK):
    """A contact between two terminals at (x1, y) and (x2, y)."""
    s.circle(x1, y, 4, fill="#ffffff", stroke=stroke)
    s.circle(x2, y, 4, fill="#ffffff", stroke=stroke)
    if closed:
        s.line(x1 + 4, y, x2 - 4, y, stroke=stroke, sw=2.5)
    else:
        s.line(x1 + 4, y, x2 - 6, y - 18, stroke=stroke, sw=2.5)


# ---------------------------------------------------------------------------------------------
def connection_map():
    s = Svg(990, 860, "Connection map: a telephone's parts to the board's connectors")
    heading(s, "Connection map: a telephone's parts to the board's connectors",
            "Phone parts on the left, the board (rev B) on the right. Dashed lines are optional.")

    bx0, bx1 = 570, 970
    s.rect(bx0, 70, bx1 - bx0, 705, fill=BOARD_FILL, stroke=BOARD_LINE, sw=2, rx=10)
    s.text(bx0 + 16, 93, "Board (rev B)", 15, "bold", fill=BOARD_LINE)

    connectors = [
        ("J1  Power", ["+5 V", "GND"], ["From the line cord's", "USB-C end"]),
        ("J6  Inputs", ["Hook", "Dial pulse", "Dial off-normal", "Spare button", "GND", "GND"],
         ["10 kΩ pull-ups:", "a closed contact", "reads as \"on\"", "", "Pins 5 and 6: the", "other side of", "each switch"]),
        ("J3  Bell", ["Bell A", "(empty)", "Bell B"], ["H-bridge, about", "8.8 V while ringing"]),
        ("J4  Handset", ["Mic +", "Mic − (ground)", "Earpiece +", "Earpiece −"],
         ["Earpiece is bridge-", "tied: neither of its", "wires goes to ground"]),
        ("J5  LED", ["+5 V (anode)", "Red", "Green", "Blue", "(empty)"], ["Common-anode", "RGB LED, about", "9 mA a colour"]),
    ]
    cx0, cw = 590, 210
    y = 110
    pins = {}
    for ci, (name, rows, notes) in enumerate(connectors):
        h = 24 + 20 * len(rows) + 6
        s.rect(cx0, y, cw, h, fill="#ffffff", stroke=BOARD_LINE, sw=1.5, rx=4)
        s.text(cx0 + 10, y + 17, name, 14, "bold", fill=BOARD_LINE)
        for i, r in enumerate(rows):
            py = y + 34 + 20 * i
            pins[(ci, i + 1)] = py
            s.text(cx0 + 12, py + 5, f"{i + 1}", 12, "bold", fill=GREY)
            s.text(cx0 + 30, py + 5, r, 13)
        s.lines(812, y + 17, notes, 12, 15, fill=GREY)
        y += h + 14
    s.rect(cx0, y, cw, 34, fill="#ffffff", stroke=BOARD_LINE, sw=1.5, rx=4)
    s.text(cx0 + 10, y + 22, "u.FL  antenna socket", 14, "bold", fill=BOARD_LINE)
    ufl_y = y + 17
    s.lines(812, y + 15, ["Top edge of", "the board"], 12, 15, fill=GREY)

    parts = [
        ("Line cord", "USB-C lead spliced on at the wall end", [(0, 1, RED, None), (0, 2, BLACK, None)]),
        ("Hook switch", "a pair closed when the handset is lifted", [(1, 1, INK, None)]),
        ("Dial: pulse contacts", "open once for each pulse", [(1, 2, INK, None)]),
        ("Dial: off-normal contacts", "change while the dial is off rest", [(1, 3, INK, "6,5")]),
        ("Spare button", "a recall or earth key, if fitted", [(1, 4, INK, "6,5")]),
        ("Bell coil(s)", "the bell's two outer wires", [(2, 1, INK, None), (2, 3, INK, None)]),
        ("Microphone (new electret)", "− is the pad joined to its metal case", [(3, 1, INK, None), (3, 2, INK, None)]),
        ("Earpiece", "its own pair in the handset cord", [(3, 3, INK, None), (3, 4, INK, None)]),
        ("RGB LED (common anode)", "the longest leg is the anode",
         [(4, 1, INK, None), (4, 2, RED, None), (4, 3, GREEN, None), (4, 4, BLUE, None)]),
        ("Wi-Fi antenna", "stick-on inside, or outside a metal case", [("ufl", 0, INK, None)]),
    ]
    top, step, bh = 132, 68, 56
    for i, (name, hint, links) in enumerate(parts):
        cy = top + i * step
        s.rect(20, cy - bh / 2, 320, bh, fill=PART_FILL, stroke=PART_LINE, sw=1.5, rx=6)
        s.text(34, cy - 4, name, 14, "bold")
        s.text(34, cy + 15, hint, 12, fill=GREY)
        n = len(links)
        for k, (ci, pin, col, dash) in enumerate(links):
            sy = cy + (k - (n - 1) / 2) * 10
            ty = ufl_y if ci == "ufl" else pins[(ci, pin)]
            s.line(340, sy, cx0, ty, stroke=col, sw=1.6, dash=dash)

    s.text(20, 800, "Each switch (hook, dial contacts, spare button) goes between its own J6 pin and GND (J6 pin 5 or 6). "
                    "Where two contacts share a wire, put that wire on GND.", 12, fill=GREY)
    s.text(20, 818, "Hook: the firmware reads a closed contact as \"handset lifted\". "
                    "The plugs are all different sizes, so none fits another's socket.", 12, fill=GREY)
    s.text(20, 836, "J2, the USB-C socket on the board itself, is for flashing and bench power. "
                    "In the finished phone, power comes in on J1.", 12, fill=GREY)
    return s


# ---------------------------------------------------------------------------------------------
def rotary_dial():
    s = Svg(940, 660, "Rotary dial: pulse and off-normal contacts, and their timing")
    heading(s, "Rotary dial: pulse and off-normal contacts",
            "What the two contacts do while you dial a 3, and how they connect to J6.")

    # the dial
    dx, dy = 120, 175
    s.circle(dx, dy, 82, fill=PALE, stroke=INK, sw=2)
    for i in range(10):
        a = math.radians(-60 - i * 27)
        s.circle(round(dx + 58 * math.cos(a), 1), round(dy + 58 * math.sin(a), 1), 10, fill="#ffffff", stroke=INK)
    s.circle(dx, dy, 26, fill="#ffffff", stroke=INK)
    s.text(dx, dy + 5, "dial", 13, anchor="middle")
    s.path(f"M{dx + 70},{dy + 50} q 12,10 22,4", stroke=INK, sw=3)
    s.text(dx, dy + 110, "finger stop at the bottom right", 11, anchor="middle", fill=GREY)
    s.line(210, 150, 300, 130, stroke=GREY, dash="4,4")
    s.line(210, 190, 300, 205, stroke=GREY, dash="4,4")
    s.text(206, 120, "cams in the dial", 11, fill=GREY)

    # contacts
    s.text(330, 98, "Pulse contacts: closed at rest, open once for each pulse", 13, "bold")
    switch(s, 340, 130, 420, True)
    s.line(424, 130, 640, 130)
    s.text(650, 135, "J6 pin 2 (dial pulse)", 13, "bold", fill=BOARD_LINE)
    s.text(330, 172, "Off-normal contacts: on most dials open at rest, closed while the dial is off rest", 13, "bold")
    switch(s, 340, 205, 420, False)
    s.line(424, 205, 640, 205)
    s.text(650, 210, "J6 pin 3 (off-normal)", 13, "bold", fill=BOARD_LINE)
    s.line(336, 130, 310, 130)
    s.line(310, 130, 310, 255)
    s.line(336, 205, 310, 205)
    s.line(310, 255, 640, 255)
    s.circle(310, 205, 3, fill=INK)
    s.text(650, 260, "J6 pin 5 or 6 (GND)", 13, "bold", fill=BOARD_LINE)
    s.lines(330, 278, ["Many dials share one wire between the two contacts: that shared wire goes to GND.",
                       "The board learns which way the pulse contact rests, so \"open at rest\" works too.",
                       "Off-normal is optional: the firmware only logs it, and digits decode from the pulses alone."],
            12, 16, fill=GREY)

    # timing
    t0x, k = 170, 0.62  # x = t0x + ms * k

    def X(ms):
        return round(t0x + ms * k, 1)

    s.rect(X(0), 340, X(420) - X(0), 26, fill=PALE, stroke="none")
    s.rect(X(420), 340, X(800) - X(420), 26, fill="#e3edf9", stroke="none")
    s.rect(X(800), 340, X(1100) - X(800), 26, fill=PALE, stroke="none")
    s.text(X(210), 358, "wind-up: finger pulls the dial round", 12, anchor="middle")
    s.text(X(610), 358, "released: the dial runs home", 12, anchor="middle")
    s.text(X(950), 358, "back at rest", 12, anchor="middle")

    def trace(yc, yo, segs, label, col):
        s.text(20, yc + 4, label[0], 13, "bold")
        s.text(20, yc + 20, label[1], 11, fill=GREY)
        s.text(t0x - 8, yc + 4, "closed", 11, anchor="end", fill=GREY)
        s.text(t0x - 8, yo + 4, "open", 11, anchor="end", fill=GREY)
        pts = []
        for a, b, closed in segs:
            yy = yc if closed else yo
            pts += [(X(a), yy), (X(b), yy)]
        s.poly(pts, stroke=col, sw=2.5)

    trace(400, 430, [(0, 40, False), (40, 790, True), (790, 1100, False)],
          ("Off-normal", "contact"), GREEN)
    trace(480, 510, [(0, 450, True), (450, 516, False), (516, 550, True), (550, 616, False),
                     (616, 650, True), (650, 716, False), (716, 1100, True)],
          ("Pulse", "contact"), BLUE)

    # dimensions
    s.text(X(483), 527, "break", 11, anchor="middle", fill=BLUE)
    s.text(X(533), 472, "make", 11, anchor="middle", fill=BLUE)
    s.line(X(450), 548, X(550), 548, stroke=INK, sw=1, arrow=True)
    s.line(X(550), 548, X(450), 548, stroke=INK, sw=1, arrow=True)
    s.text(X(440), 552, "one pulse = 100 ms at 10 pulses/s", 11, anchor="end")
    s.text(X(841), 540, "250 ms at rest ends the digit: 3 breaks = 3", 11, anchor="middle")
    s.line(X(716), 548, X(966), 548, stroke=INK, sw=1, arrow=True)
    s.line(X(966), 548, X(716), 548, stroke=INK, sw=1, arrow=True)

    # time axis
    s.line(X(0), 574, X(1100), 574, stroke=GREY, sw=1)
    for ms in range(0, 1101, 100):
        s.line(X(ms), 570, X(ms), 578, stroke=GREY, sw=1)
        if ms % 200 == 0:
            s.text(X(ms), 592, f"{ms} ms", 10, anchor="middle", fill=GREY)

    s.lines(20, 616, ["Standard dials break for about 60–67 % of each pulse. The built phones measured 7.3 to 9.9 pulses a second",
                      "and 57 to 74 % break. The decoder accepts breaks of 20 to 150 ms. Ten breaks = 0.",
                      "A contact held away from rest for more than 150 ms counts as held, not dialled."],
            12, 16, fill=GREY)
    return s


# ---------------------------------------------------------------------------------------------
def polarised_bell():
    s = Svg(960, 700, "A polarised bell driven by an H-bridge with alternating pulses")
    heading(s, "Ringing a polarised bell with an H-bridge",
            "The current's direction picks the gong. The board makes about 8.8 V for the bell, only while it rings.")

    # supply
    s.rect(30, 78, 140, 44, fill=PART_FILL, stroke=PART_LINE, rx=6)
    s.lines(42, 97, ["5 V from the", "line cord (J1)"], 12, 15)
    s.line(170, 100, 214, 100, arrow=True)
    s.rect(216, 72, 250, 56, fill=BOARD_FILL, stroke=BOARD_LINE, rx=6)
    s.lines(228, 92, ["Boost: 5 V → about 8.8 V", "on only while ringing", "(about 4.7 V when off)"], 12, 15)
    s.line(340, 128, 340, 160, stroke=INK)

    # H-bridge
    s.rect(60, 172, 400, 230, fill="none", stroke=BOARD_LINE, dash="6,5", rx=8)
    s.text(156, 190, "DRV8833 H-bridge (on the board)", 12, "bold", fill=BOARD_LINE)
    s.line(110, 160, 420, 160, sw=2)
    s.text(430, 165, "VBELL", 12, "bold")
    s.line(110, 420, 420, 420, sw=2)
    s.text(430, 425, "GND", 12, "bold")
    for x, hi, lo in ((140, "S1", "S2"), (380, "S3", "S4")):
        s.line(x, 160, x, 205)
        s.rect(x - 24, 205, 48, 40, fill="#ffffff", stroke=INK, rx=4)
        s.text(x, 230, hi, 13, "bold", anchor="middle")
        s.line(x, 245, x, 290)
        s.circle(x, 290, 3.5, fill=INK)
        s.line(x, 290, x, 320)
        s.rect(x - 24, 320, 48, 40, fill="#ffffff", stroke=INK, rx=4)
        s.text(x, 345, lo, 13, "bold", anchor="middle")
        s.line(x, 360, x, 420)
    # coil between the two midpoints
    s.line(140, 290, 190, 290)
    d = "M190,290 " + " ".join("a 12.5,12.5 0 0 1 25,0" for _ in range(6))
    s.path(d, stroke=COPPER, sw=2.5)
    s.line(340, 290, 380, 290)
    s.text(265, 262, "bell coil(s), about 1 kΩ", 12, anchor="middle")
    s.text(72, 284, "A", 13, "bold")
    s.text(72, 300, "J3-1", 11, fill=GREY)
    s.text(394, 284, "B", 13, "bold")
    s.text(394, 300, "J3-3", 11, fill=GREY)
    s.line(200, 312, 330, 312, stroke=RED, sw=2.5, arrow=True)
    s.line(330, 330, 200, 330, stroke=BLUE, sw=2.5, arrow=True)
    s.text(30, 450, "Pulse A", 12, "bold", fill=RED)
    s.text(86, 450, "S1 and S4 on, current A → B.", 12)
    s.text(30, 466, "Pulse B", 12, "bold", fill=BLUE)
    s.text(86, 466, "S3 and S2 on, current B → A.", 12)
    s.lines(30, 482, ["Every pulse ends with a 5 ms brake (S2 and",
                      "S4 on), so the coil's energy dies away."], 12, 16)

    # bell mechanism
    gx = 720
    s.rect(gx - 85, 78, 70, 64, fill="#f4e3d3", stroke=COPPER, rx=6)
    s.rect(gx + 15, 78, 70, 64, fill="#f4e3d3", stroke=COPPER, rx=6)
    s.text(gx, 74, "coil(s)", 12, anchor="middle")
    s.rect(gx - 100, 152, 200, 14, fill="#cfd8dc", stroke=INK, rx=3)
    s.rect(gx - 20, 168, 40, 18, fill="#ffffff", stroke=INK, rx=2)
    s.text(gx - 10, 182, "N", 11, "bold", anchor="middle")
    s.text(gx + 10, 182, "S", 11, "bold", anchor="middle")
    s.text(gx + 110, 163, "armature", 12)
    s.text(gx + 30, 200, "permanent magnet", 12)
    s.line(gx, 186, gx, 330, sw=2.5)
    s.circle(gx, 342, 12, fill="#9e9e9e", stroke=INK)
    s.line(gx, 186, gx - 52, 330, stroke=RED, sw=1.5, dash="5,4")
    s.circle(gx - 56, 342, 12, fill="none", stroke=RED, dash="4,3")
    s.line(gx, 186, gx + 52, 330, stroke=BLUE, sw=1.5, dash="5,4")
    s.circle(gx + 56, 342, 12, fill="none", stroke=BLUE, dash="4,3")
    s.circle(gx - 132, 360, 62, fill="#fff6dc", stroke="#b8860b", sw=2.5)
    s.circle(gx + 132, 360, 62, fill="#fff6dc", stroke="#b8860b", sw=2.5)
    s.text(gx - 132, 365, "left gong", 13, anchor="middle")
    s.text(gx + 132, 365, "right gong", 13, anchor="middle")
    s.text(gx - 46, 262, "pulse A", 12, "bold", anchor="end", fill=RED)
    s.text(gx + 46, 262, "pulse B", 12, "bold", fill=BLUE)
    s.lines(540, 450, ["Polarised: the magnet biases the armature, so",
                       "the direction of the current picks the gong.",
                       "Latching: the rod stays on the side it was last",
                       "driven to. A pulse towards that side does nothing."], 12, 16)

    # pulse timeline
    t0x, k = 150, 0.58

    def X(ms):
        return round(t0x + ms * k, 1)

    y0, yp, yn = 600, 560, 640
    s.text(20, 535, "Voltage across the coil (example: two strikes on the left gong)", 13, "bold")
    s.text(t0x - 10, yp + 4, "+8.8 V", 11, anchor="end", fill=GREY)
    s.text(t0x - 10, y0 + 4, "0", 11, anchor="end", fill=GREY)
    s.text(t0x - 10, yn + 4, "−8.8 V", 11, anchor="end", fill=GREY)
    s.line(X(0), y0, X(1350), y0, stroke=GREY, sw=1)
    pts = [(X(0), y0), (X(80), y0), (X(80), yp), (X(200), yp), (X(200), y0), (X(700), y0), (X(700), yn),
           (X(750), yn), (X(750), y0), (X(1100), y0), (X(1100), yp), (X(1220), yp), (X(1220), y0), (X(1350), y0)]
    s.poly(pts, stroke=INK, sw=2.5)
    s.text(X(140), yp - 8, "strike: left gong", 11, anchor="middle", fill=RED)
    s.text(X(725), yn + 16, "quiet crossing: too short to strike,", 11, anchor="middle", fill=BLUE)
    s.text(X(725), yn + 30, "it moves the rod back to the right", 11, anchor="middle", fill=BLUE)
    s.text(X(1160), yp - 8, "strike: left gong again", 11, anchor="middle", fill=RED)
    s.text(X(450), y0 - 8, "wait (300–500 ms on the first build)", 11, anchor="middle", fill=GREY)
    s.text(20, 690, "Pulse lengths differ from phone to phone. Measure them, then save them in the phone's bell profile.",
           12, fill=GREY)
    return s


# ---------------------------------------------------------------------------------------------
def handset_cords():
    s = Svg(960, 560, "Three-core and four-core handset cords")
    heading(s, "Handset cords: why four cores matter",
            "The board's earpiece amp drives both of its wires. The mic's − is ground. They can't share a wire.")

    def panel(ox, title, col, four):
        s.rect(ox, 76, 440, 380, fill="none", stroke=col, sw=2, rx=10)
        s.text(ox + 16, 102, title, 15, "bold", fill=col)
        # handset parts
        s.rect(ox + 20, 130, 120, 80, fill=PART_FILL, stroke=PART_LINE, rx=8)
        s.text(ox + 80, 158, "microphone", 13, "bold", anchor="middle")
        s.text(ox + 80, 176, "(electret)", 12, anchor="middle", fill=GREY)
        s.rect(ox + 20, 280, 120, 80, fill=PART_FILL, stroke=PART_LINE, rx=8)
        s.text(ox + 80, 316, "earpiece", 13, "bold", anchor="middle")
        mp, mm, e1, e2 = (ox + 140, 150), (ox + 140, 190), (ox + 140, 300), (ox + 140, 340)
        for p in (mp, mm, e1, e2):
            s.circle(p[0], p[1], 4, fill="#ffffff")
        s.text(ox + 128, 154, "+", 12, "bold", anchor="end")
        s.text(ox + 128, 194, "−", 12, "bold", anchor="end")
        # J4
        jx = ox + 300
        s.rect(jx, 130, 124, 230, fill=BOARD_FILL, stroke=BOARD_LINE, rx=6)
        s.text(jx + 62, 150, "J4 Handset", 13, "bold", anchor="middle", fill=BOARD_LINE)
        py = {1: 180, 2: 220, 3: 280, 4: 320}
        names = {1: "1 Mic +", 2: "2 Mic −", 3: "3 Earpiece +", 4: "4 Earpiece −"}
        for p, yy in py.items():
            s.circle(jx, yy, 4, fill="#ffffff", stroke=BOARD_LINE)
            s.text(jx + 12, yy + 5, names[p], 12)
        s.rect(ox + 190, 128, 60, 234, fill=PALE, stroke="none", rx=8)
        s.text(ox + 220, 380, "handset cord", 11, anchor="middle", fill=GREY)
        if four:
            s.poly([mp, (ox + 200, 150), (ox + 240, 180), (jx - 4, 180)], stroke=RED, sw=2)
            s.poly([mm, (ox + 200, 190), (ox + 240, 220), (jx - 4, 220)], stroke=BLACK, sw=2)
            s.poly([e1, (ox + 200, 300), (ox + 240, 280), (jx - 4, 280)], stroke=BLUE, sw=2)
            s.poly([e2, (ox + 200, 340), (ox + 240, 320), (jx - 4, 320)], stroke=GREEN, sw=2)
            s.text(ox + 220, 400, "4 cores", 13, "bold", anchor="middle", fill=col)
        else:
            s.poly([mp, (ox + 200, 150), (ox + 240, 180), (jx - 4, 180)], stroke=RED, sw=2)
            s.poly([mm, (ox + 170, 190), (ox + 170, 300), e1], stroke=BLACK, sw=2)
            s.circle(ox + 170, 245, 4, fill=BLACK, stroke=BLACK)
            s.line(ox + 170, 245, ox + 250, 245, stroke=BLACK, sw=2)
            s.line(ox + 250, 245, jx - 4, 220, stroke=RED, sw=1.6, dash="5,4")
            s.line(ox + 250, 245, jx - 4, 280, stroke=RED, sw=1.6, dash="5,4")
            s.line(ox + 262, 236, ox + 282, 256, stroke=RED, sw=4)
            s.line(ox + 282, 236, ox + 262, 256, stroke=RED, sw=4)
            s.poly([e2, (ox + 200, 340), (ox + 240, 320), (jx - 4, 320)], stroke=GREEN, sw=2)
            s.text(ox + 176, 264, "shared", 11, fill=GREY)
            s.text(ox + 220, 400, "3 cores", 13, "bold", anchor="middle", fill=col)

    panel(20, "3 cores: won't work as it is", RED, False)
    panel(500, "4 cores: what the board needs", GREEN, True)
    s.lines(36, 428, ["The shared wire would have to go to", "both pin 2 and pin 3."], 12, 16, fill=RED)
    s.lines(516, 428, ["Two separate pairs: mic to pins 1–2,", "earpiece to pins 3–4."], 12, 16, fill=GREEN)
    s.lines(20, 486, ["Check with the meter on 200 Ω: the earpiece pair reads a few tens of ohms (17 and 26 Ω on two built phones); "
                      "every other pair of cores reads 1 (open).",
                      "Fix for a 3-core phone: fit a 4-core coiled cord (a 4P4C or RJ10 handset cord with its plugs cut off), "
                      "and inside the handset give the mic",
                      "two wires of its own. The earpiece's two terminals must carry its two wires and nothing else."],
            12, 17, fill=GREY)
    return s


# ---------------------------------------------------------------------------------------------
def electret():
    s = Svg(1060, 600, "Replacing a carbon microphone with an electret capsule in a foam stack")
    heading(s, "Replacing the carbon microphone with an electret",
            "Cross-sections of a mouthpiece, cap at the top. Drawn to suit any cup about 45–60 mm across.")

    def cup(ox):
        s.path(f"M{ox},140 L{ox},330 Q{ox},352 {ox + 22},352 L{ox + 298},352 Q{ox + 320},352 {ox + 320},330 L{ox + 320},140",
               stroke=INK, sw=3)
        s.rect(ox - 12, 112, 344, 22, fill="#cfd8dc", stroke=INK, rx=6)
        for i in range(7):
            s.rect(ox + 70 + i * 28, 112, 10, 22, fill="#ffffff", stroke="none")
        s.text(ox + 160, 106, "mouthpiece cap (holes)", 12, anchor="middle", fill=GREY)
        s.line(ox + 160, 352, ox + 160, 384, stroke=GREY, sw=1)

    # before
    ox = 40
    s.text(ox, 88, "Before: carbon microphone", 15, "bold", fill=RED)
    cup(ox)
    s.rect(ox + 30, 150, 260, 140, fill="#424242", stroke=INK, rx=20)
    s.text(ox + 160, 214, "carbon capsule", 13, "bold", anchor="middle", fill="#ffffff")
    s.text(ox + 160, 234, "about 55 mm across", 12, anchor="middle", fill="#ffffff")
    s.path(f"M{ox + 160},290 l -10,14 l 20,12 l -10,14", stroke=COPPER, sw=2.5)
    s.path(f"M{ox + 60},290 l -8,14 l 16,12 l -8,14", stroke=COPPER, sw=2.5)
    s.text(ox + 180, 330, "centre spring", 11, fill=GREY)
    s.text(ox + 16, 345, "rim spring", 11, fill=GREY)
    s.lines(ox - 10, 410, ["Reads a few hundred ohms (290 Ω to 1 kΩ on the first",
                           "build) and jumps when tapped. It needs tens of",
                           "milliamps from the old line, and hisses. Replace it.",
                           "",
                           "A later electronic insert (some phones have one)",
                           "reads open on a meter and needs line power too.",
                           "It won't work on the board: replace it as well."], 12, 17)

    # after
    ox = 470
    s.text(ox, 88, "After: electret capsule in a foam stack", 15, "bold", fill=GREEN)
    cup(ox)
    band = 20
    for i in range(10):
        y = 150 + i * band
        s.rect(ox + 2, y, 316, band - 1, fill=FOAM, stroke="#8aa57c", sw=1)
    cx = ox + 160
    s.rect(cx - 30, 150, 60, 39, fill="#ffffff", stroke="none")  # the 10 mm hole in the top two layers
    s.rect(cx - 26, 151, 52, 38, fill="#9e9e9e", stroke=INK, rx=4)
    s.text(cx, 174, "capsule", 11, "bold", anchor="middle", fill="#ffffff")
    s.rect(cx - 30, 190, 60, 19, fill="#ffffff", stroke="none")  # hole in the third layer
    s.rect(cx + 30, 196, 288 - 160 + 2, 8, fill="#ffffff", stroke="none")  # the channel to the edge
    for i in range(3, 10):
        s.rect(ox + 300, 150 + i * band, 18, band - 1, fill="#ffffff", stroke="none")  # notches
    s.poly([(cx - 6, 189), (cx - 6, 198), (ox + 306, 198), (ox + 306, 352), (ox + 306, 380)], stroke=RED, sw=2)
    s.poly([(cx + 6, 189), (cx + 6, 202), (ox + 312, 202), (ox + 312, 352), (ox + 312, 380)], stroke=BLACK, sw=2)
    s.text(ox + 300, 396, "to the handset cord", 11, anchor="middle", fill=GREY)
    lx = ox + 345
    for ty, label, py in ((126, "about 1 mm clear of the cap", 145),
                          (166, "capsule face up, flush with the top", 160),
                          (184, "(10 mm hole through two layers)", None),
                          (210, "layer with the hole and a 3 mm", 200),
                          (226, "channel for the leads", None),
                          (270, "plain layers, notched at the edge", 270),
                          (318, "3 mm closed-cell foam, cut", 330),
                          (334, "to a snug fit in the cup", None)):
        s.text(lx + 8, ty, label, 12)
        if py is not None:
            s.line(lx + 4, ty - 4, ox + 322 if py != 145 else cx + 30, py if py != 145 else 145, stroke=GREY, sw=1)

    # capsule back
    bx, by = 560, 500
    s.circle(bx, by, 40, fill="#bdbdbd", stroke=INK, sw=2)
    s.circle(bx - 14, by, 9, fill="#ffd54f", stroke=INK)
    s.circle(bx + 14, by, 9, fill="#ffd54f", stroke=INK)
    s.line(bx + 23, by, bx + 40, by, stroke="#ffb300", sw=4)
    s.text(bx - 14, by + 4, "+", 13, "bold", anchor="middle")
    s.text(bx + 14, by + 4, "−", 13, "bold", anchor="middle")
    s.text(bx, by + 60, "back of the capsule", 11, anchor="middle", fill=GREY)
    s.lines(620, 478, ["−: the pad joined to the metal case by a track",
                       "    (meter: about 0 Ω to the rim) → J4 pin 2 (mic −)",
                       "+: the other pad → J4 pin 1 (mic +)",
                       "Solder at 360 °C or less, 2 s a pad, no pressure on the front.",
                       "Thin flexible leads, 8–10 cm. Twist the pair."], 12, 17)
    return s


# ---------------------------------------------------------------------------------------------
def line_cord():
    s = Svg(1000, 470, "The original line cord reused as a USB-C power lead")
    heading(s, "The line cord as a USB-C power lead",
            "The phone keeps its own cord. A short USB-C lead is spliced onto its wall end.")

    y = 165
    s.rect(20, 132, 112, 66, fill=PALE, stroke=INK, rx=8)
    s.lines(32, 158, ["USB-C", "charger (5 V)"], 13, 17)
    s.rect(140, 150, 56, 30, fill="#cfd8dc", stroke=INK, rx=8)
    s.text(168, 170, "plug", 11, anchor="middle")
    s.text(168, 214, "5.1 kΩ inside", 11, "bold", anchor="middle", fill=BOARD_LINE)
    # USB lead
    s.rect(196, y - 9, 150, 18, fill="#e0e0e0", stroke="#9e9e9e", rx=8)
    s.line(196, y - 3, 346, y - 3, stroke=RED, sw=2)
    s.line(196, y + 3, 346, y + 3, stroke=BLACK, sw=2)
    s.text(270, 136, "USB-C lead, cut about 15 cm", 11, anchor="middle")
    s.text(270, 150, "from its plug", 11, anchor="middle")
    # splice
    s.rect(336, y - 26, 222, 52, fill="#fff8e1", stroke="#b8860b", dash="5,4", rx=10)
    s.line(346, y - 3, 560, y - 3, stroke=RED, sw=2)
    s.line(346, y + 3, 560, y + 3, stroke=BLACK, sw=2)
    s.rect(392, y - 9, 34, 9, fill="#ef9a9a", stroke=RED, rx=3)
    s.rect(470, y + 0, 34, 9, fill="#bdbdbd", stroke=BLACK, rx=3)
    s.text(448, y + 46, "joints staggered 15–20 mm, small", 11, anchor="middle")
    s.text(448, y + 60, "heat-shrink on each, then adhesive-lined", 11, anchor="middle")
    s.text(448, y + 74, "heat-shrink over the whole join", 11, anchor="middle")
    # line cord
    s.rect(556, y - 12, 250, 24, fill="#efebe9", stroke="#8d6e63", rx=10)
    s.line(556, y - 3, 806, y - 3, stroke=RED, sw=2)
    s.line(556, y + 3, 806, y + 3, stroke=BLACK, sw=2)
    s.line(600, y - 8, 640, y - 8, stroke="#9e9e9e", sw=2)
    s.line(600, y + 8, 650, y + 8, stroke="#1e88e5", sw=2)
    s.rect(640, y - 11, 6, 6, fill="#424242", stroke="none")
    s.rect(650, y + 5, 6, 6, fill="#424242", stroke="none")
    s.text(680, 136, "original line cord (2 or more cores)", 11, anchor="middle")
    s.text(700, y + 46, "spare cores cut back and covered,", 11, anchor="middle")
    s.text(700, y + 60, "or doubled up with + and − if 5 V sags", 11, anchor="middle")
    # case wall
    s.line(830, 100, 830, 260, stroke=GREY, sw=2, dash="7,5")
    s.text(830, 92, "phone case", 11, anchor="middle", fill=GREY)
    s.line(806, y - 3, 900, y - 3, stroke=RED, sw=2)
    s.line(806, y + 3, 900, y + 3, stroke=BLACK, sw=2)
    s.rect(814, y - 16, 10, 32, fill="#424242", stroke="none", rx=2)
    s.text(840, 240, "cable tie inside the entry", 11)
    s.text(840, 254, "(strain relief)", 11)
    s.rect(900, 140, 80, 50, fill=BOARD_FILL, stroke=BOARD_LINE, rx=6)
    s.text(940, 160, "J1", 14, "bold", anchor="middle", fill=BOARD_LINE)
    s.text(940, 176, "1 +5 V", 11, anchor="middle")
    s.text(940, 188, "2 GND", 11, anchor="middle")

    s.lines(20, 300, ["1.  Cut the old wall plug off. The cord now carries 5 V and must never go into a telephone socket.",
                      "2.  Find +5 V before joining: lead in a charger, meter on 20 V DC across its two cores. "
                      "The core under the red probe when it reads +5 V is +5 V.",
                      "3.  0 V means the lead has no 5.1 kΩ resistor in its plug. A USB-C charger only switches 5 V on "
                      "when it sees one.",
                      "4.  Test a newly made cord with the board's own USB unplugged: the reverse-polarity guard only works then.",
                      "5.  Aim for 4.8 V or more at J1. A thin or long cord loses voltage: double up the spare cores, "
                      "or shorten the cord.",
                      "6.  Count the cores and check each end to end on 200 Ω (well under 1 Ω each) before you choose two."],
            13, 24)
    return s


# ---------------------------------------------------------------------------------------------
def hook_stack():
    s = Svg(940, 500, "Finding the hook pair in a leaf-spring stack")
    heading(s, "Finding the hook pair in a leaf-spring stack",
            "A schematic side view. Real stacks have more springs, but each pair is either make or break.")

    def stack(ox, title, lifted):
        s.text(ox, 98, title, 14, "bold")
        s.rect(ox, 120, 40, 190, fill="#8d6e63", stroke=INK, rx=3)
        s.text(ox + 20, 330, "insulators", 11, anchor="middle", fill=GREY)
        ys = [140, 175, 235, 270]
        tags = ["1", "2", "3", "4"]
        for i, yy in enumerate(ys):
            s.line(ox - 30, yy, ox, yy, stroke=COPPER, sw=3)
            s.text(ox - 36, yy + 4, tags[i], 12, "bold", anchor="end")
        # pair A: springs 1-2 (make), pair B: springs 3-4 (break)
        a_closed = lifted
        b_closed = not lifted
        s.line(ox + 40, 140, ox + 300, 140 if not a_closed else 154, stroke=COPPER, sw=3)
        s.line(ox + 40, 175, ox + 300, 175 if not a_closed else 161, stroke=COPPER, sw=3)
        s.circle(ox + 290, 140 if not a_closed else 151, 5, fill="#ffd54f")
        s.circle(ox + 290, 175 if not a_closed else 164, 5, fill="#ffd54f")
        s.line(ox + 40, 235, ox + 300, 235 if not b_closed else 249, stroke=COPPER, sw=3)
        s.line(ox + 40, 270, ox + 300, 270 if not b_closed else 256, stroke=COPPER, sw=3)
        s.circle(ox + 290, 235 if not b_closed else 246, 5, fill="#ffd54f")
        s.circle(ox + 290, 270 if not b_closed else 259, 5, fill="#ffd54f")
        s.text(ox + 312, 162, "pair A " + ("closed" if a_closed else "open"), 12, "bold",
               fill=GREEN if a_closed else GREY)
        s.text(ox + 312, 256, "pair B " + ("closed" if b_closed else "open"), 12, "bold",
               fill=GREEN if b_closed else GREY)
        # plunger
        s.rect(ox + 200, 350, 40, 70 if not lifted else 50, fill="#eeeeee", stroke=INK, rx=4)
        s.text(ox + 220, 446, "cradle plunger " + ("up" if lifted else "pressed"), 11, anchor="middle", fill=GREY)
        s.line(ox + 220, 350, ox + 220, 320, stroke=GREY, dash="4,4")

    stack(70, "Handset resting (plunger pressed)", False)
    stack(530, "Handset lifted (plunger up)", True)
    s.lines(20, 470, ["Use a pair that is closed with the handset lifted (pair A here): meter on 200 Ω across its freed wires reads about "
                      "0 Ω lifted and 1 (open) resting.",
                      "Tens of ohms closed is fine: each input has a 10 kΩ pull-up. Pair B works the other way round, "
                      "which the firmware doesn't expect."], 12, 17, fill=GREY)
    return s


DIAGRAMS = {
    "connection-map.svg": connection_map,
    "rotary-dial-contacts.svg": rotary_dial,
    "polarised-bell-h-bridge.svg": polarised_bell,
    "handset-cord-3-vs-4-core.svg": handset_cords,
    "electret-mic-replacement.svg": electret,
    "line-cord-usb-c.svg": line_cord,
    "hook-spring-stack.svg": hook_stack,
}


def main():
    for name, make in DIAGRAMS.items():
        path = os.path.join(HERE, name)
        with open(path, "w", encoding="utf-8") as f:
            f.write(make().render())
        xml.dom.minidom.parse(path)  # raises if the file isn't well-formed
        print(f"wrote {name}")


if __name__ == "__main__":
    main()
