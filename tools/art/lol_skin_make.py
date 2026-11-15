#!/usr/bin/env python3
"""[U-485][U-486] A League of Legends champion mod (.fantome or an unpacked folder) → skins of a champion here.

    python3 tools/art/lol_skin_make.py <mod.fantome | unpacked folder> tools/art/lol_maps/<champion>.json [--only skin,skin]
        [--px N] [--rate R] [--max-frames M] [--max-sheet S]      (tests of the quality limits [U-597]; else the map's numbers)
    EM_GPU=1 …   renders on the graphics card
    … --glb <file.glb>   [U-667] the base skin as one real 3D model for the 3D renderer instead (mesh, skeleton, every game key's
                         animation; LOCAL like the rest: keep it in a git-ignored place, e.g. models3d/<champion>.glb)
    … --glb <folder>     every skin (--only): <champion>.glb for the base skin, <champion>__<skin>.glb for the others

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
import hashlib
import json
import math
import os
import shutil
import subprocess
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT  # [U-639] the game folder whose resourcepacks/ gets the pack (--root)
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


def wears_form(sk, key):
    """[U-639] the transformed form (form_* keys, the League ULT animations) wears the skin's own glowing texture"""
    return bool(sk.get("form_texture")) and key.startswith(("form_", "lol_ult_"))


