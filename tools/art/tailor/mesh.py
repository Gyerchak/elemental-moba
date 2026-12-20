"""Small indexed loft and skinning primitives for fitting separate pieces to a supplied rig.

Coordinates are metres, Y up, +Z forward. Ring angle zero is the front. Colours
are sRGB design swatches, converted once on export. No Blender add-ons required.
"""

from functools import lru_cache
from pathlib import Path
from io import BytesIO
from PIL import Image
import numpy as np

from skin_models import read_glb, write_glb


@lru_cache(None)
def rgb(code):
    return np.array(tuple(bytes.fromhex(code)), dtype=float) / 255.0


def colour(c):
    return rgb(c) if isinstance(c, str) else np.asarray(c, float)


def mix(a, b, t):
    return colour(a) * (1 - t) + colour(b) * t


def ramp(v, low, high):
    t = min(1.0, max(0.0, (v - low) / (high - low)))
    return t * t * (3 - 2 * t)


def normalized(v):
    return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1.0e-12)


def pigment_atlas(source, low):
    """Pack a procedural brocade field and the supplied unmodified face tile in a single PNG."""
    w, h = (512, 512) if low else (1024, 1024)
    t = 218 if low else 720
    y, x = np.mgrid[:h, :w].astype(float) / h
    # Long irregular dye washes, directional thread, and a subtle repeat in
    # the cloth. Geometry carries the main colours and the metallic trim.
    warp = 3.1 * np.sin(y * 12 + x * 7) + 0.32 * np.cos(x * 35 - y * 17)
    strand = np.cos(106 * x + warp) + 0.4 * np.sin(y * 330 + x * 70)
    wash = np.cos(17 * x + 2.6 * np.sin(9 * y)) + 0.58 * np.cos(38 * x - 4.1 * y)
    weave = 0.5 * (np.sin(x * 873 + y * 194) + np.cos(x * 177 - y * 919))
    pattern = np.cos(92 * x + warp) * np.cos(78 * y + 0.35 * np.sin(x * 47))
    damask = np.exp(-(((pattern - 0.37) * 10) ** 2))
    luma = 246 + 3.8 * wash + 1.65 * strand + 2.8 * weave - 6.5 * damask
    base = np.stack((luma + 2, luma, luma - 1), axis=-1).clip(0, 255).astype("uint8")
    im = Image.fromarray(base)
    with Image.open(source) as portrait:
        if portrait.size != (256, 256):
            raise ValueError("The portrait fit requires the 256 px supplied icon")
        # The portrait is a native-size island. A gutter at all sampled edges
        # keeps neighbouring swatches out of the texture filter.
        im.paste(portrait, (w - 256, 0))
    buffer = BytesIO()
    im.save(buffer, format="PNG")
    return buffer.getvalue(), w, h, t


