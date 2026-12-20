"""Refit localized skin/garment overlap and repair existing atlas assignments.

Usage: python tools/art/fit_clothing.py INPUT_MODEL_DIR OUTPUT_MODEL_DIR
Supply clean game exports from the fan-model importer, with their existing rigs.
"""
import io
from pathlib import Path
import sys

import numpy as np
from PIL import Image
from scipy import sparse
from scipy.spatial import cKDTree

from refit_rest import mix
from skin_models import read_glb, write_glb


MODELS = {
    "azula": (22303, 6347),
    "suki": (14457, 5460),
    "iroh__dragon_of_the_west": (21195, 7003),
}


def inset_skin(vertices, azula):
    """Tuck the body's hidden surfaces inside the supplied garment shells."""
    x, y, z = vertices.T
    if azula:
        cuff = 0.445
        leg_x = np.interp(y, [0.0, 0.12, 0.25, 0.45], [0.200, 0.193, 0.174, 0.158])
        leg_z = np.interp(y, [0.0, 0.08, 0.30, 0.45], [0.023, -0.047, -0.044, -0.022])
        upper = mix((y - 0.96) / 0.055) * mix((1.39 - y) / 0.08) * mix((abs(x) - 0.133) / 0.061)
        arm_x = np.interp(y, [0.96, 1.12, 1.25, 1.37], [0.282, 0.255, 0.216, 0.176])
        arm_z = np.interp(y, [0.96, 1.14, 1.37], [-0.147, -0.107, -0.041])
    else:
        cuff = 0.241
        leg_x = np.interp(y, [0.0, 0.10, 0.25], [0.147, 0.145, 0.150])
        leg_z = np.interp(y, [0.0, 0.08, 0.25], [0.012, -0.037, -0.018])

    inset = (0.40 if azula else 0.34) * mix((cuff + 0.025 - y) / 0.065)
    nx = x + inset * (np.sign(x) * leg_x - x)
    nz = z + inset * (leg_z - z)
    ny = y + 0.007 * mix((0.075 - y) / 0.075)
    if azula:
        nx += 0.52 * upper * (np.sign(x) * arm_x - x)
        nz += 0.52 * upper * (arm_z - z)
    return np.column_stack((nx, ny, nz))


def hand_components(pos, faces):
    """Select Iroh's four detached hand shells on the full mesh."""
    welded, lookup = np.unique(pos.round(5), axis=0, return_inverse=True)
    links = lookup.reshape(-1)[faces]
    graph = sparse.coo_matrix((np.ones(links.size), (links.ravel(), links[:, [1, 2, 0]].ravel())),
                              shape=(len(welded), len(welded)))
    _, groups = sparse.csgraph.connected_components(graph, directed=False)
    vertex_group = groups[lookup.reshape(-1)]
    x, y, z = pos.T
    envelope = (abs(x) > 0.418) & (y < 0.844) & (z > -0.143) & (z < 0.019)
    totals = np.bincount(vertex_group)
    local = np.bincount(vertex_group, weights=envelope)
    hands = (totals == local) & (totals >= 500)
    if hands.sum() != 4:
        raise ValueError("Four original hand shells expected")
    return hands[vertex_group]


