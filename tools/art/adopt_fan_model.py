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
 4. the skeleton (art_model_blender BONES, QUAD_BONES for an animal, FIT "rig" spirit / vehicle: a body of its own) from the file's own
    rig when it has one (RIGS: Mixamo, Rigify, Advanced Skeleton, 3ds Max Biped; its skin weights summed onto our bones), else found in
    the mesh standing in a T- or A-pose (weights: art_model_blender.skin_weights); arms held out wider than ARM_DOWN are turned down to
    it first (the rest pose our clips are made for)
 5. FIT "props" (other fan models: a glider, a sword, a crown) set on a bone, their colours in a strip under the atlas
 6. art_model_blender.rig_export: our clips, the .glb and the far model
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
FIT = {
    "aang": {"props": [GLIDER]},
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
    before = set(bpy.data.objects)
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
    for act in list(bpy.data.actions):  # (the file's own animations: only our clips go into the game model)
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
        return atlas(ob, job, gm, {"*": "b0b0b0"}, px)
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
    me.materials[0].node_tree.nodes["Image Texture"].image = out
    which = np.empty(len(me.vertices), np.int64)
    me.attributes["prop"].data.foreach_get("value", which)
    me.attributes.remove(me.attributes["prop"])
    W = {b: np.where(which == 0, np.resize(w, len(which)), 0.0) for b, w in W.items()}
    for i, spec in enumerate(props):
        W[spec["bone"]] = np.where(which == i + 1, 1.0, W.get(spec["bone"], np.zeros(len(which))))
    say("PROPS", ", ".join(s["src"] for s in props))
    return ob, W, out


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
        return Vector((lo + hi) / 2), max(hi[2] - lo[2], (hi[0] - lo[0]) * 935 / 640) / 2

    def head():
        if fit.get("icon") == "body" or "head" not in arm.pose.bones:
            _, lo, hi = body_box()
            return Vector((lo + hi) / 2), max(hi - lo) / 2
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
    ob, bones, kind = load(job["src"], fit)
    bones = stand(ob, bones, H, fit.get("turn", 0.0), "feet" if job["rig"] == "human" else "box")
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
        clips, bone_list = amb.body_clips(job, robe), amb.BONES
    else:
        raise SystemExit(f"rig {job['rig']} not made yet")
    ob, W, img = add_props(ob, W, J, job, img)
    ob.data.attributes.new("piece", "INT", "POINT")
    total = sum(W.values())
    W = {b: np.where(total > 0, w / np.maximum(total, 1e-9), 0) for b, w in W.items()}
    amb.rig_export(job, ob, bone_list, {k: (tuple(a), tuple(b)) for k, (a, b) in J.items()}, lambda vv, pc: W, clips, amb.LOD_TRIS)
    if job.get("pictures"):
        pictures(job, ob, bpy.data.objects["rig"])


if __name__ == "__main__":
    if bpy is None:
        main()
    else:
        adopt(json.load(open(sys.argv[sys.argv.index("--") + 1])))
