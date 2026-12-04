#!/usr/bin/env python3
"""[U-667] Reference pictures for the real 3D models: the same character / unit as its front picture, seen from the BACK and from the
SIDE (and the minions in each nation's colours), made by the local ComfyUI (FLUX.2 klein 9B, the front picture as the edit reference).
Nothing leaves this computer. art_model_blender.py builds a body's depth from the side picture and paints its back and sides from
them (a body that is not the front picture mirrored).

    EM_LOCK=<test.lock> python3 tools/art/views_art.py <kind> [id,id]     (ComfyUI must run; existing pictures are kept)
    kinds: champions (art/raw/champion_front → champion_back, champion_side), mobs (mob_front → mob_back, mob_side),
           minions (mob_front/minion_* → minion_front/minion_*_fire|_earth, then their minion_back, minion_side),
           companions (words → companion_side: the animal facing left; then companion_front, companion_back from it)

The side picture faces the picture's LEFT (we see the body's left side; its left = the body's front). Every source picture is one
ComfyUI job (its views made together: the model loads once) run through the shared test lock (rule 18).
"""
import json
import os
import subprocess
import sys
import time
import urllib.parse
import urllib.request
import uuid
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
RAW = Path(os.environ.get("EM_ART", ROOT / "art")) / "raw"
URL = "http://127.0.0.1:8188"
LOOK = "plain flat white background, even lighting, no ground, no shadow, no text, hand painted fantasy game art, the same art style"
VIEWS = {
    "back": "Show the same character from directly behind: back view, the whole body from head to feet, the same clothes, colours, hair, "
            "armour and proportions, the same height in the picture, standing straight, arms hanging slightly away from the body, " + LOOK,
    "side": "Show the same character from the side: a strict side profile view facing left, the whole body from head to feet, the same "
            "clothes, colours, hair, armour and proportions, the same height in the picture, standing straight, arms hanging down, " + LOOK,
}
# [avl-art] a front picture edited into an A-pose (art/raw/champion_hands holds the old one: tools/art/avl_batch3.py arms_out): its back
# view keeps the arms out the same way (a back view with hanging arms makes art_model_blender.trimmed() cut the arms off)
APOSE_BACK = VIEWS["back"].replace("standing straight, arms hanging slightly away from the body",
                                   "standing straight in the same A-pose: both arms held straight out to the sides, angled down like in the picture")
NATIONS = {
    "fire": "Recolour this soldier for the Fire Nation: deep red and gold cloth, dark red lacquered armour plates, gold trim, keep everything else the same, " + LOOK,
    "earth": "Recolour this soldier for the Earth Kingdom: green and tan cloth, bronze and dark green armour plates, keep everything else the same, " + LOOK,
}
# companions: their SIDE picture is made first (text to picture, facing left), then their front and back from it
ANIMAL_LOOK = "full body side view of one animal facing left, standing on four legs, the whole animal visible, " + LOOK.replace(", the same art style", "")
COMPANIONS = {
    "companion_sky_bison": "a huge gentle flying bison with thick fluffy white fur, a broad flat beaver-like tail, a brown arrow mark on its head, four short thick legs",
    "companion_polar_bear_dog": "a big strong polar bear dog, a bear-like dog with thick white fur, a black nose and dark eyes",
    "companion_monkey_cat": "a small slender monkey-cat with big ears, short tan fur, a pale belly and a long curled tail",
    # [avl-art6] eyeless and mole-like (its first pictures had red eyes and a boar's snout with two pink loops)
    "companion_shirshu": "a large shirshu, a heavy low mole-like beast with short dense violet-grey fur, NO EYES AT ALL (smooth fur where eyes "
                         "would be), a long narrow tapering snout that ends in a star-shaped ring of many short soft plump pink fleshy finger-like "
                         "feelers round the nose tip (a star-nosed mole's nose, not spikes), small round ears close to the head, broad front paws with long curved digging claws, a short thick tail",
    "companion_badgermole": "a huge badger-mole with brown fur, a white stripe down its head, small eyes and enormous digging claws",
    "companion_rhino_lizard": "a heavy rhino-like lizard with grey-green scales, a horn on its nose, a row of spines on its back and a thick tail",
    # [avl-art] standing (its first picture ran with the front legs in the air: the four-legged rig found no front legs)
    "companion_running_lizard": "a fast lean running lizard with long legs, orange-brown scales, a frill behind its head and a long tail, "
                                "standing still with all four feet flat on the ground",
    "companion_deer_cat": "a graceful deer-cat with small antlers, tan fur with pale spots, cat paws and a long tail",
    "companion_dragon": "a red eastern dragon with golden horns, a golden mane, a long body, four clawed legs and a long tail",
}
ANIMAL_VIEWS = {
    "front": "Show the same animal from directly in front: front view, the whole animal, the same fur, colours and proportions, standing on "
             "four legs, " + LOOK,
    "back": "Show the same animal from directly behind: back view, the whole animal, the same fur, colours and proportions, standing on "
            "four legs, " + LOOK,
}
# [avl-art6] what an animal's front / back view must keep (the shirshu's first front view drew it eyes)
VIEW_NOTE = {"companion_shirshu": "no eyes at all, smooth fur where eyes would be, the star of soft plump pink finger-like feelers on "
                                  "the snout tip (a star-nosed mole's nose, not spikes)"}
