"""[U-667] Inside Blender: a finished model → ONE binary glTF file (.glb) for the 3D renderer (src/render3d, docs/RENDER3D.md
"Asset format"): resourcepacks/<pack>/models3d/<id>.glb.

The asset rules: metres, Y up (the exporter turns Blender's Z up), the origin at the foot point (the middle of the base, on the
ground), the front along glTF +Z (Blender's −Y, the side the classic camera sees first); ONE material whose base colour is ONE PNG
texture (an atlas) on one UV map; the vertex attributes _TEAM (0 … 1: takes the team colour) and _GLOW (0 … 1: shines by itself);
a model that moves: one skin (an armature) with named looping actions (idle, walk …).

  bake_atlas(root, tex_px, png, team_mats, joints) — a kit model (world_kit.py / blender_models.py parts under the empty `root`) →
      ONE mesh object: every part's modifiers and scale applied, _TEAM / _GLOW per vertex from its material, one UV map ("atlas")
      over all parts, their painted colours × a soft ambient occlusion baked into one tex_px² image (saved as `png`), the parts
      joined in place with texture_material(atlas); with `joints` every part is weighted 1 to its joint (the still parts: "root")
  rig(body, joints, actions)  — the moving parts (joint empties) → an armature: a still "root" bone + one bone per joint at the
      empty's rest place (no rest rotation, so an empty's turn is its bone's turn), one action per animation sampled from the same
      pose function as the sprite sheet (the last key = the first: it loops)
  texture_material(name, img) — the one material: the image is the base colour
  export(path, body, rig)     — writes the .glb (every action on the rig's NLA tracks = one named animation) and prints
      "GLB <path> triangles <n> joints <n> actions <a,b>" (the drivers read this line: an error inside Blender keeps its exit code 0)
"""
import math
import os

import bpy
import numpy as np
from mathutils import Vector

FPS = 24  # the actions' frame rate (scene frames → seconds in the file)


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


def _joint_of(ob, joints):
    """the joint (bone name) an object moves with: its nearest parent that is a joint, else "root" (the still body)"""
    p = ob.parent
    while p is not None:
        for name, e in joints.items():
            if e == p:
                return name
        p = p.parent
    return "root"


def _glow(m):
    """how much a material shines by itself (0 … 1): world_kit's emit 2 and more = full"""
    b = m.node_tree.nodes.get("Principled BSDF") if m and m.use_nodes else None
    return min(1.0, b.inputs["Emission Strength"].default_value / 2.0) if b else 0.0


def _marks(ob, team_mats):
    """_TEAM / _GLOW per vertex from each face's material (team_mats: material names whose parts take the team colour)"""
    me = ob.data
    team = np.zeros(len(me.vertices), np.float32)
    glow = np.zeros(len(me.vertices), np.float32)
    for p in me.polygons:
        m = ob.material_slots[p.material_index].material if ob.material_slots else None
        t, g = (1.0 if m and m.name.split(".")[0] in team_mats else 0.0), _glow(m)
        for vi in p.vertices:
            team[vi], glow[vi] = max(team[vi], t), max(glow[vi], g)
    for key, val in (("_TEAM", team), ("_GLOW", glow)):
        me.attributes.new(key, "FLOAT", "POINT").data.foreach_set("value", val)


def _bake(parts, mats, img, kind):
    for m in mats:  # (the bake writes into the image node that is active in each material)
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


def texture_material(name, img):
    """a plain material: the image is the base colour (what the exporter writes as baseColorTexture)"""
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    nt = m.node_tree
    b = nt.nodes["Principled BSDF"]
    b.inputs["Roughness"].default_value = 0.85
    tex = nt.nodes.new("ShaderNodeTexImage")
    tex.image = img
    nt.links.new(tex.outputs["Color"], b.inputs["Base Color"])
    return m


