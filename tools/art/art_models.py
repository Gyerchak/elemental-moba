#!/usr/bin/env python3
"""[U-504] Every champion's full-body art (art/raw/champion_front/<id>.png) → its ORIGINAL model sheet in models_hd/<id>.

    EM_GPU=1 python3 tools/art/art_models.py [id,id,…]     (a stopped run continues: finished champions are skipped)

The model is built from the picture (tools/art/art_model_blender.py): silhouette inflated into a body, the art as texture,
soft joints for real poses. 192 px frames, 34 frames per direction, wrapped to 4032 × 3072 (fits every GPU).

[U-647] EM_LOBBY=1: the champion select's big view instead → models_lobby/<id>: only the front, idle / cast / attack with more
frames, a tight frame with LOBBY_PX_PER_M pixels per metre (the frame is as big as the model needs: crisp when drawn big).
"""
import json
import os
import subprocess
import sys
from pathlib import Path

os.environ["EM_HD"] = "1"
sys.path.insert(0, str(Path(__file__).resolve().parent))
saved, sys.argv = sys.argv, sys.argv[:1]  # (make_models reads argv[1] as its work folder: the id list is ours)
import make_models as mm  # noqa: E402  (pack(), the HD folders + frame counts)
sys.argv = saved

ROOT = Path(__file__).resolve().parents[2]
ORTHO, PX, ANCHOR, HEIGHT = 2.6, 192, 0.85, 1.9
LOBBY = bool(os.environ.get("EM_LOBBY"))
LOBBY_PX_PER_M = 240
if LOBBY:  # [U-647] (frame_fit grows the 1 m frame to the model's own size; the pixels grow with it)
    mm.PACK, mm.WORK = ROOT / "resourcepacks" / "default" / "models_lobby", mm.WORK.parent / "lobby"
    mm.FRAMES, mm.FPS = {"idle": 8, "cast": 8, "attack": 8}, {"idle": 8, "cast": 12, "attack": 16}
    ORTHO, PX = 1.0, LOBBY_PX_PER_M


def main():
    only = set(filter(None, (sys.argv[1] if len(sys.argv) > 1 else "").split(",")))
    pics = sorted((ROOT / "art" / "raw" / "champion_front").glob("*.png"))
    for n, pic in enumerate(pics):
        cid = pic.stem
        dst = mm.PACK / cid
        if (only and cid not in only) or (not only and (dst / ".from_art").exists()):
            continue
        work = mm.WORK / cid
        work.mkdir(parents=True, exist_ok=True)
        (work / "done").unlink(missing_ok=True)
        job = {"picture": str(pic), "out": str(work), "ortho": ORTHO, "px": PX, "anchor": ANCHOR, "height": HEIGHT, "samples": 16, "frames": mm.FRAMES, "fit": True}
        if LOBBY:
            job["dirs"] = 1  # the front only (the game's direction 2 of 8: render_views turns 1 direction to face the camera)
        (work / "job.json").write_text(json.dumps(job))
        subprocess.run(["blender", "-b", "--factory-startup", "-P", str(ROOT / "tools/art/art_model_blender.py"), "--", str(work / "job.json")],
                       check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        mm.pack({"id": cid, "kind": "humanoid", "px": PX, "ortho": ORTHO, "anchor": ANCHOR, "anims": list(mm.FRAMES) if LOBBY else mm.HUMAN, "dirs": 1 if LOBBY else 8})
        (dst / ".from_art").write_text("ok\n")
        print(f"[{n + 1}/{len(pics)}] {cid}", flush=True)


if __name__ == "__main__":
    main()
