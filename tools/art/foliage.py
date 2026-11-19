"""[U-667] Foliage as real 3D models (inside Blender, called by world_models.py): trees with leaf cards cut out by their alpha, a pine,
a burned tree, leafy shrubs and the long grass of a bush cell. Every part of a model uses ONE atlas: a bark strip (left quarter) and one card picture
(art/raw/cards/<name>.png from tools/art/hq_art.py cards: leaves on white, cut out here; without it a plain painted blob of leaves);
the leaves are cut-out (glTF alphaMode MASK, two-sided: the renderer's alpha_cut), their normals point out of the crown (soft round
light, no flat cards), their vertex colour darkens the inside and the bottom of a crown (ambient occlusion). Units: metres, z up,
the front −y; the foot point at the origin.

    tree(kind, seed, stage)  kind: "broad" (round crown), "tall" (slender), "pine" (tiers of needles); stage: "whole", "bare" (leafless,
                             charred: burning or put out), "burned" (a burnt stump), "lod" (the far model)
    shrub(seed), grass_patch(seed) (the game's `bush`: long grass over one cell)
"""
import math
import os
import random

import bpy
import numpy as np
from mathutils import Matrix, Vector

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
CARDS = os.path.join(os.environ.get("EM_ART", os.path.join(ROOT, "art")), "raw", "cards")
ATLAS = 1024
BARK_W = 256  # (the bark strip's width; the card fills the rest: 768 × 768 at the top right)


def _picture(name, size):
    """a card picture as RGBA floats (row 0 = the top), size × size"""
    path = os.path.join(CARDS, name + ".png")
    if os.path.exists(path):
        img = bpy.data.images.load(path)
        img.scale(size[0], size[1])
        px = np.empty(size[0] * size[1] * 4, np.float32)
        img.pixels.foreach_get(px)
        bpy.data.images.remove(img)
        return px.reshape(size[1], size[0], 4)[::-1].copy()
    print(f"foliage: no {path} (hq_art.py cards): plain leaves", flush=True)
    rnd = np.random.default_rng(len(name))
    yy, xx = np.mgrid[0:size[1], 0:size[0]] / max(size)
    out = np.ones((size[1], size[0], 4), np.float32)
    if name == "bark":
        out[..., :3] = np.array([0.32, 0.22, 0.13]) * (0.75 + 0.25 * np.sin(xx * 90 + rnd.random() * 6))[..., None]
        return out
    blob = np.zeros(xx.shape)
    for _ in range(60):  # (round leafy blobs)
        cx, cy, r = rnd.random(), rnd.random(), 0.04 + 0.06 * rnd.random()
        blob = np.maximum(blob, 1 - ((xx - cx) ** 2 + (yy - cy) ** 2) / r ** 2)
    out[..., :3] = np.array([0.2, 0.42, 0.14]) * (0.6 + 0.4 * blob)[..., None]
    out[..., :3][blob <= 0] = 1.0
    return out


def _cut(px, round_cut):
    """leaves on white → alpha (the white goes), the colours spread under the cut-away part (no white fringe when filtered);
    round_cut: the card's corners fade (a round card: no straight edge where the picture ended)"""
    rgb = px[..., :3]
    a = np.clip((0.93 - rgb.min(axis=2)) / 0.12, 0, 1)
    if round_cut:
        h, w = a.shape
        yy, xx = np.mgrid[0:h, 0:w]
        r = np.hypot((xx + 0.5) / w - 0.5, (yy + 0.5) / h - 0.5) / 0.5
        a *= np.clip((1.0 - r) / 0.12, 0, 1)
    keep = a > 0.5
    c = np.where(keep[..., None], rgb, 0)
    m = keep.copy()
    for _ in range(24):
        n = np.zeros_like(c)
        k = np.zeros(m.shape, np.float32)
        for dy, dx in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            ok = np.roll(np.roll(m, dy, 0), dx, 1)
            n += np.roll(np.roll(c, dy, 0), dx, 1) * ok[..., None]
            k += ok
        grow = ~m & (k > 0)
        c[grow] = n[grow] / k[grow][..., None]
        m |= grow
    return np.concatenate([c, a[..., None]], axis=2)


