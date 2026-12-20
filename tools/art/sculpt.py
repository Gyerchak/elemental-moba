#!/usr/bin/env python3
"""Optional offline sculpt from aligned, transparent full-body reference views.

Run inside a local TRELLIS-image-large environment. A saved static GLB can
also be reprojected on the CPU without loading a neural network. Inspect the
sculpt before binding it with model_from_file.py --rig.
"""
import argparse
from io import BytesIO
import os
from pathlib import Path
import sys
import tempfile
from unittest.mock import patch


def reconstruct(args, images, path):
    # Keep the optional research stack out of both the game and Blender.
    os.environ.update(HF_HUB_OFFLINE="1", TRANSFORMERS_OFFLINE="1")
    os.environ.setdefault("SPCONV_ALGO", "native")
    os.environ.setdefault("ATTN_BACKEND", "xformers")
    if args.trellis:
        sys.path.insert(0, str(args.trellis.resolve()))
    import torch
    from trellis.pipelines import TrellisImageTo3DPipeline as Pipeline
    from trellis.utils import postprocessing_utils

    if not torch.cuda.is_available():
        raise SystemExit("Local sculpting requires CUDA. Use --mesh for CPU projection.")
    if torch.cuda.mem_get_info()[0] < 7 * 1024**3:
        raise SystemExit("Less than 7 GiB of free GPU memory. Close other GPU jobs before reconstructing.")
    hub = torch.hub.load

    def local_encoder(repo, name, **kwargs):
        if repo != "facebookresearch/dinov2":
            raise ValueError(f"Unexpected image encoder {repo}")
        model = hub(str(args.dino.resolve()), name, source="local", pretrained=False)
        model.load_state_dict(torch.load(args.encoder, map_location="cpu", weights_only=True))
        return model

    with patch.object(torch.hub, "load", local_encoder):
        pipe = Pipeline.from_pretrained(str(args.weights.resolve()))
    pipe.cpu()

    # Keep just the current stage on the GPU. Offload the previous weights
    # first so the two largest stages never overlap in video memory.
    def stage(method, *active):
        original = getattr(pipe, method)

        def run(*a, **kw):
            for key, model in pipe.models.items():
                if key not in active:
                    model.cpu()
            torch.cuda.empty_cache()
            for key in active:
                pipe.models[key].cuda()
            return original(*a, **kw)

        setattr(pipe, method, run)

    stage("get_cond", "image_cond_model")
    stage("sample_sparse_structure", "sparse_structure_flow_model", "sparse_structure_decoder")
    stage("sample_slat", "slat_flow_model")
    stage("decode_slat", "slat_decoder_gs", "slat_decoder_mesh")
    sample = pipe.run if len(images) == 1 else pipe.run_multi_image
    with patch.object(Pipeline, "device", property(lambda self: torch.device("cuda"))), torch.no_grad():
        result = sample(images[0] if len(images) == 1 else images, seed=args.seed,
                        sparse_structure_sampler_params={"steps": 12, "cfg_strength": 7.5},
                        slat_sampler_params={"steps": 12, "cfg_strength": 3},
                        formats=["gaussian", "mesh"])
    pipe.cpu()
    torch.cuda.empty_cache()
    glb = postprocessing_utils.to_glb(result["gaussian"][0], result["mesh"][0],
                                       simplify=.88, texture_size=1024, verbose=False)
    glb.export(str(path))
    print(f"Peak allocated GPU memory: {torch.cuda.max_memory_allocated() / 1024**3:.2f} GiB")


