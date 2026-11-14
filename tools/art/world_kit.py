"""[U-661][U-663] A small modelling kit for the still things of the map (run inside Blender by world_models.py): painted-style
materials, bevelled boxes, posts, roofs with eaves, cloth with a sag, rocks. Every part hangs under one root at the foot point
(0, 0, 0); +y is the model's back, −y its front (the side the classic camera sees first). Units: metres.
"""
import math
import random

import bmesh
import bpy
from mathutils import Vector, noise

_root = None


def root():
    """the empty every part hangs under (render_views turns it)"""
    global _root
    _root = bpy.data.objects.new("root", None)
    bpy.context.scene.collection.objects.link(_root)
    return _root


def mat(name, rgb, rough=0.75, emit=0.0, metal=0.0, vary=0.18, grain=8.0, top=None, top_rgb=None, alpha=1.0, bands=0.0, emit_vary=False):
    """a painted-looking material: the base colour broken up by soft noise (vary = how much), optionally a second colour on the
    faces that look up (top = how steep still counts, e.g. moss or snow); emit = glows (lanterns, crystals); bands = rows per metre
    of darker lines across the height (roof tiles, planks); emit_vary = the glow follows the noise too (lava with a crust)"""
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    nt = m.node_tree
    b = nt.nodes["Principled BSDF"]
    b.inputs["Roughness"].default_value = rough
    b.inputs["Metallic"].default_value = metal
    if alpha < 1:
        b.inputs["Alpha"].default_value = alpha
    tex = nt.nodes.new("ShaderNodeTexNoise")
    tex.inputs["Scale"].default_value = grain
    tex.inputs["Detail"].default_value = 4.0
    ramp = nt.nodes.new("ShaderNodeValToRGB")
    lo = [max(0.0, c * (1 - vary)) for c in rgb]
    hi = [min(1.0, c * (1 + vary)) for c in rgb]
    ramp.color_ramp.elements[0].color = (*lo, 1)
    ramp.color_ramp.elements[1].color = (*hi, 1)
    nt.links.new(tex.outputs["Fac"], ramp.inputs["Fac"])
    col = ramp.outputs["Color"]
    if bands > 0:  # rows: a wave over the height darkens the seams between them
        coords = nt.nodes.new("ShaderNodeTexCoord")
        wave = nt.nodes.new("ShaderNodeTexWave")
        nt.links.new(coords.outputs["Object"], wave.inputs["Vector"])  # (in metres of the part)
        wave.wave_profile = "SAW"
        wave.bands_direction = "Z"
        wave.inputs["Scale"].default_value = bands
        wave.inputs["Distortion"].default_value = 0.6
        dark = nt.nodes.new("ShaderNodeMix")
        dark.data_type = "RGBA"
        dark.blend_type = "MULTIPLY"
        dark.inputs["Factor"].default_value = 0.45
        nt.links.new(col, dark.inputs["A"])
        nt.links.new(wave.outputs["Color"], dark.inputs["B"])
        col = dark.outputs["Result"]
    if top_rgb is not None:  # a second colour where the surface looks up
        geo = nt.nodes.new("ShaderNodeNewGeometry")
        sep = nt.nodes.new("ShaderNodeSeparateXYZ")
        nt.links.new(geo.outputs["Normal"], sep.inputs["Vector"])
        r2 = nt.nodes.new("ShaderNodeValToRGB")
        r2.color_ramp.elements[0].position = top
        r2.color_ramp.elements[1].position = min(1.0, top + 0.15)
        nt.links.new(sep.outputs["Z"], r2.inputs["Fac"])
        mix = nt.nodes.new("ShaderNodeMix")
        mix.data_type = "RGBA"
        nt.links.new(r2.outputs["Color"], mix.inputs["Factor"])
        nt.links.new(col, mix.inputs["A"])
        mix.inputs["B"].default_value = (*top_rgb, 1)
        col = mix.outputs["Result"]
    nt.links.new(col, b.inputs["Base Color"])
    if emit > 0:
        b.inputs["Emission Color"].default_value = (*rgb, 1)
        b.inputs["Emission Strength"].default_value = emit
        if emit_vary:  # [U-663]
            nt.links.new(col, b.inputs["Emission Color"])
    return m


def _obj(name, me, m, loc=(0, 0, 0), rot=(0, 0, 0), smooth=False):
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    ob.location, ob.rotation_euler = loc, rot
    ob.parent = _root
    if m is not None:
        me.materials.append(m)
    for p in me.polygons:
        p.use_smooth = smooth
    return ob


