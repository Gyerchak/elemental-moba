#!/usr/bin/env python3
"""[U-719] Avatar Legends pack, batch 3 (Roku, Kyoshi, Yangchen, Kuruk, Wan, Szeto, Unavaatu + its Unalaq skin, Ghazan, Ming-Hua, P'Li,
Pakku, Jeong Jeong): our own fan renditions from written looks (research/avatar-legends-design.md, part 5 of each entry). No frame of the
series is ever an input: every picture comes from the words below, the icon and splash are edits of our own front picture.

    python3 tools/art/avl_batch3.py pictures [id,id]   (ComfyUI must run: front picture, icon, splash, skill icons; existing ones are kept)
    python3 tools/art/avl_batch3.py install [id,id]    (into resourcepacks/avatar_legends: champions/<id>/base, skins, icons/skills)

Then, like the own champions (docs/own-champions.md): tools/art/views_art.py champions <ids> (back / side), and
EM_MODELS3D=resourcepacks/avatar_legends/models3d EM_GPU=1 python3 tools/art/art_models.py <ids> (the models).
"""
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import hq_art  # noqa: E402  (STYLE, OWN_FX: like the own champions)
import views_art as va  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
RAW = ROOT / "art" / "raw"
PACK = ROOT / "resourcepacks" / "avatar_legends"
CHAMPS = PACK / "champions_data"
# id: (the look, the action of the splash, its place). A skin is "<champion>__<skin>" (its own front picture and model).
LOOKS = {
    "roku": ("Avatar Roku from Avatar The Last Airbender, a stern tall Fire Nation man of fifty with a long thin black moustache and a short pointed goatee, grey eyes, a fire-red and "
             "gold layered robe with a golden shoulder piece, a tall golden flame-shaped crown in his black topknot, hands behind his back",
             "kneeling at the rim of an erupting volcano with both arms raised, holding back the fire, a crimson dragon with golden scales "
             "circling above him", "a volcanic island at night with rivers of lava and clouds of ash"),
    "kyoshi": ("Avatar Kyoshi from Avatar The Last Airbender, a very tall Earth Kingdom woman warrior with long dark hair under a high golden headdress shaped like a flower and fans, white "
               "face paint with red around the eyes and lips, a deep green armoured dress with gold trim and shoulder guards, two folded "
               "iron war fans in her hands", "stomping the ground and pulling her hands apart as the land splits open in a long dark chasm "
               "in front of her", "a rocky green coast where a peninsula breaks away into the sea"),
    "yangchen": ("Avatar Yangchen from Avatar The Last Airbender, a tall calm Air Nomad woman of thirty with brown hair in a long braid, pale grey eyes, a blue arrow tattoo on her forehead "
                 "and hands, an orange and gold robe with a long layered maroon sash, a golden ornament in her hair, bare feet, hands "
                 "joined calmly", "raising one hand over her head as huge circular currents of pale wind spiral across the sky around her",
                 "an air temple hanging under a cliff above a sea of clouds"),
    "kuruk": ("Avatar Kuruk from Avatar The Last Airbender, a tall handsome Water Tribe man of thirty with a long dark ponytail and a topknot, a short beard, blue eyes, an ornate blue and "
              "white robe with silver clasps, bare arms with blue wrist guards, a small white lotus game tile at his belt",
              "throwing a ribbon of water full of white lotus petals, a faint square frame of light on the ground in front of him",
              "a misty spirit swamp at night with dark shapes in the fog"),
    "wan": ("Wan, the first Avatar, from The Legend of Korra, a lean young man of seventeen with short messy dark hair and warm copper-brown eyes, a rust-coloured patched village tunic, "
            "fur-trimmed boots, a small satchel on his hip, a small knife in his belt",
            "leaping through the air in a spinning dance on a jet of fire, tiny shards of water, stone and wind swirling around him",
            "an ancient wild forest of giant trees full of glowing spirits"),
    "szeto": ("Avatar Szeto from Avatar The Last Airbender, a Fire Nation court minister of forty with a trimmed black goatee, a high topknot with a bronze-gold crown pin, a layered "
              "black and red robe with a heavy gold collar and long wide sleeves, hands folded in his sleeves",
              "swinging his arms toward four corners as four small volcanoes of glowing lava erupt around him",
              "a palace courtyard with red pillars and golden roofs at dusk"),
    "unavaatu": ("the Dark Avatar Unavaatu (Unalaq fused with the dark spirit Vaatu) from The Legend of Korra, a huge thin dark spirit giant with a dark navy blue body and a glowing teal rim light, a glowing mint-green mouth, crimson "
                 "slit eyes, long spiky claws, the glowing face of a bearded man inside its chest, long flowing tendrils on its back",
                 "looming over a harbour with its jaw open as dark spirit energy gathers between its claws, small dark spirits swirling",
                 "a city harbour at night under a stormy violet sky"),
    "unavaatu__unalaq": ("Unalaq from The Legend of Korra, a stern Water Tribe chief of fifty with a long grey-streaked beard and long hair in a topknot, grey-blue layered "
                         "robes with white fur trim, a pale blue staff", "summoning a dark wave of water with both arms raised",
                         "a frozen spirit portal of light at the south pole"),
    "ghazan": ("Ghazan from The Legend of Korra, a tall big brooding man of forty with a thick dark beard and a shaved head, a dark grey-brown robe with red-black patches, "
               "wide shoulders, bare forearms, embers glowing on his shoulders",
               "kneeling with both palms pressed to the ground as the ground glows and erupts into lava around him",
               "a mountain prison of stone cells with molten walls"),
    "ming_hua": ("Ming-Hua from The Legend of Korra, a thin tall woman of forty with no human arms, long black hair in a braid, gold eyeliner and dark lipstick, a sleeveless "
                 "dark grey-blue top and dark trousers, two long transparent arms made of water flowing from her shoulders",
                 "whipping long tentacle arms of water forward while crouching on top of a wall", "a mountain fortress in a storm"),
    "pli": ("P'Li from The Legend of Korra, a tough lean woman of thirty with amber eyes, dark brown hair shaved at the sides with a high crest, a red third-eye tattoo on "
            "her forehead, a dark red fitted top with leather straps, dark trousers, fingerless gloves",
            "firing a thin white-orange beam of fire from her forehead that explodes far away", "a snowy mountain pass with a ruined bridge"),
    "pakku": ("Master Pakku from Avatar The Last Airbender, a straight muscular old man of seventy with white hair tied in two buns and a white beard, a blue and white layered robe with "
              "a high collar, a belt of blue panels, a blue pendant, hands behind his back",
              "raising both arms in a long arc as a great wall of ice climbs out of the sea", "a frozen northern city of ice walls under the moon"),
    "jeong_jeong": ("Jeong Jeong from Avatar The Last Airbender, a lean old man of sixty with a grey-white topknot, a long white moustache, a deep scar across his face, a worn dark red "
                    "and brown hooded travel robe without any crest, a necklace of prayer beads",
                    "spreading his hands slowly as a tall calm line of flame rises in front of him", "a river camp in a jungle at dusk"),
}
# what each skill icon shows (the skill's description has numbers and rules, not a picture)
ICON = {
    # Roku
    "fang_the_red_dragon": "a crimson dragon with golden scales coiled protectively, breathing a short flame",
    "fire_wall": "a tall wall of roaring orange fire rising across a stone road",
    "dragons_breath": "a long curving stream of fire breathed from an open mouth",
    "fang_strike": "a crimson dragon diving down along a straight burning line",
    "temper_the_volcano": "two hands holding down a glowing volcano crater, a dome of calm heat",
    "last_stand": "a lone robed figure kneeling at the rim of an erupting volcano",
    # Kyoshi
    "unbroken_warrior": "two crossed golden war fans in front of green armour",
    "fan_flurry": "three fast arcs cut by an iron war fan",
    "earth_wall": "a thick wall of brown earth bursting up from the ground",
    "earth_armour": "a warrior wrapped in plates of brown stone armour",
    "chins_fall": "a block of rock slamming a figure against a cliff wall",
    "split_the_land": "the ground splitting into a long deep chasm, dust rising",
    # Yangchen
    "pacifists_resolve": "two open hands giving soft white healing light to a wounded ally",
    "raised_voice": "rings of sound carried on the wind from a calm face",
    "breath_of_calm": "a still sphere of clear air stopping a burst of fire",
    "air_spouts": "a robed figure rising on a spinning column of air",
    "dizzying_draw": "a thin beam of air pulling the breath out of a figure",
    "moving_the_sky": "huge circular currents of wind turning the clouds of the sky",
    # Kuruk
    "hunters_eye": "a hunter's blue eye with the reflection of a fleeing shadow",
    "pai_sho_gate": "a white lotus game tile glowing on the ground inside a square frame of light",
    "gate_bolt": "a ribbon of water with white lotus petals flying through a frame of light",
    "lotus_tornado": "a small tornado full of white lotus petals",
    "mixed_forms": "a hand pulling water, fire, rock and a leaf out of the ground",
    "hunt_of_the_dark_spirits": "a hunter pointing at a dark spirit marked with a glowing sign",
    # Wan
    "copycat": "a young man's hand catching a drop of water, a pebble, a flame and a wisp of wind",
    "lion_turtles_gift": "a giant ancient turtle's eye and a glowing hand receiving fire",
    "dancing_dragon": "a spinning jet of fire shaped like two dancing dragons",
    "mimic": "a figure and its glowing mirror copy throwing the same flame",
    "tricksters_smoke": "a puff of grey smoke with a sly copy of a young man stepping out",
    "fusion_with_raava": "a glowing white and blue light spirit merging with a young man",
    # Szeto
    "dutiful_mask": "a calm noble face fading into shadow, red and gold court robes",
    "court_disguise": "a half mask of a smiling noble face held in front of a hidden face, red silk sleeves",
    "lava_spit": "a glob of glowing lava flicked from a red silk sleeve",
    "magma_pool": "a round pool of bubbling magma with a dark crust",
    "dragon_flight": "a robed figure riding a red dragon through the clouds",
    "four_volcanoes": "four small volcanoes erupting at once around a palace",
    # Unavaatu
    "infused_vaatu": "a dark navy spirit with crimson eyes coiling around a glowing hand",
    "spirit_vines": "thorny glowing vines bursting from the ground and wrapping a foot",
    "dark_spirits": "two small dark navy spirits with glowing mint mouths",
    "spirit_portal": "a swirling portal of light in the night sky",
    "corrupting_wave": "a wave of dark water with a glowing teal edge",
    "merge_dark_avatar": "a giant dark spirit with crimson eyes rising over a city",
    # Ghazan
    "heat_mastery": "a fist glowing like molten rock with embers",
    "lava_disc": "a spinning disc of molten rock flying through the air",
    "lava_wave": "a wide rolling wave of glowing lava",
    "melt_the_wall": "a stone wall melting along its joints into lava",
    "lava_surf": "a big bearded man surfing on a flowing river of lava",
    "eruption": "two palms pressed on the ground as it erupts into lava",
    # Ming-Hua
    "water_arms": "two long arms of water flowing from bare shoulders",
    "arm_grab": "a long arm of water grabbing a figure by the ankle",
    "tentacle_net": "a tall water tentacle slamming the ground",
    "octopus_strike": "many water arms striking out like an octopus",
    "water_dive": "a figure diving forward on a rushing stream of water",
    "drowning_net": "a net of twelve water arms closing over two figures",
    # P'Li
    "focus_chi": "a glowing red third-eye mark on a forehead, sparks gathering",
    "combustion_beam": "a thin white-orange beam ending in a bright explosion",
    "curved_beam": "a thin fiery beam bending around a pillar",
    "chain_detonation": "a chain of small explosions jumping from target to target",
    "backflip": "a lean woman doing a backflip away from an explosion",
    "beam_salvo": "five thin fiery beams fired one after another",
    # Pakku
    "ice_armour": "plates of clear ice covering a robed shoulder",
    "tradition": "a precise whip of water drawn in the air by an old master",
    "ice_wall": "a tall wall of clear blue ice",
    "ice_spikes": "a line of sharp ice spikes rising one after another",
    "waterbending_counter": "a disc of water turning a blast back at its thrower",
    "defence_of_the_north": "a ring of tall ice walls around a frozen city square",
    # Jeong Jeong
    "master_of_control": "two old hands holding a small perfectly round calm flame",
    "wall_of_flame": "a calm line of flame burning on the surface of a river",
    "fire_orb": "a spinning orb of fire around a robed old man, blasts bouncing off",
    "fireball": "a single calm round fireball",
    "levitation": "an old man floating above the ground on a column of flame",
    "great_wall_of_fire": "a very long high wall of fire across a jungle river",
}
SEED = 7300  # (batch 1 uses 6300 …)
# the pack's look: the same style words as batch 1 (hq_art.py AVATAR_STYLE there), so the whole pack looks alike
STYLE = "fan art in the clean style of a 2D animated fantasy series, crisp outlines, soft cel shading, glowing bending effects"
ART = "clean 2D animated series style fan art, flat even colours"


