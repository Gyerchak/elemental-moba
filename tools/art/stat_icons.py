#!/usr/bin/env python3
"""[U-626] Stat and loadout icons: one light cream colour on transparent, a bold simple silhouette per stat.

    python3 tools/art/stat_icons.py [--out resourcepacks/default] [--sheet contact.png]

Reads the stat names from src/core/stats.hpp (kStatKeyNames) and src/client/skill_text.hpp (kStatIconExtras), the
keystones and specialisation trees from src/game/loadout/loadout.hpp, and writes 64 x 64 RGBA PNGs:
    icons/stats/<stat>.png         every StatKey + the extra numbers (item-only stats, recap, post-game)
    icons/keystones/<slug>.png     the keystones (the HUD already looks there)
    icons/loadout/<slug>.png       specialisation trees and their nodes
Classic runes and masteries keep their painted icons (icons/runes, icons/masteries); a missing one falls back to
the icon of its stat in the game. A resource pack may replace any file.

Every shape is drawn as a white mask at 4x size (256 px) and scaled down (antialiasing). Similar stats share a base
shape and differ by a small mark in a corner (%, element swirl, blade, star, chain, arrow ...), cut free by a gap.
A stat with no drawing of its own gets a plain diamond and a warning.
"""
import argparse, math, re, sys
from pathlib import Path
from PIL import Image, ImageDraw, ImageFilter

ROOT = Path(__file__).resolve().parents[2]
CREAM = (240, 230, 210)
N = 256          # drawing size (4x)
OUT_PX = 64


# ---------------------------------------------------------------- the pen: polygons in 0..100 units with a transform
class Pen:
    def __init__(self):
        self.img = Image.new("L", (N, N), 0)
        self.d = ImageDraw.Draw(self.img)
        self.tf = [(0.0, 0.0, 1.0, 0.0)]  # (dx, dy, scale, angle in degrees), applied around (50, 50)

    def push(self, dx=0.0, dy=0.0, s=1.0, rot=0.0):
        self.tf.append((dx, dy, s, rot))

    def pop(self):
        self.tf.pop()

    def map(self, p):
        x, y = p
        for dx, dy, s, rot in reversed(self.tf):
            a = math.radians(rot)
            x, y = x - 50, y - 50
            x, y = x * math.cos(a) - y * math.sin(a), x * math.sin(a) + y * math.cos(a)
            x, y = x * s + 50 + dx, y * s + 50 + dy
        return x * N / 100, y * N / 100

    def poly(self, pts, v=255):
        self.d.polygon([self.map(p) for p in pts], fill=v)

    def circle(self, c, r, v=255, n=48):
        self.poly(circle_pts(c, r, n), v)

    def ellipse(self, c, rx, ry, rot=0.0, v=255, n=48):
        self.poly(ellipse_pts(c, rx, ry, rot, n), v)

    def ring(self, c, r, w, v=255):
        pts = circle_pts(c, r, 72)
        self.stroke(pts + pts[:2], w, v, caps=False)

    def stroke(self, pts, w, v=255, caps=True):
        """a thick line through the points with round joints (and round ends when caps)"""
        for (x0, y0), (x1, y1) in zip(pts, pts[1:]):
            dx, dy = x1 - x0, y1 - y0
            L = math.hypot(dx, dy) or 1
            nx, ny = -dy / L * w / 2, dx / L * w / 2
            self.poly([(x0 + nx, y0 + ny), (x1 + nx, y1 + ny), (x1 - nx, y1 - ny), (x0 - nx, y0 - ny)], v)
        joints = pts if caps else pts[1:-1]
        for p in joints:
            self.circle(p, w / 2, v, 24)

    def arc(self, c, r, a0, a1, w, v=255, caps=True):
        n = max(6, int(abs(a1 - a0) / 6))
        pts = [(c[0] + r * math.cos(math.radians(a0 + (a1 - a0) * i / n)), c[1] + r * math.sin(math.radians(a0 + (a1 - a0) * i / n))) for i in range(n + 1)]
        self.stroke(pts, w, v, caps)

    def rect(self, x0, y0, x1, y1, v=255):
        self.poly([(x0, y0), (x1, y0), (x1, y1), (x0, y1)], v)


def circle_pts(c, r, n=48):
    return [(c[0] + r * math.cos(2 * math.pi * i / n), c[1] + r * math.sin(2 * math.pi * i / n)) for i in range(n)]


def ellipse_pts(c, rx, ry, rot=0.0, n=48):
    a = math.radians(rot)
    out = []
    for i in range(n):
        t = 2 * math.pi * i / n
        x, y = rx * math.cos(t), ry * math.sin(t)
        out.append((c[0] + x * math.cos(a) - y * math.sin(a), c[1] + x * math.sin(a) + y * math.cos(a)))
    return out


def bez(p0, p1, p2, n=16):
    return [((1 - t) ** 2 * p0[0] + 2 * (1 - t) * t * p1[0] + t * t * p2[0], (1 - t) ** 2 * p0[1] + 2 * (1 - t) * t * p1[1] + t * t * p2[1])
            for t in (i / n for i in range(n + 1))]


# ---------------------------------------------------------------- base shapes (each fills about the whole 0..100 box)
def sword(p, v=255):
    """a straight sword, point up (rotate it with p.push)"""
    p.poly([(50, 4), (57.5, 14), (57.5, 62), (42.5, 62), (42.5, 14)], v)
    p.poly([(30, 61), (70, 61), (66, 69), (34, 69)], v)
    p.rect(45.5, 69, 54.5, 86, v)
    p.circle((50, 90), 6, v)
    if v:
        p.stroke([(50, 16), (50, 56)], 2.6, 0)  # the fuller


def blade(p, v=255):  # attack: a sword across the icon, point up-right
    p.push(0, 0, 1.12, 45)
    sword(p, v)
    p.pop()


