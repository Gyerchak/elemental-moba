#!/usr/bin/env python3
"""[U-504][U-667] The bodies made from art → real 3D models: resourcepacks/default/models3d/<id>.glb + <id>_lod.glb (the far model).

    EM_GPU=1 python3 tools/art/art_models.py [id,id,…]     (all when no ids are given)
    EM_MODELS3D=resourcepacks/<pack>/models3d …              [U-719] a pack's champions: their models into the pack

Every champion (art/raw/champion_front), monster (mob_front) and minion (plain and of each nation: minion_front) from its front picture,
its back / side pictures (tools/art/views_art.py) and its element's casting style (tools/art/art_model_blender.py glb_main: depth and
paint from the pictures, a skeleton with hands and feet, the animations as actions); every companion (an animal) from its side
picture (quad_main). EM_ART=<folder> = where art/ lies (a worktree without the raw pictures reads the main copy's); EM_LOCK=<file> =
each Blender run waits for the shared test lock.
[avl-art6] model.rig = serpent / koi: a long body from its side picture alone (long_main: model.length, model.hover, model.extras
wings); model.rig = rigid: a machine whose parts move whole; art/raw/companion_side/<id>_form.png: an animal's second look in its
form (form_ clips, Hei Bai's rage); tools/art/avatar_b6.NO_MODEL_B6: pictures only, never a model of ours (Appa: the fan model).
"""
import json
import os
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import make_models as mm  # noqa: E402  [U-667] (the work folder, MODELS3D, blender_glb)

ROOT = Path(__file__).resolve().parents[2]
HEIGHT = 1.9  # (a body made from a picture: its height in metres)
GLB_GRID = 150  # [U-667] the silhouette grid of a .glb body (thinned to art_model_blender.GLB_TRIS afterwards)
# [U-667] the bodies made from art: front pictures (art/raw/<folder>) and their back / side pictures (tools/art/views_art.py);
# the minions also as one body per nation (minion_front: minion_<type>_fire / _earth; minion_<type> = the plain one)
GLB_SOURCES = (("champion_front", "champion"), ("mob_front", "mob"), ("minion_front", "minion"))
# [U-667] the companions (animals, art_model_blender.quad_main): their side picture art/raw/companion_side/<id>.png (+ companion_front,
# companion_back; tools/art/views_art.py companions) and their height to the top of the head (metres)
COMPANION_HEIGHT = {"companion_sky_bison": 2.4, "companion_polar_bear_dog": 1.5, "companion_monkey_cat": 0.7, "companion_shirshu": 1.4,
                    "companion_badgermole": 1.3, "companion_rhino_lizard": 1.4, "companion_running_lizard": 1.2, "companion_deer_cat": 1.4,
                    "companion_dragon": 2.0}
# [avl-art] a pack's summon look baked from a companion's pictures (the same animal): look → (companion, pack); June's shirshu Nyla
# (without it the game borrows a two-legged beast)
PACK_LOOKS = {"shirshu": ("companion_shirshu", "avatar_legends")}


def champ_files():
    """[U-709] the own champions' files and [U-719] the ones packs carry (resourcepacks/<pack>/champions_data)"""
    return sorted((ROOT / "custom_champions").glob("*.champ")) + sorted(ROOT.glob("resourcepacks/*/champions_data/*.champ"))


def champ_keys(f):
    """a .champ file's key = value lines (comments dropped)"""
    return {k.strip(): v.split(" #")[0].strip() for k, v in (ln.split("=", 1) for ln in f.read_text(errors="replace").splitlines()
                                                         if "=" in ln and not ln.lstrip().startswith("#"))}


