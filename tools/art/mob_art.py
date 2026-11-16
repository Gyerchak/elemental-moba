#!/usr/bin/env python3
"""[U-520] Monsters and minions get what champions have: full-body art (local ComfyUI) in art/raw/mob_front/<id>.png; [U-667] their 3D
models (.glb) are made from it by tools/art/art_models.py, like the champions'.

    python3 tools/art/mob_art.py            (ComfyUI must run: ~/ComfyUI/start-comfyui.sh; existing pictures are kept)

Everything stays on this computer. Structures keep their own models.
"""
import json
import os
import shutil
import time
import urllib.request
import uuid
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
RAW = ROOT / "art" / "raw" / "mob_front"
URL = "http://127.0.0.1:8188"
STYLE = "stylized fantasy game art, clean shapes, painterly, high detail, Eastern fantasy world of four elements"
MOBS = {
    "wandering_spirit": "a small glowing forest spirit, soft translucent body, round head",
    "spirit_wolf": "a wolf spirit standing upright on its hind legs, pale blue fur",
    "cursed_spirit": "a thin cursed spirit in tattered dark robes, glowing eyes",
    "angry_beast": "a huge angry horned beast standing on two legs, thick brown fur",
    "bandit": "a human bandit with a curved sword, patched leather armour, hood",
    "bandit_archer": "a human bandit archer with a bow, patched leather armour, hood",
    "face_stealer": "a tall faceless spirit with many masks, long dark body",
    "platypus_bear": "a big platypus bear creature standing on two legs, duck bill, brown fur",
    "knowledge_seeker": "a small fox spirit scholar standing upright carrying scrolls",
    "dark_spirit": "a towering shadow spirit made of black smoke and flowing ink, a pale white mask-like face with glowing violet eyes, long whip-like tendrils instead of arms, violet light in cracks of its body",  # [U-564]
    "swamp_monster": "a monster made of vines, roots and swamp water, huge arms",
    "lion_turtle": "an ancient lion turtle creature standing upright, stone shell, lion mane",
    "sun_dragons": "a red and gold eastern dragon standing upright, coiled, fiery mane",
    "minion_melee": "a small armoured foot soldier with a spear",
    "minion_ranged": "a small robed soldier with a short bow",
    "minion_siege": "a stocky soldier carrying a heavy stone launcher on the back",
    "minion_super": "a large heavily armoured soldier with a big hammer",
}


def graph(prompt, prefix, seed):
    return {
        "1": {"class_type": "UnetLoaderGGUF", "inputs": {"unet_name": "flux-2-klein-4b-Q8_0.gguf"}},
        "2": {"class_type": "CLIPLoaderGGUF", "inputs": {"clip_name": "Qwen3-4B-Q8_0.gguf", "type": "flux2"}},
        "5": {"class_type": "VAELoader", "inputs": {"vae_name": "flux2-vae.safetensors"}},
        "3": {"class_type": "CLIPTextEncode", "inputs": {"text": prompt, "clip": ["2", 0]}},
        "4": {"class_type": "CLIPTextEncode", "inputs": {"text": "text, watermark, multiple views, cropped", "clip": ["2", 0]}},
        "6": {"class_type": "EmptyLatentImage", "inputs": {"width": 768, "height": 1024, "batch_size": 1}},
        "7": {"class_type": "KSampler", "inputs": {"model": ["1", 0], "positive": ["3", 0], "negative": ["4", 0], "latent_image": ["6", 0], "seed": seed,
                                                   "steps": 9, "cfg": 1.0, "sampler_name": "euler", "scheduler": "simple", "denoise": 1.0}},
        "8": {"class_type": "VAEDecode", "inputs": {"samples": ["7", 0], "vae": ["5", 0]}},
        "9": {"class_type": "SaveImage", "inputs": {"images": ["8", 0], "filename_prefix": prefix}},
    }


def art():
    RAW.mkdir(parents=True, exist_ok=True)
    out_dir = Path(os.environ.get("EM_COMFY_OUT", Path.home() / "ComfyUI" / "output"))  # ComfyUI's --output-directory
    for n, (mid, what) in enumerate(MOBS.items()):
        dst = RAW / f"{mid}.png"
        if dst.exists():
            continue
        prompt = f"full body character design sheet, front view, standing straight, whole body visible, {what}, plain flat white background, even lighting, {STYLE}"
        prefix = f"em_mob_{mid}_{uuid.uuid4().hex[:6]}"
        body = json.dumps({"prompt": graph(prompt, prefix, 1000 + n)}).encode()
        urllib.request.urlopen(urllib.request.Request(URL + "/prompt", data=body, headers={"Content-Type": "application/json"}), timeout=60)
        for _ in range(240):
            time.sleep(2)
            found = sorted(out_dir.glob(prefix + "*.png"))
            if found:
                time.sleep(0.5)  # (ComfyUI may still be writing it)
                shutil.move(str(found[0]), dst)
                print("art", mid, flush=True)
                break
        else:
            raise SystemExit(f"no picture for {mid}")


if __name__ == "__main__":
    art()
