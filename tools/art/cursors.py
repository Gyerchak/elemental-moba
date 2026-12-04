#!/usr/bin/env python3
"""[U-727] The mouse cursor: our own drawing after the Equalist electrified gauntlet (a pointing glove of dark leather with
bronze / brass plates and rivets, a round glowing green power core on the back of the hand, blue-white sparks).

    python3 tools/art/cursors.py [--out resourcepacks/default] [--sheet contact.png]

Writes RGBA PNGs to <out>/cursors/:
    <look>_<px>.png    look = normal, attack (over an enemy), ally (over an ally), aim (aiming a skill), unavailable
                       (cannot act now); px = 32, 48, 64, 96 (the game picks by the window's size, the bigger ones serve
                       HiDPI screens)
    click_<n>.png      n = 0 … 3: the spark of a click, 128 px, played centred on the click point
    cursors.txt        the hotspot of every look (the fingertip), as fractions of the picture's size
Every shape is drawn at 8x the biggest size and scaled down (antialiasing). Plain procedural drawing, no outside art.
"""
import argparse, math, random
from pathlib import Path
from PIL import Image, ImageChops, ImageDraw, ImageFilter

ROOT = Path(__file__).resolve().parents[2]
BIG = 768            # drawing size of a look (units 0 … 100 map to 0 … BIG)
SIZES = (32, 48, 64, 96)
LOOKS = ("normal", "attack", "ally", "aim", "unavailable")
K = BIG / 100

BRASS_HI, BRASS, BRASS_LO, BRASS_EDGE = (246, 214, 132), (196, 146, 64), (120, 78, 30), (70, 44, 16)
LEATHER, LEATHER_HI = (38, 30, 27), (74, 60, 52)
OUTLINE = (12, 9, 8)


# ---------------------------------------------------------------- shapes in the glove's own frame (fingertip at 0, 0, the finger along +y)
def capsule(a, b, r, n=20):
    (ax, ay), (bx, by) = a, b
    ang = math.atan2(by - ay, bx - ax)
    pts = []
    for i in range(n + 1):  # the round end round b, then round a
        t = ang - math.pi / 2 + math.pi * i / n
        pts.append((bx + r * math.cos(t), by + r * math.sin(t)))
    for i in range(n + 1):
        t = ang + math.pi / 2 + math.pi * i / n
        pts.append((ax + r * math.cos(t), ay + r * math.sin(t)))
    return pts


def rrect(x0, y0, x1, y1, r, n=8):
    pts = []
    for cx, cy, a0 in ((x1 - r, y0 + r, -90), (x1 - r, y1 - r, 0), (x0 + r, y1 - r, 90), (x0 + r, y0 + r, 180)):
        for i in range(n + 1):
            a = math.radians(a0 + 90 * i / n)
            pts.append((cx + r * math.cos(a), cy + r * math.sin(a)))
    return pts


def circle(c, r, n=40):
    return [(c[0] + r * math.cos(2 * math.pi * i / n), c[1] + r * math.sin(2 * math.pi * i / n)) for i in range(n)]


class Frame:
    """glove frame → picture units: turned so the finger points up-left, the fingertip at `tip`"""

    def __init__(self, tip, scale=1.0, turn=-30.0):
        self.tip, self.s, self.a = tip, scale, math.radians(turn)

    def p(self, q):
        x, y = q
        c, s = math.cos(self.a), math.sin(self.a)
        return (self.tip[0] + (x * c - y * s) * self.s) * K, (self.tip[1] + (x * s + y * c) * self.s) * K

    def pts(self, q):
        return [self.p(v) for v in q]

    def r(self, r):
        return r * self.s * K


# the glove (frame units): the index finger, the back of the hand, three curled fingers, the thumb, the cuff
FINGER = capsule((0, 6.2), (0, 38), 6.2)
HAND = rrect(-9, 34, 24, 70, 9)
CURLED = [capsule((10.6, 35.5), (10.6, 43), 4.3), capsule((17.6, 38), (17.6, 45), 4.1), capsule((23.4, 42.5), (22.8, 48.5), 3.7)]
THUMB = capsule((-5, 62), (-12.5, 47), 5.2)
CUFF = rrect(-10.5, 68, 28.5, 84, 4)
CORE = ((9.5, 56), 7.6)
FINGER_PLATES = [rrect(-4.8, 1.8, 4.8, 16.5, 4.2), rrect(-5.1, 19.5, 5.1, 32.5, 3)]
KNUCKLE_PLATES = [rrect(7.4, 32.2, 13.8, 39.5, 3), rrect(14.5, 34.8, 20.7, 41.5, 3), rrect(20.6, 39.4, 26.2, 45.4, 2.6),
                  capsule((-11.7, 48.6), (-9.6, 53), 3.4)]
