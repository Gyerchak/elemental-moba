#!/usr/bin/env python3
"""Generate the seamless materials of Crescent Hollow. No reference images are needed."""
from pathlib import Path
import argparse

import numpy as np
from PIL import Image, ImageDraw

from place_textures import ROOT, S, fbm, noise, cells_edges


Y, X = (np.indices((S, S)) + 0.5) / S
grain = fbm(172, 12, 5) - .5
moss = fbm(41, 5, 6)
flecks = noise(223, 138) - .5
warp = (noise(12, 182) - .5) * .007 + grain * .006


def fade(x):
    a = np.clip(x, 0, 1)
    return a * a * (3 - 2 * a)


def dye(a, b, weight):
    a, b = np.asarray(a), np.asarray(b)
    return a + (b - a) * fade(weight)[..., None]


def strokes(canvas, count, palette, seed):
    """Broken brush marks and split leaves. Wrap marks that straddle a seam."""
    rng = np.random.default_rng(seed)
    im = Image.fromarray(canvas.clip(0, 255).astype('uint8'))
    brush = ImageDraw.Draw(im, 'RGBA')
    for _ in range(count):
        x, y = rng.integers(0, S, 2)
        angle = rng.normal(.9 + 2.4 * grain[y, x], .52)
        u, v = np.cos(angle), np.sin(angle)
        length = rng.uniform(2, 10)
        colour = palette[rng.integers(len(palette))]
        for i in ([0, S] if x < 12 else [0, -S] if x > S - 12 else [0]):
            for j in ([0, S] if y < 12 else [0, -S] if y > S - 12 else [0]):
                a, b = x + i, y + j
                brush.polygon([(a, b), (a + length*u, b - length*v),
                               (a + length*.55*u + 1.8*v, b - length*.55*v + 1.8*u)], colour)
    return im


def paving(court):
    """Offset slate flags with clipped corners, bronze borders and worn mortar."""
    n = 6 if court else 8
    y = (Y - warp) * n
    row = np.floor(y)
    x = (X + warp) * n + (0 if court else .5 * (row % 2))
    a, b = abs(x % 1 - .5), abs(y % 1 - .5)
    edge = np.minimum(.5 - np.maximum(a, b), (.89 - a - b) * .707)
    blocks = np.random.default_rng(42).uniform(-12, 12, (n, n))[row.astype(int) % n, np.floor(x).astype(int) % n]
    slate = dye([61, 64, 94], [134, 154, 171], .21 + .6*moss + grain)
    slate += (blocks + 12 * flecks + 35 * grain)[..., None]
    # Highlight the upper lips of the slabs to make the winding road readable at a distance.
    lip = np.clip(1 - abs(edge - .041) / .025, 0, 1)
    slate += (lip * np.where(y % 1 < .5, 29, -17))[..., None]
    joint = dye([25, 30, 48], [45, 93, 82], moss + grain)
    stone = dye(joint, slate, (edge - .009) / .021)
    if court:
        # A four-pointed brass star at the intersection of court stones.
        star = np.sqrt(.5 - a) + np.sqrt(.5 - b)
        stone = dye(stone, [206, 164, 94], (.55 - star) / .20)
    else:
        trim = abs(abs((y / 4) % 1 - .5) - .45)
        stone = dye(stone, [185, 157, 114], (1 - trim * 126) * (.8 + grain))
    return dye(stone, [54, 105, 88], (moss - .615) * 5 - 2 * edge)


def moonstone():
    # The ground UV origin repeats approximately every 25.56 cells at paint=56.
    # The plaza and both altar platforms land at the tile seam.
    x, y = (X + .5) % 1 - .5, (Y + .5) % 1 - .5
    r, a = np.hypot(x, y), np.arctan2(y, x)
    panel = np.cos(12 * a)
    stone = dye([65, 77, 116], [143, 191, 197], moss + grain*.4 + .05*panel)
    stone = dye(stone, [34, 52, 86], (r - .265) * 24)
    stone = dye(stone, [43, 74, 108], (.026 - abs(np.sin(a*6))) * 70 * fade((r-.156)*18))
    for radius, thickness in [(.15, .005), (.169, .0025), (.25, .003), (.266, .006), (.344, .004)]:
        stone = dye(stone, [236, 197, 119], (thickness - abs(r - radius)) * S)
    gem = abs(r - .212) + .13 * abs(np.sin(6*a))
    stone = dye(stone, [36, 76, 100], (.038 - gem) * S)
    stone = dye(stone, [135, 233, 217], (.023 - gem) * S)
    crescent = np.minimum(.116 - r, np.hypot(x - .041, y + .045) - .106)
    stone = dye(stone, [255, 229, 164], crescent * S)
    return stone + (grain * 33 + flecks * 11)[..., None]


def main(output):
    output.mkdir(parents=True, exist_ok=True)
    d1, d2 = cells_edges(81, 103)
    pebble = fade((d2 - d1) / 5)
    trail = dye([50, 46, 65], [125, 108, 108], moss + grain)
    trail += (pebble * 15 + flecks * 15)[..., None]
    grass = dye([28, 54, 63], [64, 143, 113], moss + .66 * grain)
    path = dye(trail, grass, (moss - .54) * 3)
    water = dye([29, 86, 118], [72, 179, 176], fbm(2, 5, 4))
    water += (fade((d1 - d2 + 5) / 6) * (12 + 19*moss))[..., None]
    leaves = [(162, 206, 140, 102), (15, 58, 61, 105), (94, 182, 136, 115)]
    litter = [(213, 127, 66, 126), (154, 113, 93, 124), (40, 45, 66, 128)]
    tiles = {
        "stone_road": paving(False), "structure_stone": paving(True), "glacier": moonstone(),
        "shallow_water": water, "grass": strokes(grass, 4700, leaves, 170),
        "dirt": strokes(trail, 530, litter, 14), "forest_path": strokes(path, 780, litter, 38),
        "mud": dye([42, 42, 64], [96, 93, 103], moss + grain + .073 * pebble),
    }
    for name, tile in tiles.items():
        if not isinstance(tile, Image.Image):
            tile = Image.fromarray(tile.clip(0, 255).astype('uint8'))
        tile.save(output / (name + ".png"), optimize=True)
    print(f"Generated {len(tiles)} tiles at {S} × {S}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", nargs="?", type=Path, default=ROOT / "resourcepacks/map_crescent_hollow/textures")
    main(parser.parse_args().output)