def atlas(card, work):
    """ONE image: the bark strip on the left, the cut-out card at the top right"""
    out = np.zeros((ATLAS, ATLAS, 4), np.float32)
    out[..., 3] = 1.0
    out[:, :BARK_W] = _picture("bark", (BARK_W, ATLAS))
    cw = ATLAS - BARK_W
    out[:cw, BARK_W:] = _cut(_picture(card, (cw, cw)), card in ("leaves", "needles", "bush"))
    out[cw:, BARK_W:] = out[cw - 1:cw, BARK_W:]  # (unused: the card's last row)
    img = bpy.data.images.new("foliage", ATLAS, ATLAS, alpha=True)
    img.pixels.foreach_set(out[::-1].ravel())
    img.filepath_raw, img.file_format = os.path.join(work, "atlas.png"), "PNG"
    img.save()
    return img


def materials(img):
    """the bark (opaque, one side) and the leaves (cut out by the picture's alpha, two sides) on the same atlas"""
    out = []
    for name, cut in (("bark", False), ("leaf", True)):
        m = bpy.data.materials.new(name)
        m.use_nodes = True
        nt = m.node_tree
        b = nt.nodes["Principled BSDF"]
        b.inputs["Roughness"].default_value = 0.8
        tex = nt.nodes.new("ShaderNodeTexImage")
        tex.image = img
        vc = nt.nodes.new("ShaderNodeVertexColor")
        mul = nt.nodes.new("ShaderNodeMix")
        mul.data_type, mul.blend_type = "RGBA", "MULTIPLY"
        mul.inputs["Factor"].default_value = 1.0
        nt.links.new(tex.outputs["Color"], mul.inputs["A"])
        nt.links.new(vc.outputs["Color"], mul.inputs["B"])
        nt.links.new(mul.outputs["Result"], b.inputs["Base Color"])
        if cut:  # (Math ROUND = the glTF exporter's alphaMode MASK, cut-off 0.5)
            rnd = nt.nodes.new("ShaderNodeMath")
            rnd.operation = "ROUND"
            nt.links.new(tex.outputs["Alpha"], rnd.inputs[0])
            nt.links.new(rnd.outputs[0], b.inputs["Alpha"])
        m.use_backface_culling = not cut
        out.append(m)
    return out


