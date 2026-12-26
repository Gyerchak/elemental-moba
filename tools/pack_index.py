#!/usr/bin/env python3
"""[U-698] Resource pack indexer (docs/making-a-pack.md).

    python3 tools/pack_index.py resourcepacks/<pack>              write <pack>/manifest.json (every asset, its variants, the data, the loadouts)
    python3 tools/pack_index.py resourcepacks/<pack> --readme     … and a README.txt: what goes where, what this pack has
    python3 tools/pack_index.py resourcepacks/<pack> --readme-only   only the README.txt (no manifest: the game searches the disk)
    python3 tools/pack_index.py resourcepacks/<pack> --check      compare the files with the manifest (missing, size, hash, not listed)
    python3 tools/pack_index.py --sources mine,other [--map foggy_swamp] [--version lol-mod] [--kind model]
                                                                  which pack each asset comes from, in the game's search order

The game reads a pack through its manifest (no disk search) and checks it when it reads it: a listed file missing or of another size,
or a file that is not listed, means the manifest is old: the game then searches that pack on the disk (and says so in its log).
Only our own content: the tool reads plain files (.glb, .png/.bmp/.jpg, .wav/.ogg, .json/.txt, .ttf) — no game archive formats.
"""
import argparse
import datetime
import hashlib
import json
import os
import re
import sys

SKIP = {"manifest.json", "pack.txt"}
VARIANT = re.compile(r"^(.+)_([0-9]{2,3})$")  # <id>_01, <id>_02 … ("loading_1" is no variant)
VARIANT_KINDS = {"model", "texture", "icon", "picture", "emote", "sound", "music"}


def kind_of(rel):
    top = rel.split("/", 1)[0]
    ext = os.path.splitext(rel)[1].lower()
    if top == "data" and ext in (".txt", ".json"):
        return "data"
    if top == "champions_data" and ext == ".champ":  # [U-719] the champions a pack carries
        return "champion"
    if ext in (".glb", ".gltf"):
        return "model"
    if ext in (".png", ".bmp", ".jpg", ".jpeg"):
        return {"icons": "icon", "screens": "picture", "champions": "picture", "emotes": "emote"}.get(top, "texture")
    if ext in (".wav", ".ogg"):
        return "music" if top == "music" else "sound"
    if ext in (".ttf", ".otf"):
        return "font"
    if ext in (".txt", ".json"):
        return "text"
    return "other"


def blake64(path):
    h = hashlib.blake2b(digest_size=8)
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def files_of(root):
    out = []
    for d, dirs, names in os.walk(root):
        dirs[:] = sorted(x for x in dirs if not x.startswith(".") and x != "__pycache__")
        for n in sorted(names):
            rel = os.path.relpath(os.path.join(d, n), root).replace(os.sep, "/")
            if rel in SKIP or n.startswith("README") or n.startswith("."):
                continue
            out.append(rel)
    return out


def read_pack_txt(root):
    """pack.txt: 'key = value' lines (name, description, kind, author, loadout = <line>), or the old two lines (name, description)."""
    info = {"loadouts": []}
    plain = []
    p = os.path.join(root, "pack.txt")
    if os.path.exists(p):
        for line in open(p, encoding="utf-8"):
            line = line.strip()
            if not line or line.startswith("#"):
                continue
            if "=" not in line:
                plain.append(line)
                continue
            k, v = (x.strip() for x in line.split("=", 1))
            if k == "loadout":
                info["loadouts"].append(v)
            else:
                info["description" if k == "desc" else k] = v
    if "name" not in info and plain:
        info["name"] = plain[0]
    if "description" not in info and len(plain) > 1:
        info["description"] = plain[1]
    return info


def loadout_json(line, pack):
    """Mirror parse_game_loadout, including the optional description and setup parts."""
    f = [x.strip() for x in line.split("|")]
    if len(f) < 7 or not f[0]:
        sys.exit(f"pack.txt: a loadout needs 7 to 9 fields: {line}")
    return {"name": f[0], "version": f[1], "map": f[2], "packs": f[3] or pack, "mode": f[4], "systems": int(f[5] or 0),
            "features": int(f[6] or 0), "desc": f[7] if len(f) > 7 else "", "parts": f[8] if len(f) > 8 else ""}


