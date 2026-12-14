"""Make the README promo shots: each panel on an original painted-film
background (soft dye colour and grain).

Render the panels first with Rack's screenshot mode, using a user folder
that holds only this plugin:

    Rack -u <dir> -t 4      # writes <dir>/screenshots/BlushAudio/*.png

then:  python3 tools/make_promo_shots.py <dir>/screenshots/BlushAudio
Needs numpy and Pillow.
"""
import sys
import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageChops

PALETTES = [
    [(255, 40, 140), (255, 140, 0), (40, 0, 120), (255, 240, 60)],     # hot pink/neon orange
    [(60, 255, 90), (0, 200, 255), (120, 0, 200), (240, 255, 40)],     # acid green/cyan/UV
    [(0, 220, 255), (255, 30, 180), (30, 10, 110), (200, 255, 0)],     # cyan/magenta/lime
    [(255, 60, 30), (255, 0, 120), (20, 0, 60), (255, 200, 0)],        # neon red/pink/amber
    [(160, 0, 255), (0, 255, 170), (255, 60, 200), (20, 20, 90)],      # UV violet/mint/pink
]

def film_bg(w, h, seed):
    rng = np.random.default_rng(seed)
    pal = PALETTES[seed % len(PALETTES)]
    img = Image.new("RGB", (w, h), tuple(int(c * 0.25) for c in pal[3 if seed % 2 else 0]))
    # Dye blotches at several scales, screened together
    for scale, count, blur in ((0.5, 10, 40), (0.25, 40, 15), (0.08, 160, 3.5)):
        layer = Image.new("RGB", (w, h), (0, 0, 0))
        d = ImageDraw.Draw(layer)
        for _ in range(count):
            r = rng.uniform(0.3, 1.0) * scale * max(w, h)
            x, y = rng.uniform(-0.1, 1.1) * w, rng.uniform(-0.1, 1.1) * h
            c = pal[rng.integers(len(pal))]
            k = rng.uniform(0.35, 1.0)
            pts = []
            n = rng.integers(7, 14)
            for i in range(n):
                a = 2 * np.pi * i / n
                rr = r * rng.uniform(0.4, 1.0)
                pts.append((x + rr * np.cos(a), y + rr * np.sin(a) * rng.uniform(0.6, 1.6)))
            d.polygon(pts, fill=tuple(int(v * k) for v in c))
        img = ImageChops.screen(img, layer.filter(ImageFilter.GaussianBlur(blur)))
    a = np.asarray(img).astype(np.float32)
    # Vertical frame streaks (film running through the gate)
    streak = np.convolve(rng.normal(1.0, 0.03, w), np.ones(5) / 5, mode="same")
    a *= streak[None, :, None]
    # Dark voids where the dye is thin
    void = Image.new("L", (w, h), 0); dv = ImageDraw.Draw(void)
    for _ in range(14):
        r = rng.uniform(0.08, 0.25) * max(w, h); x, y = rng.uniform(0, w), rng.uniform(0, h)
        dv.ellipse([x - r, y - r * rng.uniform(0.5, 1.5), x + r, y + r * rng.uniform(0.5, 1.5)], fill=int(rng.uniform(120, 230)))
    vo = np.asarray(void.filter(ImageFilter.GaussianBlur(30))).astype(np.float32)[..., None] / 255
    a = a * (1 - 0.0 * vo)
    # Deeper, more saturated dye
    a = 255 * (a / 255) ** 1.1
    mean = a.mean(axis=2, keepdims=True); a = mean + (a - mean) * 1.35
    # Organic flecks (moth-wing / leaf fragments)
    fleck = Image.new("L", (w, h), 0)
    d = ImageDraw.Draw(fleck)
    for _ in range(12):
        x, y = rng.uniform(0, w), rng.uniform(0, h)
        L = rng.uniform(6, 60); ang = rng.uniform(0, np.pi)
        d.line([(x, y), (x + L * np.cos(ang), y + L * np.sin(ang))], fill=int(rng.uniform(80, 220)), width=int(rng.integers(1, 4)))
    fl = np.asarray(fleck.filter(ImageFilter.GaussianBlur(1))).astype(np.float32)[..., None] / 255
    a = a * (1 - 0.7 * fl)
    # Scratches: long thin near-vertical lines, light and dark
    sc = Image.new("L", (w, h), 128)
    d = ImageDraw.Draw(sc)
    for _ in range(int(rng.integers(2, 5))):
        x = rng.uniform(0, w); y0 = rng.uniform(-0.2, 0.5) * h; y1 = y0 + rng.uniform(0.3, 1.2) * h
        drift = rng.uniform(-25, 25)
        d.line([(x, y0), (x + drift, y1)], fill=255 if rng.random() < 0.6 else 0, width=int(rng.integers(1, 3)))
    s = (np.asarray(sc).astype(np.float32)[..., None] - 128) / 128
    a = a + s * 110
    # Soften everything before the grain
    a = np.asarray(Image.fromarray(np.clip(a, 0, 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(0.8))).astype(np.float32)
    # Haze: bloom plus a soft, uneven milky veil
    img8 = Image.fromarray(np.clip(a, 0, 255).astype(np.uint8))
    bloom = np.asarray(img8.filter(ImageFilter.GaussianBlur(40))).astype(np.float32)
    a = 255 - (255 - a) * (255 - 0.35 * bloom) / 255
    veil = np.asarray(Image.fromarray(rng.uniform(0, 255, (max(h // 64, 2), max(w // 64, 2))).astype(np.uint8))
                      .resize((w, h), Image.BICUBIC).filter(ImageFilter.GaussianBlur(30))).astype(np.float32)[..., None] / 255
    haze = 0.06 + 0.10 * veil
    a = a * (1 - haze) + np.array([246, 240, 232], np.float32) * haze
    # Darker overall, with the fluorescent colour pushed
    a = 0.88 * 255 * (a / 255) ** 1.9
    mean = a.mean(axis=2, keepdims=True)
    a = mean + (a - mean) * 1.45
    # Grain
    a += rng.normal(0, 5, (h, w, 1))
    a = np.clip(a, 0, 255).astype(np.uint8)
    return Image.fromarray(a)
PH, M = 960, 90
for i, (slug, out) in enumerate([("APC555", "apc555"), ("Logician", "logician"), ("TrackAndField", "trackandfield"), ("BuffMix", "buffmix"), ("BuffMult", "buffmult")]):
    m = Image.open(f"{sys.argv[1]}/{slug}.png").convert("RGBA")
    m = m.resize((round(m.width * PH / m.height), PH), Image.LANCZOS)
    W, H = m.width + 2 * M, PH + 2 * M
    canvas = film_bg(W, H, seed=i + 3).convert("RGBA")
    sh = Image.new("RGBA", (W, H), (0, 0, 0, 0)); a = Image.new("L", (W, H), 0)
    a.paste(Image.new("L", m.size, 190), (M + 8, M + 14)); sh.putalpha(a.filter(ImageFilter.GaussianBlur(16)))
    canvas = Image.alpha_composite(canvas, sh); canvas.alpha_composite(m, (M, M))
    canvas.convert("RGB").save(f"Screenshots/{out}.png", optimize=True); print(out, W, H)
