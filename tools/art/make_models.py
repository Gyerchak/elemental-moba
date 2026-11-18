#!/usr/bin/env python3
"""[U-258][U-667] The placeholder units as real 3D models for the game: resourcepacks/default/models3d/<id>.glb (docs/RENDER3D.md
"Asset format").

    python3 tools/art/make_models.py [work dir]     (default work dir: $OCC_BOX_SCRATCH/models or /tmp/em-models)

1. builds the model list (champions from ./build/dump_content + own champions, minions, monsters, companions)
2. one Blender run per model (tools/art/blender_models.py): primitives, one bone per joint, the animations as actions → <id>.glb
   (tools/art/glb_export.py)

[U-667] A model whose .glb exists is kept (most units have a body made from art: tools/art/art_models.py); EM_ONLY=a,b = only
these, made again. EM_GPU=1 = bake on the graphics card; EM_LOCK=<file> = each Blender run waits for the shared test lock.
"""
import json
import os
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
MODELS3D = Path(os.environ.get("EM_MODELS3D", ROOT / "resourcepacks" / "default" / "models3d"))  # (EM_MODELS3D: another folder, for a test)  # [U-667] the 3D renderer's models: <id>.glb (docs/RENDER3D.md)
WORK = Path(os.environ.get("OCC_BOX_SCRATCH", "/tmp/em-models")) / "models"  # [U-667] (main() takes another from its argument)
HUMAN = ["idle", "walk", "cast", "attack", "death"]
MOB = ["idle", "walk", "attack", "death"]


def manifest():
    out = []
    dump = subprocess.run([str(ROOT / "build" / "dump_content")], capture_output=True, text=True, check=True).stdout
    for line in dump.splitlines():
        f = line.split("\t")
        if f[0] != "champion":
            continue
        body = f[4].split(" ")[1] if " " in f[4] else "humanoid"
        out.append({"id": f[1], "kind": "humanoid", "body": body, "colour": f[5], "accent": f[6],
                    "front": str(ROOT / "art" / "raw" / "champion_front" / f"{f[1]}.png"), "anims": HUMAN})
    # [U-460] own champions (custom_champions/*.champ): the 3D model comes from their model.* keys (the same Blender job and .glb as every
    # placeholder unit: EM_ONLY=<id> make_models.py; the champion maker's model button does it from a picture instead)
    #   model.body = humanoid / slim / broad, model.height = 2.1, model.weapon = sword / staff / greatsword,
    #   model.extras = wings horns pauldrons glow_eyes, model.accent = ff2020 (colour = the champion's colour)
    for f in sorted(Path(os.environ.get("EM_CHAMP_DIR", ROOT / "custom_champions")).glob("*.champ")):  # (EM_CHAMP_DIR: another folder, for a test)
        kv = {}
        for line in f.read_text(errors="replace").splitlines():
            if "=" in line and not line.lstrip().startswith("#"):
                k, v = line.split("=", 1)
                kv[k.strip()] = v.split("#")[0].strip()
        if not kv.get("name") or "model.body" not in kv:
            continue
        cid = "".join("_" if c in " -" else c.lower() for c in kv["name"] if c != "'")
        out.append({"id": cid, "kind": "humanoid", "body": kv["model.body"], "height": float(kv.get("model.height", 1.8)),
                    "colour": kv.get("colour", "888888"), "accent": kv.get("model.accent", "ffffff"), "weapon": kv.get("model.weapon"),
                    "extras": kv.get("model.extras", "").split(), "anims": HUMAN})
    # minions are grey: the game tints them in the team colour
    out += [
        {"id": "minion_melee", "kind": "humanoid", "body": "humanoid", "height": 1.25, "colour": "c8c8c8", "accent": "f0f0f0",
         "weapon": "sword", "anims": MOB},
        {"id": "minion_ranged", "kind": "humanoid", "body": "slim", "height": 1.15, "colour": "c8c8c8", "accent": "ffffff",
         "weapon": "staff", "anims": MOB},
        {"id": "minion_siege", "kind": "quad", "size": 1.15, "colour": "b8b0a0", "accent": "ffe080", "anims": MOB},
        {"id": "minion_super", "kind": "humanoid", "body": "broad", "height": 1.6, "colour": "d0d0d0", "accent": "ffffff",
         "weapon": "sword", "anims": MOB},
        # jungle (kMobNames): wolf, wandering spirit, cursed spirit, angry beast, bandit, Face Stealer (boss)
        {"id": "spirit_wolf", "kind": "quad", "size": 1.0, "colour": "8090b0", "accent": "a0f0ff", "anims": MOB},
        {"id": "wandering_spirit", "kind": "humanoid", "body": "slim", "height": 1.4, "colour": "a0e0e0", "accent": "e0ffff", "anims": MOB},
        {"id": "cursed_spirit", "kind": "humanoid", "body": "humanoid", "height": 1.5, "colour": "503060", "accent": "c060ff", "anims": MOB},
        {"id": "angry_beast", "kind": "quad", "size": 1.45, "colour": "6a4a30", "accent": "ff6040", "anims": MOB},
        {"id": "bandit", "kind": "humanoid", "body": "humanoid", "height": 1.7, "colour": "6a5a48", "accent": "c0a070",
         "weapon": "sword", "anims": MOB},
        # [U-304] built from its hitbox (the beast body) — the game scales it with its +60 % size
        {"id": "face_stealer", "kind": "hitbox", "body": "beast", "colour": "202028", "accent": "ffffff", "anims": MOB},
        # [U-364][U-366][U-401] new jungle monsters
        {"id": "platypus_bear", "kind": "quad", "size": 1.4, "colour": "6b5a3a", "accent": "e0a040", "anims": MOB},
        {"id": "knowledge_seeker", "kind": "quad", "size": 0.9, "colour": "2a2a30", "accent": "f0f0f0", "anims": MOB},
        {"id": "lion_turtle", "kind": "quad", "size": 2.6, "colour": "6f7a5a", "accent": "d8c890", "anims": MOB},
        {"id": "sun_dragons", "kind": "quad", "size": 2.0, "colour": "b02a20", "accent": "3060d0", "anims": MOB},
        {"id": "dark_spirit", "kind": "humanoid", "body": "slim", "height": 1.8, "colour": "1a1020", "accent": "8030c0", "anims": MOB},
        # [U-421] Twisted Grove's epic monster
        {"id": "swamp_monster", "kind": "humanoid", "body": "broad", "height": 3.0, "colour": "3f5a2a", "accent": "8fbf5a", "anims": MOB},
        # [U-407] travel companions (sky bison, polar bear-dog, monkey-cat, shirshu, badgermole, dragon)
        {"id": "companion_sky_bison", "kind": "quad", "size": 2.2, "colour": "f0ece0", "accent": "8a5a30", "anims": ["idle", "walk"]},
        {"id": "companion_polar_bear_dog", "kind": "quad", "size": 1.6, "colour": "f6f6f8", "accent": "202020", "anims": ["idle", "walk"]},
        {"id": "companion_monkey_cat", "kind": "quad", "size": 0.9, "colour": "c88a48", "accent": "f0d0a0", "anims": ["idle", "walk"]},
        {"id": "companion_shirshu", "kind": "quad", "size": 1.7, "colour": "7a6a90", "accent": "e05080", "anims": ["idle", "walk"]},
        {"id": "companion_badgermole", "kind": "quad", "size": 1.5, "colour": "6a5440", "accent": "e8e0d0", "anims": ["idle", "walk"]},
        # [U-560] three more, original designs: a horned rhino-lizard, a fast running lizard, a deer-cat with antlers
        {"id": "companion_rhino_lizard", "kind": "quad", "size": 1.8, "colour": "66755a", "accent": "dccb8e", "anims": ["idle", "walk"],
         "body": [0.5, 1.3, 0.46], "legs": 0.75, "tail": 0.9, "parts": ["nose_horn", "spines"]},
        {"id": "companion_running_lizard", "kind": "quad", "size": 1.3, "colour": "b8743c", "accent": "3a2a20", "anims": ["idle", "walk"],
         "body": [0.3, 1.15, 0.3], "legs": 1.3, "tail": 1.1, "parts": ["frill"]},
        {"id": "companion_deer_cat", "kind": "quad", "size": 1.2, "colour": "c49868", "accent": "f2e8d2", "anims": ["idle", "walk"],
         "body": [0.32, 0.85, 0.36], "legs": 1.35, "tail": 0.35, "parts": ["antlers", "ears"]},
        {"id": "companion_dragon", "kind": "quad", "size": 2.1, "colour": "c02818", "accent": "e8b030", "anims": ["idle", "walk"]},
        # ([U-663] the still things of the map: tools/art/world_models.py)
    ]
    # [U-304] hitbox circles from the game → "hitbox" models get them
    bodies = {}
    for line in dump.splitlines():
        f = line.split("\t")
        if f[0] == "body":
            bodies[f[1]] = [tuple(int(v) for v in c.split(",")) for c in f[4].split(";")]
    for m in out:
        if m["kind"] == "hitbox":
            m["circles"] = bodies[m["body"]]
    return out


