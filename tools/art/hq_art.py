#!/usr/bin/env python3
"""[U-521][U-525] Better art from the local ComfyUI (FLUX.2 klein 9B): map textures for the default pack and an alternative pack,
champion icons and splash arts. Nothing leaves this computer.

    EM_COMFY_OUT=<ComfyUI's --output-directory> python3 tools/art/hq_art.py [textures,alt,icons,splash]    (existing pictures are kept)
    python3 tools/art/hq_art.py install      (copies them, at the game's sizes, into the packs)
    … hq_art.py cards                         [U-667] the 3D foliage's pictures (art/raw/cards: leaves, needles, bush, grass, bark)
    … hq_art.py own [id,id]                   [U-709] the own champions of OWN: front picture, icon, splash (then views_art.py, art_models.py)
    … hq_art.py avatar [id,id]                [U-719] the same for the Avatar Legends pack (AVATAR); … install avatar [id,id]: into that pack
"""
import json
import os
import re
import shutil
import subprocess
import sys
import time
import urllib.request
import uuid
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[2]
RAW = ROOT / "art" / "raw" / "hq"
PACK = ROOT / "resourcepacks" / "default"
ALT = ROOT / "resourcepacks" / "autumn_realm"
URL = "http://127.0.0.1:8188"
OUT = Path(os.environ.get("EM_COMFY_OUT", Path.home() / "ComfyUI" / "output"))
TEX = {
    "grass": "lush short green grass with small variations, tiny clover", "dirt": "dry cracked brown earth with small stones", "forest_path": "uniform packed brown earth with small pebbles and a few small leaves spread evenly, no path shape, no edges, no border",
    "stone_road": "old fitted cobblestone road, worn stones", "structure_stone": "floor of plain large grey stone slabs of equal size in a regular grid, no carvings, no border", "structure_wood": "dark wooden floor boards all running in one direction, no border, no frame",
    "sand": "fine desert sand with soft wind ripples", "shallow_water": "clear shallow water over pebbles with soft caustics", "deep_water": "deep dark blue sea water, soft waves",
    "lava": "molten lava with dark crust and glowing cracks", "glacier": "blue-white glacier ice with deep cracks", "ice": "smooth pale blue frozen ice sheet with soft faint white veins, low contrast", "snow": "fresh soft snow",
    "wood": "weathered wooden planks all running in one direction, small nails, no border", "rock_wall": "rough grey rock surface", "mud": "wet dark mud with footprints", "ash": "grey volcanic ash ground", "burned": "scorched burned ground, charcoal",
    "tree_canopy": "dense tree canopy from straight above, layered green leaves", "bush": "dense green bush leaves from straight above",
    "swamp_water": "murky shallow swamp water, dark olive brown, drifts of duckweed, a few dead leaves", "basalt": "cooled black volcanic basalt rock, cracked plates, fine pores",  # [U-638] (without ComfyUI: tools/art/place_textures.py)
}
ALT_LOOK = {
    "grass": "autumn meadow, short golden and rust grass, fallen red leaves", "dirt": "dark reddish earth with small stones", "forest_path": "forest path covered with orange fallen leaves",
    "stone_road": "mossy old cobblestone road with leaves", "structure_stone": "floor of plain red sandstone slabs of equal size in a regular grid, no carvings, no border", "structure_wood": "weathered reddish floor boards all running in one direction, no border",
    "sand": "pale grey dune sand", "shallow_water": "shallow amber river water over dark pebbles", "deep_water": "deep teal water with soft waves",
    "lava": "molten lava with black crust", "glacier": "pale frosted glacier ice", "ice": "smooth pale grey frozen ice with soft faint veins, low contrast", "snow": "thin fresh snow evenly covering the ground, soft white with faint grey shadows, no earth showing",
    "wood": "old dark planks all running in one direction, no border", "rock_wall": "dark mossy rock surface", "mud": "wet reddish mud", "ash": "dark ash with embers", "burned": "scorched ground with red embers",
    "tree_canopy": "autumn tree canopy from straight above, red and orange leaves", "bush": "autumn bush from straight above, orange and red leaves",
    "swamp_water": "murky brown swamp water with fallen orange leaves", "basalt": "dark grey cooled lava rock with rust coloured cracks",  # [U-638]
}
STYLE = "hand painted fantasy game art, rich detail, confident brush work, cinematic light, Eastern fantasy world of the four elements, one original character, no text, no letters, no logo, no frame"


