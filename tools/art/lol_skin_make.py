#!/usr/bin/env python3
"""[U-485][U-486] A League of Legends champion mod (.fantome or an unpacked folder) → skins of a champion here.

    python3 tools/art/lol_skin_make.py <mod.fantome | unpacked folder> tools/art/lol_maps/<champion>.json [--only skin,skin]
        [--px N] [--rate R] [--max-frames M] [--max-sheet S]      (tests of the quality limits [U-597]; else the map's numbers)
    EM_GPU=1 …   renders on the graphics card

1. unpacks the .fantome (a zip) into the scratch folder
2. per skin of the map: DDS texture → PNG, Blender renders every animation of the map (tools/art/lol_skin.py:
   the League mesh + skeleton + animations, our camera, 8 directions)
3. packs resourcepacks/default/champions/<champion>/skins/<skin>/model/sheet.png + sheet.txt (wrapped blocks of
   `wrap` frames, one `anim <key> …` line per animation key — client/anim.hpp), splash.png + icon.png from the
   loading-screen art, CREDITS.txt (the mod's author + licence), and README.txt in the champion folder (which League
   animation is which key, how a pack changes them)

The map (tools/art/lol_maps/<champion>.json): "anims" = game key → League animation name; [U-595][U-597] also
    "rate" / "max_frames"            frames per second of animation and the most frames, for the game's keys
    "extras": "all"                  every other animation of the mod too, as key lol_<name> (for `use` lines)
    "extra_rate" / "extra_max_frames"   the same for those
    "times": {key: seconds}          play a key over this time instead of its real length
    "base_skin": skin                that skin's model is also the champion's own model (models_hd/<champion>)
    "max_sheet"                      the sheet's largest side in px (the frame size shrinks until it fits)
One League animation used by several keys is rendered once; the other keys get `use <key> <anim>` lines.

Everything it writes from a League mod is LOCAL (the champion folder is in .gitignore). Nothing is downloaded.
"""
import argparse
import json
import math
import os
import shutil
import subprocess
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
WORK = Path(os.environ.get("OCC_BOX_SCRATCH", "/tmp/em-lol")) / "lol_skins"


def unpack(src: Path) -> Path:
    if src.is_dir():
        return src
    out = WORK / src.stem.replace(" ", "_")
    if not (out / "done").exists():
        out.mkdir(parents=True, exist_ok=True)
        with zipfile.ZipFile(src) as z:
            z.extractall(out)
        (out / "done").write_text("ok")
    return out


def find_assets(root: Path, rel: str) -> Path:
    for p in [root / rel, *root.glob("WAD/*/" + rel)]:
        if p.exists():
            return p
    raise SystemExit(f"{rel} not found in {root}")


def to_png(dds: Path, png: Path):
    png.parent.mkdir(parents=True, exist_ok=True)
    subprocess.run(["magick", str(dds), str(png)], check=True)