def portrait(mesh, front, output, fraction):
    """Reproject the head of the original front view onto the sculpt's UV islands."""
    import cv2
    import numpy as np
    from PIL import Image
    from animal_finish import surface_pixels
    from check_rig import stream
    from skin_models import read_glb, write_glb

    doc, blob = read_glb(mesh)
    if (len(doc["meshes"]) != 1 or len(doc["meshes"][0]["primitives"]) != 1 or
            len(doc.get("images", [])) != 1 or doc.get("skins")):
        raise ValueError("Expected one static, front-facing scan with a single embedded PNG")
    image = doc["images"][0]
    if image.get("mimeType") != "image/png" or "bufferView" not in image:
        raise ValueError("Expected an embedded PNG atlas")
    views = [blob[v.get("byteOffset", 0):][:v["byteLength"]] for v in doc["bufferViews"]]
    atlas = Image.open(BytesIO(views[image["bufferView"]])).convert("RGBA")
    if atlas.width != atlas.height:
        raise ValueError("The scan requires a square atlas")
    size = max(2048, atlas.width)
    atlas = np.array(atlas.resize((size, size), Image.Resampling.LANCZOS))
    primitive = doc["meshes"][0]["primitives"][0]
    attrs = primitive["attributes"]
    pos = stream(doc, blob, attrs["POSITION"])
    uv = stream(doc, blob, attrs["TEXCOORD_0"])
    faces = stream(doc, blob, primitive["indices"]).reshape(-1, 3)
    a, b, c = pos[faces].transpose(1, 0, 2)
    # Weld only for the normal estimate. A scan often carries UVs but no
    # normals. Otherwise Blender splits every triangle into three vertices.
    vertices, weld = np.unique(pos, axis=0, return_inverse=True)
    weld = weld.ravel()
    normals = np.zeros_like(vertices)
    area = np.cross(b - a, c - a)
    for corner in faces.T:
        np.add.at(normals, weld[corner], area)
    normals /= np.maximum(1e-8, np.linalg.norm(normals, axis=1, keepdims=True))
    normals = normals[weld]
    if "NORMAL" not in attrs:
        attrs["NORMAL"] = len(doc["accessors"])
        doc["accessors"].append(dict(bufferView=len(views), componentType=5126, count=len(pos), type="VEC3"))
        doc["bufferViews"].append({"buffer": 0, "target": 34962})
        views.append(normals.astype("<f4").tobytes())
    height = np.ptp(pos[:, 1])
    if height <= 0:
        raise ValueError("Empty scan")
    centre = (pos.min(0) + pos.max(0)) / 2
    # The source is in the image plane. Attenuate oblique surfaces to keep
    # cap, ears and rear hair from acquiring a second pair of eyes.
    down = (pos[:, 1].max() - pos[:, 1]) / height
    points = np.column_stack(((pos[:, 0] - centre[0]) / height, down,
                              (pos[:, 2] - centre[2]) / height, normals[:, 2]))
    x0, top, x1, bottom = front.getbbox()
    pixels = np.asarray(front)
    selected = faces[down[faces].min(1) < fraction]
    painted = 0
    for rows, cols, (x, y, z, nz) in surface_pixels(uv, points, selected, size):
        if not len(rows):
            continue
        u = ((x0 + x1) / 2 + x * (bottom - top)).astype("float32")
        v = (top + y * (bottom - top)).astype("float32")
        # OpenCV limits each side of a remap to a signed 16-bit dimension.
        sample = np.concatenate([cv2.remap(pixels, u[i:i+16384, None], v[i:i+16384, None],
                                           cv2.INTER_LINEAR)[:, 0] for i in range(0, len(u), 16384)])
        opacity = np.clip((nz - .12) / .48, 0, 1) * np.clip((fraction - y) / .025, 0, 1)
        opacity *= np.clip((z + .005) / .04, 0, 1) * (sample[:, 3] / 255)
        painted += int((opacity > .5).sum())
        original = atlas[rows, cols, :3]
        atlas[rows, cols, :3] = np.rint(original * (1 - opacity[:, None]) + sample[:, :3] * opacity[:, None])
    if not painted:
        raise ValueError("No visible face. Check that the input faces +Z.")
    png = BytesIO()
    Image.fromarray(atlas).save(png, "PNG")
    views[image["bufferView"]] = png.getvalue()
    write_glb(output, doc, views)
    print(f"Reprojected {painted} front-facing texels")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("front", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--side", type=Path)
    parser.add_argument("--back", type=Path)
    parser.add_argument("--seed", type=int, default=10)
    parser.add_argument("--portrait", type=float, help="restore the face within the top fraction of the full height, e.g. 0.18")
    parser.add_argument("--mesh", type=Path, help="reuse a raw upright GLB instead of reconstructing")
    parser.add_argument("--trellis", type=Path, help="local TRELLIS source directory if outside PYTHONPATH")
    parser.add_argument("--weights", type=Path, help="local model directory with pipeline.json")
    parser.add_argument("--dino", type=Path, help="local DINOv2 checkout with hubconf.py")
    parser.add_argument("--encoder", type=Path, help="DINOv2 encoder weights file")
    args = parser.parse_args()
    if args.output.suffix.lower() != ".glb" or args.output.exists() or args.output.is_symlink():
        parser.error("Choose a new .glb output path")
    if args.portrait is not None and not 0 < args.portrait <= .5:
        parser.error("Use a positive head fraction up to 0.5")
    if args.mesh:
        if not args.portrait or args.side or args.back or not args.mesh.is_file():
            parser.error("--mesh requires an existing scan and --portrait, with just the front view")
    elif not (args.weights and (args.weights / "pipeline.json").is_file() and args.dino and
              (args.dino / "hubconf.py").is_file() and args.encoder and args.encoder.is_file()):
        parser.error("Provide local --weights, --dino and --encoder paths")

    from PIL import Image
    import shutil
    images = []
    for view in (args.front, args.side, args.back):
        if view:
            with Image.open(view) as original:
                image = original.convert("RGBA")
            if not image.getbbox() or image.getextrema()[3][0] != 0:
                parser.error(f"{view}: supply a cutout on transparent pixels")
            images.append(image)
    args.output.parent.mkdir(exist_ok=True, parents=True)
    with tempfile.TemporaryDirectory(dir=args.output.parent) as tmp:
        raw = args.mesh or Path(tmp) / "raw.glb"
        if not args.mesh:
            reconstruct(args, images, raw)
        result = raw
        if args.portrait:
            result = Path(tmp) / "restored.glb"
            portrait(raw, images[0], result, args.portrait)
        with result.open("rb") as src, args.output.open("xb") as dst:
            shutil.copyfileobj(src, dst)
    print("GLB", args.output)


if __name__ == "__main__":
    main()
