#!/usr/bin/env python3
"""Ease abrupt skin weights on edges identified by em_view3d --check --edges.

Run on the source export used for the report. Writes candidates to a separate
directory. Review the reported poses and rerun the motion check before adoption.
This brush is for deformable surfaces. Rigid mechanisms need separate parts.
"""
import argparse
from collections import defaultdict
from pathlib import Path

import numpy as np

from check_rig import inspect, stream
from skin_models import read_glb


def soften(data, blob, edges):
    if len(data.get("skins", ())) != 1 or len(data["meshes"]) != 1 or len(data["meshes"][0]["primitives"]) != 1:
        raise ValueError("Expected one skinned triangle mesh with one material")
    prim = data["meshes"][0]["primitives"][0]
    attr = prim["attributes"]
    xyz, j, w = (stream(data, blob, attr[name]) for name in ("POSITION", "JOINTS_0", "WEIGHTS_0"))
    if "JOINTS_1" in attr or w.dtype.kind != "f" or w.shape[1] != 4:
        raise ValueError("Expected four floating point joint weights per vertex")
    tris = stream(data, blob, prim["indices"]).reshape(-1, 3)
    if not np.isfinite(xyz).all() or not np.isfinite(w).all() or w.min() < 0:
        raise ValueError("Invalid vertex or joint data")

    # Keep copies at UV seams together. Coincident parts with different
    # initial bindings remain independent, e.g. a cuff on top of a hand.
    _, first, groups = np.unique(np.column_stack((xyz, j, w)), axis=0, return_index=True, return_inverse=True)
    groups = groups.ravel()
    pairs = np.sort(np.column_stack((tris.ravel(), np.roll(tris, -1, axis=1).ravel())), axis=1)
    if set(edges) - set(map(tuple, pairs.tolist())):
        raise ValueError("The edge report does not match this mesh")
    dense = np.zeros((len(first), len(data["skins"][0]["joints"])))
    np.add.at(dense, (np.arange(len(first))[:, None], j[first]), w[first])
    a, b = np.array(list(edges)).T
    a, b = groups[a], groups[b]
    # Spread the change on the mesh, never to a close but detached surface.
    # The worst observed pose controls the adjustment at each end of an edge.
    gain = np.clip(1 - .86 / np.array(list(edges.values())), 0, .8)
    strength = np.zeros(len(first))
    for endpoints in (a, b):
        np.maximum.at(strength, endpoints, gain)
    neighbors = np.unique(groups[pairs], axis=0)
    src, dst = np.concatenate((neighbors, neighbors[:, ::-1])).T
    for _ in range(2):
        np.maximum.at(strength, dst, .42 * strength[src])
    take = strength[dst] > 0
    src, dst = src[take], dst[take]
    rows = np.flatnonzero(strength)
    count = np.bincount(dst, minlength=len(first))[rows, None]
    for _ in range(5):
        acc = np.zeros_like(dense)
        np.add.at(acc, dst, dense[src])
        dense[rows] += strength[rows, None] * (acc[rows] / count - dense[rows])

    corners = np.flatnonzero(strength[groups])
    values = dense[groups[corners]]
    joints = np.argsort(-values, axis=1, kind="stable")[:, :4]
    weights = np.take_along_axis(values, joints, axis=1)
    if not np.isfinite(weights).all() or np.any(weights.sum(axis=1) <= 0):
        raise ValueError("Cannot normalize the corrected weights")
    j[corners] = joints
    w[corners] = weights / weights.sum(axis=1)[:, None]
    return len(corners)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("report", type=Path)
    parser.add_argument("source", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("files", nargs="*", help="restrict to these .glb filenames")
    args = parser.parse_args()
    targets = defaultdict(dict)
    for line in args.report.read_text().splitlines():
        if not line.startswith("edge "):
            continue
        _, a, b, ratio, name = line.split(maxsplit=4)
        if args.files and name not in args.files:
            continue
        if name != Path(name).name or not name.endswith(".glb"):
            parser.error("Expected a GLB filename")
        targets[name][int(a), int(b)] = float(ratio)
    if not targets or set(args.files) - set(targets):
        parser.error("No edge report for one or more requested models")
    args.output.mkdir(parents=True, exist_ok=True)
    for name, edges in targets.items():
        source, out = args.source / name, args.output / name
        data, binary = read_glb(source)
        # Preserve the JSON and all other streams exactly, including normals,
        # material masks, original clip data and inverse bind matrices.
        glb = bytearray(source.read_bytes())
        changed = soften(data, memoryview(glb)[-len(binary):], edges)
        with out.open("xb") as f:
            f.write(glb)
        if inspect(source) != inspect(out):
            raise ValueError(f"{name}: the topology, rig or clips changed")
        print(f"{name}: eased {len(edges)} edges across {changed} corners")


if __name__ == "__main__":
    main()
