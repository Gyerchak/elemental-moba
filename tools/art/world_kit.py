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


def mat(name, rgb, rough=0.75, emit=0.0, metal=0.0, vary=0.18, grain=8.0, top=None, top_rgb=None, alpha=1.0):
    """a painted-looking material: the base colour broken up by soft noise (vary = how much), optionally a second colour on the
    faces that look up (top = how steep still counts, e.g. moss or snow); emit = glows (lanterns, crystals)"""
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


def _bevel(ob, width, segs=2):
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


def roof(name, w, d, h, eave, loc, m, tiers=1, curve=0.0, bevel=0.02):
    """a hip roof (a pyramid cut flat at the ridge) w × d at its eaves, h high, its edges `eave` beyond the walls under it;
    curve > 0 lifts the corners (an eastern roof)"""
    me = bpy.data.meshes.new(name)
    bm = bmesh.new()
    W, D = w / 2 + eave, d / 2 + eave
    rx, ry = max(0.05, (w - d) / 2) if w > d else 0.05, max(0.05, (d - w) / 2) if d > w else 0.05
    lo = [bm.verts.new((sx * W, sy * D, curve * 0.6 if curve else 0)) for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
    mid = [bm.verts.new((sx * (W * 0.55 + rx * 0.45), sy * (D * 0.55 + ry * 0.45), h * 0.45)) for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
    top = [bm.verts.new((sx * rx, sy * ry, h)) for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
    under = [bm.verts.new((v.co.x, v.co.y, v.co.z - 0.08)) for v in lo]
    for k in range(4):
        a, b = k, (k + 1) % 4
        bm.faces.new((lo[a], lo[b], mid[b], mid[a]))
        bm.faces.new((mid[a], mid[b], top[b], top[a]))
        bm.faces.new((under[b], under[a], lo[a], lo[b]))
    bm.faces.new(top)
    bm.faces.new(list(reversed(under)))
    if curve:  # the corners rise, the middle of each eave stays low
        for v in lo + under:
            v.co.z += curve * 0.4
    bm.normal_update()
    bm.to_mesh(me)
    bm.free()
    return _bevel(_obj(name, me, m, loc), bevel, 1)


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
