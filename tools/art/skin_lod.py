#!/usr/bin/env python3
"""[avl-art6] A skin's far model from its model: resourcepacks/<pack>/models3d/<id>__<skin>.glb → <id>__<skin>_lod.glb, the
pipeline's far model (art_model_blender.rigged_glb's last step): the same skeleton, skin weights and animations on fewer triangles,
half the texture. The game draws a skin far away by ITS OWN far model (src/client/world3d.cpp lod3d: the same number of joints and
every clip by name), else the full model.

    python3 tools/art/skin_lod.py <id__skin>[,<id__skin>…] [--force]

For a model of ours a new bake makes both (tools/art/art_models.py); this is for the models that came another way (a fan-made model
adopted as a skin, tools/art/adopt_fan_model.py) or were renamed into a skin (the "classic" skins: their old far model is the right
one). An existing far model is kept (--force: made again). EM_LOCK=<file>: Blender waits for the shared test lock. Inside Blender
(blender -b --factory-startup -P skin_lod.py -- job.json): the .glb imported, its mesh thinned to `tris`, its picture halved, its
animations put back as the armature's tracks in the file's order, exported by glb_export.export; then the two files compared.
"""
import json
import os
import struct
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(HERE))
try:
    import bpy  # (inside Blender)
except ImportError:
    bpy = None
LOD_TRIS, QUAD_LOD = 4000, 3000  # (art_model_blender: a two-legged body's far model, an animal's)
LOOPS = ("idle", "walk", "run", "swim", "ride")  # (the clips that loop: the game's asset check wants their end on their start)


def fcurves(act):
    """an action's curves (Blender 5: in its layers' channel bags)"""
    if hasattr(act, "fcurves"):
        return list(act.fcurves)
    return [fc for layer in act.layers for strip in layer.strips for bag in strip.channelbags for fc in bag.fcurves]


def gltf_json(path):
    """a .glb's JSON chunk"""
    data = Path(path).read_bytes()
    n = struct.unpack_from("<I", data, 12)[0]
    return json.loads(data[20:20 + n])


def facts(path):
    """(the number of joints, the animation names, the triangles) of a .glb"""
    js = gltf_json(path)
    joints = len(js["skins"][0]["joints"]) if js.get("skins") else 0
    tris = sum(js["accessors"][p["indices"]]["count"] // 3 for m in js.get("meshes", []) for p in m["primitives"] if "indices" in p)
    return joints, [a.get("name", "") for a in js.get("animations", [])], tris


def inside(job):
    """in Blender: import → thin → halve the picture → the tracks → export"""
    import glb_export
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.scene.render.fps = 30  # (the pipeline's keys, art_model_blender.GLB_FPS: at 24 they fell between the frames and
    bpy.ops.import_scene.gltf(filepath=job["glb"])  # every clip lost its last moment: the Vaatu's walk did not loop)
    sc = bpy.context.scene
    arm = next(o for o in sc.objects if o.type == "ARMATURE")
    meshes = [o for o in sc.objects if o.type == "MESH"]
    glb_export.select(meshes, meshes[0])
    if len(meshes) > 1:
        bpy.ops.object.join()
    ob = bpy.context.view_layer.objects.active
    for mat in ob.data.materials:  # (the one picture: half its size, like rigged_glb's far model)
        for node in mat.node_tree.nodes if mat and mat.use_nodes else []:
            if node.type == "TEX_IMAGE" and node.image and node.image.size[0] > 256:
                node.image.scale(node.image.size[0] // 2, node.image.size[1] // 2)
    ad = arm.animation_data or arm.animation_data_create()
    for tr in list(ad.nla_tracks):
        ad.nla_tracks.remove(tr)
    ad.action = None
    for name in job["anims"]:  # (every animation on its own track, in the file's order: each is exported)
        act = bpy.data.actions.get(name)
        if act is None:
            print(f"SKIN_LOD missing action {name}", flush=True)
            continue
        if name.removeprefix("form_") in LOOPS:  # (a loop ends on its first pose: the import moved the fan-made Vaatu's walk 1 % off)
            fcs = fcurves(act)
            for fc in fcs:
                kp = fc.keyframe_points
                if len(kp) > 1:
                    kp[-1].co[1] = kp[0].co[1]
                    fc.update()
        tr = ad.nla_tracks.new()
        tr.name = name
        tr.strips.new(name, 0, act)
    glb_export.export(job["lod"], glb_export.thinned(ob, job["tris"]), arm)


def find(cid):
    """the pack model <id>.glb"""
    for f in sorted(ROOT.glob(f"resourcepacks/*/models3d/{cid}.glb")):
        return f
    return None


def main():
    ids = [x for x in (sys.argv[1] if len(sys.argv) > 1 else "").split(",") if x]
    force = "--force" in sys.argv
    work = Path(os.environ.get("OCC_BOX_SCRATCH", "/tmp/em-models")) / "models" / "skin_lod"
    work.mkdir(parents=True, exist_ok=True)
    bad = 0
    for cid in ids:
        glb = find(cid)
        if glb is None:
            print(f"{cid}: no model")
            bad += 1
            continue
        lod = glb.with_name(f"{cid}_lod.glb")
        if lod.exists() and not force:
            print(f"{cid}: its far model is there ({lod.relative_to(ROOT)})")
            continue
        joints, anims, tris = facts(glb)
        want = QUAD_LOD if tris <= 13000 and "front_upper_R" in json.dumps(gltf_json(glb).get("nodes", [])) else LOD_TRIS
        job = work / f"{cid}.json"
        job.write_text(json.dumps({"glb": str(glb), "lod": str(lod), "anims": anims, "tris": want}))
        cmd = ["blender", "-b", "--factory-startup", "-P", str(Path(__file__).resolve()), "--", str(job)]
        if os.environ.get("EM_LOCK"):
            cmd = ["flock", os.environ["EM_LOCK"], *cmd]
        run = subprocess.run(cmd, capture_output=True, text=True)
        print("\n".join(ln for ln in run.stdout.splitlines() if ln.startswith(("GLB ", "SKIN_LOD"))))
        if not lod.exists():
            print(f"{cid}: FAILED\n{run.stderr[-2000:]}")
            bad += 1
            continue
        lj, la, lt = facts(lod)
        ok = lj == joints and set(anims) <= set(la)
        print(f"{cid}: {tris} → {lt} triangles, joints {joints} / {lj}, clips {len(anims)} / {len(la)}: {'ok' if ok else 'DIFFERENT'}")
        bad += not ok
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    if bpy is not None and "--" in sys.argv:
        inside(json.load(open(sys.argv[sys.argv.index("--") + 1])))
    else:
        main()