class Mesh:
    """corners, faces (material 0 bark / 1 leaf), a UV and a colour per face corner, a normal per face corner"""

    def __init__(self):
        self.v, self.f, self.mat, self.uv, self.col, self.nrm = [], [], [], [], [], []

    def face(self, idx, uvs, mat, col, nrm):
        self.f.append(idx)
        self.mat.append(mat)
        self.uv += uvs
        self.col += col
        self.nrm += nrm

    def tube(self, pts, radii, sides=8, dark=1.0, v0=0.0, blunt=False):
        """a branch along pts (its radius at each point), closed at its tip; bark UV round it and along it"""
        pts = [Vector(p) for p in pts]
        base = len(self.v)
        rings = []
        length = v0
        for i, (p, r) in enumerate(zip(pts, radii)):
            d = (pts[min(i + 1, len(pts) - 1)] - pts[max(i - 1, 0)]).normalized()
            side = d.orthogonal().normalized()
            up = d.cross(side)
            if i:
                length += (p - pts[i - 1]).length
            ring = []
            for k in range(sides):
                a = 2 * math.pi * k / sides
                n = side * math.cos(a) + up * math.sin(a)
                ring.append((len(self.v), n, length))
                self.v.append(p + n * r)
            rings.append(ring)
        u = lambda k: BARK_W / ATLAS * k / sides  # noqa: E731
        vv = lambda s: 1.0 - min(0.999, s / 5.0)  # noqa: E731  (5 m of bark down the strip)
        for a, b in zip(rings, rings[1:]):
            for k in range(sides):
                k2 = (k + 1) % sides
                idx = [a[k][0], a[k2][0], b[k2][0], b[k][0]]
                uvs = [(u(k), vv(a[k][2])), (u(k + 1), vv(a[k2][2])), (u(k + 1), vv(b[k2][2])), (u(k), vv(b[k][2]))]
                self.face(idx, uvs, 0, [(dark, dark, dark, 1)] * 4, [tuple(a[k][1]), tuple(a[k2][1]), tuple(b[k2][1]), tuple(b[k][1])])
        tip = len(self.v)  # (the tip closed by a cone point; [U-679] blunt: a low one, a broken end)
        self.v.append(pts[-1] + (pts[-1] - pts[-2]).normalized() * radii[-1] * (0.2 if blunt else 1.0))
        last = rings[-1]
        for k in range(sides):
            k2 = (k + 1) % sides
            n = tuple((pts[-1] - pts[-2]).normalized())
            self.face([last[k][0], last[k2][0], tip], [(u(k), vv(last[k][2])), (u(k + 1), vv(last[k2][2])), (u(k + 0.5), vv(last[k][2] + radii[-1]))],
                      0, [(dark, dark, dark, 1)] * 3, [n] * 3)
        return base

    def card(self, centre, size, rot, light, out_from, bottom=False):
        """one leaf card (a square, `rot` turns it) at centre; light: its colour (0 … 1, the inside darker); normals pointing out of
        out_from (the crown's middle); bottom: the card's lower edge is at centre (grass), else centre is its middle"""
        c, s = Vector(centre), size / 2
        corners = [(-s, 0, -s), (s, 0, -s), (s, 0, s), (-s, 0, s)]
        if bottom:
            corners = [(x, y, z + s) for x, y, z in corners]
        idx = []
        nrm = []
        for q in corners:
            p = c + rot @ Vector(q)
            idx.append(len(self.v))
            self.v.append(p)
            d = p - Vector(out_from)
            nrm.append(tuple(d.normalized()) if d.length > 1e-4 else (0, 0, 1))
        cw = (ATLAS - BARK_W) / ATLAS
        u0, v1 = BARK_W / ATLAS, 1.0
        uvs = [(u0, v1 - cw), (u0 + cw, v1 - cw), (u0 + cw, v1), (u0, v1)]
        self.face(idx, uvs, 1, [(light, light, light, 1)] * 4, nrm)

    def object(self, name, mats):
        me = bpy.data.meshes.new(name)
        me.from_pydata([tuple(p) for p in self.v], [], self.f)
        me.polygons.foreach_set("material_index", np.array(self.mat, np.int32))
        uv = me.uv_layers.new(name="atlas")
        uv.data.foreach_set("uv", np.array(self.uv, np.float32).ravel())
        col = me.color_attributes.new("Color", "BYTE_COLOR", "CORNER")
        col.data.foreach_set("color", np.array(self.col, np.float32).ravel())
        for m in mats:
            me.materials.append(m)
        for p in me.polygons:
            p.use_smooth = True
        me.normals_split_custom_set([tuple(n) for n in self.nrm])
        ob = bpy.data.objects.new(name, me)
        bpy.context.scene.collection.objects.link(ob)
        return ob


def _rot(rnd, tilt=1.0):
    """a random turn (tilt 0 = upright cards only turned round z)"""
    return (Matrix.Rotation(rnd.uniform(0, 2 * math.pi), 3, "Z") @ Matrix.Rotation(rnd.uniform(-1, 1) * tilt, 3, "X")
            @ Matrix.Rotation(rnd.uniform(-1, 1) * tilt * 0.6, 3, "Y"))