def build(root, hashes=True):
    root = root.rstrip("/")
    pack = os.path.basename(root) if os.path.basename(root) != "pack" else os.path.basename(os.path.dirname(root))
    info = read_pack_txt(root)
    groups = {}  # id → {"base": rel, "variants": {nn: rel}}
    for rel in files_of(root):
        stem, ext = os.path.splitext(rel)
        # [U-784] Numbered data and champion files are independent definitions.
        m = VARIANT.fullmatch(stem) if kind_of(rel) in VARIANT_KINDS else None
        base_id, var = (m.group(1), m.group(2)) if m else (stem, None)
        # A variant's base may live in a different pack.
        g = groups.setdefault((base_id, ext), {"base": None, "variants": {}})
        if var is None:
            g["base"] = rel
        else:
            g["variants"][var] = rel
    assets = []
    for (base_id, ext), g in sorted(groups.items()):
        entry = {"id": base_id, "kind": kind_of(g["base"] or next(iter(g["variants"].values()))), "path": g["base"] or ""}
        if g["base"]:
            p = os.path.join(root, g["base"])
            entry.update(size=os.path.getsize(p), hash=blake64(p) if hashes else "")
        if g["variants"]:
            entry["variants"] = [{"variant": v, "path": r, "size": os.path.getsize(os.path.join(root, r)), "hash": blake64(os.path.join(root, r)) if hashes else ""}
                                 for v, r in sorted(g["variants"].items())]
        assets.append(entry)
    return {
        "format": 1,
        "pack": pack,
        "name": info.get("name", pack),
        "description": info.get("description", ""),
        "kind": info.get("kind", "full"),
        "generated": datetime.date.today().isoformat(),
        "assets": assets,
        "data": sorted(a["path"] for a in assets if a["kind"] == "data" and a["path"]),
        "champions": [a["path"] for a in assets if a["kind"] == "champion" and a["path"]],  # [U-719]
        "loadouts": [loadout_json(l, pack) for l in info["loadouts"]],
    }


def check(root):
    p = os.path.join(root, "manifest.json")
    if not os.path.exists(p):
        print(f"{root}: no manifest.json (the game searches the pack on the disk)")
        return 1
    man = json.load(open(p, encoding="utf-8"))
    listed, bad = set(), 0
    for a in man["assets"]:
        for e in ([a] if a.get("path") else []) + a.get("variants", []):
            listed.add(e["path"])
            f = os.path.join(root, e["path"])
            if not os.path.exists(f):
                print(f"missing: {e['path']}")
                bad += 1
            elif os.path.getsize(f) != e["size"]:
                print(f"another size: {e['path']} ({os.path.getsize(f)} bytes, the manifest says {e['size']})")
                bad += 1
            elif blake64(f) != e["hash"]:
                print(f"another content: {e['path']}")
                bad += 1
    for rel in files_of(root):
        if rel not in listed:
            print(f"not in the manifest: {rel}")
            bad += 1
    print(f"{root}: {len(listed)} files listed, {bad} problems" + ("" if not bad else " — run tools/pack_index.py again"))
    return 1 if bad else 0


README = """Resource pack "{name}" ({pack}){desc}
Made for elemental-moba. A pack only changes looks and sounds — and, in data/, the game's numbers and rules (docs/making-a-pack.md).
Packs are used in ORDER (Options → Graphics, the lobby's step 3): the first pack that has a file wins; anything missing comes from
the next pack, then the version's pack, the map's pack and "default".

WHAT GOES WHERE (the same paths as resourcepacks/default/):
  champions/<id>/base/          icon.png, splash.png of a champion without a skin (<id> = its name, lower case, '_' for spaces)
  champions/<id>/skins/<skin>/  icon.png, splash.png, sounds/*.wav of a skin
  models3d/<id>.glb             3D models (<champion>__<skin>.glb a skin's, <id>_lod.glb far away)
  models3d/<id>_01.glb …        numbered VARIANTS of a model: the game key variant.<id> = 02, 01, base picks the order
  textures/                     the ground: one picture per surface (grass, sand, lava, bush …; *.png / *.bmp)
  icons/skills|items|stats|…/   icons (<slug>.png: "Fire Lord's Mantle" → fire_lords_mantle)
  screens/                      menu, loading, victory, defeat pictures
  cursors/                      the mouse cursor (tools/art/cursors.py): <look>_<px>.png (normal, attack, ally, aim, unavailable;
                                32 48 64 96 px), click_0 … click_3.png (a click's spark), cursors.txt (each look's hotspot)
  sounds/ (fx, ui, world, …)    sound effects (*.wav / *.ogg)
  music/                        menu.wav, match.wav
  fonts/                        *.ttf
  data/*.txt, data/*.json       version lines (rules, items, units, mode blocks, patches) used while this is one of the lobby's packs
  champions_data/<id>.champ     champions this pack CARRIES (own-champion files, docs/champion-file.md): they play only while this is
                                one of the lobby's packs (the server sends them to every player)
  pack.txt                      name = …, description = …, kind = …, author = …, loadout = <a game loadout line> (one per line)
  manifest.json                 written by tools/pack_index.py (run it after every change: an old one makes the game search the disk)

THIS PACK HAS:
{have}{own}"""
# [U-719] the pack's own notes: everything from this line on in its README.txt is kept when the README is written again
OWN_NOTES = "---- the pack's own notes (kept by tools/pack_index.py --readme) ----"


