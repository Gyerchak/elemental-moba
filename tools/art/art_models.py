#!/usr/bin/env python3
"""[U-504] Every champion's full-body art (art/raw/champion_front/<id>.png) → its ORIGINAL model sheet in models_hd/<id>.

    EM_GPU=1 python3 tools/art/art_models.py [id,id,…]     (a stopped run continues: finished champions are skipped)

The model is built from the picture (tools/art/art_model_blender.py): silhouette inflated into a body, the art as texture,
soft joints for real poses. 192 px frames, 34 frames per direction, wrapped to 4032 × 3072 (fits every GPU).

[U-647] EM_LOBBY=1: the champion select's big view instead → models_lobby/<id>: only the front, idle / cast / attack with more
frames, a tight frame with LOBBY_PX_PER_M pixels per metre (the frame is as big as the model needs: crisp when drawn big).

[U-667] EM_GLB=1: the real 3D model instead → resourcepacks/default/models3d/<id>.glb + <id>_lod.glb (art_model_blender.py glb_main:
depth and paint from the back / side pictures of tools/art/views_art.py, a skeleton with hands and feet, the animations as actions) for
every champion, monster (mob_front), minion (plain and of each nation: minion_front) and companion (animals from their side picture). EM_ART=<folder> = where art/ lies (a worktree without the
raw pictures reads the main copy's); EM_LOCK=<file> = each Blender run waits for the shared test lock.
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


GLB_GRID = 150  # [U-667] the silhouette grid of a .glb body (thinned to art_model_blender.GLB_TRIS afterwards)
# [U-667] the bodies made from art: front pictures (art/raw/<folder>) and their back / side pictures (tools/art/views_art.py);
# the minions also as one body per nation (minion_front: minion_<type>_fire / _earth; minion_<type> = the plain one)
GLB_SOURCES = (("champion_front", "champion"), ("mob_front", "mob"), ("minion_front", "minion"))
LOCAL_ONLY = {"aatrox", "taliyah"}  # (other games' champions: never made into files that git keeps)
# [U-667] the companions (animals, art_model_blender.quad_main): their side picture art/raw/companion_side/<id>.png (+ companion_front,
# companion_back; tools/art/views_art.py companions) and their height to the top of the head (metres)
COMPANION_HEIGHT = {"companion_sky_bison": 2.4, "companion_polar_bear_dog": 1.5, "companion_monkey_cat": 0.7, "companion_shirshu": 1.4,
                    "companion_badgermole": 1.3, "companion_rhino_lizard": 1.4, "companion_running_lizard": 1.2, "companion_deer_cat": 1.4,
                    "companion_dragon": 2.0}


def main_glb(only):
    """[U-667] one .glb (+ the far model <id>_lod.glb) per picture (all when `only` is empty); EM_LOCK = the shared test lock"""
    import recast
    styles = recast.styles()  # [U-558] the element's casting style (a firebender with lightning: Lightning)
    raw = Path(os.environ.get("EM_ART", ROOT / "art")) / "raw"
    for folder, pre in GLB_SOURCES:
        for pic in sorted((raw / folder).glob("*.png")):
            cid = pic.stem
            if (only and cid not in only) or cid in LOCAL_ONLY:
                continue
            work = mm.WORK / "glb" / cid
            work.mkdir(parents=True, exist_ok=True)
            job = {"picture": str(pic), "back": str(raw / f"{pre}_back" / pic.name), "side": str(raw / f"{pre}_side" / pic.name),
                   "glb": str(mm.MODELS3D / f"{cid}.glb"), "lod": str(mm.MODELS3D / f"{cid}_lod.glb"), "work": str(work),
                   "height": HEIGHT, "grid": GLB_GRID, "style": styles.get(cid, "None"), "tex": 2048}
            (work / "job.json").write_text(json.dumps(job))
            mm.blender_glb(["blender", "-b", "--factory-startup", "-P", str(ROOT / "tools/art/art_model_blender.py"), "--", str(work / "job.json")], cid)
    for pic in sorted((raw / "companion_side").glob("*.png")):  # [U-667] the animals
        cid = pic.stem
        if (only and cid not in only) or cid not in COMPANION_HEIGHT:
            continue
        work = mm.WORK / "glb" / cid
        work.mkdir(parents=True, exist_ok=True)
        job = {"kind": "quad", "picture": str(pic), "front": str(raw / "companion_front" / pic.name), "back": str(raw / "companion_back" / pic.name),
               "glb": str(mm.MODELS3D / f"{cid}.glb"), "lod": str(mm.MODELS3D / f"{cid}_lod.glb"), "work": str(work),
               "height": COMPANION_HEIGHT[cid], "grid": 160, "tex": 2048}
        (work / "job.json").write_text(json.dumps(job))
        mm.blender_glb(["blender", "-b", "--factory-startup", "-P", str(ROOT / "tools/art/art_model_blender.py"), "--", str(work / "job.json")], cid)


def main():
    only = set(filter(None, (sys.argv[1] if len(sys.argv) > 1 else "").split(",")))
    if os.environ.get("EM_GLB"):
        main_glb(only)
        return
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
