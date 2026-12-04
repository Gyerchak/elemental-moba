#!/usr/bin/env python3
"""[fanmodels] A fan-made 3D model (downloaded, its licence checked and credited in the pack's CREDITS.txt) → a game model on OUR
skeleton, playing OUR clips (tools/art/art_model_blender.py: the casting styles and the champion's model.clips):

    python3 tools/art/adopt_fan_model.py <model .glb / .gltf / .fbx / .obj> <id>[__<skin>] [--keep-as <skin>] [--pictures]

<id> = a champion (its .champ: model.height, model.body = child / quadruped, model.clips; its element's casting style) →
resourcepacks/<its pack>/models3d/<id>.glb and the far model <id>_lod.glb; <id>__<skin> = a skin of it → models3d/<id>__<skin>.glb
(far away the game shows <id>_lod.glb). --keep-as classic = the model there now stays pickable as the skin "classic" (moved to
<id>__classic.glb, the base pictures copied as the skin's pictures); --pictures = the skin's icon.png / splash.png rendered from the
new model (other players see a skin by its splash). EM_LOCK=<file>: Blender waits for the shared test lock. The sources are kept in
art/fan_models/<name>/ with their credits.txt; nothing in them is ever run: only Blender's importers read them.

Inside Blender (this same file: blender -b -P adopt_fan_model.py -- job.json):
 1. import and clean up: cameras, lights, empties, bone shapes, a rig's helper meshes (not skinned to its main rig), FIT "drop"
 2. one mesh in the rest pose (the file's own animation pose is dropped), turned to face −y (FIT "turn"), model.height tall, the middle
    of its feet at the origin, thinned to GLB_TRIS (QUAD_TRIS for an animal)
 3. its colours → ONE atlas: a file with one picture keeps it and its UVs; else each material's colour (its picture × factor, or a
    flat colour; FIT "paint": material name → colour) is baked into a new atlas
 4. the skeleton (art_model_blender BONES) from the file's own rig when it has one (RIGS: Mixamo, Rigify, Advanced Skeleton; its skin
    weights summed onto our bones), else found in the mesh standing in a T- or A-pose (weights: art_model_blender.skin_weights); arms
    held out wider than ARM_DOWN are turned down to it (the rest pose our clips are made for), a robe or a long skirt hangs from the
    hips (skirt), wide sleeves follow the arms. An animal (model.body = quadruped): QUAD_BONES found from its feet on the ground (six
    legs: a middle pair), FIT "fly": a flying clip and take-off casts. FIT "rig": "spirit" (a flat spirit: our bones laid on it,
    leaned back, hovering), "vehicle" (four wheels on our bones, rolling), "ours" (a model of our pipeline: its skeleton and clips
    kept, only the props added; the first run keeps its first version in the work folder, so a prop is never added twice)
 5. FIT "props" (other fan models: a glider, a sword, a crown) set on a bone, their colours in a strip under the atlas
 6. art_model_blender.rig_export: our clips, the .glb and the far model
 7. --pictures (a skin): its icon.png and splash.png rendered from the new model
"""
import json
import math
import os
import re
import shutil
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(HERE))
try:
    import bpy  # (inside Blender)
except ImportError:
    bpy = None

FANS = ROOT / "art" / "fan_models"
ARM_DOWN = 13.0  # degrees out from straight down: how the arms hang in the pictures our clips were made for
PROP_PX = 512  # a prop's square in the strip under the atlas
PROP_TRIS = 900  # a prop's triangles (taken off the body's GLB_TRIS)
SKIRT_FOLLOW = 0.3  # a robe's or a long skirt's cloth away from the legs: how much of a leg's swing it follows (the rest: the hips)

# a prop on a bone: the prop file (art/fan_models/<src>/), its length axis in the file ("+y" …) laid along `dir` (the model's axes:
# +x its left, −y its front, +z up) and turned `roll` degrees about it, `length` metres long, the point `grip` (0 … 1 along that
# length) on the bone at `at` (0 head … 1 tail) + `off` metres; fold: the file's axes squeezed (a glider's wings folded to a staff);
# keep: only the loose parts whose middle lies in this box of the file (x0, x1, y0, y1, z0, z1); paint: as FIT "paint"
GLIDER = {"src": "prop_airbender_glider", "axis": "+y", "fold": (0.07, 1.0, 1.0), "bone": "hand_R", "at": 0.5, "off": (0.0, 0.0, 0.0),
          "dir": (0.0, 0.0, 1.0), "roll": 0.0, "length": 1.45, "grip": 0.38}
# per model (its output id): turn (degrees about the up axis to face −y), drop (material or object names), paint (material name →
# colour hex; "*" every one), height (metres; else the champion's model.height), rig ("quad", "spirit", "vehicle"; else by the
# champion's body), props (above), robe (True / False: a robe or a long skirt over the legs; else found in the mesh), arm_down
# (degrees: the arms' rest; else ARM_DOWN)
SWORD = {"src": "prop_sokka_meteor_sword", "axis": "-x", "bone": "chest", "at": 1.0, "off": (-0.09, 0.13, 0.03), "dir": (0.45, 0.0, -1.0),
         "roll": 90.0, "length": 0.92, "grip": 0.13}  # (on his back, the hilt over the right shoulder)
GOLD = {"*": "d4a937"}
FIT = {
    "aang": {"props": [GLIDER]},
    # our own models (rig "ours": their skeleton and clips kept) with a fan-made prop
    # (our models rest with the arms of their picture, so a staff fixed in the hand tilts in the clips: Jinora carries hers on her back)
    "jinora": {"rig": "ours", "props": [{**GLIDER, "bone": "chest", "at": 0.4, "off": (0.0, 0.12, 0.0), "dir": (-0.4, 0.0, 1.0),
                                        "length": 1.4, "grip": 0.5}]},
    "sokka": {"rig": "ours", "props": [SWORD]},
    "kyoshi": {"rig": "ours", "props": [{"src": "prop_kyoshi_crown", "axis": "+z", "bone": "head", "at": 0.55, "off": (0.0, -0.035, 0.0),
                                        "dir": (0.0, 0.0, 1.0), "length": 0.2, "grip": 0.0, "paint": GOLD}]},
    "roku": {"rig": "ours", "props": [{"src": "prop_roku_crown", "axis": "+z", "keep": (-30, 30, -1e9, 1e9, -1e9, 1e9), "bone": "head",
                                      "at": 0.92, "off": (0.0, 0.03, -0.03), "dir": (0.0, 0.0, 1.0), "length": 0.13, "grip": 0.0,
                                      "paint": GOLD}]},
    "appa": {"fly": ["cast_r", "cast_y"]},  # (Yip Yip, Evacuation Flight: he takes off)
    "unavaatu__vaatu": {"rig": "spirit", "height": 2.9, "hover": 0.35, "lean": 30.0, "icon": "body"},
    "mecha_tank__fire_nation_tank": {"rig": "vehicle", "height": 1.45, "icon": "body", "splash": "cast"},
    "toph_beifong": {"paint": {"body_skin": "f0c8a0", "skin": "f0c8a0", "ponpon": "eee4b8", "iris": "d6dbd2", "hair": "1d1c22"}},
    # (the file: one robe, the hair and beard light grey, the skin, the shoes; no picture)
    "iroh__dragon_of_the_west": {"paint": {"Material_94.009": "7d2a1f", "Material_94.007": "e4e2da"}, "arm_down": 26.0},
    # (the file: every material white; its names are Spanish: piel skin, cabello hair, hombreras shoulder pads, cinturon belt …)
    "azula": {"paint": {"piel": "f2d3b8", "cabello": "141216", "pestanas1": "141216", "detalle_cabello": "d6a93a", "ojos": "c9a24a",
                        "cuello": "3b1110", "hombreras": "2c2a30", "cinturon": "b88f2e", "detalle_cinturon": "d6a93a", "mangas": "6e1a14",
                        "playera1": "7a1c16", "torso1": "3a1718", "falda1": "4c1512", "pantalon": "2a1515", "botas": "1d1a1b",
                        "rodilleras2": "2c2a30"}},
}

# the file's own rig → ours: (pattern on the bone name → our bone; {s} = the side) and where its joints are (landmark → pattern, the
# bone's head). The name is matched lower case, without the importer's "_<n>" suffix and a "mixamorig:" prefix.
RIGS = {
    "mixamo": {
        "is": r"mixamorig",
        "map": [(r"hips$", "hips"), (r"spine$", "spine"), (r"spine[12]$", "chest"), (r"neck$", "neck"), (r"head(top_end)?$", "head"),
                (r"(left|right)shoulder$", "chest"), (r"(left|right)arm$", "upperarm_{s}"), (r"(left|right)forearm$", "forearm_{s}"),
                (r"(left|right)hand", "hand_{s}"), (r"(left|right)upleg$", "thigh_{s}"), (r"(left|right)leg$", "shin_{s}"),
                (r"(left|right)(foot|toe)", "foot_{s}")],
        "at": {"pelvis": r"hips$", "spine": r"spine$", "chest": r"spine2$", "neck": r"neck$", "head": r"head$", "shoulder": r"{side}arm$",
               "elbow": r"{side}forearm$", "wrist": r"{side}hand$", "hip": r"{side}upleg$", "knee": r"{side}leg$", "ankle": r"{side}foot$"},
        "sides": {"R": "right", "L": "left"},
    },
    "rigify": {
        "is": r"^def-",
        "map": [(r"def-spine$", "hips"), (r"def-pelvis", "hips"), (r"def-spine\.001$", "spine"), (r"def-spine\.00[23]$", "chest"),
                (r"def-(breast|shoulder)", "chest"), (r"def-spine\.00[45]$", "neck"), (r"def-spine\.006$", "head"),
                (r"def-upper_arm", "upperarm_{s}"), (r"def-forearm", "forearm_{s}"), (r"def-(hand|palm|f_|thumb)", "hand_{s}"),
                (r"def-thigh", "thigh_{s}"), (r"def-shin", "shin_{s}"), (r"def-(foot|toe|heel)", "foot_{s}"), (r"^def-", "head")],
        "at": {"pelvis": r"def-spine$", "spine": r"def-spine\.001$", "chest": r"def-spine\.003$", "neck": r"def-spine\.004$",
               "head": r"def-spine\.006$", "shoulder": r"def-upper_arm\.{side}$", "elbow": r"def-forearm\.{side}$", "wrist": r"def-hand\.{side}$",
               "hip": r"def-thigh\.{side}$", "knee": r"def-shin\.{side}$", "ankle": r"def-foot\.{side}$"},
        "sides": {"R": "r", "L": "l"},
    },
    "advanced_skeleton": {
        "is": r"^(root|chest|head)_m$",
        "map": [(r"^root", "hips"), (r"^spine", "spine"), (r"^(chest|scapula)", "chest"), (r"^neck", "neck"), (r"^shoulder", "upperarm_{s}"),
                (r"^elbow", "forearm_{s}"), (r"^(wrist|thumb|index|middle|ring|pinky|cup)", "hand_{s}"), (r"^hip", "thigh_{s}"),
                (r"^knee", "shin_{s}"), (r"^(ankle|toes|heel)", "foot_{s}"), (r".", "head")],
        "at": {"pelvis": r"^root_m$", "spine": r"^spine1_m$", "chest": r"^chest_m$", "neck": r"^neck_m$", "head": r"^head_m$",
               "shoulder": r"^shoulder_{side}$", "elbow": r"^elbow_{side}$", "wrist": r"^wrist_{side}$", "hip": r"^hip_{side}$",
               "knee": r"^knee_{side}$", "ankle": r"^ankle_{side}$"},
        "sides": {"R": "r", "L": "l"},
    },
}


