#!/usr/bin/env python3
"""[U-485][U-486][U-667] A League of Legends champion mod (.fantome or an unpacked folder) → skins of a champion here, as real 3D models.

    python3 tools/art/lol_skin_make.py <mod.fantome | unpacked folder> tools/art/lol_maps/<champion>.json [--only skin,skin]
        [--glb <folder | file.glb>] [--root <game folder>]

1. unpacks the .fantome (a zip) into the scratch folder
2. per skin of the map (--only: these): DDS texture → PNG; the League mesh, skeleton and every game key's animation straight into ONE
   .glb (tools/art/lol_skin.py, no Blender): <champion>.glb for the base skin, <champion>__<skin>.glb for the others (the skins'
   naming), in the --glb folder (default: <root>/resourcepacks/default/models3d); --glb <file.glb>: only the base skin, into that file
3. the skin's folder resourcepacks/default/champions/<champion>/skins/<skin>/ (the game lists a skin by it): splash.png + icon.png
   from the loading-screen art, CREDITS.txt (the mod's author + licence)

The map (tools/art/lol_maps/<champion>.json): "champion", "dir" (the skins in the mod), "credit", "height" (metres), "base_skin",
"anims" = game key → League animation name (client/anim.hpp), "skins" = skin → {"name", "mesh", "texture", "splash", "anims" (its own
ones)}.

Everything it writes from a League mod is LOCAL (the champion folder and models3d/<champion>*.glb are in .gitignore). Nothing is
downloaded.
"""
import argparse
import json
import os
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


def animations(mp, sk, base: Path):
    """[U-667] game key → its League .anm file (the skin's own folder first, then Base/Animations); a key whose animation the mod
    does not have is skipped"""
    files = {}  # lower-case League name → file
    for folder in (Path(sk["mesh"]).parent / "Animations", Path("Base/Animations")):
        for f in sorted((base / folder).glob("*.anm")):
            files.setdefault(f.stem.lower(), f)
    out = {}
    for key, name in {**mp["anims"], **sk.get("anims", {})}.items():
        if name.lower() in files:
            out[key] = str(files[name.lower()])
        else:
            print(f"  ({sk['name']}: no animation {name} for {key} — skipped)")
    return out


def skin_folder(dst: Path, sk, credit, base: Path):
    """the skin's folder (the game lists a skin by it): splash, icon, credits"""
    dst.mkdir(parents=True, exist_ok=True)
    if sk.get("splash"):  # the loading-screen art: splash + a square icon from its top
        to_png(base / sk["splash"], dst / "splash.png")
        subprocess.run(["magick", str(dst / "splash.png"), "-gravity", "north", "-crop", "100%x55%+0+0", "+repage", "-resize", "128x128^",
                        "-gravity", "center", "-extent", "128x128", str(dst / "icon.png")], check=True)
    (dst / "CREDITS.txt").write_text(f"{sk['name']}\n{credit}\n")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("mod")
    ap.add_argument("map")
    ap.add_argument("--only", default="")
    ap.add_argument("--root", default=str(ROOT), help="the game folder that gets the files (its resourcepacks/; default: this one)")  # [U-639]
    ap.add_argument("--glb", default="", help="the folder of the .glb files (default: <root>/resourcepacks/default/models3d), "
                                              "or one .glb file: the base skin")  # [U-667]
    a = ap.parse_args()
    root = Path(a.root).resolve()
    mp = json.loads(Path(a.map).read_text())
    base = find_assets(unpack(Path(a.mod).expanduser()), mp["dir"])
    out = Path(a.glb).resolve() if a.glb else root / "resourcepacks" / "default" / "models3d"
    only = set(filter(None, a.only.split(",")))
    for skin, sk in mp["skins"].items():  # [U-667] mesh, skeleton and every game key's League animation straight into one .glb
        if out.suffix != ".glb" and only and skin not in only or out.suffix == ".glb" and skin != mp["base_skin"]:
            continue
        work = WORK / mp["champion"] / "glb" / skin
        work.mkdir(parents=True, exist_ok=True)
        to_png(base / sk["texture"], work / "texture.png")
        name = mp["champion"] + ("" if skin == mp["base_skin"] else "__" + skin)
        job = {"skn": str(base / (sk["mesh"] + ".skn")), "skl": str(base / (sk["mesh"] + ".skl")), "texture": str(work / "texture.png"),
               "height": mp["height"], "anims": animations(mp, sk, base), "glb": str(out if out.suffix == ".glb" else out / f"{name}.glb"), "name": name}
        (work / "job.json").write_text(json.dumps(job))
        subprocess.run(["python3", str(Path(__file__).resolve().parent / "lol_skin.py"), "--", str(work / "job.json")], check=True)
        skin_folder(root / "resourcepacks" / "default" / "champions" / mp["champion"] / "skins" / skin, sk, mp["credit"], base)


if __name__ == "__main__":
    main()
