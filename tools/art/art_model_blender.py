"""[U-504] Champion art → a textured 3D model → sprite frames (run INSIDE Blender, called by tools/art/art_models.py).

    blender -b --factory-startup -P tools/art/art_model_blender.py -- job.json

The full-body front picture is cut out (flood fill of the plain background), its silhouette is inflated into a rounded,
closed body (thickness from the distance to the edge), the picture is the texture. Arms, legs, head and torso get soft
weights from the body's proportions; poses rotate them around their joints with numpy. Same camera + light as
every sheet (render_views.py); frames <anim>_<row>_<frame>.png.

[U-667] job "glb": <file> = the real 3D model instead of frames: an armature (root, spine, head, arms, legs, shins) with the same soft
weights, the same poses as keyframes on its bones (bone_pose: the angles of pose() / style_pose(), now rotations of joints), one action
per animation (GLB_SECONDS long), exported by glb_export.py with the picture as the one texture.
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
    # the largest connected piece (drops a signature in a corner)
    label = np.zeros((gh, gw), int)
    best, best_n, cur = 0, 0, 0
    for y0 in range(gh):
        for x0 in range(gw):
            if fg[y0, x0] and not label[y0, x0]:
                cur += 1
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
                if n > best_n:
                    best, best_n = cur, n
    return label == best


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


# [U-667] the real 3D model: bones carry the poses. Each animation's length (seconds) and the keys per second
GLB_SECONDS = {"idle": 2.0, "walk": 0.8, "attack": 0.5, "cast": 0.6, "death": 1.0}
GLB_FPS = 30


def bone_layout(j, height):
    """bone: (head, tail, parent) in metres (z up, the front −y); the joints of weights()"""
    h = height
    out = {"root": ((0, 0, 0), (0, 0, 0.25 * h), None), "spine": (j["spine"], (0, 0, 0.8 * h), "root"),
           "head": (j["head"], (0, 0, h), "spine")}
    for side in ("R", "L"):
        a, g = j["arm" + side], j["leg" + side]
        out["arm" + side] = (a, (a[0], 0, 0.45 * h), "spine")
        out["leg" + side] = (g, (g[0], 0, 0.27 * h), "root")
        out["shin" + side] = ((g[0], 0, 0.27 * h), (g[0], 0, 0.02 * h), "leg" + side)
    return out


def bone_weights(v, w, height):
    """the soft parts of weights() as skin weights that add up to 1: the arms first, then the head, the upper body, the legs (thigh /
    shin split at the knee), the rest on the root"""
    z = v[:, 2]
    out = {"armR": w["armR"], "armL": w["armL"]}
    rest = np.clip(1 - w["armR"] - w["armL"], 0, 1)
    out["head"] = w["head"] * rest
    rest = rest * (1 - w["head"])
    out["spine"] = w["spine"] * rest
    rest = rest * (1 - w["spine"])
    shin = 1 - smooth(0.22 * height, 0.32 * height, z)
    for side in ("R", "L"):
        leg = w["leg" + side] * rest
        out["leg" + side], out["shin" + side] = leg * (1 - shin), leg * shin
    out["root"] = np.clip(rest * (1 - w["legR"] - w["legL"]), 0, 1)
    return out


def bone_pose(anim, t, style=""):
    """[U-667] the pose of pose() / style_pose() as joint rotations: bone → (axis, degrees) list applied right to left in the
    armature's axes, relative to the parent bone; "dz" = up / down (fraction of the height), "floor" = the lowest point is lifted to
    the ground (a lunge or a fall never sinks into the floor)"""
    s = math.sin(2 * math.pi * t)
    out = {"dz": 0.0, "floor": False}
    keys = None
    if style and anim == "cast":
        keys = STYLE_KEYS.get(style, STYLE_KEYS["None"])
    elif style and anim == "attack":
        keys = ATTACK_KEYS.get(style) or ([_scale(k, 0.6) for k in STYLE_KEYS[style]] if style in ("Water", "Earth", "Air") else None)
    if keys:
        armR, armL, legR, legL, bend, waist, turn, dz = key_at(keys, t, 0.0 if style == "Earth" else 0.3)
        for side, leg in (("R", legR), ("L", legL)):
            out["leg" + side] = [("X", leg)]
            if leg < 0:  # a leg lifted forward bends at the knee
                out["shin" + side] = [("X", -0.9 * leg)]
        for side, sg, (ax, o) in (("R", 1, armR), ("L", -1, armL)):
            a = ax + bend
            out["arm" + side] = [("Z", sg * o * math.sin(math.radians(a))), ("Y", sg * o * math.cos(math.radians(a))), ("X", a)]
        out["spine"] = [("Z", -waist), ("X", -bend)]
        out["root"] = [("Z", turn)]
        out["dz"], out["floor"] = dz, True
    elif anim == "idle":
        out.update(spine=[("X", 1.5 * s)], armR=[("X", 3 * s)], armL=[("X", -3 * s)], dz=0.006 * s)
    elif anim == "walk":
        out.update(legR=[("X", 26 * s)], legL=[("X", -26 * s)], armR=[("X", -24 * s)], armL=[("X", 24 * s)], spine=[("X", -4)],
                   dz=0.012 * abs(math.cos(2 * math.pi * t)))
    elif anim == "attack":
        q = math.sin(math.pi * min(1.0, t * 1.2))
        out.update(armR=[("X", -115 * q + 60 * q * t)], armL=[("X", 20 * q)], spine=[("X", -16 * q)])
    elif anim == "cast":
        q = math.sin(math.pi * min(1.0, t * 1.1))
        out.update(armR=[("Y", 10 * q), ("X", -95 * q)], armL=[("Y", -10 * q), ("X", -95 * q)], head=[("X", 8 * q)])
    elif anim == "death":  # falls on its back; the end = the body lying
        q = min(1.0, t * 1.15)
        q = q * q * (3 - 2 * q)
        out.update(armR=[("Y", -35 * q)], armL=[("Y", 35 * q)], root=[("X", -86 * q)], dz=0.03 * q, floor=True)
    return out


def glb_main(job):
    """[U-667] the picture's body on an armature, every animation as an action, one .glb"""
    from mathutils import Matrix, Vector
    import glb_export
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = bpy.context.scene
    ob, v0, w, j, height = body(job, glb=True)
    sc.collection.objects.link(ob)
    arm_data = bpy.data.armatures.new("rig")
    arm = bpy.data.objects.new("rig", arm_data)
    sc.collection.objects.link(arm)
    bpy.context.view_layer.objects.active = arm
    bpy.ops.object.mode_set(mode="EDIT")
    layout = bone_layout(j, height)
    for name, (head, tail, _) in layout.items():
        b = arm_data.edit_bones.new(name)
        b.head, b.tail = Vector(head), Vector(tail)
    for name, (_, _, parent) in layout.items():
        if parent:
            arm_data.edit_bones[name].parent = arm_data.edit_bones[parent]
    bpy.ops.object.mode_set(mode="OBJECT")
    for name, wt in bone_weights(v0, w, height).items():
        vg = ob.vertex_groups.new(name=name)
        for i in np.nonzero(wt > 0.002)[0]:
            vg.add([int(i)], float(wt[i]), "REPLACE")
    ob.parent = arm
    ob.modifiers.new("rig", "ARMATURE").object = arm
    arm.animation_data_create()
    sc.render.fps = GLB_FPS
    rest = {b.name: b.matrix_local.to_3x3() for b in arm_data.bones}
    dg = bpy.context.evaluated_depsgraph_get()
    for anim, secs in GLB_SECONDS.items():
        act = bpy.data.actions.new(anim)
        arm.animation_data.action = act
        n = max(2, round(secs * GLB_FPS))
        for f in range(n + 1):
            t = f / n  # (a looping animation ends on its first pose: the loop is seamless)
            pose = bone_pose(anim, t, job.get("style", ""))
            for pb in arm.pose.bones:
                pb.rotation_mode = "QUATERNION"
                r = Matrix.Identity(3)
                for axis, deg in pose.get(pb.name, []):
                    r = r @ Matrix.Rotation(math.radians(deg), 3, axis)
                B = rest[pb.name]
                pb.rotation_quaternion = (B.inverted() @ r @ B).to_quaternion()
                pb.location = (0, 0, 0)
            root = arm.pose.bones["root"]
            lift = pose["dz"] * height
            if pose["floor"]:  # the lowest corner of the posed body, then lifted onto the ground
                dg.update()
                me = ob.evaluated_get(dg).to_mesh()
                low = min(v.co.z for v in me.vertices)
                ob.evaluated_get(dg).to_mesh_clear()
                lift = max(lift, -low) if pose["dz"] < 0 else max(0.0, -low) + lift
            root.location = rest["root"].inverted() @ Vector((0, 0, lift))
            for pb in arm.pose.bones:
                pb.keyframe_insert("rotation_quaternion", frame=f)
            root.keyframe_insert("location", frame=f)
        track = arm.animation_data.nla_tracks.new()  # (stored on its own track, so every action is exported)
        track.name = anim
        track.strips.new(anim, 0, act)
        arm.animation_data.action = None
    glb_export.export(job["glb"], animated=True)
    print("TRIANGLES", sum(len(p.vertices) - 2 for p in ob.data.polygons), "BONES", len(arm_data.bones), flush=True)


def body(job, glb=False):
    """the body object from the picture (not linked yet) + what the poses need: rest corners, soft weights, joints, the height.
    The back is the picture a little darker: a second material in the sheets, [U-667] a vertex colour in the .glb (one material)"""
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
    if glb:  # [U-667] one material; the back's darkness per corner (every face is a quad)
        import glb_export
        me.materials.append(glb_export.texture_material("body", img))
        shade = np.repeat(np.where(face_back == 1, 0.72, 1.0), 4).astype(np.float32)
        col = me.color_attributes.new("Color", "BYTE_COLOR", "CORNER")
        col.data.foreach_set("color", np.stack([shade, shade, shade, np.ones_like(shade)], axis=1).reshape(-1))
        return bpy.data.objects.new("body", me), v0, w, j, height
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