def plan(mp, sk, base: Path):
    """→ {render key: spec for lol_skin.py}, {key: render key} (`use` lines), [(key, League name, render key)] for the README"""
    folders = [Path(sk["mesh"]).parent / "Animations", Path("Base/Animations")]
    files = {}  # lower-case League name → file (the skin's own folder first)
    for folder in folders:
        for f in sorted((base / folder).glob("*.anm")):
            files.setdefault(f.stem.lower(), f)
    render, uses, legend, first = {}, {}, [], {}
    times = mp.get("times", {})
    for key, name in {**mp["anims"], **sk.get("anims", {})}.items():
        f = files.get(name.lower())
        if not f:
            print(f"  ({sk['name']}: no animation {name} for {key} — skipped)")
            continue
        if f in first and key not in times:  # rendered for another key already
            uses[key] = first[f]
        else:
            first.setdefault(f, key)
            render[key] = {"file": str(f), "rate": mp.get("rate", 5), "max": mp.get("max_frames", 5), "time": times.get(key)}
        legend.append((key, f.stem, uses.get(key, key)))
    if mp.get("extras") == "all":  # [U-595] every other animation of the mod (not other skins' own ones)
        prefix = mp["champion"].lower() + "_"
        for low, f in files.items():
            if f in first or "skin" in low:
                continue
            key = "lol_" + (low[len(prefix):] if low.startswith(prefix) else low)
            first[f] = key
            render[key] = {"file": str(f), "rate": mp.get("extra_rate", 5), "max": mp.get("extra_max_frames", 5)}
            legend.append((key, f.stem, key))
    return render, uses, legend


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("mod")
    ap.add_argument("map")
    ap.add_argument("--only", default="")
    for k in ("px", "rate", "max-frames", "max-sheet"):  # [U-597]
        ap.add_argument("--" + k, type=int)
    a = ap.parse_args()
    mp = json.loads(Path(a.map).read_text())
    for k in ("px", "rate", "max_frames", "max_sheet"):
        if getattr(a, k) is not None:
            mp[k] = getattr(a, k)
    base = find_assets(unpack(Path(a.mod).expanduser()), mp["dir"])
    only = set(filter(None, a.only.split(",")))
    for skin, sk in mp["skins"].items():
        if only and skin not in only:
            continue
        work = WORK / mp["champion"] / skin
        work.mkdir(parents=True, exist_ok=True)
        tex = work / "texture.png"
        to_png(base / sk["texture"], tex)
        render, uses, legend = plan(mp, sk, base)
        # one frame folder per quality (a test at other numbers keeps the others)
        frames = work / f"frames_{mp['px']}px_{mp.get('rate', 5)}fps_{mp.get('max_frames', 5)}_{mp.get('extras', '')}_fit"  # [U-630]
        job = {"skn": str(base / (sk["mesh"] + ".skn")), "skl": str(base / (sk["mesh"] + ".skl")), "texture": str(tex),
               "out": str(frames), "ortho": mp["ortho"], "px": mp["px"], "anchor": mp["anchor"], "height": mp["height"],
               "max_frames": mp.get("max_frames", 5), "anims": render, "fit": True}  # [U-630] the frame holds every pose
        (work / "job.json").write_text(json.dumps(job))
        if not (frames / "done").exists():
            print(f"render {skin}: {len(render)} animations", flush=True)
            run = subprocess.run(["blender", "-b", "--factory-startup", "-P", str(ROOT / "tools/art/lol_skin.py"), "--", str(work / "job.json")],
                                 check=True, stdout=subprocess.PIPE, text=True)
            for line in run.stdout.splitlines():  # [U-630] how far each animation reaches, the frame chosen
                if line.startswith(("EXTENT", "FIT")):
                    print(" ", line, flush=True)
        pack(mp, skin, sk, frames, base, uses, legend)