def write_readme(root, man):
    count = {}
    for a in man["assets"]:
        top = a["id"].split("/", 1)[0] if "/" in a["id"] else "(the pack's folder)"
        count[top] = count.get(top, 0) + (1 if a.get("path") else 0) + len(a.get("variants", []))
    have = "".join(f"  {k + '/':<30}{v} files\n" for k, v in sorted(count.items())) or "  (nothing yet)\n"
    variants = [a["id"] for a in man["assets"] if a.get("variants")]
    if variants:
        have += "  variants of: " + ", ".join(variants) + "\n"
    if man["loadouts"]:
        have += "  game loadouts: " + ", ".join(l["name"] for l in man["loadouts"]) + "\n"
    if n := sum(1 for a in man["assets"] if a["kind"] == "champion"):  # [U-719]
        have += f"  champions it carries: {n}\n"
    desc = f"\n{man['description']}" if man["description"] else ""
    path = os.path.join(root, "README.txt")
    old = open(path, encoding="utf-8").read() if os.path.exists(path) else ""
    own = "\n" + old[old.index(OWN_NOTES):] if OWN_NOTES in old else ""  # [U-719]
    with open(path, "w", encoding="utf-8") as f:
        f.write(README.format(name=man["name"], pack=man["pack"], desc=desc, have=have, own=own))


def sources(order, kind):
    """for every asset of these folders (in the game's order), the pack it comes from — the first that has it"""
    seen = {}
    for d in order:
        if not os.path.isdir(d):
            print(f"(no folder {d})")
            continue
        for rel in files_of(d):
            if (kind and kind_of(rel) != kind) or rel in seen:
                continue
            seen[rel] = d
    by = {}
    for rel, d in sorted(seen.items()):
        print(f"{rel:<70} <- {d}")
        by[d] = by.get(d, 0) + 1
    print("\n" + "\n".join(f"{n:>6} files from {d}" for d, n in by.items()))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("pack", nargs="?")
    ap.add_argument("--check", action="store_true")
    ap.add_argument("--readme", action="store_true")
    ap.add_argument("--readme-only", action="store_true")
    ap.add_argument("--sources")
    ap.add_argument("--map", default="elemental_world")
    ap.add_argument("--version", default="")
    ap.add_argument("--kind", default="")
    a = ap.parse_args()
    if a.sources is not None:
        order = [os.path.join("resourcepacks", p.strip()) for p in a.sources.split(",") if p.strip() and p.strip() != "default"]
        if a.version:
            order.append(os.path.join("versions", a.version, "pack"))
        order += [os.path.join("resourcepacks", "map_" + a.map), os.path.join("resourcepacks", "default")]
        return sources(order, a.kind)
    if not a.pack or not os.path.isdir(a.pack):
        ap.error("give a pack folder")
    if a.check:
        return check(a.pack)
    man = build(a.pack, hashes=not a.readme_only)  # (a README needs no hashes: the default pack is 1.3 GB)
    if a.readme_only:
        write_readme(a.pack, man)
        print(f"{a.pack}/README.txt")
        return 0
    with open(os.path.join(a.pack, "manifest.json"), "w", encoding="utf-8") as f:
        json.dump(man, f, indent=1, ensure_ascii=False)
        f.write("\n")
    if a.readme:
        write_readme(a.pack, man)
    nv = sum(len(x.get("variants", [])) for x in man["assets"])
    print(f"{a.pack}/manifest.json: {len(man['assets'])} assets, {nv} variants, {len(man['data'])} data files, {len(man['champions'])} champions, {len(man['loadouts'])} game loadouts")
    return 0


if __name__ == "__main__":
    sys.exit(main())