def dagger(p, v=255):  # lethality: a throwing knife (leaf blade, ring pommel)
    p.push(0, 0, 1.12, 45)
    p.poly([(50, 4), (66, 36), (50, 60), (34, 36)], v)
    p.rect(45, 58, 55, 80, v)
    p.ring((50, 88), 7, 5, v)
    if v:
        p.stroke([(50, 18), (50, 50)], 3, 0)
    p.pop()


def swirl(p, v=255, arms=4):  # elemental power: the four elements turning around one centre
    for k in range(arms):
        base = k * 360 / arms
        left, right = [], []
        steps = 24
        for i in range(steps + 1):
            t = i / steps
            r = 8 + 38 * t
            a = math.radians(base + 110 * t)
            w = 15 * (1 - t) + 2
            cx, cy = 50 + r * math.cos(a), 50 + r * math.sin(a)
            # the normal of the spiral ~ the radial direction
            left.append((cx + w / 2 * math.cos(a), cy + w / 2 * math.sin(a)))
            right.append((cx - w / 2 * math.cos(a), cy - w / 2 * math.sin(a)))
        p.poly(left + right[::-1], v)
    p.circle((50, 50), 10, v)
    if v:
        p.circle((50, 50), 4, 0)


def shield_pts(inset=0.0):
    i = inset
    left = [(16 + i, 12 + i)] + bez((16 + i, 48), (18 + i, 76 - i * 0.3), (50, 94 - i * 1.4))[1:]
    right = [(84 - i, 12 + i)] + bez((84 - i, 48), (82 - i, 76 - i * 0.3), (50, 94 - i * 1.4))[1:]
    top = bez((16 + i, 12 + i), (50, 4 + i * 1.2), (84 - i, 12 + i), 10)
    return top + right[1:] + left[::-1][1:]


def shield(p, v=255, inner_line=True):  # defence
    p.poly(shield_pts(), v)
    if v and inner_line:
        pts = shield_pts(8)
        p.stroke(pts + [pts[0]], 3, 0)


def heart_pts(c=(50, 52), s=2.7):
    out = []
    for i in range(64):
        t = 2 * math.pi * i / 64
        x = 16 * math.sin(t) ** 3
        y = 13 * math.cos(t) - 5 * math.cos(2 * t) - 2 * math.cos(3 * t) - math.cos(4 * t)
        out.append((c[0] + x * s, c[1] - y * s))
    return out


def heart(p, v=255):  # health
    p.poly(heart_pts(), v)


def drop_pts(c=(50, 60), r=28, tip=6):
    a = math.asin(min(0.999, r / (c[1] - tip)))
    pts = [(c[0], tip)]
    # the circle from the right tangent point around the bottom to the left one
    th0 = -90 + math.degrees(math.pi / 2 - a)   # right tangent angle
    th1 = 270 - math.degrees(math.pi / 2 - a)   # left tangent angle
    for i in range(41):
        th = math.radians(th0 + (th1 - th0) * i / 40)
        pts.append((c[0] + r * math.cos(th), c[1] + r * math.sin(th)))
    return pts


def drop(p, v=255, c=(50, 60), r=28, tip=6):  # mana / blood
    p.poly(drop_pts(c, r, tip), v)


def boot(p, v=255):  # move speed
    p.poly([(30, 8), (60, 8), (60, 52), (80, 60), (91, 70), (91, 84), (24, 84), (24, 66), (30, 58)], v)
    if v:
        p.stroke([(29, 20), (61, 20)], 4, 0, caps=False)
        p.stroke([(24, 75), (92, 75)], 3, 0, caps=False)
    # a small wing on the heel
    p.poly([(26, 30), (6, 22), (12, 32), (4, 36), (14, 42), (8, 48), (26, 46)], v)


def hourglass(p, v=255):  # haste / cooldowns
    p.rect(18, 6, 82, 15, v)
    p.rect(18, 85, 82, 94, v)
    p.poly([(24, 15), (76, 15), (76, 22), (56, 50), (76, 78), (76, 85), (24, 85), (24, 78), (44, 50), (24, 22)], v)
    if v:
        p.poly([(32, 21), (68, 21), (52, 46), (48, 46)], 0)
        p.poly([(48, 54), (52, 54), (68, 79), (32, 79)], 0)
        p.poly([(40, 30), (60, 30), (51, 44), (49, 44)], 255)  # sand left above
        p.poly([(50, 62), (64, 79), (36, 79)], 255)            # the pile below
        p.stroke([(50, 46), (50, 62)], 2.4, 255)


def plate_arrow(p, v=255):  # penetration: an arrow through an armour plate
    p.poly([(40, 10), (62, 16), (62, 84), (40, 90)], v)
    if v:
        p.stroke([(4, 50), (82, 50)], 14, 0)  # the gap around the shaft
    p.stroke([(8, 50), (80, 50)], 6, v)
    p.poly([(74, 36), (97, 50), (74, 64)], v)
    p.poly([(4, 40), (16, 50), (4, 60), (12, 50)], v)
    p.poly([(12, 38), (24, 50), (12, 62), (20, 50)], v)


def fang(p, v=255):  # vamp: a fang and a drop of blood
    left = bez((22, 8), (20, 48), (40, 84))
    right = bez((40, 84), (52, 50), (64, 8))
    p.poly(left + right[1:], v)
    drop(p, v, (74, 72), 13, 46)


def burst(p, v=255, spikes=8, ro=47, ri=21, c=(50, 50)):  # crit
    pts = []
    for i in range(spikes * 2):
        a = math.radians(-90 + 180 * i / spikes)
        r = (ro if i % 4 == 0 else ro * 0.8) if i % 2 == 0 else ri
        pts.append((c[0] + r * math.cos(a), c[1] + r * math.sin(a)))
    p.poly(pts, v)


def figure(p, v=255, hollow=False):  # evasion: a figure leaning away, with speed lines
    parts = [([(62, 30), (50, 58)], 13), ([(50, 58), (34, 74), (30, 92)], 10), ([(50, 58), (66, 74), (62, 92)], 10),
             ([(60, 36), (80, 26)], 8), ([(58, 38), (40, 46)], 8)]
    for pts, w in parts:
        p.stroke(pts, w, v)
    p.circle((70, 16), 10, v)
    if hollow and v:
        for pts, w in parts:
            p.stroke(pts, w - 5.5, 0)
        p.circle((70, 16), 5, 0)
    for y, x0 in ((40, 6), (54, 12), (68, 6)):
        p.stroke([(x0, y), (x0 + 14, y)], 4.5, v)


