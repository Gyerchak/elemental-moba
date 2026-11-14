"""[U-667] A model built in Blender (tools/art/world_models.py, blender_models.py) → one real 3D asset for the 3D renderer:
<pack>/models_hd/<id>/model.glb (glTF binary), next to its sprite sheet (the sheet stays only as the old renderer's fallback).

- one clean mesh: every part's modifiers applied, every part joined (flat / smooth shading kept as normals)
- ONE material: its base colour is ONE baked texture atlas (the painted colours of every part × a soft ambient occlusion; glowing
  parts in their glow colour, metal in its own colour), on one UV map ("atlas"); no other textures
- metres, Y up (glTF; Blender's +z), the model's front towards glTF +z (Blender's −y, the side the classic camera sees first), the
  origin at the foot point: the base centre on the ground
- a model with moving parts (the empties its pose function turns) gets an armature: one bone per moving part (its rest = the empty's
  place, no rest rotation), every part skinned to its bone with weight 1, and one named action (a glTF animation) per animation
  (idle, walk …), sampled from the same pose function as the sprite sheet, looping (the last key = the first)

Runs inside Blender. The scene must be Cycles (render_views.scene()) and the model at rest (its root not turned).
"""
import math
import os
import tempfile

import bpy
import numpy as np

FPS = 24


def _under(ob, root):
    while ob is not None:
        if ob == root:
            return True
        ob = ob.parent
    return False


def _select(obs, active=None):
    bpy.ops.object.select_all(action="DESELECT")
    for ob in obs:
        ob.select_set(True)
    bpy.context.view_layer.objects.active = active or obs[0]


def _bone_of(ob, joints):
    """the joint (bone name) a part moves with: its nearest parent that is a joint, else None (the still body)"""
    p = ob.parent
    while p is not None:
        for name, e in joints.items():
            if e == p:
                return name
        p = p.parent
    return None


def _bake(parts, mats, img, kind):
    for m in mats:
        nt = m.node_tree
        node = nt.nodes.get("em_bake") or nt.nodes.new("ShaderNodeTexImage")
        node.name = "em_bake"
        node.image = img
        nt.nodes.active = node
    _select(parts)
    if kind == "DIFFUSE":
        bpy.ops.object.bake(type="DIFFUSE", pass_filter={"COLOR"}, margin=4, use_clear=True)
    else:
        bpy.ops.object.bake(type="AO", margin=4, use_clear=True)


