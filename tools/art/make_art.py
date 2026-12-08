#!/usr/bin/env python3
"""Original art for the Wii U Home Menu (icon, TV and GamePad boot images).

Drawn from scratch with Pillow (no game graphics, logos or characters): a
night sky, a little hill town and a falling meteorite. Fonts: Poppins (OFL).
Writes wiiu/art/icon.png (128x128), tv.png (1280x720), drc.png (854x480).

  python3 tools/art/make_art.py
"""
import math, os, random
from PIL import Image, ImageDraw, ImageFilter, ImageFont

R = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
OUT = os.path.join(R, 'wiiu', 'art')
FONT_DIRS = ['/usr/share/fonts/truetype/google-fonts', os.path.join(R, 'tools', 'art', 'fonts')]

def font(name, size):
    for d in FONT_DIRS:
        p = os.path.join(d, name)
        if os.path.exists(p): return ImageFont.truetype(p, size)
    return ImageFont.load_default()

def lerp(a, b, t): return tuple(int(a[i] + (b[i] - a[i]) * t) for i in range(3))

def sky(w, h, seed):
    im = Image.new('RGB', (w, h))
    top, mid, low = (22, 14, 58), (40, 38, 110), (36, 120, 140)
    px = im.load()
    for y in range(h):
        t = y / h
        c = lerp(top, mid, t / 0.6) if t < 0.6 else lerp(mid, low, (t - 0.6) / 0.4)
        for x in range(w): px[x, y] = c
    d = ImageDraw.Draw(im)
    rnd = random.Random(seed)
    for _ in range(int(w * h / 2600)):
        x, y = rnd.randrange(w), rnd.randrange(int(h * 0.7))
        r = rnd.choice([1, 1, 1, 2])
        b = rnd.randint(170, 255)
        d.ellipse((x - r, y - r, x + r, y + r), fill=(b, b, min(255, b + 20)))
    for _ in range(int(w / 160)):                      # twinkles
        x, y = rnd.randrange(w), rnd.randrange(int(h * 0.55))
        s = rnd.randint(4, 8)
        d.line((x - s, y, x + s, y), fill=(255, 250, 220), width=1)
        d.line((x, y - s, x, y + s), fill=(255, 250, 220), width=1)
    return im