def chain_link(p, c, rot, v=255, rx=17, ry=10, w=7):
    p.ellipse(c, rx + w / 2, ry + w / 2, rot, v)
    p.ellipse(c, rx - w / 2, ry - w / 2, rot, 255 - v)


def chain(p, v=255):  # crowd control
    chain_link(p, (30, 70), -45, v)
    chain_link(p, (50, 50), 45, v)
    chain_link(p, (70, 30), -45, v)


def broken_chain(p, v=255):  # tenacity: crowd control that breaks
    chain_link(p, (26, 74), -45, v, 21, 12, 9)
    chain_link(p, (74, 26), -45, v, 21, 12, 9)
    p.stroke([(40, 60), (44, 52)], 8, v)
    p.stroke([(60, 40), (56, 48)], 8, v)
    for a in (0, 60, 120, 180, 240, 300):
        x, y = 50 + 6 * math.cos(math.radians(a)), 50 + 6 * math.sin(math.radians(a))
        p.stroke([(x, y), (50 + 15 * math.cos(math.radians(a)), 50 + 15 * math.sin(math.radians(a)))], 3.5, v)


def sparkle(p, v=255, c=(50, 50), r=46, k=0.22):  # magic: a four-point star
    pts = []
    for i in range(8):
        a = math.radians(-90 + 45 * i)
        rr = r if i % 2 == 0 else r * k
        pts.append((c[0] + rr * math.cos(a), c[1] + rr * math.sin(a)))
    # curved sides: put points between
    out = []
    for i in range(8):
        a, b = pts[i], pts[(i + 1) % 8]
        out += bez(a, (c[0] + (a[0] + b[0] - 2 * c[0]) * 0.3, c[1] + (a[1] + b[1] - 2 * c[1]) * 0.3), b, 6)[:-1]
    p.poly(out, v)


def fist(p, v=255):  # martial (non-magic) power
    p.poly([(22, 34), (78, 34), (82, 40), (82, 70), (70, 86), (34, 86), (22, 72)], v)
    for x in (22, 36, 50, 64):
        p.ellipse((x + 7, 32), 8, 10, 0, v)
    p.poly([(12, 50), (30, 46), (40, 58), (24, 68), (12, 62)], v)  # the thumb
    if v:
        for x in (36, 50, 64):
            p.stroke([(x, 26), (x, 44)], 2.6, 0)
        p.stroke([(30, 56), (42, 60)], 2.6, 0)


def wand(p, v=255):  # cast speed: a wand with a spark and speed lines
    p.stroke([(18, 86), (60, 44)], 8, v)
    sparkle(p, v, (70, 30), 26, 0.25)
    for (x0, y0) in ((10, 50), (18, 34), (34, 22)):
        p.stroke([(x0, y0), (x0 + 10, y0 - 10)], 4, v)


def comet(p, v=255):  # skill speed: a flying orb
    p.circle((66, 34), 18, v)
    for (x0, y0, x1, y1, w) in ((52, 52, 14, 90, 9), (44, 38, 10, 62, 6), (64, 56, 40, 92, 6)):
        p.stroke([(x0, y0), (x1, y1)], w, v)


def double_arrow(p, v=255, vertical=False):  # skill width / length
    if vertical:
        p.push(0, 0, 1, 90)
    p.stroke([(18, 50), (82, 50)], 8, v, caps=False)
    p.poly([(4, 50), (24, 34), (24, 66)], v)
    p.poly([(96, 50), (76, 34), (76, 66)], v)
    if vertical:
        p.pop()


def target(p, v=255):  # range: a target far away and a dotted path to it
    p.ring((64, 36), 26, 7, v)
    p.circle((64, 36), 9, v)
    for i in range(3):
        x, y = 12 + i * 10, 88 - i * 10
        p.circle((x, y), 4.2, v)


def radius(p, v=255):  # skill radius
    p.ring((50, 50), 38, 7, v)
    p.circle((50, 50), 8, v)
    p.stroke([(50, 50), (84, 34)], 5, v)


def expand(p, v=255):  # model size: arrows out of a body
    p.rect(36, 36, 64, 64, v)
    for a in (45, 135, 225, 315):
        p.push(0, 0, 1, a)
        p.stroke([(50, 30), (50, 14)], 6, v, caps=False)
        p.poly([(50, 2), (39, 16), (61, 16)], v)
        p.pop()


def weight(p, v=255):  # strength: a heavy kettlebell
    p.ring((50, 26), 14, 8, v)
    p.circle((50, 62), 30, v)
    p.rect(30, 84, 70, 92, v)


def feather(p, v=255):  # agility
    left = bez((80, 8), (30, 20), (22, 76))
    right = bez((22, 76), (70, 66), (80, 8))
    p.poly(left + right[1:], v)
    if v:
        p.stroke(bez((76, 12), (46, 40), (24, 78)), 3, 0)
        for t in (0.35, 0.55, 0.75):
            x, y = 76 - 52 * t, 12 + 66 * t
            p.stroke([(x, y), (x + 14, y + 4)], 2.2, 0)
    p.stroke([(24, 76), (12, 94)], 4.5, v)


def book(p, v=255):  # intelligence
    p.poly([(6, 22), (46, 18), (50, 24), (50, 86), (46, 82), (6, 84)], v)
    p.poly([(94, 22), (54, 18), (50, 24), (50, 86), (54, 82), (94, 84)], v)
    if v:
        p.stroke([(50, 24), (50, 86)], 3, 0)
        for y in (36, 48, 60):
            p.stroke([(14, y), (40, y - 2)], 2.6, 0)
            p.stroke([(60, y - 2), (86, y)], 2.6, 0)


