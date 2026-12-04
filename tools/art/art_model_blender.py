"""[U-504][U-667] A full-body picture → a real 3D model (.glb) for the game (run INSIDE Blender, called by tools/art/art_models.py and
tools/art/model_from_file.py).

    blender -b --factory-startup -P tools/art/art_model_blender.py -- job.json

glb_main: the front picture (job "picture") is cut out (flood fill of the plain background) and its silhouette becomes a closed body:
its depth row by row from a SIDE picture (without one: inflated, the thickness from the distance to the edge), its back and sides
painted from the BACK / SIDE pictures (job "back", "side": tools/art/views_art.py; without them the front picture paints it all round),
baked into one atlas; a skeleton found in the silhouette (root, hips, spine, chest, neck, head, upperarm / forearm / hand and thigh /
shin / foot on each side: _R = the body's right; armR / armL = the fists, no skin); skin weights; every animation of GLB_SECONDS as an
action (the [U-558] casting style of job "style" as cast / attack) → job "glb"; job "lod": the same body on about LOD_TRIS triangles
(the far model). Job "kind" quad: an animal from its side picture (quad_main).
"""
import json
import math
import os
import sys

import bpy
import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))


def load_picture(path):
    img = bpy.data.images.load(path)
    w, h = img.size
    px = np.empty(w * h * 4, dtype=np.float32)
    img.pixels.foreach_get(px)
    return img, px.reshape(h, w, 4)[::-1]  # row 0 = the top of the picture


def silhouette(px, gw, ground=False):
    """the figure on a grid gw wide: flood fill from the border through background-like pixels, largest piece kept. [avl-art]
    ground (an animal standing on four legs): a light grey shadow drawn on the ground under it is background too (the shadow joined
    the paws: the gap under the belly was shut in and taken for body, a slab down to the ground). (A gap still shut in stays body:
    white fur drawn as flat as the background must not become a hole.)"""
    h, w = px.shape[:2]
    gh = int(gw * h / w)
    ys = (np.arange(gh) + 0.5) * h / gh
    xs = (np.arange(gw) + 0.5) * w / gw
    g = px[ys.astype(int)][:, xs.astype(int), :3]
    if px.shape[2] == 4 and px[..., 3].min() < 0.5:  # a picture with real transparency
        fg = px[ys.astype(int)][:, xs.astype(int), 3] > 0.5
    else:
        bg_col = np.median(np.concatenate([g[0], g[-1], g[:, 0], g[:, -1]]), axis=0)
        # [U-719] a cell is background only when ALL its pixels are: one sample per cell stepped over the thin ink outline of white
        # hair, a white beard or a white robe hem, and the fill ran into them (Bumi's and Pakku's heads)
        far = (np.abs(px[..., :3] - bg_col).max(axis=2) >= 0.10).astype(np.int32)
        r0, c0 = (np.arange(gh) * h / gh).astype(int), (np.arange(gw) * w / gw).astype(int)
        near = np.add.reduceat(np.add.reduceat(far, r0, axis=0), c0, axis=1) == 0
        if ground:  # [avl-art] the shadow: in the lowest 20 % of the figure, cells of light grey (no ink, no colour) and background
            rows = np.nonzero(far.any(axis=1))[0]
            rgb = px[..., :3]
            grey = (far > 0) & (rgb.max(axis=2) - rgb.min(axis=2) < 0.10) & (rgb.max(axis=2) > 0.55)
            solid = np.add.reduceat(np.add.reduceat((far > 0) & ~grey, r0, axis=0), c0, axis=1)
            cell_px = np.add.reduceat(np.add.reduceat(np.ones((h, w), np.int32), r0, axis=0), c0, axis=1)
            band = (r0 >= rows[-1] - 0.20 * (rows[-1] - rows[0]))[:, None]
            near = near | (band & (solid <= 0.03 * cell_px))
        seen = np.zeros((gh, gw), bool)
        stack = [(y, x) for y in range(gh) for x in (0, gw - 1) if near[y, x]] + [(y, x) for x in range(gw) for y in (0, gh - 1) if near[y, x]]
        while stack:
            y, x = stack.pop()
            if seen[y, x] or not near[y, x]:
                continue
            seen[y, x] = True
            for a, b in ((y + 1, x), (y - 1, x), (y, x + 1), (y, x - 1)):
                if 0 <= a < gh and 0 <= b < gw and not seen[a, b]:
                    stack.append((a, b))
        fg = ~seen
        if ground:  # [avl-art] a gap shut in low down (between two legs, a leg and the tail) of the background's OWN white is a hole
            pure = np.add.reduceat(np.add.reduceat((np.abs(px[..., :3] - bg_col).max(axis=2) >= 0.03).astype(np.int32), r0, axis=0),
                                   c0, axis=1) == 0  # (white fur is a shade off it: Geet's 0.93 blue, Ruhi's cream chest)
            low = (r0 >= rows[0] + 0.45 * (rows[-1] - rows[0]))[:, None]
            lab, sizes = labels(fg & pure & low)
            for i in np.nonzero(sizes >= 3)[0]:
                fg[lab == i] = False
    return silhouette_piece(fg)


def labels(fg):
    """the connected pieces of a mask (4-neighbours): a label per cell (0 = outside) and each label's size"""
    gh, gw = fg.shape
    label = np.zeros((gh, gw), int)
    sizes = [0]
    for y0, x0 in zip(*np.nonzero(fg)):
        if label[y0, x0]:
            continue
        cur = len(sizes)
        n = 0
        stack = [(y0, x0)]
        label[y0, x0] = cur
        while stack:
            y, x = stack.pop()
            n += 1
            for a, b in ((y + 1, x), (y - 1, x), (y, x + 1), (y, x - 1)):
                if 0 <= a < gh and 0 <= b < gw and fg[a, b] and not label[a, b]:
                    label[a, b] = cur
                    stack.append((a, b))
        sizes.append(n)
    return label, np.array(sizes)


def silhouette_piece(fg):
    """the largest connected piece of a figure mask (drops a signature in a corner)"""
    label, sizes = labels(fg)
    return label == int(np.argmax(sizes)) if len(sizes) > 1 else fg


def distance(mask):
    """chamfer distance to the outside, in grid cells"""
    h, w = mask.shape
    d = np.where(mask, 1e6, 0.0)
    for y in range(h):
        for x in range(w):
            if d[y, x]:
                up = d[y - 1, x] + 1 if y else 1
                left = d[y, x - 1] + 1 if x else 1
                d[y, x] = min(d[y, x], up, left)
    for y in range(h - 1, -1, -1):
        for x in range(w - 1, -1, -1):
            if d[y, x]:
                down = d[y + 1, x] + 1 if y < h - 1 else 1
                right = d[y, x + 1] + 1 if x < w - 1 else 1
                d[y, x] = min(d[y, x], down, right)
    return d


