"""[U-780] Restore the wandering spirit's floating train and upper arms.

python3 tools/art/fit_wandering_spirit.py ORIGINAL_MODELS3D OUTPUT_MODELS3D
Use the original pair from revision d9e9d33c. Requires NumPy.
"""
import argparse
from pathlib import Path

import numpy as np

from check_rig import inspect, stream
from skin_models import read_glb, write_glb


def train(attrs, names):
    y = attrs["POSITION"][:, 1]
    joints, weights = attrs["JOINTS_0"], attrs["WEIGHTS_0"]
    dense = np.zeros((len(y), len(names)))
    np.add.at(dense, (np.arange(len(y))[:, None], joints), weights)
    hips, chest = names.index("hips"), names.index("chest")
    legs = [i for i, name in enumerate(names) if name.startswith(("thigh_", "shin_", "foot_"))]
    # One continuous surface. Both halves lag the hips equally, picking up
    # only a fraction of the stride and never chasing a planted foot.
    lower = dense[:, legs].sum(1) > 0
    t = np.clip((.97 - y[lower]) / .97, 0, 1)
    wave = .16 * t * t * (3 - 2 * t)
    dense[np.ix_(lower, legs)] = 0
    dense[lower, hips] = 1 - dense[lower].sum(1) - 2 * wave + dense[lower, hips]
    for side in "LR":
        dense[lower, names.index("shin_" + side)] = wave

    # A patch on each side of the chest was following the missing arm.
    # Retain the shoulder blend on the detached elbow pieces below it.
    changed = lower.copy()
    for side in "LR":
        arm = names.index("upperarm_" + side)
        patch = (y > 1.25) & (dense[:, arm] > 0)
        dense[patch, chest] += dense[patch, arm]
        dense[patch, arm] = 0
        changed |= patch
    joints[changed] = np.argsort(-dense[changed], axis=1)[:, :4]
    weights[changed] = np.take_along_axis(dense[changed], joints[changed], axis=1)


def arm(attrs, indices, names, pivots, side, lod):
    shoulder, elbow = (names.index(part + side) for part in ("upperarm_", "forearm_"))
    axis = pivots[elbow] - pivots[shoulder]
    u = np.cross(axis, [0, 0, 1])
    u /= np.linalg.norm(u)
    v = np.cross(axis / np.linalg.norm(axis), u)
    sides = 6 if lod else 10
    angle = np.arange(sides)[:, None] * (2 * np.pi / sides)
    radial = np.cos(angle) * u + np.sin(angle) * v
    # The ends tuck inside the shoulder and the detached elbow cap.
    profile = [(0, .026), (.24, .056), (.43, .06), (.68, .047), (.86, .039), (1, .024)]
    if lod:
        profile = [profile[i] for i in (0, 1, 3, 5)]
    start = len(attrs["POSITION"])
    extra = {key: [] for key in attrs}
    faces = []
    for r, (t, radius) in enumerate(profile):
        extra["POSITION"].extend(pivots[shoulder] + t * axis + radius * radial)
        extra["NORMAL"].extend(radial)
        # Pearl highlights from the adjacent limb on the original atlas.
        extra["TEXCOORD_0"].extend(np.hstack((304 + 7 * np.cos(angle), 139 + 51 * t + 2 * np.sin(angle))) / 400)
        extra["JOINTS_0"].extend([(shoulder, elbow, 0, 0)] * sides)
        flex = .4 * max(0, (t - .8) / .2)
        extra["WEIGHTS_0"].extend([(1 - flex, flex, 0, 0)] * sides)
        if r:
            for i in range(sides):
                a = start + (r - 1) * sides + i
                b = start + (r - 1) * sides + (i + 1) % sides
                faces.extend(((a, b, b + sides), (a, b + sides, a + sides)))
    end = start + (len(profile) - 1) * sides
    for i in range(1, sides - 1):
        faces.extend(((start, start + i + 1, start + i), (end, end + i, end + i + 1)))
    for key, data in attrs.items():
        attrs[key] = np.concatenate((data, np.asarray(extra[key], dtype=data.dtype)))
    return np.concatenate((indices, np.asarray(faces, dtype=indices.dtype)))


def fit(src, dst, lod):
    doc, blob = read_glb(src)
    prim = doc["meshes"][0]["primitives"][0]
    attrs = {key: stream(doc, blob, i).copy() for key, i in prim["attributes"].items()}
    indices = stream(doc, blob, prim["indices"]).reshape(-1, 3)
    if len(indices) != (4000 if lod else 16000):
        raise ValueError("Use the original wandering spirit pair")
    skin = doc["skins"][0]
    names = [doc["nodes"][j]["name"] for j in skin["joints"]]
    inverse = stream(doc, blob, skin["inverseBindMatrices"]).reshape(-1, 4, 4)
    pivots = np.linalg.inv(inverse)[:, 3, :3]
    train(attrs, names)
    for side in "LR":
        indices = arm(attrs, indices, names, pivots, side, lod)
    views = [blob[v.get("byteOffset", 0):][:v["byteLength"]] for v in doc["bufferViews"]]
    for key, i in dict(prim["attributes"], indices=prim["indices"]).items():
        acc = doc["accessors"][i]
        data = indices.reshape(-1, 1) if key == "indices" else attrs[key]
        acc["count"] = len(data)
        if "min" in acc:
            acc["min"], acc["max"] = data.min(0).tolist(), data.max(0).tolist()
        views[acc["bufferView"]] = data.tobytes()
    write_glb(dst, doc, views)
    if inspect(src)[1] != inspect(dst)[1]:
        raise ValueError(f"{src.name}: rig changed")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("original", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    if args.original.resolve() == args.output.resolve():
        parser.error("Choose a separate output directory")
    args.output.mkdir(parents=True, exist_ok=True)
    for suffix in ("", "_lod"):
        name = f"wandering_spirit{suffix}.glb"
        fit(args.original / name, args.output / name, bool(suffix))
