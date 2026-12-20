#!/usr/bin/env python3
"""Compare the exported rig and keys before and after a geometry pass.

Pass two models3d directories. This is for the game's dense binary glTF
exports. Use em_view3d --check as well to sample the clips on the actual mesh.
"""

import argparse
import hashlib
import json
from pathlib import Path

import numpy as np
from skin_models import read_glb


def stream(doc, blob, index):
    a = doc["accessors"][index]
    if "sparse" in a:
        raise ValueError("This checker needs dense accessors")
    view = doc["bufferViews"][a["bufferView"]]
    origin = view.get("byteOffset", 0) + a.get("byteOffset", 0)
    width = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}[a["type"]]
    dtype = np.dtype({5120: "i1", 5121: "u1", 5122: "<i2", 5123: "<u2", 5125: "<u4", 5126: "<f4"}[a["componentType"]])
    step = view.get("byteStride", width * dtype.itemsize)
    return np.ndarray((a["count"], width), dtype, buffer=blob, offset=origin, strides=(step, dtype.itemsize))


def rig(doc, blob):
    digest = hashlib.sha256()

    def data(x):
        digest.update(json.dumps(x, sort_keys=True).encode())

    def payload(index):
        a = doc["accessors"][index]
        data([a["componentType"], a["type"], a["count"], a.get("normalized", False)])
        digest.update(stream(doc, blob, index).tobytes())

    data(doc.get("nodes"))
    for skin in doc.get("skins", []):
        data([skin["joints"], skin.get("skeleton")])
        if "inverseBindMatrices" in skin:
            payload(skin["inverseBindMatrices"])
    for clip in doc.get("animations", []):
        data([clip.get("name"), clip["channels"]])
        for track in clip["samplers"]:
            data(track.get("interpolation", "LINEAR"))
            payload(track["input"])
            payload(track["output"])
    return digest.digest()


def inspect(path):
    doc, blob = read_glb(path)
    triangles = 0
    for mesh in doc["meshes"]:
        for pr in mesh["primitives"]:
            attributes = {k: stream(doc, blob, i) for k, i in pr["attributes"].items()}
            vertices = len(attributes["POSITION"])
            if not all(len(a) == vertices and np.isfinite(a).all() for a in attributes.values()):
                raise ValueError(f"{path}: inconsistent or non-finite vertex attributes")
            idx = stream(doc, blob, pr["indices"])
            if idx.max() >= vertices or len(idx) % 3:
                raise ValueError(f"{path}: invalid triangle indices")
            triangles += len(idx) // 3
            if "WEIGHTS_0" in attributes:
                a = attributes["WEIGHTS_0"]
                scale = 1 if a.dtype.kind == "f" else np.iinfo(a.dtype).max
                if a.min() < 0 or not np.allclose(a.astype(float).sum(1) / scale, 1, atol=0.001):
                    raise ValueError(f"{path}: invalid joint weights")
                if attributes["JOINTS_0"].max() >= len(doc["skins"][0]["joints"]):
                    raise ValueError(f"{path}: out-of-bounds joint index")
    return triangles, rig(doc, blob), len(doc.get("animations", []))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("original", type=Path)
    parser.add_argument("candidate", type=Path)
    args = parser.parse_args()
    names = {p.name for p in args.original.glob("*.glb")}
    other = {p.name for p in args.candidate.glob("*.glb")}
    if not names or names != other:
        parser.error(f"Expected matching, nonempty directories. Different files: {sorted(names ^ other)}")
    totals = [0, 0]
    clips = 0
    for name in sorted(names):
        n0, old, _ = inspect(args.original / name)
        n1, new, animations = inspect(args.candidate / name)
        if old != new:
            raise SystemExit(f"{name}: nodes, bind matrices or motion data changed")
        totals[0] += n0
        totals[1] += n1
        clips += animations
    print(f"{len(names)} files, {clips} clips unchanged. Triangle totals {totals[0]} -> {totals[1]}.")


if __name__ == "__main__":
    main()
