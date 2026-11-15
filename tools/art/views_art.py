#!/usr/bin/env python3
"""[U-667] Reference pictures for the real 3D models: the same character / unit as its front picture, seen from the BACK and from the
SIDE (and the minions in each nation's colours), made by the local ComfyUI (FLUX.2 klein 9B, the front picture as the edit reference).
Nothing leaves this computer. art_model_blender.py builds a body's depth from the side picture and paints its back and sides from
them (a body that is not the front picture mirrored).

    EM_LOCK=<test.lock> python3 tools/art/views_art.py <kind> [id,id]     (ComfyUI must run; existing pictures are kept)
    kinds: champions (art/raw/champion_front → champion_back, champion_side), mobs (mob_front → mob_back, mob_side),
           minions (mob_front/minion_* → minion_front/minion_*_fire|_earth, then their minion_back, minion_side)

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
NATIONS = {
    "fire": "Recolour this soldier for the Fire Nation: deep red and gold cloth, dark red lacquered armour plates, gold trim, keep everything else the same, " + LOOK,
    "earth": "Recolour this soldier for the Earth Kingdom: green and tan cloth, bronze and dark green armour plates, keep everything else the same, " + LOOK,
}
LOCAL_ONLY = {"aatrox", "taliyah"}  # (other games' champions: never made here)


def upload(path):
    """the picture into ComfyUI's input folder (its name there back)"""
    bnd = uuid.uuid4().hex
    name = f"em_{uuid.uuid4().hex[:8]}_{path.name}"
    body = (f"--{bnd}\r\nContent-Disposition: form-data; name=\"image\"; filename=\"{name}\"\r\nContent-Type: image/png\r\n\r\n").encode() \
        + path.read_bytes() + f"\r\n--{bnd}\r\nContent-Disposition: form-data; name=\"overwrite\"\r\n\r\ntrue\r\n--{bnd}--\r\n".encode()
    req = urllib.request.Request(URL + "/upload/image", data=body, headers={"Content-Type": f"multipart/form-data; boundary={bnd}"})
    return json.loads(urllib.request.urlopen(req, timeout=60).read())["name"]


def graph(ref, outs, w, h, steps):
    """the front picture as the reference latent of every edit; outs: [(prompt, seed)] → SaveImage nodes s0, s1 …"""
    g = {
        "1": {"class_type": "UnetLoaderGGUF", "inputs": {"unet_name": "flux-2-klein-9b-Q8_0.gguf"}},
        "2": {"class_type": "CLIPLoaderGGUF", "inputs": {"clip_name": "Qwen3-8B-Q8_0.gguf", "type": "flux2"}},
        "5": {"class_type": "VAELoader", "inputs": {"vae_name": "flux2-vae.safetensors"}},
        "10": {"class_type": "LoadImage", "inputs": {"image": ref}},
        "12": {"class_type": "VAEEncode", "inputs": {"pixels": ["10", 0], "vae": ["5", 0]}},
        "4": {"class_type": "CLIPTextEncode", "inputs": {"text": "text, watermark, several views, cropped, extra limbs", "clip": ["2", 0]}},
        "6": {"class_type": "EmptyFlux2LatentImage", "inputs": {"width": w, "height": h, "batch_size": 1}},
    }
    for i, (prompt, seed) in enumerate(outs):
        g[f"p{i}"] = {"class_type": "CLIPTextEncode", "inputs": {"text": prompt, "clip": ["2", 0]}}
        g[f"r{i}"] = {"class_type": "ReferenceLatent", "inputs": {"conditioning": [f"p{i}", 0], "latent": ["12", 0]}}
        g[f"k{i}"] = {"class_type": "KSampler", "inputs": {"model": ["1", 0], "positive": [f"r{i}", 0], "negative": ["4", 0], "latent_image": ["6", 0],
                                                         "seed": seed, "steps": steps, "cfg": 1.0, "sampler_name": "euler", "scheduler": "simple", "denoise": 1.0}}
        g[f"d{i}"] = {"class_type": "VAEDecode", "inputs": {"samples": [f"k{i}", 0], "vae": ["5", 0]}}
        g[f"s{i}"] = {"class_type": "SaveImage", "inputs": {"images": [f"d{i}", 0], "filename_prefix": f"em_view{i}"}}
    return g


def make(src, outs, w=768, h=1024, steps=8):
    """outs: [(dst, prompt, seed)] — edited pictures of `src` in one ComfyUI job"""
    ref = upload(src)
    body = json.dumps({"prompt": graph(ref, [(p, s) for _, p, s in outs], w, h, steps)}).encode()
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
            if pic.stem not in LOCAL_ONLY:
                out.append((pic, [(RAW / f"{pre}_{v}" / pic.name, p, seed0 + i) for v, p in VIEWS.items()]))
    elif kind == "minions":
        for i, pic in enumerate(sorted((RAW / "mob_front").glob("minion_*.png"))):
            fronts = [(RAW / "minion_front" / f"{pic.stem}_{n}.png", p, 4500 + i) for n, p in NATIONS.items()]
            out.append((pic, fronts))
            out += [(f, [(RAW / f"minion_{v}" / f.name, p, 4600 + i) for v, p in VIEWS.items()]) for f, _, _ in fronts]
    return out


def main():
    if sys.argv[1] == "one":  # (inside the lock) one source picture: its missing views
        src, outs = Path(sys.argv[2]), json.loads(sys.argv[3])
        make(src, [(Path(d), p, s) for d, p, s in outs])
        return
    only = set(filter(None, (sys.argv[2] if len(sys.argv) > 2 else "").split(",")))
    lock = os.environ.get("EM_LOCK")
    for src, outs in jobs(sys.argv[1]):
        if only and src.stem not in only:
            continue
        missing = [(str(d), p, s) for d, p, s in outs if not d.exists()]
        if not missing:
            continue
        if not src.exists():
            sys.exit(f"missing {src}")
        cmd = [sys.executable, __file__, "one", str(src), json.dumps(missing)]
        subprocess.run(["flock", lock, *cmd] if lock else cmd, check=True)


if __name__ == "__main__":
    main()
