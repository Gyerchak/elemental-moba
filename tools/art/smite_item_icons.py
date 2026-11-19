#!/usr/bin/env python3
"""[U-657] Procedural 96 x 96 icons for the Smite items (src/core/items_smite.hpp), in the stat-icon style: a dark tile, a
coloured rim by kind of item, a cream silhouette (blade, orb, shield, heart, boot, flask, relic star), small pips for the tier,
a gold corner for the Smite version. Items that already have an icon are left alone (--force redraws).

    python3 tools/art/smite_item_icons.py [--force] [--header src/core/items_fin.hpp]
"""
import math, re, sys
from pathlib import Path
from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "resourcepacks/default/icons/items"
CREAM, DARK = (240, 230, 210), (28, 24, 22)
KINDS = {"attack": (225, 120, 60), "magic": (160, 100, 235), "defence": (90, 175, 100), "edef": (80, 150, 225), "health": (215, 80, 90),
         "speed": (230, 215, 110), "relic": (240, 195, 90), "potion": (80, 200, 190), "plain": (170, 165, 150)}
S = 4
N = 96 * S


def slug(name):
    return "".join("_" if c in " -" else c.lower() for c in name if c != "'")


def names():
    # [fin-sections] --header <file>: another item header in the same style (src/core/items_fin.hpp)
    h = sys.argv[sys.argv.index("--header") + 1] if "--header" in sys.argv else "src/core/items_smite.hpp"
    t = (ROOT / h).read_text()
    return [(m.group(1), m.group(2)) for m in re.finditer(r'ItemDef\{\.name = "([^"]+)"(.*)', t)]


def kind_of(line):
    if "ItemActive::Use" in line: return "potion"  # (the Smite set's Use items are its potions / elixirs)
    if "ItemActive::" in line: return "relic"
    if "Boots" in line or "move_speed =" in line and "attack =" not in line and "elemental_power" not in line: return "speed"
    for key, k in ((".attack =", "attack"), (".attack_speed =", "attack"), (".elemental_power =", "magic"), (".defence =", "defence"),
                   (".elemental_defence =", "edef"), (".health =", "health")):
        if key in line: return k
    return "plain"


def P(pts): return [(x * N / 100, y * N / 100) for x, y in pts]


def glyph(d, k, seed):
    v = seed % 3
    if k == "attack":
        if v == 0: d.polygon(P([(50, 12), (58, 24), (56, 62), (62, 66), (62, 72), (54, 72), (54, 86), (46, 86), (46, 72), (38, 72), (38, 66), (44, 62), (42, 24)]), fill=CREAM)
        elif v == 1: d.polygon(P([(22, 82), (30, 86), (72, 30), (80, 14), (66, 22), (24, 72)]), fill=CREAM)
        else: d.polygon(P([(50, 14), (80, 34), (74, 64), (50, 84), (26, 64), (20, 34)]), fill=CREAM)
    elif k == "magic":
        d.ellipse([c * N / 100 for c in (24, 24, 76, 76)], fill=CREAM)
        d.ellipse([c * N / 100 for c in (38, 34, 52, 48)], fill=DARK)
        if v: d.polygon(P([(50, 6), (54, 18), (46, 18)]), fill=CREAM)
    elif k in ("defence", "edef"):
        d.polygon(P([(50, 10), (82, 22), (80, 52), (50, 88), (20, 52), (18, 22)]), fill=CREAM)
        d.polygon(P([(50, 24), (68, 31), (67, 50), (50, 72), (33, 50), (32, 31)]), fill=DARK)
        if k == "edef": d.ellipse([c * N / 100 for c in (43, 40, 57, 54)], fill=CREAM)
    elif k == "health":
        d.ellipse([c * N / 100 for c in (18, 22, 52, 56)], fill=CREAM), d.ellipse([c * N / 100 for c in (48, 22, 82, 56)], fill=CREAM)
        d.polygon(P([(20, 46), (80, 46), (50, 84)]), fill=CREAM)
    elif k == "speed":
        d.polygon(P([(30, 18), (52, 18), (52, 52), (80, 62), (82, 78), (28, 78)]), fill=CREAM)
        d.rectangle([c * N / 100 for c in (24, 78, 84, 84)], fill=CREAM)
    elif k == "relic":
        pts = [(50 + (38 if i % 2 == 0 else 16) * math.sin(i * math.pi / 5), 50 - (38 if i % 2 == 0 else 16) * math.cos(i * math.pi / 5)) for i in range(10)]
        d.polygon(P(pts), fill=CREAM)
        d.ellipse([c * N / 100 for c in (42, 42, 58, 58)], fill=DARK)
    elif k == "potion":
        d.polygon(P([(42, 14), (58, 14), (58, 34), (76, 70), (72, 84), (28, 84), (24, 70), (42, 34)]), fill=CREAM)
        d.polygon(P([(36, 58), (64, 58), (72, 72), (70, 80), (30, 80), (28, 72)]), fill=DARK)
    else:
        d.ellipse([c * N / 100 for c in (22, 22, 78, 78)], outline=CREAM, width=int(7 * S))


def main():
    force = "--force" in sys.argv
    OUT.mkdir(parents=True, exist_ok=True)
    made = 0
    for i, (name, line) in enumerate(names()):
        path = OUT / f"{slug(name)}.png"
        if path.exists() and not force: continue
        k = kind_of(line)
        im = Image.new("RGBA", (N, N), (0, 0, 0, 0))
        d = ImageDraw.Draw(im)
        d.rounded_rectangle([0, 0, N - 1, N - 1], 16 * S, fill=DARK, outline=KINDS[k], width=5 * S)
        glyph(d, k, sum(map(ord, name)))
        parts = re.search(r"\.from = \{([^}]*)\}", line)  # pips: 1 basic, 2 made of parts, 3 a top item (one only)
        for j in range(3 if parts and "BuyLimit::One" in line else 2 if parts else 1):
            d.ellipse([(12 + j * 9) * S, 80 * S, (18 + j * 9) * S, 86 * S], fill=KINDS[k])
        if "(Smite" in name or "ItemActive" in line or "stack" in line:
            d.polygon(P([(70, 8), (88, 8), (88, 26)]), fill=KINDS["relic"])
        im.resize((96, 96), Image.LANCZOS).save(path)
        made += 1
    print("icons made:", made)


if __name__ == "__main__":
    main()