def model_keys(files=None):
    """[U-719] the body keys of the own / pack champions' files (the game reads none of them): model.height = 1.42 (metres),
    model.body = child (a child's proportions: a bigger head, a shorter torso and legs), model.clips = cast_w:Air cast_t:meditate
    idle:bounce attack:throw … (a clip by a casting style — Water Earth Fire Air Lightning None — or by a pose of
    art_model_blender.POSES; idle:<variant> and attack:<pose> replace the usual ones); a skin's body (<id>__<skin>) is its
    champion's, model.height.<skin> = 1.85 its own height"""
    out = {}
    for f in champ_files() if files is None else files:
        kv = champ_keys(f)
        if kv.get("name"):
            cid = "".join("_" if c in " -" else c.lower() for c in kv["name"] if c != "'")
            out[cid] = {"height": float(kv.get("model.height", HEIGHT)), "child": kv.get("model.body") == "child",
                        "quadruped": kv.get("model.body") == "quadruped",  # [avl-art] an animal: the four-legged rig (quad_main)
                        "clips": dict(c.split(":", 1) for c in kv.get("model.clips", "").split() if ":" in c),
                        # [avl-art6] model.rig = serpent / koi (a long body: long_main; model.length, model.hover, model.extras wings),
                        # rigid (a machine: every part moves whole)
                        "rig": kv.get("model.rig", ""), "length": float(kv.get("model.length", 0) or 0),
                        "hover": float(kv.get("model.hover", 0) or 0), "wings": "wings" in kv.get("model.extras", "").split(),
                        # [avl-polish] model.legs = 6: six legs (a middle pair); model.form_legs = 6: the form's (Hei Bai's rage monster)
                        "six": kv.get("model.legs") == "6", "form_six": kv.get("model.form_legs") == "6"}
            for k, v in kv.items():  # [avl-art] a skin's own height
                if k.startswith("model.height."):
                    out[f"{cid}__{k.removeprefix('model.height.')}"] = out[cid] | {"height": float(v)}
    return out


def styles():
    """[U-558] each champion's casting style: its element (Water / Earth / Fire / Air, else None); a firebender with a lightning
    skill casts in the Lightning style"""
    out = {}
    dump = subprocess.run([str(ROOT / "build" / "dump_content")], capture_output=True, text=True, check=True).stdout
    champ = ""
    for line in dump.splitlines():
        f = line.split("\t")
        if f[0] == "champion":
            champ = f[1]
            out[champ] = f[2] if f[2] in ("Water", "Earth", "Fire", "Air") else "None"
        elif f[0] == "skill" and out.get(champ) == "Fire" and "lightning" in line.lower():
            out[champ] = "Lightning"
    for f in champ_files():  # [U-709] own champions ([U-719] and the packs'): their `element` (a firebender with sub = Lightning)
        kv = champ_keys(f)
        if kv.get("name") and kv.get("element") in ("Water", "Earth", "Fire", "Air"):
            cid = "".join("_" if c in " -" else c.lower() for c in kv["name"] if c != "'")
            out[cid] = "Lightning" if kv["element"] == "Fire" and kv.get("sub") == "Lightning" else kv["element"]
    return out


def body_job(picture, glb, work, back="", side="", lod="", style="None", body=None):
    """[U-667] the art_model_blender.py job of one body from its front picture (+ its back / side pictures when they exist) → glb
    (+ the far model lod); [U-719] body: the champion's model keys (model_keys: height, child, clips)"""
    body = body or {}
    return {"picture": str(picture), "back": str(back), "side": str(side), "glb": str(glb), "lod": str(lod), "work": str(work),
            "height": body.get("height", HEIGHT), "grid": GLB_GRID, "style": style, "tex": 2048, "child": body.get("child", False),
            "clips": body.get("clips", {}), "rigid": body.get("rig") == "rigid",
            "method": "relief" if body.get("rig") == "rigid" else "auto"}


def blender(job, what):
    """[U-667] one art_model_blender.py run (its job.json in the job's work folder)"""
    work = Path(job["work"])
    work.mkdir(parents=True, exist_ok=True)
    (work / "job.json").write_text(json.dumps(job))
    mm.blender_glb(["blender", "-b", "--factory-startup", "--offline-mode", "--disable-autoexec", "-noaudio",
                    "--python-exit-code", "1", "-P", str(ROOT / "tools/art/art_model_blender.py"), "--", str(work / "job.json")], what)


