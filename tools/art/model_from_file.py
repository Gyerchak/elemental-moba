#!/usr/bin/env python3
"""[U-510][U-667] A 3D model (.glb) from one file (the champion maker's button):

    python3 tools/art/model_from_file.py <picture.png | model.glb / .gltf / .fbx / .obj> <the .glb to write>

A full-body picture becomes a body with a skeleton and its animations (art_model_blender.py glb_main, the way art_models.py makes the
champions, here from the front picture alone); a 3D file is stood on the ground at a champion's height, the middle of its feet at the
origin, and written as .glb by Blender's glTF exporter (its own skeleton and animations come along). Prints DONE at the end; a
failure ends with an exit code above 0.
"""
import sys
from pathlib import Path

if len(sys.argv) < 3:
    raise SystemExit(__doc__)
src, dest = Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve()
sys.argv = sys.argv[:1]  # (make_models reads its own arguments)
sys.path.insert(0, str(Path(__file__).resolve().parent))
import art_models as am  # noqa: E402
import make_models as mm  # noqa: E402

# (run inside Blender) the file imported, stood on the ground: `height` metres tall, the middle of its feet at the origin; written as .glb
STAND = """
import sys
import bpy
from mathutils import Vector
src, dest, height = sys.argv[sys.argv.index("--") + 1:]
bpy.ops.wm.read_factory_settings(use_empty=True)
ext = src.lower().rsplit(".", 1)[-1]
if ext in ("glb", "gltf"):
    bpy.ops.import_scene.gltf(filepath=src)
elif ext == "fbx":
    bpy.ops.import_scene.fbx(filepath=src)
else:
    bpy.ops.wm.obj_import(filepath=src)
pts = [o.matrix_world @ Vector(c) for o in bpy.context.scene.objects if o.type == "MESH" for c in o.bound_box]
lo = Vector([min(p[i] for p in pts) for i in range(3)])
hi = Vector([max(p[i] for p in pts) for i in range(3)])
k, foot = float(height) / max(hi.z - lo.z, 1e-6), Vector(((lo.x + hi.x) / 2, (lo.y + hi.y) / 2, lo.z))
for o in bpy.context.scene.objects:
    if o.parent is None:
        o.location, o.scale = (o.location - foot) * k, o.scale * k
bpy.context.view_layer.update()
bpy.ops.export_scene.gltf(filepath=dest, export_format="GLB")
print("GLB", dest)
"""


def main():
    dest.parent.mkdir(parents=True, exist_ok=True)
    if src.suffix.lower() in (".png", ".jpg", ".jpeg", ".webp", ".bmp"):
        am.blender(am.body_job(src, dest, mm.WORK / "maker" / dest.stem), dest.stem)
    else:
        mm.blender_glb(["blender", "-b", "--factory-startup", "--python-expr", STAND, "--", str(src), str(dest), str(am.HEIGHT)], dest.stem)
    if not dest.exists():
        raise SystemExit("Blender did not write the model")
    print("DONE", flush=True)


if __name__ == "__main__":
    main()