def _bevel(ob, width, segs=1):
    if width <= 0:
        return ob
    mod = ob.modifiers.new("bevel", "BEVEL")
    mod.width, mod.segments, mod.limit_method = width, segs, "ANGLE"
    return ob


def box(name, size, loc, m, bevel=0.03, rot=(0, 0, 0)):
    """a box size = (x, y, z) metres standing on loc (its bottom centre)"""
    me = bpy.data.meshes.new(name)
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    bmesh.ops.scale(bm, vec=Vector(size), verts=bm.verts)
    bmesh.ops.translate(bm, vec=Vector((0, 0, size[2] / 2)), verts=bm.verts)
    bm.to_mesh(me)
    bm.free()
    return _bevel(_obj(name, me, m, loc, rot), min(bevel, min(size) * 0.3))


def cyl(name, r1, r2, h, loc, m, v=12, bevel=0.02, rot=(0, 0, 0), smooth=True):
    """a post / drum: radius r1 at the bottom, r2 at the top, h high, standing on loc"""
    me = bpy.data.meshes.new(name)
    bm = bmesh.new()
    bmesh.ops.create_cone(bm, cap_ends=True, segments=v, radius1=r1, radius2=r2, depth=h)
    bmesh.ops.translate(bm, vec=Vector((0, 0, h / 2)), verts=bm.verts)
    bm.to_mesh(me)
    bm.free()
    return _bevel(_obj(name, me, m, loc, rot, smooth), min(bevel, max(r1, r2) * 0.3))


def ball(name, r, loc, m, sub=2, scale=(1, 1, 1)):
    me = bpy.data.meshes.new(name)
    bm = bmesh.new()
    bmesh.ops.create_icosphere(bm, subdivisions=sub, radius=r)
    bmesh.ops.scale(bm, vec=Vector(scale), verts=bm.verts)
    bm.to_mesh(me)
    bm.free()
    return _obj(name, me, m, loc, smooth=True)


def ring(name, R, r, loc, m, seg=24, tube=6):
    """a ring (a railing, a band round a tower): R from its middle, r thick, lying flat at loc"""
    me = bpy.data.meshes.new(name)
    bm = bmesh.new()
    vs = [[bm.verts.new(((R + r * math.cos(b)) * math.cos(a), (R + r * math.cos(b)) * math.sin(a), r * math.sin(b)))
           for b in (2 * math.pi * j / tube for j in range(tube))] for a in (2 * math.pi * i / seg for i in range(seg))]
    for i in range(seg):
        for j in range(tube):
            bm.faces.new((vs[i][j], vs[(i + 1) % seg][j], vs[(i + 1) % seg][(j + 1) % tube], vs[i][(j + 1) % tube]))
    bm.to_mesh(me)
    bm.free()
    return _obj(name, me, m, loc, smooth=True)


def lump(name, seed, radius, height, m, rough=0.35, spike=0.0, sub=3, flat=True):
    """a rock / an iceberg: a ball pushed in and out by noise (rough), flattened at the foot, `spike` = a higher crown"""
    me = bpy.data.meshes.new(name)
    bm = bmesh.new()
    bmesh.ops.create_icosphere(bm, subdivisions=sub, radius=1.0)
    rnd = random.Random(seed)
    off = Vector((rnd.uniform(-50, 50), rnd.uniform(-50, 50), rnd.uniform(-50, 50)))
    for v in bm.verts:
        d = v.co.normalized()
        n = noise.noise(d * 1.6 + off) * rough + noise.noise(d * 4.0 + off) * rough * 0.35
        r = 1.0 + n + spike * max(0.0, d.z) ** 3
        v.co = d * r
    for v in bm.verts:  # standing on the ground: the lower half pressed up
        v.co.z = v.co.z if v.co.z > 0 else v.co.z * 0.15
    zs = [v.co.z for v in bm.verts]
    z0, z1 = min(zs), max(zs)
    for v in bm.verts:
        v.co = Vector((v.co.x * radius, v.co.y * radius, (v.co.z - z0) / (z1 - z0) * height))
    bm.to_mesh(me)
    bm.free()
    return _obj(name, me, m, smooth=not flat)