def eye(p, v=255, rays=False):  # sight
    up = bez((4, 50), (50, 8), (96, 50))
    down = bez((96, 50), (50, 92), (4, 50))
    p.poly(up + down[1:], v)
    if v:
        p.circle((50, 50), 17, 0)
        p.circle((50, 50), 10, 255)
        p.circle((44, 45), 3.5, 0)
    if rays:
        for a in (-150, -120, -90, -60, -30):
            r0, r1 = 34, 46
            ca, sa = math.cos(math.radians(a)), math.sin(math.radians(a))
            p.stroke([(50 + r0 * ca, 50 + r0 * sa * 0.9 - 6), (50 + r1 * ca, 50 + r1 * sa * 0.9 - 6)], 4, v)


def hammer(p, v=255):  # bash
    p.push(0, 0, 1, -35)
    p.rect(20, 10, 80, 38, v)
    p.rect(44.5, 38, 55.5, 94, v)
    if v:
        p.stroke([(26, 18), (26, 30)], 3, 0)
        p.stroke([(74, 18), (74, 30)], 3, 0)
    p.pop()


def bullseye(p, v=255):  # true strike: an arrow in the middle of a target
    p.ring((44, 56), 34, 7, v)
    p.ring((44, 56), 18, 7, v)
    p.circle((44, 56), 6, v)
    if v:
        p.stroke([(44, 56), (90, 10)], 12, 0)
    p.stroke([(44, 56), (82, 18)], 5, v)
    p.poly([(78, 6), (96, 4), (94, 22), (86, 22), (78, 14)], v)


def die(p, v=255):  # effect chance
    p.push(0, 0, 1, 12)
    p.poly([(14, 22), (22, 14), (78, 14), (86, 22), (86, 78), (78, 86), (22, 86), (14, 78)], v)
    if v:
        for c in ((32, 32), (68, 32), (50, 50), (32, 68), (68, 68)):
            p.circle(c, 7, 0)
    p.pop()


def chevrons(p, v=255):  # buff power: ranks up
    for y in (14, 40, 66):
        p.stroke([(14, y + 22), (50, y), (86, y + 22)], 11, v)


def speaker(p, v=255):  # quiet: a sound with a slash
    p.poly([(8, 38), (26, 38), (48, 18), (48, 82), (26, 62), (8, 62)], v)
    p.arc((48, 50), 18, -50, 50, 6, v)
    p.arc((48, 50), 32, -50, 50, 6, v)
    if v:
        p.stroke([(10, 92), (92, 10)], 16, 0)
    p.stroke([(14, 88), (88, 14)], 7, v)


def flame(p, v=255, c=(50, 50), s=1.0):  # fire / burning
    p.push(c[0] - 50, c[1] - 50, s)
    outer = bez((50, 96), (8, 90), (22, 52)) + bez((22, 52), (30, 34), (36, 42))[1:] + bez((36, 42), (38, 16), (56, 4))[1:] + \
        bez((56, 4), (54, 26), (70, 36))[1:] + bez((70, 36), (74, 26), (72, 18))[1:] + bez((72, 18), (98, 52), (82, 80))[1:] + bez((82, 80), (72, 96), (50, 96))[1:]
    p.poly(outer, v)
    if v:
        inner = bez((50, 90), (30, 86), (36, 64)) + bez((36, 64), (44, 56), (50, 40))[1:] + bez((50, 40), (68, 62), (64, 78))[1:] + bez((64, 78), (60, 90), (50, 90))[1:]
        p.poly(inner, 0)
    p.pop()


def mountain(p, v=255):  # earth
    p.poly([(4, 88), (36, 22), (50, 46), (62, 30), (96, 88)], v)
    if v:
        p.poly([(36, 22), (44, 38), (38, 34), (30, 40)], 0)


def wind(p, v=255):  # air
    p.stroke([(6, 30)] + bez((6, 30), (60, 30), (70, 20)) + [(70, 20)], 7, v)
    p.arc((62, 18), 10, 70, 300, 7, v)
    p.stroke(bez((6, 52), (70, 52), (84, 44)), 7, v)
    p.stroke(bez((14, 74), (56, 74), (64, 84)), 7, v)
    p.arc((56, 86), 8, -90, 150, 7, v)


def snowflake(p, v=255):  # ice
    for a in (0, 60, 120):
        p.push(0, 0, 1, a)
        p.stroke([(50, 6), (50, 94)], 8, v)
        for y in (20, 80):
            d = 1 if y < 50 else -1
            p.stroke([(38, y + 10 * d), (50, y), (62, y + 10 * d)], 6, v)
        p.pop()


def wall(p, v=255):  # walls: bricks
    p.rect(6, 22, 94, 86, v)
    if v:
        for y in (42, 64):
            p.stroke([(6, y), (94, y)], 3.5, 0, caps=False)
        for x in (36, 66):
            p.stroke([(x, 22), (x, 42)], 3.5, 0, caps=False)
            p.stroke([(x, 64), (x, 86)], 3.5, 0, caps=False)
        for x in (22, 52, 80):
            p.stroke([(x, 42), (x, 64)], 3.5, 0, caps=False)
        p.stroke([(58, 10), (50, 36), (60, 52), (48, 74), (54, 96)], 6, 0)


def crack(p, pts, w=5):
    p.stroke(pts, w, 0)


def coin_stack(p, v=255):  # gold
    for y in (70, 54, 38):
        p.ellipse((44, y + 8), 32, 11, 0, v)
        p.rect(12, y, 76, y + 8, v)
        p.ellipse((44, y), 32, 11, 0, v)
        if v:
            p.stroke(ellipse_pts((44, y + 8), 32, 11)[26:46], 2.2, 0)
    p.circle((76, 28), 18, v)
    if v:
        p.ring((76, 28), 11, 3, 0)


def star5(p, v=255, c=(50, 52), r=46):  # experience
    pts = []
    for i in range(10):
        a = math.radians(-90 + 36 * i)
        rr = r if i % 2 == 0 else r * 0.45
        pts.append((c[0] + rr * math.cos(a), c[1] + rr * math.sin(a)))
    p.poly(pts, v)


