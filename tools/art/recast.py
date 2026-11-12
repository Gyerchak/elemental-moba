#!/usr/bin/env python3
"""[U-558] New cast and attack movements for champions made from art: only those frames are rendered again (Blender),
the other frames are taken from the sheet as it is. The style comes from the champion's element (lightning users: Lightning).

    EM_GPU=1 python3 tools/art/recast.py [id,id]        (all champions made from art when no ids are given)

[U-630] EM_ANIMS=death,walk: render THESE animations again instead (champions and monsters / minions made from art), each in a
frame fitted to its poses (tools/art/frame_fit.py): the old fixed frame cut the death fall at its sides. When an animation
needs a bigger frame than the sheet's, it keeps the sheet's pixel size and gets its own frame in sheet.txt
(`anim death 28 6 10 <ortho_m> <anchor y>`), so the rest of the sheet stays as it is.
"""
import json
import os
import subprocess
import sys
from pathlib import Path

from PIL import Image
import numpy as np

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


def cut(png, px, dirs, wrap, col0, n):
    """[U-630] True when a frame of this animation has opaque pixels on its edge (cut by the frame)"""
    a = np.asarray(Image.open(png).convert("RGBA"))[:, :, 3]
    for f in range(n):
        b, i = divmod(col0 + f, wrap)
        for d in range(dirs):
            fr = a[(b * dirs + d) * px:(b * dirs + d + 1) * px, i * px:(i + 1) * px]
            if fr.size and max(fr[0].max(), fr[-1].max(), fr[:, 0].max(), fr[:, -1].max()) > 24:
                return True
    return False


def main():
    only = set(filter(None, (sys.argv[1] if len(sys.argv) > 1 else "").split(",")))
    refit = set(filter(None, os.environ.get("EM_ANIMS", "").split(",")))  # [U-630]
    sty = styles()
    raw = ROOT / "art" / "raw"
    pics = sorted((raw / "champion_front").glob("*.png")) + (sorted((raw / "mob_front").glob("*.png")) if refit else [])
    for pic in pics:
        cid = pic.stem
        dst = mm.PACK / cid
        mob = pic.parent.name == "mob_front"
        if (only and cid not in only) or not (mob or (dst / ".from_art").exists()) or not (dst / "sheet.txt").exists():
            continue
        mark = dst / (".refit" if refit else ".recast")
        if mark.exists() and not only:  # done already (a stopped run goes on where it was)
            continue
        txt = (dst / "sheet.txt").read_text()
        px, dirs, wrap, anims, ortho, anchor = layout(txt)
        if refit:  # only the animations a frame really cuts
            want = {a: n for a, c, n in anims if a in refit and cut(dst / "sheet.png", px, dirs, wrap, c, n)}
        else:
            want = {a: n for a, _, n in anims if a in ("cast", "attack")}
        if not want:
            mark.write_text("ok\n")
            continue
        sheet = Image.open(dst / "sheet.png").convert("RGBA")
        frames = {}  # anim -> its own (ortho, anchor) when it got a bigger frame
        for anim in want:  # (one animation per render: each gets the frame its own poses need)
            work = mm.WORK / ("recast_" + cid + ("_" + anim if refit else ""))
            work.mkdir(parents=True, exist_ok=True)
            (work / "done").unlink(missing_ok=True)
            (work / "fit.json").unlink(missing_ok=True)
            job = {"picture": str(pic), "out": str(work), "ortho": ortho, "px": px, "anchor": anchor, "height": 1.9, "samples": 12 if mob else 16,
                   "frames": {anim: want[anim]} if refit else want, "style": sty.get(cid, "None"), "fit": bool(refit)}
            (work / "job.json").write_text(json.dumps(job))
            subprocess.run(["blender", "-b", "--factory-startup", "-P", str(ROOT / "tools/art/art_model_blender.py"), "--", str(work / "job.json")],
                           check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            if (work / "fit.json").exists():
                fit = json.loads((work / "fit.json").read_text())
                if abs(fit["ortho"] - ortho) > 1e-6 or abs(fit["anchor"] - anchor) > 1e-6:
                    frames[anim] = (fit["ortho"], fit["anchor"])
            for a, col0, n in anims:
                if a != anim and not (not refit and a in want):
                    continue
                for f in range(n):
                    b, i = divmod(col0 + f, wrap)
                    for d in range(dirs):
                        fr = work / f"{a}_{d}_{f}.png"
                        if not fr.exists():
                            continue
                        img = Image.open(fr).convert("RGBA").resize((px, px), Image.LANCZOS)
                        box = (i * px, (b * dirs + d) * px)
                        sheet.paste(Image.new("RGBA", (px, px), (0, 0, 0, 0)), box)
                        sheet.paste(img, box)
            if not refit:
                break  # (cast and attack were rendered together)
        sheet.save(dst / "sheet.png")
        if frames:  # [U-630] the animations with their own frame
            out = []
            for line in txt.splitlines():
                p = line.split()
                if len(p) >= 5 and p[0] == "anim" and p[1] in frames:
                    line = " ".join(p[:5]) + " {} {}".format(*frames[p[1]])
                out.append(line)
            (dst / "sheet.txt").write_text("\n".join(out) + "\n")
        mark.write_text(job["style"] + "\n")
        print("recast", cid, ",".join(want), frames, flush=True)


if __name__ == "__main__":
    main()
