#!/usr/bin/env python3
"""Generate res/PLL.svg (14 HP) in the Blush panel style. The knobs use the
shared cream-cap artwork made by make_apc555_panel.py.

Text is converted to paths, because Rack does not render SVG <text>.
Needs fontTools (pip install fonttools) and the Excluded font used on all
Blush panels (not in this repo; pass its path).

    python3 tools/make_pll_panel.py /path/to/Excluded.ttf

Widget positions must match src/PLL.cpp.
"""
import math
import re
import sys
from pathlib import Path

from fontTools.pens.svgPathPen import SVGPathPen
from fontTools.pens.transformPen import TransformPen
from fontTools.ttLib import TTFont

ROOT = Path(__file__).resolve().parent.parent
BLUE = "#00659b"      # plate
PAPER = "#ffffff"     # text and graphics
ORANGE = "#ff7522"    # stripes and knob pointers
W, H = 71.12, 128.5   # 14 HP

NAME = "PLL"
SUBTITLE = "PHASE LOCKED LOOP"

font = TTFont(sys.argv[1])
glyphs = font.getGlyphSet()
cmap = font.getBestCmap()
upm = font["head"].unitsPerEm


def text_path(s, x, y, size, anchor="middle", tracking=0.08):
    """SVG path data for s, baseline at y, in mm."""
    scale = size / upm
    gap = tracking * size
    names = [cmap.get(ord(ch)) or cmap.get(ord(ch.upper())) for ch in s]
    widths = [glyphs[n].width * scale if n else size * 0.3 for n in names]
    total = sum(widths) + gap * (len(s) - 1)
    cx = x - (total / 2 if anchor == "middle" else total if anchor == "end" else 0)
    out = []
    for n, w in zip(names, widths):
        if n and n != "space":
            pen = SVGPathPen(glyphs)
            glyphs[n].draw(TransformPen(pen, (scale, 0, 0, -scale, cx, y)))
            out.append(pen.getCommands())
        cx += w + gap
    return " ".join(out)


parts = []


def label(s, x, y, size=2.2, **kw):
    parts.append(f'<path fill="{PAPER}" d="{text_path(s, x, y, size, **kw)}"/>')


def tile(x, y, s=8.5, r=1.35):
    parts.append(f'<rect fill="{PAPER}" x="{x - s / 2:.3f}" y="{y - s / 2:.3f}" '
                 f'width="{s}" height="{s}" rx="{r}"/>')


# Background and the two stripes (as on the other Blush panels)
parts.append(f'<rect fill="{BLUE}" x="0" y="0" width="{W}" height="{H}"/>')
for sy in (2.118, 125.718):
    parts.append(f'<rect fill="{ORANGE}" x="0.118" y="{sy}" width="{W - 0.236}" height="0.608"/>')

label(NAME, W / 2, 10.0, 3.53)
label(SUBTITLE, W / 2, 14.2, 1.55)


def knob_scale(cx, cy, r1=7.0, r2=8.0, n=11):
    for i in range(n):
        a = math.radians(-150 + 300 * i / (n - 1))
        rr = r2 + (0.5 if i in (0, n - 1, (n - 1) // 2) else 0)
        parts.append(f'<path stroke="{PAPER}" stroke-width="0.25" stroke-linecap="round" fill="none" '
                     f'd="M{cx + r1 * math.sin(a):.3f} {cy - r1 * math.cos(a):.3f} '
                     f'L{cx + rr * math.sin(a):.3f} {cy - rr * math.cos(a):.3f}"/>')


COLS = (14.0, 35.56, 57.12)
# VCO row: centre, range, multiplier (16 steps)
for x0, s in zip(COLS, ("FREQ", "RANGE", "MULTIPLY")):
    label(s, x0, 19.6)
knob_scale(COLS[0], 30.0)
knob_scale(COLS[1], 30.0)
knob_scale(COLS[2], 30.0, n=16)
label("1", COLS[2] - 7.6, 37.6, 1.6)
label("16", COLS[2] + 7.6, 37.6, 1.6)
# Loop row: rate, resonance, comparator switch
label("RATE", COLS[0], 44.6)
label("RES", COLS[1], 44.6)
knob_scale(COLS[0], 55.0)
knob_scale(COLS[1], 55.0)
# CKSSThree is 9.6 mm tall: its positions sit 2.88 mm apart around the centre (y 55).
# Baselines are 0.63 mm below each position so the cap height is centred on it.
for name, pos in (("XOR", 52.12), ("PFD", 55.0), ("RS", 57.88)):
    label(name, COLS[2] + 3.6, pos + 0.63, 1.8, anchor="start")
label("COMP", COLS[2], 44.6)
# CV inputs
for x0, s in ((10.0, "FREQ"), (27.0, "RATE"), (44.1, "RES"), (61.12, "MULT")):
    label(s, x0, 68.6, 1.9)
label("CV", W / 2, 80.6, 1.6)
# Signal, external loop points, lock
for x0, s in ((10.0, "IN"), (27.0, "B IN"), (44.1, "VCO CV"), (61.12, "LOCK")):
    label(s, x0, 86.6, 1.9)
# Outputs on tiles
for x0, s in ((9.0, "SQR"), (22.28, "/N"), (35.56, "COMP"), (48.84, "LOOP"), (62.12, "LOCK")):
    label(s, x0, 105.0, 1.9)
    tile(x0, 110.5)

# Blush logo, copied from TrackAndField.svg and centred on this panel
src = (ROOT / "res" / "TrackAndField.svg").read_text()
m = re.search(r'<path\s+d="([^"]+)"\s+id="gge1502"', src)
if not m:
    sys.exit("logo path gge1502 not found in TrackAndField.svg")
dx = (W - 30.48) / 2
parts.append(f'<path fill="{PAPER}" transform="translate({dx:.3f},0.6)" d="{m.group(1)}"/>')

svg = (f'<?xml version="1.0" encoding="UTF-8"?>\n'
       f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}mm" height="{H}mm" '
       f'viewBox="0 0 {W} {H}">\n' + "\n".join(parts) + "\n</svg>\n")
(ROOT / "res" / "PLL.svg").write_text(svg)
print("wrote res/PLL.svg")