def export(path, root, tex_px=1024, joints=None, actions=None):
    """path: the .glb; root: the empty every part hangs under (at the origin, not turned); joints: {bone name: empty} the moving parts;
    actions: {name: (keys, seconds, pose)} with pose(name, k, keys) setting the empties for key k. Returns (triangles, tex_px, actions)."""
    joints = joints or {}
    sc = bpy.context.scene
    root.rotation_euler = (0, 0, 0)
    for e in joints.values():  # (the rest: no joint turned; the pose function gives the whole turn of each key)
        e.rotation_euler = (0, 0, 0)
    bpy.context.view_layer.update()
    rest = {n: (e.location.copy(), e.matrix_world.translation.copy()) for n, e in joints.items()}
    parts = [o for o in sc.objects if o.type == "MESH" and _under(o, root) and len(o.data.polygons) > 0]
    # 1. the parts as plain meshes: modifiers applied, their own scale applied (an even texel size in the atlas)
    dg = bpy.context.evaluated_depsgraph_get()
    for ob in parts:
        me = bpy.data.meshes.new_from_object(ob.evaluated_get(dg), preserve_all_data_layers=True, depsgraph=dg)
        ob.modifiers.clear()
        ob.data = me
    _select(parts)
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    mats = []
    for ob in parts:
        for m in ob.data.materials:
            if m is not None and m not in mats:
                mats.append(m)
                b = m.node_tree.nodes.get("Principled BSDF")
                if b is not None:  # (a metal's diffuse colour bakes black: its colour is baked as paint)
                    b.inputs["Metallic"].default_value = 0.0
    # 2. one atlas: a new UV map on every part, unwrapped and packed together
    for ob in parts:
        ob.data.uv_layers.active = ob.data.uv_layers.new(name="atlas")
    _select(parts)
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=math.radians(60), island_margin=0.004)
    bpy.ops.object.mode_set(mode="OBJECT")
    # 3. bake the colours and the ambient occlusion, then paint them together
    colour = bpy.data.images.new("atlas", tex_px, tex_px)
    ao = bpy.data.images.new("ao", tex_px, tex_px)
    _bake(parts, mats, colour, "DIFFUSE")
    _bake(parts, mats, ao, "AO")
    c = np.empty(tex_px * tex_px * 4, dtype=np.float32)
    a = np.empty_like(c)
    colour.pixels.foreach_get(c)
    ao.pixels.foreach_get(a)
    c = c.reshape(-1, 4)
    c[:, :3] *= (0.55 + 0.45 * a.reshape(-1, 4)[:, :1])
    c[:, 3] = 1.0
    colour.pixels.foreach_set(c.ravel())
    colour.filepath_raw = os.path.join(tempfile.gettempdir() if not os.environ.get("ACODE_BOX_SCRATCH") else os.environ["ACODE_BOX_SCRATCH"],
                                       f"em_atlas_{os.getpid()}.png")
    colour.file_format = "PNG"
    colour.save()
    # 4. one mesh: every part (weighted to its bone) joined, in place, the origin at the foot point
    for ob in parts:
        bone = _bone_of(ob, joints)
        if joints:
            ob.vertex_groups.new(name=bone or next(iter(joints))).add(list(range(len(ob.data.vertices))), 1.0, "REPLACE")
        mw = ob.matrix_world.copy()
        ob.parent = None
        ob.matrix_world = mw
    _select(parts)
    bpy.ops.object.join()
    body = bpy.context.view_layer.objects.active
    body.name = os.path.basename(os.path.dirname(path)) or "model"
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    me = body.data
    for uv in [u for u in me.uv_layers if u.name != "atlas"]:
        me.uv_layers.remove(uv)
    me.uv_layers["atlas"].active_render = True
    m = bpy.data.materials.new(body.name)
    m.use_nodes = True
    nt = m.node_tree
    bsdf = nt.nodes["Principled BSDF"]
    bsdf.inputs["Roughness"].default_value = 0.85
    tex = nt.nodes.new("ShaderNodeTexImage")
    tex.image = colour
    uvn = nt.nodes.new("ShaderNodeUVMap")
    uvn.uv_map = "atlas"
    nt.links.new(uvn.outputs["UV"], tex.inputs["Vector"])
    nt.links.new(tex.outputs["Color"], bsdf.inputs["Base Color"])
    me.materials.clear()
    me.materials.append(m)
    for p in me.polygons:
        p.material_index = 0
    export_obs = [body]
    names = []
    # 5. the armature and its actions
    if joints:
        arm = bpy.data.armatures.new("rig")
        rig = bpy.data.objects.new("rig", arm)
        sc.collection.objects.link(rig)
        _select([rig])
        bpy.ops.object.mode_set(mode="EDIT")
        for name, (loc, head) in rest.items():
            b = arm.edit_bones.new(name)
            b.head, b.tail, b.roll = head, head + type(head)((0, 0.1, 0)), 0.0  # (along +y, no roll: its rest has no rotation)
        for name, e in joints.items():
            p = e.parent
            while p is not None and p not in joints.values():
                p = p.parent
            if p is not None:
                arm.edit_bones[name].parent = arm.edit_bones[next(n for n, x in joints.items() if x == p)]
        bpy.ops.object.mode_set(mode="OBJECT")
        body.parent = rig
        body.modifiers.new("rig", "ARMATURE").object = rig
        rig.animation_data_create()
        for anim, (keys, seconds, pose) in (actions or {}).items():
            act = bpy.data.actions.new(anim)
            rig.animation_data.action = act
            for k in range(keys + 1):  # (the last key = the first: it loops)
                pose(anim, k % keys, keys)
                bpy.context.view_layer.update()
                frame = round(k * seconds * FPS / keys)
                for name, e in joints.items():
                    pb = rig.pose.bones[name]
                    pb.rotation_mode = "XYZ"
                    pb.location = e.location - rest[name][0]
                    pb.rotation_euler = e.rotation_euler
                    pb.keyframe_insert("location", frame=frame)
                    pb.keyframe_insert("rotation_euler", frame=frame)
            track = rig.animation_data.nla_tracks.new()
            track.name = anim
            track.strips.new(anim, 0, act)
            rig.animation_data.action = None
            names.append(anim)
        for pb in rig.pose.bones:
            pb.location, pb.rotation_euler = (0, 0, 0), (0, 0, 0)
        export_obs.append(rig)
    me.calc_loop_triangles()
    tris = len(me.loop_triangles)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    _select(export_obs, body)
    bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", use_selection=True, export_yup=True, export_apply=False,
                              export_texcoords=True, export_normals=True, export_materials="EXPORT", export_image_format="JPEG",
                              export_jpeg_quality=90, export_skins=bool(joints), export_animations=bool(joints),
                              export_animation_mode="NLA_TRACKS", export_cameras=False, export_lights=False)
    os.remove(colour.filepath_raw)
    print(f"GLB {path} triangles {tris} texture {tex_px} actions {','.join(names) or '-'}", flush=True)
    return tris, tex_px, names