def ids(arg):
    return [i for i in LOOKS if not arg or i in arg or i.split("__")[0] in arg]


def skills(cid):
    """(icon file id, what it shows, sub-element) of each skill p w e r t y of the champion's .champ (hq_art.own_skills for the pack)"""
    kv = {}
    for ln in (CHAMPS / f"{cid}.champ").read_text().splitlines():
        if "=" in ln and not ln.lstrip().startswith("#"):
            k, v = ln.split("=", 1)
            kv[k.strip()] = v.split(" #")[0].strip()
    out = []
    for s in "pwerty":
        name, desc = kv.get(f"{s}.name", ""), kv.get(f"{s}.desc", "")
        for pre in ("Passive: ", "Ultimate: "):
            desc = desc.removeprefix(pre)
        sid = "".join("_" if c in " -" else c.lower() for c in name if c != "'")  # (the game's slug: Resources::slug)
        out.append((sid, ICON.get(sid, desc.split(". ")[0]), kv.get(f"{s}.sub", kv.get("sub", "Physical"))))
    return out


def pictures(arg):
    """the front picture (art/raw/champion_front: views_art.py and art_models.py go on from it), the icon and splash as edits of it, the
    skill icons — each only when missing"""
    for i, cid in enumerate(LOOKS):
        if cid not in ids(arg):
            continue
        look, action, place = LOOKS[cid]
        front = RAW / "champion_front" / f"{cid}.png"
        if not front.exists():
            va.make(None, [(front, f"one single figure, full body, front view, standing straight, arms slightly out, {look}, plain flat white "
                                   f"background, even lighting, no ground, no shadow, no text, {ART}", SEED + i)], 768, 1024, 12)
        outs = []
        if not (RAW / "icons" / f"{cid}.png").exists():
            outs.append((RAW / "icons" / f"{cid}.png", "Make a close portrait bust of this same character: the head and shoulders fill the picture, "
                         "the same face, hair, clothes and colours, a strong rim light, a dark painted background, " + hq_art.STYLE + ", " + STYLE,
                         SEED + 100 + i))
        if not (RAW / "splash" / f"{cid}.png").exists():
            outs.append((RAW / "splash" / f"{cid}.png", "Make a full splash art of this same character: the same face, hair, clothes, colours and "
                         f"proportions, {action}, a dynamic pose in the middle of the action, {place} in the background, " + hq_art.STYLE + ", " +
                         STYLE, SEED + 200 + i))
        for dst, prompt, seed in outs:  # (a portrait is square, a splash tall: one job each)
            va.make(front, [(dst, prompt, seed)], *((768, 768) if "icons" in str(dst) else (832, 1216)), 12)
        if "__" in cid:
            continue  # a skin: no skills of its own
        icons = [(RAW / "skill" / f"{sid}.png", f"square ability icon for a fantasy game: {what}, {hq_art.OWN_FX.get(sub, hq_art.OWN_FX['Physical'])}, a "
                  "bold readable silhouette, centered, dark vignette background, no text, no letters, " + STYLE, SEED + 300 + i * 10 + j)
                 for j, (sid, what, sub) in enumerate(skills(cid))]
        if missing := [x for x in icons if not x[0].exists()]:
            va.make(None, missing, 512, 512, 12)