def _crown(M, rnd, centre, radii, n, size, tilt=1.0, per=3, inner=0.25):
    """leaf clusters (`per` crossed cards each) on and inside an ellipsoid crown; the inside and the bottom darker. [U-683] the outer
    clusters spread evenly over the crown (a golden-angle spiral, a little jitter): few big clusters cover it without holes; inner = the
    share of clusters inside it (only depth no camera sees: 0 for the light models)"""
    cx, cy, cz = centre
    rx, ry, rz = radii
    n_in = int(n * inner)
    n_out = n - n_in
    for i in range(n):
        inside = i >= n_out
        if inside:
            while True:
                d = Vector((rnd.uniform(-1, 1), rnd.uniform(-1, 1), rnd.uniform(-1, 1)))
                if 0.2 < d.length <= 1.0:
                    break
            d = d.normalized() * rnd.uniform(0.2, 0.55)
        else:  # (the spiral, from the top down to near the bottom: the bottom shows only from under the tree)
            z = 1.0 - 1.8 * (i + 0.5) / n_out
            r = math.sqrt(max(0.0, 1.0 - z * z))
            a = i * 2.39996 + rnd.uniform(-0.3, 0.3)
            d = Vector((math.cos(a) * r, math.sin(a) * r, z)) * rnd.uniform(0.75, 0.95)
        p = (cx + d.x * rx, cy + d.y * ry, cz + d.z * rz)
        light = (0.6 if inside else 0.8) + 0.2 * (0.5 + 0.5 * d.z)
        sz = size * rnd.uniform(0.85, 1.15)
        base = _rot(rnd, tilt)
        for k in range(per):
            M.card(p, sz, base @ Matrix.Rotation(k * math.pi / per, 3, "Z") @ Matrix.Rotation(0.6 * (k - (per - 1) / 2), 3, "X"), light, centre)


