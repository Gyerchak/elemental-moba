#!/usr/bin/env python3
"""[avl-polish] Yue's pictures (art/raw/champion_front|side|back/tui__yue.png) made one colour: the model is painted from all three, and
FLUX had drawn her skin lavender-blue in the front picture (a ghost's face on the 3D model), her hair pink-brown and her gown mint
green in the side picture. Skin (the face and the hands: the light pieces the outlines close off, found from seed points) → a pale warm
tone, the side picture's hair and fur → silver white, its green gown → the front picture's pale blue. The first run keeps the old pictures
in art/raw/old/champion_<view>/tui__yue.png (and starts from them: running it again gives the same pictures).

    python3 tools/art/yue_tint.py          then art_models.py tui__yue (Blender: the model and its far model)
"""
import colorsys
import shutil
from pathlib import Path

import numpy as np
from PIL import Image
from scipy import ndimage as ndi

ROOT = Path(__file__).resolve().parents[2]
RAW = ROOT / "art" / "raw"
SKIN = np.array([252.0, 229.0, 214.0])  # (a pale warm skin: the lightest pixel of the old one was this bright)
SKIN_LUM = 228.0  # (the lightness of the old skin that becomes SKIN; shades keep their ratio)
# seed points (x, y in the 768 × 1024 picture) of the skin pieces: the face (and the neck), the two hands
SEEDS = {"front": [(372, 170), (384, 228), (100, 430), (670, 430)], "side": [(339, 180)], "back": [(100, 430), (670, 430)]}


def hsv(a):
    """a: rows × columns × RGB in 0 … 1 → hue (degrees), saturation, value"""
    mx, mn = a.max(2), a.min(2)
    d = mx - mn
    sat = np.where(mx > 0, d / np.maximum(mx, 1e-6), 0.0)
    r, g, b = a[..., 0], a[..., 1], a[..., 2]
    hue = np.zeros_like(mx)
    m = d > 1e-6
    rm, gm = m & (mx == r), m & (mx == g) & ~(m & (mx == r))
    bm = m & ~rm & ~gm
    hue[rm] = ((g - b)[rm] / d[rm]) % 6
    hue[gm] = (b - r)[gm] / d[gm] + 2
    hue[bm] = (r - g)[bm] / d[bm] + 4
    return hue * 60, sat, mx


def pieces(sel, seeds):
    """the pieces of sel (opened once: no thin bridges over an outline) that hold a seed point → their mask"""
    lab, _ = ndi.label(ndi.binary_opening(sel, iterations=1))
    out = np.zeros_like(sel)
    for x, y in seeds:
        near = lab[max(0, y - 6):y + 7, max(0, x - 6):x + 7]
        near = near[near > 0]
        if len(near):
            out |= lab == np.bincount(near).argmax()
    return ndi.binary_dilation(out, iterations=1) & sel


def tint(view):
    pic = RAW / f"champion_{view}" / "tui__yue.png"
    old = RAW / "old" / f"champion_{view}" / "tui__yue.png"
    if not old.exists():
        old.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy(pic, old)
    a = np.asarray(Image.open(old).convert("RGB")).astype(float) / 255
    hue, sat, val = hsv(a)
    lum = a.mean(axis=2) * 255
    out = a.copy()
    if view == "front":  # the lavender skin (bluish, light, not the saturated eyes)
        skin = pieces((sat > 0.05) & (sat < 0.18) & (val > 0.78) & (a[..., 2] >= a[..., 0]), SEEDS["front"])
    elif view == "side":  # the warm skin: the face; the rest of what is warm (hair, fur) goes silver
        skin = pieces(((hue < 40) | (hue > 330)) & (sat > 0.03) & (sat < 0.3) & (val > 0.62), SEEDS["side"])
        warm = ((hue < 60) | (hue > 330)) & (sat > 0.1) & ~skin
        grey = np.interp(lum, [0, 60, 90, 250], [0, 60, 150, 245])  # (the outlines stay dark; shades kept: 90 → 150 … 250 → 245)
        silver = np.stack([grey * 0.97, grey * 0.98, grey * 1.03], axis=2) / 255
        out[warm] = np.clip(silver[warm], 0, 1)
        green = (hue > 40) & (hue < 185) & (sat > 0.04) & ~warm & ~skin  # the mint gown, its shades and trim: hue 146 → 199, the front picture's pale blue
        h, s, v = hue[green] / 360, sat[green], val[green]
        out[green] = np.array([colorsys.hsv_to_rgb(0.553, min(1.0, 0.95 * si), vi) for si, vi in zip(s, v)])
    else:  # back: the hands (lavender like the front's)
        skin = pieces((sat > 0.05) & (sat < 0.18) & (val > 0.78) & (a[..., 2] >= a[..., 0]), SEEDS["back"])
    if skin.any():
        warm_skin = np.clip(SKIN[None, :] * (lum[skin][:, None] / SKIN_LUM), 0, 255) / 255
        out[skin] = warm_skin
    Image.fromarray((out * 255 + 0.5).astype(np.uint8)).save(pic)
    print(view, "skin cells", int(skin.sum()))


def main():
    for view in ("front", "side", "back"):
        tint(view)


if __name__ == "__main__":
    main()
