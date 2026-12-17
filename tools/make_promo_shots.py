#!/usr/bin/env python3
"""Make the promo shots: each panel on a film photo.

Backgrounds: Annie Spratt's film scans on Unsplash (Unsplash licence,
https://unsplash.com/@anniespratt), not stored in this repo. Download
them into one folder under the file names in `photos` below.

Render the panels with Rack's screenshot mode, using a user folder that
holds only this plugin:

    Rack -u <dir> -t 4      # writes <dir>/screenshots/BlushAudio/*.png

then:  python3 tools/make_promo_shots.py <dir>/screenshots/BlushAudio <photos dir> [<web dir>]

Only modules whose screenshot is in the shots folder are made, so one
module can be redone on its own. README shots go to
Screenshots/<module>-<version>.png (version from plugin.json) so GitHub
never shows a cached copy: update the README links to match. With
<web dir>, also writes the website's 4:3 shots (<web dir>/<name>.jpg,
1520x1140). Needs Pillow.
"""
import json
import os
import sys

from PIL import Image, ImageFilter, ImageOps

shots, bgdir = sys.argv[1], sys.argv[2]
webdir = sys.argv[3] if len(sys.argv) > 3 else None
PH, M = 960, 90
WEB_W = 1520  # 4:3 at PH + 2M = 1140 high
VERSION = json.load(open("plugin.json"))["version"]
ZOOM = 1.2  # how far to zoom into each background photo
# (Rack slug, README name, website name, background photo)
modules = [("APC555", "apc555", "apc555", "annie spratt 6.jpg"),
           ("Logician", "logician", "logician", "annie-spratt-1A4jtwXj3Ec-unsplash.jpg"),
           ("TrackAndField", "trackandfield", "track-and-field", "annie-spratt-F1tIaQS_BBA-unsplash.jpg"),
           ("BuffMix", "buffmix", "buff-mix", "annie-spratt-UYvIlvif1nU-unsplash.jpg"),
           ("BuffMult", "buffmult", "buff-mult", "annie-spratt-zv_XZWGdCws-unsplash.jpg")]


def compose(m, bg, W, H):
    zw, zh = round(W * ZOOM), round(H * ZOOM)
    big = ImageOps.fit(bg, (zw, zh), Image.LANCZOS, centering=(0.5, 0.5))
    x0, y0 = (zw - W) // 2, (zh - H) // 2
    canvas = big.crop((x0, y0, x0 + W, y0 + H)).convert("RGBA")
    x = (W - m.width) // 2
    sh = Image.new("RGBA", (W, H), (0, 0, 0, 0)); a = Image.new("L", (W, H), 0)
    a.paste(Image.new("L", m.size, 190), (x + 8, M + 14)); sh.putalpha(a.filter(ImageFilter.GaussianBlur(16)))
    canvas = Image.alpha_composite(canvas, sh); canvas.alpha_composite(m, (x, M))
    return canvas.convert("RGB")


for slug, out, web, photo in modules:
    if not os.path.exists(f"{shots}/{slug}.png"):
        continue
    m = Image.open(f"{shots}/{slug}.png").convert("RGBA")
    m = m.resize((round(m.width * PH / m.height), PH), Image.LANCZOS)
    bg = Image.open(f"{bgdir}/{photo}").convert("RGB")
    compose(m, bg, m.width + 2 * M, PH + 2 * M).save(f"Screenshots/{out}-{VERSION}.png", optimize=True)
    if webdir:
        compose(m, bg, WEB_W, PH + 2 * M).save(f"{webdir}/{web}.jpg", quality=90, optimize=True)
    print(out)