def graph(prompt, w, h, prefix, seed):
    return {
        "1": {"class_type": "UnetLoaderGGUF", "inputs": {"unet_name": "flux-2-klein-9b-Q8_0.gguf"}},
        "2": {"class_type": "CLIPLoaderGGUF", "inputs": {"clip_name": "Qwen3-8B-Q8_0.gguf", "type": "flux2"}},
        "5": {"class_type": "VAELoader", "inputs": {"vae_name": "flux2-vae.safetensors"}},
        "3": {"class_type": "CLIPTextEncode", "inputs": {"text": prompt, "clip": ["2", 0]}},
        "4": {"class_type": "CLIPTextEncode", "inputs": {"text": "text, letters, watermark, signature, logo, frame", "clip": ["2", 0]}},
        "6": {"class_type": "EmptyLatentImage", "inputs": {"width": w, "height": h, "batch_size": 1}},
        "7": {"class_type": "KSampler", "inputs": {"model": ["1", 0], "positive": ["3", 0], "negative": ["4", 0], "latent_image": ["6", 0], "seed": seed,
                                                   "steps": 12, "cfg": 1.0, "sampler_name": "euler", "scheduler": "simple", "denoise": 1.0}},
        "8": {"class_type": "VAEDecode", "inputs": {"samples": ["7", 0], "vae": ["5", 0]}},
        "9": {"class_type": "SaveImage", "inputs": {"images": ["8", 0], "filename_prefix": prefix}},
    }


def make(dst, prompt, w, h, seed):
    if dst.exists():
        return
    dst.parent.mkdir(parents=True, exist_ok=True)
    for attempt in range(4):  # the graphics card may run out of memory for a moment (another program): just try again
        prefix = "emhq_" + uuid.uuid4().hex[:10]
        body = json.dumps({"prompt": graph(prompt, w, h, prefix, seed)}).encode()
        urllib.request.urlopen(urllib.request.Request(URL + "/prompt", data=body, headers={"Content-Type": "application/json"}), timeout=60)
        for _ in range(240):
            time.sleep(1)
            found = sorted(OUT.glob(prefix + "*.png"))
            if found:
                time.sleep(0.2)
                shutil.move(str(found[0]), dst)
                print(dst.relative_to(RAW.parent), flush=True)
                return
        print(f"no picture for {dst.name}, try {attempt + 2}", flush=True)
    print(f"GAVE UP on {dst}", flush=True)


def champions():
    out = subprocess.run([str(ROOT / "build" / "dump_content")], capture_output=True, text=True, check=True).stdout
    champs, skills = {}, {}
    for line in out.splitlines():
        f = line.split("\t") + [""] * 5
        if f[0] == "champion":
            champs[f[1]] = (f[2], f[3], f[4])
        elif f[0] == "skill" and f[1] not in skills:
            skills[f[1]] = f[3]
    return champs


NATION = {"Fire": "deep red and gold clothes of the fire nation, flames around the hands", "Water": "blue and white clothes of the water tribes, flowing water and ice around the hands",
          "Earth": "green and brown clothes of the earth kingdom, stone and dust rising", "Air": "saffron yellow and orange clothes of the air nomads, swirling wind around the hands",
          "Non-bender": "grey steel armour with purple cloth, no magic, weapons and tools"}

# [U-521] each champion is one person: age, face, hair, what makes them unlike the others (the colours of the nation stay, as on the model)
PERSON = {  # [U-769] (the rows of the built-in champions left with them: the archive of U-769)
}


# [U-667] foliage card pictures (name: what): the leaves are cut out of their white background by tools/art/foliage.py
CARDS = {
    "leaves": "a dense cluster of broad green tree leaves on thin twigs filling the whole picture, seen from the side, lush summer greens "
              "with yellow-green sunlit tips and darker shaded leaves inside",
    "needles": "a dense spray of dark green pine needles on a branch filling the whole picture, seen from above",
    "bush": "a round dense clump of small glossy dark green bush leaves filling the whole picture",
    "grass": "a tuft of long wild grass blades standing up from one point, side view, fresh green and yellow-green blades",
    "bark": "seamless tileable flat texture of brown tree bark with deep vertical furrows, even lighting, no shadows, filling the whole "
            "picture, hand painted fantasy game texture",
}


# [U-709] own champions (custom_champions/<id>.champ): (look, the action of the splash, its place). Each look comes from one of our
# nations or spirits. [U-769] the twelve of docs/own-champions.md left the game (their rows: the archive of U-769); add rows for new ones
OWN = {
}
# [U-709] the look of the game art (painterly, a readable silhouette, glowing bending): style words only, no other game's pictures
OWN_STYLE = "painterly stylised rendering, bold readable silhouette, glowing bending effects, dramatic warm and cool light"