def lathe(name, profile, m, seg=48, seed=0, wobble=0.0, gullies=0.0, rough=0.0, steps=1, loc=(0, 0, 0), flat=True):
    """[U-663] a body turned round z (a mountain, a bowl): profile = [(r, z), …] from the foot upwards / inwards, closed by a point
    where r = 0; wobble = how much the whole outline goes in and out (noise over the angle), gullies = how deep the furrows running
    down it are (× r, finer noise over the angle, a little twisted by the height), rough = lumps all over (metres), steps = rings
    between two profile points"""
    me = bpy.data.meshes.new(name)
    bm = bmesh.new()
    rnd = random.Random(seed)
    off = Vector((rnd.uniform(-50, 50), rnd.uniform(-50, 50), rnd.uniform(-50, 50)))
    rings, pts = [], []
    for (r0, z0), (r1, z1) in zip(profile, profile[1:]):
        n = 1 if r1 <= 0 else steps
        pts += [(r0 + (r1 - r0) * j / n, z0 + (z1 - z0) * j / n) for j in range(n)]
    pts.append(profile[-1])
    for r, z in pts:
        if r <= 0:
            rings.append([bm.verts.new((0, 0, z))])
            continue
        ring_v = []
        for i in range(seg):
            a = 2 * math.pi * i / seg
            d = Vector((math.cos(a), math.sin(a), 0))
            k = 1 + wobble * noise.noise(d * 1.4 + off) + gullies * noise.noise(Vector((d.x * 9, d.y * 9, z * 0.05)) + off)
            p = Vector((d.x * r * k, d.y * r * k, z))
            if rough > 0:
                p += noise.noise_vector(p * 0.7 + off) * rough
            ring_v.append(bm.verts.new(p))
        rings.append(ring_v)
    for a, b in zip(rings, rings[1:]):
        if len(b) == 1:
            for i in range(seg):
                bm.faces.new((a[i], a[(i + 1) % seg], b[0]))
        elif len(a) == 1:
            for i in range(seg):
                bm.faces.new((a[0], b[(i + 1) % seg], b[i]))
        else:
            for i in range(seg):
                bm.faces.new((a[i], a[(i + 1) % seg], b[(i + 1) % seg], b[i]))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(me)
    bm.free()
    return _obj(name, me, m, loc, smooth=not flat)


def tube(name, pts, radii, m, v=8, smooth=True):
    """[U-663] a bent limb / root / hanging strand through the points [(x, y, z), …], radii = its thickness at each point (the ends
    are closed)"""
    me = bpy.data.meshes.new(name)
    bm = bmesh.new()
    P = [Vector(p) for p in pts]
    rings, n = [], None
    for i, p in enumerate(P):
        t = (P[min(i + 1, len(P) - 1)] - P[max(i - 1, 0)]).normalized()
        if n is None:  # the first side vector: anything across the tube
            n = t.cross(Vector((0, 0, 1)) if abs(t.z) < 0.9 else Vector((1, 0, 0))).normalized()
        else:  # carried along without twisting
            n = (n - t * n.dot(t)).normalized()
        b = t.cross(n)
        r = radii[i]
        rings.append([bm.verts.new(p + (n * math.cos(2 * math.pi * k / v) + b * math.sin(2 * math.pi * k / v)) * r) for k in range(v)])
    for a, c in zip(rings, rings[1:]):
        for k in range(v):
            bm.faces.new((a[k], a[(k + 1) % v], c[(k + 1) % v], c[k]))
    bm.faces.new(list(reversed(rings[0])))
    bm.faces.new(rings[-1])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(me)
    bm.free()
    return _obj(name, me, m, smooth=smooth)


def clump(name, seed, r, loc, m, rough=0.4, squash=0.75, sub=2):
    """[U-663] a clump of leaves (or a cloud of moss): a ball pushed in and out by noise, a little flattened"""
    me = bpy.data.meshes.new(name)
    bm = bmesh.new()
    bmesh.ops.create_icosphere(bm, subdivisions=sub, radius=1.0)
    rnd = random.Random(seed)
    off = Vector((rnd.uniform(-50, 50), rnd.uniform(-50, 50), rnd.uniform(-50, 50)))
    for vt in bm.verts:
        d = vt.co.normalized()
        k = 1 + noise.noise(d * 1.8 + off) * rough + noise.noise(d * 4.5 + off) * rough * 0.4
        vt.co = Vector((d.x * r * k, d.y * r * k, d.z * r * k * squash))
    bm.to_mesh(me)
    bm.free()
    return _obj(name, me, m, loc)


