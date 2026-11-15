"""[U-667] Inside Blender: a finished model → ONE binary glTF file (.glb) for the 3D renderer (src/render3d, docs/RENDER3D.md).

The asset rules: metres, Y up (the exporter turns Blender's Z up), the origin at the middle of the base, the front along +Z (Blender's
−Y), ONE base-colour texture (an atlas), the optional vertex attributes _TEAM (takes the team colour) and _GLOW (shines by itself),
skinned models with named actions (idle, walk, attack, cast, death …).

  bake_atlas(size, team_mats, png) — still kit models (world_kit.py): every part's painted material is baked into one texture
  export(path, animated)          — writes the .glb
"""
import bpy
import numpy as np


def _meshes():
    return [o for o in bpy.context.scene.objects if o.type == "MESH"]


def _select(objs, active):
    bpy.ops.object.select_all(action="DESELECT")
    for o in objs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = active


def _glow(m):
    """how much a kit material shines by itself (0 … 1)"""
    if not m or not m.use_nodes:
        return 0.0
    b = m.node_tree.nodes.get("Principled BSDF")
    return min(1.0, b.inputs["Emission Strength"].default_value / 2.0) if b else 0.0


def bake_atlas(size, team_mats, png):
    """the parts' modifiers applied, _TEAM / _GLOW per vertex from the part's material (team_mats: material names that take the team
    colour), all parts unwrapped into one UV space, their colours baked into one size × size image, then joined into one object
    with one material. Returns the object."""
    objs = _meshes()
    _select(objs, objs[0])
    bpy.ops.object.convert(target="MESH")  # (bevels, solidify … applied)
    objs = _meshes()
    for o in objs:
        me = o.data
        team = np.zeros(len(me.vertices), np.float32)
        glow = np.zeros(len(me.vertices), np.float32)
        for p in me.polygons:
            m = o.material_slots[p.material_index].material if o.material_slots else None
            name = m.name.split(".")[0] if m else ""
            for vi in p.vertices:
                team[vi] = max(team[vi], 1.0 if name in team_mats else 0.0)
                glow[vi] = max(glow[vi], _glow(m))
        for key, val in (("_TEAM", team), ("_GLOW", glow)):
            a = me.attributes.new(key, "FLOAT", "POINT")
            a.data.foreach_set("value", val)
    # one UV space for every part (the islands of all parts packed together)
    _select(objs, objs[0])
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=1.15, island_margin=0.004, scale_to_bounds=False)
    bpy.ops.object.mode_set(mode="OBJECT")
    img = bpy.data.images.new("atlas", size, size, alpha=False)
    mats = {s.material for o in objs for s in o.material_slots if s.material}
    for m in mats:  # the bake writes into the image node that is active in each material; only the base colour counts
        nt = m.node_tree
        b = nt.nodes.get("Principled BSDF")
        if b:
            b.inputs["Metallic"].default_value = 0.0  # (a metal's diffuse colour would bake black)
        node = nt.nodes.new("ShaderNodeTexImage")
        node.image = img
        nt.nodes.active = node
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    sc.cycles.samples = 4
    sc.render.bake.margin = 6
    bpy.ops.object.bake(type="DIFFUSE", pass_filter={"COLOR"}, use_clear=True)
    img.filepath_raw = png
    img.file_format = "PNG"
    img.save()
    # one object, one material: the atlas
    _select(objs, objs[0])
    bpy.ops.object.join()
    ob = bpy.context.view_layer.objects.active
    ob.data.materials.clear()
    ob.data.materials.append(texture_material("atlas", img))
    return ob


def texture_material(name, img):
    """a plain material: the image is the base colour (what the exporter writes as baseColorTexture)"""
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    nt = m.node_tree
    b = nt.nodes["Principled BSDF"]
    b.inputs["Roughness"].default_value = 0.8
    tex = nt.nodes.new("ShaderNodeTexImage")
    tex.image = img
    nt.links.new(tex.outputs["Color"], b.inputs["Base Color"])
    return m


def export(path, animated=False):
    """everything in the scene → path (.glb); animated: the armature's actions become the file's named animations"""
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", use_selection=True, export_apply=True, export_attributes=True,
                              export_vertex_color="ACTIVE", export_yup=True, export_animations=animated, export_skins=animated,
                              export_animation_mode="ACTIONS", export_anim_slide_to_zero=True, export_force_sampling=True)