def repair(source, target, name, expected_count, full_hands=None):
    doc, chunk = read_glb(source)
    if doc["asset"].get("extras", {}).get("clothingFit"):
        raise ValueError(f"{source} already fitted")
    views = [chunk[v["byteOffset"]: v["byteOffset"] + v["byteLength"]] for v in doc["bufferViews"]]
    primitive, = doc["meshes"][0]["primitives"]

    def accessor(key):
        return doc["accessors"][primitive["attributes"][key]]

    def read(key, components):
        a = accessor(key)
        return np.frombuffer(views[a["bufferView"]], dtype="<f4").reshape(a["count"], components)

    def store(key, values):
        a = accessor(key)
        if "min" in a:
            a.update(min=values.min(0).tolist(), max=values.max(0).tolist())
        if not np.isfinite(values).all():
            raise ValueError(f"Nonfinite {key} in {source}")
        views[a["bufferView"]] = values.astype("<f4").tobytes()

    pos = read("POSITION", 3)
    if len(pos) != expected_count:
        raise ValueError(f"Unsupported export of {source}")
    uv = read("TEXCOORD_0", 2)
    image = np.array(Image.open(io.BytesIO(views[doc["images"][0]["bufferView"]])).convert("RGB"))
    h, w = image.shape[:2]
    tx = np.clip((uv[:, 0] * w).astype(int), 0, w - 1)
    ty = np.clip((uv[:, 1] * h).astype(int), 0, h - 1)
    sampled = image[ty, tx].astype(int)
    if name.startswith("iroh"):
        # The hands are separate solid-colour pieces. Reuse the face's
        # existing skin swatch where the imported hands carry the robe red.
        robe = np.all(sampled == (125, 42, 31), axis=1)
        if full_hands is None:
            indices = doc["accessors"][primitive["indices"]]
            dtype = {5123: "<u2", 5125: "<u4"}[indices["componentType"]]
            faces = np.frombuffer(views[indices["bufferView"]], dtype=dtype).reshape(-1, 3)
            paint = robe & hand_components(pos, faces)
            full_hands = cKDTree(pos[robe]), paint[robe]
        else:
            tree, hand = full_hands
            distances, nearest = tree.query(pos[robe])
            paint = robe.copy()
            paint[robe] = (distances < 0.025) & hand[nearest]
        skin = np.where(np.all(sampled == (243, 220, 188), axis=1))[0]
        if len(skin) == 0 or np.count_nonzero(paint) < 70:
            raise ValueError(f"Hand or skin atlas swatch missing in {source}")
        texel = (np.array([tx[skin[0]], ty[skin[0]]]) + 0.5) / np.array([w, h])
        new_uv = uv.copy()
        new_uv[paint] = texel
        store("TEXCOORD_0", new_uv)
        print(f"{source.name}: skin swatch on {paint.sum()} hand vertices")
    else:
        azula = name == "azula"
        ref = (242, 211, 184) if azula else (241, 194, 164)
        skin = np.abs(sampled - ref).max(axis=1) < 12
        inset = inset_skin(pos, azula)
        changed = skin & np.any(abs(inset - pos) > 1e-6, axis=1)
        if changed.sum() < 70:
            raise ValueError(f"Skin layer missing in {source}")
        points = pos[changed].astype(float)
        # Transport the old smooth normals through the same local deformation.
        steps = np.eye(3) * 1e-5
        jacobian = np.stack([(inset_skin(points + d, azula) - inset_skin(points - d, azula)) / 2e-5 for d in steps], axis=1)
        normal = read("NORMAL", 3).copy()
        fitted = np.linalg.solve(jacobian, normal[changed, :, None]).squeeze(2)
        normal[changed] = fitted / np.maximum(np.linalg.norm(fitted, axis=1, keepdims=True), 1e-6)
        fitted_pos = pos.copy()
        fitted_pos[changed] = inset[changed]
        store("POSITION", fitted_pos)
        store("NORMAL", normal)
        print(f"{source.name}: {changed.sum()} skin vertices tucked, max move {np.linalg.norm(fitted_pos - pos, axis=1).max():.3f} m")
    doc["asset"].setdefault("extras", {})["clothingFit"] = 1
    write_glb(target, doc, views)
    return full_hands


if __name__ == "__main__":
    source_dir, target_dir = map(Path, sys.argv[1:])
    for name, counts in MODELS.items():
        full_hands = None
        for suffix, count in zip(("", "_lod"), counts):
            model = f"{name}{suffix}.glb"
            full_hands = repair(source_dir / model, target_dir / model, name, count, full_hands)