def bone_key(name):
    """a bone's name as RIGS match it"""
    n = re.sub(r"_\d+$", "", name.lower())
    return re.sub(r"^mixamorig\d*:", "", n)


def side_of(name, rig):
    """R / L of a bone of that rig ("" = the middle)"""
    n = bone_key(name)
    if rig == "mixamo":
        return "L" if n.startswith("left") else "R" if n.startswith("right") else ""
    m = re.search(r"[._](l|r)(\.\d+)?$", n)
    return m.group(1).upper() if m else ""


# ----------------------------------------------------------------------------------------------------------------------------------
# outside Blender: the job
def champion_of(cid):
    """the champion's .champ (its pack's or custom_champions/) → (its model keys, the pack folder it belongs to)"""
    import art_models as am
    for f in am.champ_files():
        kv = am.champ_keys(f)
        if kv.get("name") and "".join("_" if c in " -" else c.lower() for c in kv["name"] if c != "'") == cid:
            return f, (f.parents[1] if f.parent.name == "champions_data" else ROOT / "resourcepacks" / "default")
    raise SystemExit(f"no champion file for {cid}")


def main():
    args = sys.argv[1:]
    if len(args) < 2:
        raise SystemExit(__doc__)
    src, out_id = Path(args[0]).resolve(), args[1]
    keep_as = args[args.index("--keep-as") + 1] if "--keep-as" in args else ""
    import art_models as am
    import make_models as mm
    cid, _, skin = out_id.partition("__")
    _, pack = champion_of(cid)
    bodies = am.model_keys()
    body = bodies.get(out_id, bodies.get(cid, {}))
    fit = FIT.get(out_id, {})
    models3d = pack / "models3d"
    dest = models3d / f"{out_id}.glb"
    if keep_as and dest.exists() and not (models3d / f"{cid}__{keep_as}.glb").exists():  # (ours stays as a skin)
        shutil.move(dest, models3d / f"{cid}__{keep_as}.glb")
        for pic in ("icon.png", "splash.png"):
            if (pack / "champions" / cid / "base" / pic).exists():
                (pack / "champions" / cid / "skins" / keep_as).mkdir(parents=True, exist_ok=True)
                shutil.copy(pack / "champions" / cid / "base" / pic, pack / "champions" / cid / "skins" / keep_as / pic)
    work = mm.WORK / "fan" / out_id
    work.mkdir(parents=True, exist_ok=True)
    if fit.get("rig") == "ours":  # (the model as the pipeline made it, kept from the first run: a prop is never added twice)
        if not (work / "ours.glb").exists():
            shutil.copy(src, work / "ours.glb")
        src = work / "ours.glb"
    job = {"src": str(src), "id": out_id, "glb": str(dest), "lod": "" if skin else str(models3d / f"{cid}_lod.glb"), "work": str(work),
           "height": float(fit.get("height", body.get("height", am.HEIGHT))), "child": body.get("child", False),
           "rig": fit.get("rig", "quad" if body.get("quadruped") else "human"), "clips": body.get("clips", {}),
           "style": am.styles().get(cid, "None"), "fit": fit, "fans": str(FANS), "tex": 2048,
           "pictures": str(pack / "champions" / cid / "skins" / skin) if skin and "--pictures" in args else ""}
    (work / "job.json").write_text(json.dumps(job))
    mm.blender_glb(["blender", "-b", "--factory-startup", "-P", str(Path(__file__).resolve()), "--", str(work / "job.json")], out_id)
    if (work / "adopt.log").exists():  # (what Blender found: the rig, a robe, the arms turned down, the props)
        print((work / "adopt.log").read_text(), end="", flush=True)
    print("DONE", flush=True)


# ----------------------------------------------------------------------------------------------------------------------------------
# inside Blender
LOG = ""


def say(*words):
    """a line of what the run found, also kept in the job's adopt.log (make_models.blender_glb shows only the GLB lines)"""
    line = " ".join(str(w) for w in words)
    print(line, flush=True)
    if LOG:
        with open(LOG, "a") as f:
            f.write(line + "\n")


def select(obs, active=None):
    bpy.ops.object.select_all(action="DESELECT")
    for o in obs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = active or obs[0]


def gltf_materials(path):
    """a .glb's materials as written (name → its JSON): what the importer may not show (a specular-glossiness diffuse colour)"""
    if not path.lower().endswith(".glb"):
        return {}
    b = open(path, "rb").read(16 << 20)
    n = struct.unpack_from("<I", b, 12)[0]
    return {m.get("name", ""): m for m in json.loads(b[20:20 + n]).get("materials", [])}


def load(src, fit, prop=False):
    """step 1: the file imported and cleaned up → (ONE mesh object in the rest pose, world space; the rest bones: name → (head, tail);
    the rig's kind in RIGS or "")"""
    from mathutils import Vector
    if not prop:
        bpy.ops.wm.read_factory_settings(use_empty=True)
    before, acts = set(bpy.data.objects), set(bpy.data.actions)
    ext = src.lower().rsplit(".", 1)[-1]
    if ext in ("glb", "gltf"):
        bpy.ops.import_scene.gltf(filepath=src)
    elif ext == "fbx":
        bpy.ops.import_scene.fbx(filepath=src)
    else:
        bpy.ops.wm.obj_import(filepath=src)
    obs = [o for o in bpy.data.objects if o not in before]
    shapes = {pb.custom_shape for o in obs if o.type == "ARMATURE" for pb in o.pose.bones if pb.custom_shape}
    skinned = lambda o: next((m.object for m in o.modifiers if m.type == "ARMATURE" and m.object), None)  # noqa: E731
    meshes = [o for o in obs if o.type == "MESH" and o not in shapes and len(o.data.polygons)]
    rigs = [o for o in obs if o.type == "ARMATURE"]
    rig = max(rigs, key=lambda a: sum(len(o.data.vertices) for o in meshes if skinned(o) == a), default=None)
    if rig is not None and not any(skinned(o) == rig for o in meshes):
        rig = None
    drop = set(fit.get("drop", ()))
    keep = [o for o in meshes if (rig is None or skinned(o) == rig or o.parent_type == "BONE") and o.name not in drop
            and not drop & {m.name for m in o.data.materials if m}]
    kind, bones = "", {}
    if rig is not None:
        rig.data.pose_position = "REST"  # (the file's own pose or animation frame is dropped: the mesh as it was bound)
        bpy.context.view_layer.update()
        bones = {b.name: (rig.matrix_world @ b.head_local, rig.matrix_world @ b.tail_local) for b in rig.data.bones}
        keys = [n.lower() for n in bones] + [bone_key(n) for n in bones]
        kind = next((k for k, r in RIGS.items() if any(re.search(r["is"], n) for n in keys)), "")
    for o in keep:
        for m in [m for m in o.modifiers if m.type == "ARMATURE"]:
            o.modifiers.remove(m)
        if o.data.shape_keys:
            o.shape_key_clear()
        mw = o.matrix_world.copy()
        o.parent = None
        o.matrix_world = mw
    for o in obs:
        if o not in keep:
            bpy.data.objects.remove(o, do_unlink=True)
    for act in [a for a in bpy.data.actions if a not in acts]:  # (the file's own animations: only our clips go into the game model)
        bpy.data.actions.remove(act)
    select(keep, max(keep, key=lambda o: len(o.data.vertices)))
    bpy.ops.object.make_single_user(object=True, obdata=True)
    if len(keep) > 1:
        bpy.ops.object.join()
    ob = bpy.context.view_layer.objects.active
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    if fit.get("keep"):  # (a prop: only the loose parts inside the box)
        crop(ob, fit["keep"])
    ob.name = "body"
    return ob, {n: (Vector(h), Vector(t)) for n, (h, t) in bones.items()}, kind


def crop(ob, box):
    """only the loose parts of ob whose middle lies inside box (x0, x1, y0, y1, z0, z1)"""
    import bmesh
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    seen, gone = set(), []
    for v0 in bm.verts:
        if v0 in seen:
            continue
        part, stack = [], [v0]
        seen.add(v0)
        while stack:
            v = stack.pop()
            part.append(v)
            for e in v.link_edges:
                w = e.other_vert(v)
                if w not in seen:
                    seen.add(w)
                    stack.append(w)
        mid = [sum(v.co[i] for v in part) / len(part) for i in range(3)]
        if not all(box[2 * i] <= mid[i] <= box[2 * i + 1] for i in range(3)):
            gone += part
    bmesh.ops.delete(bm, geom=gone, context="VERTS")
    bm.to_mesh(ob.data)
    bm.free()


def verts(ob):
    import numpy as np
    v = np.empty(len(ob.data.vertices) * 3)
    ob.data.vertices.foreach_get("co", v)
    return v.reshape(-1, 3)


def set_verts(ob, v):
    ob.data.vertices.foreach_set("co", v.astype("float32").ravel())
    ob.data.update()


def stand(ob, bones, H, turn=0.0, centre="feet"):
    """step 2: turned `turn` degrees about the up axis, H metres tall, the middle of its feet (centre "box": of its box) at the origin;
    the bones moved the same way"""
    import numpy as np
    from mathutils import Matrix, Vector
    R = Matrix.Rotation(math.radians(turn), 4, "Z")
    ob.data.transform(R)
    v = verts(ob)
    lo, hi = v.min(axis=0), v.max(axis=0)
    k = H / max(hi[2] - lo[2], 1e-9)
    base = v[v[:, 2] < lo[2] + 0.04 * (hi[2] - lo[2])] if centre == "feet" else v
    foot = Vector(((base[:, 0].min() + base[:, 0].max()) / 2, (base[:, 1].min() + base[:, 1].max()) / 2, lo[2]))
    M = Matrix.Scale(k, 4) @ Matrix.Translation(-foot)
    ob.data.transform(M)
    return {n: (M @ R @ h, M @ R @ t) for n, (h, t) in bones.items()}


def colour_of(m, gm, paint):
    """a material's colour: (the node socket that gives it — a picture — or None, a flat RGBA)"""
    name = m.name
    if name in paint or "*" in paint:
        h = paint.get(name, paint.get("*"))
        return None, srgb(tuple(int(h[i:i + 2], 16) / 255.0 for i in (0, 2, 4)))
    nodes = m.node_tree.nodes if m.node_tree else []
    for n in nodes:
        if n.type == "BSDF_PRINCIPLED":
            for inp in ("Base Color", "Emission Color"):  # (a file drawn unlit puts its picture in the emission)
                if n.inputs[inp].links:
                    return n.inputs[inp].links[0].from_socket, None
            sg = gm.get(name, {}).get("extensions", {}).get("KHR_materials_pbrSpecularGlossiness", {})
            if "diffuseFactor" in sg:  # (the importer leaves a specular-glossiness file's diffuse colour out)
                return None, tuple(sg["diffuseFactor"])
            return None, tuple(n.inputs["Base Color"].default_value)
    for n in nodes:
        if n.type == "EMISSION":
            c = n.inputs["Color"]
            return (c.links[0].from_socket, None) if c.links else (None, tuple(c.default_value))
    return None, (0.8, 0.8, 0.8, 1.0)