def roof(name, w, d, h, eave, loc, m, curve=0.0, under=None, edge=None, thick=0.12):
    """a hip roof over walls w × d: its eaves stick out `eave`, it rises h to a short ridge; curve = how much the eave corners turn
    up (an eastern roof); the underside (soffit) closes it at the wall line in `under`, the eave's edge in `edge` (default: the roof's)"""
    me = bpy.data.meshes.new(name)
    bm = bmesh.new()
    W, D = w / 2 + eave, d / 2 + eave
    rx, ry = (max(0.04, (w - d) / 2), 0.04) if w >= d else (0.04, max(0.04, (d - w) / 2))

    def ring(z, sx, sy, lift):  # 8 corners round a rectangle: corner, middle of the side, … (anticlockwise from −x −y)
        pts = []
        for cx, cy in ((-1, -1), (0, -1), (1, -1), (1, 0), (1, 1), (0, 1), (-1, 1), (-1, 0)):
            corner = cx != 0 and cy != 0
            pts.append(bm.verts.new((cx * sx, cy * sy, z + (lift if corner else 0))))
        return pts
    eave_r = ring(0.0, W, D, curve)
    mid_r = ring(h * 0.42, W * 0.5 + rx * 0.5, D * 0.5 + ry * 0.5, curve * 0.25)
    top_r = ring(h, rx, ry, 0.0)
    fascia = ring(-thick, W, D, curve)
    inner = ring(-thick, w / 2, d / 2, 0.0)

    def band(a, b, mi=0):
        for k in range(8):
            f = bm.faces.new((a[k], a[(k + 1) % 8], b[(k + 1) % 8], b[k]))
            f.material_index = mi
    band(eave_r, mid_r)
    band(mid_r, top_r)
    bm.faces.new(top_r)
    band(fascia, eave_r, 2)
    band(inner, fascia, 1)
    bm.faces.new(list(reversed(inner))).material_index = 1
    bm.normal_update()
    bm.to_mesh(me)
    bm.free()
    ob = _obj(name, me, m, loc)
    me.materials.append(under or m)
    me.materials.append(edge or m)
    return ob


def coin(name, r, loc, face, rim, hole=None):
    """a big coin standing up, its face to the front (−y): a rim, the face, a square hole through the middle (hole = its material)"""
    cyl(name + "_rim", r, r, 0.14, loc, rim, v=32, bevel=0.03, rot=(math.pi / 2, 0, 0))
    cyl(name, r * 0.86, r * 0.86, 0.17, loc, face, v=32, bevel=0.02, rot=(math.pi / 2, 0, 0))
    if hole is not None:
        box(name + "_hole", (r * 0.32, 0.2, r * 0.32), (loc[0], loc[1] - 0.085, loc[2] - r * 0.16), hole, bevel=0.01)


def lantern(name, loc, glow, frame, size=0.22, cord=0.25):
    """a paper lantern hanging `cord` under loc: a glowing body between two dark caps"""
    x, y, z = loc
    cyl(name + "_cord", 0.012, 0.012, cord, (x, y, z - cord), frame, v=6, bevel=0)
    zc = z - cord - size * 1.3
    ball(name, size, (x, y, zc + size * 0.65), glow, sub=2, scale=(1, 1, 1.25))
    cyl(name + "_top", size * 0.55, size * 0.4, size * 0.18, (x, y, zc + size * 1.4), frame, v=10, bevel=0.01)
    cyl(name + "_bot", size * 0.4, size * 0.55, size * 0.15, (x, y, zc - 0.02), frame, v=10, bevel=0.01)


def jar(name, r, h, loc, m, lid=None):
    """a pot: a wide belly, a narrower neck, a lid"""
    x, y, z = loc
    cyl(name, r * 0.75, r, h * 0.55, (x, y, z), m, v=14, bevel=0.02)
    cyl(name + "_s", r, r * 0.55, h * 0.35, (x, y, z + h * 0.55), m, v=14, bevel=0.01)
    cyl(name + "_n", r * 0.45, r * 0.5, h * 0.12, (x, y, z + h * 0.88), lid or m, v=12, bevel=0.01)


def sack(name, r, loc, m, cord=None):
    """a grain sack: a squashed ball with a tied neck"""
    x, y, z = loc
    ball(name, r, (x, y, z + r * 0.62), m, sub=2, scale=(1, 0.85, 0.7))
    cyl(name + "_n", r * 0.25, r * 0.12, r * 0.45, (x, y, z + r * 1.0), cord or m, v=8, bevel=0)