def pack(mp, skin, sk, frames_dir: Path, base: Path, uses, legend):
    frames = json.loads((frames_dir / "frames.json").read_text())
    # [U-499] the sheet must fit max_sheet × max_sheet (4096: what many laptop GPUs load; the game's renderer allows 16384 here):
    # frames per row and the frame size are chosen so it does (frames are scaled down only when needed)
    total = sum(n for n, _ in frames.values())
    fit = json.loads((frames_dir / "fit.json").read_text()) if (frames_dir / "fit.json").exists() else {}  # [U-630]
    px, ortho, anchor = fit.get("px", mp["px"]), fit.get("ortho", mp["ortho"]), fit.get("anchor", mp["anchor"])
    while True:
        wrap = max(1, mp.get("max_sheet", 4096) // px)
        if math.ceil(total / wrap) * 8 * px <= mp.get("max_sheet", 4096) or px <= 48:
            break
        px -= 4
    dst = ROOT / "resourcepacks" / "default" / "champions" / mp["champion"] / "skins" / skin
    model = dst / "model"
    model.mkdir(parents=True, exist_ok=True)
    order, lines, col = [], [], 0
    for key, (n, fps) in frames.items():
        lines.append(f"anim {key} {col} {n} {fps}")
        order += [(key, f) for f in range(n)]
        col += n
    lines += [f"use {k} {to}" for k, to in uses.items()]
    blocks = math.ceil(len(order) / wrap)
    tiles = []  # block by block: each block = 8 direction rows × `wrap` frames
    for b in range(blocks):
        chunk = order[b * wrap:(b + 1) * wrap]
        for d in range(8):
            for i in range(wrap):
                tiles.append(str(frames_dir / f"{chunk[i][0]}_{d}_{chunk[i][1]}.png") if i < len(chunk) else "null:")
    listing = frames_dir / "tiles.txt"  # (thousands of frames: a list file, not the command line)
    listing.write_text("\n".join(tiles) + "\n")
    subprocess.run(["magick", "montage", f"@{listing}", "-tile", f"{wrap}x{blocks * 8}", "-geometry", f"{px}x{px}+0+0",
                    "-background", "none", str(model / "sheet.png")], check=True)
    (model / "sheet.txt").write_text(
        f"# [U-485][U-486] {sk['name']} — converted from a League of Legends mod by tools/art/lol_skin_make.py\n"
        f"# {mp['credit']}\n"
        f"frame_px {px}\ndirs 8\northo_m {ortho}\nanchor 0.5 {anchor}\nwrap {wrap}\n" + "\n".join(lines) + "\n")
    if sk.get("splash"):  # the loading-screen art: splash + a square icon from its top
        to_png(base / sk["splash"], dst / "splash.png")
        subprocess.run(["magick", str(dst / "splash.png"), "-gravity", "north", "-crop", "100%x55%+0+0", "+repage", "-resize", "128x128^",
                        "-gravity", "center", "-extent", "128x128", str(dst / "icon.png")], check=True)
    (dst / "CREDITS.txt").write_text(f"{sk['name']}\n{mp['credit']}\n")
    if mp.get("base_skin") == skin:  # [U-595] also the champion's own model (the game takes models_hd/<id> first)
        own = ROOT / "resourcepacks" / "default" / "models_hd" / mp["champion"]
        own.mkdir(parents=True, exist_ok=True)
        for f in ("sheet.png", "sheet.txt"):
            shutil.copy(model / f, own / f)
    readme(mp, skin, sk, frames, legend, px, wrap, blocks)
    print(f"packed {skin}: {len(order)} frames, {len(frames)} animations, {px} px, sheet {wrap * px} × {blocks * 8 * px} → {model.relative_to(ROOT)}", flush=True)


def readme(mp, skin, sk, frames, legend, px, wrap, blocks):
    """[U-595] champions/<champion>/README.txt: which League animation is which key, and how a pack changes them"""
    rows = []
    for key, name, to in legend:
        n, fps = frames.get(to, (0, 0))
        rows.append(f"  {key:22s} {name:38s} {('= ' + to) if to != key else f'{n:3d} frames {fps:3d} fps'}")
    text = f"""{mp['champion']} — LOCAL ONLY (League of Legends assets, never published; this folder is in .gitignore)
{mp['credit']}

Made by tools/art/lol_skin_make.py from tools/art/lol_maps/{mp['champion']}.json (skin {skin}: {sk['name']}).
Model sheet: skins/<skin>/model/sheet.png + sheet.txt — {px} px frames, 8 directions, {wrap} frames per row,
{blocks} blocks of 8 rows ({wrap * px} × {blocks * 8 * px} px).{' Also copied to models_hd/' + mp['champion'] + ' (the base look).' if mp.get('base_skin') == skin else ''}

KEYS (client/anim.hpp). The game asks for: idle walk run dash attack attack2 crit cast_<slot>[stage] death recall
channel emote_<name> airborne stunned … and form_<key> while transformed (World Ender). A missing key falls back
(cast_w2 → cast_w → cast; form_walk → walk; crit → attack; … → idle). Game slots: {mp.get('_about', '')}

  key                    League animation                       frames / fps   (= other key: the same frames)
""" + "\n".join(rows) + """

lol_* keys are extra animations of the mod that the game does not ask for by itself: a pack uses them with `use`.

CHANGE AN ANIMATION IN A CUSTOM TEXTURE PACK (no new rendering):
  copy sheet.txt (and sheet.png) into resourcepacks/<your pack>/champions/""" + mp['champion'] + f"""/skins/{skin}/model/ and add lines
      use <key> <animation>
  e.g. `use idle lol_passive_idle` (stands in the Deathbringer stance), `use emote_taunt lol_taunt_loop`,
  `use cast_w1 form_cast_w1`. A `use` line wins over the key's own frames. To change speed: edit the fps number
  of an `anim` line (anim <key> <first column> <frames> <fps>).
OTHER NUMBERS: change "rate" / "max_frames" / "extras" / "times" in the map and run lol_skin_make.py again.
"""
    (ROOT / "resourcepacks" / "default" / "champions" / mp["champion"] / "README.txt").write_text(text)


if __name__ == "__main__":
    main()