BACK_PLATE = circle(CORE[0], 11.4, 8)  # an octagon round the core
RIVETS = [(0, 14.2), (0, 30.2)] + [(9.5 + 9.6 * math.cos(math.pi / 8 + k * math.pi / 4), 56 + 9.6 * math.sin(math.pi / 8 + k * math.pi / 4)) for k in range(8)] + \
         [(-6.5, 76), (2, 76), (10.5, 76), (19, 76), (26, 76)]


def mask_of(shapes, fr, size=BIG):
    m = Image.new("L", (size, size), 0)
    d = ImageDraw.Draw(m)
    for sh in shapes:
        d.polygon(fr.pts(sh), fill=255)
    return m


def gradient(c_hi, c_lo, size=BIG, angle=-35.0):
    """a linear gradient over the picture: light from the top left"""
    g = Image.linear_gradient("L").resize((size, size)).rotate(angle, resample=Image.BICUBIC, expand=False, fillcolor=128)
    lo, hi = Image.new("RGB", (size, size), c_lo), Image.new("RGB", (size, size), c_hi)
    return Image.composite(lo, hi, g)


def put(base, layer_rgb, mask):
    base.paste(layer_rgb, (0, 0), mask)


def glow(img, mask, colour, radius, strength=1.0):
    """an additive glow of `colour` round the mask"""
    g = mask.filter(ImageFilter.GaussianBlur(radius))
    g = g.point(lambda v: min(255, int(v * strength)))
    col = Image.new("RGBA", img.size, colour + (0,))
    col.putalpha(g)
    return Image.alpha_composite(col, img)


def bolt(d, a, b, rnd, width, colour, jag=0.18, steps=7):
    """a jagged spark from a to b (picture px)"""
    (ax, ay), (bx, by) = a, b
    L = math.hypot(bx - ax, by - ay) or 1
    nx, ny = -(by - ay) / L, (bx - ax) / L
    pts = [a]
    for i in range(1, steps):
        t = i / steps
        o = (rnd.random() * 2 - 1) * L * jag
        pts.append((ax + (bx - ax) * t + nx * o, ay + (by - ay) * t + ny * o))
    pts.append(b)
    d.line(pts, fill=colour, width=max(1, int(width)), joint="curve")
    return pts