VIEW_NOTE["nyla"] = VIEW_NOTE["companion_shirshu"]


def animal_views(cid):
    """[avl-art6] an animal's front / back view words (+ its VIEW_NOTE)"""
    return {v: p + (", " + VIEW_NOTE[cid] if cid in VIEW_NOTE else "") for v, p in ANIMAL_VIEWS.items()}


def upload(path):
    """the picture into ComfyUI's input folder (its name there back)"""
    bnd = uuid.uuid4().hex
    name = f"em_{uuid.uuid4().hex[:8]}_{path.name}"
    body = (f"--{bnd}\r\nContent-Disposition: form-data; name=\"image\"; filename=\"{name}\"\r\nContent-Type: image/png\r\n\r\n").encode() \
        + path.read_bytes() + f"\r\n--{bnd}\r\nContent-Disposition: form-data; name=\"overwrite\"\r\n\r\ntrue\r\n--{bnd}--\r\n".encode()
    req = urllib.request.Request(URL + "/upload/image", data=body, headers={"Content-Type": f"multipart/form-data; boundary={bnd}"})
    return json.loads(urllib.request.urlopen(req, timeout=60).read())["name"]


def graph(ref, outs, w, h, steps, ref2=None):
    """the front picture as the reference latent of every edit (ref None: a new picture from the words alone); outs: [(prompt, seed)]
    → SaveImage nodes s0, s1 …; [avl-art6] ref2: a second reference picture (another figure the edit shows too: June's shirshu)"""
    g = {
        "1": {"class_type": "UnetLoaderGGUF", "inputs": {"unet_name": "flux-2-klein-9b-Q8_0.gguf"}},
        "2": {"class_type": "CLIPLoaderGGUF", "inputs": {"clip_name": "Qwen3-8B-Q8_0.gguf", "type": "flux2"}},
        "5": {"class_type": "VAELoader", "inputs": {"vae_name": "flux2-vae.safetensors"}},
        "4": {"class_type": "CLIPTextEncode", "inputs": {"text": "text, watermark, several views, cropped, extra limbs", "clip": ["2", 0]}},
        "6": {"class_type": "EmptyFlux2LatentImage", "inputs": {"width": w, "height": h, "batch_size": 1}},
    }
    if ref:
        g["10"] = {"class_type": "LoadImage", "inputs": {"image": ref}}
        g["12"] = {"class_type": "VAEEncode", "inputs": {"pixels": ["10", 0], "vae": ["5", 0]}}
    if ref and ref2:
        g["20"] = {"class_type": "LoadImage", "inputs": {"image": ref2}}
        g["22"] = {"class_type": "VAEEncode", "inputs": {"pixels": ["20", 0], "vae": ["5", 0]}}
    for i, (prompt, seed) in enumerate(outs):
        g[f"p{i}"] = {"class_type": "CLIPTextEncode", "inputs": {"text": prompt, "clip": ["2", 0]}}
        g[f"r{i}"] = {"class_type": "ReferenceLatent", "inputs": {"conditioning": [f"p{i}", 0]} | ({"latent": ["12", 0]} if ref else {})}
        pos = f"r{i}"
        if ref and ref2:  # (the second reference chained after the first)
            g[f"q{i}"] = {"class_type": "ReferenceLatent", "inputs": {"conditioning": [f"r{i}", 0], "latent": ["22", 0]}}
            pos = f"q{i}"
        g[f"k{i}"] = {"class_type": "KSampler", "inputs": {"model": ["1", 0], "positive": [pos, 0], "negative": ["4", 0], "latent_image": ["6", 0],
                                                         "seed": seed, "steps": steps, "cfg": 1.0, "sampler_name": "euler", "scheduler": "simple", "denoise": 1.0}}
        g[f"d{i}"] = {"class_type": "VAEDecode", "inputs": {"samples": [f"k{i}", 0], "vae": ["5", 0]}}
        g[f"s{i}"] = {"class_type": "SaveImage", "inputs": {"images": [f"d{i}", 0], "filename_prefix": f"em_view{i}"}}
    return g


