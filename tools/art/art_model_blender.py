"""[U-504] Champion art → a textured 3D model → sprite frames (run INSIDE Blender, called by tools/art/art_models.py).

    blender -b --factory-startup -P tools/art/art_model_blender.py -- job.json

The full-body front picture is cut out (flood fill of the plain background), its silhouette is inflated into a rounded,
closed body (thickness from the distance to the edge), the picture is the texture. Arms, legs, head and torso get soft
weights from the body's proportions; poses rotate them around their joints with numpy. Same camera + light as
every sheet (render_views.py); frames <anim>_<row>_<frame>.png.

[U-667] job "glb": <file> = the real 3D model instead of frames (glb_main): the body's depth from a SIDE picture, its back and sides
painted from the BACK / SIDE pictures (job "back", "side": tools/art/views_art.py), all three baked into one atlas; a skeleton found in
the silhouette (root, hips, spine, chest, neck, head, upperarm / forearm / hand and thigh / shin / foot on each side: _R = the body's
right; armR / armL = the fists, no skin); skin weights; every animation of GLB_SECONDS as an action (the [U-558] casting style of job "style" as cast / attack);
job "lod": the same body on about LOD_TRIS triangles (the far model).
"""
import json
import math
import os
import sys

import bpy
import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import frame_fit  # noqa: E402  [U-630]
import render_views  # noqa: E402  [U-663]



def load_picture(path):
    img = bpy.data.images.load(path)
    w, h = img.size
    px = np.empty(w * h * 4, dtype=np.float32)
    img.pixels.foreach_get(px)
    return img, px.reshape(h, w, 4)[::-1]  # row 0 = the top of the picture


def silhouette(px, gw):
    """the figure on a grid gw wide: flood fill from the border through background-like pixels, largest piece kept"""
    h, w = px.shape[:2]
    gh = int(gw * h / w)
    ys = (np.arange(gh) + 0.5) * h / gh
    xs = (np.arange(gw) + 0.5) * w / gw
    g = px[ys.astype(int)][:, xs.astype(int), :3]
    if px.shape[2] == 4 and px[..., 3].min() < 0.5:  # a picture with real transparency
        fg = px[ys.astype(int)][:, xs.astype(int), 3] > 0.5
    else:
        bg_col = np.median(np.concatenate([g[0], g[-1], g[:, 0], g[:, -1]]), axis=0)
        near = np.abs(g - bg_col).max(axis=2) < 0.10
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


def build(job):
    img, px = load_picture(job["picture"])
    mask = silhouette(px, job.get("grid", 150))
    gh, gw = mask.shape
    rows = np.where(mask.any(axis=1))[0]
    top, bottom = rows[0], rows[-1]
    H_cells = bottom - top + 1
    d = distance(mask)
    # thickness: round like a tube, limited so wide robes do not become barrels
    dmax = float(d.max())
    thick = 0.85 * np.sqrt(np.clip(d * (2.0 * dmax - d), 0, None)) * np.minimum(1.0, 0.55 + d / max(1.0, dmax))
    scale = job["height"] / float(H_cells)
    # feet centre = x 0
    foot = mask[bottom - int(H_cells * 0.12):bottom + 1].any(axis=0)
    cols = np.where(foot)[0]
    cx = (cols[0] + cols[-1]) / 2 if len(cols) else gw / 2
    index = {}
    verts, uvs, back_flags = [], [], []
    def vert(ix, iy, side):
        key = (ix, iy, side)
        if key in index:
            return index[key]
        # a grid corner: its thickness = the mean of the 4 cells around it (0 on the edge: front and back meet there)
        cells = [(iy - a, ix - b) for a in (0, 1) for b in (0, 1) if 0 <= iy - a < gh and 0 <= ix - b < gw]
        inside = all(mask[c] for c in cells) and len(cells) == 4
        t = float(np.mean([thick[c] for c in cells])) if inside else 0.0
        if t == 0.0 and side == 1:  # the edge: shared with the front
            return vert(ix, iy, 0)
        key = (ix, iy, side)
        index[key] = len(verts)
        verts.append(((ix - cx) * scale, (t if side else -t) * scale, (bottom + 1 - iy) * scale))
        uvs.append(((ix) / gw, 1.0 - iy / gh))
        back_flags.append(side)
        return index[key]
    faces, face_back = [], []
    for y in range(gh):
        for x in range(gw):
            if not mask[y, x]:
                continue
            a, b, c, e = vert(x, y, 0), vert(x + 1, y, 0), vert(x + 1, y + 1, 0), vert(x, y + 1, 0)
            faces.append((e, c, b, a))
            face_back.append(0)
            a, b, c, e = vert(x, y, 1), vert(x + 1, y, 1), vert(x + 1, y + 1, 1), vert(x, y + 1, 1)
            faces.append((a, b, c, e))
            face_back.append(1)
    return img, np.array(verts, dtype=np.float64), np.array(uvs, dtype=np.float32), faces, np.array(face_back), scale, mask, (top, bottom, cx), np.array(back_flags)


