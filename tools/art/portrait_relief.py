#!/usr/bin/env python3
"""[U-772] Repair double eyes from overlapping side and front projections in supplied, picture-built bodies.
Use the original 768×1024 front art, with landmarks measured in that picture. Keep the existing atlas, UVs,
skeleton, weights, topology and clips. Sculpt the face in bind space. Copy the finished .glbs to models3d
after inspecting them and run tools/pack_index.py on the pack. Requires NumPy, Pillow and SciPy.
FACES and EYES are measured on the supplied pre-relief models, not on arbitrary replacement meshes.
To repeat the supplied build use the unmodified pack GLBs and matching champion_front sources.

python3 tools/art/portrait_relief.py path/to/art/raw/champion_front path/to/original/models3d output [ids...]
"""
import argparse
from io import BytesIO
from pathlib import Path

import numpy as np
from PIL import Image
from scipy import ndimage

from skin_models import read_glb, write_glb

# Eye midpoint x, y and spacing, drop to the nose tip, projected foot origin u, v and pixels/metre.
# Last two settings: horizontal distance from the centre to a temple (px), side fade depth (mm).
# __classic uses the original front picture. The separately modelled skins are never reprojected.
FACES = {
    "aang__classic": (386, 184, 68, 36, 335, 994, 653, 62, 35),
    "asami_sato": (381, 117, 51, 32, 384, 1021, 595, 54, -2),
    "azula__classic": (384, 169, 46, 25, 384, 1008, 578, 36, 14),
    "bolin__classic": (379, 153, 52, 25, 378, 1009, 529, 45, 40),
    "gyatso": (382, 169, 67, 30, 381, 988, 551, 77, 58),
    "hakoda": (381, 118, 44, 27, 384, 1004, 521, 32, 54),
    "iroh": (384, 150, 48, 27, 389, 977, 542, 44, 30),
    "iroh_ii": (382, 133, 38, 27, 384, 1004, 521, 31, 24),
    "jinora": (382, 150, 54, 29, 384, 1004, 616, 40, 19),
    "katara": (381, 135, 60, 29, 381, 1003, 590, 54, -27),
    "korra__classic": (383, 148, 46, 24, 384, 1003, 526, 42, -40),
    "kuvira": (385, 120, 35, 25, 381, 995, 542, 33, 0),
    "mai": (382, 138, 57, 26, 384, 993, 554, 51, -2),
    "mako": (384, 123, 36, 26, 384, 995, 519, 31, 16),
    "suki__classic": (381, 146, 48, 30, 381, 995, 542, 43, 12),
    "tenzin": (384, 118, 38, 29, 384, 983, 496, 34, 62),
    "ty_lee": (386, 143, 68, 27, 386, 999, 573, 54, 1),
    "zaheer": (383, 116, 34, 26, 384, 999, 507, 30, 24),
    "zuko": (384, 146, 38, 26, 381, 989, 527, 31, 34),
}


# Fringes and side locks that overlap the temples. The swatches are sampled from each lock,
# since these faces have a sharp boundary between the hair and the cheek in the front view.
LOCKS = {
    "suki__classic": (91, 48, 34),
    "azula__classic": (32, 34, 39),
    "asami_sato": (25, 23, 24),
}


def fade(x):
    t = np.clip(x, 0, 1)
    return t * t * (3 - 2 * t)


def sculpt(points, normals, width, drop):
    """Metres of relief at (x, y, z) relative to eye centre. y down, +z forward."""
    def relief(p):
        x, y, z = p.T
        x = np.abs(x / width)
        y = y / drop

        def bell(u, v, sx, sy):
            return np.exp(-((x - u) / sx) ** 2 - ((y - v) / sy) ** 2)

        mm = (10 * bell(0, .45, .16, .79) + 15 * bell(0, .94, .19, .29)  # bridge, nose
              + 5 * bell(.44, -.45, .34, .27) - 5 * bell(.49, .03, .29, .32)  # brow, socket
              + 5 * bell(.54, .74, .36, .51) + 6 * bell(0, 1.53, .42, .29)  # cheek, lips
              + 8 * bell(0, 2.19, .39, .38))  # chin
        return mm * .001 * fade(z / .07) * fade((1.12 - x) / .34) * fade((2.7 - y) / .48) * fade(y + 1.5)

    # Inverse transpose of the displacement gradient, including across split UVs.
    d = relief(points)
    dx, dy, dz = [(relief(points + h) - relief(points - h)) / .001 for h in np.eye(3) * .0005]
    n = normals.copy()
    n[:, 2] /= 1 + dz
    n[:, 0] -= dx * n[:, 2]
    n[:, 1] += dy * n[:, 2]
    n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-8)
    normals[d > 0] = n[d > 0]
    return d