def srgb(c):
    """(a hex colour is sRGB; Blender's colours are linear)"""
    return tuple(((x + 0.055) / 1.055) ** 2.4 if x > 0.04045 else x / 12.92 for x in c[:3]) + (1.0,)


def atlas(ob, job, gm, paint, px):
    """step 3: ob's colours → ONE picture on ONE UV map "atlas" with glb_export.texture_material. One material whose colour is one
    picture with every UV inside it: that picture is kept (its UVs too); else each material's colour baked (glb_export.bake_emit)."""
    import numpy as np
    import glb_export
    me = ob.data
    mats = [m for m in me.materials if m is not None]
    srcs = [colour_of(m, gm, paint) for m in mats]
    uv = np.empty(len(me.loops) * 2)
    if me.uv_layers:
        me.uv_layers[0].data.foreach_get("uv", uv)
    sock = srcs[0][0] if len(srcs) == 1 else None
    if sock is not None and sock.node.type == "TEX_IMAGE" and sock.node.image and me.uv_layers and uv.min() > -0.002 and uv.max() < 1.002:
        img = sock.node.image
        w, h = img.size
        if max(w, h) > px:
            img.scale(int(w * px / max(w, h)), int(h * px / max(w, h)))
        c = np.empty(img.size[0] * img.size[1] * 4, np.float32)
        img.pixels.foreach_get(c)
        c[3::4] = 1.0
        out = bpy.data.images.new("atlas", img.size[0], img.size[1])
        out.pixels.foreach_set(c)
        out.filepath_raw, out.file_format = os.path.join(job["work"], "atlas.png"), "PNG"
        out.save()
        for extra in list(me.uv_layers)[1:]:
            me.uv_layers.remove(extra)
        me.uv_layers[0].name = "atlas"
        for ca in list(me.color_attributes):
            me.color_attributes.remove(ca)
        me.materials.clear()
        me.materials.append(glb_export.texture_material("atlas", out))
        return out
    for m, (sock, rgba) in zip(mats, srcs):  # each material's colour as its emission (bake_emit bakes the emission)
        nt = m.node_tree
        emit = nt.nodes.new("ShaderNodeEmission")
        if sock is not None:
            nt.links.new(sock, emit.inputs["Color"])
        else:
            emit.inputs["Color"].default_value = rgba if len(rgba) == 4 else tuple(rgba) + (1.0,)
        outn = next((n for n in nt.nodes if n.type == "OUTPUT_MATERIAL"), None) or nt.nodes.new("ShaderNodeOutputMaterial")
        nt.links.new(emit.outputs[0], outn.inputs["Surface"])
    if not mats:
        me.materials.append(bpy.data.materials.new("grey"))
        return atlas(ob, job, gm, {"*": paint.get("*", "b0b0b0")}, px)
    glb_export.bake_emit(ob, px, os.path.join(job["work"], "atlas.png"))
    return ob.data.materials[0].node_tree.nodes["Image Texture"].image


def weights_of(ob):
    """the mesh's vertex groups → name → weight per vertex"""
    import numpy as np
    n = len(ob.data.vertices)
    W = {g.name: np.zeros(n) for g in ob.vertex_groups}
    names = [g.name for g in ob.vertex_groups]
    for v in ob.data.vertices:
        for g in v.groups:
            W[names[g.group]][v.index] = g.weight
    return W


# ---- the skeleton of a figure standing in a T- or A-pose (step 4)
def landmarks_from_rig(kind, bones):
    """the joints a RIGS rig names → landmark → point (per side: shoulder_R …)"""
    r = RIGS[kind]
    keyed = {bone_key(n): h for n, (h, t) in bones.items()}
    L = {}
    for lm, pat in r["at"].items():
        for s, word in (r["sides"].items() if "{side}" in pat else [("", "")]):
            p = re.compile(pat.replace("{side}", re.escape(word)))
            hit = next((h for k, h in keyed.items() if p.search(k)), None)
            if hit is not None:
                L[f"{lm}_{s}" if s else lm] = hit.copy()
    return L


def map_weights(Wsrc, bones, kind, J):
    """the file's skin weights → ours: each of its bones by RIGS "map" (a bone it does not know: our bone nearest to its head)"""
    import numpy as np
    from mathutils import Vector
    from mathutils.geometry import intersect_point_line
    r = RIGS[kind]
    out = {}
    for name, w in Wsrc.items():
        if not w.any():
            continue
        k = bone_key(name)
        target = next((t for pat, t in r["map"] if re.search(pat, k)), None)
        if target and "{s}" in target:
            s = side_of(name, kind)
            target = target.replace("{s}", s) if s else None
        if target is None and name in bones:  # (nearest of our bones)
            h = bones[name][0]

            def dist(b):
                a, t = Vector(J[b][0]), Vector(J[b][1])
                p, q = intersect_point_line(h, a, t)
                return (h - (a if q < 0 else t if q > 1 else p)).length
            target = min((b for b in J if not b.startswith("arm") and b != "root"), key=dist)
        if target:
            out[target] = out.get(target, 0) + w
    return out


def grid_points(ob, cell):
    """points over the whole surface (the corners and points inside every triangle), so a few big triangles fill the grid"""
    import numpy as np
    me = ob.data
    me.calc_loop_triangles()
    v = verts(ob)
    tri = np.empty(len(me.loop_triangles) * 3, np.int64)
    me.loop_triangles.foreach_get("vertices", tri)
    t = v[tri.reshape(-1, 3)]
    area = np.linalg.norm(np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0]), axis=1) / 2
    n = np.clip(np.ceil(area / cell ** 2 * 3), 1, 60).astype(int)
    idx = np.repeat(np.arange(len(t)), n)
    a, b = np.random.default_rng(1).random((2, len(idx)))
    flip = a + b > 1
    a[flip], b[flip] = 1 - a[flip], 1 - b[flip]
    p = t[idx, 0] + a[:, None] * (t[idx, 1] - t[idx, 0]) + b[:, None] * (t[idx, 2] - t[idx, 0])
    return np.concatenate([v, p])


def landmarks_from_mesh(ob, H, child):
    """the joints of a figure standing in a T- or A-pose found in its points (metres, z up, its front −y, its right −x): the neck the
    narrowest row under the head, the crotch where the legs part (none: a robe), the hands the points farthest out under the neck, the
    arm's line through them, the shoulder where that line meets the torso → landmark → point, robe"""
    import numpy as np
    import art_model_blender as amb
    from mathutils import Vector
    NECK, TORSO = (amb.CHILD_NECK, amb.CHILD_TORSO) if child else (amb.NECK, amb.TORSO)
    cell = H / 160
    P = grid_points(ob, cell)
    x, y, z = P[:, 0], P[:, 1], P[:, 2]
    nz, x0 = int(H / cell) + 2, x.min()
    nx = int((x.max() - x0) / cell) + 2
    M = np.zeros((nz, nx), bool)
    M[np.clip((z / cell).astype(int), 0, nz - 1), ((x - x0) / cell).astype(int)] = True
    M = M | (np.roll(M, 1, 0) & np.roll(M, -1, 0)) | (np.roll(M, 1, 1) & np.roll(M, -1, 1))  # (pinholes shut)
    c0 = int(-x0 / cell)

    def run(zz):  # the run through the middle at a height: (left, right) metres, None = a gap
        r = int(np.clip(zz / cell, 0, nz - 1))
        if not M[r, c0]:
            return None
        lo, hi = c0, c0
        while lo > 0 and M[r, lo - 1]:
            lo -= 1
        while hi < nx - 1 and M[r, hi + 1]:
            hi += 1
        return x0 + lo * cell, x0 + (hi + 1) * cell

    def depth(zz, half=0.06 * H):  # the body's middle depth at a height
        on = (np.abs(z - zz) < 0.02 * H) & (np.abs(x) < half)
        return float(np.median(y[on])) if on.any() else 0.0
    gaps = [run(f * H) is None for f in np.linspace(0.06, 0.42 * TORSO, 24)]
    robe = float(np.mean(gaps)) < 0.25
    crotch = 0.47 * TORSO * H
    if not robe:
        for f in np.linspace(0.06, 0.6, 109):
            if run(f * H) is not None and f > 0.15:
                crotch = f * H
                break
    neck_z, best = NECK[2] * H, 1e9
    for zz in np.linspace(NECK[0] * H, NECK[1] * H, 31):
        w = run(zz)
        if w and w[1] - w[0] < best - 1e-4:
            best, neck_z = w[1] - w[0], float(zz)
    waist = [run(zz) for zz in np.linspace(crotch + 0.08 * H, min(crotch + 0.2 * H, neck_z - 0.12 * H), 12)]
    waist = [(w[1] - w[0]) / 2 for w in waist if w]
    sh_x = float(np.clip(1.2 * np.median(waist), 0.075 * H, 0.12 * H)) if waist else 0.1 * H
    L = {"pelvis": Vector((0, depth(0.5 * TORSO * H), 0.5 * TORSO * H)), "spine": Vector((0, depth(0.58 * TORSO * H), 0.58 * TORSO * H)),
         "chest": Vector((0, depth(0.70 * TORSO * H), 0.70 * TORSO * H)), "neck": Vector((0, depth(neck_z), neck_z)),
         "head": Vector((0, depth(neck_z + 0.035 * H), neck_z + 0.035 * H))}
    for s, sg in (("R", -1), ("L", 1)):
        band = (z > 0.3 * H) & (z < neck_z) & (sg * x > sh_x)
        tip = P[band][np.argmax(sg * x[band])]
        sh0 = np.array([sg * sh_x, neck_z - 0.06 * H])
        u = (tip[[0, 2]] - sh0) / np.linalg.norm(tip[[0, 2]] - sh0)
        q = np.stack([x, z], axis=1) - sh0
        t = q @ u / np.linalg.norm(tip[[0, 2]] - sh0)
        off = np.abs(q[:, 0] * u[1] - q[:, 1] * u[0])
        on = (t > 0.35) & (t < 0.95) & (off < 0.07 * H) & band
        c = np.stack([x[on], z[on]], axis=1)
        mid = c.mean(axis=0)
        d = np.linalg.svd(c - mid)[2][0]  # (the arm's own line)
        d = d if d @ u > 0 else -d
        if abs(d[0]) > 0.5:  # (held out: the shoulder where the line reaches the torso's side)
            sh = mid + d * (sg * sh_x - mid[0]) / d[0]
            sh[1] = min(sh[1], neck_z - 0.03 * H)
        else:
            sh = sh0
        ay = float(np.median(y[on]))
        tip2 = np.array([tip[0], tip[2]])
        u2 = (tip2 - sh) / np.linalg.norm(tip2 - sh)
        wrist = tip2 - u2 * 0.085 * H
        elbow = (sh + wrist) / 2
        for key, p in (("shoulder", sh), ("elbow", elbow), ("wrist", wrist), ("tip", tip2)):
            L[f"{key}_{s}"] = Vector((p[0], ay, p[1]))
        hip_z = min(crotch + 0.03 * H, 0.53 * H)

        def leg_x(zz):
            on = (sg * x > 0.005 * H) & (np.abs(z - zz) < 0.012 * H) & (sg * x < 0.2 * H)
            return float(np.median(x[on])) if on.any() else sg * 0.08 * H
        ankle_z = 0.055 * H
        knee_z = (hip_z + ankle_z) / 2 + 0.01 * H
        hx = sg * float(np.clip(abs(leg_x(crotch - 0.04 * H)), 0.05 * H, 0.1 * H))
        L[f"hip_{s}"] = Vector((hx, depth(hip_z), hip_z))
        L[f"knee_{s}"] = Vector((leg_x(knee_z), depth(knee_z, 0.2 * H), knee_z))
        L[f"ankle_{s}"] = Vector((leg_x(ankle_z), depth(ankle_z, 0.2 * H), ankle_z))
    return L, robe