def bleed(img, px, mask, rounds=14):
    """the background colour must never reach the texture: outside the figure, repeat the nearest figure colours"""
    h, w = px.shape[:2]
    gh, gw = mask.shape
    # a little inside the silhouette too: its edge pixels are mixed with the background
    m = mask[(np.arange(h) * gh // h)][:, (np.arange(w) * gw // w)].copy()
    white = px[..., :3].min(axis=2) > 0.9
    m &= ~white | np.roll(m, 3, 0) & np.roll(m, -3, 0) & np.roll(m, 3, 1) & np.roll(m, -3, 1)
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


def hair_uv(px, mask, info):
    """a texel of the hair: among the head's pixels, the dark end (the back of the head is painted with it)"""
    top, bottom, cx = info
    h, w = px.shape[:2]
    gh, gw = mask.shape
    y0, y1 = int(top * h / gh), int((top + 0.14 * (bottom - top)) * h / gh)
    half = int(0.09 * (bottom - top) * w / gw)
    xc = int(cx * w / gw)
    box = px[y0:y1, max(0, xc - half):xc + half, :3]
    lum = box.mean(axis=2)
    keep = lum < 0.9
    if not keep.any():
        return 0.5, 1.0 - (y0 + 2) / h
    t = np.percentile(lum[keep], 25)
    ys, xs = np.where(keep & (np.abs(lum - t) < 0.02))
    i = len(ys) // 2
    return (max(0, xc - half) + xs[i]) / w, 1.0 - (y0 + ys[i]) / h


def smooth(e0, e1, v):
    t = np.clip((v - e0) / (e1 - e0), 0, 1)
    return t * t * (3 - 2 * t)


def weights(v, height, mask, info, scale):
    """soft body parts from proportions: arms outside the torso, legs under the hips, the head on top"""
    top, bottom, cx = info
    z = v[:, 2] / height
    x = v[:, 0]
    # torso half width: the narrowest figure width between the chest and the waist (the arms are outside it)
    widths = []
    for f in np.linspace(0.58, 0.74, 9):
        row = int(bottom - f * (bottom - top))
        col = np.where(mask[row])[0]
        if len(col):
            # the run of cells around the centre = the torso
            c = int(cx)
            l, r = c, c
            while l > 0 and mask[row, l - 1]:
                l -= 1
            while r < mask.shape[1] - 1 and mask[row, r + 1]:
                r += 1
            widths.append((r - l + 1) / 2 * scale)
    tw = float(np.clip(np.median(widths) if widths else 0.2 * height, 0.10 * height, 0.17 * height))
    w = {}
    arm_zone = smooth(0.40, 0.46, z) * (1 - smooth(0.84, 0.88, z))
    w["armR"] = smooth(tw * 0.9, tw * 1.35, -x) * arm_zone
    w["armL"] = smooth(tw * 0.9, tw * 1.35, x) * arm_zone
    leg = 1 - smooth(0.40, 0.52, z)
    w["legR"] = leg * smooth(0.0, 0.05 * height, -x + 0.02 * height)
    w["legL"] = leg * smooth(0.0, 0.05 * height, x + 0.02 * height)
    w["head"] = smooth(0.84, 0.88, z)
    w["spine"] = smooth(0.45, 0.70, z)
    joints = {"armR": (-tw, 0, 0.82 * height), "armL": (tw, 0, 0.82 * height), "legR": (-0.08 * height, 0, 0.50 * height),
              "legL": (0.08 * height, 0, 0.50 * height), "head": (0, 0, 0.85 * height), "spine": (0, 0, 0.48 * height)}
    return w, joints


def rot_x(a):
    c, s = math.cos(a), math.sin(a)
    return lambda p: np.stack([p[:, 0], p[:, 1] * c - p[:, 2] * s, p[:, 1] * s + p[:, 2] * c], axis=1)


def rotate(v, weight, joint, ax=0.0, ay=0.0):
    """rotate by weight × angle around a joint (x: swing forward / back; y: out to the side)"""
    out = v.copy()
    j = np.array(joint)
    p = v - j
    a = weight * ax
    if ax:
        c, s = np.cos(a), np.sin(a)
        y, z = p[:, 1] * c - p[:, 2] * s, p[:, 1] * s + p[:, 2] * c
        p = np.stack([p[:, 0], y, z], axis=1)
    if ay:
        b = weight * ay
        c, s = np.cos(b), np.sin(b)
        x, z = p[:, 0] * c + p[:, 2] * s, -p[:, 0] * s + p[:, 2] * c
        p = np.stack([x, p[:, 1], z], axis=1)
    return p + j


def spin(v, angle):
    """the whole body turned around the up axis"""
    c, s = math.cos(angle), math.sin(angle)
    return np.stack([v[:, 0] * c - v[:, 1] * s, v[:, 0] * s + v[:, 1] * c, v[:, 2]], axis=1)


def twist(v, weight, joint, az):
    """[U-558] turn around the up axis by weight × angle around a joint (the waist); positive turns the right shoulder back,
    away from the target"""
    j = np.array(joint)
    p = v - j
    a = -weight * az
    c, s = np.cos(a), np.sin(a)
    return np.stack([p[:, 0] * c - p[:, 1] * s, p[:, 0] * s + p[:, 1] * c, p[:, 2]], axis=1) + j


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


def style_pose(v, w, j, height, anim, t, style):
    """[U-558] how the body moves while bending, by style (from the martial arts of the shows and the reference videos):
    water flows (crossed arms low, then one arm pushes, the other opens), earth is rooted (knee up, stomp, two fists, held),
    fire is quick (chamber, a punch with a lunge, a little recoil), air goes round (arm overhead, a turning sweep, both palms push),
    lightning circles the arms (crane stance), then points; without bending: a weapon strike from overhead.
    Every style = three key poses (gather, release, hold), so even three frames read."""
    if anim == "cast":
        keys = STYLE_KEYS.get(style, STYLE_KEYS["None"])
    elif style in ATTACK_KEYS:
        keys = ATTACK_KEYS[style]
    elif style in ("Water", "Earth", "Air"):
        keys = [_scale(k, 0.6) for k in STYLE_KEYS[style]]
    else:
        return None
    armR, armL, legR, legL, bend, waist, turn, dz = key_at(keys, t, 0.0 if style == "Earth" else 0.3)
    r = math.radians
    z0 = v[:, 2].copy()
    for side, ax in (("legR", r(legR)), ("legL", r(legL))):
        v = rotate(v, w[side], j[side], ax=ax)
        if ax < 0:  # a leg lifted forward bends at the knee: the shin hangs down (a straight leg would be a kick, out of the frame)
            knee = rotate(np.array([[j[side][0], 0.0, 0.27 * height]]), np.ones(1), j[side], ax=ax)[0]
            v = rotate(v, w[side] * (1 - smooth(0.22 * height, 0.32 * height, z0)), knee, ax=-0.9 * ax)
    # the arms are set against the torso, then carried by its bend and twist (the bend is added back first, so the table's arm
    # angles stay angles in the world); the arm parts follow the torso as a whole from the shoulder
    for side, sg, (ax, out) in (("armR", 1, armR), ("armL", -1, armL)):
        a = r(ax + bend)
        # "out": a hanging arm swings out to the side (about the forward axis), a raised one opens sideways (about the up axis)
        v = rotate(v, w[side], j[side], ax=a, ay=sg * r(out) * math.cos(a))
        v = twist(v, w[side], j[side], -sg * r(out) * math.sin(a))
    torso = np.maximum(w["spine"], np.maximum(w["armR"], w["armL"]))
    v = rotate(v, torso, j["spine"], ax=-r(bend))  # (a positive x rotation tips what is above the joint forward)
    v = twist(v, torso, j["spine"], r(waist))
    v = spin(v, r(turn))
    # down into the stance (or up), but the lowest foot stays on the ground: a lunge lowers the hips, nothing sinks into the floor
    v[:, 2] += max(dz * height, -float(v[:, 2].min()))
    return v


def pose(v0, w, j, height, anim, t, style=""):
    """a pose; forward = −Y, so a negative x rotation lifts a hanging limb forward"""
    v = v0.copy()
    if style and anim in ("cast", "attack"):
        styled = style_pose(v, w, j, height, anim, t, style)
        if styled is not None:
            return styled
    s = math.sin(2 * math.pi * t)
    r = math.radians
    if anim == "idle":
        v = rotate(v, w["spine"], j["spine"], ax=r(1.5) * s)
        v = rotate(v, w["armR"], j["armR"], ax=r(3) * s)
        v = rotate(v, w["armL"], j["armL"], ax=-r(3) * s)
        v[:, 2] += 0.006 * height * s
    elif anim == "walk":
        v = rotate(v, w["legR"], j["legR"], ax=r(26) * s)
        v = rotate(v, w["legL"], j["legL"], ax=-r(26) * s)
        v = rotate(v, w["armR"], j["armR"], ax=-r(24) * s)
        v = rotate(v, w["armL"], j["armL"], ax=r(24) * s)
        v = rotate(v, w["spine"], j["spine"], ax=-r(4))
        v[:, 2] += 0.012 * height * abs(math.cos(2 * math.pi * t))
    elif anim == "attack":
        q = math.sin(math.pi * min(1.0, t * 1.2))
        v = rotate(v, w["armR"], j["armR"], ax=-r(115) * q + r(60) * q * t)
        v = rotate(v, w["armL"], j["armL"], ax=r(20) * q)
        v = rotate(v, w["spine"], j["spine"], ax=-r(16) * q)
    elif anim == "cast":
        q = math.sin(math.pi * min(1.0, t * 1.1))
        v = rotate(v, w["armR"], j["armR"], ax=-r(95) * q, ay=r(10) * q)
        v = rotate(v, w["armL"], j["armL"], ax=-r(95) * q, ay=-r(10) * q)
        v = rotate(v, w["head"], j["head"], ax=r(8) * q)
    elif anim == "death":  # falls on its back; the last frame = the body lying
        q = min(1.0, t * 1.15)
        q = q * q * (3 - 2 * q)
        v = rotate(v, w["armR"], j["armR"], ay=-r(35) * q)
        v = rotate(v, w["armL"], j["armL"], ay=r(35) * q)
        v = rotate(v, np.ones(len(v)), (0, 0, 0), ax=-r(86) * q)
        v[:, 2] = np.maximum(v[:, 2], 0.0) + 0.03 * height * q
    return v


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


def cutout(path, gw, centre="feet"):
    """a picture → {img, px (row 0 = the top), mask (the figure on a grid gw wide), top / bottom rows, mid: the middle column of
    the feet, or of the torso for a side view}"""
    img, px = load_picture(path)
    mask = silhouette(px, gw)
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
    neck_z, best = 0.84 * H, 1e9  # the neck: the narrowest row between the shoulders and the chin
    for z in np.linspace(0.80 * H, 0.90 * H, 21):
        w = run_at(z)
        if w and (w[1] - w[0]) < best - 1e-4:
            best, neck_z = w[1] - w[0], float(z)
    if best > 0.3 * H:  # (no neck seen: a helmet, a big collar)
        neck_z, best = 0.84 * H, 0.12 * H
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
    J = {"root": ((0, 0, 0), (0, 0, 0.12 * H)), "hips": ((0, depth(0.5 * H), 0.5 * H), (0, depth(0.58 * H), 0.58 * H)),
         "spine": ((0, depth(0.58 * H), 0.58 * H), (0, depth(0.70 * H), 0.70 * H)),
         "chest": ((0, depth(0.70 * H), 0.70 * H), (0, depth(neck_z), neck_z)),
         "neck": ((0, depth(neck_z), neck_z), (0, depth(head_z), head_z)), "head": ((0, depth(head_z), head_z), (0, depth(H), H))}
    P = lambda q: (float(q[0]), depth(float(q[1])), float(q[1]))  # noqa: E731  (x, z → a point at the body's middle depth)
    apart = apart_cells(m, cx)[ys, xs]  # (an arm's cells: outside the torso, apart from it: a wide robe is never taken for a hand)
    arms = {}
    for s, sg in (("R", -1), ("L", 1)):
        sh = np.array([sh_x[s], sh_z])
        pick = (sg * X > 1.15 * tw) & (Z > 0.36 * H) & (Z < sh_z) & apart  # (a hand never hangs lower: beside an apron the legs are free)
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
            pick = (sg * X >= outer - 0.06 * H) & (sg * X > 0.6 * tw) & (Z > 0.36 * H) & (Z < sh_z) & (np.hypot(X - sh[0], Z - sh[1]) <= 0.44 * H)
        if pick.sum() > 8:
            p = np.stack([X[pick], Z[pick]], axis=1)
            dist = np.hypot(*(p - sh).T)
            far = p[dist >= np.percentile(dist, 97)].mean(axis=0)  # the fingertips (or what the hand holds)
            ln = float(np.hypot(*(far - sh)))
            tip, reach = sh + (far - sh) / ln * min(ln, 0.42 * H), max(1.0, ln / (0.42 * H))  # (reach > 1: a weapon in the hand)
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
    gap = np.mean([run_at(f * H) is None for f in np.linspace(0.10, 0.42, 12)])
    robe = bool(gap < 0.25)
    toe_y = float(yc[int(np.clip(round(bottom + 0.5 - 0.02 * H / scale), 0, len(yc) - 1))])
    for s, sg in (("R", -1), ("L", 1)):
        def mid(z):  # the middle of this side's cells at a height (a robe: the middle of its half)
            on = (sg * X > 0.005 * H) & (np.abs(Z - z) < 0.6 * scale)
            return float(np.median(X[on])) if on.any() else sg * 0.08 * H
        hip = (sg * max(0.06 * H, min(0.10 * H, abs(mid(0.47 * H)))), depth(0.48 * H), 0.48 * H)
        knee, ankle = P((mid(0.27 * H), 0.27 * H)), P((mid(0.06 * H), 0.06 * H))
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
    leg = (1 - smooth(0.40 * H, 0.53 * H, z)) * rest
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
    W["chest"] = rest * smooth(0.64 * H, 0.72 * H, z)
    W["spine"] = rest * smooth(0.52 * H, 0.60 * H, z) - W["chest"]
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


def paint(ob, pictures, png, tex_px):
    """the body's paint: each picture projected along its own axis (front −y, back +y, side ±x), blended by the way the surface faces
    (the side paint only where nothing stands between the surface and that side) → baked into ONE atlas (glb_export.bake_emit).
    pictures: name ("front", "back", "side") → (image, a function: corner points → u, v)"""
    import glb_export
    from mathutils import Vector
    from mathutils.bvhtree import BVHTree
    me = ob.data
    v = np.array([vt.co[:] for vt in me.vertices])
    n = np.array([vt.normal[:] for vt in me.vertices])
    bvh = BVHTree.FromObject(ob, bpy.context.evaluated_depsgraph_get())
    wf, wb, ws = np.maximum(-n[:, 1], 0) ** 3, np.maximum(n[:, 1], 0) ** 3, np.abs(n[:, 0]) ** 3
    if "side" in pictures:
        for i in np.nonzero(np.abs(n[:, 0]) > 0.15)[0]:  # (an arm beside the body hides its flank from the side picture)
            d = Vector((float(np.sign(n[i, 0])), 0.0, 0.0))
            if bvh.ray_cast(Vector(v[i]) + d * 0.004, d)[0] is not None:
                ws[i] = 0.0
    else:
        ws[:] = 0.0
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
        me.uv_layers.new(name=name).data.foreach_set("uv", fn(v[loops]).astype(np.float32).ravel())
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
    front = cutout(job["picture"], gw)
    back = cutout(job["back"], gw) if os.path.exists(job.get("back", "")) else None
    side = cutout(job["side"], gw, "torso") if os.path.exists(job.get("side", "")) else None
    if back:
        front = trimmed(front, back)
    prof = profile(front, H, side)
    J, arms, tw, robe = skeleton(front, H, prof)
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
    clips = {anim: (secs, lambda t, a=anim: body_pose(a, t, job.get("style", ""), robe)) for anim, secs in GLB_SECONDS.items()}
    rigged_glb(job, v, faces, piece, pictures, BONES, J, lambda vv, pc: skin_weights(vv, pc, J, arms, tw, robe, H), clips, GLB_TRIS, LOD_TRIS)


def rigged_glb(job, v, faces, piece, pictures, bones, J, weigh, clips, tris, lod_tris):
    """[U-667] the shared rest of every body made from pictures: the mesh (each vertex's piece), thinned to `tris`, painted from the
    pictures into one atlas, an armature (bones: name → parent; J: name → (head, tail)), skin weights (weigh(vertices, pieces) → bone →
    weight), one action per clip (name → (seconds, pose(t))), the .glb and the far model on `lod_tris` triangles"""
    from mathutils import Matrix, Vector
    import glb_export
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    render_views.gpu(sc)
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
    paint(ob, pictures, os.path.join(job["work"], "atlas.png"), job.get("tex", 2048))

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
QUAD_SECONDS = {"idle": 2.4, "walk": 1.0, "run": 0.6, "attack": 0.7, "death": 1.2}
QUAD_TRIS, QUAD_LOD = 9000, 3000
QUAD_BONES = {"root": None, "hips": "root", "spine": "hips", "chest": "spine", "neck": "chest", "head": "neck", "tail1": "hips", "tail2": "tail1",
              **{f"{e}_{p}_{s}": (("chest" if e == "front" else "hips") if p == "upper" else f"{e}_upper_{s}")
                 for e in ("front", "hind") for p in ("upper", "lower") for s in "RL"}}
LEG_PIECES = {1: ("front", "R"), 2: ("front", "L"), 3: ("hind", "R"), 4: ("hind", "L")}


def quad_legs(S, prof, H):
    """the side figure's legs: cells under the belly (the lowest row where the middle of the body is one run again), each group that
    stands on the ground; the ones before the middle are the front legs (the animal faces left). → piece per cell (0 body, 1 front,
    3 hind legs, −1 a crumb), the belly's height"""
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
    low = m & (z[:, None] < belly + 0.03 * H)
    lab, sizes = labels(low)
    for i in range(1, len(sizes)):
        cells = lab == i
        rows = np.nonzero(cells.any(axis=1))[0]
        if z[rows[-1]] > 0.06 * H:  # (not on the ground: a hanging tail or head stays with the body)
            continue
        piece[cells] = -1 if sizes[i] < 15 else (1 if np.nonzero(cells)[1].mean() < cx else 3)
    return piece, belly


def quad_main(job):
    """[U-667] an animal: job picture = its SIDE picture (facing left), front / back = its front and back pictures"""
    H, gw = job["height"], job.get("grid", 160)
    S = cutout(job["picture"], gw)
    F = cutout(job["front"], gw)
    B = cutout(job["back"], gw) if os.path.exists(job.get("back", "")) else None
    # the width row by row from the front picture: mirrored, its right is the side picture's near side (the animal's left, +x)
    prof = profile(S, H, {**F, "mask": F["mask"][:, ::-1].copy(), "mid": F["mask"].shape[1] - F["mid"]})
    piece, belly = quad_legs(S, prof, H)
    scale, z_rows = prof["scale"], prof["z"]
    ys, xs = np.nonzero(piece >= 0)
    X = (xs + 0.5 - S["mid"]) * scale  # (along the body: − = the front)
    Z = z_rows[ys]
    body_rows = (z_rows > belly) & (z_rows < belly + 0.25 * H)
    half_w = float(np.median(prof["half"][body_rows])) if body_rows.any() else 0.15 * H
    parts = [relief(S, prof, np.where(piece == 0, 0, -1))]
    tags = [np.zeros(len(parts[0][0]), int)]
    leg_x = {}
    for k, end in ((1, "front"), (3, "hind")):  # each leg group twice: right (relief +y = the body's −x) and left
        on = piece == k
        if not on.any():
            continue
        th = np.where(on, thickness(on), 0.0)
        tmax = th.max(axis=1)
        off = max(0.55 * half_w, 0.85 * float(tmax.max()) * scale + 0.02)
        leg_x[end] = (float(X[piece[ys, xs] == k].mean()), off)
        for sgn, tag in ((1, k), (-1, k + 1)):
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
    for pic in (S, F, B):
        if pic:
            bleed(pic["img"], pic["px"], pic["mask"])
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
    xf = leg_x.get("front", (x_front + 0.25 * L, half_w))[0]
    xh = leg_x.get("hind", (x_back - 0.25 * L, half_w))[0]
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
        y, off = leg_x.get(end, (xf if end == "front" else xh, half_w))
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
    rigged_glb(job, v, faces, tag, pictures, QUAD_BONES, J, weigh, clips, QUAD_TRIS, QUAD_LOD)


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
    elif anim == "death":  # it rolls onto its side, the legs go limp
        q = min(1.0, t * 1.15)
        q = q * q * (3 - 2 * q)
        P.update(root=[("Y", 85 * q)], neck=[("X", 25 * q)], **{f"{e}_lower_{s}": [("X", (25 if e == "front" else -25) * q)]
                                                                  for e in ("front", "hind") for s in "RL"}, floor=True)
    return P


def body(job):
    """the body object from the picture (not linked yet) + what the poses need: rest corners, soft weights, joints, the height.
    The back is the picture a little darker (a second material)"""
    img, v0, uv, faces, face_back, scale, mask, info, _ = build(job)
    px_full = np.empty(img.size[0] * img.size[1] * 4, dtype=np.float32)
    img.pixels.foreach_get(px_full)
    px_full = px_full.reshape(img.size[1], img.size[0], 4)[::-1]
    hair_u, hair_v = hair_uv(px_full, mask, info)
    bleed(img, px_full, mask)
    height = job["height"]
    w, j = weights(v0, height, mask, info, scale)
    me = bpy.data.meshes.new("body")
    me.from_pydata(v0.tolist(), [], faces)
    layer = me.uv_layers.new()
    # the back of the head must not show the face: back faces there read the hair row instead
    top, bottom, _cx = info
    gh = mask.shape[0]
    loop_uv = []
    head_v = 1.0 - (top + 0.15 * (bottom - top)) / gh
    for poly, back in zip(me.polygons, face_back):
        for vi in poly.vertices:
            u, vv = uv[vi]
            if back and vv > head_v:  # (one hair texel, with a little variation down the head)
                u, vv = hair_u, hair_v
            loop_uv += [u, vv]
    layer.data.foreach_set("uv", np.array(loop_uv, dtype=np.float32))
    for p in me.polygons:
        p.use_smooth = True
    # front = the picture; back = the picture a little darker
    for name, dark in (("front", 1.0), ("back", 0.72)):
        mat = bpy.data.materials.new(name)
        mat.use_nodes = True
        nt = mat.node_tree
        bsdf = nt.nodes["Principled BSDF"]
        bsdf.inputs["Roughness"].default_value = 0.65
        tex = nt.nodes.new("ShaderNodeTexImage")
        tex.image = img
        tex.interpolation = "Cubic"
        if dark < 1:
            mul = nt.nodes.new("ShaderNodeHueSaturation")
            mul.inputs["Value"].default_value = dark
            nt.links.new(tex.outputs["Color"], mul.inputs["Color"])
            nt.links.new(mul.outputs["Color"], bsdf.inputs["Base Color"])
        else:
            nt.links.new(tex.outputs["Color"], bsdf.inputs["Base Color"])
        me.materials.append(mat)
    me.polygons.foreach_set("material_index", face_back.astype(np.int32))
    return bpy.data.objects.new("body", me), v0, w, j, height


def main():
    job = json.load(open(sys.argv[sys.argv.index("--") + 1]))
    if job.get("glb"):  # [U-667]
        glb_main(job)
        return
    sc = render_views.scene(samples=job.get("samples", 24))  # [U-663] the one scene and camera of every sheet
    render_views.camera(sc, job["ortho"], job["px"], job["anchor"])
    cam = sc.camera.data
    ob, v0, w, j, height = body(job)
    me = ob.data
    root = bpy.data.objects.new("root", None)
    sc.collection.objects.link(root)
    ob.parent = root
    sc.collection.objects.link(ob)
    out = job["out"]
    os.makedirs(out, exist_ok=True)
    def posed(anim, f, n):
        t = f / max(1, n - 1) if anim == "death" else f / n
        return pose(v0, w, j, height, anim, t, job.get("style", ""))

    def set_pose(anim, f, n):
        me.vertices.foreach_set("co", posed(anim, f, n).astype(np.float32).reshape(-1))
        me.update()

    def turn(d):  # the picture has no real side view: "sideways" is drawn as a 3/4 view (the front stays visible)
        ang = (render_views.turn(d, dirs) + 180) % 360 - 180
        turned = {0: 0, 45: 30, 90: 60, 135: 125, 180: 180}[abs(round(ang))]
        return turned if ang >= 0 else -turned

    # [U-663] the views the job asks for ([U-647] dirs 1 = only the front, the game's direction 2 of 8: the champion select's big view)
    dirs, pitches = job.get("dirs", 8), job.get("pitches", [render_views.CLASSIC])
    if job.get("fit"):  # [U-630] a frame big enough for every pose (the death fall was cut at the frame's sides)
        ext = frame_fit.Extent()
        for anim, n in job["frames"].items():
            for f in range(n):
                ext.add(posed(anim, f, n), [turn(d) for d in range(dirs)], pitches)
        frame_fit.apply(job, ext, cam, sc)
    render_views.render(sc, root, out, job["frames"], set_pose, dirs, pitches, turn)
    open(os.path.join(out, "done"), "w").write("ok")


main()