def samples(uv, points, triangles):
    """Texel centres covered by these triangles and their interpolated body coordinates."""
    a, b, c = uv[triangles].transpose(1, 0, 2)
    lo = np.floor(np.minimum(np.minimum(a, b), c)).astype(int)
    w, h = (np.ceil(np.maximum(np.maximum(a, b), c)).astype(int) - lo).T
    i = np.repeat(np.arange(len(a)), w * h)
    t = np.arange(len(i)) - (np.cumsum(w * h) - w * h)[i]
    x = lo[i, 0] + t % w[i]
    y = lo[i, 1] + t // w[i]
    u, v = b - a, c - a
    det = u[:, 0] * v[:, 1] - u[:, 1] * v[:, 0]
    dx, dy = x + .5 - a[i, 0], y + .5 - a[i, 1]
    with np.errstate(divide="ignore", invalid="ignore"):
        s = (dx * v[i, 1] - dy * v[i, 0]) / det[i]
        t = (dy * u[i, 0] - dx * u[i, 1]) / det[i]
    mask = (s >= 0) & (t >= 0) & (s + t <= 1)
    a, b, c = points[triangles[i[mask]]].transpose(1, 0, 2)
    return y[mask], x[mask], a + (b - a) * s[mask, None] + (c - a) * t[mask, None]


def project(atlas, src, uv, points, tri, eyes, lock):
    """Only the front picture contributes eyes. Feather into the original side hair and chin."""
    ex, ey, spacing, nose, _, _, scale, temple, depth = eyes
    width = spacing / scale
    x, y, z = points.T
    near = (np.abs(x) < width * 1.7) & (np.abs(y) < width * 2) & (z > -.04)
    row, col, p = samples(uv * atlas.shape[1::-1], points, tri[near[tri].any(1)])
    x, y, z = p.T
    u, v = x * scale + ex - .5, y * scale + ey - .5
    alpha = fade((z - depth * .001) / .037) * fade((1.67 - np.abs(x / width)) / .34)
    alpha *= fade((y * scale + 1.07 * spacing) / (.41 * spacing)) * fade((nose * 2.4 - y * scale) / nose)
    # Across the temples, fade ink lines into a swatch of adjacent skin or hair. The original side view
    # supplies the ear, the original front view the eye. Only a narrow strip at eye level needs both.
    side = fade((np.abs(x * scale) / temple - .89) / .16)
    alpha *= 1 - side * fade((np.abs(y * scale / spacing + .15) - .50) / .38)
    paint = np.stack([ndimage.map_coordinates(a, (v, u), order=1, mode="nearest") for a in src.transpose(2, 0, 1)], axis=1)
    for sign in (-1, 1):
        # A long lock of hair over the ear is sampled at the temple (negative depth).
        a = ex + sign * (temple if depth < 0 else round(spacing * .4))
        b = ey + round(spacing * .4)
        swatch = np.array(lock) if lock else np.median(src[b - 4:b + 5, a - 4:a + 5], axis=(0, 1))
        paint = paint + (swatch - paint) * (side * (x * sign > 0))[:, None]
    old = atlas[row, col, :3]
    tinted = np.round(old * (1 - alpha[:, None]) + paint * alpha[:, None])
    paint_islands(atlas, row, col, tinted)


def paint_islands(atlas, row, col, tinted):
    # A texel of bleed for bilinear sampling along UV cuts. Interior texels win.
    original = atlas[row, col, :3]
    change = np.any(original != tinted, axis=1)
    for dr, dc in ((-1, 0), (1, 0), (0, 1), (0, -1)):
        r = np.clip(row[change] + dr, 0, atlas.shape[0] - 1)
        c = np.clip(col[change] + dc, 0, atlas.shape[1] - 1)
        atlas[r, c, :3] = tinted[change]
    atlas[row, col, :3] = tinted


# The flat-colour bodies already have eye geometry, but only one atlas colour for each entire eye.
# Eye centre (right half), minimum depth, half lid width, lip height, iris hue, expected eye and skin colours.
EYES = {
    "toph_beifong": (.052, 1.137, .035, .024, 1.071, (146, 177, 154), (231, 231, 231), (240, 200, 160)),
    "azula": (.035, 1.506, .055, .017, 1.446, (196, 123, 34), (201, 162, 74), (242, 211, 184)),
}