def plan(mp, sk, base: Path):
    """→ {render key: spec for lol_skin.py}, {key: render key} (`use` lines), [(key, League name, render key)] for the README.
    [U-639] Animations with the same frames (byte-identical League files — the mod has many —, the same texture, rate and time)
    are rendered and packed once; the other keys get `use` lines."""
    folders = [Path(sk["mesh"]).parent / "Animations", Path("Base/Animations")]
    files = {}  # lower-case League name → file (the skin's own folder first)
    for folder in folders:
        for f in sorted((base / folder).glob("*.anm")):
            files.setdefault(f.stem.lower(), f)
    render, uses, legend, first = {}, {}, [], {}
    times = mp.get("times", {})

    def add(key, f, spec):
        same = (hashlib.md5(f.read_bytes()).hexdigest(), wears_form(sk, key), spec.get("time"), spec["rate"], spec["max"])
        if same in first:  # the same frames as another key
            uses[key] = first[same]
        else:
            first[same] = key
            render[key] = spec
        legend.append((key, f.stem, uses.get(key, key)))

    for key, name in {**mp["anims"], **sk.get("anims", {})}.items():
        f = files.get(name.lower())
        if not f:
            print(f"  ({sk['name']}: no animation {name} for {key} — skipped)")
            continue
        add(key, f, {"file": str(f), "rate": mp.get("rate", 5), "max": mp.get("max_frames", 5), "time": times.get(key)})
    if mp.get("extras") == "all":  # [U-595] every other animation of the mod (not other skins' own ones)
        prefix = mp["champion"].lower() + "_"
        used = {str(Path(sp["file"])) for sp in render.values()} | {str(files[n.lower()]) for n in mp["anims"].values() if n.lower() in files}
        for low, f in files.items():
            if str(f) in used or "skin" in low:
                continue
            add("lol_" + (low[len(prefix):] if low.startswith(prefix) else low), f,
                {"file": str(f), "rate": mp.get("extra_rate", 5), "max": mp.get("extra_max_frames", 5)})
    return render, uses, legend


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("mod")
    ap.add_argument("map")
    ap.add_argument("--only", default="")
    ap.add_argument("--root", default=str(ROOT), help="the game folder that gets the pack (its resourcepacks/; default: this one)")  # [U-639]
    ap.add_argument("--render-only", action="store_true")  # [U-639] frames only, the pack stays as it is
    ap.add_argument("--glb", default="")  # [U-667] the base skin as ONE real 3D model (.glb) here instead of the sprite pack
    for k in ("px", "rate", "max-frames", "max-sheet", "ppm", "vram-mb"):  # [U-597][U-639]
        ap.add_argument("--" + k, type=int)
    a = ap.parse_args()
    global OUT
    OUT = Path(a.root).resolve()
    mp = json.loads(Path(a.map).read_text())
    for k in ("px", "rate", "max_frames", "max_sheet", "ppm", "vram_mb"):
        if getattr(a, k) is not None:
            mp[k] = getattr(a, k)
    base = find_assets(unpack(Path(a.mod).expanduser()), mp["dir"])
    if a.glb:  # [U-667] mesh, skeleton and every game key's League animation straight into one .glb (lol_skin.py glb_main); a folder:
        # every skin of the map (--only), the base skin as <champion>.glb, the others as <champion>__<skin>.glb (the skins' naming)
        out = Path(a.glb).resolve()
        only = set(filter(None, a.only.split(",")))
        for skin, sk in mp["skins"].items():
            if out.suffix != ".glb" and only and skin not in only or out.suffix == ".glb" and skin != mp["base_skin"]:
                continue
            work = WORK / mp["champion"] / "glb" / skin
            work.mkdir(parents=True, exist_ok=True)
            to_png(base / sk["texture"], work / "texture.png")
            render, uses, _legend = plan(mp, sk, base)
            anims = {key: spec["file"] for key, spec in render.items() if not key.startswith("lol_")}
            anims |= {key: render[of]["file"] for key, of in uses.items() if of in anims}
            name = mp["champion"] + ("" if skin == mp["base_skin"] else "__" + skin)
            job = {"skn": str(base / (sk["mesh"] + ".skn")), "skl": str(base / (sk["mesh"] + ".skl")), "texture": str(work / "texture.png"),
                   "height": mp["height"], "anims": anims, "glb": str(out if out.suffix == ".glb" else out / f"{name}.glb"), "name": name}
            (work / "job.json").write_text(json.dumps(job))
            subprocess.run(["python3", str(Path(__file__).resolve().parent / "lol_skin.py"), "--", str(work / "job.json")], check=True)
        return
    only = set(filter(None, a.only.split(",")))
    for skin, sk in mp["skins"].items():
        if only and skin not in only:
            continue
        work = WORK / mp["champion"] / skin
        work.mkdir(parents=True, exist_ok=True)
        tex = work / "texture.png"
        to_png(base / sk["texture"], tex)
        render, uses, legend = plan(mp, sk, base)
        if sk.get("form_texture"):  # [U-639] the transformed form (form_* keys, the League ULT animations) wears its own glowing texture
            glow = work / "glow_texture.png"
            to_png(base / sk["form_texture"], glow)
            for key, spec in render.items():
                if wears_form(sk, key):
                    spec["texture"] = str(glow)
        # one frame folder per quality (a test at other numbers keeps the others)
        size = f"{mp['ppm']}ppm_{mp.get('samples', 12)}s" if mp.get("ppm") else f"{mp['px']}px"  # [U-639]
        frames = work / f"frames_{size}_{mp.get('rate', 5)}fps_{mp.get('max_frames', 5)}_{mp.get('extras', '')}_fit"  # [U-630]
        job = {"skn": str(base / (sk["mesh"] + ".skn")), "skl": str(base / (sk["mesh"] + ".skl")), "texture": str(tex),
               "out": str(frames), "ortho": mp["ortho"], "px": mp["px"], "anchor": mp["anchor"], "height": mp["height"],
               "max_frames": mp.get("max_frames", 5), "anims": render, "fit": True,  # [U-630] the frame holds every pose
               "ppm": mp.get("ppm"), "samples": mp.get("samples", 12), "filter": mp.get("filter", 1.5)}  # [U-639]
        (work / "job.json").write_text(json.dumps(job))
        if not (frames / "done").exists():
            print(f"render {skin}: {len(render)} animations", flush=True)
            run = subprocess.run(["blender", "-b", "--factory-startup", "-P", str(Path(__file__).resolve().parent / "lol_skin.py"), "--", str(work / "job.json")],
                                 check=True, stdout=subprocess.PIPE, text=True)
            for line in run.stdout.splitlines():  # [U-630] how far each animation reaches, the frame chosen
                if line.startswith(("EXTENT", "FIT", "ANIM DONE")):
                    print(" ", line, flush=True)
        if not a.render_only:
            pack(mp, skin, sk, frames, base, uses, legend)


