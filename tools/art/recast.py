#!/usr/bin/env python3
"""[U-558] New cast and attack movements for champions made from art: only those frames are rendered again (Blender),
the other frames are taken from the sheet as it is. The style comes from the champion's element (lightning users: Lightning).

    EM_GPU=1 python3 tools/art/recast.py [id,id]        (all champions made from art when no ids are given)
"""
import json
import os
import subprocess
import sys
from pathlib import Path

from PIL import Image

os.environ["EM_HD"] = "1"
sys.path.insert(0, str(Path(__file__).resolve().parent))
saved, sys.argv = sys.argv, sys.argv[:1]
import make_models as mm  # noqa: E402
sys.argv = saved

ROOT = Path(__file__).resolve().parents[2]


def styles():
    out = {}
    dump = subprocess.run([str(ROOT / "build" / "dump_content")], capture_output=True, text=True, check=True).stdout
    champ = ""
    for line in dump.splitlines():
        f = line.split("\t")
        if f[0] == "champion":
            champ = f[1]
            out[champ] = f[2] if f[2] in ("Water", "Earth", "Fire", "Air") else "None"
        # [U-558] a champion's skills follow its line: a firebender with a lightning skill casts in the Lightning style
        elif f[0] == "skill" and out.get(champ) == "Fire" and "lightning" in line.lower():
            out[champ] = "Lightning"
    return out


def layout(txt):
    px = dirs = wrap = 0
    ortho, anchor = 2.6, 0.85
    anims = []
    for l in txt.splitlines():
        p = l.split()
        if not p or p[0].startswith("#"):
            continue
        if p[0] == "frame_px":
            px = int(p[1])
        elif p[0] == "dirs":
            dirs = int(p[1])
        elif p[0] == "wrap":
            wrap = int(p[1])
        elif p[0] == "ortho_m":  # [U-630] a fitted sheet has its own frame: the new frames must match it
            ortho = float(p[1])
        elif p[0] == "anchor":
            anchor = float(p[2])
        elif p[0] == "anim":
            anims.append((p[1], int(p[2]), int(p[3])))
    total = sum(n for _, _, n in anims)
    return px, dirs, wrap or total, anims, ortho, anchor


def main():
    only = set(filter(None, (sys.argv[1] if len(sys.argv) > 1 else "").split(",")))
    sty = styles()
    for pic in sorted((ROOT / "art" / "raw" / "champion_front").glob("*.png")):
        cid = pic.stem
        dst = mm.PACK / cid
        if (only and cid not in only) or not (dst / ".from_art").exists() or not (dst / "sheet.txt").exists():
            continue
        if (dst / ".recast").exists() and not only:  # done already (a stopped run goes on where it was)
            continue
        px, dirs, wrap, anims, ortho, anchor = layout((dst / "sheet.txt").read_text())
        want = {a: n for a, _, n in anims if a in ("cast", "attack")}
        if not want:
            continue
        work = mm.WORK / ("recast_" + cid)
        work.mkdir(parents=True, exist_ok=True)
        (work / "done").unlink(missing_ok=True)
        job = {"picture": str(pic), "out": str(work), "ortho": ortho, "px": px, "anchor": anchor, "height": 1.9, "samples": 16, "frames": want, "style": sty.get(cid, "None")}
        (work / "job.json").write_text(json.dumps(job))
        subprocess.run(["blender", "-b", "--factory-startup", "-P", str(ROOT / "tools/art/art_model_blender.py"), "--", str(work / "job.json")],
                       check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        sheet = Image.open(dst / "sheet.png").convert("RGBA")
        for a, col0, n in anims:
            if a not in want:
                continue
            for f in range(n):
                c = col0 + f
                b, i = divmod(c, wrap)
                for d in range(dirs):
                    fr = work / f"{a}_{d}_{f}.png"
                    if not fr.exists():
                        continue
                    img = Image.open(fr).convert("RGBA").resize((px, px))
                    box = (i * px, (b * dirs + d) * px)
                    sheet.paste(Image.new("RGBA", (px, px), (0, 0, 0, 0)), box)
                    sheet.paste(img, box)
        sheet.save(dst / "sheet.png")
        (dst / ".recast").write_text(job["style"] + "\n")
        print("recast", cid, job["style"], flush=True)


if __name__ == "__main__":
    main()
