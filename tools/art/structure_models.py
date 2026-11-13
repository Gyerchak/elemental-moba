#!/usr/bin/env python3
"""[U-541][U-631] The buildings of the two nations: art/raw/structure_front/<turret|inhibitor|nexus|shop>_<fire|earth>.png -> models_hd/<same name> (Blender):
a solid body cut from the picture (art_model_blender.build_solid), rendered from the game camera in 8 directions.

    EM_GPU=1 python3 tools/art/structure_models.py [id,id] [--glb]

[U-592] EM_LOW=1: the low-detail fallback sheets models/<turret|inhibitor|nexus> (used when a pack has no models_hd/<kind>_<team>)
from the fire nation's pictures, the same solid 8-direction body at 2/3 of the pixels.
[U-637] Each building also gets model.glb (the same body, as big as the game shows it) for the turning cameras; --glb makes only those.
"""
import json
import os
import shutil
import subprocess
import sys
from pathlib import Path

os.environ["EM_HD"] = "1"
sys.path.insert(0, str(Path(__file__).resolve().parent))
saved, sys.argv = sys.argv, sys.argv[:1]
import make_models as mm  # noqa: E402
sys.argv = saved

ROOT = Path(__file__).resolve().parents[2]
# (width of the rendered picture, feet, height, frame size); DISPLAY: how wide the frame is shown in the game
DISPLAY = {"air": 17.0, "turret": 11.0, "inhibitor": 6.5, "nexus": 13.0, "shop": 6.0}
SIDES = {"air": 4, "turret": 8, "inhibitor": 8, "nexus": 4, "shop": 4}  # [U-631] the cut of the body: 8 ≈ round (towers, the round shrine), 4 = square
DEPTH = {"inhibitor": 0.5, "shop": 0.5}  # (its wide roof hid the crystal under it from the tilted camera; [U-659] a stall is less deep than wide)
SIZES = {"air": (8.0, 0.8, 6.2, 448), "turret": (6.0, 0.85, 4.9, 384), "inhibitor": (3.6, 0.8, 2.5, 320), "nexus": (8.0, 0.78, 5.6, 448), "shop": (6.0, 0.8, 6.0, 480)}
ANIMS = {"shop": {"idle": 1}}  # [U-659] the shop is never destroyed: no collapse frames
glb_only = "--glb" in sys.argv  # [U-637] only the 3D models (model.glb next to each sheet), no sheet rendering
args = [a for a in sys.argv[1:] if a != "--glb"]
only = set(filter(None, (args[0] if args else "").split(",")))
LOW = bool(os.environ.get("EM_LOW"))
if LOW:
    mm.PACK, mm.WORK = ROOT / "resourcepacks" / "default" / "models", mm.WORK / "low"
for pic in sorted((ROOT / "art" / "raw" / "structure_front").glob("*.png")):
    sid = pic.stem
    kind = sid.split("_")[0]
    if LOW:  # (one neutral fallback per kind)
        if not sid.endswith("_fire") or kind == "air":
            continue
        sid = kind
    if only and sid not in only:
        continue
    ortho, anchor, height, px = SIZES[kind]
    if LOW:
        px = px * 2 // 3 // 4 * 4
    frames = ANIMS.get(kind, {"idle": 1, "death": 5})
    work = mm.WORK / sid
    work.mkdir(parents=True, exist_ok=True)
    (work / "done").unlink(missing_ok=True)
    job = {"picture": str(pic), "out": str(work), "ortho": ortho, "px": px, "anchor": anchor, "height": height, "samples": 16,
           "frames": frames, "rigid": True, "sides": SIDES[kind], "depth": DEPTH.get(kind, 1.0), "fit": True,  # [U-631] a solid body, 8 directions
           "display_k": DISPLAY[kind] / ortho, "glb_only": glb_only}  # [U-637] (+ model.glb)
    (work / "job.json").write_text(json.dumps(job))
    subprocess.run(["blender", "-b", "--factory-startup", "-P", str(ROOT / "tools/art/art_model_blender.py"), "--", str(work / "job.json")],
                   check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    if glb_only:
        shutil.copy(work / "model.glb", mm.PACK / sid / "model.glb")
    else:
        mm.pack({"id": sid, "kind": "turret", "px": px, "ortho": DISPLAY[kind], "display_k": DISPLAY[kind] / ortho, "anchor": anchor, "dirs": 8, "anims": list(frames)})
    print("structure", sid, flush=True)