def helmet(p, v=255):  # minions
    top = bez((14, 60), (14, 8), (50, 8)) + bez((50, 8), (86, 8), (86, 60))[1:]
    p.poly(top + [(86, 92), (64, 92), (64, 66), (36, 66), (36, 92), (14, 92)], v)
    if v:
        p.rect(24, 44, 76, 54, 0)
        p.rect(46, 54, 54, 70, 0)


def buckler(p, v=255):  # shield (absorbed damage)
    p.circle((50, 50), 45, v)
    if v:
        p.ring((50, 50), 34, 4, 0)
        p.circle((50, 50), 10, 0)
        p.circle((50, 50), 6, 255)


def plus_cross(p, v=255, c=(50, 50), s=1.0):  # healing
    p.push(c[0] - 50, c[1] - 50, s)
    p.poly([(36, 6), (64, 6), (64, 36), (94, 36), (94, 64), (64, 64), (64, 94), (36, 94), (36, 64), (6, 64), (6, 36), (36, 36)], v)
    p.pop()


def spike(p, v=255):  # true damage: a diamond that nothing stops
    p.poly([(50, 4), (78, 50), (50, 96), (22, 50)], v)
    if v:
        p.poly([(50, 22), (64, 50), (50, 78), (36, 50)], 0)
        p.poly([(50, 34), (57, 50), (50, 66), (43, 50)], 255)
    p.stroke([(6, 50), (20, 50)], 6, v)
    p.stroke([(80, 50), (94, 50)], 6, v)


def bow(p, v=255):  # attack range
    p.arc((26, 50), 46, -62, 62, 8, v)
    p.stroke([(48, 10), (48, 90)], 2.6, v, caps=False)
    p.stroke([(14, 50), (84, 50)], 5, v)
    p.poly([(80, 38), (98, 50), (80, 62)], v)
    p.poly([(8, 40), (20, 50), (8, 60), (14, 50)], v)


def diamond(p, v=255):  # fallback
    p.poly([(50, 6), (94, 50), (50, 94), (6, 50)], v)
    if v:
        p.poly([(50, 26), (74, 50), (50, 74), (26, 50)], 0)


# ---------------------------------------------------------------- small marks in a corner (cut free by a gap)
def mark_pct(p, v=255):
    p.stroke([(18, 86), (82, 14)], 12, v)
    p.ring((24, 24), 14, 10, v)
    p.ring((76, 76), 14, 10, v)


def mark_up(p, v=255):
    p.poly([(50, 4), (94, 50), (66, 50), (66, 96), (34, 96), (34, 50), (6, 50)], v)


def mark_down(p, v=255):
    p.poly([(50, 96), (94, 50), (66, 50), (66, 4), (34, 4), (34, 50), (6, 50)], v)


def mark_plus(p, v=255):
    plus_cross(p, v)


def mark_slash(p, v=255):
    p.stroke([(12, 88), (88, 12)], 20, v)


def mark_ring(p, v=255):
    p.ring((50, 50), 34, 18, v)


def mark_crown(p, v=255):
    p.poly([(6, 30), (28, 52), (50, 14), (72, 52), (94, 30), (84, 86), (16, 86)], v)


def mark_clock(p, v=255):
    p.ring((50, 50), 38, 14, v)
    p.stroke([(50, 50), (50, 24)], 10, v)
    p.stroke([(50, 50), (70, 60)], 10, v)


def mark_arrow(p, v=255):  # ranged
    p.stroke([(10, 90), (70, 30)], 12, v)
    p.poly([(56, 10), (94, 6), (90, 44)], v)


def mark_circ_arrow(p, v=255):  # self / returned
    p.arc((50, 50), 34, -60, 220, 14, v, caps=False)
    p.poly([(72, 4), (96, 30), (64, 40)], v)


def mark_diamond(p, v=255):
    p.poly([(50, 4), (94, 50), (50, 96), (6, 50)], v)


def mark_ingot(p, v=255):  # metal
    p.poly([(4, 84), (22, 30), (78, 30), (96, 84)], v)


def mark_impact(p, v=255):
    burst(p, v, 6, 48, 24)


MARKS = {"pct": mark_pct, "up": mark_up, "down": mark_down, "plus": mark_plus, "slash": mark_slash, "ring": mark_ring,
         "crown": mark_crown, "clock": mark_clock, "arrow": mark_arrow, "self": mark_circ_arrow, "diamond": mark_diamond,
         "ingot": mark_ingot, "impact": mark_impact,
         "swirl": swirl, "blade": lambda p, v=255: (p.push(0, 0, 1.15, 45), sword(p, v), p.pop()), "star": sparkle,
         "chain": lambda p, v=255: (chain_link(p, (34, 66), -45, v, 22, 13, 11), chain_link(p, (66, 34), -45, v, 22, 13, 11)),
         "fist": fist, "flame": flame, "drop": drop, "rock": mountain, "snow": snowflake, "shield": lambda p, v=255: shield(p, v, False),
         "hammer": hammer, "heart": heart, "hourglass": hourglass}
CORNERS = {"br": (78, 78), "tr": (78, 22), "bl": (22, 78), "tl": (22, 22)}


def gap_then(p, fn, dx, dy, s, grow=17):
    """draw fn moved / scaled, after erasing its own silhouette grown by a few pixels (a clean gap around it)"""
    g = Pen()
    g.push(dx, dy, s)
    fn(g)
    p.img.paste(0, (0, 0), g.img.filter(ImageFilter.MaxFilter(grow)))
    p.push(dx, dy, s)
    fn(p)
    p.pop()


def mark(p, name, corner="br", size=0.40):
    cx, cy = CORNERS[corner]
    gap_then(p, MARKS[name], cx - 50, cy - 50, size)


def cut(p, fn, dx=0.0, dy=0.0, s=0.5, rot=0.0):
    """a smaller shape cut out of the middle of the base shape"""
    p.push(dx, dy, s, rot)
    fn(p, 0)
    p.pop()