def opaque(frames_dir: Path, key, n, w, feet):
    """[U-639] where each rendered frame of a key is opaque: {(frame, dir): (x0, y0, x1, y1) in render px around the feet point, or None}"""
    from PIL import Image
    out = {}
    for f in range(n):
        for d in range(8):
            bb = Image.open(frames_dir / f"{key}_{d}_{f}.png").getchannel("A").point(lambda v: 255 if v > 3 else 0).getbbox()
            out[(f, d)] = (bb[0] - w / 2, bb[1] - feet, bb[2] - w / 2, bb[3] - feet) if bb else None
    return out


def box_at(b, k):
    """the box in pack px at scale k, 2 px wider on every side (the smooth filter needs clear pixels around the picture)"""
    return math.floor(b[0] * k) - 2, math.floor(b[1] * k) - 2, math.ceil(b[2] * k) + 2, math.ceil(b[3] * k) + 2


def shelves(items, side):
    """[U-639] shelf packing: items [(id, w, h)] → {id: (page, x, y)}, pages [(width, height used)]; tallest first, 1 px apart"""
    place, pages = {}, []
    x = y = row = 0
    for iid, w, h in sorted(items, key=lambda t: (-t[2], -t[1])):
        if not pages:
            pages.append([0, 0])
        if x + w > side:
            x, y, row = 0, y + row + 1, 0
        if y + h > side:
            pages.append([0, 0])
            x = y = row = 0
        place[iid] = (len(pages) - 1, x, y)
        pages[-1] = [max(pages[-1][0], x + w), max(pages[-1][1], y + h)]
        x, row = x + w + 1, max(row, h)
    return place, pages