# [U-719] the Avatar Legends pack (resourcepacks/avatar_legends, research/avatar-legends-design.md "Look"): fan renditions of the series'
# characters made from these WORDS only (no frame of the shows and no other picture is ever a reference): (look, the action of the
# splash, its place). The pictures then go into the pack (hq_art.py install avatar).
AVATAR = {
    "aang": ("Aang from Avatar The Last Airbender, a twelve-year-old boy, small and thin, a shaved head with a light blue arrow tattoo from "
             "his forehead over the top of his head, big grey eyes, a friendly smile, a saffron-yellow long-sleeved tunic and trousers with "
             "maroon-orange sashes and a yellow collar cape, a wooden prayer-bead necklace, bare feet, holding a tall wooden glider staff "
             "upright in one hand",
             "riding a spinning ball of air with one arm out, wind swirling around him",
             "the ruins of the Southern Air Temple on a mountain peak above the clouds"),
    "korra": ("Korra from The Legend of Korra, a strong athletic seventeen-year-old young woman with deep tan skin, bright blue eyes, long "
              "dark brown hair in a high ponytail with two looped strands framing her face, a sleeveless dark blue Water Tribe top with a "
              "white fur-trimmed band, loose blue-grey trousers, dark blue wrist guards, brown boots",
              "throwing a punch of water in a boxing stance while fire, rock and wind swirl around her",
              "a glowing pro-bending arena by the bay of Republic City at night"),
    "toph_beifong": ("Toph Beifong from Avatar The Last Airbender, a tiny twelve-year-old girl, black hair in a bun held by a green "
                     "headband with long bangs over her face, pale milky green blind eyes, a smug grin, a green and cream layered Earth "
                     "Kingdom tunic with a dark green belt and wrist wraps, rolled-up cream trousers, bare feet",
                     "stamping her bare foot as huge rock pillars burst up out of the ground around her",
                     "a rocky canyon arena with stone stands"),
    "zuko": ("Zuko from Avatar The Last Airbender, a lean sixteen-year-old young man, a red burn scar around his left eye, golden eyes, "
             "black hair in a high ponytail, a dark red and black Fire Nation tunic with gold trim, dark trousers and boots, two curved "
             "dao swords on his back",
             "slashing with two dao swords wreathed in fire in a duel stance",
             "the courtyard of a Fire Nation palace with red banners at sunset"),
    "katara": ("Katara from Avatar The Last Airbender, a fourteen-year-old girl with brown skin, blue eyes, long dark brown hair in a "
               "single braid with two hair loops at her temples, a blue Water Tribe dress with white fur trim, dark leggings and boots, "
               "a blue choker necklace with a carved pendant, a water pouch on her hip",
               "raising a great curling wave of water with both arms, glowing healing water around one hand",
               "frozen walls of ice of a northern city under a full moon"),
    "azula": ("Azula from Avatar The Last Airbender, a tall slim fourteen-year-old princess, pale skin, sharp golden eyes, black hair in "
              "a topknot held by a golden flame crown with two loose bangs, dark red and black Fire Nation armour with gold shoulder "
              "plates, black boots, a cold confident smirk",
              "shooting blue fire from one hand and crackling lightning from two pointed fingers of the other",
              "a burning city under a red sky with a huge comet"),
    "iroh": ("Iroh from Avatar The Last Airbender, a short heavy round old man with a big belly, grey hair in a small topknot, a grey "
             "beard and sideburns, kind amber eyes, a plain green and brown traveller's robe with a dark sash, holding a small tea cup",
             "breathing a great stream of fire like a dragon",
             "the outer wall of a huge city under siege, smoke and dust in the air"),
    "sokka": ("Sokka from Avatar The Last Airbender, a fifteen-year-old boy with brown skin and blue eyes, a short wolf-tail topknot "
              "with shaved sides, a dark blue Water Tribe tunic with white fur trim, dark trousers and boots, a boomerang at his belt and "
              "a black sword on his back",
              "throwing his boomerang with a big grin, the black meteorite sword in his other hand",
              "a snowy Water Tribe village of tents behind walls of snow"),
    "suki": ("Suki from Avatar The Last Airbender, a seventeen-year-old Kyoshi Warrior, white face paint with red eye shadow and red "
             "lips, short brown hair under a gold headpiece, a green warrior robe with gold-yellow trim and padded shoulder guards, two "
             "folded metal war fans with red edges",
             "spinning with two open metal war fans",
             "a misty forest island with a huge stone statue of an old warrior woman"),
    "bumi": ("Bumi from Avatar The Last Airbender, a skinny wild old king, wide crazy eyes, a huge snaggle-toothed grin, wild white "
             "hair and a white beard, bushy eyebrows, a green and gold royal robe with an earth-brown sash, a small crown, bare feet",
             "lifting a giant boulder over his head with a mad laugh",
             "the stone rooftops and delivery chutes of a mountain city"),
    "ty_lee": ("Ty Lee from Avatar The Last Airbender, a cheerful sixteen-year-old acrobat girl, big grey eyes, a long brown braid down "
               "to her knees, a pink cropped top with a bare midriff, loose pink trousers with a darker pink sash, small gold hoop "
               "earrings, light cloth shoes",
               "in the middle of a cartwheel, jabbing two fingers at a pressure point",
               "a circus tent with ropes, rings and red lanterns"),
    "mai": ("Mai from Avatar The Last Airbender, a slim sixteen-year-old girl with very pale skin, straight black hair with blunt bangs "
            "in two buns with long locks falling down, half-closed bored eyes, no smile, a long dark red robe with long wide sleeves, a "
            "black and gold sash, small throwing knives between her fingers",
            "throwing a fan of knives from her sleeves with a bored look",
            "the walls of a prison on an island in a steaming lake"),
}
# [U-719] the series' look: a clean 2D animated style, our own drawing (style words only)
AVATAR_STYLE = "fan art in the clean style of a 2D animated fantasy series, crisp outlines, soft cel shading, glowing bending effects"
AVATAR_PACK = ROOT / "resourcepacks" / "avatar_legends"
# [U-719] skills of the pack named like a built-in skill (the same move): they keep the game's icon (the pack does not replace it)
AVATAR_KEEP_ICON = {"elemental_cycle", "air_scooter", "avatar_state", "heat_draw", "healing_water", "bloodbending"}
# [U-719] batch 2 (The Legend of Korra): its words (tools/art/avatar_b2.py) join the tables; a skin is "<champion>__<skin>"
from avatar_b2 import AVATAR_B2, FX_B2, ICON_B2, ICON_NOTE_B2, KEEP_ICON_B2  # noqa: E402
AVATAR.update(AVATAR_B2)
from avatar_b4 import AVATAR_B4, FX_B4, ICON_B4  # noqa: E402  [avl-art] batch 4 (Seven Havens and the new faces)
AVATAR.update(AVATAR_B4)
from avatar_b5 import AVATAR_B5, FX_B5, ICON_B5, ICON_NOTE_B5  # noqa: E402  [avl-art] batch 5 (the chiefs, the twins, the air family, Republic City)
AVATAR.update(AVATAR_B5)
from avatar_b6 import (AVATAR_B6, FORM_B6, FROM_B6, FX_B6, ICON_B6, ICON_NOTE_B6, NO_MODEL_B6, SIDE_B6,  # noqa: E402  [avl-art6] batch 6
                       ICON_REF_B6, LEGS_B6, SPLASH_NOTE_B6, SPLASH_REF_B6, ICON_WORDS_B6, ICON_SEED_B6, SPLASH_PICS_B6, SPLASH_SEED_B6)
