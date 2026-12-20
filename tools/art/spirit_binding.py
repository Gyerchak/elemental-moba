"""Fit the hovering sheet rig. The centre and curled tail move with the torso.

The importer calls bind() before export. The standalone command applies the same
envelope to the already painted pair without resampling any animation keys.
"""
import argparse
from pathlib import Path

import numpy as np

from check_rig import inspect, stream
from skin_models import read_glb


def ease(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def bind(weights, x, height):
    """x and height are fractions of the un-tilted body's full height."""
    # A bent tail can extend as far sideways as a tentacle. Let only the
    # outer, upper side branches articulate with the borrowed leg joints.
    wings = ease(.135, .245, abs(x)) * ease(.61, .8, height)
    branches = .58 * ease(.13, .26, abs(x)) * ease(.24, .49, height)
    side = np.zeros_like(height)
    for name in weights:
        if name.startswith(("upperarm_", "forearm_", "hand_")):
            weights[name] *= wings
        elif name.startswith(("thigh_", "shin_", "foot_")):
            weights[name] *= branches
        else:
            continue
        side += weights[name]
    trunk = np.clip(1 - side, 0, 1)
    lower = np.zeros_like(height)
    for name, joint in (("head", .78), ("neck", .70), ("chest", .56), ("spine", .42)):
        upper = ease(joint - .03, joint + .03, height)
        weights[name] = trunk * (upper - lower)
        lower = upper
    weights["hips"] = trunk * (1 - lower)
    return weights


def fit(src, dst):
    doc, binary = read_glb(src)
    raw = bytearray(src.read_bytes())
    view = memoryview(raw)[-len(binary):]
    attrs = doc["meshes"][0]["primitives"][0]["attributes"]
    pos, jid, values = (stream(doc, view, attrs[n]) for n in ("POSITION", "JOINTS_0", "WEIGHTS_0"))
    names = [doc["nodes"][j]["name"] for j in doc["skins"][0]["joints"]]
    if len(pos) not in (7172, 4613) or len(names) != 20 or values.dtype.kind != "f":
        raise ValueError(f"{src}: expected the original hovering sheet rig")
    dense = np.zeros((len(pos), len(names)))
    np.add.at(dense, (np.arange(len(pos))[:, None], jid), values)
    # Undo the 30-degree lean to locate the tail before the character was tilted.
    z = np.cos(np.pi / 6) * pos[:, 1] - .5 * pos[:, 2]
    weights = bind(dict(zip(names, dense.T)), pos[:, 0] / np.ptp(z), (z - z.min()) / np.ptp(z))
    dense = np.column_stack([weights[n] for n in names])
    jid[:] = np.argsort(-dense, axis=1, kind="stable")[:, :4]
    values[:] = np.take_along_axis(dense, jid, axis=1)
    values[:] /= values.sum(1)[:, None]
    with dst.open("xb") as file:
        file.write(raw)
    if inspect(src) != inspect(dst):
        raise ValueError("The rig changed")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    for suffix in ("", "_lod"):
        filename = f"unavaatu__vaatu{suffix}.glb"
        fit(args.source / filename, args.output / filename)