def make(src, outs, w=768, h=1024, steps=8, src2=None):
    """outs: [(dst, prompt, seed)] — edited pictures of `src` in one ComfyUI job (src None: new pictures from the words); [avl-art6]
    src2: a second reference picture"""
    ref = upload(src) if src else None
    body = json.dumps({"prompt": graph(ref, [(p, s) for _, p, s in outs], w, h, steps, upload(src2) if src and src2 else None)}).encode()
    req = urllib.request.Request(URL + "/prompt", data=body, headers={"Content-Type": "application/json"})
    pid = json.loads(urllib.request.urlopen(req, timeout=60).read())["prompt_id"]
    for _ in range(1800):
        time.sleep(1)
        hist = json.loads(urllib.request.urlopen(f"{URL}/history/{pid}", timeout=30).read())
        if pid not in hist:
            continue
        for i, (dst, _, _) in enumerate(outs):
            im = (hist[pid].get("outputs", {}).get(f"s{i}", {}).get("images") or [None])[0]
            if im is None:
                raise SystemExit(f"no picture for {dst}: {json.dumps(hist[pid].get('status'))[:2000]}")
            q = urllib.parse.urlencode({"filename": im["filename"], "subfolder": im["subfolder"], "type": im["type"]})
            dst.parent.mkdir(parents=True, exist_ok=True)
            dst.write_bytes(urllib.request.urlopen(f"{URL}/view?{q}", timeout=60).read())
            print(dst.relative_to(RAW), flush=True)
        return
    raise SystemExit(f"timed out: {src}")


def jobs(kind):
    """[(source picture, [(dst, prompt, seed)])] in the order they must be made (a minion's nation picture before its views)"""
    out = []
    if kind in ("champions", "mobs"):
        folder, pre, seed0 = ("champion_front", "champion", 4100) if kind == "champions" else ("mob_front", "mob", 4300)
        for i, pic in enumerate(sorted((RAW / folder).glob("*.png"))):
            apose = (RAW / "champion_hands" / pic.name).exists() and kind == "champions"  # [avl-art]
            out.append((pic, [(RAW / f"{pre}_{v}" / pic.name, APOSE_BACK if apose and v == "back" else p, seed0 + i) for v, p in VIEWS.items()]))
    elif kind == "companions":  # (the side picture first, then its front and back)
        for i, (cid, look) in enumerate(COMPANIONS.items()):
            side = RAW / "companion_side" / f"{cid}.png"
            out.append((None, [(side, f"{look}, {ANIMAL_LOOK}", 4700 + i)]))
            out.append((side, [(RAW / f"companion_{v}" / f"{cid}.png", p, 4800 + i) for v, p in animal_views(cid).items()]))
    elif kind == "minions":
        for i, pic in enumerate(sorted((RAW / "mob_front").glob("minion_*.png"))):
            fronts = [(RAW / "minion_front" / f"{pic.stem}_{n}.png", p, 4500 + i) for n, p in NATIONS.items()]
            out.append((pic, fronts))
            out += [(f, [(RAW / f"minion_{v}" / f.name, p, 4600 + i) for v, p in VIEWS.items()]) for f, _, _ in fronts]
    return out


def main():
    if sys.argv[1] == "one":  # (inside the lock) one source picture: its missing views
        src, outs = (Path(sys.argv[2]) if sys.argv[2] != "-" else None), json.loads(sys.argv[3])
        size = (1024, 768) if src is None else (768, 768) if "companion" in sys.argv[3] else (768, 1024)  # (animals: wide)
        make(src, [(Path(d), p, s) for d, p, s in outs], *size)
        return
    only = set(filter(None, (sys.argv[2] if len(sys.argv) > 2 else "").split(",")))
    lock = os.environ.get("EM_LOCK")
    for src, outs in jobs(sys.argv[1]):
        if only and (src or outs[0][0]).stem not in only:
            continue
        missing = [(str(d), p, s) for d, p, s in outs if not d.exists()]
        if not missing:
            continue
        if src and not src.exists():
            sys.exit(f"missing {src}")
        cmd = [sys.executable, __file__, "one", str(src) if src else "-", json.dumps(missing)]
        subprocess.run(["flock", lock, *cmd] if lock else cmd, check=True)


if __name__ == "__main__":
    main()