# ---------------------------------------------------------------- what every stat looks like
def make(base, *marks, base_scale=1.0, shrink_for_marks=True):
    def draw(p):
        s = base_scale * (0.94 if marks and shrink_for_marks else 1.0)
        p.push(-2 if marks else 0, -2 if marks else 0, s)
        base(p)
        p.pop()
        for m in marks:
            name, corner = (m, "br") if isinstance(m, str) else m
            mark(p, name, corner)
    return draw


def heart_cut(fn, s=0.42, dy=2):
    def draw(p, v=255):
        heart(p, v)
        if v:
            cut(p, fn, 0, dy, s)
    return draw


def shield_cut(fn, s=0.42, dy=-2):
    def draw(p, v=255):
        shield(p, v, False)
        if v:
            cut(p, fn, 0, dy, s)
    return draw


def heart_slash(p, v=255):
    heart(p, v)
    if v:
        p.stroke([(14, 86), (86, 14)], 9, 0)


def heart_regen_slash(p, v=255):
    heart_cut(mark_up)(p, v)
    if v:
        p.stroke([(14, 86), (86, 14)], 9, 0)


def cracked_shield(p, v=255):
    shield(p, v, False)
    if v:
        crack(p, [(52, 4), (44, 30), (58, 46), (42, 66), (52, 96)], 6)


def cracked_drop(p, v=255):
    drop(p, v)
    if v:
        crack(p, [(52, 22), (42, 46), (58, 60), (46, 90)], 6)


def broken_heart(p, v=255):
    heart(p, v)
    if v:
        crack(p, [(50, 20), (42, 42), (58, 58), (46, 92)], 6)


def heart_shield(p, v=255):  # heal & shield power: a heart and a shield
    p.push(-14, 0, 0.84)
    heart(p, v)
    p.pop()
    gap_then(p, lambda q: shield(q, 255, False), 18, 8, 0.66, 13)


def crossed_blades(p, v=255):  # attack speed: two blades crossed + speed lines
    p.push(6, 4, 0.92, 40)
    sword(p, v)
    p.pop()
    p.push(6, 4, 0.92, -40)
    sword(p, v)
    p.pop()
    for (x0, y0) in ((2, 24), (2, 40), (2, 56)):
        p.stroke([(x0, y0), (x0 + 12, y0)], 4.5, v)


def ring_around(fn):
    def draw(p, v=255):
        p.push(0, 0, 0.62)
        fn(p, v)
        p.pop()
        p.ring((50, 50), 43, 6, v)
    return draw


def two_bursts(p, v=255):
    burst(p, v, 8, 34, 15, (36, 38))
    gap_then(p, lambda q: burst(q, 255, 8, 34, 15, (64, 64)), 0, 0, 1, 13)


def burst_bang(p, v=255):  # "very": a burst with an exclamation mark cut out
    burst(p, v)
    if v:
        p.poly([(45, 24), (55, 24), (53, 56), (47, 56)], 0)
        p.circle((50, 66), 5.5, 0)


def two_sparkles(p, v=255):  # magic power (mages)
    sparkle(p, v, (42, 56), 40, 0.22)
    sparkle(p, v, (80, 18), 17, 0.25)


def arcane(p, v=255):
    p.ring((50, 50), 42, 6, v)
    sparkle(p, v, (50, 50), 32, 0.24)


def drop_regen(p, v=255):
    drop(p, v)
    if v:
        cut(p, mark_up, 0, 10, 0.38)


def vamp_drop_ring(p, v=255):  # omnivamp: blood from everything
    p.ring((50, 50), 43, 6, v)
    drop(p, v, (50, 60), 20, 18)