AVATAR.update(AVATAR_B6)
from avatar_b7 import AVATAR_B7, FROM_B7, FX_B7, ICON_B7, ICON_NOTE_B7  # noqa: E402  [U-770] batch 7 (Ozai)
AVATAR.update(AVATAR_B7)
ICON_NOTE = ICON_NOTE_B2 | ICON_NOTE_B5 | ICON_NOTE_B6 | ICON_NOTE_B7  # [avl-art] what a portrait must keep
AVATAR_KEEP_ICON |= KEEP_ICON_B2


def own(only, table=None, seed=6100, style=OWN_STYLE, art="hand painted fantasy game art", keep=(), fx=None):
    """[U-709] the pictures of the own champions in OWN (ComfyUI must run; existing pictures are kept): the front picture
    (art/raw/champion_front: tools/art/views_art.py and art_models.py go on from it), then the icon and the splash as edits of the
    front picture (it is their reference: the same face and costume as the model). [U-719] table / seed / style / art / keep: another
    set of champions (the Avatar Legends pack: AVATAR), its seeds, its style words, the skill icons it keeps, fx: champion → the look
    of all its skill icons (instead of each skill's sub-element; "<champion>:<sub>": of its skills of that sub-element; [avl-art]
    "<champion>/<skill>": of that one skill); a skin ("<champion>__<skin>") has no skill icons of its own"""
    import views_art as va
    raw = ROOT / "art" / "raw"
    for i, (cid, (look, action, place)) in enumerate((table or OWN).items()):
        if only and cid not in only:
            continue
        front = raw / "champion_front" / f"{cid}.png"
        kind = body_kind(cid)
        quad = kind == "quad"
        # [avl-art] an animal's icon and splash say so (the words "face, hair, clothes" made Geet a cat-eared person in a coat);
        # [avl-art6] a long body (a koi, a dragon) is a creature
        beast = "animal" if quad else "creature"
        skin_of = ("muzzle, ears, eyes, fur" if kind != "long" else "mouth, eyes, scales, fins" if champ_kv(cid).get("model.rig") == "koi"
                   else "snout, horns, eyes, scales")  # [avl-art6] (fur made the dragon a fox, horns a koi a dragon)
        icon_of = (f"Make a close portrait of this same {beast}, an {beast} and not a person: its head fills the picture, the same "
                   f"{skin_of} and colours, no clothes" if kind != "front" else "Make a close portrait bust of this same character: "
                   "the head and shoulders fill the picture, the same face, hair, clothes and colours")
        splash_of = (f"Make a full splash art of this same animal on {LEGS_B6.get(cid, 'four')} legs, an animal and not a person: the same fur, colours and "
                     "proportions, no clothes" if quad else "Make a full splash art of this same creature, a creature and not a person: "
                     "the same colours, markings and proportions, no clothes" if kind == "long" else "Make a full splash art of this "
                     "same character: the same face, hair, clothes, colours and proportions")
        src = FROM_B6.get(cid) or FROM_B7.get(cid, ())  # [U-770] (the Phoenix King: an edit of Ozai's front)
        if kind != "front":
            # [avl-art] an animal (model.body = quadruped): its SIDE picture (facing left) is the reference, its front and back
            # pictures are edits of it (like views_art.py companions); tools/art/art_models.py builds the four-legged rig from them.
            # [avl-art6] a long body (model.rig = serpent / koi): its side picture alone (SIDE_B6: lying level); FROM_B6 "copy":
            # another animal's pictures (Nyla = the shirshu companion)
            front = raw / "companion_side" / f"{cid}.png"
            if not front.exists() and src[:1] == ("copy",):
                for v in ("side", "front", "back"):
                    if (raw / f"companion_{v}" / f"{src[1]}.png").exists():
                        shutil.copy(raw / f"companion_{v}" / f"{src[1]}.png", raw / f"companion_{v}" / f"{cid}.png")
            if not front.exists():
                lie = f"{SIDE_B6[cid]}, {va.LOOK.replace(', the same art style', '')}" if cid in SIDE_B6 else va.ANIMAL_LOOK
                va.make(None, [(front, f"{look}, {lie}, {art}", seed + i)], 1024, 768, 12)
            if quad and cid not in NO_MODEL_B6:
                views = [(raw / f"companion_{v}" / f"{cid}.png", p, seed + 100 + i) for v, p in va.animal_views(cid).items()]
                if missing := [x for x in views if not x[0].exists()]:
                    va.make(front, missing, 768, 768, 8)
            if cid in FORM_B6:  # [avl-art6] its second look (the form): an edit of its side picture, then its own front / back views
                form = raw / "companion_side" / f"{cid}_form.png"
                if not form.exists():
                    va.make(front, [(form, f"{FORM_B6[cid]}, {va.LOOK.replace(', the same art style', '')}, {art}", seed + 500 + i)], 1024, 768, 12)
                views = [(raw / f"companion_{v}" / f"{cid}_form.png", p, seed + 600 + i) for v, p in va.animal_views(cid).items()]
                if missing := [x for x in views if not x[0].exists()]:
                    va.make(form, missing, 768, 768, 8)
        if not front.exists() and src[:1] == ("edit",):  # [avl-art6] an edit of another champion's front (Wing: his twin Wei's)
            twin = raw / "champion_hands" / f"{src[1]}.png"  # (its front before the A-pose edit: arms down like every new front)
            twin = twin if twin.exists() else raw / "champion_front" / f"{src[1]}.png"
            va.make(twin, [(front, f"{src[2]}, plain flat white background, even lighting, no ground, no shadow, no text, {art}", seed + i)],
                    768, 1024, 12)
        if not front.exists():
            va.make(None, [(front, f"one single figure, full body, front view, standing straight, both arms hanging down a little away from the body with a clear gap between "
                                   f"each arm and the body, both hands visible, {look}, plain flat white "
                                   f"background, even lighting, no ground, no shadow, no text, {art}", seed + i)], 768, 1024, 12)
        if not (RAW / "icons" / f"{cid}.png").exists():
            # [avl-polish] ICON_WORDS_B6: a portrait of its own words (instead of the generic ones and the note); ICON_SEED_B6: its seed
            words = ICON_WORDS_B6.get(cid) or icon_of + ", " + (ICON_NOTE[cid] if cid in ICON_NOTE else "")
            va.make(front, [(RAW / "icons" / f"{cid}.png", words + ", a strong rim light, a dark painted background, " + STYLE + ", " + style,
                             ICON_SEED_B6.get(cid, seed + 2000 + i))], 768, 768, 12)
        if not (RAW / "splash" / f"{cid}.png").exists():
            ref1, ref2 = front, raw / "companion_side" / f"{SPLASH_REF_B6[cid]}.png" if cid in SPLASH_REF_B6 else None  # [avl-art6] (June's shirshu)
            if cid in SPLASH_PICS_B6:  # [avl-polish] (renders of the fan model: Appa's six legs)
                ref1, ref2 = (raw / f"{p}.png" for p in SPLASH_PICS_B6[cid])
            keep = SPLASH_NOTE_B6[cid] + ", " if cid in SPLASH_NOTE_B6 else ""  # [avl-art6] (Nyla's first splash drew her eyes)
            va.make(ref1, [(RAW / "splash" / f"{cid}.png", f"{splash_of}, {keep}{action}, a dynamic pose in the middle of the action, {place} in the background, "
                            + STYLE + ", " + style, SPLASH_SEED_B6.get(cid, seed + 3000 + i))], 832, 1216, 12, src2=ref2)
        # its skill icons (art/raw/skill/<skill>.png → tools/art/install_art.py): from each skill's description, no name in the picture
        look_of = lambda sid, sub: ((fx or {}).get(f"{cid}/{sid}") or (fx or {}).get(f"{cid}:{sub}") or (fx or {}).get(cid)  # noqa: E731
                                    or OWN_FX.get(sub, OWN_FX["Physical"]))
        icons = [(ROOT / "art" / "raw" / "skill" / f"{sid}.png", f"square ability icon for a fantasy game: {what}, {look_of(sid, sub)}, a "
                  "bold readable silhouette, centered, dark vignette background, no text, no letters, " + style, seed + 2400 + i * 10 + j)
                 for j, (sid, what, sub) in enumerate(own_skills(cid) if "__" not in cid else []) if sid not in keep]
        if missing := [x for x in icons if not x[0].exists()]:
            if cid in ICON_REF_B6:  # [avl-art6] a creature's skills drawn from its side picture (Nyla: no eyes)
                va.make(raw / "companion_side" / f"{cid}.png", [(o, f"{w}, {ICON_REF_B6[cid]}", sd) for o, w, sd in missing], 512, 512, 12)
            else:
                va.make(None, missing, 512, 512, 12)