def joints(L, ob, W, H):
    """landmarks → J (art_model_blender BONES: name → (head, tail)); the hands' tips, the toes and the top of the head from the mesh"""
    import numpy as np
    from mathutils import Vector
    v = verts(ob)
    top = Vector((L["head"].x, L["head"].y, float(v[:, 2].max())))
    J = {"root": (Vector((0, 0, 0)), Vector((0, 0, 0.12 * H))), "hips": (L["pelvis"], L["spine"]), "spine": (L["spine"], L["chest"]),
         "chest": (L["chest"], L["neck"]), "neck": (L["neck"], L["head"]), "head": (L["head"], top)}
    for s in "RL":
        tip = L.get(f"tip_{s}")
        if tip is None:  # (from the rig: the hand's farthest point along the forearm)
            u = (L[f"wrist_{s}"] - L[f"elbow_{s}"]).normalized()
            w = W.get(f"hand_{s}")
            reach = float(((v - np.array(L[f"wrist_{s}"])) @ np.array(u))[w > 0.5].max()) if w is not None and (w > 0.5).any() else 0.08 * H
            tip = L[f"wrist_{s}"] + u * max(reach, 0.04 * H)
        u = (tip - L[f"wrist_{s}"]).normalized()
        J[f"upperarm_{s}"], J[f"forearm_{s}"], J[f"hand_{s}"] = (L[f"shoulder_{s}"], L[f"elbow_{s}"]), (L[f"elbow_{s}"], L[f"wrist_{s}"]), (L[f"wrist_{s}"], tip)
        J["arm" + s] = (tip, tip + u * 0.03 * H)
        ank = L[f"ankle_{s}"]
        near = v[(np.abs(v[:, 0] - ank.x) < 0.06 * H) & (v[:, 2] < 0.05 * H)]
        toe_y = float(near[:, 1].min()) + 0.01 * H if len(near) else ank.y - 0.08 * H
        J[f"thigh_{s}"], J[f"shin_{s}"] = (L[f"hip_{s}"], L[f"knee_{s}"]), (L[f"knee_{s}"], ank)
        J[f"foot_{s}"] = (ank, Vector((ank.x, min(toe_y, ank.y - 0.03 * H), 0.015 * H)))
    return {k: (Vector(a), Vector(b)) for k, (a, b) in J.items()}


def mesh_weights(ob, J, H, robe):
    """art_model_blender.skin_weights for a mesh standing in a T- or A-pose: each arm's own piece (its points within its thickness of
    the line shoulder → fingertips, past the shoulder) wholly on that arm"""
    import numpy as np
    import art_model_blender as amb
    v = verts(ob)
    piece = np.zeros(len(v), np.int64)
    arms = {}
    tw = 0.0
    for k, s in ((1, "R"), (2, "L")):
        sh, el, wr, tip = (np.array(J[b][i])[[0, 2]] for b, i in ((f"upperarm_{s}", 0), (f"forearm_{s}", 0), (f"hand_{s}", 0), (f"hand_{s}", 1)))
        sh3, tip3 = np.array(J[f"upperarm_{s}"][0]), np.array(J[f"hand_{s}"][1])
        ab = tip3 - sh3
        t = (v - sh3) @ ab / (ab @ ab)
        near = np.linalg.norm(v - (sh3 + np.outer(np.clip(t, 0, 1), ab)), axis=1)
        own = (t > 0.3) & (t < 0.9) & (near < 0.09 * H)
        rad = float(np.clip(np.percentile(near[own], 85) if own.sum() > 8 else 0.04 * H, 0.025 * H, 0.06 * H))
        hand = (t > 0.8) & (near < 2.5 * rad) & (t < 1.25) & (-np.sign(sh3[0]) * (v[:, 0] - sh3[0]) < 0)  # (spread fingers)
        sleeve = np.zeros(len(v), bool)
        if math.degrees(math.atan2(abs(ab[0]), -ab[2])) > 70:  # (held out: a wide sleeve hangs under the arm, outside the shoulder)
            q = v - (sh3 + np.outer(np.clip(t, 0, 1), ab))
            sleeve = ((t > 0.25) & (t < 1.05) & (q[:, 2] < 0) & (q[:, 2] > -0.25 * H) & (np.abs(q[:, 1]) < 0.15 * H)
                      & (np.sign(sh3[0]) * (v[:, 0] - sh3[0]) > 0.03 * H))
        piece[(((near < 1.3 * rad) & (t > amb.ARM_CUT) & (t < 1.08)) | hand | sleeve) & (piece == 0)] = k
        arms[s] = (sh, el, wr, tip, rad, 1.0)
        tw += abs(sh[0]) / 2
    return amb.skin_weights(v, piece, J, arms, 0.9 * tw, robe, H)


def skirt(ob, W, J, H):
    """a robe or a long skirt: its cloth away from the legs (farther than a leg's thickness from the bones thigh → shin) hangs from the
    hips and follows its leg only SKIRT_FOLLOW of the way (else every step tears it wide open)"""
    import numpy as np
    import art_model_blender as amb
    v = verts(ob)
    hip_z = float(max(J["thigh_R"][0].z, J["thigh_L"][0].z))
    knee_z = float((J["shin_R"][0].z + J["shin_L"][0].z) / 2)

    def dist(a, b):
        a, b = np.array(a), np.array(b)
        ab = b - a
        t = np.clip((v - a) @ ab / (ab @ ab), 0, 1)
        return np.linalg.norm(v - (a + np.outer(t, ab)), axis=1)
    d = np.minimum.reduce([dist(*J[f"{b}_{s}"]) for b in ("thigh", "shin") for s in "RL"])
    r = H * (0.04 + 0.02 * np.clip((v[:, 2] - knee_z) / max(hip_z - knee_z, 1e-6), 0, 1))
    cloth = amb.smooth(1.0, 1.6, d / r) * (1 - amb.smooth(hip_z, hip_z + 0.04 * H, v[:, 2]))
    n = len(v)
    hips = np.asarray(W.get("hips", np.zeros(n)), float)
    for s in "RL":
        parts = [np.asarray(W.get(f"{b}_{s}", np.zeros(n)), float) for b in ("thigh", "shin", "foot")]
        leg = sum(parts)
        W[f"thigh_{s}"] = (1 - cloth) * parts[0] + cloth * SKIRT_FOLLOW * leg
        W[f"shin_{s}"], W[f"foot_{s}"] = (1 - cloth) * parts[1], (1 - cloth) * parts[2]
        hips = hips + cloth * (1 - SKIRT_FOLLOW) * leg
    W["hips"] = hips
    say(f"SKIRT {int((cloth > 0.5).sum())} of {n} corners")
    return W


def arms_down(ob, W, J, down=ARM_DOWN):
    """arms held out wider than `down` degrees (a T- or A-pose) turned down to it about the shoulder, the mesh by its weights: the rest
    pose of our clips (FIT "arm_down": wide sleeves rest a little wider)"""
    import numpy as np
    from mathutils import Matrix, Vector
    v = verts(ob)
    for s, sg in (("R", -1), ("L", 1)):
        p, w_ = J[f"upperarm_{s}"][0], J[f"forearm_{s}"][1]
        d = w_ - p
        out = math.degrees(math.atan2(sg * d.x, -d.z))
        if out <= down + 3:
            continue
        R = Matrix.Rotation(math.radians(sg * (out - down)), 3, "Y")
        Rn = np.array(R)
        w = sum(W.get(f"{b}_{s}", 0) for b in ("upperarm", "forearm", "hand"))
        pn = np.array(p)
        moved = (v - pn) @ Rn.T + pn
        v = v + np.asarray(w)[:, None] * (moved - v)
        for b in (f"upperarm_{s}", f"forearm_{s}", f"hand_{s}", "arm" + s):
            J[b] = tuple(R @ (q - p) + p for q in J[b])
        say(f"ARM {s} {out:.0f} degrees out → {down:.0f}")
    set_verts(ob, v)
    return J


# ---- props (step 5)
def prop_mesh(spec, job):
    """a prop file → its mesh (its colours in its own square picture on the UV map "atlas"), its grip at the origin, sized; and the
    turn that lays its length along spec "dir" (see GLIDER)"""
    import numpy as np
    from mathutils import Matrix, Vector
    src = str(next((Path(job["fans"]) / spec["src"]).glob("*.glb")))
    ob, _, _ = load(src, spec, prop=True)
    ob.name = "prop"
    v = verts(ob)
    ax = "xyz".index(spec["axis"][1])
    v = (v - (v.min(axis=0) + v.max(axis=0)) / 2) * np.array(spec.get("fold", (1.0, 1.0, 1.0)))
    lo, hi = v[:, ax].min(), v[:, ax].max()
    v[:, ax] -= lo + spec["grip"] * (hi - lo) if spec["axis"][0] == "+" else hi - spec["grip"] * (hi - lo)
    set_verts(ob, v * spec["length"] / (hi - lo))
    a = Vector((0.0, 0.0, 0.0))
    a[ax] = 1.0 if spec["axis"][0] == "+" else -1.0
    d = Vector(spec["dir"]).normalized()
    turn = Matrix.Rotation(math.radians(spec.get("roll", 0.0)), 4, d) @ a.rotation_difference(d).to_matrix().to_4x4()
    work = os.path.join(job["work"], spec["src"])
    os.makedirs(work, exist_ok=True)
    ob.data.calc_loop_triangles()
    if len(ob.data.loop_triangles) > PROP_TRIS:
        import glb_export
        glb_export.thinned(ob, PROP_TRIS)
    img = atlas(ob, {**job, "work": work}, gltf_materials(src), spec.get("paint", {}), PROP_PX)
    return ob, turn, img