def tree(kind, seed, stage="whole"):
    """a tree (4.5 … 6 m) → (Mesh, card name). kind: "broad", "tall", "pine". [U-679] stage: "whole"; "bare" (its leaves burnt away: the
    charred trunk and branches still standing — it burns, or the fire was put out); "burned" (burnt down: a charred stump with fallen
    pieces, walked through); [U-683] "lod" (the far model: a few big cards on a 4-sided trunk). [U-683] The whole tree is light: a 6-sided
    trunk, 4-sided branches, a crown of a few big clusters of 2 cards spread evenly over it (was 9 sides, 6 sides and 48 clusters of 3
    cards, a quarter of them inside the crown where no camera sees them: the jungle's overdraw)"""
    rnd = random.Random(seed)
    M = Mesh()
    lod, bare = stage == "lod", stage == "bare"
    dark = 0.32 if stage in ("bare", "burned") else 1.0  # (charred)
    if stage == "burned":  # [U-679] the stump: a broken trunk, a few charred pieces lying round it
        h = {"broad": 1.1, "tall": 1.5, "pine": 1.3}[kind]
        r0 = {"broad": 0.26, "tall": 0.2, "pine": 0.22}[kind]
        M.tube([(0, 0, 0), (0.02, 0.01, h * 0.55), (rnd.uniform(-0.06, 0.06), rnd.uniform(-0.06, 0.06), h)], [r0, r0 * 0.85, r0 * 0.7], 6, dark, blunt=True)
        for j in range(3):  # (fallen pieces: short logs on the ground, pointing away all round)
            a = j * 2.094 + rnd.uniform(-0.3, 0.3)
            d0, ln = rnd.uniform(0.35, 0.6), rnd.uniform(0.7, 1.3)
            p0 = (math.cos(a) * d0, math.sin(a) * d0, 0.07)
            M.tube([p0, (p0[0] + math.cos(a + 0.3) * ln, p0[1] + math.sin(a + 0.3) * ln, 0.05)], [0.08, 0.05], 4, dark * 0.8)
        return M, "leaves"
    if kind == "pine":
        H = 6.0
        if lod:  # [U-683] three tiers of 2 crossed cards on a plain trunk
            M.tube([(0, 0, 0), (0, 0, H)], [0.18, 0.04], 4)
            for t, (z, r) in enumerate(((1.9, 2.1), (3.3, 1.5), (4.6, 0.95))):
                for k in range(2):
                    M.card((0, 0, z + r * 0.3), r * 1.9, Matrix.Rotation(k * math.pi / 2 + t * 0.5, 3, "Z") @ Matrix.Rotation(0.25, 3, "X"),
                           0.6 + 0.12 * t, (0, 0, z - 0.4))
            return M, "needles"
        M.tube([(0, 0, 0), (0.03, 0, 2.0), (0, 0.02, 4.0), (0, 0, H * 0.85 if bare else H)], [0.2, 0.15, 0.09, 0.06 if bare else 0.03], 6, dark, blunt=bare)
        if bare:  # [U-679] the charred trunk with its short stubs of branches, tier by tier
            for t in range(5):
                z = 1.4 + t * 0.85
                for k in range(3):
                    a = 2 * math.pi * k / 3 + t * 0.9 + rnd.uniform(-0.3, 0.3)
                    ln = (1.3 * (1 - t / 5) + 0.3) * rnd.uniform(0.6, 0.9)
                    M.tube([(0, 0, z), (math.cos(a) * ln, math.sin(a) * ln, z - 0.15 * ln)], [0.045, 0.012], 4, dark)
            return M, "leaves"
        tiers = 5  # [U-683] was 7 tiers of 7 cards
        for t in range(tiers):  # (cards lying a little down from the trunk, tier by tier: wide below, narrow on top)
            z = 1.3 + t * (H - 1.6) / tiers
            r = 1.9 * (1 - t / tiers) + 0.35
            for k in range(5):
                a = 2 * math.pi * (k + rnd.random() * 0.5) / 5 + t
                rot = Matrix.Rotation(a, 3, "Z") @ Matrix.Rotation(math.radians(70 + rnd.uniform(-8, 8)), 3, "X")
                M.card((math.cos(a + math.pi / 2) * r * 0.5, math.sin(a + math.pi / 2) * r * 0.5, z), r * 1.2, rot,
                       0.55 + 0.4 * t / tiers, (0, 0, z + 0.6))
        for k in range(2):  # (the top)
            M.card((0, 0, H - 0.25), 1.0, Matrix.Rotation(k * math.pi / 2, 3, "Z"), 0.95, (0, 0, H - 0.6))
        return M, "needles"
    tall = kind == "tall"
    H = 5.6 if tall else 4.6
    lean = (rnd.uniform(-0.2, 0.2), rnd.uniform(-0.2, 0.2))
    fork = 2.4 if tall else 1.9
    crown = (lean[0], lean[1], H - (1.6 if tall else 1.35))
    radii = (1.15, 1.15, 1.7) if tall else (1.65, 1.65, 1.35)
    if lod:  # [U-683] a 4-sided trunk and 3 crossed pairs of big cards over the crown
        M.tube([(0, 0, 0), (lean[0], lean[1], fork), (lean[0] * 1.2, lean[1] * 1.1, H * 0.8)], [0.24, 0.15, 0.07], 4)
        for t, dz in enumerate((-0.45, 0.1, 0.6)):
            for k in range(2):
                M.card((crown[0], crown[1], crown[2] + dz * radii[2]), 2 * radii[0] * (1.0 - 0.25 * abs(dz)),
                       Matrix.Rotation(k * math.pi / 2 + t * 0.8, 3, "Z") @ Matrix.Rotation(0.35 * (t - 1), 3, "X"), 0.65 + 0.12 * t, crown)
        return M, "leaves"
    top = fork + 0.9 if bare else H * 0.8  # ([U-679] bare: the top burnt off, a blunt broken end, no spike)
    M.tube([(0, 0, 0), (lean[0] * 0.3, lean[1] * 0.3, fork * 0.5), (lean[0], lean[1], fork), (lean[0] * 1.2, lean[1] * 1.1, top)],
           [0.24, 0.18, 0.15, 0.12 if bare else 0.07], 6, dark, blunt=bare)
    for a in (0.5, 1.6, 2.7, 3.8, 5.0) if not tall else (0.5, 2.6, 4.7):  # the main branches up and out ([U-683] 5 / 3 all round, was 6 / 4)
        a += rnd.uniform(-0.3, 0.3)
        z0 = fork + rnd.uniform(-0.2, 0.5)
        out = rnd.uniform(0.9, 1.4) * (0.75 if tall else 1.0)
        up = rnd.uniform(0.7, 1.3)
        p0 = (lean[0], lean[1], z0)
        p1 = (lean[0] + math.cos(a) * out * 0.55, lean[1] + math.sin(a) * out * 0.55, z0 + up * 0.6)
        p2 = (lean[0] + math.cos(a) * out, lean[1] + math.sin(a) * out, z0 + up)
        M.tube([p0, p1, p2], [0.09, 0.06, 0.025], 4, dark, v0=fork)
        if bare:  # [U-679] bare twigs where the leaves were
            for q in range(2):
                b = a + rnd.uniform(-0.8, 0.8)
                M.tube([p1, (p1[0] + math.cos(b) * 0.5, p1[1] + math.sin(b) * 0.5, p1[2] + rnd.uniform(0.2, 0.6))], [0.03, 0.01], 3, dark)
    if bare:
        return M, "leaves"
    _crown(M, rnd, crown, radii, 14 if tall else 16, 1.85 if tall else 2.1, per=2, inner=0.0)
    return M, "leaves"