def avatar_install(only=()):
    """[U-719] the Avatar Legends pictures into the pack: champions/<id>/base/{icon,splash}.png and icons/skills/<skill>.png; a skin's
    into champions/<champion>/skins/<skin>/ (its splash goes to other players: kept small, U-200; like tools/art/avl_batch3.py);
    only: these ids (and their skins)"""
    for cid in AVATAR:
        if only and cid not in only and cid.split("__")[0] not in only:
            continue
        champ, _, skin = cid.partition("__")
        d = AVATAR_PACK / "champions" / champ / (f"skins/{skin}" if skin else "base")
        d.mkdir(parents=True, exist_ok=True)
        if (RAW / "icons" / f"{cid}.png").exists():
            subprocess.run(["magick", str(RAW / "icons" / f"{cid}.png"), "-resize", "256x256", "-strip", str(d / "icon.png")], check=True)
        if (RAW / "splash" / f"{cid}.png").exists():
            subprocess.run(["magick", str(RAW / "splash" / f"{cid}.png"), "-resize", "300x438" if skin else "640x936", "-strip", "-colors",
                            "200" if skin else "4096", str(d / "splash.png")], check=True)
        for sid, _, _ in own_skills(cid) if not skin else []:
            src = ROOT / "art" / "raw" / "skill" / f"{sid}.png"
            if sid not in AVATAR_KEEP_ICON and src.exists():
                (AVATAR_PACK / "icons" / "skills").mkdir(parents=True, exist_ok=True)
                subprocess.run(["magick", str(src), "-resize", "96x96", "-strip", str(AVATAR_PACK / "icons" / "skills" / f"{sid}.png")], check=True)


