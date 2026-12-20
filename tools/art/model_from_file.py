#!/usr/bin/env python3
"""Build a maker model from a picture or an existing 3D file."""
import argparse
from contextlib import ExitStack
import json
import math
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
    parser.add_argument("--method", choices=("auto", "loft", "relief"), help="picture reconstruction (default: auto)")
    parser.add_argument("--champion", type=Path, help="read height, proportions and animation choices from an existing .champ")
    parser.add_argument("--skin", help="use this skin's height from --champion")
    parser.add_argument("--lod", type=Path, help="also export a reduced .glb for pictures or rig transfers")
    parser.add_argument("--rig", type=Path, help="bind an upright static model to an animated project GLB")
    args = parser.parse_args()
    src, dest = args.source.resolve(), args.destination.absolute()
    picture = src.suffix.lower() in PICTURES
    if not src.is_file() or src.suffix.lower() not in PICTURES | MODELS:
        parser.error("source must be an existing picture or 3D file")
    lod = args.lod.absolute() if args.lod else None
    outputs = [dest, lod] if lod else [dest]
    for path in outputs:
        if path.suffix.lower() != ".glb" or path.exists() or path.is_symlink():
            parser.error(f"output must be a new .glb file: {path}")
    if lod and dest.resolve() == lod.resolve():
        parser.error("near and far models need different paths")
    if args.rig:
        if src.suffix.lower() not in MODELS:
            parser.error("--rig requires a static GLB, glTF, FBX or OBJ source")
        if not args.rig.is_file() or args.rig.suffix.lower() != ".glb" or args.rig.samefile(src):
            parser.error("--rig must be a separate existing GLB")
    if not picture and (args.side or args.back or args.method or args.champion):
        parser.error("--method, --side, --back and --champion require a front picture")
    if args.skin and not args.champion:
        parser.error("--skin requires --champion")
    if lod and not (picture or args.rig):
        parser.error("--lod requires a front picture or --rig")
    for option in ("side", "back"):
        view = getattr(args, option)
        if view and (not view.is_file() or view.suffix.lower() not in PICTURES):
            parser.error(f"--{option} must be an existing picture")

    sys.argv = sys.argv[:1]  # make_models reads its own arguments at import
    import art_models as am
    import make_models as mm

    body, style = {}, "None"
    if args.champion:
        if not args.champion.is_file() or args.champion.suffix.lower() != ".champ":
            parser.error("--champion requires an existing .champ file")
        kv = am.champ_keys(args.champion)
        try:
            bodies = am.model_keys([args.champion])
        except ValueError as error:
            parser.error(f"Invalid measurement in {args.champion}: {error}")
        if not bodies:
            parser.error("Missing champion name")
        base = next(iter(bodies))
        body = bodies.get(f"{base}__{args.skin}", bodies[base]) if args.skin else bodies[base]
        if body["quadruped"] or body["rig"] in {"serpent", "koi"}:
            parser.error("Use art_models.py with a side view for animal and long-body rigs")
        if not math.isfinite(body["height"]) or body["height"] <= 0:
            parser.error("The model height must be positive and finite")
        if kv.get("element") in {"Water", "Earth", "Fire", "Air"}:
            style = "Lightning" if kv["element"] == "Fire" and kv.get("sub") == "Lightning" else kv["element"]

    for path in outputs:
        path.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix=".model-", dir=dest.parent) as tmp:
        work = Path(tmp)
        stage, far = work / "model.glb", work / "model_lod.glb"
        blender = ["blender", "-b", "--factory-startup", "-noaudio", "--disable-autoexec", "--offline-mode",
                   "--python-exit-code", "1"]
        if picture:
            job = am.body_job(src, stage, work, back=args.back.resolve() if args.back else "",
                              side=args.side.resolve() if args.side else "", lod=far if lod else "", style=style, body=body)
            job["method"] = args.method or "auto"
            am.blender(job, dest.stem)
            method = (work / "method.txt").read_text(encoding="ascii").strip()
        elif args.rig:
            method = "rig"
            script = Path(__file__).with_name("rig_transfer.py").resolve()
            cmd = [*blender, "-P", str(script), "--", str(src), str(args.rig.resolve()), str(stage)]
            if lod:
                cmd.extend(["--lod", str(far)])
            mm.blender_glb(cmd, dest.stem)
        else:
            method = "import"
            mm.blender_glb([*blender, "--python-expr", STAND, "--", str(src), str(stage), str(am.HEIGHT)], dest.stem)
        check_glb(stage)
        if lod:
            check_glb(far)

        # Publish only complete builds. Never overwrite another conversion's
        # files. Roll back our own outputs if a later copy or close fails.
        with ExitStack() as rollback:
            for model, path in zip((stage, far), outputs):
                try:
                    try:
                        os.link(model, path)
                        rollback.callback(path.unlink, missing_ok=True)
                    except FileExistsError:
                        raise
                    except OSError:
                        # Different filesystems or removable drives without hard links.
                        with model.open("rb") as source, path.open("xb") as target:
                            rollback.callback(path.unlink, missing_ok=True)
                            shutil.copyfileobj(source, target)
                except OSError as error:
                    raise SystemExit(f"Could not publish {path}: {error.strerror}") from error
            rollback.pop_all()
    # Private maker scratch only. Release packs contain the GLBs alone.
    if dest.parent.parts[-3:] == ("resourcepacks", "_maker", "models3d"):
        try:
            with Path(str(dest) + ".method").open("x", encoding="ascii") as note:
                note.write(method + "\n")
        except OSError as error:
            print(f"Preview method unavailable: {error}", file=sys.stderr)
    print("DONE", method, flush=True)


if __name__ == "__main__":
    main()