def pack_pages(mp, skin, sk, frames_dir: Path, model: Path, frames, uses):
    """[U-639] a sheet of trimmed frames on several pictures (pages): sheet.png, sheet_1.png … Every frame is cut to its picture
    (most of a frame is empty: the sword, a wing or the death fall made every frame big) and packed tightly; the lol_* extras go
    on their own pages, marked use_only (the game loads them only when a `use` line names one). The frames are scaled from the
    render (ppm) so the loaded pages stay within vram_mb; key_scale {"prefix": factor} keeps rarely seen keys smaller,
    thin {"key": 2} keeps every 2nd frame of slow keys. → (lines for sheet.txt, page files, a summary)"""
    from PIL import Image
    ppm, side = mp["ppm"], mp.get("page", 8192)
    thin = mp.get("thin", {})
    def key_k(key):
        return next((v for pre, v in mp.get("key_scale", {}).items() if key.startswith(pre)), 1.0)
    extra = {key for key in frames if key.startswith("lol_")}
    opaq = {key: opaque(frames_dir, key, n, w, feet) for key, (n, fps, w, h, feet) in frames.items()}
    def layout(sc):  # → boxes in the common frame (px at scale sc), page items (a rarely seen key: fewer pixels for the same box)
        boxes, items = {}, {False: [], True: []}
        for key, ob in opaq.items():
            for (f, d), b in ob.items():
                if b and f % thin.get(key, 1) == 0:
                    boxes[(key, f, d)] = bb = box_at(b, sc)
                    items[key in extra].append(((key, f, d), math.ceil((bb[2] - bb[0]) * key_k(key)), math.ceil((bb[3] - bb[1]) * key_k(key))))
        return boxes, items
    # the scale: the loaded pages fit vram_mb (the area grows with the square of the scale)
    sc = 1.0
    while True:
        boxes, items = layout(sc)
        place, pages = shelves(items[False], side)
        loaded = sum(w * h for w, h in pages) * 4
        if loaded <= mp.get("vram_mb", 1024) * 2 ** 20 or sc < 0.2:
            break
        sc *= min(0.99, math.sqrt(mp.get("vram_mb", 1024) * 2 ** 20 / loaded))
    place_x, pages_x = shelves(items[True], side)
    for iid, (pg, x, y) in place_x.items():
        place[iid] = (pg + len(pages), x, y)
    all_pages = pages + pages_x
    # the common frame: the feet point in the middle, every box inside
    half = max(max(-b[0], b[2]) for b in boxes.values())
    up = max(-b[1] for b in boxes.values())
    down = max(b[3] for b in boxes.values())
    P = max(2 * half, up + down) + 2
    P += P % 2
    fx, fy = P // 2, up + (P - up - down) // 2
    files = ["sheet.png"] + [f"sheet_{i}.png" for i in range(1, len(all_pages))]
    pics = [Image.new("RGBA", (w, h), (0, 0, 0, 0)) for w, h in all_pages]
    size = {iid: (w, h) for group in items.values() for iid, w, h in group}
    lines, tiles, col = [], [], 0
    for key, (n, fps, w, h, feet) in frames.items():
        th = thin.get(key, 1)
        kept = [f for f in range(n) if f % th == 0]
        lines.append(f"anim {key} {col} {len(kept)} {max(1, round(fps / th))}")
        col += len(kept)
        for f in kept:
            for d in range(8):
                b = boxes.get((key, f, d))
                if not b:
                    tiles.append("t 0 0 0 0 0 0 0 0 0")
                    continue
                pg, x, y = place[(key, f, d)]
                pw, ph = size[(key, f, d)]
                src = Image.open(frames_dir / f"{key}_{d}_{f}.png")
                pad = 8  # (the box's clear margin may reach past the rendered window)
                big = Image.new("RGBA", (src.width + 2 * pad, src.height + 2 * pad), (0, 0, 0, 0))
                big.paste(src, (pad, pad))
                # the render pixels that land on this box (exact: the feet point stays on the same spot in every key)
                pic = big.resize((pw, ph), Image.LANCZOS, box=(pad + w / 2 + b[0] / sc, pad + feet + b[1] / sc, pad + w / 2 + b[2] / sc, pad + feet + b[3] / sc))
                pics[pg].paste(pic, (x, y))
                tiles.append(f"t {pg} {x} {y} {pw} {ph} {fx + b[0]} {fy + b[1]} {b[2] - b[0]} {b[3] - b[1]}")
    for pic, name in zip(pics, files):
        pic.save(model / name, compress_level=6)
    head = [f"frame_px {P}", "dirs 8", f"ortho_m {P / (ppm * sc):.4f}", f"anchor 0.5 {fy / P:.5f}"]
    head += [f"page {name}" + (" use_only" if i >= len(pages) else "") for i, name in enumerate(files)]
    vram = sum(w * h for w, h in pages) * 4 / 2 ** 20
    summary = (f"{len(tiles)} frames × directions, {sc * ppm:.1f} px per metre (render {ppm}), frame {P} px, {len(pages)} loaded pages "
               f"({', '.join(f'{w}×{h}' for w, h in pages)}) = {vram:.0f} MiB + {len(pages_x)} use-only pages of extras")
    return head, lines, tiles, files, summary