# [U-709] the look of a skill icon by its sub-element
OWN_FX = {"Fire": "orange-red fire", "BlueFire": "blue fire", "Lightning": "blue-white lightning", "Combustion": "a fiery blast", "Water": "flowing blue water",
          "Ice": "pale blue ice and frost", "Steam": "white steam and mist", "Mud": "brown mud", "Wood": "green vines, roots and leaves",
          "Earth": "brown rock and stone", "EarthArmor": "brown rock and stone", "Metal": "grey metal", "Air": "pale swirling wind",
          "Physical": "yellow-green smoke, clay and leather",
          # [U-719] the Avatar Legends pack's sub-elements
          "Lava": "glowing orange-red molten lava with a dark crust", "Blood": "dark red threads of control", "MetalArmor": "grey metal plates"}


# [U-709] skill icons whose description the model wrote into the picture as text: what they show instead
OWN_ICON = {"aurora_hymn": "a robed water healer with open raised hands under green northern lights, healing light falling on the allies around him, no microphone",
            "bitter_tonic": "a hand raising a small corked clay bottle of bitter green tonic, a glowing shield round it",
            # [U-719] the Avatar Legends icons whose numbers the model wrote into the picture
            "beifong_quake": "a small barefoot girl slamming both palms on the ground, three rings of cracked earth spreading out around her",
            "fire_kick_stream": "a fighter in a high front kick throwing a stream of flame forward",
            "rumble_pillars": "a girl stamping her foot as a row of square rock pillars bursts up out of the ground ahead of her"}
OWN_ICON.update(ICON_B2)  # [U-719] batch 2's
OWN_ICON.update(ICON_B4)  # [avl-art] batch 4's
OWN_ICON.update(ICON_B5)  # [avl-art] batch 5's
OWN_ICON.update(ICON_B6)  # [avl-art6] batch 6's
OWN_ICON.update(ICON_B7)  # [U-770] batch 7's


def champ_file(cid):
    """[U-709] custom_champions/<cid>.champ, else [U-719] the one a pack carries (resourcepacks/<pack>/champions_data/<cid>.champ)"""
    own_file = ROOT / "custom_champions" / f"{cid}.champ"
    return own_file if own_file.exists() else next(iter(sorted(ROOT.glob(f"resourcepacks/*/champions_data/{cid}.champ"))), own_file)


def body_kind(cid):
    """[avl-art6] how a champion's reference pictures are made: "quad" (model.body = quadruped: a side picture and its front / back
    views), "long" (model.rig = serpent / koi: a side picture alone), else "front" (a front picture; a skin is always a person)"""
    if "__" in cid or not champ_file(cid).exists():
        return "front"
    kv = champ_kv(cid)
    if kv.get("model.rig") in ("serpent", "koi"):
        return "long"
    return "quad" if kv.get("model.body") == "quadruped" else "front"


def champ_kv(cid):
    """[avl-art] the key = value lines of a champion's .champ (comments dropped)"""
    kv = {}
    for ln in champ_file(cid).read_text().splitlines():
        if "=" in ln and not ln.lstrip().startswith("#"):
            k, v = ln.split("=", 1)
            kv[k.strip()] = v.split(" #")[0].strip()
    return kv


def own_skills(cid):
    """[U-709] (icon file id, what it shows, sub-element) of each skill p w e r t y of custom_champions/<cid>.champ"""
    kv = champ_kv(cid)
    out = []
    for s in "pwerty":
        name, desc = kv.get(f"{s}.name", ""), kv.get(f"{s}.desc", "")
        for pre in ("Passive: ", "Ultimate: "):
            desc = desc.removeprefix(pre)
        sid = "".join("_" if c in " -" else c.lower() for c in name if c != "'")
        out.append((sid, OWN_ICON.get(sid, desc.split(". ")[0]), kv.get(f"{s}.sub", kv.get("sub", "Physical"))))
    return out


