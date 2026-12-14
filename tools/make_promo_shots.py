#!/usr/bin/env python3
"""Make the README promo shots: each panel on a film photo.

Backgrounds: Annie Spratt's film scans on Unsplash (Unsplash licence),
not stored in this repo. Download them into one folder, keeping
Unsplash's file names (annie-spratt-<id>-unsplash.jpg).

Render the panels with Rack's screenshot mode, using a user folder that
holds only this plugin:

    Rack -u <dir> -t 4      # writes <dir>/screenshots/BlushAudio/*.png

then:  python3 tools/make_promo_shots.py <dir>/screenshots/BlushAudio <photos dir>
Files are named <module>-<version>.png (version from plugin.json) so
GitHub never shows a cached copy: update the README links to match.
Needs Pillow.
"""
import json
import sys

from PIL import Image, ImageFilter, ImageOps
shots, bgdir = sys.argv[1], sys.argv[2]
PH, M = 960, 90
VERSION = json.load(open("plugin.json"))["version"]
ZOOM = 1.2  # how far to zoom into each background photo
pairs = [("APC555", "apc555", "8aTdXGeFw0E"), ("Logician", "logician", "1A4jtwXj3Ec"),
         ("TrackAndField", "trackandfield", "F1tIaQS_BBA"), ("BuffMix", "buffmix", "UYvIlvif1nU"),
         ("BuffMult", "buffmult", "zv_XZWGdCws")]
for slug, out, pid in pairs:
    m = Image.open(f"{shots}/{slug}.png").convert("RGBA")
    m = m.resize((round(m.width * PH / m.height), PH), Image.LANCZOS)
    W, H = m.width + 2 * M, PH + 2 * M
    bg = Image.open(f"{bgdir}/annie-spratt-{pid}-unsplash.jpg").convert("RGB")
    zw, zh = round(W * ZOOM), round(H * ZOOM)
    big = ImageOps.fit(bg, (zw, zh), Image.LANCZOS, centering=(0.5, 0.5))
    x0, y0 = (zw - W) // 2, (zh - H) // 2
    canvas = big.crop((x0, y0, x0 + W, y0 + H)).convert("RGBA")
    sh = Image.new("RGBA", (W, H), (0, 0, 0, 0)); a = Image.new("L", (W, H), 0)
    a.paste(Image.new("L", m.size, 190), (M + 8, M + 14)); sh.putalpha(a.filter(ImageFilter.GaussianBlur(16)))
    canvas = Image.alpha_composite(canvas, sh); canvas.alpha_composite(m, (M, M))
    canvas.convert("RGB").save(f"Screenshots/{out}-{VERSION}.png", optimize=True); print(out, W, H)