def bake_atlas(root, tex_px, png, team_mats=(), joints=None):
    """root: the empty every part hangs under (at the origin); joints: {bone name: empty} the moving parts. Returns the one mesh
    object (the joint empties stay where they are, at rest, for rig())."""
    joints = joints or {}
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    root.rotation_euler = (0, 0, 0)
    for e in joints.values():  # (the rest: no joint turned; the pose function gives the whole turn of each key)
        e.rotation_euler = (0, 0, 0)
    bpy.context.view_layer.update()
    parts = [o for o in sc.objects if o.type == "MESH" and _under(o, root) and len(o.data.polygons) > 0]
    # 1. the parts as plain meshes: modifiers applied, their own scale applied (an even texel size in the atlas), the marks
    dg = bpy.context.evaluated_depsgraph_get()
    for ob in parts:
        me = bpy.data.meshes.new_from_object(ob.evaluated_get(dg), preserve_all_data_layers=True, depsgraph=dg)
        ob.modifiers.clear()
        ob.data = me
        _marks(ob, team_mats)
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
    colour.filepath_raw = png
    colour.file_format = "PNG"
    colour.save()
    # 4. one mesh: every part (weighted to its joint) joined in place, the origin at the foot point
    for ob in parts:
        if joints:
            ob.vertex_groups.new(name=_joint_of(ob, joints)).add(list(range(len(ob.data.vertices))), 1.0, "REPLACE")
        mw = ob.matrix_world.copy()
        ob.parent = None
        ob.matrix_world = mw
    _select(parts)
    bpy.ops.object.join()
    body = bpy.context.view_layer.objects.active
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    me = body.data
    for uv in [u for u in me.uv_layers if u.name != "atlas"]:
        me.uv_layers.remove(uv)
    me.materials.clear()
    me.materials.append(texture_material("atlas", colour))
    for p in me.polygons:
        p.material_index = 0
    return body


def rig(body, joints, actions):
    """joints: {bone name: empty} at rest (as bake_atlas left them); actions: {name: (keys, seconds, pose)} with pose(name, k, keys)
    setting the empties for key k. Returns the armature object (body skinned to it)."""
    sc = bpy.context.scene
    sc.render.fps = FPS
    arm = bpy.data.armatures.new("rig")
    ob = bpy.data.objects.new("rig", arm)
    sc.collection.objects.link(ob)
    _select([ob])
    bpy.ops.object.mode_set(mode="EDIT")
    along = Vector((0, 0.1, 0))  # (every bone along +y with no roll: its rest has no rotation)
    b = arm.edit_bones.new("root")
    b.head, b.tail = Vector((0, 0, 0)), along
    for name, e in joints.items():
        b = arm.edit_bones.new(name)
        b.head = e.matrix_world.translation.copy()
        b.tail = b.head + along
    for name, e in joints.items():
        arm.edit_bones[name].parent = arm.edit_bones[_joint_of(e, joints)]
    bpy.ops.object.mode_set(mode="OBJECT")
    body.parent = ob
    body.modifiers.new("rig", "ARMATURE").object = ob
    ob.animation_data_create()
    rest = {n: e.location.copy() for n, e in joints.items()}
    for anim, (keys, seconds, pose) in actions.items():
        act = bpy.data.actions.new(anim)
        ob.animation_data.action = act
        for k in range(keys + 1):  # (the last key = the first: it loops)
            pose(anim, k % keys, keys)
            bpy.context.view_layer.update()
            frame = round(k * seconds * FPS / keys)
            for name, e in joints.items():
                pb = ob.pose.bones[name]
                pb.rotation_mode = "XYZ"
                pb.location = e.location - rest[name]
                pb.rotation_euler = e.rotation_euler
                pb.keyframe_insert("location", frame=frame)
                pb.keyframe_insert("rotation_euler", frame=frame)
        track = ob.animation_data.nla_tracks.new()  # (each action on its own track: every one is exported)
        track.name = anim
        track.strips.new(anim, 0, act)
        ob.animation_data.action = None
    for pb in ob.pose.bones:
        pb.location, pb.rotation_euler = (0, 0, 0), (0, 0, 0)
    return ob


def export(path, body, rig=None):
    """path: the .glb; body: the one mesh object (one material, the base colour one image); rig: its armature or None.
    Returns (triangles, joints, action names)."""
    body.name = os.path.splitext(os.path.basename(path))[0]
    me = body.data
    me.calc_loop_triangles()
    tris = len(me.loop_triangles)
    names = [t.name for t in rig.animation_data.nla_tracks] if rig and rig.animation_data else []
    os.makedirs(os.path.dirname(path), exist_ok=True)
    _select([body] + ([rig] if rig else []), body)
    bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", use_selection=True, export_yup=True, export_apply=False,
                              export_texcoords=True, export_normals=True, export_attributes=True, export_vertex_color="ACTIVE",
                              export_materials="EXPORT", export_image_format="AUTO", export_skins=rig is not None,
                              export_animations=rig is not None, export_animation_mode="ACTIONS", export_anim_slide_to_zero=True,
                              export_force_sampling=True, export_cameras=False, export_lights=False)
    joints = len(rig.data.bones) if rig else 0
    print(f"GLB {path} triangles {tris} joints {joints} actions {','.join(names) or '-'}", flush=True)
    return tris, joints, names