def who(cid, element, name):
    return f"{PERSON.get(cid, name)}, {NATION.get(element, NATION['Non-bender'])}, a clearly individual face, costume and silhouette unlike any other hero"


def seamless(path, size):
    """Cross-fades the edges so the tile repeats without a seam."""
    tmp = path.with_suffix(".rgb")
    subprocess.run(["magick", str(path), "-resize", f"{size}x{size}!", "-depth", "8", f"rgb:{tmp}"], check=True)
    a = np.frombuffer(tmp.read_bytes(), dtype=np.uint8).reshape(size, size, 3).astype(np.float32)
    tmp.unlink()
    n = size // 8
    w = np.linspace(0, 1, n)[:, None]
    b = a.copy()
    b[:n] = a[:n] * w[:, None] + a[-n:] * (1 - w[:, None])
    c = b.copy()
    wx = np.linspace(0, 1, n)[None, :, None]
    c[:, :n] = b[:, :n] * wx + b[:, -n:] * (1 - wx)
    c = c[:-n, :-n]
    raw = path.with_suffix(".rgb")
    raw.write_bytes(c.astype(np.uint8).tobytes())
    return raw, size - n


def install():
    for sub, dst in (("textures", PACK / "textures"), ("alt", ALT / "textures")):
        dst.mkdir(parents=True, exist_ok=True)
        for f in sorted((RAW / sub).glob("*.png")):
            raw, s = seamless(f, 584)
            subprocess.run(["magick", "-size", f"{s}x{s}", "-depth", "8", f"rgb:{raw}", "-resize", "512x512", str(dst / f.name)], check=True)
            raw.unlink()
    (ALT / "pack.txt").write_text("name = Autumn Realm\ndescription = The whole map in autumn colours. Any file of the default pack can be replaced here: textures, sounds, music, models, animation scripts.\nkind = textures\n")  # [U-698] pack.txt keys
    for f in sorted((RAW / "icons").glob("*.png")):
        d = PACK / "champions" / f.stem / "base"
        d.mkdir(parents=True, exist_ok=True)
        subprocess.run(["magick", str(f), "-resize", "256x256", "-strip", str(d / "icon.png")], check=True)
    for f in sorted((RAW / "splash").glob("*.png")):
        d = PACK / "champions" / f.stem / "base"
        d.mkdir(parents=True, exist_ok=True)
        subprocess.run(["magick", str(f), "-resize", "640x936", "-strip", "-colors", "4096", str(d / "splash.png")], check=True)


