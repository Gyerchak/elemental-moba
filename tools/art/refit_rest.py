"""Refit the existing fan model's static prop and rest expression in both supplied meshes.

Only vertex positions and normals change. Copyright and licence information for the
two original files is recorded in resourcepacks/avatar_legends/CREDITS.txt.
"""

from pathlib import Path
import numpy as np
from scipy import sparse
import sys
from skin_models import read_glb, write_glb


def mix(x):
    t = np.clip(x, 0, 1)
    return t * t * (3 - 2 * t)


def face(v):
    x, y, z = v.T
    # Lower both upper lids toward the eyes and settle the raised brows.
    # Map the high brow ridge and its baked shadow together.
    r = abs(x)
    front = mix((z + 0.139) / 0.057)
    smile = mix((0.075 - r) / 0.030)
    upper = np.interp(
        y,
        [1.077, 1.14, 1.168, 1.20, 1.23, 1.24, 1.255, 1.279, 1.295, 1.32, 1.346, 1.368, 1.416],
        [1.077, 1.150, 1.192, 1.197, 1.204, 1.23, 1.253, 1.278, 1.291, 1.302, 1.315, 1.329, 1.416],
    )
    jaw = mix((y - 1.122) / 0.041) * mix((1.26 - y) / 0.046)
    edge = mix((y - 1.235) / 0.045)
    cheek = front * (smile * (1 - edge) + mix((0.109 - r) / 0.021) * edge)
    ny = y + cheek * (upper - y + 0.003 * mix((r - 0.01) / 0.046) * jaw)
    lower = front * mix((1.285 - y) / 0.054) * mix((y - 1.10) / 0.06)
    nx = x * (1 - 0.18 * lower * (1 - mix((r - 0.08) / 0.04)))
    # Taper the nose against the continuous plane of the cheeks.
    nose = mix((0.029 - r) / 0.014) * mix((y - 1.225) / 0.021) * mix((1.295 - y) / 0.024) * mix((z + 0.061) / 0.027)
    nz = z + 0.005 * jaw * cheek - 0.015 * nose
    ny += 0.003 * nose
    nx -= x * 0.46 * nose
    eyes = mix((0.097 - r) / 0.028) * mix((r - 0.013) / 0.013) * mix((y - 1.229) / 0.025) * mix((1.332 - y) / 0.025) * front
    ny -= 0.124 * eyes * (ny - 1.276)
    nx -= 0.22 * eyes * (nx - np.sign(x) * 0.035)
    nx *= 1 + 0.059 * mix((y - 1.166) / 0.099)
    nx -= (
        x * 0.19 * mix((0.066 - r) / 0.032) * mix((z + 0.073) / 0.039) * mix((y - 1.153) / 0.017) * mix((1.243 - y) / 0.016)
    )
    # Smooth the corner between the jaw and the smile at both mesh densities.
    limit = 1.156 + 0.057 * (np.minimum(abs(nx), 0.10) / 0.090) ** 1.85
    ny += mix((y - 1.123) / 0.033) * front * np.maximum(0, limit - ny) * 0.94
    return np.column_stack((nx, ny, nz))


def brows(v):
    x, y, z = v.T
    nx = x * 1.093 - 0.011 * np.sign(x)
    ny = 1.313 + 0.71 * (y - 1.355) + 0.19 * (abs(x) - 0.048)
    nz = z + 0.013 + 0.094 * (abs(x) - 0.05)
    return np.column_stack((nx, ny, nz))


def fold(v):
    x, y, z = v.T
    # Restoring the pole's radius separately from the sail keeps it visible
    # from the front. Roll the two leaves inward toward the hand grip.
    dx = x + 0.30496
    dz = z + 0.132
    ax = np.abs(dx)
    shaft = mix((0.005 - ax) / 0.003)
    rib = np.sign(dx) * (0.009 + 0.011 * mix(ax / 0.052))
    nx = np.where(ax < 0.003, dx * 3.1, rib)
    nz = dz * (0.9 + 0.38 * shaft) + (1 - shaft) * np.sin(dx * 85) * 0.005
    return np.column_stack((nx - 0.30496, y, nz - 0.132))


