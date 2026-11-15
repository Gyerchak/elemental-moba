#!/usr/bin/env python3
"""[U-258] Placeholder 3D models → sprite sheets for the game.

    python3 tools/art/make_models.py [work dir]     (default work dir: $OCC_BOX_SCRATCH/models or /tmp/em-models)

1. builds the model list (champions from ./build/dump_content + minions, monsters, structures, trees)
2. runs Blender headless (tools/art/blender_models.py): primitives → posed frames, 8 directions
3. packs every model's frames into resourcepacks/default/models/<id>/sheet.png + sheet.txt

sheet.txt (read by the game, see client/sprites.hpp; ENGINE-EXTRAS.md [X-296]):
    frame_px 128          one frame is 128 × 128 px
    dirs 8                rows: direction 0 = facing screen right, then equal steps clockwise (2 of 8 = towards the camera)
    pitches 51.7 30 10    [U-663] the camera heights rendered (degrees; one block of `dirs` rows each; none = 51.7 only)
    grid 9                [U-663] frames one after another, 9 per row (row index = pitch · dirs + dir, then the frames)
    ortho_m 2.6           the picture is 2.6 m wide; the game uses 38.9 game units per metre (champion 1.8 m = 70 units)
    anchor 0.5 0.8        where the model's ground point is in a frame (fractions of width / height)
    anim walk 2 6 10      name, first column, frames, frames per second
"""
import json
import math
import os
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
PACK = ROOT / "resourcepacks" / "default" / "models"
MODELS3D = ROOT / "resourcepacks" / "default" / "models3d"  # [U-667] the 3D renderer's models: <id>.glb (docs/RENDER3D.md)
WORK = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(os.environ.get("OCC_BOX_SCRATCH", "/tmp/em-models")) / "models"
FRAMES = {"idle": 2, "walk": 6, "cast": 3, "attack": 3, "death": 3}
FPS = {"idle": 2, "walk": 10, "cast": 8, "attack": 10, "death": 5}  # (structures collapse in 1 s)
# [U-501] HD models for Ultra quality: EM_HD=1 → 1.5 × the pixels, 2 × the frames, into models_hd/ (not in git: big; made
# locally; a model without one simply uses the normal sheet). EM_ONLY=a,b = only these. EM_GPU=1 = render on the graphics card.
# [U-667] An HD run also writes each model's real 3D asset MODELS3D/<id>.glb; EM_GLB=1 = only the .glb files, no sheets.
HD = bool(os.environ.get("EM_HD"))
if HD:
    PACK = ROOT / "resourcepacks" / "default" / "models_hd"
    WORK = WORK / "hd"
    FRAMES = {k: v * 2 for k, v in FRAMES.items()}
    FPS = {k: v * 2 for k, v in FPS.items()}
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
                    "front": str(ROOT / "art" / "raw" / "champion_front" / f"{f[1]}.png"), "px": 128, "ortho": 2.2, "anchor": 0.85, "anims": HUMAN})
    # [U-460] own champions (custom_champions/*.champ): the model comes from their model.* keys
    #   model.body = humanoid / slim / broad, model.height = 2.1, model.weapon = sword / staff / greatsword,
    #   model.extras = wings horns pauldrons glow_eyes, model.accent = ff2020 (colour = the champion's colour)
    for f in sorted((ROOT / "custom_champions").glob("*.champ")):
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
                    "extras": kv.get("model.extras", "").split(), "px": 128, "ortho": float(kv.get("model.ortho", 2.6)),
                    "anchor": 0.85, "anims": HUMAN})
    # minions are grey: the game tints them in the team colour
    out += [
        {"id": "minion_melee", "kind": "humanoid", "body": "humanoid", "height": 1.25, "colour": "c8c8c8", "accent": "f0f0f0",
         "weapon": "sword", "px": 96, "ortho": 2.0, "anims": MOB},
        {"id": "minion_ranged", "kind": "humanoid", "body": "slim", "height": 1.15, "colour": "c8c8c8", "accent": "ffffff",
         "weapon": "staff", "px": 96, "ortho": 2.0, "anims": MOB},
        {"id": "minion_siege", "kind": "quad", "size": 1.15, "colour": "b8b0a0", "accent": "ffe080", "px": 96, "ortho": 2.4, "anims": MOB},
        {"id": "minion_super", "kind": "humanoid", "body": "broad", "height": 1.6, "colour": "d0d0d0", "accent": "ffffff",
         "weapon": "sword", "px": 112, "ortho": 2.4, "anims": MOB},
        # jungle (kMobNames): wolf, wandering spirit, cursed spirit, angry beast, bandit, Face Stealer (boss)
        {"id": "spirit_wolf", "kind": "quad", "size": 1.0, "colour": "8090b0", "accent": "a0f0ff", "px": 112, "ortho": 2.4, "anims": MOB},
        {"id": "wandering_spirit", "kind": "humanoid", "body": "slim", "height": 1.4, "colour": "a0e0e0", "accent": "e0ffff",
         "px": 112, "ortho": 2.4, "anims": MOB},
        {"id": "cursed_spirit", "kind": "humanoid", "body": "humanoid", "height": 1.5, "colour": "503060", "accent": "c060ff",
         "px": 112, "ortho": 2.4, "anims": MOB},
        {"id": "angry_beast", "kind": "quad", "size": 1.45, "colour": "6a4a30", "accent": "ff6040", "px": 128, "ortho": 3.2, "anims": MOB},
        {"id": "bandit", "kind": "humanoid", "body": "humanoid", "height": 1.7, "colour": "6a5a48", "accent": "c0a070",
         "weapon": "sword", "px": 112, "ortho": 2.5, "anims": MOB},
        # [U-304] built from its hitbox (the beast body) — the game scales it with its +60 % size
        {"id": "face_stealer", "kind": "hitbox", "body": "beast", "colour": "202028", "accent": "ffffff",
         "px": 160, "ortho": 5.0, "anchor": 0.62, "anims": MOB},
        # [U-364][U-366][U-401] new jungle monsters
        {"id": "platypus_bear", "kind": "quad", "size": 1.4, "colour": "6b5a3a", "accent": "e0a040", "px": 128, "ortho": 3.2, "anims": MOB},
        {"id": "knowledge_seeker", "kind": "quad", "size": 0.9, "colour": "2a2a30", "accent": "f0f0f0", "px": 112, "ortho": 2.4, "anims": MOB},
        {"id": "lion_turtle", "kind": "quad", "size": 2.6, "colour": "6f7a5a", "accent": "d8c890", "px": 192, "ortho": 6.0, "anchor": 0.7, "anims": MOB},
        {"id": "sun_dragons", "kind": "quad", "size": 2.0, "colour": "b02a20", "accent": "3060d0", "px": 176, "ortho": 5.0, "anchor": 0.7, "anims": MOB},
        {"id": "dark_spirit", "kind": "humanoid", "body": "slim", "height": 1.8, "colour": "1a1020", "accent": "8030c0",
         "px": 112, "ortho": 2.6, "anims": MOB},
        # [U-421] Twisted Grove's epic monster
        {"id": "swamp_monster", "kind": "humanoid", "body": "broad", "height": 3.0, "colour": "3f5a2a", "accent": "8fbf5a", "px": 176, "ortho": 5.4, "anchor": 0.7, "anims": MOB},
        # [U-407] travel companions (sky bison, polar bear-dog, monkey-cat, shirshu, badgermole, dragon)
        {"id": "companion_sky_bison", "kind": "quad", "size": 2.2, "colour": "f0ece0", "accent": "8a5a30", "px": 176, "ortho": 5.0, "anchor": 0.7, "anims": ["idle", "walk"]},
        {"id": "companion_polar_bear_dog", "kind": "quad", "size": 1.6, "colour": "f6f6f8", "accent": "202020", "px": 144, "ortho": 3.6, "anims": ["idle", "walk"]},
        {"id": "companion_monkey_cat", "kind": "quad", "size": 0.9, "colour": "c88a48", "accent": "f0d0a0", "px": 112, "ortho": 2.4, "anims": ["idle", "walk"]},
        {"id": "companion_shirshu", "kind": "quad", "size": 1.7, "colour": "7a6a90", "accent": "e05080", "px": 144, "ortho": 3.8, "anims": ["idle", "walk"]},
        {"id": "companion_badgermole", "kind": "quad", "size": 1.5, "colour": "6a5440", "accent": "e8e0d0", "px": 144, "ortho": 3.6, "anims": ["idle", "walk"]},
        # [U-560] three more, original designs: a horned rhino-lizard, a fast running lizard, a deer-cat with antlers
        {"id": "companion_rhino_lizard", "kind": "quad", "size": 1.8, "colour": "66755a", "accent": "dccb8e", "px": 160, "ortho": 4.2, "anims": ["idle", "walk"],
         "body": [0.5, 1.3, 0.46], "legs": 0.75, "tail": 0.9, "parts": ["nose_horn", "spines"]},
        {"id": "companion_running_lizard", "kind": "quad", "size": 1.3, "colour": "b8743c", "accent": "3a2a20", "px": 144, "ortho": 3.4, "anims": ["idle", "walk"],
         "body": [0.3, 1.15, 0.3], "legs": 1.3, "tail": 1.1, "parts": ["frill"]},
        {"id": "companion_deer_cat", "kind": "quad", "size": 1.2, "colour": "c49868", "accent": "f2e8d2", "px": 144, "ortho": 3.4, "anims": ["idle", "walk"],
         "body": [0.32, 0.85, 0.36], "legs": 1.35, "tail": 0.35, "parts": ["antlers", "ears"]},
        {"id": "companion_dragon", "kind": "quad", "size": 2.1, "colour": "c02818", "accent": "e8b030", "px": 176, "ortho": 5.0, "anchor": 0.7, "anims": ["idle", "walk"]},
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


def pack(m):
    src = WORK / m["id"]
    dst = PACK / m["id"]
    if (src / "fit.json").exists():  # [U-630] the frame the renderer chose so every pose fits (tools/art/frame_fit.py)
        m = {**m, **json.loads((src / "fit.json").read_text())}
    dst.mkdir(parents=True, exist_ok=True)
    dirs, pitches = m.get("dirs", 8), m.get("pitches", [51.7])
    rows = dirs * len(pitches)  # [U-663] one row per view (render_views.py: <anim>_<row>_<frame>.png)
    static = m["kind"] == "still"  # [U-663] a still model (buildings, trees, rocks): one frame per animation (a destroyed building sinks in the game)
    cols, lines = [], []
    col = 0
    for a in m["anims"]:
        n = 1 if static else FRAMES[a]
        lines.append(f"anim {a} {col} {n} {FPS[a]}")
        cols += [(a, f) for f in range(n)]
        col += n
    px = m["px"]
    if rows * px > 4096:  # [U-663] many views (a still model): the frames one after another, `grid` per row, within 4096 × 4096 px
        total = rows * len(cols)
        grid = math.ceil(math.sqrt(total))
        if px > 4096 // grid:  # (smaller frames, the same metres: the picture is a little less sharp)
            print(f"{m['id']}: frames {px} -> {4096 // grid} px to fit 4096 px", flush=True)
            px = m["px"] = 4096 // grid
        files = [str(src / f"{cols[k % len(cols)][0]}_{k // len(cols)}_{cols[k % len(cols)][1]}.png") for k in range(total)]
        tile = f"{grid}x{math.ceil(total / grid)}"
        lines.insert(0, f"grid {grid}")
    else:  # [U-501] never wider than 4096 px (what every GPU loads): long sheets wrap into blocks of all the rows
        wrap = 4096 // px if len(cols) * px > 4096 else len(cols)
        if math.ceil(len(cols) / wrap) * rows * px > 4096:  # [U-663] the blocks would be too tall: smaller frames, all in one row
            print(f"{m['id']}: frames {px} -> {4096 // len(cols)} px to fit 4096 px", flush=True)
            px = m["px"] = 4096 // len(cols)
            wrap = len(cols)
        blocks = [cols[i:i + wrap] for i in range(0, len(cols), wrap)]
        files = [str(src / f"{b[i][0]}_{d}_{b[i][1]}.png") if i < len(b) else "null:" for b in blocks for d in range(rows) for i in range(wrap)]
        tile = f"{wrap}x{len(blocks) * rows}"
        if wrap != len(cols):
            lines.insert(0, f"wrap {wrap}")
    if len(pitches) > 1:
        lines.insert(0, "pitches " + " ".join(f"{p:g}" for p in pitches))
    subprocess.run(["magick", "montage", *files, "-tile", tile, "-geometry", f"{px}x{px}+0+0", "-background", "none", str(dst / "sheet.png")], check=True)
    anchor = m.get("anchor", 0.8)
    (dst / "sheet.txt").write_text(
        "# [U-258] model sprite sheet (made by tools/art/make_models.py from a Blender model)\n"
        f"frame_px {m['px']}\ndirs {dirs}\northo_m {m['ortho']}\nanchor 0.5 {anchor}\n" + "\n".join(lines) + "\n")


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
    WORK.mkdir(parents=True, exist_ok=True)
    ms = manifest()
    if os.environ.get("EM_ONLY"):
        only = set(os.environ["EM_ONLY"].split(","))
        ms = [m for m in ms if m["id"] in only]
    blender = ["blender", "-b", "--factory-startup", "-P", str(ROOT / "tools" / "art" / "blender_models.py"), "--", str(WORK / "manifest.json"), str(WORK)]
    if os.environ.get("EM_GLB"):  # [U-667] only the real 3D assets, one Blender run each
        for m in ms:
            (WORK / "manifest.json").write_text(json.dumps([m | {"glb": str(MODELS3D / f"{m['id']}.glb"), "glb_only": True}]))
            blender_glb(blender, m["id"])
        return
    if HD:  # one by one: each finished model is usable at once; a stopped run continues where it was
        for m in ms:
            if (PACK / m["id"] / "sheet.png").exists():
                continue
            m["px"] = m["px"] * 3 // 2
            m["glb"] = str(MODELS3D / f"{m['id']}.glb")  # [U-667] the real 3D asset too (tools/art/glb_export.py)
            (WORK / "manifest.json").write_text(json.dumps([m]))
            subprocess.run(blender, check=True, stdout=subprocess.DEVNULL)
            pack(m)
            print("packed HD", m["id"], flush=True)
        return
    if os.environ.get("EM_MODELS_NEW"):  # only models that have no sprite sheet yet
        ms = [m for m in ms if not (PACK / m["id"] / "sheet.png").exists()]
        print(len(ms), "new models", flush=True)
        if not ms:
            return
    (WORK / "manifest.json").write_text(json.dumps(ms))
    subprocess.run(blender, check=True)
    for m in ms:
        pack(m)
        print("packed", m["id"], flush=True)


if __name__ == "__main__":
    main()