def main():
    what = set((sys.argv[1] if len(sys.argv) > 1 else "textures,alt,icons,splash").split(","))
    if "install" in what:
        if len(sys.argv) > 2 and sys.argv[2] == "avatar":  # [U-719] hq_art.py install avatar [id,id]
            return avatar_install(set(filter(None, (sys.argv[3] if len(sys.argv) > 3 else "").split(","))))
        return install()
    if "own" in what:  # [U-709] hq_art.py own [id,id]
        return own(set(filter(None, (sys.argv[2] if len(sys.argv) > 2 else "").split(","))))
    if "edit" in what:  # [avl-art6] hq_art.py edit <key,key>: a picture of art/raw edited once more (avatar_b6.EDIT_B6; the old one kept in art/raw/old)
        import views_art as va
        from avatar_b6 import EDIT_B6
        for key in filter(None, (sys.argv[2] if len(sys.argv) > 2 else "").split(",")):
            pic, old = ROOT / "art" / "raw" / f"{key}.png", ROOT / "art" / "raw" / "old" / f"{key}.png"
            if not old.exists():
                old.parent.mkdir(parents=True, exist_ok=True)
                shutil.move(pic, old)
                w, h = (int(x) for x in subprocess.run(["magick", "identify", "-format", "%w %h", str(old)], capture_output=True,
                                                       text=True, check=True).stdout.split())
                bg = "" if key.startswith(("hq/", "skill/")) else ", plain flat white background, even lighting, no ground, no shadow, no text"  # (a reference)
                va.make(old, [(pic, f"{EDIT_B6[key]}{bg}", 6900)], w, h, 12)
        return
    if "avatar" in what:  # [U-719] hq_art.py avatar [id,id]: the Avatar Legends pack's champions
        return own(set(filter(None, (sys.argv[2] if len(sys.argv) > 2 else "").split(","))), AVATAR, 6300, AVATAR_STYLE,
                   "clean 2D animated series style fan art, flat even colours", AVATAR_KEEP_ICON, FX_B2 | FX_B4 | FX_B5 | FX_B6 | FX_B7)
    if "textures" in what:
        for i, (k, v) in enumerate(TEX.items()):
            make(RAW / "textures" / f"{k}.png", f"seamless tileable flat top-down game texture of {v}, even lighting, no shadows, no objects in the middle", 768, 768, 7000 + i)
    if "alt" in what:
        for i, (k, v) in enumerate(ALT_LOOK.items()):
            make(RAW / "alt" / f"{k}.png", f"seamless tileable flat top-down game texture of {v}, even lighting, no shadows, no objects in the middle", 768, 768, 7500 + i)
    champs = champions()
    if "customs" in what:  # [U-525] full-body pictures for own champions that have no model yet (tools/art/art_models.py makes the model)
        customs: dict[str, str] = {}  # [U-769] id: look (its four rows were generic champions that left the game)
        for i, (cid, look) in enumerate(customs.items()):
            dst = ROOT / "art" / "raw" / "champion_front" / f"{cid}.png"
            if not dst.exists():
                make(RAW / "front" / f"{cid}.png", f"one single figure, full body, front view, standing straight, arms slightly out, {look}, plain flat white background, even lighting, no ground, no shadow, no text, hand painted fantasy game art", 768, 1024, 6000 + i)
                shutil.copy(RAW / "front" / f"{cid}.png", dst)
    if "structures" in what:  # [U-541] pictures of the buildings of the two nations ([U-661] the colour references of tools/art/world_models.py)
        looks = {"fire": "red and gold fire nation style, dark iron, burning brazier on top", "earth": "green and bronze earth kingdom style, carved stone, glowing green crystal on top"}
        shapes = {"turret": "one tall narrow defence tower, square base, tapering shaft, a lookout with a pointed roof",
                  "inhibitor": "one small wide shrine with a low roof and a big glowing crystal in the middle, on a round stone plinth",
                  "nexus": "one great temple tower of three stepped levels, wide base, a huge glowing heart stone at the top",
                  # [U-659] the shop is a building like the others: a merchant pavilion of each nation (its roof narrows to a point:
                  # the solid body is cut row by row, so a flat wide top would become a flat lid)
                  "shop": "one small merchant pavilion, a sloped tiled pagoda roof that narrows up to a point with a big round golden coin sign standing on its top, under the roof a wide striped cloth awning over a wooden counter piled with goods, jars, scrolls and sacks, a dark wooden back wall behind the counter, a tall banner hanging from a pole at one side"}
        own_looks = {"shop": {"fire": "red and gold fire nation style, dark lacquered wood and iron, dark red roof tiles, a red and gold striped awning, a red banner with a flame emblem",  # [U-659] (no brazier / crystal on its roof)
                              "earth": "green and bronze earth kingdom style, carved stone and wood, green roof tiles, a green and tan striped awning, a green banner with a bronze emblem"}}
        for i, (sid, shape) in enumerate(shapes.items()):
            for j, team in enumerate(looks):
                look = own_looks.get(sid, looks)[team]
                dst = ROOT / "art" / "raw" / "structure_front" / f"{sid}_{team}.png"
                if not dst.exists():
                    make(RAW / "structures" / f"{sid}_{team}.png", f"{shape}, {look}, a single building seen straight from the front, whole building visible, standing on nothing, plain flat white background, even lighting, no ground, no shadow, no text, hand painted fantasy game art, rich detail", 768, 1024, 6500 + i * 10 + j)
                    dst.parent.mkdir(parents=True, exist_ok=True)
                    shutil.copy(RAW / "structures" / f"{sid}_{team}.png", dst)
    if "temple" in what:  # [U-350] an Air Nomad temple, a place on the base map (a colour reference too)
        dst = ROOT / "art" / "raw" / "structure_front" / "air_temple.png"
        if not dst.exists():
            make(RAW / "structures" / "air_temple.png", "one air nomad temple, tall slender towers with blue pointed roofs and golden tops around a white stone hall, arches, a single building seen straight from the front, whole building visible, standing on nothing, plain flat white background, even lighting, no ground, no shadow, no text, hand painted fantasy game art, rich detail", 768, 1024, 6600)
            dst.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy(RAW / "structures" / "air_temple.png", dst)
    if "cards" in what:  # [U-667] the pictures of the 3D foliage (tools/art/foliage.py): leaf clusters, needles, grass on white (cut out by
        # their background), bark; in art/raw/cards (git-ignored like all raw art; the .glb files carry them)
        cut = "isolated on a plain flat white background, no ground, no shadow, nothing else in the picture, hand painted fantasy game art texture"
        for i, (name, look) in enumerate(CARDS.items()):
            make(ROOT / "art" / "raw" / "cards" / f"{name}.png", f"{look}, {cut}" if name != "bark" else look, 768, 768, 7700 + i)
    if "icons" in what:
        for i, (cid, (el, name, desc)) in enumerate(champs.items()):
            make(RAW / "icons" / f"{cid}.png", f"close portrait bust of {who(cid, el, name)}, strong rim light, dark painted background, {STYLE}", 768, 768, 8000 + i)
    if "splash" in what:
        for i, (cid, (el, name, desc)) in enumerate(champs.items()):
            make(RAW / "splash" / f"{cid}.png", f"full splash art of {who(cid, el, name)}, dynamic pose in the middle of an action, a place of its own in the background, {STYLE}", 832, 1216, 9000 + i)


if __name__ == "__main__":
    main()