def main():
    from avatar_b6 import NO_MODEL_B6  # Only the offline roster build uses these exclusions.

    """[U-667] one .glb (+ the far model <id>_lod.glb) per picture (all when no ids are given)"""
    only = set(filter(None, (sys.argv[1] if len(sys.argv) > 1 else "").split(",")))
    sty, bodies = styles(), model_keys()
    raw = Path(os.environ.get("EM_ART", ROOT / "art")) / "raw"
    for folder, pre in GLB_SOURCES:
        for pic in sorted((raw / folder).glob("*.png")):
            cid = pic.stem
            if only and cid not in only:
                continue
            champ = cid.split("__")[0]  # [avl-art] a skin (<id>__<skin>) moves and casts like its champion
            blender(body_job(pic, mm.MODELS3D / f"{cid}.glb", mm.WORK / "glb" / cid, raw / f"{pre}_back" / pic.name, raw / f"{pre}_side" / pic.name,
                             mm.MODELS3D / f"{cid}_lod.glb", sty.get(cid, sty.get(champ, "None")), bodies.get(cid, bodies.get(champ))), cid)
    for pic in sorted((raw / "companion_side").glob("*.png")):  # the animals ([avl-art] and the four-legged champions: model.body = quadruped)
        cid = pic.stem
        b = bodies.get(cid) or {}
        if (only and cid not in only) or cid in NO_MODEL_B6:  # [avl-art6] (Appa: a fan-made model, not ours)
            continue
        if b.get("rig") in ("serpent", "koi"):  # [avl-art6] a long body (art_model_blender.long_main): its side picture alone
            blender({"kind": "long", "rig": b["rig"], "picture": str(pic), "glb": str(mm.MODELS3D / f"{cid}.glb"),
                     "lod": str(mm.MODELS3D / f"{cid}_lod.glb"), "work": str(mm.WORK / "glb" / cid), "height": b["height"],
                     "length": b["length"], "hover": b["hover"], "wings": b["wings"], "grid": 180, "tex": 2048}, cid)
            continue
        height = COMPANION_HEIGHT.get(cid) or b.get("quadruped") and b["height"]
        if not height:
            continue
        job = {"kind": "quad", "picture": str(pic), "front": str(raw / "companion_front" / pic.name), "back": str(raw / "companion_back" / pic.name),
               "glb": str(mm.MODELS3D / f"{cid}.glb"), "lod": str(mm.MODELS3D / f"{cid}_lod.glb"), "work": str(mm.WORK / "glb" / cid),
               "height": height, "grid": 160, "tex": 2048, "six": b.get("six", False)}
        if (raw / "companion_side" / f"{cid}_form.png").exists():  # [avl-art6] its second look in the form (Hei Bai's rage)
            job["form"] = {v: str(raw / f"companion_{v}" / f"{cid}_form.png") for v in ("front", "back")} | {
                "picture": str(raw / "companion_side" / f"{cid}_form.png"), "grid": 200 if b.get("form_six") else 160,
                "six": b.get("form_six", False)}  # (a six-legged side picture is a third longer)
        blender(job, cid)
    for look, (comp, pack) in PACK_LOOKS.items():  # [avl-art] into resourcepacks/<pack>/models3d
        pic = raw / "companion_side" / f"{comp}.png"
        if (only and look not in only) or not pic.exists():
            continue
        out = ROOT / "resourcepacks" / pack / "models3d"
        blender({"kind": "quad", "picture": str(pic), "front": str(raw / "companion_front" / pic.name), "back": str(raw / "companion_back" / pic.name),
                 "glb": str(out / f"{look}.glb"), "lod": str(out / f"{look}_lod.glb"), "work": str(mm.WORK / "glb" / look),
                 "height": COMPANION_HEIGHT[comp], "grid": 160, "tex": 2048}, look)


if __name__ == "__main__":
    main()
