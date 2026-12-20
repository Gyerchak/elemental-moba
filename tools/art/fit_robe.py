#!/usr/bin/env python3
"""[U-772] Fit movement under the two long robes supplied at 93465388.

python3 tools/art/fit_robe.py original/models3d output/models3d
Keep the atlas, topology, rig and every animation stream. Requires NumPy and Pillow.
"""
from io import BytesIO
from pathlib import Path
import argparse

import numpy as np
from PIL import Image

from check_rig import stream
from skin_models import read_glb, write_glb


SIZES = {"suki": (14457, 5460), "iroh__dragon_of_the_west": (21195, 7003)}


def fade(x):
    t = np.clip(x, 0., 1.)
    return t*t*(3 - 2*t)


def lining(doc, blob, primitive, p, suki):
    """Tuck the lining away from the back panel and the robe's side vents."""
    image = doc["bufferViews"][doc["images"][0]["bufferView"]]
    at = image["byteOffset"]
    atlas = np.asarray(Image.open(BytesIO(blob[at:at + image["byteLength"]])).convert("RGB"))
    uv = stream(doc, blob, primitive["attributes"]["TEXCOORD_0"])
    col, row = (uv * atlas.shape[1::-1]).astype(int).T
    target = (15, 45, 33) if suki else (25, 39, 4)
    layer = np.abs(atlas[row, col].astype(float) - target).max(axis=1) < 10
    layer &= (p[:, 1] < .81) & (p[:, 1] > (.12 if suki else .08))
    if not layer.any():
        raise ValueError("Missing lining swatch")

    def shape(points):
        x, y, z = points.T
        if suki:
            inset = .115 * fade((.815 - y)/.185) * fade((-z - .09)/.14)
        else:
            inset = .19 * fade((.82 - y)/.20) * fade((y - .08)/.10)
        return np.column_stack((x * (1 - inset), y, (z + .045) * (1 - inset) - .045))

    # Transport normals through the same deformation. Preserve split seams.
    old = p[layer].astype(float)
    eps = np.eye(3) * .00001
    jac = np.stack([(shape(old + e) - shape(old - e)) / .00002 for e in eps], axis=1)
    normals = stream(doc, blob, primitive["attributes"]["NORMAL"])
    fitted = np.linalg.solve(jac, normals[layer, :, None]).squeeze(2)
    normals[layer] = fitted / np.linalg.norm(fitted, axis=1, keepdims=True)
    p[layer] = shape(old)
    doc["accessors"][primitive["attributes"]["POSITION"]].update(min=p.min(0).tolist(), max=p.max(0).tolist())


def fit(src, dst, size, suki):
    doc, data = read_glb(src)
    if doc["asset"]["extras"].get("robeMotion"):
        raise ValueError(f"{src} is already fitted")
    blob = bytearray(data)
    primitive, = doc["meshes"][0]["primitives"]
    p, j, w = [stream(doc, blob, primitive["attributes"][k]) for k in ("POSITION", "JOINTS_0", "WEIGHTS_0")]
    if len(p) != size:
        raise ValueError(f"Unexpected source for {src}")
    names = [doc["nodes"][i]["name"] for i in doc["skins"][0]["joints"]]
    hip = names.index("hips")
    leg = np.array([[names.index(k + side) for k in ("thigh_", "shin_", "foot_")] for side in "RL"])
    x, y, z = p.T
    # Stay below the waist. The hanging hands and layered sleeves run
    # alongside the cloth, so exclude the entire arm chain.
    waist = .98 if suki else .86
    arm = np.isin(j, [i for i, name in enumerate(names) if name.startswith(("upperarm", "forearm", "hand"))])
    lower = (y < waist) & ~np.any(arm & (w > 0), axis=1)
    # Both boots and the hidden feet must move together, right through the
    # instep. A radial cutoff through the ankle used to pin half a sole.
    boot = (abs(x) < .223) & (abs(z) < .155) & (y < (.25 if suki else .122))
    side = (x > 0).astype(int)
    thigh, shin, foot = leg[side].T
    # The outer robe follows both knees across the centre panel. Carry the
    # same motion under the skirt so hidden shins cannot pull through it.
    cross = .5 * fade(1 - abs(x) / (.25 if suki else .205))
    reach = fade((waist - y) / (waist - .18))
    swing = .31 * reach
    bend = .21 * fade((.55 - y) / .31) * fade(abs(x)/.10)
    j[lower] = np.column_stack((np.full(len(x), hip), thigh, leg[1-side, 0], shin))[lower]
    w[lower] = np.column_stack((1 - swing - bend, swing*(1 - cross), swing*cross, bend))[lower]
    # Keep the heel under the back opening on a folded knee. The ankle
    # follows the same path as the lower trouser cuff on both meshes.
    j[boot] = np.column_stack((np.full(len(x), hip), thigh, shin, foot))[boot]
    ankle = fade((y - .055) / .12)
    step = .38 if suki else .32
    w[boot] = np.column_stack((np.full(len(x), .84 - step), np.full(len(x), .16), step*ankle, step*(1-ankle)))[boot]
    if not np.allclose(w.sum(1), 1.) or not np.isfinite(w).all() or w.min() < 0:
        raise ValueError(f"Invalid skin on {src}")
    lining(doc, blob, primitive, p, suki)
    doc["asset"]["extras"]["robeMotion"] = 1
    write_glb(dst, doc, [blob[v["byteOffset"]:v["byteOffset"]+v["byteLength"]] for v in doc["bufferViews"]])


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("models", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    if args.models.resolve() == args.output.resolve():
        parser.error("Use a separate output directory")
    args.output.mkdir(parents=True, exist_ok=True)
    for name, sizes in SIZES.items():
        for suffix, size in zip((".glb", "_lod.glb"), sizes):
            fit(args.models/(name+suffix), args.output/(name+suffix), size, name == "suki")
