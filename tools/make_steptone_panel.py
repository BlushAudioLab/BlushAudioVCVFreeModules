#!/usr/bin/env python3
"""Generate res/StepTone.svg (10 HP) in the Blush panel style, plus the
cream-cap knob artwork (res/BlushKnob*.svg).

Text is converted to paths, because Rack does not render SVG <text>.
Needs fontTools (pip install fonttools) and the Excluded font used on all
Blush panels (not in this repo; pass its path).

    python3 tools/make_steptone_panel.py /path/to/Excluded.ttf

Widget positions must match src/StepTone.cpp.
"""
import math
import re
import sys
from pathlib import Path

from fontTools.pens.svgPathPen import SVGPathPen
from fontTools.pens.transformPen import TransformPen
from fontTools.ttLib import TTFont

ROOT = Path(__file__).resolve().parent.parent
GREY = "#1c1c1a"      # website dark-mode plate
PAPER = "#f2f1ed"     # website off-white
MAUVE = "#c27bb4"     # website logo mauve (dark-mode accent), for the stripes
W, H = 50.8, 128.5    # 10 HP

NAME = "STEP TONE"    # working title
SUBTITLE = "STEPPED TONE GENERATOR"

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
parts.append(f'<rect fill="{GREY}" x="0" y="0" width="{W}" height="{H}"/>')
for sy in (2.118, 125.718):
    parts.append(f'<rect fill="{MAUVE}" x="0.118" y="{sy}" width="{W - 0.236}" height="0.608"/>')

label(NAME, W / 2, 10.0, 3.53)
label(SUBTITLE, W / 2, 14.2, 1.55)

# Knobs, with a printed scale (11 ticks over +/-150 degrees, the knob's travel)
label("PITCH", 13.0, 19.6)
label("WIDTH", 37.8, 19.6)


def knob_scale(cx, cy, r1=7.0, r2=8.0, n=11):
    for i in range(n):
        a = math.radians(-150 + 300 * i / (n - 1))
        rr = r2 + (0.5 if i in (0, n - 1, (n - 1) // 2) else 0)
        parts.append(f'<path stroke="{PAPER}" stroke-width="0.25" stroke-linecap="round" fill="none" '
                     f'd="M{cx + r1 * math.sin(a):.3f} {cy - r1 * math.cos(a):.3f} '
                     f'L{cx + rr * math.sin(a):.3f} {cy - rr * math.cos(a):.3f}"/>')


knob_scale(13.0, 30.0)
knob_scale(37.8, 30.0)
# Attenuverters and CV jacks
for x0 in (7.5, 32.3):
    label("AMT", x0, 42.0, 1.8)
    label("CV", x0 + 11.0, 42.0, 1.8)
# Switches
label("HELD", 13.0, 59.0, 1.9)
label("EDGE", 13.0, 71.6, 1.9)
label("RATIO", 37.8, 59.0, 1.9)
label("FREE", 37.8, 71.6, 1.9)
# Divide readout
label("DIVIDE", W / 2, 76.6, 1.9)
for i, n in enumerate(("1", "2", "3", "4+")):
    label(n, 14.0 + 7.6 * i, 84.4, 1.8)
# Inputs
for x0, s in ((10.0, "V/OCT"), (25.4, "SYNC"), (40.8, "TRIG")):
    label(s, x0, 89.6, 1.9)
# Outputs on tiles
for x0, s in ((7.6, "SQR"), (19.5, "PULSE"), (31.3, "XOR"), (43.2, "CAP")):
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
(ROOT / "res" / "StepTone.svg").write_text(svg)
print("wrote res/StepTone.svg")


# Cream-cap knobs: a static base (_bg) and a rotating pointer, same size.
def write_knob(name, d):
    r = d / 2
    head = (f'<?xml version="1.0" encoding="UTF-8"?>\n<svg xmlns="http://www.w3.org/2000/svg" '
            f'width="{d}mm" height="{d}mm" viewBox="0 0 {d} {d}">\n')
    bg = (head +
          '<defs><radialGradient id="cap" cx="0.4" cy="0.35" r="0.75">'
          '<stop offset="0" stop-color="#ffffff"/><stop offset="1" stop-color="#dcdbd5"/>'
          '</radialGradient></defs>\n'
          f'<circle cx="{r}" cy="{r}" r="{r}" fill="#bdbcb6"/>\n'
          f'<circle cx="{r}" cy="{r}" r="{r * 0.86:.3f}" fill="url(#cap)" stroke="#a9a8a2" stroke-width="{d * 0.0125:.3f}"/>\n'
          '</svg>\n')
    fg = (head +
          f'<rect x="{r - r * 0.055:.3f}" y="{r - r * 0.98:.3f}" width="{r * 0.11:.3f}" '
          f'height="{r * 0.5:.3f}" rx="{r * 0.05:.3f}" fill="{GREY}"/>\n</svg>\n')
    (ROOT / "res" / f"{name}_bg.svg").write_text(bg)
    (ROOT / "res" / f"{name}.svg").write_text(fg)
    print(f"wrote res/{name}.svg and res/{name}_bg.svg")


write_knob("BlushKnobLarge", 12.2)
write_knob("BlushKnobSmall", 6.2)