def shrub(seed):
    """a round leafy shrub about 1 m high, 1.3 m wide → (Mesh, card)"""
    rnd = random.Random(seed)
    M = Mesh()
    for j in range(3):  # (a few stems from the ground)
        a = j * 2.1 + rnd.uniform(-0.4, 0.4)
        M.tube([(0, 0, 0), (math.cos(a) * 0.25, math.sin(a) * 0.25, 0.35)], [0.035, 0.02], 4)
    _crown(M, rnd, (0, 0, 0.62), (0.55, 0.55, 0.32), 9, 0.75, tilt=1.0, per=2, inner=0.0)  # [U-683] 9 clusters of 2 (was 22 of 3)
    return M, "bush"


def grass_patch(seed):
    """the long grass of one bush cell (the game: `bush`, side by side over a bush; about 1.4 m high so it hides who stands in it):
    clumps of upright grass cards over a cell, leaning out a little → (Mesh, card)"""
    rnd = random.Random(seed)
    M = Mesh()
    for cx, cy in ((-0.2, -0.2), (0.2, -0.2), (-0.2, 0.2), (0.2, 0.2), (0.0, 0.0)):
        for k in range(5):
            a = math.pi * k / 5 + rnd.uniform(-0.25, 0.25)
            h = rnd.uniform(1.05, 1.45)
            off = (cx + rnd.uniform(-0.1, 0.1), cy + rnd.uniform(-0.1, 0.1), 0)
            rot = Matrix.Rotation(a, 3, "Z") @ Matrix.Rotation(rnd.uniform(-0.2, 0.2), 3, "X")
            M.card(off, h, rot, rnd.uniform(0.75, 1.0), (off[0], off[1], -0.8), bottom=True)
    return M, "grass"


TREE_KINDS = {"tree": ("broad", 3), "tree_1": ("tall", 7), "tree_2": ("pine", 11)}  # the game's tree ids: its kind, its seed
TREE_STAGES = ("", "_bare", "_burned", "_lod")  # [U-679] whole, leafless (burning / put out), burnt down; [U-683] the far model


def build(mid, work):
    """the model `mid` (tree, tree_1, tree_2 and each one's _bare, _burned, _lod; bush, shrub_0…) as ONE object on its atlas"""
    if mid.startswith("shrub_"):
        M, card = shrub(400 + int(mid[6:]))
    elif mid == "bush":
        M, card = grass_patch(500)
    else:
        base = next(b for b in sorted(TREE_KINDS, key=len, reverse=True) if mid.startswith(b))
        kind, seed = TREE_KINDS[base]
        M, card = tree(kind, seed, {"": "whole", "_bare": "bare", "_burned": "burned", "_lod": "lod"}[mid[len(base):]])
    return M.object(mid, materials(atlas(card, work)))