class Mesh:
    """Faces share vertices within a surface. A separate grid creates a hard edge."""

    def __init__(self, rig, low=False):
        self.low = low
        self.doc, blob = read_glb(Path(rig))
        self.views = [blob[v.get("byteOffset", 0) : v.get("byteOffset", 0) + v["byteLength"]] for v in self.doc["bufferViews"]]
        skin = self.doc["skins"][0]
        self.joints = {self.doc["nodes"][n]["name"]: i for i, n in enumerate(skin["joints"])}
        acc = self.doc["accessors"][skin["inverseBindMatrices"]]
        inv = np.frombuffer(
            self.views[acc["bufferView"]], "<f4", offset=acc.get("byteOffset", 0), count=16 * len(self.joints)
        ).reshape(-1, 4, 4)
        self.pivots = np.linalg.inv(inv.transpose(0, 2, 1))[:, :3, 3].astype(float)
        self.parts = [[], []]
        self.section = "garment"
        self.stats = {}

    def n(self, near, far):
        return far if self.low else near

    def grid(self, coordinates, colors, weights, wrap=False, reverse=False, uv=None, caps=False):
        """One rectangular patch. Positive winding is column tangent cross row tangent."""
        points = np.asarray(coordinates, float)
        h, w, _ = points.shape
        ids = np.arange(h * w).reshape(h, w)
        if wrap:
            ids = np.c_[ids, ids[:, 0]]
        a, b = ids[:-1, :-1], ids[:-1, 1:]
        c, d = ids[1:, :-1], ids[1:, 1:]
        tri = np.stack([a, b, d, d, c, a], -1).reshape(-1, 3)
        p = points.reshape(-1, 3)
        cs = np.broadcast_to(colour(colors), points.shape).reshape(-1, 3)
        if uv is None:
            tc = np.zeros((len(p), 2))
        else:
            tc = np.asarray(uv, float).reshape(-1, 2)
        jw = np.zeros((len(p), 4))
        ji = np.zeros((len(p), 4), dtype=int)
        if callable(weights):
            for i, q in enumerate(p):
                value = weights(*q)
                if isinstance(value, dict):
                    values = [(k, v) for k, v in value.items() if v > 1e-7]
                    if not values or len(values) > 4:
                        raise ValueError(f"Invalid weights {value}")
                    for j, (k, v) in enumerate(values):
                        ji[i, j], jw[i, j] = self.joints[k], v
                else:
                    ji[i, 0], jw[i, 0] = self.joints[value], 1
            jw /= jw.sum(1, keepdims=True)
        else:
            ji[:, 0], jw[:, 0] = self.joints[weights], 1
        if not (np.isfinite(p).all() and np.isfinite(jw).all() and np.allclose(jw.sum(1), 1)):
            raise ValueError(f"Invalid geometry or weighting in {self.section}")
        if caps:
            if not wrap or uv is not None:
                raise ValueError("Caps need an untextured closed ring")
            # Duplicate each boundary for a flat hem or bevel end.
            for row, up in [(0, False), (h - 1, True)]:
                ring = np.arange(row * w, (row + 1) * w)
                ii = len(p) + np.arange(w)
                cap = np.stack((ii, np.roll(ii, -1), np.full(w, len(p) + w)), -1)
                tri = np.vstack((tri, cap if up else cap[:, ::-1]))
                p = np.vstack((p, p[ring], p[ring].mean(0)))
                cs = np.vstack((cs, cs[ring], cs[ring].mean(0) * 0.85))
                tc = np.vstack((tc, tc[ring], tc[ring].mean(0)))
                ji = np.vstack((ji, ji[ring], ji[ring[0]]))
                jw = np.vstack((jw, jw[ring], jw[ring[0]]))
        if reverse:
            tri = tri[:, ::-1]
        q = p[tri]
        faces = np.cross(q[:, 1] - q[:, 0], q[:, 2] - q[:, 0])
        ok = np.linalg.norm(faces, axis=1) > 1e-11
        tri, faces = tri[ok], faces[ok]
        if not len(tri):
            raise ValueError(f"Empty part in {self.section}")
        n = np.zeros_like(p)
        for corner in range(3):
            np.add.at(n, tri[:, corner], normalized(faces))
        if np.any(np.linalg.norm(n, axis=1) < 1.0e-9):
            raise ValueError(f"Isolated point in {self.section}")
        self.stats[self.section] = self.stats.get(self.section, 0) + len(tri)
        self.parts[int(uv is not None)].append((p, normalized(n), tc, ji, jw, np.clip(cs, 0, 1) ** 2.2, tri))

    def loft(self, rings, color, weights, n=20, deform=None, caps=True):
        """Horizontal cross-sections as (height, half width, half depth, x, z)."""
        a = np.arange(n) * np.pi * 2 / n
        rows, colors = [], []
        for i, row in enumerate(rings):
            y, w, d, x, z = (*row, 0.0, 0.0)[:5]
            pts = np.stack((x + w * np.sin(a), np.full(n, y), z + d * np.cos(a)), -1)
            if deform:
                deform(i, a, pts)
            rows.append(pts)
            cs = color(i, a) if callable(color) else colour(color)
            colors.append(np.broadcast_to(cs, (n, 3)))
        self.grid(rows, colors, weights, wrap=True, reverse=rings[-1][0] < rings[0][0], caps=caps)

    def cord(self, path, radius, color, weights, sides=8, flatten=1.0, closed=False, axis=None):
        """A continuous tube, with parallel-transported cross-sections and optional tapered ends."""
        p = np.asarray(path, float)
        rs = np.broadcast_to(np.asarray(radius, float), (len(p),))
        ts = normalized(np.roll(p, -1, 0) - np.roll(p, 1, 0) if closed else np.gradient(p, axis=0))
        v = np.eye(3)[np.argmin(abs(ts[0]))] if axis is None else np.asarray(axis, float)
        u = np.empty_like(p)
        for i, t in enumerate(ts):
            v = normalized(v - np.dot(v, t) * t)
            u[i] = v
        v = np.cross(ts, u)
        a = np.arange(sides) * np.pi * 2 / sides
        grid = p[:, None] + rs[:, None, None] * (
            u[:, None] * np.cos(a)[None, :, None] + v[:, None] * flatten * np.sin(a)[None, :, None]
        )
        cs = np.broadcast_to(colour(color), (len(p), 3))
        if closed:
            grid, cs = np.concatenate((grid, grid[:1])), np.vstack((cs, cs[:1]))
        self.grid(grid, cs[:, None], weights, wrap=True, caps=not closed)

    def export(self, filename, portrait):
        """Replace only the geometric streams. Keep animation accessors, joints and bind transforms."""
        doc = self.doc
        attrs = ("POSITION", "NORMAL", "TEXCOORD_0", "JOINTS_0", "WEIGHTS_0", "COLOR_0")
        fmt = ("VEC3", "VEC3", "VEC2", "VEC4", "VEC4", "VEC3", "SCALAR")

        def stream(a, slot, kind):
            dtype = {5121: "u1", 5123: "<u2", 5125: "<u4", 5126: "<f4"}[kind]
            a = a.astype(dtype)
            if not np.isfinite(a).all():
                raise ValueError("Non-finite mesh data")
            i = len(doc["accessors"])
            data = dict(bufferView=len(self.views), componentType=kind, count=len(a), type=fmt[slot])
            if slot == 0:
                data.update(min=a.min(0).tolist(), max=a.max(0).tolist())
            doc["accessors"].append(data)
            doc["bufferViews"].append(dict(buffer=0, target=34963 if slot == 6 else 34962))
            self.views.append(a.tobytes())
            return i

        # Both regions share a single draw call. Rebuilding an existing
        # fitted mesh uses exactly the same rig and the same source portrait.
        pixels, w, h, split = pigment_atlas(portrait, self.low)
        group = []
        for region, patches in enumerate(self.parts):
            for p, n, tc, ji, jw, cs, tri in patches:
                if region:
                    tc = (tc * 256 + np.array([w - 256, 0])) / [w, h]
                else:
                    # In-plane coordinates on the front and back with a bias
                    # on the depth axis to keep side-facing areas legible.
                    tx = 0.5 + p[:, 0] * 0.96 + p[:, 2] * 0.42
                    ty = 0.95 - p[:, 1] * 0.45 + 0.072 * p[:, 2]
                    tc = np.stack([tx.clip(0.04, 0.96) * split / w, ty.clip(0.04, 0.96)], axis=-1)
                group.append((p, n, tc, ji, jw, cs, tri))
        offset = 0
        indices = []
        for part in group:
            indices.append(part[-1] + offset)
            offset += len(part[0])
        data = [np.vstack(a) for a in list(zip(*group))[:6]]
        data.append(np.vstack(indices).ravel())
        keys = [
            stream(a, k, 5121 if k == 3 else (5123 if offset < 65536 else 5125) if k == 6 else 5126) for k, a in enumerate(data)
        ]
        new = [dict(attributes=dict(zip(attrs, keys)), indices=keys[-1], material=0)]
        doc["meshes"][0]["primitives"] = new
        doc["materials"] = [
            dict(
                name="Court brocade",
                doubleSided=True,
                pbrMetallicRoughness=dict(baseColorTexture=dict(index=0), metallicFactor=0, roughnessFactor=0.88),
            )
        ]
        doc["textures"] = [dict(source=0, sampler=0)]
        doc["samplers"] = [dict(magFilter=9729, minFilter=9987, wrapS=33071, wrapT=33071)]
        image = doc["images"][0]["bufferView"]
        doc["images"] = [dict(name="Portrait and cloth", bufferView=image, mimeType="image/png")]
        self.views[image] = pixels
        doc["asset"]["generator"] = "Elemental MOBA / tailor 1"
        doc["asset"]["extras"] = {"tailor": 1, "sections": self.stats}
        # Compact only the used views, so rebuilding from an already fitted file
        # never accumulates discarded meshes or shifts an animation to another stream.
        keep = [(p["attributes"], key) for p in new for key in attrs]
        keep += [(p, "indices") for p in new]
        keep += [(s, "inverseBindMatrices") for s in doc["skins"]]
        keep += [(s, k) for a in doc["animations"] for s in a["samplers"] for k in ("input", "output")]
        indices = sorted({p[k] for p, k in keep})
        lut = {n: i for i, n in enumerate(indices)}
        for p, k in keep:
            p[k] = lut[p[k]]
        doc["accessors"] = [doc["accessors"][n] for n in indices]
        refs = doc["accessors"] + doc["images"]
        indices = sorted({a["bufferView"] for a in refs})
        lut = {n: i for i, n in enumerate(indices)}
        for a in refs:
            a["bufferView"] = lut[a["bufferView"]]
        doc["bufferViews"] = [doc["bufferViews"][i] for i in indices]
        write_glb(Path(filename), doc, [self.views[i] for i in indices])
        print(Path(filename).name, sum(self.stats.values()), "triangles", self.stats)