def crate(name, s, loc, m, band=None, rot=0.0):
    """a wooden crate (s metres a side) with dark bands round it"""
    x, y, z = loc
    box(name, (s, s, s), (x, y, z), m, bevel=0.03, rot=(0, 0, rot))
    if band is not None:
        box(name + "_b", (s * 1.03, s * 1.03, s * 0.12), (x, y, z + s * 0.44), band, bevel=0.01, rot=(0, 0, rot))


def scroll(name, length, r, loc, paper, rod, rot=0.0):
    """a rolled scroll lying down, its rods sticking out"""
    cyl(name, r, r, length, loc, paper, v=10, bevel=0.005, rot=(0, math.pi / 2, rot))
    cyl(name + "_rod", r * 0.45, r * 0.45, length * 1.25, (loc[0] - length * 0.12 * math.cos(rot), loc[1] - length * 0.12 * math.sin(rot), loc[2]), rod, v=6, bevel=0,
        rot=(0, math.pi / 2, rot))


def cloth(name, w, d, sag, loc, m, tilt=0.35, stripes=None, n=16):
    """an awning: a cloth w wide reaching d forward (−y) from loc, falling by tilt·d, sagging `sag` between the poles; stripes =
    (material, count) for a second colour"""
    me = bpy.data.meshes.new(name)
    bm = bmesh.new()
    rows, verts = 4, []
    for j in range(rows + 1):
        line = []
        for i in range(n + 1):
            u, t = i / n, j / rows
            x = (u - 0.5) * w
            y = -t * d
            z = -t * d * tilt - sag * math.sin(math.pi * u) * t
            line.append(bm.verts.new((x, y, z)))
        verts.append(line)
    for j in range(rows):
        for i in range(n):
            f = bm.faces.new((verts[j][i], verts[j][i + 1], verts[j + 1][i + 1], verts[j + 1][i]))
            f.material_index = 1 if stripes and (i * stripes[1] // n) % 2 else 0
    bm.to_mesh(me)
    bm.free()
    ob = _obj(name, me, m, loc, smooth=True)
    if stripes:
        me.materials.append(stripes[0])
    mod = ob.modifiers.new("thick", "SOLIDIFY")
    mod.thickness = 0.03
    return ob


def flag(name, w, h, loc, m, wave=0.06, rot=(0, 0, 0)):
    """a banner hanging down from its top edge at loc, w wide, h long, a soft wave"""
    me = bpy.data.meshes.new(name)
    bm = bmesh.new()
    n, rows, vs = 8, 8, []
    for j in range(rows + 1):
        line = []
        for i in range(n + 1):
            u, t = i / n, j / rows
            line.append(bm.verts.new(((u - 0.5) * w, wave * math.sin(u * math.pi * 2 + t * 2) * t, -t * h)))
        vs.append(line)
    for j in range(rows):
        for i in range(n):
            bm.faces.new((vs[j][i], vs[j][i + 1], vs[j + 1][i + 1], vs[j + 1][i]))
    tip = bm.verts.new((0, 0, -h * 1.18))  # a pointed tail
    bm.faces.new((vs[rows][0], vs[rows][n], tip))
    bm.to_mesh(me)
    bm.free()
    ob = _obj(name, me, m, loc, rot, smooth=True)
    mod = ob.modifiers.new("thick", "SOLIDIFY")
    mod.thickness = 0.02
    return ob


def points():
    """every corner of the model as the camera will see it (modifiers applied), for the frame fit"""
    dg = bpy.context.evaluated_depsgraph_get()
    out = []
    for ob in bpy.context.scene.objects:
        if ob.type != "MESH":
            continue
        ev = ob.evaluated_get(dg)
        me = ev.to_mesh()
        mw = ob.matrix_world
        out += [tuple(mw @ v.co) for v in me.vertices]
        ev.to_mesh_clear()
    return out


def triangles():
    """how many triangles the model has (modifiers applied): the report's number"""
    dg = bpy.context.evaluated_depsgraph_get()
    n = 0
    for ob in bpy.context.scene.objects:
        if ob.type == "MESH":
            me = ob.evaluated_get(dg).to_mesh()
            me.calc_loop_triangles()
            n += len(me.loop_triangles)
            ob.evaluated_get(dg).to_mesh_clear()
    return n
