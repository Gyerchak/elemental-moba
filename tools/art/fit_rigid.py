"""[U-780] Correct the two mecha tank rigs, including the distant versions.

python3 tools/art/fit_rigid.py ORIGINAL_MODELS3D OUTPUT_MODELS3D
Use the original four GLBs from revision 93465388. The existing atlas,
skeleton and animations are shared by all parts of each model.
"""
import argparse
from pathlib import Path

import numpy as np

from check_rig import inspect, stream
from skin_models import read_glb, write_glb


def bind(attrs, mask, joint):
    attrs["JOINTS_0"][mask] = (joint, 0, 0, 0)
    attrs["WEIGHTS_0"][mask] = (1, 0, 0, 0)


def influenced(attrs, joints):
    return (np.isin(attrs["JOINTS_0"], joints) & (attrs["WEIGHTS_0"] > 0)).any(1)


def axles(attrs, indices, names):
    # The radial picker in vehicle_rig included axle ends and drive rods.
    # The real gap between the shaft ends and rims is 0.602 to 0.623 m.
    wheel = np.abs(attrs["POSITION"][:, 0]) > .612
    if np.any(np.ptp(wheel[indices].astype(int), axis=1)):
        raise ValueError("Unexpected wheel/axle geometry")
    rolling = [names.index(part + side) for part in ("upperarm_", "thigh_") for side in "LR"]
    bind(attrs, ~wheel & influenced(attrs, rolling), names.index("hips"))


def actuator(attrs, indices, joint, shoulder, elbow, sides):
    """Turn a bronze sleeve and recessed piston around the true joint axis."""
    axis = elbow - shoulder
    axis /= np.linalg.norm(axis)
    u = np.cross(axis, [0, 0, 1])
    u /= np.linalg.norm(u)
    v = np.cross(axis, u)
    angles = 2 * np.pi * np.arange(sides)[:, None] / sides
    radial = np.cos(angles) * u + np.sin(angles) * v
    # Distance along the link, radius, row in a 400px preview of the atlas.
    # The dark ring and bronze face come from the original shin plating.
    profile = [(-.12, .075, 235), (.04, .117, 230), (.22, .117, 203),
               (.28, .132, 220), (.61, .132, 205), (.66, .119, 222),
               (.68, .091, 237), (.91, .091, 230), (1.04, .107, 209), (1.12, .078, 235)]
    if sides == 6:
        profile = [profile[i] for i in (0, 2, 4, 6, 9)]
    rings, normals, uv, faces = [], [], [], []
    start = len(attrs["POSITION"])
    for r, (t, radius, row) in enumerate(profile):
        rings.extend(shoulder + t * (elbow - shoulder) + radius * radial)
        normals.extend(radial)
        uv.extend(np.column_stack((32 + 3 * np.cos(angles[:, 0]), np.full(sides, row))) / 400)
        if r:
            for i in range(sides):
                a = start + (r - 1) * sides + i
                b = start + (r - 1) * sides + (i + 1) % sides
                faces.extend(((a, b, b + sides), (a, b + sides, a + sides)))
    end = start + len(rings) - sides
    for i in range(1, sides - 1):
        faces.extend(((start, start + i + 1, start + i), (end, end + i, end + i + 1)))
    extra = {"POSITION": rings, "NORMAL": normals, "TEXCOORD_0": uv,
             "JOINTS_0": [(joint, 0, 0, 0)] * len(rings), "WEIGHTS_0": [(1, 0, 0, 0)] * len(rings)}
    for key, data in attrs.items():
        attrs[key] = np.concatenate((data, np.asarray(extra[key], dtype=data.dtype)))
    return np.concatenate((indices, np.asarray(faces, dtype=indices.dtype)))


def repair(src, out):
    doc, blob = read_glb(src)
    skin = doc["skins"][0]
    names = [doc["nodes"][j]["name"] for j in skin["joints"]]
    prim = doc["meshes"][0]["primitives"][0]
    attrs = {key: stream(doc, blob, i).copy() for key, i in prim["attributes"].items()}
    indices = stream(doc, blob, prim["indices"]).reshape(-1, 3)
    if "fire_nation" in src.name:
        axles(attrs, indices, names)
    else:
        lod = src.stem.endswith("_lod")
        if len(indices) != (4000 if lod else 15998):
            raise ValueError("Expected the original walker without upper-arm links")
        # The detached forearms stop at 1.624 m. The moving patches above
        # that gap are part of the continuous cockpit and shoulder shell.
        arms = [names.index("upperarm_" + s) for s in "LR"]
        bind(attrs, (attrs["POSITION"][:, 1] > 1.68) & influenced(attrs, arms), names.index("chest"))
        inverse = stream(doc, blob, skin["inverseBindMatrices"]).reshape(-1, 4, 4)
        pivots = np.linalg.inv(inverse)[:, 3, :3]
        for joint, side in zip(arms, "LR"):
            elbow = pivots[names.index("forearm_" + side)]
            indices = actuator(attrs, indices, joint, pivots[joint], elbow, 6 if lod else 12)

    views = [blob[v.get("byteOffset", 0):][:v["byteLength"]] for v in doc["bufferViews"]]
    for key, i in dict(prim["attributes"], indices=prim["indices"]).items():
        acc = doc["accessors"][i]
        data = indices.reshape(-1, 1) if key == "indices" else attrs[key]
        acc["count"] = len(data)
        if "min" in acc:
            acc["min"], acc["max"] = data.min(0).tolist(), data.max(0).tolist()
        views[acc["bufferView"]] = data.tobytes()
    write_glb(out, doc, views)
    if inspect(src)[1] != inspect(out)[1]:
        raise ValueError(f"{src.name}: rig changed")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("original", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    if args.original.resolve() == args.output.resolve():
        parser.error("Choose a separate output directory")
    args.output.mkdir(parents=True, exist_ok=True)
    for skin in ("", "__fire_nation_tank"):
        for suffix in ("", "_lod"):
            name = f"mecha_tank{skin}{suffix}.glb"
            repair(args.original / name, args.output / name)