def meteor(im, x0, y0, x1, y1, r):
    """glowing rock falling from (x0,y0) to (x1,y1), head radius r"""
    w, h = im.size
    glow = Image.new('RGBA', (w, h), (0, 0, 0, 0))
    g = ImageDraw.Draw(glow)
    steps = 60
    for i in range(steps):
        t = i / steps
        x, y = x0 + (x1 - x0) * t, y0 + (y1 - y0) * t
        rr = r * (0.25 + 0.95 * t)
        a = int(30 + 150 * t)
        g.ellipse((x - rr * 1.8, y - rr * 1.8, x + rr * 1.8, y + rr * 1.8), fill=(255, 140, 40, a // 3))
        g.ellipse((x - rr, y - rr, x + rr, y + rr), fill=(255, 210, 90, a))
    glow = glow.filter(ImageFilter.GaussianBlur(r * 0.6))
    im.paste(glow, (0, 0), glow)
    d = ImageDraw.Draw(im)
    d.ellipse((x1 - r * 1.15, y1 - r * 1.15, x1 + r * 1.15, y1 + r * 1.15), fill=(255, 236, 170))
    d.ellipse((x1 - r * 0.8, y1 - r * 0.8, x1 + r * 0.8, y1 + r * 0.8), fill=(120, 80, 70))
    d.ellipse((x1 - r * 0.55, y1 - r * 0.65, x1 + r * 0.1, y1 - r * 0.05), fill=(160, 110, 90))

def hills(im, base, scale):
    w, h = im.size
    d = ImageDraw.Draw(im)
    far = [(x, base - 40 * scale - 30 * scale * math.sin(x / (170 * scale)) - 18 * scale * math.sin(x / (61 * scale) + 1)) for x in range(0, w + 8, 8)]
    d.polygon([(0, h)] + far + [(w, h)], fill=(28, 74, 92))
    near = [(x, base + 10 * scale - 24 * scale * math.sin(x / (230 * scale) + 2) - 10 * scale * math.sin(x / (73 * scale))) for x in range(0, w + 8, 8)]
    d.polygon([(0, h)] + near + [(w, h)], fill=(20, 58, 70))
    return near

def house(im, x, y, s):
    d = ImageDraw.Draw(im)
    body = (40, 120, 110)
    d.rectangle((x, y - 40 * s, x + 70 * s, y), fill=body)
    d.polygon([(x - 8 * s, y - 40 * s), (x + 35 * s, y - 72 * s), (x + 78 * s, y - 40 * s)], fill=(46, 66, 120))
    d.rectangle((x + 50 * s, y - 70 * s, x + 60 * s, y - 52 * s), fill=(60, 70, 110))
    for wx in (x + 10 * s, x + 44 * s):
        d.rectangle((wx, y - 30 * s, wx + 14 * s, y - 16 * s), fill=(255, 214, 120))
    d.rectangle((x + 28 * s, y - 22 * s, x + 40 * s, y), fill=(70, 50, 60))
    for i in range(-3, 12):                              # little fence
        fx = x - 20 * s + i * 9 * s
        d.rectangle((fx, y - 9 * s, fx + 3 * s, y + 4 * s), fill=(210, 220, 230))
    d.rectangle((x - 30 * s, y - 5 * s, x + 90 * s, y - 3 * s), fill=(210, 220, 230))

def title(im, cx, cy, size):
    d = ImageDraw.Draw(im)
    f1 = font('Poppins-Bold.ttf', size)
    f2 = font('Poppins-Medium.ttf', int(size * 0.42))
    t1, t2 = 'EarthBound', 'ENHANCED'
    w1 = d.textlength(t1, font=f1)
    # shadow, outline, fill
    sh = Image.new('RGBA', im.size, (0, 0, 0, 0))
    ImageDraw.Draw(sh).text((cx - w1 / 2 + size * 0.05, cy + size * 0.06), t1, font=f1, fill=(10, 6, 30, 200))
    sh = sh.filter(ImageFilter.GaussianBlur(size * 0.04))
    im.paste(sh, (0, 0), sh)
    d.text((cx - w1 / 2, cy), t1, font=f1, fill=(255, 246, 214), stroke_width=max(2, size // 16), stroke_fill=(214, 64, 96))
    w2 = d.textlength(t2, font=f2)
    py = cy + size * 1.25
    pad = size * 0.22
    d.rounded_rectangle((cx - w2 / 2 - pad, py - pad * 0.35, cx + w2 / 2 + pad, py + size * 0.42 + pad * 0.6),
                        radius=size * 0.3, fill=(255, 200, 70), outline=(214, 64, 96), width=max(2, size // 24))
    d.text((cx - w2 / 2, py), t2, font=f2, fill=(70, 30, 70))

def scene(w, h, seed):
    im = sky(w, h, seed)
    s = h / 720
    meteor(im, w * 0.98, h * 0.02, w * 0.70, h * 0.36, 16 * s)
    near = hills(im, h * 0.80, s)
    hx = int(w * 0.70)
    hy = min(yy for xx, yy in near if abs(xx - hx) < 60 * s) + 6 * s
    house(im, hx, hy, 1.15 * s)
    title(im, w * 0.36, h * 0.30, int(118 * s))
    f = font('Poppins-Medium.ttf', int(24 * s))
    d = ImageDraw.Draw(im)
    msg = 'a native Wii U port  •  bring your own ROM backup'
    d.text((w * 0.36 - d.textlength(msg, font=f) / 2, h * 0.30 + 118 * s * 2.15), msg, font=f, fill=(200, 230, 240))
    return im

def icon():
    big = sky(512, 512, 7)
    meteor(big, 500, 6, 360, 150, 26)
    near = hills(big, 450, 0.75)
    house(big, 300, 436, 1.3)
    d = ImageDraw.Draw(big)
    f = font('Poppins-Bold.ttf', 190)
    t = 'EB'
    w = d.textlength(t, font=f)
    d.text((150 - w / 2, 120), t, font=f, fill=(255, 246, 214), stroke_width=12, stroke_fill=(214, 64, 96))
    d.ellipse((232, 120, 330, 218), fill=(255, 200, 70), outline=(214, 64, 96), width=10)
    fp = font('Poppins-Bold.ttf', 110)
    d.text((281 - d.textlength('+', font=fp) / 2, 96), '+', font=fp, fill=(70, 30, 70))
    return big.resize((128, 128), Image.LANCZOS)

if __name__ == '__main__':
    os.makedirs(OUT, exist_ok=True)
    scene(1280, 720, 1).save(os.path.join(OUT, 'tv.png'))
    scene(854, 480, 1).save(os.path.join(OUT, 'drc.png'))
    icon().save(os.path.join(OUT, 'icon.png'))
    print('wrote', OUT)
