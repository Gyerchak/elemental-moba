#!/usr/bin/env python3
"""[U-667] 3D skins: one file per skin, resourcepacks/default/models3d/<champion>__<skin>.glb (two underscores; <skin> = the skin's folder
champions/<champion>/skins/<skin>/). A skin that only recolours the champion is its 3D model with the atlas recoloured the same way as its
pictures (tools/art/install_art.py: the "shadow" skin = a darker copy); the body, skeleton and clips stay those of <champion>.glb.
When the base has a reduced mesh, recolour both levels. Without a matching sibling
the renderer keeps the detailed outfit at all distances.

    python3 tools/art/skin_models.py [champion,champion]      (all champions with a skin folder and a model when none given)

No Blender: the .glb's PNG is swapped inside the file (its binary chunk rebuilt, every other view kept byte for byte).
"""
import json
import struct
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
PACK = ROOT / "resourcepacks" / "default"
MODELS3D = PACK / "models3d"
SKIN_LOOKS = {"shadow": ["-modulate", "55,70,90"]}  # skin → ImageMagick recolour of the atlas (the same as its pictures)


def read_glb(path):
    """→ the JSON document and the binary chunk"""
    b = path.read_bytes()
    n = struct.unpack_from("<I", b, 12)[0]
    doc = json.loads(b[20:20 + n])
    m = struct.unpack_from("<I", b, 20 + n)[0]
    return doc, b[28 + n:28 + n + m]


def write_glb(path, doc, views):
    """the document with its buffer views' bytes (in order) packed again, 4-byte aligned"""
    blob = bytearray()
    for i, data in enumerate(views):
        blob += b"\0" * (-len(blob) % 4)
        doc["bufferViews"][i]["byteOffset"] = len(blob)
        doc["bufferViews"][i]["byteLength"] = len(data)
        blob += data
    blob += b"\0" * (-len(blob) % 4)
    doc["buffers"] = [{"byteLength": len(blob)}]
    text = json.dumps(doc, separators=(",", ":")).encode()
    text += b" " * (-len(text) % 4)
    path.write_bytes(struct.pack("<III", 0x46546C67, 2, 28 + len(text) + len(blob)) + struct.pack("<II", len(text), 0x4E4F534A) + text
                     + struct.pack("<II", len(blob), 0x004E4942) + bytes(blob))


def reskin(src, dst, look):
    """src .glb → dst .glb with every image recoloured by `look` (ImageMagick arguments)"""
    doc, bin_ = read_glb(src)
    views = [bin_[v.get("byteOffset", 0):v.get("byteOffset", 0) + v["byteLength"]] for v in doc["bufferViews"]]
    for img in doc.get("images", []):
        png = subprocess.run(["magick", "png:-", *look, "png:-"], input=views[img["bufferView"]], capture_output=True, check=True).stdout
        views[img["bufferView"]] = png
    write_glb(dst, doc, views)
    print(f"GLB {dst} skin of {src.name}", flush=True)


def main():
    only = set(filter(None, (sys.argv[1] if len(sys.argv) > 1 else "").split(",")))
    for skin_dir in sorted((PACK / "champions").glob("*/skins/*")):
        cid, skin = skin_dir.parent.parent.name, skin_dir.name
        src = MODELS3D / f"{cid}.glb"
        if (only and cid not in only) or skin not in SKIN_LOOKS or not src.exists():
            continue
        reskin(src, MODELS3D / f"{cid}__{skin}.glb", SKIN_LOOKS[skin])
        far = MODELS3D / f"{cid}_lod.glb"
        if far.is_file():
            reskin(far, MODELS3D / f"{cid}__{skin}_lod.glb", SKIN_LOOKS[skin])


if __name__ == "__main__":
    main()