def blender_glb(cmd, what):
    """[U-667] one Blender run that writes .glb files (tools/art/glb_export.py): its "GLB …" lines (an error inside Blender keeps exit
    code 0). EM_LOCK=<file>: the run waits for the shared test lock (one heavy run at a time on this computer)"""
    if os.environ.get("EM_LOCK"):
        cmd = ["flock", os.environ["EM_LOCK"], *cmd]
    run = subprocess.run(cmd, check=True, capture_output=True, text=True)
    lines = [ln for ln in run.stdout.splitlines() if ln.startswith("GLB ")]
    if not lines:
        sys.exit(f"glb {what} failed:\n{run.stdout[-2000:]}\n{run.stderr[-3000:]}")
    print("\n".join(lines), flush=True)


def main():
    global WORK
    if len(sys.argv) > 1:
        WORK = Path(sys.argv[1])
    WORK.mkdir(parents=True, exist_ok=True)
    only = set(filter(None, os.environ.get("EM_ONLY", "").split(",")))
    for m in manifest():  # [U-667] one Blender run each
        glb = MODELS3D / f"{m['id']}.glb"
        if (only and m["id"] not in only) or (not only and glb.exists()):  # (a body made from art is never replaced by accident)
            continue
        (WORK / "manifest.json").write_text(json.dumps([m | {"glb": str(glb)}]))
        blender_glb(["blender", "-b", "--factory-startup", "-P", str(ROOT / "tools" / "art" / "blender_models.py"), "--",
                     str(WORK / "manifest.json"), str(WORK)], m["id"])


if __name__ == "__main__":
    main()