def fit(source, target):
    doc, chunk = read_glb(source)
    if doc["asset"].get("extras", {}).get("restFit"):
        raise ValueError("already fitted")
    views = [chunk[v["byteOffset"] : v["byteOffset"] + v["byteLength"]] for v in doc["bufferViews"]]
    m = doc["meshes"][0]["primitives"][0]

    def index(key):
        return doc["accessors"][m["indices"] if key == "indices" else m["attributes"][key]]

    def arr(key):
        a = index(key)
        return np.frombuffer(
            views[a["bufferView"]], {5126: "<f4", 5121: "u1", 5123: "<u2", 5125: "<u4"}[a["componentType"]]
        ).reshape(a["count"], -1)

    pos = arr("POSITION").copy()
    if len(pos) not in (14379, 4776):
        raise ValueError("Unsupported export")
    normal = arr("NORMAL").copy()
    joints = [doc["nodes"][i]["name"] for i in doc["skins"][0]["joints"]]
    f = arr("indices").reshape(-1, 3)
    weld, ids = np.unique(pos.round(5), axis=0, return_inverse=True)
    links = ids.reshape(-1)[f]
    graph = sparse.coo_matrix((np.ones(f.size), (links.ravel(), links[:, [1, 2, 0]].ravel())), shape=(len(weld),) * 2)
    _, groups = sparse.csgraph.connected_components(graph, directed=False)
    labels = groups[ids.reshape(-1)]
    candidates = (
        (arr("JOINTS_0")[:, 0] == joints.index("hand_R"))
        & (abs(pos[:, 0] + 0.305) < 0.06)
        & (abs(pos[:, 2] + 0.132) < 0.009)
    )
    whole = np.bincount(labels) == np.bincount(labels, weights=candidates)
    prop = whole[labels]
    assert prop.sum() > 200
    before = pos.copy()
    x, y, z = pos.T
    near = (y > 1.342) & (y < 1.38) & (abs(x) > 0.031) & (abs(x) < 0.087) & (z > -0.064)
    brow = (np.bincount(labels) == np.bincount(labels, weights=near))[labels]
    if not brow.any():
        raise ValueError("Brow geometry not found")
    for region, fn in [(pos[:, 1] > 1.077, face), (prop, fold), (brow, brows)]:
        v = before[region].astype("d")
        pos[region] = fn(v)
        jac = np.stack([(fn(v + d) - fn(v - d)) / 0.00002 for d in np.eye(3) * 0.00001], axis=1)
        n = (np.linalg.pinv(jac) @ normal[region, :, None]).squeeze(2)
        norm = np.linalg.norm(n, axis=1, keepdims=True)
        normal[region] = np.where(norm > 0.01, n / np.maximum(norm, 0.01), normal[region])
    # Relax the shaded join over the transferred jaw vertices.
    ii = ids.reshape(-1)
    ns = normal.copy().astype("d")
    for _ in range(3):
        data = np.vstack([np.bincount(ii, weights=w) for w in ns.T]).T
        data /= np.maximum(np.linalg.norm(data, axis=1, keepdims=True), 0.001)
        data = (graph @ data)[ii]
        data /= np.maximum(np.linalg.norm(data, axis=1, keepdims=True), 0.001)
        region = (before[:, 1] > 1.125) & (before[:, 2] > -0.11) & (~brow) & (~prop)
        ns[region] = ns[region] * 0.74 + data[region] * 0.26
    x, y, z = pos.T
    w = (
        mix((y - 1.13) / 0.055)
        * mix((1.355 - y) / 0.038)
        * mix((z + 0.081) / 0.048)
        * mix((0.105 - abs(x)) / 0.032)
        * (~brow)
    )[:, None]
    radial = np.column_stack((x * 0.77, (y - 1.279) * 0.62, z + 0.149))
    ns = ns * (1 - 0.68 * w) + 0.68 * w * radial / np.maximum(np.linalg.norm(radial, axis=1, keepdims=True), 0.001)
    normal[region] = (ns / np.maximum(np.linalg.norm(ns, axis=1, keepdims=True), 0.001))[region]
    for key, buf in [("POSITION", pos), ("NORMAL", normal)]:
        a = index(key)
        if "min" in a:
            a.update(min=buf.min(0).tolist(), max=buf.max(0).tolist())
        assert np.isfinite(buf).all()
        views[a["bufferView"]] = buf.tobytes()
    doc["asset"].setdefault("extras", {})["restFit"] = 1
    write_glb(target, doc, views)
    print(
        source.name,
        len(pos),
        prop.sum(),
        "max displacement",
        np.max(abs(pos - before)),
        len(doc["animations"]),
        "original clips",
    )


if __name__ == "__main__":
    for file in ("aang.glb", "aang_lod.glb"):
        fit(Path(sys.argv[1]) / file, Path(sys.argv[2]) / file)