STATS = {
    "health": heart,
    "attack": blade,
    "elemental_power": swirl,
    "defence": shield,
    "elemental_defence": shield_cut(lambda p, v=255: p.ring((50, 50), 30, 15, v)),
    "attack_speed": crossed_blades,
    "move_speed": boot,
    "move_speed_pct": make(boot, "pct"),
    "elemental_haste": make(hourglass, "swirl"),
    "non_elemental_haste": make(hourglass, "blade"),
    "cast_speed": wand,
    "tenacity": broken_chain,
    "lifesteal": make(fang, ("blade", "tr")),
    "omnivamp": vamp_drop_ring,
    "champion_vamp": make(fang, ("crown", "tr")),
    "crit_chance": burst,
    "crit_damage": make(burst, "up"),
    "arcane_power": arcane,
    "martial_power": fist,
    "skill_amp": make(sparkle, "up"),
    "skill_range": target,
    "skill_radius": radius,
    "spellvamp": make(fang, ("star", "tr")),
    "on_hit_damage": make(blade, ("impact", "tr")),
    "on_hit_max_hp": make(heart, "blade", ("pct", "tr")),
    "ability_power": sparkle,
    "magic_pen": make(plate_arrow, ("star", "tr")),
    "magic_pen_pct": make(plate_arrow, ("star", "tr"), "pct"),
    "strength": weight,
    "agility": feather,
    "intelligence": book,
    "hp_regen": heart_cut(mark_up),
    "mana_regen": drop_regen,
    "mana": drop,  # [U-656] max mana
    "magic_resist": shield_cut(sparkle, 0.5),
    "evasion": figure,
    "bash_chance": hammer,
    "bash_ms": make(hammer, "clock"),
    "bash_damage": make(hammer, "up"),
    "damage_block": shield_cut(lambda p, v=255: p.rect(10, 38, 90, 62, v), 0.62),
    "block_chance": make(shield_cut(lambda p, v=255: p.rect(10, 38, 90, 62, v), 0.62), "pct"),
    "true_strike": bullseye,
    "mana_break": cracked_drop,
    "heal_amp": heart_cut(mark_plus, 0.4),
    "skill_power": make(sparkle, ("blade", "br")),
    "magic_power": two_sparkles,
    "model_size": expand,
    "elemental_penetration": make(plate_arrow, ("swirl", "tr")),
    "self_heal": make(heart, "self"),
    "heal_shield_power": heart_shield,
    "buff_power": chevrons,
    "quiet": speaker,
    "lethality": dagger,
    "cc_amplify": make(chain, ("up", "tl")),
    "skill_speed": comet,
    "skill_width": double_arrow,
    "skill_length": lambda p: double_arrow(p, 255, True),
    "slow_resist": make(boot, ("shield", "tr")),
    "hp_regen_base_pct": make(heart_cut(mark_up), "pct"),
    "grievous_on_hit": heart_slash,
    "regen_cut_on_hit": heart_regen_slash,
    "shield_break": cracked_shield,
    "shield_break_on_hit": make(cracked_shield, "blade"),
    "haste": hourglass,
    "skill_evasion": make(figure, "star"),
    "elemental_evasion": make(figure, "swirl"),
    "non_elemental_skill_evasion": make(figure, "diamond"),
    "cc_evasion": make(figure, "chain"),
    "auto_evasion": make(figure, "blade"),
    "elemental_auto_evasion": make(figure, "blade", ("swirl", "tr")),
    "ranged_evasion": make(figure, "arrow"),
    "ranged_elemental_evasion": make(figure, "arrow", ("swirl", "tr")),
    "melee_evasion": make(figure, "fist"),
    "untouchable": lambda p: figure(p, 255, True),
    "effect_chance": die,
    "any_crit_chance": ring_around(burst),
    "double_crit_chance": two_bursts,
    "very_chance": burst_bang,
    "very_damage": make(burst_bang, "up"),
    "cc_crit_chance": make(burst, "chain"),
    "cc_duration_crit_chance": make(burst, "clock"),
    "cc_effect_crit_chance": make(burst, "down"),
    "cc_crit_damage": make(burst, "chain", ("up", "tr")),
    "skill_crit_chance": make(burst, "star"),
    "skill_crit_damage": make(burst, "star", ("up", "tr")),
    # [U-614] League section
    "damage_dealt": make(blade, ("down", "tr")),
    "physical_vamp": make(fang, ("fist", "tr")),
    "magic_vamp": make(fang, ("swirl", "tr")),
    "true_vamp": make(fang, ("diamond", "tr")),
    "on_hit_skills": make(blade, ("star", "tr")),
    "chain_damage": make(blade, ("chain", "tr")),
    "double_hit": make(blade, ("plus", "tr")),
    # [fin-sections] [U-317] adaptive stats (a diamond: "either"), hastes of one kind of skill, physical penetration (a fist)
    "adaptive_resource": make(drop, ("diamond", "tr")),
    "adaptive_damage": make(blade, ("diamond", "tr")),
    "adaptive_speed": make(crossed_blades, ("diamond", "tr")),
    "adaptive_penetration": make(plate_arrow, ("diamond", "tr"), "pct"),
    "adaptive_lethality": make(dagger, ("diamond", "tr")),
    "ultimate_haste": make(hourglass, "crown"),
    "basic_haste": make(hourglass, "ring"),
    "physical_pen": make(plate_arrow, ("fist", "tr"), "pct"),
    "physical_lethality": make(dagger, ("fist", "tr")),
    # [U-764] post-mitigation damage (after the defences: the shield mark): dealt %, taken %, the flat block
    "post_mitigation_pct": make(blade, ("shield", "tr"), "pct"),
    "post_mitigation_taken_pct": make(broken_heart, ("shield", "tr"), "pct"),
    "post_mitigation_block": make(buckler, ("shield", "tr"), "down"),
    # the extra numbers (kStatIconExtras)
    "resist_fire": shield_cut(flame, 0.5),
    "resist_water": shield_cut(lambda p, v=255: drop(p, v), 0.5),
    "resist_air": shield_cut(wind, 0.52),
    "resist_earth": shield_cut(mountain, 0.52),
    "wall_damage": wall,
    "wall_damage_stone": make(wall, "rock"),
    "wall_damage_ice": make(wall, "snow"),
    "wall_damage_metal": make(wall, "ingot"),
    "slow_resist_ice": make(boot, ("snow", "tr")),
    "true_sight": lambda p: eye(p, 255, True),
    "attack_range": bow,
    "gold": coin_stack,
    "experience": star5,
    "minions": helmet,
    "shield": buckler,
    "healing": plus_cross,
    "true_damage": spike,
    "damage_over_time": flame,
    "damage_taken": broken_heart,
    "mitigated": make(shield, "down"),
}


# ---------------------------------------------------------------- loadout pictures
def keystone_frame(fn):
    def draw(p):
        p.ring((50, 50), 45, 5)
        p.ring((50, 50), 37, 2.5)
        p.push(0, 0, 0.58)
        fn(p)
        p.pop()
    return draw


def surge(p, v=255):
    swirl(p, v)
    for a in (-90, 30, 150):
        p.circle((50 + 44 * math.cos(math.radians(a)), 50 + 44 * math.sin(math.radians(a))), 8, v)


def stoneheart(p, v=255):
    p.poly([(50, 92), (10, 50), (10, 28), (28, 12), (50, 26), (72, 12), (90, 28), (90, 50)], v)
    if v:
        for seg in ([(28, 12), (36, 42), (50, 26)], [(36, 42), (50, 92)], [(72, 12), (64, 42), (50, 26)], [(64, 42), (50, 92)], [(10, 50), (36, 42)], [(90, 50), (64, 42)]):
            p.stroke(seg, 3, 0)


def tailwind(p, v=255):
    wind(p, v)
    p.poly([(70, 60), (98, 76), (70, 92)], v)


def fuel_fire(p, v=255):
    flame(p, v, (50, 54), 0.78)
    p.arc((50, 54), 46, 200, 330, 7, v, caps=False)
    p.poly([(84, 14), (96, 38), (72, 36)], v)


def chi_rush(p, v=255):
    p.push(8, 0, 0.86)
    fist(p, v)
    p.pop()
    for y in (30, 50, 70):
        p.stroke([(2, y), (16, y)], 5, v)


KEYSTONES = {"ElementalSurge": surge, "Stoneheart": stoneheart, "Tailwind": tailwind, "FuelTheFire": fuel_fire, "ChiRush": chi_rush}