def sparks(size, centres, rnd, count, length, width):
    """blue-white sparks: a white core line over a cyan glow"""
    core = Image.new("L", (size, size), 0)
    d = ImageDraw.Draw(core)
    for _ in range(count):
        cx, cy = rnd.choice(centres)
        a = rnd.random() * 2 * math.pi
        l0 = length * (0.55 + 0.45 * rnd.random())
        start = (cx + math.cos(a) * length * 0.15, cy + math.sin(a) * length * 0.15)
        end = (cx + math.cos(a) * l0, cy + math.sin(a) * l0)
        pts = bolt(d, start, end, rnd, width, 255)
        if rnd.random() < 0.5:  # a branch
            m = pts[len(pts) // 2]
            b = a + (rnd.random() - 0.5) * 1.6
            bolt(d, m, (m[0] + math.cos(b) * l0 * 0.45, m[1] + math.sin(b) * l0 * 0.45), rnd, width * 0.7, 255)
    halo = core.filter(ImageFilter.GaussianBlur(width * 2.2)).point(lambda v: min(255, v * 3))
    out = Image.new("RGBA", (size, size), (120, 200, 255, 0))
    out.putalpha(halo)
    white = Image.new("RGBA", (size, size), (235, 248, 255, 0))
    white.putalpha(core)
    return Image.alpha_composite(out, white)


def grey(img, keep=0.15):
    """drained of colour (unavailable)"""
    r, g, b, a = img.split()
    l = Image.merge("RGB", (r, g, b)).convert("L")
    rgb = Image.blend(Image.merge("RGB", (l, l, l)), Image.merge("RGB", (r, g, b)), keep)
    rgb = rgb.point(lambda v: int(v * 0.82))
    return Image.merge("RGBA", (*rgb.split(), a))


# ---------------------------------------------------------------- one look
def look(name, seed=7):
    rnd = random.Random(seed + LOOKS.index(name) * 101)
    tip = (13.0, 12.0) if name == "aim" else (5.2, 3.4)
    fr = Frame(tip, scale=1.02 if name == "aim" else 1.1)
    img = Image.new("RGBA", (BIG, BIG), (0, 0, 0, 0))
    body = [FINGER, HAND, THUMB, CUFF] + CURLED
    sil = mask_of(body, fr)
    # the dark outline (readable on any ground) and the look's coloured rim
    out_m = sil.filter(ImageFilter.MaxFilter(int(K * 2.6) | 1))
    rim = {"attack": (255, 60, 40), "ally": (80, 255, 140), "aim": (90, 220, 255)}.get(name)
    if rim:
        img = glow(img, out_m, rim, K * 2.2, 2.4 if name == "attack" else 1.8)
    base = Image.new("RGBA", (BIG, BIG), OUTLINE + (255,))
    img.paste(base, (0, 0), out_m)
    # leather
    put(img, gradient(LEATHER_HI, LEATHER), sil)
    # the leather's seams: between the finger plates, between the curled fingers, round the thumb
    d = ImageDraw.Draw(img)
    for y in (18.2, 34.5):
        d.line(fr.pts([(-5.6, y), (5.6, y)]), fill=(20, 15, 13, 255), width=int(K * 0.9))
    for a, b in (((14.1, 38), (14.1, 47)), ((20.9, 41.5), (20.6, 49)), ((-6.2, 45), (-3.5, 60))):
        d.line(fr.pts([a, b]), fill=(16, 12, 10, 255), width=int(K * 1.1))
    # brass: finger plates, knuckle caps, back plate, cuff
    plates = FINGER_PLATES + KNUCKLE_PLATES + [BACK_PLATE, CUFF]
    brass_m = mask_of(plates, fr)
    edge_m = brass_m.filter(ImageFilter.MinFilter(int(K * 1.4) | 1))
    put(img, Image.new("RGB", (BIG, BIG), BRASS_EDGE), brass_m)
    put(img, gradient(BRASS_HI, BRASS_LO), edge_m)
    # a highlight along the upper left edge of every plate
    hi_m = ImageChops.subtract(edge_m, edge_m.transform(edge_m.size, Image.AFFINE, (1, 0, K * 0.9, 0, 1, K * 0.9)))
    put(img, Image.new("RGB", (BIG, BIG), (255, 236, 170)), hi_m.point(lambda v: v * 0.7))
    # the cuff's two grooves
    for y in (72.5, 79.5):
        d.line(fr.pts([(-9.5, y), (27.5, y)]), fill=BRASS_EDGE + (255,), width=int(K * 0.8))
    # rivets
    for c in RIVETS:
        x, y = fr.p(c)
        r = fr.r(1.25)
        d.ellipse((x - r, y - r, x + r, y + r), fill=(92, 60, 24, 255))
        d.ellipse((x - r * 0.75, y - r * 0.85, x + r * 0.45, y + r * 0.35), fill=(250, 226, 160, 255))
    # the power core: a brass rim, a dark socket, the glowing middle, a white glint
    (cc, cr) = CORE
    x, y = fr.p(cc)
    core_col = {"attack": (255, 120, 50), "unavailable": (70, 90, 70)}.get(name, (90, 255, 120))
    R = fr.r(cr)
    d.ellipse((x - R, y - R, x + R, y + R), fill=BRASS_EDGE + (255,))
    d.ellipse((x - R * 0.86, y - R * 0.86, x + R * 0.86, y + R * 0.86), fill=BRASS + (255,))
    d.ellipse((x - R * 0.68, y - R * 0.68, x + R * 0.68, y + R * 0.68), fill=(14, 22, 16, 255))
    lit = Image.new("L", (BIG, BIG), 0)
    ImageDraw.Draw(lit).ellipse((x - R * 0.58, y - R * 0.58, x + R * 0.58, y + R * 0.58), fill=255)
    if name != "unavailable":
        img = glow(img, lit, core_col, R * 0.55, 1.6)
    hot = Image.new("RGB", (BIG, BIG), core_col)
    centre = Image.new("L", (BIG, BIG), 0)
    ImageDraw.Draw(centre).ellipse((x - R * 0.3, y - R * 0.3, x + R * 0.3, y + R * 0.3), fill=255)
    put(img, hot, lit)
    put(img, Image.new("RGB", (BIG, BIG), tuple(min(255, v + 120) for v in core_col)), centre.filter(ImageFilter.GaussianBlur(R * 0.15)))
    d = ImageDraw.Draw(img)
    g = R * 0.16
    d.ellipse((x - R * 0.38 - g, y - R * 0.38 - g, x - R * 0.38 + g, y - R * 0.38 + g), fill=(255, 255, 255, 230))
    if name == "unavailable":
        img = grey(img)
    # sparks (blue-white): round the fingertip and the core
    tipc, corec = fr.p((0, 2)), fr.p(cc)
    n, L, w = {"normal": (3, 9, 0.9), "attack": (8, 15, 1.2), "ally": (3, 9, 0.9), "aim": (5, 11, 1.0), "unavailable": (0, 0, 1)}[name]
    if n:
        sp = sparks(BIG, [tipc] if name != "attack" else [tipc, tipc, corec], rnd, n, K * L, K * w)
        img = Image.alpha_composite(img, sp)
    # the look's own mark
    d = ImageDraw.Draw(img)
    if name == "aim":  # a reticle round the fingertip (the hotspot in its middle)
        x, y = fr.p((0, 0))
        R = K * 9.5
        for ww, col in ((K * 2.6, OUTLINE + (230,)), (K * 1.2, (120, 230, 255, 255))):
            d.ellipse((x - R, y - R, x + R, y + R), outline=col, width=int(ww))
            for a in range(4):
                dx, dy = math.cos(a * math.pi / 2 + math.pi / 4), math.sin(a * math.pi / 2 + math.pi / 4)
                d.line((x + dx * R * 0.55, y + dy * R * 0.55, x + dx * R * 1.35, y + dy * R * 1.35), fill=col, width=int(ww))
    if name == "unavailable":  # a red no-sign over the hand
        x, y = K * 68, K * 76
        R = K * 13
        for ww, col in ((K * 6.5, OUTLINE + (255,)), (K * 4, (225, 40, 32, 255))):
            d.ellipse((x - R, y - R, x + R, y + R), outline=col, width=int(ww))
            d.line((x - R * 0.68, y + R * 0.68, x + R * 0.68, y - R * 0.68), fill=col, width=int(ww))
    hot = (tip[0] / 100, tip[1] / 100)
    return img, hot


def click_frame(i, seed=11, size=1024):
    """the click's spark, frame i of 4: a white flash, bolts that grow, branch and fade"""
    rnd = random.Random(seed)
    c = (size / 2, size / 2)
    img = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    flash = Image.new("L", (size, size), 0)
    fr = [0.5, 0.25, 0.1, 0][i] * size * 0.18
    if fr:
        ImageDraw.Draw(flash).ellipse((c[0] - fr, c[1] - fr, c[0] + fr, c[1] + fr), fill=255)
        img = glow(img, flash, (150, 220, 255), fr * 0.8, 2.0)
        img.paste(Image.new("RGBA", (size, size), (240, 250, 255, 255)), (0, 0), flash.filter(ImageFilter.GaussianBlur(fr * 0.3)))
    reach = [0.22, 0.38, 0.46, 0.5][i] * size
    width = [9, 8, 5, 3][i] * size / 1024
    fade = [1.0, 1.0, 0.65, 0.3][i]
    sp = sparks(size, [c], rnd, 7, reach, width)
    if fade < 1:
        a = sp.getchannel("A").point(lambda v: int(v * fade))
        sp.putalpha(a)
    return Image.alpha_composite(img, sp)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default=str(ROOT / "resourcepacks" / "default"))
    ap.add_argument("--sheet", default="")
    args = ap.parse_args()
    out = Path(args.out) / "cursors"
    out.mkdir(parents=True, exist_ok=True)
    lines = ["# [U-727] the hotspot of every look (the fingertip), fractions of the picture: <look> <x> <y>"]
    sheet = Image.new("RGBA", (len(LOOKS) * 110 + 10, 330), (60, 70, 60, 255))
    for k, name in enumerate(LOOKS):
        img, hot = look(name)
        lines.append(f"{name} {hot[0]:.3f} {hot[1]:.3f}")
        for px in SIZES:
            img.resize((px, px), Image.LANCZOS).save(out / f"{name}_{px}.png")
        sheet.alpha_composite(img.resize((96, 96), Image.LANCZOS), (10 + k * 110, 10))
        sheet.alpha_composite(img.resize((32, 32), Image.LANCZOS), (10 + k * 110, 120))
    for i in range(4):
        f = click_frame(i).resize((128, 128), Image.LANCZOS)
        f.save(out / f"click_{i}.png")
        sheet.alpha_composite(f, (10 + i * 130, 170))
    (out / "cursors.txt").write_text("\n".join(lines) + "\n")
    if args.sheet:
        sheet.save(args.sheet)
    print(f"cursors: {len(LOOKS)} looks x {len(SIZES)} sizes + 4 click frames -> {out}")


if __name__ == "__main__":
    main()