def pack(mp, skin, sk, frames_dir: Path, base: Path, uses, legend):
    frames = {k: v for k, v in json.loads((frames_dir / "frames.json").read_text()).items() if k not in uses}  # ([U-639] one copy of the same frames)
    dst = OUT / "resourcepacks" / "default" / "champions" / mp["champion"] / "skins" / skin
    model = dst / "model"
    if all(len(v) == 5 for v in frames.values()):  # [U-639] rendered in windows: trimmed frames on pages
        model.mkdir(parents=True, exist_ok=True)
        head, lines, tiles, files, summary = pack_pages(mp, skin, sk, frames_dir, model, frames, uses)
        lines += [f"use {k} {to}" for k, to in uses.items()]
        (model / "sheet.txt").write_text(
            f"# [U-485][U-486] {sk['name']} — converted from a League of Legends mod by tools/art/lol_skin_make.py\n"
            f"# {mp['credit']}\n# [U-639] {summary}\n"
            + "\n".join(head + lines) + "\n# one tile per frame and direction (frame order of the anim lines, 8 directions each): "
            "t <page> <x> <y> <w> <h> <x> <y> <w> <h in the frame>\n" + "\n".join(tiles) + "\n")
        finish(mp, skin, sk, base, dst, model, files)
        readme(mp, skin, sk, {k: (len(range(0, v[0], mp.get("thin", {}).get(k, 1))), v[1]) for k, v in frames.items()}, legend, summary)
        print(f"packed {skin}: {summary} → {model.relative_to(OUT)}", flush=True)
        return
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
    dst = OUT / "resourcepacks" / "default" / "champions" / mp["champion"] / "skins" / skin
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
    finish(mp, skin, sk, base, dst, model, ["sheet.png"])
    readme(mp, skin, sk, frames, legend, f"{px} px frames, 8 directions, {wrap} frames per row, {blocks} blocks of 8 rows ({wrap * px} × {blocks * 8 * px} px)")
    print(f"packed {skin}: {len(order)} frames, {len(frames)} animations, {px} px, sheet {wrap * px} × {blocks * 8 * px} → {model.relative_to(OUT)}", flush=True)


def finish(mp, skin, sk, base: Path, dst: Path, model: Path, files):
    """splash, icon, credits; the base skin's sheet also as the champion's own model"""
    for old in model.glob("sheet_*.png"):  # [U-639] pages of an older pack that has more of them
        if old.name not in files:
            subprocess.run(["gio", "trash", str(old)], check=False)
    if sk.get("splash"):  # the loading-screen art: splash + a square icon from its top
        to_png(base / sk["splash"], dst / "splash.png")
        subprocess.run(["magick", str(dst / "splash.png"), "-gravity", "north", "-crop", "100%x55%+0+0", "+repage", "-resize", "128x128^",
                        "-gravity", "center", "-extent", "128x128", str(dst / "icon.png")], check=True)
    (dst / "CREDITS.txt").write_text(f"{sk['name']}\n{mp['credit']}\n")
    if mp.get("base_skin") == skin:  # [U-595] also the champion's own model (the game takes models_hd/<id> first)
        own = OUT / "resourcepacks" / "default" / "models_hd" / mp["champion"]
        own.mkdir(parents=True, exist_ok=True)
        for old in own.glob("sheet_*.png"):
            if old.name not in files:
                subprocess.run(["gio", "trash", str(old)], check=False)
        for f in ["sheet.txt", *files]:
            shutil.copy(model / f, own / f)


def readme(mp, skin, sk, frames, legend, layout):
    """[U-595] champions/<champion>/README.txt: which League animation is which key, and how a pack changes them"""
    rows = []
    for key, name, to in legend:
        n, fps = frames.get(to, (0, 0))[:2]
        rows.append(f"  {key:22s} {name:38s} {('= ' + to) if to != key else f'{n:3d} frames {fps:3d} fps'}")
    text = f"""{mp['champion']} — LOCAL ONLY (League of Legends assets, never published; this folder is in .gitignore)
{mp['credit']}

Made by tools/art/lol_skin_make.py from tools/art/lol_maps/{mp['champion']}.json (skin {skin}: {sk['name']}).
Model sheet: skins/<skin>/model/sheet.png (+ sheet_<n>.png pages) + sheet.txt — {layout}.{' Also copied to models_hd/' + mp['champion'] + ' (the base look).' if mp.get('base_skin') == skin else ''}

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
    (OUT / "resourcepacks" / "default" / "champions" / mp["champion"] / "README.txt").write_text(text)


if __name__ == "__main__":
    main()