def add_props(ob, W, J, job, img):
    """step 5: each prop of FIT "props" set on its bone (weight 1) and joined to the body; the atlas grows a strip under it with the
    props' squares (the body's UVs squeezed into the part above)"""
    import numpy as np
    from mathutils import Matrix, Vector
    props = job["fit"].get("props", [])
    if not props:
        return ob, W, img
    bw, bh = img.size
    p = min(PROP_PX, bw // len(props))
    full = bh + p
    c = np.zeros((full, bw, 4), np.float32)
    c[..., 3] = 1.0
    px = np.empty(bw * bh * 4, np.float32)
    img.pixels.foreach_get(px)
    c[p:] = px.reshape(bh, bw, 4)  # (Blender's rows go up: the strip is the bottom)

    def squeeze(o, u0, v0, su, sv):
        uv = o.data.uv_layers["atlas"].data
        a = np.empty(len(uv) * 2)
        uv.foreach_get("uv", a)
        a = a.reshape(-1, 2) * (su, sv) + (u0, v0)
        uv.foreach_set("uv", a.ravel())
    squeeze(ob, 0.0, p / full, 1.0, bh / full)
    ob.data.attributes.new("prop", "INT", "POINT")
    parts = []
    for i, spec in enumerate(props):
        pob, turn, pimg = prop_mesh(spec, job)
        pimg.scale(p, p)
        a = np.empty(p * p * 4, np.float32)
        pimg.pixels.foreach_get(a)
        c[:p, i * p:(i + 1) * p] = a.reshape(p, p, 4)
        squeeze(pob, i * p / bw, 0.0, p / bw, p / full)
        h, t = J[spec["bone"]]
        pob.data.transform(Matrix.Translation(h + spec.get("at", 0.5) * (t - h) + Vector(spec.get("off", (0, 0, 0)))) @ turn)
        pob.data.attributes.new("prop", "INT", "POINT").data.foreach_set("value", [i + 1] * len(pob.data.vertices))
        parts.append(pob)
    select([ob] + parts, ob)
    bpy.ops.object.join()
    me = ob.data
    while len(me.materials) > 1:
        me.materials.pop()
    for poly in me.polygons:
        poly.material_index = 0
    out = bpy.data.images.new("atlas_props", bw, full)
    out.pixels.foreach_set(c.ravel())
    out.filepath_raw, out.file_format = os.path.join(job["work"], "atlas.png"), "PNG"
    out.save()
    next(n for n in me.materials[0].node_tree.nodes if n.type == "TEX_IMAGE").image = out
    which = np.empty(len(me.vertices), np.int64)
    me.attributes["prop"].data.foreach_get("value", which)
    me.attributes.remove(me.attributes["prop"])
    W = {b: np.where(which == 0, np.resize(w, len(which)), 0.0) for b, w in W.items()}
    for i, spec in enumerate(props):
        W[spec["bone"]] = np.where(which == i + 1, 1.0, W.get(spec["bone"], np.zeros(len(which))))
    say("PROPS", ", ".join(s["src"] for s in props))
    return ob, W, out


# ---- bodies of their own (step 4): an animal (QUAD_BONES, a middle pair of legs when it has six), a spirit drawn flat, a vehicle
def footprints(ob, H, cell, band=0.04):
    """the feet: each group of points on the ground (its lowest `band` of the height) off the middle line (a tail or a belly lying on the ground is on
    it) → [(x, y, radius, cells)]"""
    import numpy as np
    import art_model_blender as amb
    P = grid_points(ob, cell)
    low = P[P[:, 2] < band * H]
    x0, y0 = low[:, 0].min(), low[:, 1].min()
    gx, gy = ((low[:, 0] - x0) / cell).astype(int), ((low[:, 1] - y0) / cell).astype(int)
    M = np.zeros((gx.max() + 1, gy.max() + 1), bool)
    M[gx, gy] = True
    lab, sizes = amb.labels(M)
    wide = float(np.abs(P[:, 0]).max())
    feet = []
    for i in range(1, len(sizes)):
        if sizes[i] < 4:
            continue
        cx, cy = np.nonzero(lab == i)
        x, y = x0 + (cx.mean() + 0.5) * cell, y0 + (cy.mean() + 0.5) * cell
        if abs(x) < 0.12 * wide:
            continue
        r = float(np.hypot(x0 + (cx + 0.5) * cell - x, y0 + (cy + 0.5) * cell - y).max()) + cell
        feet.append((float(x), float(y), r, int(sizes[i])))
    return feet


def quad_rig(ob, H, fit):
    """an animal standing on four or six legs (front −y), its feet on the ground → J (QUAD_BONES, + mid_upper / mid_lower on six legs),
    W, the bones, six legs?; the body's joints and weights as art_model_blender.quad_main lays them along it"""
    import numpy as np
    import art_model_blender as amb
    from mathutils import Vector
    smooth = amb.smooth
    v = verts(ob)

    def column(f):  # (how high the body rises over a foot: a tail lying on the ground is low)
        on = np.hypot(v[:, 0] - f[0], v[:, 1] - f[1]) < max(f[2], 0.05 * H)
        return float(v[on, 2].max()) if on.any() else 0.0
    feet = [f for f in footprints(ob, H, H / 120, 0.012) if column(f) > 0.4 * H]  # (a thin band: a low belly or tail joins no foot)
    legs = {}
    for s, sg in (("R", -1), ("L", 1)):
        fs = sorted([f for f in feet if sg * f[0] > 0], key=lambda f: f[1])
        if len(fs) > 3:  # (a paw split in two: the biggest three)
            fs = sorted(sorted(fs, key=lambda f: -f[3])[:3], key=lambda f: f[1])
        for end, f in zip({1: ["front"], 2: ["front", "hind"], 3: ["front", "mid", "hind"]}.get(len(fs), []), fs):
            legs[(end, s)] = f
    if not any(e == "front" for e, _ in legs) or not any(e == "hind" for e, _ in legs):
        raise SystemExit(f"quad: the feet were not found ({len(feet)} on the ground)")
    six = any(e == "mid" for e, _ in legs)
    yf = float(np.mean([f[1] for (e, _), f in legs.items() if e == "front"]))
    yh = float(np.mean([f[1] for (e, _), f in legs.items() if e == "hind"]))
    P = grid_points(ob, H / 120)
    near_foot = np.zeros(len(P), bool)
    for f in legs.values():
        near_foot |= np.hypot(P[:, 0] - f[0], P[:, 1] - f[1]) < 1.3 * f[2]
    under = (np.abs(P[:, 0]) < 0.6 * min(abs(f[0]) for f in legs.values())) & (P[:, 1] > yf) & (P[:, 1] < yh) & ~near_foot
    belly = float(np.clip(np.percentile(P[under, 2], 3) if under.sum() > 20 else 0.35 * H, 0.06 * H, 0.6 * H))
    # each leg: the points near its foot under the belly, softly into the body over it (a low-poly mesh's big triangles stretch less)
    order = [(e, s) for e in ("front", "hind", "mid") for s in "RL" if (e, s) in legs]
    on_leg = {}
    for k in order:
        f = legs[k]
        d = np.hypot(v[:, 0] - f[0], v[:, 1] - f[1])
        on_leg[k] = (1 - amb.smooth(1.3 * f[2], 1.8 * f[2] + 0.02 * H, d)) * (1 - amb.smooth(belly - 0.01 * H, belly + 0.07 * H, v[:, 2]))
    total = sum(on_leg.values())
    over = np.maximum(total, 1.0)
    on_leg = {k: w / over for k, w in on_leg.items()}
    body = sum(on_leg.values()) < 0.5
    y_front, y_back = float(v[:, 1].min()), float(v[body, 1].max())
    L = y_back - y_front

    def mid_z(y):
        near = body & (np.abs(v[:, 1] - y) < 0.02 * L + 0.01)
        return float((v[near, 2].min() + v[near, 2].max()) / 2) if near.any() else belly + 0.15 * H
    neck_y = yf - 0.12 * (yh - yf)
    head_y = y_front + 0.45 * (neck_y - y_front)
    tail = y_back - yh > 0.18 * L
    tail_y = yh + 0.35 * (y_back - yh)
    pt = lambda y: Vector((0.0, y, mid_z(y)))  # noqa: E731
    mid = (yh + yf) / 2
    J = {"root": (Vector((0, 0, 0)), Vector((0, 0, 0.1 * H))), "hips": (pt(yh), pt(mid)), "spine": (pt(mid), pt(yf)),
         "chest": (pt(yf), pt(neck_y)), "neck": (pt(neck_y), pt(head_y)), "head": (pt(head_y), pt(y_front)),
         "tail1": (pt(tail_y), pt((tail_y + y_back) / 2)), "tail2": (pt((tail_y + y_back) / 2), pt(y_back))}
    knee = 0.5 * belly
    for (e, s), f in legs.items():
        J[f"{e}_upper_{s}"] = (Vector((f[0], f[1], belly + 0.02 * H)), Vector((f[0], f[1], knee)))
        J[f"{e}_lower_{s}"] = (Vector((f[0], f[1], knee)), Vector((f[0], f[1], 0.02 * H)))
    yv, zv = v[:, 1], v[:, 2]
    W = {}
    for k, on in on_leg.items():
        lower = 1 - smooth(knee - 0.04 * H, knee + 0.04 * H, zv)
        W[f"{k[0]}_upper_{k[1]}"], W[f"{k[0]}_lower_{k[1]}"] = on * (1 - lower), on * lower
    rest = 1 - sum(on_leg.values())
    W["head"] = rest * (1 - smooth(head_y - 0.03 * L, head_y + 0.03 * L, yv))
    W["neck"] = rest * (1 - smooth(neck_y - 0.04 * L, neck_y + 0.04 * L, yv)) - W["head"]
    W["tail1"] = rest * smooth(tail_y - 0.03 * L, tail_y + 0.03 * L, yv) if tail else np.zeros(len(v))
    W["tail2"] = W["tail1"] * smooth(tail_y + 0.2 * (y_back - tail_y), tail_y + 0.4 * (y_back - tail_y), yv)
    W["tail1"] = W["tail1"] - W["tail2"]
    trunk = rest - W["head"] - W["neck"] - W["tail1"] - W["tail2"]
    W["chest"] = trunk * (1 - smooth(yf + 0.1 * (yh - yf), yf + 0.35 * (yh - yf), yv))
    W["hips"] = trunk * smooth(yh - 0.35 * (yh - yf), yh - 0.1 * (yh - yf), yv)
    W["spine"] = trunk - W["chest"] - W["hips"]
    bones = dict(amb.QUAD_BONES)
    if six:
        bones.update({f"mid_upper_{s}": "spine" for s in "RL"} | {f"mid_lower_{s}": f"mid_upper_{s}" for s in "RL"})
    for b in bones:  # (a leg not found: its bones stand in the body, unweighted)
        if b not in J:
            e, _, s = b.partition("_upper_") if "_upper_" in b else b.partition("_lower_")
            J[b] = (Vector((0, yf if e == "front" else yh, belly)), Vector((0, yf if e == "front" else yh, knee)))
    say("QUAD", f"{len(legs)} legs", f"belly {belly:.2f} m", "tail" if tail else "")
    return J, {k: np.clip(w, 0, 1) for k, w in W.items()}, bones, six


def fly_pose(t, q=1.0):
    """an animal flying (Appa): the legs swept back, the broad tail beating up and down, a slow bob; q 0 … 1 = how far into it"""
    s = math.sin(2 * math.pi * t)
    P = {"dz": q * (0.04 + 0.02 * s), "floor": False, "tail1": [("X", q * 14 * s)], "tail2": [("X", q * 22 * math.sin(2 * math.pi * t - 0.9))],
         "chest": [("X", -2 * q * s)], "head": [("X", q * (-4 + 3 * math.sin(2 * math.pi * t + 0.5)))]}
    for e in ("front", "mid", "hind"):
        for side in "RL":
            P[f"{e}_upper_{side}"] = [("X", q * (22 + 5 * s))]
            P[f"{e}_lower_{side}"] = [("X", q * (12 if e != "hind" else -12))]
    return P


def quad_clips(job, six):
    """art_model_blender.quad_pose's clips (the middle legs step with the other side's front leg); FIT "fly": [cast clips] = an animal
    that flies: a "flying" clip and those casts take off (the tail slams down, it lifts)"""
    import art_model_blender as amb

    def with_mid(P):
        if six:
            for p in ("upper", "lower"):
                for s, o in (("R", "L"), ("L", "R")):
                    if f"front_{p}_{o}" in P:
                        P[f"mid_{p}_{s}"] = P[f"front_{p}_{o}"]
        return P
    clips = {a: (secs, lambda t, a=a: with_mid(amb.quad_pose(a, t))) for a, secs in amb.QUAD_SECONDS.items()}
    if job["fit"].get("fly"):
        clips["flying"] = (1.6, lambda t: fly_pose(t))

        def take_off(t):
            q = t * t * (3 - 2 * t)
            P = fly_pose(t, q)
            P["tail1"] = [("X", -30 * math.sin(math.pi * min(1.0, 2.5 * t)))] if t < 0.4 else P["tail1"]
            P["dz"] = 0.18 * math.sin(math.pi * t) ** 0.8
            return P
        for c in job["fit"]["fly"]:
            clips[c] = (1.0, take_off)
    return clips


def spirit_rig(ob, H, fit):
    """a spirit drawn flat and upright (a kite: Vaatu; the sheet in the x–z plane) on OUR body's bones, so the champion's own clips
    play on it: the horn-wings at the top are the arms (armR / armL at their tips), the tentacles hanging at each side the legs, the
    middle and the tail the torso; then leaned back FIT "lean" degrees (it faces the game's camera) and lifted FIT "hover" metres"""
    import numpy as np
    import art_model_blender as amb
    from mathutils import Matrix, Vector
    smooth = amb.smooth
    v = verts(ob)
    Hs = float(v[:, 2].max())
    cell = Hs / 120
    P = grid_points(ob, cell)

    def half(zz):  # the middle run's half width at a height
        row = P[np.abs(P[:, 2] - zz) < cell]
        if not len(row):
            return 0.05 * Hs
        occ = np.zeros(int(2 * np.abs(row[:, 0]).max() / cell) + 3, bool)
        c0 = len(occ) // 2
        occ[np.clip((row[:, 0] / cell).astype(int) + c0, 0, len(occ) - 1)] = True
        lo = hi = c0
        while lo > 0 and occ[lo - 1]:
            lo -= 1
        while hi < len(occ) - 1 and occ[hi + 1]:
            hi += 1
        return max(c0 - lo, hi - c0) * cell
    wb = float(np.clip(np.percentile([half(z) for z in np.linspace(0.35, 0.75, 17) * Hs], 30), 0.04 * Hs, 0.2 * Hs))
    top, x, z = 0.7 * Hs, v[:, 0], v[:, 2]
    J = {"root": (Vector((0, 0, 0)), Vector((0, 0, 0.1 * Hs)))}
    for b, z0, z1 in (("hips", 0.22, 0.42), ("spine", 0.42, 0.56), ("chest", 0.56, 0.70), ("neck", 0.70, 0.78), ("head", 0.78, 1.0)):
        J[b] = (Vector((0, 0, z0 * Hs)), Vector((0, 0, z1 * Hs)))
    W = {b: np.zeros(len(v)) for b in amb.BONES}
    side_w = np.zeros(len(v))
    for s, sg in (("R", -1), ("L", 1)):
        out = sg * x > 1.15 * wb
        wing = out & (z > top - 0.04 * Hs)
        tip = v[wing][np.argmax(sg * x[wing])] if wing.any() else np.array([sg * 0.4 * Hs, 0, 0.9 * Hs])
        base = v[wing & (sg * x < 1.6 * wb)]
        sh = np.array([sg * 1.1 * wb, 0.0, float(np.median(base[:, 2])) if len(base) else tip[2]])
        ab = tip - sh
        el, wr = sh + 0.4 * ab, sh + 0.78 * ab
        J[f"upperarm_{s}"], J[f"forearm_{s}"], J[f"hand_{s}"] = (Vector(sh), Vector(el)), (Vector(el), Vector(wr)), (Vector(wr), Vector(tip))
        J["arm" + s] = (Vector(tip), Vector(tip + 0.03 * Hs * ab / np.linalg.norm(ab)))
        t = np.clip((v - sh) @ ab / (ab @ ab), 0, 1.2)
        wa = smooth(top - 0.08 * Hs, top, z) * out
        W[f"upperarm_{s}"] = wa * (1 - smooth(0.34, 0.46, t))
        W[f"hand_{s}"] = wa * smooth(0.72, 0.84, t)
        W[f"forearm_{s}"] = wa - W[f"upperarm_{s}"] - W[f"hand_{s}"]
        tent = out & (z < top)
        hz = float(min(v[tent, 2].max(), top - 0.02 * Hs)) if tent.any() else 0.65 * Hs
        kz, az = 0.6 * hz, 0.3 * hz

        def at(zz):
            on = tent & (np.abs(z - zz) < 0.04 * Hs)
            return float(np.median(x[on])) if on.any() else sg * 1.5 * wb
        hip, kn, an = Vector((sg * 1.05 * wb, 0, hz)), Vector((at(kz), 0, kz)), Vector((at(az), 0, az))
        J[f"thigh_{s}"], J[f"shin_{s}"], J[f"foot_{s}"] = (hip, kn), (kn, an), (an, an + Vector((0, -0.05 * Hs, -0.02 * Hs)))
        wl = (1 - smooth(top - 0.08 * Hs, top, z)) * out * smooth(1.05 * wb, 1.25 * wb, sg * x)
        W[f"foot_{s}"] = wl * (1 - smooth(az - 0.04 * Hs, az + 0.04 * Hs, z))
        W[f"shin_{s}"] = wl * (1 - smooth(kz - 0.04 * Hs, kz + 0.04 * Hs, z)) - W[f"foot_{s}"]
        W[f"thigh_{s}"] = wl - W[f"shin_{s}"] - W[f"foot_{s}"]
        side_w += wa + wl
    rest = np.clip(1 - side_w, 0, 1)
    W["head"] = rest * smooth(0.76 * Hs, 0.80 * Hs, z)
    W["neck"] = rest * smooth(0.68 * Hs, 0.72 * Hs, z) - W["head"]
    W["chest"] = rest * smooth(0.54 * Hs, 0.58 * Hs, z) - W["head"] - W["neck"]
    W["spine"] = rest * smooth(0.40 * Hs, 0.44 * Hs, z) - W["head"] - W["neck"] - W["chest"]
    W["hips"] = rest - W["head"] - W["neck"] - W["chest"] - W["spine"]
    # leaned back and lifted: the mesh and the joints together; the box's middle over the origin
    lean, hover = fit.get("lean", 30.0), fit.get("hover", 0.3)
    M = Matrix.Rotation(math.radians(-lean), 4, "X")
    ob.data.transform(M)
    vv = verts(ob)
    shift = Matrix.Translation((0, -(vv[:, 1].min() + vv[:, 1].max()) / 2, hover - vv[:, 2].min()))
    ob.data.transform(shift)
    T = shift @ M
    J = {k: (T @ a, T @ b) for k, (a, b) in J.items()}
    J["root"] = (Vector((0, 0, 0)), Vector((0, 0, 0.1 * H)))
    say("SPIRIT", f"body half width {wb:.2f} m", f"leaned {lean:.0f}", f"hovers {hover:.2f} m")
    return J, {k: np.clip(w, 0, 1) for k, w in W.items()}


def spirit_clips(job):
    """the champion's clips on a spirit: never pressed onto the ground (it hovers), a slow bob"""
    import art_model_blender as amb

    def floating(pose):
        def at(t):
            P = dict(pose(t))
            P["floor"] = False
            P["dz"] = 0.5 * P.get("dz", 0.0) + 0.012 * math.sin(2 * math.pi * t)
            return P
        return at
    return {name: (secs, floating(pose)) for name, (secs, pose) in body_clips(job, False).items()}


def vehicle_rig(ob, H, fit):
    """a vehicle on four wheels (front −y) on OUR body's bones: the front wheels on thigh_R / thigh_L, the back wheels on upperarm_R /
    upperarm_L (their forearms turn back the other way about the same hub, so armR / armL — where effects start — stay at the front of
    the cab), the cab on hips / chest, its top on head (the bars)"""
    import numpy as np
    import art_model_blender as amb
    from mathutils import Vector
    smooth = amb.smooth
    v = verts(ob)
    x, y, z = v[:, 0], v[:, 1], v[:, 2]
    ym = (y.min() + y.max()) / 2
    W = {b: np.zeros(len(v)) for b in amb.BONES}
    J = {"root": (Vector((0, 0, 0)), Vector((0, 0, 0.1 * H)))}
    wheel = np.zeros(len(v), bool)
    hubs = {}
    for s, sg in (("R", -1), ("L", 1)):
        xmax = float((sg * x).max())
        outer = sg * x > 0.72 * xmax
        for end, part in (("front", outer & (y < ym)), ("back", outer & (y >= ym))):
            p = v[part]
            hub = np.array([float(np.median(p[:, 0])), (p[:, 1].min() + p[:, 1].max()) / 2, (p[:, 2].min() + p[:, 2].max()) / 2])
            r = max(p[:, 1].max() - p[:, 1].min(), p[:, 2].max() - p[:, 2].min()) / 2
            on = (sg * x > 0.6 * xmax) & (np.hypot(y - hub[1], z - hub[2]) < 1.05 * r)
            wheel |= on
            hubs[(end, s)] = (hub, r)
            bone = f"thigh_{s}" if end == "front" else f"upperarm_{s}"
            W[bone] = on.astype(float)
    body = ~wheel
    cab = v[body & (np.abs(x) < 0.5 * np.abs(x).max())]
    c_lo, c_hi = float(cab[:, 2].min()), float(cab[:, 2].max())
    y_nose = float(cab[:, 1].min())
    mid = lambda f: c_lo + f * (c_hi - c_lo)  # noqa: E731
    J["hips"] = (Vector((0, ym, mid(0.1))), Vector((0, ym, mid(0.4))))
    J["spine"] = (Vector((0, ym, mid(0.4))), Vector((0, ym, mid(0.6))))
    J["chest"] = (Vector((0, ym, mid(0.6))), Vector((0, ym, mid(0.8))))
    J["neck"] = (Vector((0, ym, mid(0.8))), Vector((0, ym, mid(0.9))))
    J["head"] = (Vector((0, ym, mid(0.9))), Vector((0, ym, c_hi + 0.1 * H)))
    for s, sg in (("R", -1), ("L", 1)):
        (hf, rf), (hb, rb) = hubs[("front", s)], hubs[("back", s)]
        J[f"thigh_{s}"] = (Vector(hf), Vector(hf + (0, 0, 0.5 * rf)))
        J[f"shin_{s}"] = (Vector(hf + (0, 0, 0.5 * rf)), Vector(hf + (0, 0, 0.6 * rf)))
        J[f"foot_{s}"] = (Vector(hf + (0, 0, 0.6 * rf)), Vector(hf + (0, -0.1 * rf, 0.6 * rf)))
        J[f"upperarm_{s}"] = (Vector(hb), Vector(hb + (0, 0, 0.5 * rb)))
        front = Vector((sg * 0.25 * float(np.abs(cab[:, 0]).max()), y_nose, mid(0.55)))
        J[f"forearm_{s}"] = (Vector(hb), front)
        J[f"hand_{s}"] = (front, front + Vector((0, -0.04 * H, 0)))
        J["arm" + s] = (front + Vector((0, -0.04 * H, 0)), front + Vector((0, -0.07 * H, 0)))
    rest = body.astype(float)
    W["head"] = rest * smooth(mid(0.86), mid(0.92), z)
    W["chest"] = rest * smooth(mid(0.5), mid(0.6), z) - W["head"]
    W["hips"] = rest - W["head"] - W["chest"]
    say("VEHICLE", "wheels", ", ".join(f"{e}_{s} r {r:.2f}" for (e, s), (_, r) in hubs.items()), f"cab {c_lo:.2f}-{c_hi:.2f} m")
    return J, {k: np.clip(w, 0, 1) for k, w in W.items()}


def vehicle_pose(anim, t):
    """a vehicle's pose: the wheels roll (a whole turn per walk, two per run), the engine shakes it at rest, an attack lurches it at
    STRIKE, a cast rears its nose up, death tips it over"""
    import art_model_blender as amb
    s = math.sin(2 * math.pi * t)
    P = {"dz": 0.0, "floor": False}
    roll = {"walk": 360.0, "run": 720.0, "dash": 720.0}.get(anim, 0.0) * t
    if anim in ("attack", "attack2", "crit"):
        q = math.exp(-((t - amb.STRIKE) / 0.12) ** 2)
        P["hips"] = [("X", 7 * q)]
        roll = 25 * q
    elif anim in ("cast", "emote_cheer", "emote_taunt") or anim.startswith("cast_"):
        q = math.sin(math.pi * min(1.0, t * 1.15)) if anim == "cast" or anim.startswith("cast_") else abs(math.sin(2 * math.pi * t))
        P["root"] = [("X", -12 * q)]
        P["head"] = [("X", -6 * q)]
    elif anim == "death":
        q = min(1.0, t * 1.2)
        q = q * q * (3 - 2 * q)
        P["root"], P["floor"] = [("Y", 80 * q)], True
    elif anim in ("emote_wave", "emote_dance"):
        P["hips"] = [("Z", (8 if anim == "emote_wave" else 15) * math.sin(4 * math.pi * t))]
    elif anim in ("emote_laugh", "emote_joke"):
        P["hips"] = [("X", 2 * math.sin(16 * math.pi * t))]
        roll = 30 * math.sin(4 * math.pi * t)
    else:  # idle, recall, ride, swim: the engine running
        P["hips"] = [("X", 0.5 * math.sin(12 * math.pi * t))]
        P["dz"] = 0.002 * math.sin(24 * math.pi * t)
    if anim in ("walk", "run", "dash"):
        P["hips"] = [("X", 1.0 * math.sin(4 * math.pi * t))]
    for side in "RL":
        P[f"thigh_{side}"] = [("X", roll)]
        P[f"upperarm_{side}"] = [("X", roll)]
        P[f"forearm_{side}"] = [("X", -roll)]
    return P


def vehicle_clips(job):
    import art_model_blender as amb
    names = dict(amb.GLB_SECONDS)
    for c in job.get("clips", {}):
        names.setdefault(c, amb.GLB_SECONDS["cast"])
    return {a: (secs, lambda t, a=a: vehicle_pose(a, t)) for a, secs in names.items()}


def ours(job):
    """FIT rig "ours": a model this pipeline made (our skeleton and clips already) gets FIT "props": imported, the props joined on
    their bones (their colours in a strip under its atlas), exported again with all its clips, and its far model"""
    import numpy as np
    import art_model_blender as amb
    import glb_export
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.scene.render.fps = amb.GLB_FPS  # (the clips' keys stay on their frames: no clip gets shorter, a loop stays a loop)
    bpy.ops.import_scene.gltf(filepath=job["src"])
    arm = next(o for o in bpy.data.objects if o.type == "ARMATURE")
    ob = max((o for o in bpy.data.objects if o.type == "MESH"), key=lambda o: (o.parent == arm, len(o.data.vertices)))  # (not a bone shape)
    if arm.animation_data:
        arm.animation_data.action = None  # (every clip is on its own track; the rest pose)
    select([ob])
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    tris = amb.GLB_TRIS - PROP_TRIS * len(job["fit"].get("props", []))
    ob.data.calc_loop_triangles()
    if len(ob.data.loop_triangles) > tris:  # (room for the props; its vertex groups are carried)
        glb_export.thinned(ob, tris)
        select([ob])
        if ob.data.has_custom_normals:
            bpy.ops.mesh.customdata_custom_splitnormals_clear()
        for poly in ob.data.polygons:
            poly.use_smooth = True
    W = weights_of(ob)
    for g in list(ob.vertex_groups):
        ob.vertex_groups.remove(g)
    mw = arm.matrix_world
    J = {}  # (a .glb keeps no bone tails: a bone runs to its first child; the head to the top of the mesh it moves)
    for b in arm.data.bones:
        J[b.name] = (mw @ b.head_local, mw @ (b.children[0].head_local if b.children else b.tail_local))
    v = verts(ob)
    if "head" in J and "head" in W and (W["head"] > 0.5).any():
        J["head"] = (J["head"][0], J["head"][0].copy())
        J["head"][1].z = float(v[W["head"] > 0.5, 2].max())
    me = ob.data
    for extra in list(me.uv_layers)[1:]:
        me.uv_layers.remove(extra)
    me.uv_layers[0].name = "atlas"
    img = next(n for n in me.materials[0].node_tree.nodes if n.type == "TEX_IMAGE").image
    ob, W, img = add_props(ob, W, J, job, img)
    total = sum(W.values())
    for name, w in W.items():
        w = np.where(total > 0, w / np.maximum(total, 1e-9), 0)
        vg = ob.vertex_groups.new(name=name)
        for i in np.nonzero(w > 0.004)[0]:
            vg.add([int(i)], float(w[i]), "REPLACE")
    say("OURS", ", ".join(a.name for a in bpy.data.actions))
    glb_export.export(job["glb"], ob, arm)
    if job.get("lod"):
        img.scale(img.size[0] // 2, img.size[1] // 2)
        glb_export.export(job["lod"], glb_export.thinned(ob, amb.LOD_TRIS), arm)


# ---- our clips and the export (step 6)
def body_clips(job, robe):
    """every clip of a body as art_model_blender.glb_main makes them: GLB_SECONDS in the casting style job "style", then the
    champion's own (job "clips": cast_w … cast_y, idle, attack …) → name → (seconds, pose(t))"""
    import art_model_blender as amb
    style = job.get("style", "")
    clips = {anim: (secs, lambda t, a=anim: amb.narrowed(amb.body_pose(a, t, style, robe))) for anim, secs in amb.GLB_SECONDS.items()}
    for name, spec in job.get("clips", {}).items():
        secs = amb.POSE_SECONDS.get(spec, amb.GLB_SECONDS.get(name, amb.GLB_SECONDS["cast"]))
        if name in ("idle", "attack", "attack2", "crit"):
            secs = amb.GLB_SECONDS[name]  # (the game times these: a loop, a blow at STRIKE)
        clips[name] = (secs, lambda t, n=name, sp=spec: amb.narrowed(amb.clip_pose(n, sp, t, robe)))
    return clips


def rig_export(job, ob, bones, J, weigh, clips, lod_tris):
    """step 6: the finished mesh (one atlas, its "piece" attribute) → the armature (bones: name → parent; J: name → (head, tail)), skin
    weights (weigh(vertices, pieces) → bone → weight), one action per clip (name → (seconds, pose(t))), the .glb (job "glb") and the far
    model (job "lod") on `lod_tris` triangles — the second half of art_model_blender.rigged_glb (kept here: that file changes often)"""
    import numpy as np
    import art_model_blender as amb
    from mathutils import Matrix, Vector
    import glb_export
    sc = bpy.context.scene
    H = job["height"]
    arm_data = bpy.data.armatures.new("rig")
    arm = bpy.data.objects.new("rig", arm_data)
    sc.collection.objects.link(arm)
    glb_export.select([arm])
    bpy.ops.object.mode_set(mode="EDIT")
    for name in bones:
        b = arm_data.edit_bones.new(name)
        b.head, b.tail = Vector(J[name][0]), Vector(J[name][1])
        if (b.tail - b.head).length < 0.01:
            b.tail = b.head + Vector((0, 0, 0.05))
    for name, parent in bones.items():
        if parent:
            arm_data.edit_bones[name].parent = arm_data.edit_bones[parent]
    bpy.ops.object.mode_set(mode="OBJECT")
    vv = np.array([vt.co[:] for vt in ob.data.vertices])
    pc = np.empty(len(vv), np.int32)
    ob.data.attributes["piece"].data.foreach_get("value", pc)
    ob.data.attributes.remove(ob.data.attributes["piece"])
    for name, wt in weigh(vv, pc).items():
        vg = ob.vertex_groups.new(name=name)
        for i in np.nonzero(wt > 0.004)[0]:
            vg.add([int(i)], float(wt[i]), "REPLACE")
    ob.parent = arm
    ob.modifiers.new("rig", "ARMATURE").object = arm

    arm.animation_data_create()  # every animation one action, keyed every 1 / amb.GLB_FPS s (a loop ends on its first pose)
    sc.render.fps = amb.GLB_FPS
    rest = {b.name: b.matrix_local.to_3x3() for b in arm_data.bones}
    dg = bpy.context.evaluated_depsgraph_get()

    def set_pose(pose, lift):
        for pb in arm.pose.bones:
            pb.rotation_mode = "QUATERNION"
            r = Matrix.Identity(3)
            for axis, deg in pose.get(pb.name, []):
                r = r @ Matrix.Rotation(math.radians(deg), 3, axis)
            B = rest[pb.name]
            pb.rotation_quaternion = (B.inverted() @ r @ B).to_quaternion()
            pb.location = (0, 0, 0)
        arm.pose.bones["root"].location = rest["root"].inverted() @ Vector((0, 0, lift))
    keyed = {}
    for anim, (secs, pose_at) in clips.items():  # (every pose measured before the rig has any action or track: nothing but the pose moves it)
        n = max(2, round(secs * amb.GLB_FPS))
        poses = [pose_at(f / n) for f in range(n + 1)]
        lifts = []
        for pose in poses:
            lift = pose["dz"] * H
            if pose["floor"]:  # the lowest corner of the posed body onto the ground
                set_pose(pose, 0.0)
                dg.update()
                low = min(vt.co.z for vt in ob.evaluated_get(dg).to_mesh().vertices)
                ob.evaluated_get(dg).to_mesh_clear()
                lift = max(lift, -low) if pose["dz"] < 0 else lift - low
            lifts.append(lift)
        keyed[anim] = (poses, lifts)
        print(f"LIFT {anim} {min(lifts):+.3f} … {max(lifts):+.3f} m", flush=True)
    for anim, (poses, lifts) in keyed.items():
        act = bpy.data.actions.new(anim)
        arm.animation_data.action = act
        for f, (pose, lift) in enumerate(zip(poses, lifts)):
            set_pose(pose, lift)
            for pb in arm.pose.bones:
                pb.keyframe_insert("rotation_quaternion", frame=f)
            arm.pose.bones["root"].keyframe_insert("location", frame=f)
        track = arm.animation_data.nla_tracks.new()  # (stored on its own track, so every action is exported)
        track.name = anim
        track.strips.new(anim, 0, act)
        arm.animation_data.action = None
    for pb in arm.pose.bones:
        pb.rotation_quaternion, pb.location = (1, 0, 0, 0), (0, 0, 0)
    glb_export.export(job["glb"], ob, arm)
    if job.get("lod"):  # the far model: the same skeleton, skin and animations on fewer triangles, half the texture
        img = ob.data.materials[0].node_tree.nodes["Image Texture"].image
        img.scale(img.size[0] // 2, img.size[1] // 2)
        glb_export.export(job["lod"], glb_export.thinned(ob, lod_tris), arm)


# ---- a skin's pictures (--pictures)
GLOW = {"Fire": (1.0, 0.42, 0.12), "Water": (0.2, 0.5, 1.0), "Earth": (0.35, 0.72, 0.25), "Air": (1.0, 0.78, 0.3),
        "Lightning": (0.5, 0.65, 1.0), "None": (0.55, 0.5, 0.75)}


def pictures(job, ob, arm):
    """step 7 (--pictures): the skin's icon.png (256 × 256: the head, or the whole of a body that has no face to show — FIT "icon"
    "body") and splash.png (640 × 935: the whole body in a pose of its clip FIT "splash", else cast_y / cast) rendered from the new
    model before a glow of its element's colour: other players see a skin by its splash"""
    import numpy as np
    from mathutils import Vector
    import glb_export
    sc, fit = bpy.context.scene, job["fit"]
    sc.render.engine = "CYCLES"
    sc.cycles.samples, sc.cycles.use_denoising = 48, True
    glb_export.gpu(sc)
    sc.render.film_transparent = True
    sc.view_settings.view_transform = "Standard"
    sc.world = sc.world or bpy.data.worlds.new("w")
    sc.world.color = (0.08, 0.08, 0.09)
    glow = GLOW.get(job.get("style", "None"), GLOW["None"])
    for name, kind, energy, colour, rot in (("key", "SUN", 2.2, (1.0, 0.97, 0.92), (0.75, 0.0, -0.55)),
                                            ("fill", "SUN", 0.6, (0.85, 0.9, 1.0), (1.2, 0.0, 0.9)),
                                            ("rim", "SUN", 4.0, glow, (-1.1, 0.0, 2.8))):
        lt = bpy.data.objects.new(name, bpy.data.lights.new(name, kind))
        lt.data.energy, lt.data.color = energy, colour
        lt.rotation_euler = rot
        sc.collection.objects.link(lt)
    ad = arm.animation_data
    for tr in ad.nla_tracks:
        tr.mute = True
    clip = next((c for c in (fit.get("splash"), "cast_y", "cast") if c and c in bpy.data.actions), None)
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    sc.collection.objects.link(cam)
    sc.camera = cam
    dg = bpy.context.evaluated_depsgraph_get()

    def shoot(path, w, h, frame_of, aim, size, turn):
        ad.action = bpy.data.actions[frame_of[0]] if frame_of[0] else None
        sc.frame_set(frame_of[1])
        dg.update()
        sc.render.resolution_x, sc.render.resolution_y, sc.render.resolution_percentage = 2 * w, 2 * h, 100
        c, half = aim()
        fov = cam.data.angle  # (the sensor fits the longer side)
        d = half * size / math.tan(fov / 2)
        way = Vector((math.sin(math.radians(turn)), -math.cos(math.radians(turn)), 0.1)).normalized()
        cam.location = c + way * d
        cam.rotation_euler = (-way).to_track_quat("-Z", "Y").to_euler()
        sc.render.filepath = path
        bpy.ops.render.render(write_still=True)
        img = bpy.data.images.load(path)
        img.scale(w, h)
        px = np.empty(w * h * 4, np.float32)
        img.pixels.foreach_get(px)
        px = px.reshape(h, w, 4)
        yy, xx = np.mgrid[0:h, 0:w]
        r = np.hypot((xx - w / 2) / (0.62 * w), (yy - 0.55 * h) / (0.62 * h))
        bg = np.clip(1.05 - r, 0, 1)[..., None] ** 1.6 * np.array(glow) * 0.75 + 0.04
        a = px[..., 3:4]
        px[..., :3] = px[..., :3] * a + bg * (1 - a)
        px[..., 3] = 1.0
        img.pixels.foreach_set(px.ravel())
        img.filepath_raw, img.file_format = path, "PNG"
        img.save()
        say("PICTURE", path, f"{w}x{h}")

    def body_box():
        me = ob.evaluated_get(dg).to_mesh()
        v = np.array([ob.matrix_world @ x.co for x in me.vertices])
        ob.evaluated_get(dg).to_mesh_clear()
        lo, hi = v.min(axis=0), v.max(axis=0)
        return v, lo, hi

    def whole():
        _, lo, hi = body_box()
        return Vector((lo + hi) / 2), max(hi[2] - lo[2], max(hi[0] - lo[0], hi[1] - lo[1]) * 935 / 640) / 2

    def head():
        if fit.get("icon") == "body" or "head" not in arm.pose.bones:
            _, lo, hi = body_box()
            return Vector((lo + hi) / 2), 0.62 * max(hi - lo) / 1.75  # (the whole body fills the icon)
        pb = arm.pose.bones["head"]
        h0, h1 = arm.matrix_world @ pb.head, arm.matrix_world @ pb.tail
        return (h0 + h1) / 2 - Vector((0, 0, 0.45 * (h1 - h0).length)), max((h1 - h0).length, 0.12 * job["height"])
    n = int(bpy.data.actions[clip].frame_range[1]) if clip else 0
    shoot(os.path.join(job["pictures"], "splash.png"), 640, 935, (clip, int(0.5 * n)), whole, 1.12, 24)
    shoot(os.path.join(job["pictures"], "icon.png"), 256, 256, ("idle" if "idle" in bpy.data.actions else None, 0), head, 1.75, 14)


# ---- the whole job
def adopt(job):
    import numpy as np
    import art_model_blender as amb
    import glb_export
    global LOG
    fit, H = job["fit"], job["height"]
    LOG = os.path.join(job["work"], "adopt.log")
    os.makedirs(job["work"], exist_ok=True)
    open(LOG, "w").close()
    if job.get("child"):
        amb.NECK, amb.TORSO, amb.REACH = amb.CHILD_NECK, amb.CHILD_TORSO, amb.CHILD_REACH
    if fit.get("rig") == "ours":
        return ours(job)
    ob, bones, kind = load(job["src"], fit)
    bones = stand(ob, bones, H - (fit.get("hover", 0.3) if job["rig"] == "spirit" else 0.0), fit.get("turn", 0.0),
                  "feet" if job["rig"] == "human" else "box")
    os.makedirs(job["work"], exist_ok=True)
    tris = (amb.QUAD_TRIS if job["rig"] == "quad" else amb.GLB_TRIS) - PROP_TRIS * len(fit.get("props", []))
    ob.data.calc_loop_triangles()
    if len(ob.data.loop_triangles) > tris:
        glb_export.thinned(ob, tris)
        select([ob])
        if ob.data.has_custom_normals:
            bpy.ops.mesh.customdata_custom_splitnormals_clear()
        for p in ob.data.polygons:
            p.use_smooth = True
    img = atlas(ob, job, gltf_materials(job["src"]), fit.get("paint", {}), job.get("tex", 2048))
    Wsrc = weights_of(ob)
    for g in list(ob.vertex_groups):
        ob.vertex_groups.remove(g)
    if job["rig"] == "human":
        if kind:
            L = landmarks_from_rig(kind, bones)
            robe = fit.get("robe")
            if robe is None:
                try:  # (only its robe test: the joints come from the rig)
                    robe = landmarks_from_mesh(ob, H, job.get("child"))[1]
                except (ValueError, IndexError):
                    robe = False
            J = joints(L, ob, {}, H)
            W = map_weights(Wsrc, bones, kind, J)
            J = joints(L, ob, W, H)
        else:
            L, robe = landmarks_from_mesh(ob, H, job.get("child"))
            robe = fit.get("robe", robe)
            J = joints(L, ob, {}, H)
            W = mesh_weights(ob, J, H, robe)
        say("RIG", kind or "found in the mesh", "robe" if robe else "")
        if robe:
            W = skirt(ob, W, J, H)
        J = arms_down(ob, W, J, fit.get("arm_down", ARM_DOWN))
        clips, bone_list = body_clips(job, robe), amb.BONES
    elif job["rig"] == "quad":
        J, W, bone_list, six = quad_rig(ob, H, fit)
        clips = quad_clips(job, six)
    elif job["rig"] == "spirit":
        J, W = spirit_rig(ob, H, fit)
        clips, bone_list = spirit_clips(job), amb.BONES
    elif job["rig"] == "vehicle":
        J, W = vehicle_rig(ob, H, fit)
        clips, bone_list = vehicle_clips(job), amb.BONES
    else:
        raise SystemExit(f"no rig {job['rig']}")
    ob, W, img = add_props(ob, W, J, job, img)
    ob.data.attributes.new("piece", "INT", "POINT")
    total = sum(W.values())
    W = {b: np.where(total > 0, w / np.maximum(total, 1e-9), 0) for b, w in W.items()}
    rig_export(job, ob, bone_list, {k: (tuple(a), tuple(b)) for k, (a, b) in J.items()}, lambda vv, pc: W, clips,
                   amb.QUAD_LOD if job["rig"] == "quad" else amb.LOD_TRIS)
    if job.get("pictures"):
        pictures(job, ob, bpy.data.objects["rig"])


if __name__ == "__main__":
    if bpy is None:
        main()
    else:
        adopt(json.load(open(sys.argv[sys.argv.index("--") + 1])))
