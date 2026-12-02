#!/usr/bin/env python3
"""Generate res/Quartet.svg (22HP VCV Rack panel, text as paths).
Matriarch-inspired colouring: cyan oscillator section, yellow arpeggiator section.
Usage: python3 tools/make_panel_quartet.py [font.ttf]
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

W, H = 111.76, 128.5
BG, FG, MUTED = "#16181d", "#ece9e1", "#9aa0ab"
CYAN, CYAN_DIM = "#3fd0e0", "#173a40"
YEL, YEL_DIM = "#f2c230", "#41381a"
PLATE = "#2c313c"

def text(s, x, y, size, color=FG, anchor="middle", spacing=0.06):
    scale = size / upm
    widths = [gs[cmap[ord(c)]].width for c in s]
    total = sum(widths) * scale + spacing * size * (len(s) - 1)
    x0 = x - total / 2 if anchor == "middle" else (x - total if anchor == "end" else x)
    d, cx = [], x0
    for c, w in zip(s, widths):
        pen = SVGPathPen(gs)
        gs[cmap[ord(c)]].draw(TransformPen(pen, (scale, 0, 0, -scale, cx, y)))
        d.append(pen.getCommands())
        cx += w * scale + spacing * size
    return f'<path fill="{color}" d="{" ".join(d)}"/>'

def rect(x, y, w, h, fill, rx=1.5):
    return f'<rect x="{x:.2f}" y="{y:.2f}" width="{w:.2f}" height="{h:.2f}" rx="{rx}" fill="{fill}"/>'

ox = [12.0, 29.0, 46.0, 63.0]
a1, a2 = 83.0, 100.0
el = [rect(0, 0, W, H, BG, 0)]

# Section backgrounds and header bars
el.append(rect(3.5, 14.0, 68.0, 81.0, CYAN_DIM, 2.5))
el.append(rect(74.5, 14.0, 34.0, 81.0, YEL_DIM, 2.5))
el.append(rect(3.5, 14.0, 68.0, 4.6, CYAN, 1.2))
el.append(rect(74.5, 14.0, 34.0, 4.6, YEL, 1.2))
el.append(text("OSCILLATORS", 37.5, 17.55, 2.6, BG, spacing=0.14))
el.append(text("ARPEGGIATOR", 91.5, 17.55, 2.6, BG, spacing=0.14))

# Title
el.append(text("QUARTET", W / 2, 10.0, 5.6, FG, spacing=0.16))

# Oscillator columns
for i, x in enumerate(ox):
    el.append(text(str(i + 1), x - 1.0, 23.1, 3.0, CYAN))
    el.append(text("OCT", x, 26.0, 1.9, CYAN))
    el.append(text("TUNE", x, 42.0, 1.9, CYAN))
    el.append(text("SAW/SQR", x, 57.2, 1.75, CYAN))
    if i > 0:
        el.append(text(f"SYNC TO {i}", x, 70.2, 1.75, CYAN))
    else:
        el.append(text("MIX REL", x, 70.2, 1.75, CYAN))
    el.append(text("LEVEL", x, 83.0, 1.9, CYAN))

# Arp section labels
for lbl, x, y in [("RATE", a1, 26.0), ("OCTAVES", a2, 26.0), ("PATTERN", a1, 42.0), ("GATE", a2, 42.0),
                  ("ARP", a1, 57.2), ("LATCH", a2, 57.2), ("VOICES", a1, 70.2), ("PARA UNI", a2, 70.2),
                  ("CLOCK", a1, 83.0), ("GLIDE", a2, 83.0)]:
    el.append(text(lbl, x, y, 1.9, YEL))

# Voice mode switch legend (top to bottom: 4-note, 2-note, mono)
for lbl, y in (("4", 72.6), ("2", 75.6), ("1", 78.6)):
    el.append(text(lbl, a1 + 3.6, y, 1.6, MUTED, anchor="start"))

# Input labels (no plate)
for lbl, x in zip(["V/OCT A", "GATE A", "V/OCT B", "GATE B"], ox):
    el.append(text(lbl, x, 98.6, 1.9, FG))

# Output plates
el.append(rect(74.5, 97.0, 34.0, 13.6, PLATE, 1.5))
el.append(rect(3.5, 110.6, 105.0, 13.2, PLATE, 1.5))
el.append(text("GATE", a1, 99.8, 1.9, "#ffffff"))
el.append(text("PITCH", a2, 99.8, 1.9, "#ffffff"))
for i, x in enumerate(ox):
    el.append(text(f"OSC {i+1}", x, 112.8, 1.9, "#ffffff"))
el.append(text("MIX", 91.5, 112.8, 1.9, "#ffffff"))

el.append(text("SINE STAR", W / 2, 126.9, 1.9, MUTED, spacing=0.18))

svg = (f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}mm" height="{H}mm" viewBox="0 0 {W} {H}">\n'
       + "\n".join(el) + "\n</svg>\n")
root = os.path.join(os.path.dirname(__file__), "..")
with open(os.path.join(root, "res", "Quartet.svg"), "w") as f:
    f.write(svg)
print("wrote res/Quartet.svg")
