#!/usr/bin/env python3
"""Generate res/Swarm.svg (VCV Rack panel, text converted to paths) for the Swarm module.
Usage: python3 tools/make_panel.py [font.ttf]
"""
import sys, os
from fontTools.ttLib import TTFont
from fontTools.pens.svgPathPen import SVGPathPen
from fontTools.pens.transformPen import TransformPen

FONT = sys.argv[1] if len(sys.argv) > 1 else "/usr/share/fonts/truetype/google-fonts/Poppins-Bold.ttf"
font = TTFont(FONT)
gs = font.getGlyphSet()
cmap = font.getBestCmap()
upm = font["head"].unitsPerEm

W, H = 60.96, 128.5
BG, FG, ACC, PLATE, GROUP = "#15171e", "#ece9e1", "#39c5bb", "#2c313c", "#1f232c"

def text(s, x, y, size, color=FG, anchor="middle", spacing=0.06):
    """Return an SVG path for string s; (x, y) is the baseline anchor point in mm."""
    scale = size / upm
    widths = [gs[cmap[ord(c)]].width for c in s]
    total = sum(widths) * scale + spacing * size * (len(s) - 1)
    x0 = x - total / 2 if anchor == "middle" else (x - total if anchor == "end" else x)
    d = []
    cx = x0
    for c, w in zip(s, widths):
        pen = SVGPathPen(gs)
        tp = TransformPen(pen, (scale, 0, 0, -scale, cx, y))
        gs[cmap[ord(c)]].draw(tp)
        d.append(pen.getCommands())
        cx += w * scale + spacing * size
    return f'<path fill="{color}" d="{" ".join(d)}"/>'

def star(cx, cy, r, color):
    import math
    pts = []
    for i in range(10):
        rr = r if i % 2 == 0 else r * 0.42
        a = -math.pi / 2 + i * math.pi / 5
        pts.append(f"{cx + rr * math.cos(a):.3f},{cy + rr * math.sin(a):.3f}")
    return f'<polygon fill="{color}" points="{" ".join(pts)}"/>'

c1, c2, c3 = 12.7, 30.48, 48.26
vx = [8.5, 22.5, 38.46, 52.46]
el = []
el.append(f'<rect width="{W}" height="{H}" fill="{BG}"/>')

# Supersaw motif behind the title: seven offset saw teeth
import math
for i in range(7):
    off = (i - 3) * 0.55
    y0 = 14.2 + abs(i - 3) * 0.12
    pts = []
    x = 4.0 + off
    while x < W - 4:
        pts += [f"{x:.2f},{y0:.2f}", f"{x + 5.5:.2f},{y0 - 3.2:.2f}", f"{x + 5.5:.2f},{y0:.2f}"]
        x += 5.5
    op = 0.9 if i == 3 else 0.22
    el.append(f'<polyline fill="none" stroke="{ACC}" stroke-opacity="{op}" stroke-width="0.35" points="{" ".join(pts)}"/>')
el.append(f'<rect x="12" y="4.6" width="{W-24}" height="7.6" rx="1" fill="{BG}"/>')
el.append(text("SWARM", W / 2, 10.9, 6.2, ACC, spacing=0.12))

# Column groups for CV (knob -> amount -> jack)
for c in (c1, c2, c3):
    el.append(f'<rect x="{c-7.6:.2f}" y="54.6" width="15.2" height="23.6" rx="2" fill="{GROUP}"/>')

for lbl, c in (("COARSE", c1), ("FINE", c2), ("WIDTH", c3)):
    el.append(text(lbl, c, 17.6, 2.5))
for lbl, c in (("SHAPE", c1), ("SPREAD", c2), ("SHIFT", c3)):
    el.append(text(lbl, c, 36.6, 2.8))
for c in (c1, c2, c3):
    el.append(text("CV", c, 57.4 - 0.0, 1.9, "#9aa0ab"))

el.append(text("QUANT", c1, 79.6, 2.4))
el.append(text("OSC 3 5 7", c3, 79.6, 2.4))
el.append(star(c2, 86.0, 3.2, ACC))

# Voice inputs
for i, x in enumerate(vx):
    el.append(text(str(i + 1), x - 3.3, 97.0, 2.4, "#9aa0ab"))
el.append(text("V/OCT", c2, 92.2, 2.4))
el.append(text("1 poly", 8.5, 109.6, 1.7, "#9aa0ab"))

# Output plate
el.append(f'<rect x="15.2" y="108.2" width="30.6" height="14.6" rx="2" fill="{PLATE}"/>')
el.append(text("L", 22.5 - 5.6, 118.0, 2.4, "#ffffff"))
el.append(text("R", 38.46 + 5.6, 118.0, 2.4, "#ffffff"))
el.append(text("OUT", W / 2, 111.4, 2.0, "#ffffff"))

el.append(text("SINE STAR", W / 2, 126.2, 2.1, "#9aa0ab", spacing=0.18))

svg = (f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}mm" height="{H}mm" viewBox="0 0 {W} {H}">\n'
       + "\n".join(el) + "\n</svg>\n")
root = os.path.join(os.path.dirname(__file__), "..")
os.makedirs(os.path.join(root, "res"), exist_ok=True)
with open(os.path.join(root, "res", "Swarm.svg"), "w") as f:
    f.write(svg)
print("wrote res/Swarm.svg")