def bleed(img, px, mask, rounds=14, erode=0, erode_rows=None):
    """the background colour must never reach the texture: outside the figure, repeat the nearest figure colours. [avl-art] erode
    (pixels) in the grid rows erode_rows: the figure's edge there is dropped first and grown back from inside (an animal's legs:
    their fronts are painted from the side picture near the drawn outline, and its black ink and grey edge, grown into the gap
    between two legs, were black, grey and white rings)"""
    h, w = px.shape[:2]
    gh, gw = mask.shape
    # a little inside the silhouette too: its edge pixels are mixed with the background
    m = mask[(np.arange(h) * gh // h)][:, (np.arange(w) * gw // w)].copy()
    white = px[..., :3].min(axis=2) > 0.9
    # [avl-art] and the background's white inside the outline's grid cells, pixel by pixel from outside (a cell is ~7 pixels: the
    # white round an animal's leg and between its claws stayed, and the leg's front, painted from that edge, was white streaks)
    out = ~m
    for _ in range(max(4, 2 * h // gh)):
        near = np.roll(out, 1, 0) | np.roll(out, -1, 0) | np.roll(out, 1, 1) | np.roll(out, -1, 1)
        out = out | (white & near)
    m &= ~out
    m &= ~white | np.roll(m, 3, 0) & np.roll(m, -3, 0) & np.roll(m, 3, 1) & np.roll(m, -3, 1)
    if erode:
        e = m.copy()
        for _ in range(erode):
            e &= np.roll(e, 1, 0) & np.roll(e, -1, 0) & np.roll(e, 1, 1) & np.roll(e, -1, 1)
        m = np.where(erode_rows[(np.arange(h) * gh // h)][:, None], e, m)
    c = px[..., :3].copy()
    c[~m] = 0
    for _ in range(rounds):
        n = np.zeros_like(c)
        k = np.zeros((h, w), np.float32)
        for dy, dx in ((1, 0), (-1, 0), (0, 1), (0, -1), (2, 0), (-2, 0), (0, 2), (0, -2)):
            ok = np.roll(np.roll(m, dy, 0), dx, 1)
            n += np.roll(np.roll(c, dy, 0), dx, 1) * ok[..., None]
            k += ok
        grow = ~m & (k > 0)
        c[grow] = (n[grow] / k[grow][..., None])
        m = m | grow
    out = np.concatenate([c, np.ones((h, w, 1), np.float32)], axis=2)[::-1]
    img.pixels.foreach_set(out.reshape(-1))
    img.update()


def smooth(e0, e1, v):
    t = np.clip((v - e0) / (e1 - e0), 0, 1)
    return t * t * (3 - 2 * t)


# [U-719] a CHILD's body (job "child": the Avatar Legends pack's Aang, Toph): a bigger head and a shorter torso — the neck is looked for
# lower, every torso / leg mark of an adult (as a part of the height) is TORSO times as high, the arm reaches REACH of the height
NECK, TORSO, REACH = (0.80, 0.90, 0.84), 1.0, 0.42
CHILD_NECK, CHILD_TORSO, CHILD_REACH = (0.72, 0.86, 0.78), 0.93, 0.40


# [U-558] three key poses per style (degrees; from the reference videos, work notes fx-spec.md M2): K0 gather, K1 release, K2 hold.
# arms: (ax, out) — ax negative = forward / up, out = away from the body; legs: ax; spine: forward bend (negative) and waist twist;
# spin: the whole body; dz: up / down in fractions of the height
STYLE_KEYS = {
    # (the back arm opens 40° / 50°, not 60° / 80°: on wide sleeves and robes a bigger swing turns the sleeve into a wing)
    "Water": [((-25, -15), (-25, -15), 10, -10, 0, 25, 0, -0.03), ((-95, 15), (25, 40), 20, -30, -8, -20, 0, -0.05), ((-75, 35), (-10, 50), 14, -21, -4, -10, 0, -0.03)],
    "Earth": [((30, 0), (30, 0), -60, 0, 6, 0, 0, 0.01), ((-90, 5), (-90, 5), 15, -15, -12, 0, 0, -0.06), ((-85, 5), (-85, 5), 15, -15, -10, 0, 0, -0.06)],
    "Fire": [((35, 0), (-70, 0), 10, -10, 6, 30, 0, -0.02), ((-100, 0), (35, 10), 22, -32, -14, -25, 0, -0.04), ((-85, 0), (30, 10), 19, -27, -12, -20, 0, -0.04)],
    # (air K1: the right arm crosses in by 25°, not 40°, so it does not go through the chest)
    "Air": [((-160, 10), (-20, 20), -15, 0, 4, 0, -60, 0.01), ((-80, -25), (-30, 70), 0, -10, -4, 0, 30, 0.03), ((-90, 10), (-90, 10), 10, -15, -6, 0, 0, 0.01)],
    "Lightning": [((-30, 60), (-150, 20), 0, -55, 0, 20, 0, 0), ((-150, 20), (-30, 60), 15, -20, -4, -10, 0, -0.04), ((-90, 0), (40, 20), 20, -30, -10, -25, 0, -0.04)],
    "None": [((-160, 0), (0, 0), 0, 0, 6, 0, 0, 0), ((-40, 0), (10, 0), 10, -15, -16, 0, 0, -0.02), ((-45, 0), (10, 0), 10, -15, -14, 0, 0, -0.02)],
}
# the autoattack: a small version of the style (60 %); fire keeps its two quick punches (right out, then left out)
ATTACK_KEYS = {
    "Fire": [((35, 0), (-40, 0), 6, -6, 4, 18, 0, -0.01), ((-95, 0), (25, 0), 13, -19, -8, -15, 0, -0.02), ((35, 0), (-95, 0), 13, -19, -8, 15, 0, -0.02)],
}


def _scale(key, f):
    return tuple((k[0] * f, k[1] * f) if isinstance(k, tuple) else k * f for k in key)


def _mix(a, b, q):
    return tuple((x[0] + (y[0] - x[0]) * q, x[1] + (y[1] - x[1]) * q) if isinstance(x, tuple) else x + (y - x) * q for x, y in zip(a, b))


def key_at(keys, t, recover):
    """K0 → K1 slow then snapping (q = (3t)²), K1 → K2 smoothly, then K2 eases `recover` of the way back to neutral"""
    k0, k1, k2 = keys
    sm = lambda q: q * q * (3 - 2 * q)
    if t < 1 / 3:
        return _mix(k0, k1, (3 * t) ** 2)
    if t < 2 / 3:
        return _mix(k1, k2, sm(3 * t - 1))
    return _mix(k2, _scale(k2, 1 - recover), sm(min(1.0, 3 * t - 2)))


# [U-667] THE REAL 3D BODY (.glb) — more than the front picture inflated: its depth row by row from a SIDE picture of the same figure,
# its back and sides painted from the BACK / SIDE pictures (tools/art/views_art.py), the three paintings blended by the way each part
# of the surface faces and baked into ONE atlas; a skeleton found in the silhouette (root, hips, spine, chest, neck, head, both arms
# with forearm and hand, both legs with shin and foot, armR / armL = the fists: the game's bars sit over `head`, effects start at
# `armR`); skin weights from it; every animation as bone keys (the [U-558] casting styles as cast / attack, an attack's blow at
# STRIKE of its clip); the same body thinned to about 4 k triangles as the far model (<id>_lod.glb).
GLB_SECONDS = {"idle": 2.4, "walk": 0.9, "run": 0.6, "attack": 0.6, "attack2": 0.6, "crit": 0.75, "cast": 0.7, "dash": 0.5, "death": 1.2,
               "recall": 2.0, "ride": 1.6, "swim": 1.2, "emote_wave": 1.4, "emote_cheer": 1.2, "emote_laugh": 1.4, "emote_taunt": 1.4,
               "emote_dance": 1.6, "emote_joke": 1.6}
STRIKE = 0.42  # (an attack's blow lands at this part of its clip: the game times the hit to it, src/client/world3d.cpp kStrikeAt)
GLB_FPS = 30
GLB_TRIS, LOD_TRIS = 16000, 4000  # the near model and the far one (docs/RENDER3D.md "Numbers": 150 champions in view)
# bone: parent (parents first); _R = the body's right (−x), _L = its left (+x)
BONES = {"root": None, "hips": "root", "spine": "hips", "chest": "spine", "neck": "chest", "head": "neck",
         **{f"{b}_{s}": (p if p in ("chest", "hips") else f"{p}_{s}") for s in "RL"
            for b, p in (("upperarm", "chest"), ("forearm", "upperarm"), ("hand", "forearm"), ("thigh", "hips"), ("shin", "thigh"), ("foot", "shin"))},
         "armR": "hand_R", "armL": "hand_L"}  # (the fists: no skin, at the fingertips; effects and projectiles start at armR)


def cutout(path, gw, centre="feet", ground=False):
    """a picture → {img, px (row 0 = the top), mask (the figure on a grid gw wide), top / bottom rows, mid: the middle column of
    the feet, or of the torso for a side view}; [avl-art] ground: an animal (its shadow and the gaps under it are background)"""
    img, px = load_picture(path)
    mask = silhouette(px, gw, ground)
    top, bottom, mid = _box(mask)
    if centre != "feet":
        r0, r1 = int(bottom - 0.75 * (bottom - top)), int(bottom - 0.5 * (bottom - top))
        spans = [(c[0] + c[-1] + 1) / 2 for c in (np.where(mask[r])[0] for r in range(r0, r1 + 1)) if len(c)]
        mid = float(np.mean(spans)) if spans else mask.shape[1] / 2
    return {"img": img, "px": px, "mask": mask, "top": top, "bottom": bottom, "mid": mid}


def _box(mask):
    """the figure's top / bottom rows and the middle column of its feet"""
    rows = np.where(mask.any(axis=1))[0]
    top, bottom = int(rows[0]), int(rows[-1])
    cols = np.where(mask[bottom - int((bottom - top) * 0.12):bottom + 1].any(axis=0))[0]
    return top, bottom, (cols[0] + cols[-1] + 1) / 2 if len(cols) else mask.shape[1] / 2


def trimmed(front, back):
    """the front figure without what the back picture does not show (a swirl of flame or smoke drawn round the hands is an effect,
    not the body: the 3D effects draw it): the front cells kept where the mirrored back figure, a little widened, lies too. Kept as it
    was when that would drop more than a quarter (the back picture is then not this figure)."""
    m, mb = front["mask"], back["mask"]
    grow = mb.copy()
    for _ in range(5):  # (widened: the two pictures never match to the cell)
        grow = grow | np.roll(grow, 1, 0) | np.roll(grow, -1, 0) | np.roll(grow, 1, 1) | np.roll(grow, -1, 1)
    keep = m
    top, bottom, mid = front["top"], front["bottom"], front["mid"]
    for _ in range(2):  # (twice: an effect above the head made the first box too tall)
        k = (back["bottom"] - back["top"] + 1) / (bottom - top + 1)  # back cells per front cell
        r, c = np.mgrid[0:m.shape[0], 0:m.shape[1]]
        rb = np.round(back["bottom"] + 0.5 - (bottom + 0.5 - r) * k - 0.5).astype(int)
        cb = np.round(back["mid"] - (c + 0.5 - mid) * k - 0.5).astype(int)
        ok = (rb >= 0) & (rb < mb.shape[0]) & (cb >= 0) & (cb < mb.shape[1])
        keep = m & ok & grow[np.clip(rb, 0, mb.shape[0] - 1), np.clip(cb, 0, mb.shape[1] - 1)]
        keep = silhouette_piece(keep)
        top, bottom, mid = _box(keep)
    if keep.sum() < 0.75 * m.sum():
        print(f"back picture does not match the front ({keep.sum() / m.sum():.0%} kept): front kept whole", flush=True)
        return front
    return {**front, "mask": keep, "top": top, "bottom": bottom, "mid": mid}


def _soft(a, on, k=7):
    """a row profile blurred over k rows (a Gaussian; only the rows `on` count, the others keep their value)"""
    w = np.exp(-0.5 * (np.arange(k) - k // 2) ** 2 / (k / 4) ** 2)
    num = np.convolve(np.where(on, a, 0.0), w, mode="same")
    den = np.convolve(on.astype(float), w, mode="same")
    return np.where(on & (den > 0), num / np.maximum(den, 1e-9), a)


def _median(a, k=5):
    pad = np.pad(a, k // 2, mode="edge")
    return np.median(np.lib.stride_tricks.sliding_window_view(pad, k), axis=1)


def side_depth(side, height, z_rows):
    """the side picture (it faces left: its left = the front, −y) → at each height of z_rows (metres) the front-most and the
    back-most point of the figure (metres, y)"""
    m, top, bottom = side["mask"], side["top"], side["bottom"]
    sc = height / (bottom - top + 1)
    rows = np.arange(top, bottom + 1)
    f, b = np.full(len(rows), np.nan), np.full(len(rows), np.nan)
    for i, r in enumerate(rows):
        c = np.where(m[r])[0]
        if len(c):
            f[i], b[i] = c[0], c[-1] + 1
    ok = ~np.isnan(f)
    z = (bottom + 0.5 - rows[ok]) * sc
    yf, yb = _median((f[ok] - side["mid"]) * sc), _median((b[ok] - side["mid"]) * sc)
    return np.interp(z_rows, z[::-1], yf[::-1]), np.interp(z_rows, z[::-1], yb[::-1])


def thickness(mask):
    """the inflated thickness of a figure's cells (grid cells): round like a tube, limited so wide robes do not become barrels"""
    d = distance(mask)
    dmax = float(d.max())
    return np.sqrt(np.clip(d * (2.0 * dmax - d), 0, None)) * np.minimum(1.0, 0.55 + d / max(1.0, dmax))


def profile(front, height, side=None):
    """each grid row of the front figure: its height z (metres), the thickest cell (grid cells), the middle depth yc and half the
    depth (metres) — from the side picture when there is one (else the inflated shape); the rows change smoothly (no ridges)"""
    mask, top, bottom = front["mask"], front["top"], front["bottom"]
    gh = mask.shape[0]
    thick = thickness(mask)
    scale = height / float(bottom - top + 1)
    z_rows = (bottom + 0.5 - np.arange(gh)) * scale
    tmax = _soft(thick.max(axis=1), thick.max(axis=1) > 0)
    infl = 0.85 * tmax * scale  # (half the depth of an inflated row)
    yc, half = np.zeros(gh), infl.copy()
    if side is not None:
        yf, yb = side_depth(side, height, z_rows)
        body = (z_rows > 0.45 * height) & (z_rows < 0.8 * height) & (tmax > 0)
        ratio = float(np.median(((yb - yf) / 2)[body] / np.maximum(infl[body], 1e-6))) if body.any() else 0.0
        if 0.3 < ratio < 2.6:
            half = _soft(np.clip((yb - yf) / 2, 0.45 * infl, 3.5 * infl), tmax > 0)
            yc = _soft((yb + yf) / 2, tmax > 0)
        else:  # (the side picture is not this figure from the side)
            print(f"side picture ignored (depth ratio {ratio:.2f})", flush=True)
    return {"scale": scale, "z": z_rows, "tmax": tmax, "yc": yc, "half": half}


ARM_CUT = 0.15  # (along the arm from the shoulder: below it the arm is a piece of its own)


def arm_pieces(front, prof, arms, tw):
    """each cell's piece: 0 the body, 1 the right arm, 2 the left arm (−1 a dropped crumb) — an arm's cells within its thickness of the line shoulder →
    hand (→ what it holds), from just under the shoulder on. A hand that touches the robe in the picture is cut from it, so the arm
    moves alone (no sheet of cloth stretched after it)."""
    m, cx, scale = front["mask"], front["mid"], prof["scale"]
    ys, xs = np.nonzero(m)
    q0 = np.stack([(xs + 0.5 - cx) * scale, prof["z"][ys]], axis=1)
    free = apart_cells(m, cx)[ys, xs]  # (past the hand only what hangs free: a held weapon, never the robe beside it)
    piece = np.zeros(m.shape, np.int8)
    for k, (s, sg) in enumerate((("R", -1), ("L", 1)), start=1):
        sh, el, wr, tip, rad, reach = arms[s]
        ab = tip - sh
        t = ((q0 - sh) @ ab) / float(ab @ ab)
        near = np.hypot(*(q0 - (sh + np.outer(np.clip(t, 0, reach), ab))).T)
        on = (near < 1.2 * rad) & (t > ARM_CUT) & ((t < 1.0) | ((t < reach + 0.03) & free)) & ((sg * q0[:, 0] > 0.9 * tw) | (t > 0.35))
        on &= free | ((near < 0.75 * rad) & (t > 0.35))  # (over the torso only the forearm's core: the less of the body the cut takes)
        on &= piece[ys, xs] == 0
        piece[ys[on], xs[on]] = k
    label, sizes = labels(m & (piece == 0))  # (a hand or flame cut off from the body by the arm's line goes with that arm)
    for i in range(1, len(sizes)):
        if i != int(np.argmax(sizes)):
            cells = label == i
            if sizes[i] < 25:  # (a crumb: dropped)
                piece[cells] = -1
                continue
            ring = (np.roll(cells, 1, 0) | np.roll(cells, -1, 0) | np.roll(cells, 1, 1) | np.roll(cells, -1, 1)) & ~cells
            near = piece[ring & m]
            piece[cells] = np.bincount(near[near > 0], minlength=3)[1:].argmax() + 1 if (near > 0).any() else 0
    return piece


def relief(front, prof, piece):
    """the front figure → closed bodies, one per piece (piece: each cell's piece number): a front and a back sheet meeting on each
    piece's outline, each row as deep as the profile says. Returns the vertices (metres, z up, the front −y), the quads, each
    vertex's piece"""
    mask, bottom, cx = front["mask"], front["bottom"], front["mid"]
    gh, gw = mask.shape
    scale, tmax, yc, half = prof["scale"], prof["tmax"], prof["yc"], prof["half"]
    thick = np.zeros(mask.shape)
    mask = mask & (piece >= 0)
    for k in np.unique(piece[mask]):  # (each piece inflated on its own: closed where it was cut)
        on = mask & (piece == k)
        thick[on] = thickness(on)[on]
    index, verts, edge, of = {}, [], [], []

    def row(a, iy, most=False):  # a grid corner lies between two rows
        rs = [r for r in (iy - 1, iy) if 0 <= r < gh and tmax[r] > 0]
        return 0.0 if not rs else (max(a[r] for r in rs) if most else float(np.mean([a[r] for r in rs])))

    def vert(ix, iy, back, k):
        key = (ix, iy, back, k)
        if key in index:
            return index[key]
        cells = [(iy - a, ix - b) for a in (0, 1) for b in (0, 1) if 0 <= iy - a < gh and 0 <= ix - b < gw]
        inside = len(cells) == 4 and all(mask[c] and piece[c] == k for c in cells)
        t = float(np.mean([thick[c] for c in cells])) if inside else 0.0
        if t == 0.0 and back:  # the outline: shared by both sheets
            return vert(ix, iy, False, k)
        sz = (t / max(row(tmax, iy, True), 1e-6)) ** 0.7
        index[key] = len(verts)
        verts.append(((ix - cx) * scale, row(yc, iy) + (1 if back else -1) * row(half, iy) * sz, (bottom + 1 - iy) * scale))
        edge.append(t == 0.0)
        of.append(k)
        return index[key]

    faces = []
    for y in range(gh):
        for x in range(gw):
            if mask[y, x]:
                k = int(piece[y, x])
                faces.append((vert(x, y + 1, 0, k), vert(x + 1, y + 1, 0, k), vert(x + 1, y, 0, k), vert(x, y, 0, k)))
                faces.append((vert(x, y, 1, k), vert(x + 1, y, 1, k), vert(x + 1, y + 1, 1, k), vert(x, y + 1, 1, k)))
    v, edge = np.array(verts), np.array(edge)
    # the outline is a staircase of grid cells: smoothed along itself (x and z only), so the body has no square edges
    nb = [[] for _ in range(len(v))]
    for f in faces:
        for a, b in zip(f, f[1:] + f[:1]):
            if edge[a] and edge[b] and a != b:
                nb[a].append(b)
    for _ in range(6):
        mean = np.array([v[n].mean(axis=0) if n else v[i] for i, n in enumerate(nb)])
        v[edge, 0] += 0.5 * (mean[edge, 0] - v[edge, 0])
        v[edge, 2] += 0.5 * (mean[edge, 2] - v[edge, 2])
    # the depth relaxed over each sheet (the grid's small steps would show as stripes in the light)
    fa = np.array(faces)
    ring = np.concatenate([fa[:, [0, 1]], fa[:, [1, 2]], fa[:, [2, 3]], fa[:, [3, 0]]])
    ring = np.concatenate([ring, ring[:, ::-1]])
    cnt = np.bincount(ring[:, 0], minlength=len(v)).astype(float)
    for _ in range(4):
        avg = np.bincount(ring[:, 0], weights=v[ring[:, 1], 1], minlength=len(v)) / np.maximum(cnt, 1)
        v[~edge, 1] += 0.5 * (avg[~edge] - v[~edge, 1])
    return v, faces, np.array(of)


def apart_cells(m, cx):
    """the figure's cells that are not on the middle run of their row (what hangs free beside the body: arms, a held weapon); where
    the middle is the gap between the legs, the run nearest it on each side (the legs) is the body"""
    lo, hi = np.full(m.shape[0], -1), np.full(m.shape[0], -2)
    c = int(np.clip(round(cx), 0, m.shape[1] - 1))
    for r in np.nonzero(m.any(axis=1))[0]:
        left = c if m[r, c] else next((x for x in range(c - 1, -1, -1) if m[r, x]), None)
        right = c if m[r, c] else next((x for x in range(c + 1, m.shape[1]) if m[r, x]), None)
        if left is None or right is None:  # (only one side: a leg alone, the body is that run)
            left = right = left if right is None else right
        lo[r], hi[r] = left, right
        while lo[r] > 0 and m[r, lo[r] - 1]:
            lo[r] -= 1
        while hi[r] < m.shape[1] - 1 and m[r, hi[r] + 1]:
            hi[r] += 1
    cols = np.arange(m.shape[1])[None, :]
    return m & ((cols < lo[:, None]) | (cols > hi[:, None]))


def skeleton(front, height, prof):
    """the joints from the silhouette (metres, z up, the front −y, the body's right −x): bone → (head, tail). The arms go from the
    shoulder to the hand found farthest from it, the legs from the hip over the knee to the ankle and the toes. Also returns each
    arm's points, the torso's half width and whether a robe hides the legs (no gap between them)."""
    m, top, bottom, cx = front["mask"], front["top"], front["bottom"], front["mid"]
    H, scale, z_rows, yc = height, prof["scale"], prof["z"], prof["yc"]
    ys, xs = np.nonzero(m)
    X, Z = (xs + 0.5 - cx) * scale, z_rows[ys]
    depth = lambda z: float(np.interp(z, z_rows[::-1], yc[::-1]))  # noqa: E731  (the body's middle depth at a height)

    def run_at(z):  # the run of cells through the middle at height z: (left, right) in metres, None = a gap
        r = int(np.clip(round(bottom + 0.5 - z / scale), top, bottom))
        c = int(np.clip(round(cx), 0, m.shape[1] - 1))
        if not m[r, c]:
            return None
        lo, hi = c, c
        while lo > 0 and m[r, lo - 1]:
            lo -= 1
        while hi < m.shape[1] - 1 and m[r, hi + 1]:
            hi += 1
        return (lo - cx) * scale, (hi + 1 - cx) * scale
    neck_z, best = NECK[2] * H, 1e9  # the neck: the narrowest row between the shoulders and the chin
    for z in np.linspace(NECK[0] * H, NECK[1] * H, 21):
        w = run_at(z)
        if w and (w[1] - w[0]) < best - 1e-4:
            best, neck_z = w[1] - w[0], float(z)
    if best > 0.3 * H:  # (no neck seen: a helmet, a big collar)
        neck_z, best = NECK[2] * H, 0.12 * H
    head_z = neck_z + 0.035 * H
    # the shoulders: going down from the neck, the first row clearly wider than the neck is their top; each joint a little under
    # it and one arm's thickness inside the outline (sleeves touching the torso make the torso look wider than it is)
    top_z = neck_z - 0.03 * H
    for z in np.linspace(neck_z, neck_z - 0.12 * H, 25):
        w = run_at(z)
        if w and (w[1] - w[0]) > best + 0.10 * H:
            top_z = float(z)
            break
    sh_z = top_z - 0.03 * H
    edge = run_at(sh_z) or (-0.12 * H, 0.12 * H)
    sh_x = {"R": min(-0.05 * H, edge[0] + 0.045 * H), "L": max(0.05 * H, edge[1] - 0.045 * H)}
    tw = float(np.clip(min(-sh_x["R"], sh_x["L"]) - 0.01 * H, 0.06 * H, 0.17 * H))  # (the torso's half width)
    T = TORSO  # [U-719] (a child: lower)
    J = {"root": ((0, 0, 0), (0, 0, 0.12 * H)), "hips": ((0, depth(0.5 * T * H), 0.5 * T * H), (0, depth(0.58 * T * H), 0.58 * T * H)),
         "spine": ((0, depth(0.58 * T * H), 0.58 * T * H), (0, depth(0.70 * T * H), 0.70 * T * H)),
         "chest": ((0, depth(0.70 * T * H), 0.70 * T * H), (0, depth(neck_z), neck_z)),
         "neck": ((0, depth(neck_z), neck_z), (0, depth(head_z), head_z)), "head": ((0, depth(head_z), head_z), (0, depth(H), H))}
    P = lambda q: (float(q[0]), depth(float(q[1])), float(q[1]))  # noqa: E731  (x, z → a point at the body's middle depth)
    apart = apart_cells(m, cx)[ys, xs]  # (an arm's cells: outside the torso, apart from it: a wide robe is never taken for a hand)
    arms = {}
    for s, sg in (("R", -1), ("L", 1)):
        sh = np.array([sh_x[s], sh_z])
        pick = (sg * X > 1.15 * tw) & (Z > 0.36 * T * H) & (Z < sh_z) & apart  # (a hand never hangs lower: beside an apron the legs are free)
        if pick.any():  # (of the free pieces the arm is the one that starts highest: a flap beside an apron starts at the waist)
            g = np.zeros(m.shape, bool)
            g[ys[pick], xs[pick]] = True
            lab, _sizes = labels(g)
            tops = {int(k): r for r, k in sorted(zip(ys[pick], lab[ys[pick], xs[pick]]), reverse=True)}
            pick &= lab[ys, xs] == min(tops, key=tops.get)
        if pick.sum() <= 8:  # (the arm touches the body all along: it hangs by the outline — the outermost cells of each row, up to
            # an arm's length from the shoulder)
            outer = np.full(len(X), -1e9)
            for z in np.unique(Z):
                row = Z == z
                outer[row] = (sg * X[row]).max()
            pick = (sg * X >= outer - 0.06 * H) & (sg * X > 0.6 * tw) & (Z > 0.36 * T * H) & (Z < sh_z) & (np.hypot(X - sh[0], Z - sh[1]) <= (REACH + 0.02) * H)
        if pick.sum() > 8:
            p = np.stack([X[pick], Z[pick]], axis=1)
            dist = np.hypot(*(p - sh).T)
            far = p[dist >= np.percentile(dist, 97)].mean(axis=0)  # the fingertips (or what the hand holds)
            ln = float(np.hypot(*(far - sh)))
            tip, reach = sh + (far - sh) / ln * min(ln, REACH * H), max(1.0, ln / (REACH * H))  # (reach > 1: a weapon in the hand)
        else:  # (the arms close to the body: hanging straight down beside it)
            tip, reach = np.array([sg * (tw + 0.03 * H), sh_z - 0.40 * H]), 1.0
        u = (tip - sh) / max(1e-6, float(np.hypot(*(tip - sh))))
        wrist = tip - u * 0.085 * H
        elbow = (sh + wrist) / 2 + np.array([sg * 0.01 * H, 0])
        J[f"upperarm_{s}"], J[f"forearm_{s}"], J[f"hand_{s}"] = (P(sh), P(elbow)), (P(elbow), P(wrist)), (P(wrist), P(tip))
        J["arm" + s] = (P(tip), P(tip + u * 0.03 * H))
        # the arm's thickness: how far its own cells (apart from the torso, along the middle of the arm) lie from the line
        ab = tip - sh
        q = np.stack([X, Z], axis=1) - sh
        t = (q @ ab) / float(ab @ ab)
        off = np.abs(q[:, 0] * ab[1] - q[:, 1] * ab[0]) / float(np.hypot(*ab))
        own = apart & (t > 0.3) & (t < 0.9) & (off < 0.09 * H)
        radius = float(np.clip(np.percentile(off[own], 85) if own.sum() > 8 else 0.04 * H, 0.025 * H, 0.055 * H))
        arms[s] = (sh, elbow, wrist, tip, radius, reach)
    gap = np.mean([run_at(f * H) is None for f in np.linspace(0.10, 0.42 * T, 12)])
    robe = bool(gap < 0.25)
    toe_y = float(yc[int(np.clip(round(bottom + 0.5 - 0.02 * H / scale), 0, len(yc) - 1))])
    for s, sg in (("R", -1), ("L", 1)):
        def mid(z):  # the middle of this side's cells at a height (a robe: the middle of its half)
            on = (sg * X > 0.005 * H) & (np.abs(Z - z) < 0.6 * scale)
            return float(np.median(X[on])) if on.any() else sg * 0.08 * H
        hip = (sg * max(0.06 * H, min(0.10 * H, abs(mid(0.47 * T * H)))), depth(0.48 * T * H), 0.48 * T * H)
        knee, ankle = P((mid(0.27 * T * H), 0.27 * T * H)), P((mid(0.06 * H), 0.06 * H))
        J[f"thigh_{s}"], J[f"shin_{s}"] = (hip, knee), (knee, ankle)
        J[f"foot_{s}"] = (ankle, (ankle[0], min(toe_y, ankle[1]) - 0.07 * H, 0.015 * H))
    return J, arms, tw, robe


def skin_weights(v, piece, J, arms, tw, robe, height):
    """bone → weight per vertex (they add up to 1): an arm's own piece (arm_pieces) wholly on its arm, split into upper arm / forearm
    / hand along the line shoulder → hand; on the body only the shoulder's cap follows the upper arm; then the head and neck; the
    legs (left / right of the middle, softly under a robe) split at the knee and the ankle; the rest is the torso's chain hips /
    spine / chest by height"""
    H = height
    x, z = v[:, 0], v[:, 2]
    xz = v[:, [0, 2]]
    W = {}
    arm_sum = np.zeros(len(v))
    for k, (s, sg) in enumerate((("R", -1), ("L", 1)), start=1):
        sh, el, wr, tip, rad, reach = arms[s]
        ab = tip - sh
        L = float(np.hypot(*ab))
        p = np.clip(((xz - sh) @ ab) / (L * L), -0.2, reach + 0.2)
        near = np.hypot(*(xz - (sh + np.outer(np.clip(p, 0, reach), ab))).T)
        cap = (1 - smooth(rad, 1.45 * rad, near)) * smooth(-0.12, 0.02, p) * (1 - smooth(ARM_CUT - 0.02, ARM_CUT + 0.06, p))
        w = np.where(piece == k, 1.0, np.where(piece == 0, cap * smooth(tw * 0.75, tw * 1.1, sg * x), 0.0))
        le, lw = float(np.hypot(*(el - sh))) / L, float(np.hypot(*(wr - sh))) / L
        W[f"upperarm_{s}"] = w * (1 - smooth(le - 0.06, le + 0.06, p))
        W[f"hand_{s}"] = w * smooth(lw - 0.04, lw + 0.03, p)
        W[f"forearm_{s}"] = w - W[f"upperarm_{s}"] - W[f"hand_{s}"]
        arm_sum += w
    if arm_sum.max() > 1:  # (both arms on one corner: shared)
        k = np.where(arm_sum > 1, 1 / np.maximum(arm_sum, 1e-6), 1)
        for key in [k_ for k_ in W]:
            W[key] = W[key] * k
        arm_sum = np.minimum(arm_sum, 1)
    rest = 1 - arm_sum
    neck_z, head_z = J["neck"][0][2], J["head"][0][2]
    hd = smooth(neck_z - 0.02 * H, neck_z + 0.01 * H, z) * rest
    W["head"] = hd * smooth(head_z - 0.01 * H, head_z + 0.015 * H, z)
    W["neck"] = hd - W["head"]
    rest = rest - hd
    leg = (1 - smooth(0.40 * TORSO * H, 0.53 * TORSO * H, z)) * rest
    soft = 0.07 * H if robe else 0.025 * H
    for s, sg in (("R", -1), ("L", 1)):
        lg = leg * smooth(-soft, soft, sg * x)
        kz, az = J["shin_" + s][0][2], J["foot_" + s][0][2]
        shin = 1 - smooth(kz - 0.05 * H, kz + 0.04 * H, z)
        foot = 1 - smooth(az - 0.015 * H, az + 0.02 * H, z)
        W["foot_" + s] = lg * foot
        W["shin_" + s] = lg * shin * (1 - foot)
        W["thigh_" + s] = lg * (1 - shin)
    rest = rest - leg
    W["chest"] = rest * smooth(0.64 * TORSO * H, 0.72 * TORSO * H, z)
    W["spine"] = rest * smooth(0.52 * TORSO * H, 0.60 * TORSO * H, z) - W["chest"]
    W["hips"] = rest - W["chest"] - W["spine"]
    return {k: np.clip(w, 0, 1) for k, w in W.items()}


# [U-558] the elbows in each style's three key poses (degrees, right / left; negative = the forearm comes forward / up)
STYLE_ELBOWS = {"Water": [(-40, -40), (-15, -10), (-25, -20)], "Earth": [(-90, -90), (-20, -20), (-25, -25)],
                "Fire": [(-100, -20), (-5, -90), (-15, -80)], "Air": [(-20, -30), (-15, -10), (-15, -15)],
                "Lightning": [(-30, -20), (-20, -30), (-5, -60)], "None": [(-60, -20), (-15, -20), (-20, -20)]}


def _key_elbows(style, anim, t):
    """the elbows along the three keys, timed like key_at()"""
    e = STYLE_ELBOWS.get(style, STYLE_ELBOWS["None"])
    if anim == "attack" and style == "Fire":  # (two quick punches: each arm straight on its own punch)
        e = [(-100, -20), (-5, -100), (-100, -5)]
    sm = lambda q: q * q * (3 - 2 * q)  # noqa: E731
    if t < 1 / 3:
        q, a, b = (3 * t) ** 2, e[0], e[1]
    elif t < 2 / 3:
        q, a, b = sm(3 * t - 1), e[1], e[2]
    else:
        q, a, b = sm(min(1.0, 3 * t - 2)) * 0.6, e[2], (-12, -12)
    return a[0] + (b[0] - a[0]) * q, a[1] + (b[1] - a[1]) * q


def body_pose(anim, t, style="", robe=False):
    """[U-667] one pose of an animation (t 0 … 1): bone → [(axis, degrees)] applied right to left in the armature's axes, relative
    to the parent; "dz" = up / down (part of the height); "floor" = the lowest point stands on the ground (walking, a lunge, a fall).
    Forward = −y: a negative X turn lifts a hanging limb forward, a positive one bends a knee back or leans the upper body forward."""
    P = {"dz": 0.0, "floor": False}
    s, c = math.sin(2 * math.pi * t), math.cos(2 * math.pi * t)
    keys = None
    hit = anim in ("attack", "attack2", "crit")
    if style and anim == "cast":
        keys = STYLE_KEYS.get(style, STYLE_KEYS["None"])
    elif style and hit:
        keys = ATTACK_KEYS.get(style) or ([_scale(k, 0.6) for k in STYLE_KEYS[style]] if style in ("Water", "Earth", "Air") else None)
        if keys and anim == "crit":  # (a bigger blow: the whole body in it)
            keys = [_scale(k, 1.3) for k in keys]
    if keys:  # [U-558] the casting styles: gather, release, hold
        tk = t
        if hit:  # (the release lands at STRIKE of the clip)
            tk = t / STRIKE / 3 if t < STRIKE else 1 / 3 + (t - STRIKE) / (1 - STRIKE) * 2 / 3
        armR, armL, legR, legL, bend, waist, turn, dz = key_at(keys, tk, 0.0 if style == "Earth" else 0.3)
        eR, eL = _key_elbows(style, "attack" if hit else anim, tk)
        if anim == "attack2":  # (the other side leads)
            armR, armL, legR, legL, waist, turn, eR, eL = armL, armR, legL, legR, -waist, -turn, eL, eR
        for side, leg in (("R", legR), ("L", legL)):
            P["thigh_" + side] = [("X", leg)]
            if leg < 0:  # a leg lifted forward bends at the knee
                P["shin_" + side] = [("X", -0.9 * leg)]
        for side, sg, (ax, o), el in (("R", 1, armR, eR), ("L", -1, armL, eL)):
            a = ax + bend  # (the torso's bend is taken back: the table's arm angles stay angles in the world)
            P["upperarm_" + side] = [("Z", sg * o * math.sin(math.radians(a))), ("Y", sg * o * math.cos(math.radians(a))), ("X", a)]
            P["forearm_" + side] = [("X", el)]
        P["spine"] = [("Z", -0.5 * waist), ("X", -0.6 * bend)]
        P["chest"] = [("Z", -0.5 * waist), ("X", -0.4 * bend)]
        P["head"] = [("X", 0.3 * bend)]
        P["root"] = [("Z", turn)]
        P["dz"], P["floor"] = dz, True
    elif anim == "idle":  # breathing, the arms swaying a little
        P.update(chest=[("X", 1.2 * s)], spine=[("X", 0.6 * s)], head=[("X", -1.0 * s), ("Z", 1.5 * math.sin(2 * math.pi * t + 1))],
                 upperarm_R=[("Y", 2 * s), ("X", 2.5 * s)], upperarm_L=[("Y", -2 * s), ("X", -2.5 * s)],
                 forearm_R=[("X", -8 - 2 * s)], forearm_L=[("X", -8 + 2 * s)], dz=0.003 * s)
    elif anim in ("walk", "run"):
        run = anim == "run"
        sw = (14 if robe else 26) * (1.5 if run else 1)
        for side, ph in (("R", 0.0), ("L", math.pi)):
            a = 2 * math.pi * t + ph
            th = sw * math.sin(a)
            kn = (62 if run else 38) * max(0.0, math.sin(a - 0.9)) ** 1.5 + (8 if run else 4)  # (the knee bends as the leg swings forward)
            P["thigh_" + side] = [("X", -th - (12 if run else 0))]
            P["shin_" + side] = [("X", kn)]
            P["foot_" + side] = [("X", th - 0.6 * kn)]
        swing = 34 if run else 22
        P["upperarm_R"], P["upperarm_L"] = [("X", swing * s), ("Y", 4)], [("X", -swing * s), ("Y", -4)]
        P["forearm_R"] = [("X", -(70 if run else 18) - 10 * max(0.0, -s))]
        P["forearm_L"] = [("X", -(70 if run else 18) - 10 * max(0.0, s))]
        P["hips"] = [("Z", 6 * s)]
        P["spine"] = [("X", 8 if run else 2)]  # (a positive X turn leans the upper body forward)
        P["chest"] = [("Z", -8 * s), ("X", 6 if run else 2)]
        P["head"] = [("Z", 3 * s), ("X", -(8 if run else 2))]
        P["dz"], P["floor"] = 0.01 * abs(c), True
    elif anim in ("attack", "crit"):  # (no style: a weapon strike from overhead, the crit with both hands; it lands at STRIKE)
        q = math.sin(math.pi * min(1.0, t * 1.2))
        P.update(upperarm_R=[("X", -125 * q + 70 * q * t)], forearm_R=[("X", -30 * q)], upperarm_L=[("X", 20 * q)],
                 spine=[("X", -8 * q)], chest=[("X", -10 * q), ("Z", 12 * q)], floor=True)
        if anim == "crit":
            P.update(upperarm_L=[("X", -125 * q + 70 * q * t)], forearm_L=[("X", -30 * q)], spine=[("X", -14 * q)], dz=-0.03 * q)
    elif anim == "attack2":  # (no style: a sweep from the side across the front)
        q = math.sin(math.pi * min(1.0, t * 1.2))
        w = -60 + 130 * min(1.0, t / STRIKE) if t < 0.8 else 70 * (1 - (t - 0.8) / 0.2)
        P.update(upperarm_R=[("Z", w * q), ("Y", 70 * q), ("X", -30 * q)], forearm_R=[("X", -20 * q)], chest=[("Z", 0.4 * w * q)],
                 upperarm_L=[("X", 15 * q)], floor=True)
    elif anim == "dash":  # leaning far into the rush, the arms swept back
        P.update(spine=[("X", 18)], chest=[("X", 10)], head=[("X", -16)], thigh_R=[("X", -50 + 6 * s)], shin_R=[("X", 60)],
                 thigh_L=[("X", 35 - 6 * s)], shin_L=[("X", 40)], foot_L=[("X", -30)], upperarm_R=[("Y", 15), ("X", 45)],
                 upperarm_L=[("Y", -15), ("X", 45)], forearm_R=[("X", -25)], forearm_L=[("X", -25)], floor=True)
    elif anim == "ride":  # sitting on a mount (the game sets it on its back): the legs forward and down, the hands on the reins
        P.update(thigh_R=[("Y", -12), ("X", -80)], thigh_L=[("Y", 12), ("X", -80)], shin_R=[("X", 75)], shin_L=[("X", 75)],
                 upperarm_R=[("X", -35)], upperarm_L=[("X", -35)], forearm_R=[("X", -50)], forearm_L=[("X", -50)],
                 spine=[("X", -6 + 2 * math.sin(4 * math.pi * t))], dz=0.008 * math.sin(4 * math.pi * t))
    elif anim == "swim":  # upright in the water: the arms sweep round, the legs kick
        P.update(spine=[("X", 20)], upperarm_R=[("Y", 40 + 30 * c), ("X", -60 * s - 30)], upperarm_L=[("Y", -40 - 30 * c), ("X", -60 * s - 30)],
                 forearm_R=[("X", -30)], forearm_L=[("X", -30)], thigh_R=[("X", 20 * s - 10)], thigh_L=[("X", -20 * s - 10)],
                 shin_R=[("X", 30)], shin_L=[("X", 30)], head=[("X", -12)])
    elif anim == "cast":
        q = math.sin(math.pi * min(1.0, t * 1.1))
        P.update(upperarm_R=[("Y", 10 * q), ("X", -90 * q)], upperarm_L=[("Y", -10 * q), ("X", -90 * q)],
                 forearm_R=[("X", -15 * q)], forearm_L=[("X", -15 * q)], head=[("X", 8 * q)])
    elif anim == "death":  # the knees give way, then it falls on its back; the end = the body lying
        q = min(1.0, t * 1.15)
        q = q * q * (3 - 2 * q)
        k = math.sin(math.pi * min(1.0, t * 2.0))
        P.update(upperarm_R=[("Y", -40 * q), ("X", -20 * q)], upperarm_L=[("Y", 40 * q), ("X", -20 * q)], forearm_R=[("X", -30 * q)],
                 forearm_L=[("X", -30 * q)], thigh_R=[("X", -25 * k)], thigh_L=[("X", -20 * k)], shin_R=[("X", 45 * k)],
                 shin_L=[("X", 40 * k)], head=[("X", -20 * q)], root=[("X", -86 * q)], dz=0.03 * q, floor=True)
    elif anim == "recall":  # down on one knee: the hands together before the chest, the head bowed, a slow breath
        P.update(upperarm_R=[("Y", -14), ("X", -38)], upperarm_L=[("Y", 14), ("X", -38)], forearm_R=[("Z", 35), ("X", -85)],
                 forearm_L=[("Z", -35), ("X", -85)], head=[("X", 12 + 2 * s)], chest=[("X", 2 * s)],
                 thigh_R=[("X", -55)], shin_R=[("X", 100)], foot_R=[("X", -45)], thigh_L=[("X", 30)], shin_L=[("X", 70)],
                 foot_L=[("X", -10)], floor=True)
    elif anim == "emote_wave":  # the right hand high, waving
        P.update(upperarm_R=[("Y", 140), ("X", -15)], forearm_R=[("Y", 30 * s), ("X", -25)], hand_R=[("Y", 15 * s)],
                 upperarm_L=[("X", 3 * s)], head=[("Z", -6), ("X", -3)], chest=[("Z", -4)])
    elif anim == "emote_cheer":  # both fists up, a little jump
        q = math.sin(math.pi * t)
        P.update(upperarm_R=[("Y", 150 * q)], upperarm_L=[("Y", -150 * q)], forearm_R=[("Y", 25 * q), ("X", -20 * q)],
                 forearm_L=[("Y", -25 * q), ("X", -20 * q)], head=[("X", -12 * q)], dz=0.05 * abs(s))
    elif anim == "emote_laugh":  # the hands on the belly, the head back, shaking
        b = math.sin(8 * math.pi * t) * math.sin(math.pi * t)
        P.update(upperarm_R=[("Y", -10), ("X", -25)], upperarm_L=[("Y", 10), ("X", -25)], forearm_R=[("Z", 40), ("X", -70)],
                 forearm_L=[("Z", -40), ("X", -70)], head=[("X", -18 * math.sin(math.pi * t) + 4 * b)], chest=[("X", 4 * b)], dz=0.006 * b)
    elif anim == "emote_taunt":  # one hand forward, beckoning
        q = math.sin(math.pi * t)
        P.update(upperarm_R=[("X", -70 * q)], forearm_R=[("X", -30 * q - 35 * q * max(0.0, math.sin(6 * math.pi * t)))],
                 hand_R=[("X", -30 * q * max(0.0, math.sin(6 * math.pi * t)))], chest=[("Z", -10 * q)], head=[("X", 6 * q), ("Z", 8 * q)])
    elif anim == "emote_dance":  # the hips sway, side steps, the arms up and swinging
        P.update(hips=[("Z", 10 * s)], chest=[("Z", -12 * s)], thigh_R=[("Y", -8 + 8 * s), ("X", -15 * max(0.0, s))],
                 thigh_L=[("Y", 8 + 8 * s), ("X", -15 * max(0.0, -s))], shin_R=[("X", 25 * max(0.0, s))], shin_L=[("X", 25 * max(0.0, -s))],
                 upperarm_R=[("Y", 110 + 25 * s)], upperarm_L=[("Y", -110 + 25 * s)], forearm_R=[("Y", 30 * c)], forearm_L=[("Y", 30 * c)],
                 head=[("Z", 8 * s)], dz=0.01 * abs(c), floor=True)
    elif anim == "emote_joke":  # a shrug: the palms up, the head tilted
        q = math.sin(math.pi * t) ** 0.6
        P.update(upperarm_R=[("Y", 25 * q), ("X", -15 * q)], upperarm_L=[("Y", -25 * q), ("X", -15 * q)], forearm_R=[("Z", -30 * q), ("X", -75 * q)],
                 forearm_L=[("Z", 30 * q), ("X", -75 * q)], head=[("Z", 12 * q), ("X", -5 * q)], chest=[("X", -3 * q)])
    return P


# [U-719] MORE POSES for a champion's own clips (job "clips": clip → a casting style or one of these; the Avatar Legends pack's model.clips
# keys). Motions mimicked from the reference study (fx-reference.md §11, fx-spec.md M: gather → release → hold → recover) and fitted to
# the game, never a copied frame. Each: t 0 … 1 → bone → [(axis, degrees)] like body_pose (forward = −y; a negative X lifts a limb forward)
def _pose(**kw):
    kw.setdefault("dz", 0.0)
    kw.setdefault("floor", True)
    return kw


def pose_meditate(t):  # the only still move: a hand on the forehead, a hand on the chest, a slow breath (Aang's energybending)
    q = smooth(0.0, 0.3, t) * (1 - smooth(0.85, 1.0, t))
    return _pose(upperarm_R=[("Y", 15 * q), ("X", -95 * q)], forearm_R=[("X", -125 * q)], upperarm_L=[("Y", -10 * q), ("X", -35 * q)],
                 forearm_L=[("X", -95 * q)], chest=[("X", -3 * math.sin(math.pi * t))], head=[("X", 8 * q)])


def pose_rise(t):  # rising off the ground, the arms spread, the legs folded (the Avatar State, a spirit giant, a comet crown)
    q = smooth(0.0, 0.5, t)
    return _pose(dz=0.06 * q, floor=False, upperarm_R=[("Y", 75 * q), ("X", -20 * q)], upperarm_L=[("Y", -75 * q), ("X", -20 * q)],
                 forearm_R=[("X", -10 * q)], forearm_L=[("X", -10 * q)], thigh_R=[("Y", -15 * q), ("X", -25 * q)],
                 thigh_L=[("Y", 15 * q), ("X", -25 * q)], shin_R=[("X", 50 * q)], shin_L=[("X", 50 * q)], head=[("X", -10 * q)],
                 chest=[("X", -6 * q)])


def pose_kick(t):  # fire: the knee chambered, a one-frame high front kick, held, then down
    k = smooth(0.15, 0.35, t) * (1 - smooth(0.75, 1.0, t))
    c = smooth(0.0, 0.15, t) * (1 - smooth(0.85, 1.0, t))
    return _pose(thigh_R=[("X", -70 * c - 35 * k)], shin_R=[("X", 90 * c * (1 - k))], spine=[("X", -10 * k)], chest=[("X", -4 * k)],
                 upperarm_R=[("Y", 25 * c), ("X", 20 * k)], forearm_R=[("X", -70 * c)], upperarm_L=[("Y", -20 * c), ("X", -50 * c)],
                 forearm_L=[("X", -80 * c)])


def pose_spin_kick(t):  # a spinning kick: one whole turn, the leg and the arms flung out
    q = math.sin(math.pi * t)
    return _pose(root=[("Z", 360 * smooth(0.05, 0.75, t))], thigh_R=[("Y", -45 * q), ("X", -40 * q)], shin_R=[("X", 15 * q)],
                 upperarm_R=[("Y", 80 * q)], upperarm_L=[("Y", -60 * q)], spine=[("X", -6 * q)])


def pose_throw(t):  # a side-arm throw: the wind-up back, the release at STRIKE, the hand stays out until the catch
    w = smooth(0.0, 0.3, t) * (1 - smooth(0.3, STRIKE, t))
    r = smooth(0.3, STRIKE, t) * (1 - smooth(0.7, 1.0, t))
    return _pose(upperarm_R=[("Y", 70 * w + 55 * r), ("X", 40 * w - 75 * r)], forearm_R=[("X", -70 * w - 10 * r)],
                 chest=[("Z", 25 * w - 20 * r)], spine=[("X", 6 * r)], upperarm_L=[("Y", -25 * (w + r)), ("X", -30 * (w + r))],
                 thigh_L=[("X", -15 * r)], thigh_R=[("X", 10 * r)])


def pose_slam_ground(t):  # earth: down on the knees, both palms slammed on the ground, held (no recover)
    d = smooth(0.0, 0.35, t)
    return _pose(dz=-0.12 * d, thigh_R=[("X", -70 * d)], thigh_L=[("X", -70 * d)], shin_R=[("X", 110 * d)], shin_L=[("X", 110 * d)],
                 spine=[("X", 35 * d)], chest=[("X", 15 * d)], head=[("X", -20 * d)], upperarm_R=[("Y", 15 * d), ("X", -55 * d)],
                 upperarm_L=[("Y", -15 * d), ("X", -55 * d)], forearm_R=[("X", -5 * d)], forearm_L=[("X", -5 * d)])


def _flip(t, way):  # up, one whole turn (way −1 backwards, +1 forwards), the legs tucked, down
    q = smooth(0.1, 0.8, t)
    up = math.sin(math.pi * min(1.0, max(0.0, (t - 0.05) / 0.85)))
    tuck = math.sin(math.pi * q)
    # [avl-art] floor: the lowest point of the turning body 0.22 × up over the ground (the turn is about the feet: upside down the
    # body went under the ground, only the feet showed: Ty Lee, Suki, Zi …)
    return _pose(dz=0.22 * up, floor=True, root=[("X", way * 360 * q)], thigh_R=[("X", -80 * tuck)], thigh_L=[("X", -80 * tuck)],
                 shin_R=[("X", 100 * tuck)], shin_L=[("X", 100 * tuck)], upperarm_R=[("Y", 60 * (1 - tuck)), ("X", -60 * tuck)],
                 upperarm_L=[("Y", -60 * (1 - tuck)), ("X", -60 * tuck)])


def pose_breath(t):  # a deep breath in (the chest rises), then the breath of fire out, leaning into it, held
    i = smooth(0.0, 0.4, t) * (1 - smooth(0.4, 0.5, t))
    o = smooth(0.4, 0.5, t) * (1 - smooth(0.85, 1.0, t))
    return _pose(chest=[("X", -10 * i + 8 * o)], spine=[("X", -4 * i + 12 * o)], head=[("X", -15 * i - 8 * o)],
                 upperarm_R=[("Y", 20 * i + 35 * o), ("X", 15 * i - 30 * o)], upperarm_L=[("Y", -20 * i - 35 * o), ("X", 15 * i - 30 * o)],
                 forearm_R=[("X", -40 * i - 20 * o)], forearm_L=[("X", -40 * i - 20 * o)], thigh_L=[("X", -20 * o)], thigh_R=[("X", 12 * o)])


def pose_palms_up(t):  # both open palms raised over the target, held, no recoil (healing water, tea)
    q = smooth(0.0, 0.35, t) * (1 - 0.4 * smooth(0.8, 1.0, t))
    return _pose(upperarm_R=[("Y", 20 * q), ("X", -110 * q)], upperarm_L=[("Y", -20 * q), ("X", -110 * q)], forearm_R=[("X", -15 * q)],
                 forearm_L=[("X", -15 * q)], head=[("X", -6 * q)], chest=[("X", -4 * q)])


def pose_arms_v(t):  # both arms thrown to the sky in a V, held long (a boulder storm, a rally, pointing at the eclipse)
    q = smooth(0.0, 0.3, t)
    return _pose(upperarm_R=[("Y", 150 * q), ("X", -10 * q)], upperarm_L=[("Y", -150 * q), ("X", -10 * q)], forearm_R=[("X", -5 * q)],
                 forearm_L=[("X", -5 * q)], head=[("X", -20 * q)], spine=[("X", -8 * q)])


def pose_jabs(t):  # quick darting jabs, the arms in turn, a small lunge (chi blocking, fan cuts)
    a, q = math.sin(6 * math.pi * t), math.sin(math.pi * t)
    return _pose(upperarm_R=[("X", -85 * q * max(0.0, a) - 20 * q)], forearm_R=[("X", -10 * q)],
                 upperarm_L=[("X", -85 * q * max(0.0, -a) - 20 * q)], forearm_L=[("X", -10 * q)], chest=[("Z", 15 * a * q)],
                 spine=[("X", 10 * q)], thigh_L=[("X", -25 * q)], thigh_R=[("X", 15 * q)], shin_L=[("X", 20 * q)])


def pose_bow(t):  # a slow bow, then the duel stance: the feet wide, the arms out
    b = smooth(0.0, 0.25, t) * (1 - smooth(0.3, 0.5, t))
    w = smooth(0.45, 0.65, t)
    return _pose(dz=-0.03 * w, spine=[("X", 40 * b - 6 * w)], head=[("X", 15 * b)], upperarm_R=[("Y", 70 * w), ("X", -20 * w)],
                 upperarm_L=[("Y", -70 * w), ("X", -20 * w)], forearm_R=[("X", -20 * w)], forearm_L=[("X", -20 * w)],
                 thigh_R=[("Y", -15 * w)], thigh_L=[("Y", 15 * w)], shin_R=[("X", 20 * w)], shin_L=[("X", 20 * w)])


def pose_kneel(t):  # down on one knee, both hands lowered into the water, held (the Spirit Oasis water)
    q = smooth(0.0, 0.3, t)
    return _pose(dz=-0.2 * q, thigh_R=[("X", -55 * q)], shin_R=[("X", 100 * q)], foot_R=[("X", -45 * q)], thigh_L=[("X", 30 * q)],
                 shin_L=[("X", 90 * q)], spine=[("X", 20 * q)], head=[("X", 15 * q)], upperarm_R=[("Y", 10 * q), ("X", -45 * q)],
                 upperarm_L=[("Y", -10 * q), ("X", -45 * q)], forearm_R=[("X", -20 * q)], forearm_L=[("X", -20 * q)])


def pose_cross_spin(t):  # the arms out in a cross, two turns: blades in every direction
    q = smooth(0.0, 0.15, t) * (1 - smooth(0.9, 1.0, t))
    return _pose(root=[("Z", 720 * smooth(0.1, 0.9, t))], upperarm_R=[("Y", 90 * q)], upperarm_L=[("Y", -90 * q)],
                 forearm_R=[("X", -5 * q)], forearm_L=[("X", -5 * q)])


def pose_block(t):  # the forearms crossed before the chest (fans snapped open, a sword guard, drawing the heat in)
    q = smooth(0.0, 0.2, t) * (1 - smooth(0.85, 1.0, t))
    return _pose(dz=-0.02 * q, upperarm_R=[("Y", -10 * q), ("X", -70 * q)], upperarm_L=[("Y", 10 * q), ("X", -70 * q)],
                 forearm_R=[("Z", 35 * q), ("X", -70 * q)], forearm_L=[("Z", -35 * q), ("X", -70 * q)], thigh_L=[("X", -15 * q)],
                 thigh_R=[("X", 10 * q)], spine=[("X", 6 * q)])


def pose_scooter(t):  # a crouch and a hop onto a ball of air, leaning forward, the arms out for balance
    q = smooth(0.0, 0.3, t)
    return _pose(dz=0.08 * q, floor=False, spine=[("X", 18 * q)], chest=[("X", 6 * q)], head=[("X", -12 * q)], thigh_R=[("X", -40 * q)],
                 thigh_L=[("X", -30 * q)], shin_R=[("X", 60 * q)], shin_L=[("X", 50 * q)], upperarm_R=[("Y", 35 * q), ("X", 10 * q)],
                 upperarm_L=[("Y", -35 * q), ("X", 10 * q)])


POSES = {"meditate": pose_meditate, "rise": pose_rise, "kick": pose_kick, "spin_kick": pose_spin_kick, "throw": pose_throw,
         "slam_ground": pose_slam_ground, "backflip": lambda t: _flip(t, -1), "frontflip": lambda t: _flip(t, 1), "breath": pose_breath,
         "palms_up": pose_palms_up, "arms_v": pose_arms_v, "jabs": pose_jabs, "bow": pose_bow, "kneel": pose_kneel,
         "cross_spin": pose_cross_spin, "block": pose_block, "scooter": pose_scooter}
POSE_SECONDS = {"meditate": 0.8, "rise": 1.0, "kick": 0.6, "spin_kick": 0.6, "throw": 0.6, "slam_ground": 0.8, "backflip": 0.6,
                "frontflip": 0.6, "breath": 0.8, "palms_up": 0.8, "arms_v": 1.0, "jabs": 0.7, "bow": 1.0, "kneel": 1.5, "cross_spin": 1.5,
                "block": 0.8, "scooter": 0.5}


ARM_REST = {"R": 0.0, "L": 0.0}  # [avl-art] the turn (degrees about Y) that brings each drawn arm straight down (glb_main)
ARM_WIDE, ARM_TO = 25.0, 15.0  # [avl-art] an arm drawn wider than this (an A-pose picture) moves as if drawn at ARM_TO


def hanging(P, keep=0.0):
    """[avl-art] arm turns made for an arm that hangs straight down: each arm's drawn angle (ARM_REST) is taken out first, all but
    `keep` degrees (the upper arm turned down, the forearm's turns made about that straightened arm)"""
    for s in "RL":
        c = math.copysign(max(0.0, abs(ARM_REST[s]) - keep), ARM_REST[s])
        P[f"upperarm_{s}"] = P.get(f"upperarm_{s}", []) + [("Y", c)]
        P[f"forearm_{s}"] = [("Y", -c)] + P.get(f"forearm_{s}", []) + [("Y", c)]
    P["hung"] = True
    return P


def narrowed(P):
    """[avl-art] every clip: arms drawn wider than ARM_WIDE move as if drawn at ARM_TO (the poses were made for arms that hang
    slightly out); a pose made with hanging() is straightened already"""
    if P.get("hung") or max(abs(a) for a in ARM_REST.values()) <= ARM_WIDE:
        return P
    return hanging(P, ARM_TO)


def idle_pose(kind, t, robe=False):
    """[U-719] the idle of a character (a loop): bounce (light on the toes), planted (feet wide and flat, the head tilted to listen),
    still (utterly still, chin up), guard (fists up, weight back), jitter (quick head turns, a hop), behind_back (the hands behind the
    back, rocking), sway (loose, flowing, the hands near the waist)"""
    s = math.sin(2 * math.pi * t)
    P = body_pose("idle", t, "", robe)
    if kind == "bounce":
        b = abs(math.sin(4 * math.pi * t))
        P.update(dz=0.012 * b, head=[("X", -1.0 * s), ("Z", 6 * math.sin(2 * math.pi * t + 1))], foot_R=[("X", 15 * b)], foot_L=[("X", 15 * b)],
                 shin_R=[("X", 8 * b)], shin_L=[("X", 8 * b)])
    elif kind == "planted":
        P.update(thigh_R=[("Y", -10)], thigh_L=[("Y", 10)], head=[("Z", 10 + 2 * s), ("X", 4)], spine=[("X", 2 + 0.6 * s)],
                 upperarm_R=[("Y", 12), ("X", 3 * s)], upperarm_L=[("Y", -12), ("X", -3 * s)], dz=-0.01, floor=True)
    elif kind == "still":
        P.update(chest=[("X", 0.4 * s)], spine=[("X", 0.2 * s)], head=[("X", -4), ("Z", 3 * s)], upperarm_R=[("Y", 4)], upperarm_L=[("Y", -4)],
                 forearm_R=[("X", -4)], forearm_L=[("X", -4)])
    elif kind == "guard":
        P.update(upperarm_R=[("Y", 15), ("X", -45 + 3 * s)], upperarm_L=[("Y", -15), ("X", -55 - 3 * s)], forearm_R=[("X", -100)],
                 forearm_L=[("X", -105)], thigh_L=[("X", -12)], thigh_R=[("X", 8)], shin_L=[("X", 12)], spine=[("X", 4)], hips=[("Z", 3 * s)],
                 dz=-0.01, floor=True)
    elif kind == "jitter":
        h = max(0.0, math.sin(8 * math.pi * t)) ** 4
        P.update(head=[("Z", 18 * math.sin(6 * math.pi * t)), ("X", -4)], dz=0.015 * h, chest=[("Z", 4 * math.sin(6 * math.pi * t))])
    elif kind == "behind_back":
        # [avl-art] the elbows out and a little back, the hands meeting behind the waist (it turned the forearms forward and out:
        # the hands stood 0.7 m out at the sides)
        P.update(hanging({"upperarm_R": [("Y", 40), ("X", 15)], "upperarm_L": [("Y", -40), ("X", 15)],
                          "forearm_R": [("Z", 40), ("Y", -100), ("X", -20)], "forearm_L": [("Z", -40), ("Y", 100), ("X", -20)]}),
                 spine=[("X", 2 * s)], head=[("X", 3 * s)])
    elif kind == "sway":
        P.update(hips=[("Z", 4 * s)], chest=[("Z", -5 * s)], upperarm_R=[("Y", 10), ("X", -20 + 4 * s)], upperarm_L=[("Y", -10), ("X", -20 - 4 * s)],
                 forearm_R=[("X", -50)], forearm_L=[("X", -50)])
    return P


def clip_pose(name, spec, t, robe=False):
    """[U-719] one pose of a champion's own clip: spec = a casting style (STYLE_KEYS: the style's cast, or its autoattack for attack /
    attack2 / crit), a pose of POSES, an idle variant (for idle), or another clip's motion (dash, recall …)"""
    if name == "idle":
        return idle_pose(spec, t, robe)
    if spec in STYLE_KEYS:
        return body_pose(name if name in ("attack", "attack2", "crit") else "cast", t, spec, robe)
    if spec in POSES:
        return POSES[spec](t)
    return body_pose(spec if spec in GLB_SECONDS else name, t, "", robe)


def paint(ob, pictures, png, tex_px, side_only=(), inset=0.0):
    """the body's paint: each picture projected along its own axis (front −y, back +y, side ±x), blended by the way the surface faces
    (the side paint only where nothing stands between the surface and that side) → baked into ONE atlas (glb_export.bake_emit).
    pictures: name ("front", "back", "side") → (image, a function: corner points → u, v). [avl-art] side_only: these pieces (the
    mesh's "piece" attribute) take the side picture alone (an animal's legs: in its front and back pictures two legs drawn close
    are one block with the gap between them, and that white was painted on the legs); inset (metres): where such a leg faces
    forward or back, the side picture is read that far inside its outline (the side picture has no front of a leg: read on the
    drawn outline, it was black and white streaks)"""
    import glb_export
    from mathutils import Vector
    from mathutils.bvhtree import BVHTree
    me = ob.data
    v = np.array([vt.co[:] for vt in me.vertices])
    n = np.array([vt.normal[:] for vt in me.vertices])
    bvh = BVHTree.FromObject(ob, bpy.context.evaluated_depsgraph_get())
    wf, wb, ws = np.maximum(-n[:, 1], 0) ** 3, np.maximum(n[:, 1], 0) ** 3, np.abs(n[:, 0]) ** 3
    if "side" not in pictures:
        ws[:] = 0.0
    elif not side_only:  # [avl-art] (an animal: its legs beside the body hid its flank, and the front picture stretched along it was a dark band)
        for i in np.nonzero(np.abs(n[:, 0]) > 0.15)[0]:  # (an arm beside the body hides its flank from the side picture)
            d = Vector((float(np.sign(n[i, 0])), 0.0, 0.0))
            if bvh.ray_cast(Vector(v[i]) + d * 0.004, d)[0] is not None:
                ws[i] = 0.0
    if side_only and "piece" in me.attributes:
        pc = np.empty(len(v), np.int32)
        me.attributes["piece"].data.foreach_get("value", pc)
        leg = np.isin(pc, side_only)
        wf[leg], wb[leg], ws[leg] = 0.0, 0.0, 1.0
        v_side = v.copy()
        v_side[leg, 1] -= n[leg, 1] * inset  # (front −y: read further back; back: further forward)
    tot = wf + wb + ws + 1e-6
    col = me.color_attributes.new("wts", "FLOAT_COLOR", "POINT")
    col.data.foreach_set("color", np.stack([wf / tot, wb / tot, ws / tot, np.ones(len(v))], axis=1).astype(np.float32).ravel())
    loops = np.empty(len(me.loops), np.int64)
    me.loops.foreach_get("vertex_index", loops)
    m = bpy.data.materials.new("paint")
    m.use_nodes = True
    nt = m.node_tree
    nt.nodes.clear()
    emit = nt.nodes.new("ShaderNodeEmission")
    nt.links.new(emit.outputs[0], nt.nodes.new("ShaderNodeOutputMaterial").inputs["Surface"])
    wts = nt.nodes.new("ShaderNodeVertexColor")
    wts.layer_name = "wts"
    sep = nt.nodes.new("ShaderNodeSeparateColor")
    nt.links.new(wts.outputs["Color"], sep.inputs[0])
    total = None
    for ch, (name, (img, fn)) in enumerate(pictures.items()):
        pos = v_side if name == "side" and side_only and "piece" in me.attributes else v
        me.uv_layers.new(name=name).data.foreach_set("uv", fn(pos[loops]).astype(np.float32).ravel())
        uvn = nt.nodes.new("ShaderNodeUVMap")
        uvn.uv_map = name
        tex = nt.nodes.new("ShaderNodeTexImage")
        tex.image, tex.interpolation, tex.extension = img, "Cubic", "EXTEND"
        nt.links.new(uvn.outputs[0], tex.inputs["Vector"])
        part = nt.nodes.new("ShaderNodeVectorMath")
        part.operation = "SCALE"
        nt.links.new(tex.outputs["Color"], part.inputs[0])
        nt.links.new(sep.outputs[ch], part.inputs["Scale"])
        if total is not None:
            add = nt.nodes.new("ShaderNodeVectorMath")
            add.operation = "ADD"
            nt.links.new(total, add.inputs[0])
            nt.links.new(part.outputs[0], add.inputs[1])
            part = add
        total = part.outputs[0]
    nt.links.new(total, emit.inputs["Color"])
    me.materials.clear()
    me.materials.append(m)
    glb_export.bake_emit(ob, tex_px, png)


def _proj(pic, axis, flip, H):
    """a picture's projection: metres → that picture's grid (its figure is H tall) → u, v (axis 0: across x, 1: across y)"""
    gh_, gw_ = pic["mask"].shape
    k = H / (pic["bottom"] - pic["top"] + 1)
    return lambda p: np.stack([(pic["mid"] + flip * p[:, axis] / k) / gw_, 1.0 - (pic["bottom"] + 1 - p[:, 2] / k) / gh_], axis=1)


def glb_main(job):
    """[U-667] the front picture (+ its back and side pictures) → the body, its skeleton, skin and animations → <id>.glb, and the far
    model <id>_lod.glb (job "kind" quad: an animal from its side picture, quad_main)"""
    bpy.ops.wm.read_factory_settings(use_empty=True)
    if job.get("kind") == "quad":
        return quad_main(job)
    H, gw = job["height"], job.get("grid", 150)
    global NECK, TORSO, REACH
    if job.get("child"):  # [U-719] a child's proportions
        NECK, TORSO, REACH = CHILD_NECK, CHILD_TORSO, CHILD_REACH
    front = cutout(job["picture"], gw)
    back = cutout(job["back"], gw) if os.path.exists(job.get("back", "")) else None
    side = cutout(job["side"], gw, "torso") if os.path.exists(job.get("side", "")) else None
    if back:
        front = trimmed(front, back)
    prof = profile(front, H, side)
    J, arms, tw, robe = skeleton(front, H, prof)
    for s in "RL":  # [avl-art] the turn that brings each drawn arm straight down (hanging())
        (sx, _, sz), (tx, _, tz) = J[f"upperarm_{s}"][0], J[f"arm{s}"][0]
        ARM_REST[s] = math.degrees(math.atan((tx - sx) / max(1e-6, sz - tz)))
    v, faces, piece = relief(front, prof, arm_pieces(front, prof, arms, tw))
    lo, hi = float(v[:, 1].min()), float(v[:, 1].max())  # (a tail, a cape, long hair behind: the origin moves just as far toward the
    shift = (lo + hi) / 2 - np.clip((lo + hi) / 2, -0.15 * (hi - lo), 0.15 * (hi - lo))  # middle as the asset rule wants)
    if shift:
        v[:, 1] -= shift
        J = {k: tuple((p[0], p[1] - shift, p[2]) for p in hj) for k, hj in J.items()}
    for pic in (front, back, side):  # (the white background must never reach the paint)
        if pic:
            bleed(pic["img"], pic["px"], pic["mask"])
    pictures = {"front": (front["img"], _proj(front, 0, 1, H)), "back": (back["img"], _proj(back, 0, -1, H)) if back else (front["img"], _proj(front, 0, 1, H))}
    if side:
        on_side = _proj(side, 1, 1, H)
        pictures["side"] = (side["img"], lambda p: on_side(p + np.array([0.0, shift, 0.0])))  # (the picture where the body was drawn)
    clips = {anim: (secs, lambda t, a=anim: narrowed(body_pose(a, t, job.get("style", ""), robe))) for anim, secs in GLB_SECONDS.items()}
    for name, spec in job.get("clips", {}).items():  # [U-719] the champion's own clips (cast_w … cast_y, idle, attack …)
        secs = POSE_SECONDS.get(spec, GLB_SECONDS.get(name, GLB_SECONDS["cast"]))
        if name in ("idle", "attack", "attack2", "crit"):
            secs = GLB_SECONDS[name]  # (the game times these: a loop, a blow at STRIKE)
        clips[name] = (secs, lambda t, n=name, sp=spec: narrowed(clip_pose(n, sp, t, robe)))
    rigged_glb(job, v, faces, piece, pictures, BONES, J, lambda vv, pc: skin_weights(vv, pc, J, arms, tw, robe, H), clips, GLB_TRIS, LOD_TRIS)


def rigged_glb(job, v, faces, piece, pictures, bones, J, weigh, clips, tris, lod_tris, side_only=(), inset=0.0):
    """[U-667] the shared rest of every body made from pictures: the mesh (each vertex's piece), thinned to `tris`, painted from the
    pictures into one atlas, an armature (bones: name → parent; J: name → (head, tail)), skin weights (weigh(vertices, pieces) → bone →
    weight), one action per clip (name → (seconds, pose(t))), the .glb and the far model on `lod_tris` triangles; side_only, inset:
    paint()"""
    from mathutils import Matrix, Vector
    import glb_export
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    glb_export.gpu(sc)  # [U-667]
    H = job["height"]
    me = bpy.data.meshes.new("body")
    me.from_pydata(v.tolist(), [], faces)
    me.validate()
    ob = bpy.data.objects.new("body", me)
    sc.collection.objects.link(ob)
    me.attributes.new("piece", "INT", "POINT").data.foreach_set("value", piece.astype(np.int32))
    glb_export.select([ob])
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.mesh.normals_make_consistent(inside=False)
    bpy.ops.object.mode_set(mode="OBJECT")
    ob = glb_export.thinned(ob, tris)  # (thinned where the surface is flat: the outline and the folds keep their detail)
    for p in ob.data.polygons:
        p.use_smooth = True
    paint(ob, pictures, os.path.join(job["work"], "atlas.png"), job.get("tex", 2048), side_only, inset)

    arm_data = bpy.data.armatures.new("rig")
    arm = bpy.data.objects.new("rig", arm_data)
    sc.collection.objects.link(arm)
    glb_export.select([arm])
    bpy.ops.object.mode_set(mode="EDIT")
    for name in bones:
        b = arm_data.edit_bones.new(name)
        b.head, b.tail = Vector(J[name][0]), Vector(J[name][1])
        if (b.tail - b.head).length < 0.01:
            b.tail = b.head + Vector((0, 0, 0.05))
    for name, parent in bones.items():
        if parent:
            arm_data.edit_bones[name].parent = arm_data.edit_bones[parent]
    bpy.ops.object.mode_set(mode="OBJECT")
    vv = np.array([vt.co[:] for vt in ob.data.vertices])
    pc = np.empty(len(vv), np.int32)
    ob.data.attributes["piece"].data.foreach_get("value", pc)
    ob.data.attributes.remove(ob.data.attributes["piece"])
    for name, wt in weigh(vv, pc).items():
        vg = ob.vertex_groups.new(name=name)
        for i in np.nonzero(wt > 0.004)[0]:
            vg.add([int(i)], float(wt[i]), "REPLACE")
    ob.parent = arm
    ob.modifiers.new("rig", "ARMATURE").object = arm

    arm.animation_data_create()  # every animation one action, keyed every 1 / GLB_FPS s (a loop ends on its first pose)
    sc.render.fps = GLB_FPS
    rest = {b.name: b.matrix_local.to_3x3() for b in arm_data.bones}
    dg = bpy.context.evaluated_depsgraph_get()

    def set_pose(pose, lift):
        for pb in arm.pose.bones:
            pb.rotation_mode = "QUATERNION"
            r = Matrix.Identity(3)
            for axis, deg in pose.get(pb.name, []):
                r = r @ Matrix.Rotation(math.radians(deg), 3, axis)
            B = rest[pb.name]
            pb.rotation_quaternion = (B.inverted() @ r @ B).to_quaternion()
            pb.location = (0, 0, 0)
        arm.pose.bones["root"].location = rest["root"].inverted() @ Vector((0, 0, lift))
    keyed = {}
    for anim, (secs, pose_at) in clips.items():  # (every pose measured before the rig has any action or track: nothing but the pose moves it)
        n = max(2, round(secs * GLB_FPS))
        poses = [pose_at(f / n) for f in range(n + 1)]
        lifts = []
        for pose in poses:
            lift = pose["dz"] * H
            if pose["floor"]:  # the lowest corner of the posed body onto the ground
                set_pose(pose, 0.0)
                dg.update()
                low = min(vt.co.z for vt in ob.evaluated_get(dg).to_mesh().vertices)
                ob.evaluated_get(dg).to_mesh_clear()
                lift = max(lift, -low) if pose["dz"] < 0 else lift - low
            lifts.append(lift)
        keyed[anim] = (poses, lifts)
        print(f"LIFT {anim} {min(lifts):+.3f} … {max(lifts):+.3f} m", flush=True)
    for anim, (poses, lifts) in keyed.items():
        act = bpy.data.actions.new(anim)
        arm.animation_data.action = act
        for f, (pose, lift) in enumerate(zip(poses, lifts)):
            set_pose(pose, lift)
            for pb in arm.pose.bones:
                pb.keyframe_insert("rotation_quaternion", frame=f)
            arm.pose.bones["root"].keyframe_insert("location", frame=f)
        track = arm.animation_data.nla_tracks.new()  # (stored on its own track, so every action is exported)
        track.name = anim
        track.strips.new(anim, 0, act)
        arm.animation_data.action = None
    for pb in arm.pose.bones:
        pb.rotation_quaternion, pb.location = (1, 0, 0, 0), (0, 0, 0)
    glb_export.export(job["glb"], ob, arm)
    if job.get("lod"):  # the far model: the same skeleton, skin and animations on fewer triangles, half the texture
        img = ob.data.materials[0].node_tree.nodes["Image Texture"].image
        img.scale(img.size[0] // 2, img.size[1] // 2)
        glb_export.export(job["lod"], glb_export.thinned(ob, lod_tris), arm)


# [U-667] ANIMALS (companions): the same way from the SIDE picture — the body's outline from the side (its width row by row from the
# front picture), the legs cut off below the belly as pieces of their own and set left and right, a quadruped skeleton (root, hips,
# spine, chest, neck, head, tail1/2, front / hind upper and lower leg on each side), the side / front / back pictures blended as paint.
QUAD_SECONDS = {"idle": 2.4, "walk": 1.0, "run": 0.6, "attack": 0.7, "death": 1.2, "cast": 0.8}  # [avl-art] cast: a champion's skills
QUAD_TRIS, QUAD_LOD = 9000, 3000
QUAD_BONES = {"root": None, "hips": "root", "spine": "hips", "chest": "spine", "neck": "chest", "head": "neck", "tail1": "hips", "tail2": "tail1",
              **{f"{e}_{p}_{s}": (("chest" if e == "front" else "hips") if p == "upper" else f"{e}_upper_{s}")
                 for e in ("front", "hind") for p in ("upper", "lower") for s in "RL"}}
LEG_PIECES = {1: ("front", "R"), 2: ("front", "L"), 3: ("hind", "R"), 4: ("hind", "L")}


def _rows_split(cells):
    """[avl-art] two legs drawn touching (one piece of leg as wide as two): each row split at its middle → the front and the back one"""
    split = np.zeros_like(cells)
    for r in np.nonzero(cells.any(axis=1))[0]:
        cs = np.nonzero(cells[r])[0]
        split[r, :int(np.ceil((cs[0] + cs[-1] + 1) / 2))] = True
    return [cells & split, cells & ~split]


def quad_legs(S, prof, H):
    """the side figure's legs: cells under the belly (the lowest row where the middle of the body is one run again), each group that
    stands on the ground. → piece per cell (0 body, 1 / 2 front, 3 / 4 hind legs, −1 a crumb), the belly's height. [avl-art] Each
    leg is a piece of its own found strictly under the belly (the band over it joined all legs and a tail curled down to the ground
    into one slab, set left and right: Geet and Ruhi stood on eight legs); a piece of leg 1.6 times as wide as the narrowest is two
    legs drawn touching, split row by row (Ruhi's two front legs were one thick leg); front and hind by their order along the
    body: of four the two foremost, of fewer they part at the widest gap (by the body's middle a far hind leg stepping forward was
    a front leg); two legs of a pair: 1 / 3 the right one, 2 / 4 the left one, one (a pair drawn
    overlapping): 1 / 3 on both sides; a piece behind the body's rump (a tail) stays with the body; above the shin a leg widens by a
    cell a row and by its own width at most (a tail hanging beside a hind leg stays with the body); each leg goes up into the body by
    the band (0.03 H)"""
    m, bottom, cx = S["mask"], S["bottom"], S["mid"]
    z = prof["z"]
    cols = np.nonzero(m.any(axis=0))[0]
    c0, c1 = int(cols[0] + 0.15 * (cols[-1] - cols[0])), int(cols[-1] - 0.15 * (cols[-1] - cols[0]))
    belly = 0.35 * H
    for r in range(bottom, -1, -1):  # (from the ground up)
        if z[r] < 0.12 * H:
            continue
        row = m[r, c0:c1 + 1]
        runs = int(np.sum(row[1:] & ~row[:-1]) + row[0])
        if runs == 1 and row.sum() > 0.5 * (c1 - c0):
            belly = float(z[r])
            break
    piece = np.where(m, 0, -1).astype(np.int8)
    rb = int(np.nonzero(z >= belly)[0].max())  # (the belly's row: the body's run there, from its front to its rump)
    edges = np.flatnonzero(np.diff(np.concatenate(([0], m[rb].astype(int), [0]))))
    runs = list(zip(edges[::2], edges[1::2] - 1))
    x0, x1 = next(((a, b) for a, b in runs if a <= cx <= b), max(runs, key=lambda ab: ab[1] - ab[0]))
    shin = 0.45 * belly  # (drawn legs touch higher up; the lower legs part)
    x0 = int(x0 - 0.15 * (x1 - x0))  # [avl-art] (a front leg may step out before the chest: the monkey-cat's had no leg)
    lab, sizes = labels(m & (z[:, None] < shin))
    found = []
    for i in range(1, len(sizes)):
        cells = lab == i
        rows, cs = np.nonzero(cells)
        # on the ground (a far paw is drawn a little higher) and under the body: a leg; behind the rump: a tail curled down
        if sizes[i] >= 6 and z[rows.max()] <= 0.15 * H and x0 <= cs.mean() <= x1:
            rs = cells[np.unique(rows)]
            two = float(np.mean(np.sum(rs[:, 1:] & ~rs[:, :-1], axis=1) + rs[:, 0] >= 2))  # (rows where it is two runs)
            found.append((cells, float(np.median(rs.sum(axis=1))), two))
    narrow = min((w for _c, w, _t in found), default=0.0)
    legs = [(int(p.sum()), float(np.nonzero(p)[1].mean()), p) for cells, w, two in found  # [avl-art] or two runs in a quarter of its
            for p in (_rows_split(cells) if (w >= 1.6 * narrow or two >= 0.25) and len(found) < 4 else [cells])]  # rows (crossing)
    big = sorted(sorted(legs, key=lambda g: -g[0])[:4], key=lambda g: g[1])  # (the four biggest, front to back)
    if len(big) == 4:  # front and hind by their order along the body
        cut = 2
    else:
        cut = 1 + int(np.argmax(np.diff([g[1] for g in big]))) if len(big) > 1 else int(bool(big) and big[0][1] < (x0 + x1) / 2)
    for k, group in ((1, big[:cut]), (3, big[cut:])):
        two = sorted(sorted(group, key=lambda g: -g[0])[:2], key=lambda g: g[1])  # (front to back: right, left)
        for _n2, mx, cells in group:  # (a third one joins the nearer)
            piece[cells] = k + min(range(len(two)), key=lambda j: abs(two[j][1] - mx))
    for _n2, mx, cells in legs:  # (a smaller one joins the nearest leg)
        if big and not any(cells is g[2] for g in big):
            piece[cells] = piece[min(big, key=lambda g: abs(g[1] - mx))[2]].max()
    # each leg's columns at the top of its lower part: above the shin it may widen by its own width to each side
    span = {}
    for k in range(1, 5):
        r, c = np.nonzero((piece == k) & (z[:, None] < shin) & (z[:, None] >= shin - 0.04 * H))
        if c.size:
            span[k] = (2 * c.min() - c.max() - 1, 2 * c.max() - c.min() + 1)
    lo = np.array([span.get(k, (0, 0))[0] for k in range(5)])
    hi = np.array([span.get(k, (0, -1))[1] for k in range(5)])
    # up to the belly: a cell takes the leg under it, else (under the body) the leg cell beside it in its run; then up into the
    # body by the band (0.03 H) only straight over a leg
    cs = np.arange(m.shape[1])
    under = (cs >= x0) & (cs <= x1)
    for r in range(len(z) - 2, -1, -1):
        if z[r] >= belly + 0.03 * H:
            break
        if z[r] < shin:
            continue
        row = np.where(m[r] & (piece[r] == 0) & (piece[r + 1] > 0), piece[r + 1], piece[r])
        if z[r] < belly:
            left, right = np.concatenate(([0], row[:-1])), np.concatenate((row[1:], [0]))
            grow = np.where(left > 0, left, right).astype(int)
            ok = (grow > 0) & (cs >= lo[grow]) & (cs <= hi[grow])
            row = np.where(m[r] & (row == 0) & ok & under, grow, row)
        piece[r] = row
    return piece, belly


def quad_main(job):
    """[U-667] an animal: job picture = its SIDE picture (facing left), front / back = its front and back pictures"""
    H, gw = job["height"], job.get("grid", 160)
    S = cutout(job["picture"], gw, ground=True)
    F = cutout(job["front"], gw, ground=True)
    B = cutout(job["back"], gw, ground=True) if os.path.exists(job.get("back", "")) else None
    # the width row by row from the front picture: mirrored, its right is the side picture's near side (the animal's left, +x)
    prof = profile(S, H, {**F, "mask": F["mask"][:, ::-1].copy(), "mid": F["mask"].shape[1] - F["mid"]})
    piece, belly = quad_legs(S, prof, H)
    scale, z_rows = prof["scale"], prof["z"]
    ys, xs = np.nonzero(piece >= 0)
    X = (xs + 0.5 - S["mid"]) * scale  # (along the body: − = the front)
    Z = z_rows[ys]
    body_rows = (z_rows > belly) & (z_rows < belly + 0.25 * H)
    half_w = float(np.median(prof["half"][body_rows])) if body_rows.any() else 0.15 * H
    # [avl-art] the body keeps the band its legs go up into (no notches where they meet)
    parts = [relief(S, prof, np.where((piece == 0) | ((piece > 0) & (z_rows[:, None] >= belly)), 0, -1))]
    tags = [np.zeros(len(parts[0][0]), int)]
    leg_x = {}
    for k, end in ((1, "front"), (3, "hind")):  # each leg group twice: right (relief +y = the body's −x) and left
        if not (piece == k).any():
            continue
        ons = [piece == k, piece == (k + 1 if (piece == k + 1).any() else k)]  # [avl-art] two legs seen: one on each side
        ths = [np.where(on, thickness(on), 0.0) for on in ons]
        off = max(0.55 * half_w, 0.85 * max(float(th.max()) for th in ths) * scale + 0.02)
        for (sgn, tag), on, th in zip(((1, k), (-1, k + 1)), ons, ths):
            tmax = th.max(axis=1)
            leg_x[tag] = (float(X[on[ys, xs]].mean()), off)
            lp = {"scale": scale, "z": z_rows, "tmax": tmax, "yc": np.full(len(z_rows), sgn * off), "half": 0.85 * tmax * scale}
            lv, lf, _ = relief(S, lp, np.where(on, k, -1))
            parts.append((lv, lf, None))
            tags.append(np.full(len(lv), tag))
    verts, faces, base = [], [], 0
    for (pv, pf, _), _t in zip(parts, tags):
        verts.append(pv)
        faces += [tuple(i + base for i in f) for f in pf]
        base += len(pv)
    v = np.concatenate(verts)
    v = np.stack([-v[:, 1], v[:, 0], v[:, 2]], axis=1)  # (side-picture space → the model: the front −y, the left +x)
    tag = np.concatenate(tags)
    for pic in (F, B):
        if pic:
            bleed(pic["img"], pic["px"], pic["mask"])
    bleed(S["img"], S["px"], S["mask"], erode=6, erode_rows=z_rows < belly + 0.03 * H)  # [avl-art] (the legs: bleed())
    pictures = {"front": (F["img"], _proj(F, 0, 1, H)), "back": (B["img"], _proj(B, 0, -1, H)) if B else (F["img"], _proj(F, 0, 1, H)),
                "side": (S["img"], _proj(S, 1, 1, H))}
    # the skeleton along the body (the middle height of the body at a place along it)
    body = piece[ys, xs] == 0
    bx, bz = X[body], Z[body]
    x_front, x_back = float(bx.min()), float(bx.max())
    L = x_back - x_front

    def mid_z(x):
        near = np.abs(bx - x) < 0.6 * scale + 0.01 * L
        return float((bz[near].min() + bz[near].max()) / 2) if near.any() else belly + 0.1 * H
    xf = (leg_x[1][0] + leg_x[2][0]) / 2 if 1 in leg_x else x_front + 0.25 * L
    xh = (leg_x[3][0] + leg_x[4][0]) / 2 if 3 in leg_x else x_back - 0.25 * L
    neck_x = xf - 0.12 * (xh - xf)
    head_x = x_front + 0.45 * (neck_x - x_front)
    tail = x_back - xh > 0.18 * L
    tail_x = xh + 0.35 * (x_back - xh)
    pt = lambda y, zz: (0.0, y, zz)  # noqa: E731
    J = {"root": ((0, 0, 0), (0, 0, 0.1 * H)), "hips": (pt(xh, mid_z(xh)), pt((xh + xf) / 2, mid_z((xh + xf) / 2))),
         "spine": (pt((xh + xf) / 2, mid_z((xh + xf) / 2)), pt(xf, mid_z(xf))), "chest": (pt(xf, mid_z(xf)), pt(neck_x, mid_z(neck_x))),
         "neck": (pt(neck_x, mid_z(neck_x)), pt(head_x, mid_z(head_x))), "head": (pt(head_x, mid_z(head_x)), pt(x_front, mid_z(x_front))),
         "tail1": (pt(tail_x, mid_z(tail_x)), pt((tail_x + x_back) / 2, mid_z((tail_x + x_back) / 2))),
         "tail2": (pt((tail_x + x_back) / 2, mid_z((tail_x + x_back) / 2)), pt(x_back, mid_z(x_back)))}
    knee = 0.5 * belly
    for k, (end, side) in LEG_PIECES.items():
        y, off = leg_x.get(k, (xf if end == "front" else xh, half_w))  # [avl-art] each leg at its own place along the body
        x = -off if side == "R" else off
        J[f"{end}_upper_{side}"] = ((x, y, belly + 0.02 * H), (x, y, knee))
        J[f"{end}_lower_{side}"] = ((x, y, knee), (x, y, 0.02 * H))

    def weigh(vv, pc):
        W = {}
        yv, zv = vv[:, 1], vv[:, 2]
        for k, (end, side) in LEG_PIECES.items():
            on = (pc == k).astype(float)
            lower = 1 - smooth(knee - 0.04 * H, knee + 0.04 * H, zv)
            W[f"{end}_upper_{side}"], W[f"{end}_lower_{side}"] = on * (1 - lower), on * lower
        rest = (pc == 0).astype(float)
        W["head"] = rest * (1 - smooth(head_x - 0.03 * L, head_x + 0.03 * L, yv))
        W["neck"] = rest * (1 - smooth(neck_x - 0.04 * L, neck_x + 0.04 * L, yv)) - W["head"]
        W["tail1"] = rest * smooth(tail_x - 0.03 * L, tail_x + 0.03 * L, yv) if tail else np.zeros(len(vv))
        W["tail2"] = W["tail1"] * smooth(tail_x + 0.2 * (x_back - tail_x), tail_x + 0.4 * (x_back - tail_x), yv)
        W["tail1"] = W["tail1"] - W["tail2"]
        trunk = rest - W["head"] - W["neck"] - W["tail1"] - W["tail2"]
        W["chest"] = trunk * (1 - smooth(xf + 0.1 * (xh - xf), xf + 0.35 * (xh - xf), yv))
        W["hips"] = trunk * smooth(xh - 0.35 * (xh - xf), xh - 0.1 * (xh - xf), yv)
        W["spine"] = trunk - W["chest"] - W["hips"]
        return {k_: np.clip(w, 0, 1) for k_, w in W.items()}
    clips = {anim: (secs, lambda t, a=anim: quad_pose(a, t)) for anim, secs in QUAD_SECONDS.items()}
    rigged_glb(job, v, faces, tag, pictures, QUAD_BONES, J, weigh, clips, QUAD_TRIS, QUAD_LOD, side_only=(1, 2, 3, 4),
               inset=2.0 * scale)


def quad_pose(anim, t):
    """[U-667] an animal's pose (t 0 … 1), like body_pose: forward = −y, a negative X turn swings a leg forward, a positive one bends
    the neck down"""
    P = {"dz": 0.0, "floor": False}
    s, c = math.sin(2 * math.pi * t), math.cos(2 * math.pi * t)
    if anim == "idle":  # breathing, looking round, the tail swaying
        P.update(chest=[("X", 1.0 * s)], neck=[("Z", 6 * math.sin(2 * math.pi * t + 1))], head=[("X", -3 * s)],
                 tail1=[("Z", 8 * s)], tail2=[("Z", 12 * math.sin(2 * math.pi * t - 0.8))])
    elif anim in ("walk", "run"):
        run = anim == "run"
        sw, bend = (38, 55) if run else (22, 35)
        # walk: the diagonal legs together; run: a bound (the front pair, then the hind pair)
        phase = {"front_R": 0.0, "hind_L": 0.0 if not run else math.pi, "front_L": math.pi if not run else 0.0, "hind_R": math.pi}
        for leg, ph in phase.items():
            end, side = leg.split("_")
            a = 2 * math.pi * t + ph
            P[f"{end}_upper_{side}"] = [("X", -sw * math.sin(a))]
            P[f"{end}_lower_{side}"] = [("X", (bend if end == "front" else -bend) * max(0.0, math.sin(a - 0.9)))]
        P["spine"] = [("X", (6 if run else 1.5) * c)]
        P["neck"] = [("X", (5 if run else 3) * math.sin(4 * math.pi * t))]
        P["tail1"] = [("Z", 10 * s), ("X", -8 if run else 0)]
        P["tail2"] = [("Z", 14 * math.sin(2 * math.pi * t - 0.8))]
        P["dz"], P["floor"] = (0.03 if run else 0.01) * abs(c), True
    elif anim == "attack":  # a lunge with the head: it lands at STRIKE of the clip
        q = math.sin(math.pi * min(1.0, t * 1.2))
        P.update(neck=[("X", 22 * q)], head=[("X", -12 * q)], front_upper_R=[("X", -18 * q)], front_upper_L=[("X", -10 * q)],
                 hind_upper_R=[("X", 10 * q)], hind_upper_L=[("X", 10 * q)], tail1=[("X", -12 * q)], floor=True)
    elif anim == "cast":  # [avl-art] a four-legged champion's skill: it rears up on the hind legs, the forepaws up, then down
        q = math.sin(math.pi * min(1.0, t * 1.15))
        P.update(root=[("X", -24 * q)], front_upper_R=[("X", -50 * q)], front_upper_L=[("X", -40 * q)], front_lower_R=[("X", 35 * q)],
                 front_lower_L=[("X", 30 * q)], neck=[("X", -12 * q)], head=[("X", -6 * q)], tail1=[("X", 14 * q)], floor=True)
    elif anim == "death":  # it rolls onto its side, the legs go limp
        q = min(1.0, t * 1.15)
        q = q * q * (3 - 2 * q)
        P.update(root=[("Y", 85 * q)], neck=[("X", 25 * q)], **{f"{e}_lower_{s}": [("X", (25 if e == "front" else -25) * q)]
                                                                  for e in ("front", "hind") for s in "RL"}, floor=True)
    return P


def main():
    glb_main(json.load(open(sys.argv[sys.argv.index("--") + 1])))  # [U-667]


if __name__ == "__main__":  # [fanmodels] (tools/art/adopt_fan_model.py imports it)
    main()