def hex_pts(r, c=(50, 50)):
    return [(c[0] + r * math.cos(math.radians(-90 + 60 * i)), c[1] + r * math.sin(math.radians(-90 + 60 * i))) for i in range(6)]


def tree_frame(fn, pips=0):
    """a specialisation tree (pips = 0) or one of its nodes (pips = tier + 1): the hexagon frame, the symbol inside"""
    def draw(p):
        p.poly(hex_pts(48))
        p.poly(hex_pts(42), 0)
        p.push(0, 2 if pips else 0, 0.56)
        fn(p)
        p.pop()
        for i in range(pips):
            x = 50 + (i - (pips - 1) / 2) * 11
            p.circle((x, 9), 4.2, 0)
            p.circle((x, 9), 3.2)
    return draw


def claws(p, v=255):  # Ferocity
    for dx in (-24, 0, 24):
        p.stroke(bez((40 + dx, 8), (66 + dx, 40), (52 + dx, 92)), 9, v)


def harmony(p, v=255):  # Harmony: balance
    p.circle((50, 50), 44, v)
    if v:
        half = [(50, 6)] + bez((50, 6), (24, 28), (50, 50)) + bez((50, 50), (76, 72), (50, 94)) + [(0, 94), (0, 6)]
        p.poly(half, 0)
        p.ring((50, 50), 44, 5, 255)
        p.circle((50, 28), 7, 255)
        p.circle((50, 72), 7, 0)


TREES = {"Ferocity": claws, "Resolve": lambda p, v=255: shield(p, v), "Insight": eye, "Harmony": harmony}


# ---------------------------------------------------------------- reading the game's lists
def read_stat_names():
    s = (ROOT / "src/core/stats.hpp").read_text()
    names = re.findall(r'"(\w+)"', s[s.index("kStatKeyNames[]"):s.index("static_assert(std::size(kStatKeyNames)")])
    enum_body = s[s.index("enum class StatKey"):]
    enum_body = enum_body[enum_body.index("{") + 1:enum_body.index("Count")]
    enum_body = re.sub(r"//[^\n]*", "", enum_body)
    ids = [x.strip() for x in enum_body.split(",") if x.strip()]
    h = (ROOT / "src/client/skill_text.hpp").read_text()
    extras = re.findall(r'"(\w+)"', h[h.index("kStatIconExtras[]"):h.index("enum class StatIcon")])
    if len(ids) != len(names):
        sys.exit(f"stats.hpp: {len(ids)} StatKey values but {len(names)} names")
    return names, extras, dict(zip(ids, names))


def slug(name):
    return "".join("_" if c in " -" else c.lower() for c in name if c != "'")


def read_loadout(key_of):
    s = (ROOT / "src/game/loadout/loadout.hpp").read_text()
    ks = re.findall(r'KeystoneDef\{KeystoneId::(\w+), "([^"]+)"', s)
    body = s[s.index("kDefaultSpecTrees"):s.index("// ---------------------------------------------------------------- runes")]
    trees = []
    for chunk in body.split("SpecTree{")[1:]:
        tname = re.match(r'"([^"]+)"', chunk).group(1)
        nodes = re.findall(r'\{"([^"]+)", \{StatKey::(\w+), [^,}]+(, true)?\}', chunk)
        trees.append((tname, [(n, key_of[k], i // 2, bool(pct)) for i, (n, k, pct) in enumerate(nodes)]))
    return ks, trees


def render(fn):
    p = Pen()
    fn(p)
    a = p.img.resize((OUT_PX, OUT_PX), Image.LANCZOS)
    out = Image.new("RGBA", (OUT_PX, OUT_PX), CREAM + (0,))
    out.putalpha(a)
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default=str(ROOT / "resourcepacks/default"))
    ap.add_argument("--sheet", help="also write a contact sheet of every icon (to look at them)")
    a = ap.parse_args()
    out = Path(a.out) / "icons"
    names, extras, key_of = read_stat_names()
    made = []
    for n in names + extras:
        fn = STATS.get(n)
        if fn is None:
            print(f"warning: no drawing for stat '{n}' (a plain diamond)", file=sys.stderr)
            fn = diamond
        made.append(("stats", n, render(fn)))
    for n in STATS:
        if n not in names and n not in extras:
            print(f"warning: drawing for '{n}' but no such stat", file=sys.stderr)
    ks, trees = read_loadout(key_of)
    for kid, kname in ks:
        made.append(("keystones", slug(kname), render(keystone_frame(KEYSTONES.get(kid, diamond)))))
    for tname, nodes in trees:
        made.append(("loadout", slug(tname), render(tree_frame(TREES.get(tname, diamond)))))
        for nname, key, tier, pct in nodes:
            base = STATS.get(key, diamond)
            if pct:  # "+5 % of health"
                base = make(base, "pct")
            made.append(("loadout", slug(nname), render(tree_frame(base, tier + 1))))
    seen = set()
    for folder, n, im in made:
        if (folder, n) in seen:
            continue
        seen.add((folder, n))
        (out / folder).mkdir(parents=True, exist_ok=True)
        im.save(out / folder / f"{n}.png", optimize=True)
    print(f"{len(seen)} icons in {out}")
    if a.sheet:
        cols, cell = 12, 84
        rows = (len(made) + cols - 1) // cols
        sheet = Image.new("RGBA", (cols * cell, rows * (cell + 14)), (24, 24, 34, 255))
        d = ImageDraw.Draw(sheet)
        for i, (folder, n, im) in enumerate(made):
            x, y = (i % cols) * cell, (i // cols) * (cell + 14)
            sheet.alpha_composite(im.resize((64, 64), Image.LANCZOS), (x + 10, y + 4))
            sheet.alpha_composite(im.resize((14, 14), Image.LANCZOS), (x + 2, y + 70))
            d.text((x + 18, y + 70), n[:13], fill=(170, 170, 190))
        sheet.save(a.sheet)


if __name__ == "__main__":
    main()
