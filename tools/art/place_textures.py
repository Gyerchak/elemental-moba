#!/usr/bin/env python3
"""[U-638] The ground textures of the map's places, drawn by numbers when ComfyUI is not running (tools/art/hq_art.py has
the same names in TEX: with ComfyUI its pictures replace these): a swamp's murky water and a volcano's cooled black rock.
Seamless 512 × 512 tiles like every texture of the pack.

    python3 tools/art/place_textures.py [out folder]      (default: resourcepacks/default/textures)
"""
import sys
from pathlib import Path

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
S = 512


def noise(cells, seed):
    """Smooth value noise that wraps round (cells × cells lattice over the tile), 0 … 1."""
    g = np.random.default_rng(seed).random((cells, cells))
    t = np.arange(S) * cells / S
    i0 = np.floor(t).astype(int) % cells
    i1 = (i0 + 1) % cells
    f = t - np.floor(t)
    f = f * f * (3 - 2 * f)
    a = g[i0][:, i0] * (1 - f)[None, :] + g[i0][:, i1] * f[None, :]
    b = g[i1][:, i0] * (1 - f)[None, :] + g[i1][:, i1] * f[None, :]
    return a * (1 - f)[:, None] + b * f[:, None]


def fbm(seed, base=4, octaves=5):
    out, amp, tot = np.zeros((S, S)), 1.0, 0.0
    for o in range(octaves):
        out += amp * noise(base * 2 ** o, seed + o)
        tot += amp
        amp *= 0.5
    return out / tot


def cells_edges(n, seed):
    """Wrapped Voronoi: distance to the nearest point and to the second nearest (cracks where they are close)."""
    pts = np.random.default_rng(seed).random((n, 2)) * S
    y, x = np.mgrid[0:S, 0:S]
    d1 = np.full((S, S), 1e9)
    d2 = np.full((S, S), 1e9)
    for px, py in pts:
        dx = np.abs(x - px)
        dy = np.abs(y - py)
        d = np.hypot(np.minimum(dx, S - dx), np.minimum(dy, S - dy))
        d2 = np.where(d < d1, d1, np.minimum(d2, d))
        d1 = np.minimum(d1, d)
    return d1, d2


def mix(a, b, t):
    return a + (b - a) * t[..., None]


def swamp_water():
    """Murky shallow water: dark olive-brown, silt clouds, floating duckweed in drifts, a few leaves, soft glints."""
    silt = fbm(11, 3)
    deep = np.array([46, 58, 40], float)
    light = np.array([96, 104, 64], float)
    img = mix(deep, light, np.clip((silt - 0.3) * 1.6, 0, 1))
    weed = fbm(21, 6, 4)
    speck = noise(128, 31)
    duck = (weed > 0.6) & (speck > 0.5)  # duckweed: small green spots, in drifts
    img = np.where(duck[..., None], mix(np.array([72, 98, 42], float), np.array([108, 134, 58], float), speck), img)
    leaves = (noise(24, 41) > 0.86) & (weed < 0.45)  # a few dead leaves
    img = np.where(leaves[..., None], np.array([92, 72, 42], float), img)
    glint = np.clip((fbm(51, 16, 2) - 0.68) * 4, 0, 1) * (1 - duck)  # soft glints of the sky
    img = mix(img, np.array([150, 160, 136], float), glint * 0.35)
    return img


def basalt():
    """Cooled black lava rock: dark grey plates with fine pores, cracks between them, a little glassy shine."""
    d1, d2 = cells_edges(46, 61)
    crack = np.clip(1 - (d2 - d1) / 3.5, 0, 1)
    plates = fbm(71, 4)
    pores = noise(160, 81)
    base = mix(np.array([30, 28, 30], float), np.array([78, 74, 74], float), np.clip(plates * 1.2 - 0.15, 0, 1))
    base = mix(base, np.array([18, 16, 18], float), np.clip((pores - 0.7) * 3, 0, 1))
    shine = np.clip((fbm(91, 8, 3) - 0.6) * 3, 0, 1) * np.clip(d1 / 30, 0, 1)
    base = mix(base, np.array([120, 116, 118], float), shine * 0.25)
    return mix(base, np.array([10, 8, 10], float), crack * 0.9)


def main():
    out = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / "resourcepacks" / "default" / "textures"
    out.mkdir(parents=True, exist_ok=True)
    for name, make in (("swamp_water", swamp_water), ("basalt", basalt)):
        Image.fromarray(np.clip(make(), 0, 255).astype(np.uint8), "RGB").save(out / f"{name}.png", optimize=True)
        print(out / f"{name}.png")


if __name__ == "__main__":
    main()
