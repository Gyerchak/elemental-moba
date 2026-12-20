#!/usr/bin/env python3
"""Build a maker model from a picture or an existing 3D file."""
import argparse
import json
import os
import shutil
import struct
import sys
import tempfile
from pathlib import Path


PICTURES = {".png", ".jpg", ".jpeg", ".webp", ".bmp"}
MODELS = {".glb", ".gltf", ".fbx", ".obj"}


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


def check_glb(path):
    """Blender may exit successfully after its Python script raises."""
    try:
        with path.open("rb") as stream:
            magic, version, total = struct.unpack("<4sII", stream.read(12))
            length, kind = struct.unpack("<I4s", stream.read(8))
            if magic != b"glTF" or version != 2 or total != path.stat().st_size or kind != b"JSON" or length > total - 20:
                raise ValueError
            doc = json.loads(stream.read(length))
            if not any(mesh.get("primitives") for mesh in doc.get("meshes", [])):
                raise ValueError
            size, chunk = struct.unpack("<I4s", stream.read(8))
            if chunk != b"BIN\0" or stream.tell() + size != total or doc["buffers"][0]["byteLength"] > size:
                raise ValueError
    except (OSError, AttributeError, IndexError, KeyError, TypeError, ValueError, struct.error) as error:
        raise SystemExit("Blender did not write a complete GLB model") from error


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path, help="front picture or a GLB, glTF, FBX or OBJ model")
    parser.add_argument("destination", type=Path, help="new .glb file to write")
    parser.add_argument("--side", type=Path, help="optional side picture facing left")
    parser.add_argument("--back", type=Path, help="optional back picture")
    args = parser.parse_args()
    src, dest = args.source.resolve(), args.destination.absolute()
    picture = src.suffix.lower() in PICTURES
    if not src.is_file() or src.suffix.lower() not in PICTURES | MODELS:
        parser.error("source must be an existing picture or 3D file")
    if dest.suffix.lower() != ".glb" or dest.exists() or dest.is_symlink():
        parser.error("destination must be a new .glb file")
    if not picture and (args.side or args.back):
        parser.error("--side and --back require a front picture")
    for option in ("side", "back"):
        view = getattr(args, option)
        if view and (not view.is_file() or view.suffix.lower() not in PICTURES):
            parser.error(f"--{option} must be an existing picture")

    sys.argv = sys.argv[:1]  # make_models reads its own arguments at import
    import art_models as am
    import make_models as mm

    dest.parent.mkdir(parents=True, exist_ok=True)
    # Stage in a new directory so an old file cannot count as success, and
    # publish on the same filesystem without replacing a concurrent output.
    with tempfile.TemporaryDirectory(prefix=".model-", dir=dest.parent) as tmp:
        work = Path(tmp)
        stage = work / dest.name
        if picture:
            am.blender(am.body_job(src, stage, work, back=args.back.resolve() if args.back else "",
                                   side=args.side.resolve() if args.side else ""), dest.stem)
        else:
            mm.blender_glb(["blender", "-b", "--factory-startup", "--python-exit-code", "1",
                            "--python-expr", STAND, "--", str(src), str(stage), str(am.HEIGHT)], dest.stem)
        check_glb(stage)
        try:
            try:
                os.link(stage, dest)
            except FileExistsError:
                raise
            except OSError:
                # A removable drive may not support hard links. Publish the
                # checked file exclusively. A concurrent builder still wins.
                with stage.open("rb") as source, dest.open("xb") as target:
                    shutil.copyfileobj(source, target)
        except OSError as error:
            raise SystemExit(f"Could not publish {dest}: {error.strerror}") from error
    print("DONE", flush=True)


if __name__ == "__main__":
    main()