def magick(src, dst, *ops):
    dst.parent.mkdir(parents=True, exist_ok=True)
    subprocess.run(["magick", str(src), *ops, "-strip", str(dst)], check=True)


def install(arg):
    """the pictures into the pack at the game's sizes (like hq_art.install and install_art.py for the default pack)"""
    for cid in ids(arg):
        champ, _, skin = cid.partition("__")
        d = PACK / "champions" / champ / (f"skins/{skin}" if skin else "base")
        if (RAW / "icons" / f"{cid}.png").exists():
            magick(RAW / "icons" / f"{cid}.png", d / "icon.png", "-resize", "256x256")
        if (RAW / "splash" / f"{cid}.png").exists():  # (a skin's splash goes to other players: kept small, U-200)
            magick(RAW / "splash" / f"{cid}.png", d / "splash.png", "-resize", "300x438" if skin else "640x936", "-colors", "200" if skin else "4096")
        if skin:
            continue
        for sid, _, _ in skills(cid):
            if (RAW / "skill" / f"{sid}.png").exists():
                magick(RAW / "skill" / f"{sid}.png", PACK / "icons" / "skills" / f"{sid}.png", "-resize", "96x96")
        print("installed", cid, flush=True)


if __name__ == "__main__":
    what = sys.argv[1] if len(sys.argv) > 1 else ""
    only = set(filter(None, (sys.argv[2] if len(sys.argv) > 2 else "").split(",")))
    if what == "pictures":
        pictures(only)
    elif what == "install":
        install(only)
    else:
        sys.exit(__doc__)