def features(atlas, uv, pos, tri, fit):
    ex, ey, depth, width, mouth, iris, eye, skin = fit
    near = (np.abs(pos[:, 0]) < 2 * ex) & (pos[:, 1] > mouth - width) & (pos[:, 1] < ey + 2.5 * width) & (pos[:, 2] > depth)
    row, col, p = samples(uv * atlas.shape[1::-1], pos, tri[near[tri].any(1)])
    rgb = atlas[row, col, :3].astype(float)
    x = (np.abs(p[:, 0]) - ex) / width
    y = (p[:, 1] - ey) / width
    front = p[:, 2] > depth
    sclera = front & (np.abs(rgb - eye).max(1) < 32) & (np.abs(y) < 1.6)
    face = front & (np.abs(rgb - skin).max(1) < 32)

    def mix(color, amount):
        rgb[:] += (color - rgb) * amount[:, None]

    # Light from above, upper lid shading, limbal ring and catchlight.
    pale = iris[1] > iris[0]
    r = np.hypot(x, y - .045)
    mix((247, 238, 223), sclera.astype(float))
    mix((43, 41, 46), sclera * fade((.55 - r) / .085))
    mix(iris, sclera * fade((.46 - r) / .065))
    mix((124, 151, 145) if pale else (47, 28, 22), sclera * fade((.25 - r) / .075))
    mix((45, 28, 37), sclera * fade((y - .08) / .39) * .68)
    mix((255, 254, 226), sclera * fade((.14 - np.hypot(x + .16, y - .19)) / .08))
    # Eyebrow arches, upper lash, subtle cheek and lip colour.
    ink = (43, 30, 34)
    z = x + .06
    brow = 1.14 + .14 * z - .29 * z * z
    mix(ink, face * fade((1.17 - np.abs(z)) / .23) * fade((.18 - np.abs(y - brow) - .06 * z) / .09))
    lash = .48 + (.22 if not pale else .04) * x - .38 * x * x
    mix(ink, face * fade((1.15 - np.abs(x)) / .21) * fade((.15 - np.abs(y - lash)) / .10))
    mix((210, 108, 92), .28 * face * np.exp(-((y + .92) / .47) ** 2 - ((x - .1) / .85) ** 2))
    t = p[:, 0] / (width * 1.33)
    lip = (p[:, 1] - mouth) / width - .097 * t * t
    mix((146, 59, 55), face * fade((1 - abs(t)) / .4) * fade((.19 - abs(lip)) / .14))
    mix(ink, face * fade((1 - abs(t)) / .27) * fade((.065 - abs(lip)) / .05))
    paint_islands(atlas, row, col, np.round(rgb))


def finish(path, out, src, eyes):
    doc, chunk = read_glb(path)
    views = [chunk[v["byteOffset"]:v["byteOffset"] + v["byteLength"]] for v in doc["bufferViews"]]
    if doc["asset"].get("extras", {}).get("portraitRelief"):
        raise ValueError(f"{path} already finished")
    prim = doc["meshes"][0]["primitives"][0]

    def array(attr, dims):
        acc = doc["accessors"][prim["attributes"][attr] if attr != "indices" else prim["indices"]]
        dtype = {5123: "<u2", 5125: "<u4", 5126: "<f4"}[acc["componentType"]]
        return np.frombuffer(views[acc["bufferView"]], dtype).reshape(-1, dims).copy()

    pos, nrm, uv, tri = array("POSITION", 3), array("NORMAL", 3), array("TEXCOORD_0", 2), array("indices", 3)
    img = doc["images"][0]["bufferView"]
    atlas = np.array(Image.open(BytesIO(views[img])))
    if src is None:
        features(atlas, uv, pos, tri, eyes)
    else:
        ex, ey, spacing, nose, ox, oy, scale, _, _ = eyes
        points = pos * np.array([1., -1., 1.]) + np.array([ox - ex, oy - ey, 0]) / scale
        project(atlas, src, uv, points, tri, eyes, LOCKS.get(path.stem.removesuffix("_lod")))
        pos[:, 2] += sculpt(points, nrm, spacing / scale, nose / scale)
        for attr, a in (("POSITION", pos), ("NORMAL", nrm)):
            acc = doc["accessors"][prim["attributes"][attr]]
            views[acc["bufferView"]] = a.tobytes()
            if attr == "POSITION":
                acc.update(min=a.min(0).tolist(), max=a.max(0).tolist())
    buf = BytesIO()
    Image.fromarray(atlas).save(buf, "PNG")
    views[img] = buf.getvalue()
    doc["asset"].setdefault("extras", {})["portraitRelief"] = 1
    write_glb(out / path.name, doc, views)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("art", type=Path)
    parser.add_argument("models", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("ids", nargs="*")
    args = parser.parse_args()
    if args.models.resolve() == args.output.resolve():
        parser.error("Choose a separate output directory to keep the original bodies for future passes.")
    args.output.mkdir(parents=True, exist_ok=True)
    fits = FACES | EYES
    for name in args.ids or fits:
        if name not in fits:
            parser.error(f"No measured landmarks for {name}")
        source = None if name in EYES else np.asarray(Image.open(args.art / (name.split("__")[0] + ".png")).convert("RGB"))
        if source is not None and source.shape != (1024, 768, 3):
            raise ValueError(f"Unexpected art for {name}")
        for suffix in (".glb", "_lod.glb"):
            finish(args.models / (name + suffix), args.output, source, fits[name])
        print(name, flush=True)
