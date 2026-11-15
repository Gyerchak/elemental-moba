#!/usr/bin/env python3
"""[U-661][U-663] The still things of the map as real Blender models (tools/art/world_kit.py) → their sprite sheets, the same way as
every other model (tools/art/render_views.py: many sides, three camera heights; make_models.pack). Out: resourcepacks/default/models_hd/<id>.

    EM_GPU=1 python3 tools/art/world_models.py [id,id]      (all when none given; one Blender run per model)
    EM_LOW=1 …   the low-detail fallbacks in models/: a nation's building from its fire look as models/<kind>, a neutral one as itself
    EM_GLB=1 …   [U-667] only the real 3D asset resourcepacks/default/models3d/<id>.glb, no sprite sheet (a normal run makes both)

Ids: shop_fire, shop_earth (the shop of each nation: [U-661] a modelled pavilion — stone base, posts, walls, counter with goods, a
striped awning, two roofs with upturned eaves, the coin sign, lanterns, the team banner), secret_shop (a hidden trader's stall under a
rock arch, violet lanterns), turret_* / inhibitor_* / nexus_* of each nation, air_temple, tree, rock_0 … rock_3 (rock_3 has moss),
iceberg_0 … iceberg_2; [U-667] only as .glb: tree_1 (slender), tree_2 (pine), tree_burned, bush (the long grass of one bush cell),
shrub_0 … shrub_2 (tree / bush / shrubs: foliage.py, leaf cards cut out by their alpha), wall_stone / wall_ice / wall_metal (one cell of a
wall a skill raises: CELL_M wide and deep, 1.5 / 1.3 / 1.8 m high, side by side along the wall). Colour references: the ComfyUI pictures art/raw/structure_front/<id>.png (tools/art/hq_art.py structures, temple).

[U-667] The real 3D asset (tools/art/glb_export.py, docs/RENDER3D.md): the parts' painted materials baked into one texture atlas, the
accent / banner / cloth parts marked to take the team colour, glowing parts marked to glow; the moving parts (the empties the pose
function turns) on an armature with one action per animation.
"""
import json
import math
import os
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))

# id: (frame width in metres, feet line, frame px, directions, camera heights) — the frame grows by itself when the model needs it
from render_views import STILL_DIRS, STILL_PITCHES  # noqa: E402

NATURE_VIEWS = STILL_PITCHES
BUILDING_VIEWS = (STILL_DIRS, STILL_PITCHES)
MODELS = {
    "shop_fire": (7.5, 0.8, 448, *BUILDING_VIEWS),
    "shop_earth": (7.5, 0.8, 448, *BUILDING_VIEWS),
    "secret_shop": (7.0, 0.75, 448, *BUILDING_VIEWS),
    "turret_fire": (6.0, 0.85, 448, *BUILDING_VIEWS),
    "turret_earth": (6.0, 0.85, 448, *BUILDING_VIEWS),
    "inhibitor_fire": (6.0, 0.75, 384, *BUILDING_VIEWS),
    "inhibitor_earth": (6.0, 0.75, 384, *BUILDING_VIEWS),
    "nexus_fire": (11.0, 0.72, 448, *BUILDING_VIEWS),
    "nexus_earth": (11.0, 0.72, 448, *BUILDING_VIEWS),
    "air_temple": (17.0, 0.7, 448, *BUILDING_VIEWS),
    "tree": (5.5, 0.85, 256, 8, NATURE_VIEWS),
    **{f"rock_{i}": (1.6, 0.7, 160, 16, NATURE_VIEWS) for i in range(4)},
    **{f"iceberg_{i}": (1.5, 0.8, 160, 16, NATURE_VIEWS) for i in range(3)},
    # [U-663] the rest of what stands on the map: the volcano's mountain (the map's volcano_size 24; the game scales it by its size),
    # the swamp's gnarled trees, the spirit portal's ring of standing stones, the Dota-like runes / dropped items, the courier
    "volcano": (18.0, 0.72, 512, 16, NATURE_VIEWS),
    **{f"swamp_tree_{i}": (7.5, 0.85, 320, 8, NATURE_VIEWS) for i in range(3)},
    "portal": (8.0, 0.7, 320, 8, NATURE_VIEWS),
    **{f"rune_{i}": (1.0, 0.9, 96, 8, NATURE_VIEWS) for i in range(10)},
    "item_pouch": (0.8, 0.8, 96, 8, NATURE_VIEWS),
    "item_chest": (0.9, 0.8, 96, 8, NATURE_VIEWS),
    "courier": (1.9, 0.8, 128, 8, [51.7]),
    "ward": (1.6, 0.85, 128, 8, NATURE_VIEWS),
    "sentry_ward": (1.6, 0.85, 128, 8, NATURE_VIEWS),
    "falcon": (1.6, 0.8, 112, 8, [51.7]),
    # [U-667] only as real 3D models: more trees (a slender one, a pine, a burned one), the long grass of a bush cell (`bush`), leafy
    # shrubs (foliage.py: leaf cards cut out by their alpha), the blocks of the walls skills raise (one cell each, side by side)
    "tree_1": (6.0, 0.85, 256, 8, NATURE_VIEWS),
    "tree_2": (6.5, 0.85, 256, 8, NATURE_VIEWS),
    "tree_burned": (5.5, 0.85, 256, 8, NATURE_VIEWS),
    "bush": (1.6, 0.8, 128, 8, NATURE_VIEWS),
    **{f"shrub_{i}": (1.8, 0.8, 128, 8, NATURE_VIEWS) for i in range(3)},
    **{f"wall_{w}": (2.0, 0.8, 128, 8, NATURE_VIEWS) for w in ("stone", "ice", "metal")},
}
FOLIAGE = {"tree", "tree_1", "tree_2", "tree_burned", "bush", *(f"shrub_{i}" for i in range(3))}  # [U-667] foliage.py
ANIMATED = {"courier": ["idle", "walk"], "falcon": ["idle", "walk"]}  # (the others are still: one picture per view)
# [U-667] every model is also a real 3D asset (glb_export.py: models3d/<id>.glb): its atlas size (big models 2048, else by the sheet's
# frame size), its actions (keys, seconds), the materials whose parts take the team colour (the _TEAM vertex attribute);
# GLB_ONLY have no sprite sheet (the sprite renderer never drew them): only the .glb
GLB_TEX = {mid: 2048 for mid in ("volcano", "air_temple", "shop_fire", "shop_earth", "nexus_fire", "nexus_earth")}
GLB_ACTIONS = {"idle": (8, 1.0), "walk": (12, 0.6)}
GLB_TEAM_MATS = {"accent", "banner", "cloth"}
GLB_ONLY = {"ward", "sentry_ward", "falcon", *(FOLIAGE - {"tree"}), "wall_stone", "wall_ice", "wall_metal"}
CELL_M = 32 / 38.9  # [U-667] one map cell in metres (a wall block's width)


# [U-661] the two nations' shops: the same pavilion, each in its own stone, wood, roof tiles, trim, cloth, banner and lantern light
SHOP_LOOKS = {
    "fire": {"stone": (0.07, 0.06, 0.055), "wood": (0.045, 0.018, 0.012), "roof": (0.36, 0.035, 0.02), "trim": (0.75, 0.48, 0.08),
             "cloth": (0.55, 0.04, 0.02), "cloth2": (0.80, 0.55, 0.12), "banner": (0.50, 0.03, 0.02), "glow": (1.0, 0.42, 0.10)},
    "earth": {"stone": (0.36, 0.30, 0.21), "wood": (0.15, 0.075, 0.03), "roof": (0.05, 0.19, 0.065), "trim": (0.45, 0.28, 0.10),
              "cloth": (0.06, 0.24, 0.07), "cloth2": (0.55, 0.45, 0.25), "banner": (0.05, 0.21, 0.07), "glow": (1.0, 0.78, 0.32)},
}


def goods(k, x0, x1, y, z, wood, trim, seed):
    """jars, crates, sacks, scrolls and a pile of coins along a counter / shelf from x0 to x1 at height z"""
    import random
    rnd = random.Random(seed)
    clay = k.mat("clay", (0.42, 0.16, 0.07), vary=0.2)
    glaze = k.mat("glaze", (0.08, 0.20, 0.32), rough=0.3, vary=0.15)
    cloth = k.mat("sackcloth", (0.42, 0.33, 0.20), vary=0.25, grain=20)
    paper = k.mat("paper", (0.80, 0.72, 0.52), vary=0.1)
    gold = k.mat("gold", (0.85, 0.6, 0.12), rough=0.3, metal=0.8, vary=0.1)
    x, i = x0, 0
    while x < x1 - 0.15:
        kind = rnd.choice(("jar", "jar", "crate", "scrolls", "coins", "sack"))
        if kind == "jar":
            r = rnd.uniform(0.11, 0.16)
            k.jar(f"jar{seed}_{i}", r, r * 2.4, (x + r, y + rnd.uniform(-0.05, 0.05), z), rnd.choice((clay, glaze)), trim)
            x += r * 2 + 0.06
        elif kind == "crate":
            c = rnd.uniform(0.22, 0.3)
            k.crate(f"crate{seed}_{i}", c, (x + c / 2, y, z), wood, trim, rot=rnd.uniform(-0.2, 0.2))
            x += c + 0.06
        elif kind == "scrolls":
            for j in range(3):
                k.scroll(f"scroll{seed}_{i}_{j}", 0.32, 0.04, (x + 0.02, y - 0.08 + j * 0.08, z + 0.04 + (0.07 if j == 1 else 0)), paper, wood, rot=0.1)
            x += 0.42
        elif kind == "coins":
            for j in range(4):
                k.cyl(f"coins{seed}_{i}_{j}", 0.07, 0.07, 0.025, (x + 0.08 + (j % 2) * 0.05, y + (j // 2) * 0.05, z + j * 0.02), gold, v=12, bevel=0.005)
            x += 0.25
        else:
            k.sack(f"sack{seed}_{i}", 0.17, (x + 0.17, y, z), cloth, wood)
            x += 0.38
        i += 1


def shop(k, nation):
    """[U-661] a merchant pavilion: its front (counter, awning, coin sign) looks to −y"""
    L = SHOP_LOOKS[nation]
    stone = k.mat("stone", L["stone"], vary=0.25, grain=4, bands=3.0)
    wood = k.mat("wood", L["wood"], rough=0.45, vary=0.22, grain=14)
    planks = k.mat("planks", tuple(c * 1.25 for c in L["wood"]), vary=0.25, grain=18, bands=9.0)
    tiles = k.mat("tiles", L["roof"], rough=0.5, vary=0.2, grain=10, bands=6.0)
    trim = k.mat("trim", L["trim"], rough=0.35, metal=0.6, vary=0.1)
    cloth, cloth2 = k.mat("cloth", L["cloth"], vary=0.12), k.mat("cloth2", L["cloth2"], vary=0.12)
    banner = k.mat("banner", L["banner"], vary=0.15)
    glow = k.mat("glow", L["glow"], emit=2.2, vary=0.05)
    gold = k.mat("coin", (0.9, 0.62, 0.12), rough=0.25, metal=0.85, vary=0.08)
    dark = k.mat("dark", (0.03, 0.025, 0.02), vary=0.1)
    # the stone base, a step at the front, the wooden floor
    k.box("base", (4.8, 3.6, 0.4), (0, 0, 0), stone, bevel=0.06)
    k.box("step", (2.0, 0.5, 0.2), (0, -2.05, 0), stone, bevel=0.04)
    k.box("floor", (4.4, 3.2, 0.1), (0, 0, 0.4), planks, bevel=0.02)
    # posts on stone feet, the beams round their tops
    for sx in (-1, 1):
        for sy in (-1, 1):
            k.cyl(f"foot{sx}{sy}", 0.2, 0.17, 0.15, (sx * 2.0, sy * 1.4, 0.5), stone, v=10)
            k.cyl(f"post{sx}{sy}", 0.13, 0.12, 2.5, (sx * 2.0, sy * 1.4, 0.6), wood, v=12)
    for sy in (-1, 1):
        k.box(f"beam_y{sy}", (4.35, 0.2, 0.26), (0, sy * 1.4, 2.85), wood, bevel=0.03)
        k.box(f"trim_y{sy}", (4.4, 0.22, 0.06), (0, sy * 1.4, 3.08), trim, bevel=0.01)
    for sx in (-1, 1):
        k.box(f"beam_x{sx}", (0.2, 2.9, 0.26), (sx * 2.0, 0, 2.85), wood, bevel=0.03)
    # walls: the back wall to the beam, low side walls; shelves with goods on the back wall
    k.box("back_wall", (3.9, 0.14, 2.35), (0, 1.35, 0.5), planks, bevel=0.02)
    for sx in (-1, 1):
        k.box(f"side_wall{sx}", (0.12, 2.6, 1.1), (sx * 1.95, 0, 0.5), planks, bevel=0.02)
    for z in (1.55, 2.15):
        k.box(f"shelf{z}", (3.4, 0.38, 0.06), (0, 1.1, z), wood, bevel=0.01)
        goods(k, -1.6, 1.6, 1.1, z + 0.06, wood, trim, int(z * 10))
    # the counter with goods on it
    k.box("counter", (3.4, 0.7, 1.0), (0, -0.95, 0.5), planks, bevel=0.03)
    k.box("counter_top", (3.6, 0.86, 0.08), (0, -0.95, 1.5), wood, bevel=0.02)
    k.box("counter_trim", (3.62, 0.04, 0.12), (0, -1.39, 1.4), trim, bevel=0.01)
    goods(k, -1.65, 1.65, -0.95, 1.58, wood, trim, 7 if nation == "fire" else 11)
    # goods on the ground beside it
    sackcloth = k.mat("sack_out", (0.42, 0.33, 0.2), vary=0.25, grain=20)
    k.sack("sack_l1", 0.3, (-2.65, -1.55, 0.0), sackcloth, wood)
    k.sack("sack_l2", 0.24, (-2.2, -2.05, 0.0), sackcloth, wood)
    k.crate("crate_r", 0.5, (2.55, -1.75, 0.0), planks, trim, rot=0.25)
    k.cyl("barrel", 0.28, 0.3, 0.75, (2.95, -0.9, 0.0), planks, v=14, bevel=0.03)
    k.cyl("barrel_hoop", 0.31, 0.31, 0.06, (2.95, -0.9, 0.5), trim, v=14, bevel=0.01)
    # the striped awning over the counter, lanterns under the front beam
    k.cloth("awning", 4.3, 1.15, 0.12, (0, -1.5, 2.82), cloth, tilt=0.42, stripes=(cloth2, 9))
    for sx in (-1, 1):
        k.lantern(f"lantern{sx}", (sx * 1.65, -1.42, 2.72), glow, dark, size=0.16, cord=0.2)
    # the lower roof, the upper storey, the upper roof, the coin sign on top
    k.roof("roof1", 4.0, 2.8, 1.05, 0.65, (0, 0, 3.12), tiles, curve=0.3, under=wood, edge=trim)
    k.box("storey", (2.0, 1.4, 0.75), (0, 0, 3.95), planks, bevel=0.03)
    k.box("storey_trim", (2.08, 1.48, 0.07), (0, 0, 4.65), trim, bevel=0.01)
    for sx in (-1, 1):
        k.box(f"window{sx}", (0.5, 0.05, 0.35), (sx * 0.5, -0.72, 4.15), dark, bevel=0.01)
    k.roof("roof2", 2.0, 1.4, 0.8, 0.45, (0, 0, 4.72), tiles, curve=0.22, under=wood, edge=trim)
    k.cyl("finial", 0.07, 0.05, 0.45, (0, 0, 5.5), trim, v=8)
    k.coin("coin_sign", 0.48, (0, 0.08, 6.38), gold, trim, dark)
    # the team banner: a pole with a gold knob, a crossbar, the cloth in the nation's colour with a gold disc
    k.cyl("pole", 0.05, 0.045, 4.7, (2.55, -1.0, 0.4), wood, v=8)
    k.ball("pole_knob", 0.09, (2.55, -1.0, 5.15), gold, sub=1)
    k.box("crossbar", (0.8, 0.05, 0.05), (2.9, -1.0, 4.9), wood, bevel=0)
    k.flag("banner", 0.64, 1.7, (2.95, -1.0, 4.9), banner)
    k.cyl("banner_disc", 0.16, 0.16, 0.03, (2.95, -1.03, 4.15), gold, v=20, bevel=0.005, rot=(math.pi / 2, 0, 0))


def secret_shop(k):
    """[U-660] a hidden trader under a rock arch: a small stall, a curtain, crates and potions, violet lanterns (one neutral look)"""
    rock = k.mat("arch_rock", (0.06, 0.055, 0.05), vary=0.3, grain=4, top=0.8, top_rgb=(0.04, 0.08, 0.025))
    flat = k.mat("flat_rock", (0.09, 0.085, 0.08), vary=0.3, grain=5)
    wood = k.mat("wood", (0.14, 0.08, 0.04), rough=0.5, vary=0.25, grain=14)
    planks = k.mat("planks", (0.2, 0.12, 0.06), vary=0.25, grain=18, bands=9.0)
    curtain = k.mat("curtain", (0.12, 0.03, 0.18), vary=0.15)
    violet = k.mat("violet", (0.45, 0.12, 0.95), emit=2.0, vary=0.05)
    dark = k.mat("dark", (0.03, 0.025, 0.03), vary=0.1)
    potion = k.mat("potion", (0.35, 0.08, 0.6), rough=0.15, emit=1.5, vary=0.1)
    # the rock arch: two pillars, a big rock behind, a slab across the top
    k.lump("rock_l", 3, 1.25, 3.3, rock, rough=0.25)
    k.lump("rock_r", 5, 1.1, 2.9, rock, rough=0.25)
    k.lump("rock_b", 9, 2.0, 3.6, rock, rough=0.2)
    k.lump("rock_t", 13, 2.6, 1.3, rock, rough=0.2)
    import bpy
    for name, loc, sc in (("rock_l", (-2.1, 0.2, 0), (1, 1, 1)), ("rock_r", (2.0, 0.35, 0), (1, 1, 1)), ("rock_b", (0, 1.5, 0), (1.2, 0.7, 1)),
                          ("rock_t", (0, 0.4, 2.75), (1.15, 0.55, 1))):
        ob = bpy.data.objects[name]
        ob.location, ob.scale = loc, sc
    # flat stones on the ground in front
    for i, (x, y) in enumerate(((-0.8, -1.6), (0.5, -1.9), (1.3, -1.3))):
        ob = k.lump(f"flag{i}", 21 + i, 0.45, 0.12, flat, rough=0.15, sub=2)
        ob.location = (x, y, 0)
    # the stall: a counter, two posts, a curtain behind, a hanging sign
    k.box("counter", (2.4, 0.6, 0.95), (0, -0.45, 0), planks, bevel=0.03)
    k.box("counter_top", (2.6, 0.75, 0.07), (0, -0.45, 0.95), wood, bevel=0.02)
    for sx in (-1, 1):
        k.cyl(f"post{sx}", 0.09, 0.08, 2.5, (sx * 1.25, -0.6, 0), wood, v=10)
    k.box("lintel", (2.7, 0.14, 0.16), (0, -0.6, 2.42), wood, bevel=0.02)
    k.box("curtain", (2.6, 0.06, 2.3), (0, 0.55, 0), curtain, bevel=0.02)
    goods(k, -1.15, 1.15, -0.45, 1.02, wood, dark, 23)
    for i in range(5):  # little glowing bottles
        x = -0.9 + i * 0.42
        k.ball(f"potion{i}", 0.07, (x, -0.72, 1.1), potion, sub=2, scale=(1, 1, 1.3))
        k.cyl(f"potion{i}_neck", 0.025, 0.02, 0.08, (x, -0.72, 1.17), dark, v=6, bevel=0)
    # violet lanterns under the arch and on the lintel
    for i, (x, y, z) in enumerate(((-0.9, -0.6, 2.4), (0.9, -0.6, 2.4), (0, -0.2, 3.0))):
        k.lantern(f"lantern{i}", (x, y, z), violet, dark, size=0.15, cord=0.25)
    # a crooked sign post with a glowing eye-like rune, crates and a sack outside
    k.cyl("sign_post", 0.06, 0.05, 1.9, (-2.0, -1.5, 0), wood, v=8, rot=(0, 0.12, 0))
    k.box("sign", (0.7, 0.07, 0.45), (-1.95, -1.55, 1.35), planks, bevel=0.02, rot=(0, 0, 0.1))
    k.cyl("sign_rune", 0.12, 0.12, 0.03, (-1.95, -1.6, 1.58), violet, v=16, bevel=0.005, rot=(math.pi / 2, 0, 0))
    k.crate("crate_a", 0.45, (1.8, -1.3, 0), planks, dark, rot=0.3)
    k.crate("crate_b", 0.35, (1.85, -1.3, 0.45), planks, dark, rot=-0.2)
    k.sack("sack", 0.25, (-1.4, -1.9, 0), k.mat("sackcloth", (0.3, 0.24, 0.16), vary=0.25, grain=20), wood)


# [U-661] the lane buildings of the two nations: fire = dark basalt, red lacquer, gold, a burning brazier / flame heart;
# earth = sandstone, green, bronze, a glowing green crystal
TOWER_LOOKS = {
    "fire": {"stone": (0.06, 0.05, 0.045), "accent": (0.33, 0.03, 0.02), "roof": (0.36, 0.035, 0.02), "metal": (0.05, 0.045, 0.045),
             "trim": (0.75, 0.48, 0.08), "glow": (1.0, 0.32, 0.04), "banner": (0.5, 0.03, 0.02)},
    "earth": {"stone": (0.30, 0.28, 0.21), "accent": (0.05, 0.19, 0.07), "roof": (0.05, 0.19, 0.065), "metal": (0.36, 0.22, 0.07),
              "trim": (0.5, 0.32, 0.1), "glow": (0.15, 1.0, 0.3), "banner": (0.05, 0.21, 0.07)},
}


def tower_mats(k, nation):
    L = TOWER_LOOKS[nation]
    return {"stone": k.mat("stone", L["stone"], vary=0.25, grain=4, bands=2.5), "plain": k.mat("plain", L["stone"], vary=0.2, grain=5),
            "accent": k.mat("accent", L["accent"], rough=0.45, vary=0.15), "tiles": k.mat("tiles", L["roof"], rough=0.5, vary=0.2, grain=10, bands=6.0),
            "metal": k.mat("metal", L["metal"], rough=0.35, metal=0.8, vary=0.1), "trim": k.mat("trim", L["trim"], rough=0.3, metal=0.7, vary=0.1),
            "glow": k.mat("glow", L["glow"], emit=1.4, vary=0.05), "dark": k.mat("dark", (0.02, 0.018, 0.015), vary=0.1),
            "banner": k.mat("banner", L["banner"], vary=0.15)}


def heart(k, M, nation, z, size):
    """the glowing heart on top: a brazier with a flame (fire) or a crystal (earth), `size` metres high, standing at z"""
    if nation == "fire":
        k.cyl("brazier", size * 0.28, size * 0.45, size * 0.3, (0, 0, z), M["metal"], v=12)
        k.ring("brazier_rim", size * 0.45, 0.04, (0, 0, z + size * 0.3), M["trim"], seg=16)
        k.cyl("flame", size * 0.36, 0.02, size * 0.75, (0, 0, z + size * 0.25), M["glow"], v=10, bevel=0)
        k.cyl("flame2", size * 0.22, 0.02, size * 0.55, (size * 0.12, 0.05, z + size * 0.3), M["glow"], v=8, bevel=0, rot=(0, 0.25, 0))
    else:
        k.cyl("socket", size * 0.3, size * 0.22, size * 0.15, (0, 0, z), M["trim"], v=12)
        k.ball("crystal", size * 0.42, (0, 0, z + size * 0.5), M["glow"], sub=1, scale=(0.8, 0.8, 1.6))


def turret(k, nation):
    """[U-661] a defence tower: a stone foot, a tapering shaft with bands and window slits, a lookout with a railing, a pointed roof, the heart"""
    M = tower_mats(k, nation)
    k.cyl("plinth", 1.35, 1.2, 0.7, (0, 0, 0), M["plain"], v=8, smooth=False, bevel=0.05)
    k.ring("plinth_ring", 1.22, 0.05, (0, 0, 0.7), M["trim"], seg=16)
    k.cyl("shaft", 0.95, 0.68, 4.7, (0, 0, 0.7), M["stone"], v=8, smooth=False, bevel=0.03)
    for i, (z, r) in enumerate(((1.4, 0.93), (2.9, 0.84), (4.5, 0.74))):
        k.cyl(f"band{i}", r + 0.04, r + 0.03, 0.2, (0, 0, z), M["accent"], v=8, smooth=False, bevel=0.02)
    for i in range(4):  # window slits on four sides
        a = i * math.pi / 2
        k.box(f"slit{i}", (0.16, 0.12, 0.55), (math.sin(a) * 0.8, -math.cos(a) * 0.8, 3.4), M["dark"], bevel=0.01, rot=(0, 0, a))
    k.cyl("emblem", 0.3, 0.3, 0.05, (0, -0.9, 2.25), M["trim"], v=16, bevel=0.01, rot=(math.pi / 2, 0, 0))
    k.cyl("deck", 1.25, 1.15, 0.3, (0, 0, 5.4), M["accent"], v=8, smooth=False, bevel=0.03)
    for i in range(8):
        a = (i + 0.5) * math.pi / 4
        k.cyl(f"rail_post{i}", 0.05, 0.05, 0.5, (math.cos(a) * 1.12, math.sin(a) * 1.12, 5.7), M["metal"], v=6, bevel=0)
    k.ring("rail", 1.12, 0.045, (0, 0, 6.2), M["trim"], seg=24)
    k.cyl("chamber", 0.8, 0.75, 1.15, (0, 0, 5.7), M["stone"], v=8, smooth=False, bevel=0.02)
    for i in range(4):
        a = i * math.pi / 2 + math.pi / 4
        k.box(f"window{i}", (0.34, 0.1, 0.5), (math.sin(a) * 0.74, -math.cos(a) * 0.74, 6.0), M["dark"], bevel=0.01, rot=(0, 0, a))
    k.cyl("roof", 1.45, 0.06, 1.55, (0, 0, 6.85), M["tiles"], v=8, smooth=False, bevel=0.02)
    k.ring("roof_rim", 1.42, 0.05, (0, 0, 6.88), M["trim"], seg=8)
    heart(k, M, nation, 8.35, 0.9)


def inhibitor(k, nation):
    """[U-661] a small shrine: a round stone plinth, six columns with a ring beam and horns, the big crystal / flame heart rising in the middle"""
    M = tower_mats(k, nation)
    k.cyl("step", 2.05, 2.0, 0.15, (0, 0, 0), M["plain"], v=24, bevel=0.03)
    k.cyl("plinth", 1.9, 1.85, 0.4, (0, 0, 0.15), M["stone"], v=24, bevel=0.04)
    k.ring("plinth_ring", 1.86, 0.04, (0, 0, 0.55), M["trim"], seg=32)
    k.cyl("dais", 0.85, 0.7, 0.55, (0, 0, 0.55), M["accent"], v=12, bevel=0.03)
    for i in range(6):
        a = (i + 0.5) * math.pi / 3
        x, y = math.cos(a) * 1.5, math.sin(a) * 1.5
        k.cyl(f"col{i}", 0.15, 0.13, 2.3, (x, y, 0.55), M["accent"], v=10)
        k.cyl(f"cap{i}", 0.2, 0.24, 0.16, (x, y, 2.85), M["trim"], v=10)
        k.cyl(f"horn{i}", 0.09, 0.01, 0.6, (x * 1.02, y * 1.02, 3.0), M["trim"], v=6, bevel=0, rot=(-y * 0.25, x * 0.25, 0))
    k.ring("beam", 1.5, 0.11, (0, 0, 3.0), M["accent"], seg=36, tube=8)
    if nation == "fire":
        k.ball("core", 0.62, (0, 0, 2.0), M["glow"], sub=2, scale=(1, 1, 1.15))
        k.cyl("core_flame", 0.42, 0.02, 1.6, (0, 0, 2.3), M["glow"], v=10, bevel=0)
    else:
        k.ball("core", 0.62, (0, 0, 2.2), M["glow"], sub=1, scale=(0.75, 0.75, 1.85))
    k.ring("halo", 0.95, 0.03, (0, 0, 2.2), M["trim"], seg=24)


def nexus(k, nation):
    """[U-661] the great temple: a terrace with steps, three storeys under three roofs with upturned eaves, the heart on top, two banners"""
    M = tower_mats(k, nation)
    k.box("terrace", (6.4, 6.4, 0.8), (0, 0, 0), M["stone"], bevel=0.06)
    for i in range(3):
        k.box(f"stair{i}", (2.2, 0.35, 0.8 - i * 0.26), (0, -3.38 - i * 0.33, 0), M["plain"], bevel=0.03)
    for sx in (-1, 1):
        for sy in (-1, 1):
            k.cyl(f"col{sx}{sy}", 0.22, 0.2, 1.5, (sx * 2.15, sy * 2.15, 0.8), M["accent"], v=10)
    k.box("hall1", (4.3, 4.3, 1.5), (0, 0, 0.8), M["plain"], bevel=0.04)
    k.box("door", (1.0, 0.1, 1.15), (0, -2.15, 0.8), M["dark"], bevel=0.02)
    k.box("door_trim", (1.2, 0.12, 0.12), (0, -2.17, 1.95), M["trim"], bevel=0.01)
    k.roof("roof1", 4.6, 4.6, 0.9, 0.6, (0, 0, 2.3), M["tiles"], curve=0.32, under=M["accent"], edge=M["trim"])
    k.box("hall2", (3.0, 3.0, 1.2), (0, 0, 3.05), M["plain"], bevel=0.04)
    k.roof("roof2", 3.2, 3.2, 0.8, 0.45, (0, 0, 4.25), M["tiles"], curve=0.25, under=M["accent"], edge=M["trim"])
    k.box("hall3", (1.8, 1.8, 1.0), (0, 0, 4.95), M["plain"], bevel=0.03)
    k.roof("roof3", 2.0, 2.0, 0.75, 0.4, (0, 0, 5.95), M["tiles"], curve=0.2, under=M["accent"], edge=M["trim"])
    k.cyl("pedestal", 0.45, 0.35, 0.5, (0, 0, 6.65), M["trim"], v=12)
    heart(k, M, nation, 7.1, 2.0)
    for sx in (-1, 1):  # banners at the front corners of the terrace
        k.cyl(f"pole{sx}", 0.05, 0.045, 3.2, (sx * 2.9, -2.9, 0.8), M["metal"], v=8)
        k.box(f"bar{sx}", (0.7, 0.05, 0.05), (sx * 2.9 - sx * 0.3, -2.9, 3.85), M["metal"], bevel=0)
        k.flag(f"flag{sx}", 0.55, 1.4, (sx * 2.9 - sx * 0.32, -2.9, 3.85), M["banner"])


def air_temple(k):
    """[U-661] the air nomads' temple: a white stone hall on a terrace, four slender towers and a tall middle one with blue pointed roofs and golden tops"""
    white = k.mat("white", (0.62, 0.58, 0.5), vary=0.12, grain=5, bands=2.0)
    plain = k.mat("plain", (0.68, 0.64, 0.56), vary=0.1, grain=6)
    blue = k.mat("blue", (0.05, 0.15, 0.45), rough=0.45, vary=0.18, grain=10, bands=5.0)
    gold = k.mat("gold", (0.85, 0.6, 0.12), rough=0.25, metal=0.85, vary=0.08)
    dark = k.mat("dark", (0.03, 0.03, 0.04), vary=0.1)
    k.box("terrace", (9.8, 7.6, 1.0), (0, 0, 0), white, bevel=0.08)
    for i in range(3):
        k.box(f"stair{i}", (2.6, 0.4, 1.0 - i * 0.32), (0, -4.0 - i * 0.38, 0), plain, bevel=0.03)
    k.box("hall", (6.4, 4.4, 3.2), (0, 0, 1.0), plain, bevel=0.05)
    for i, x in enumerate((-2.0, 0.0, 2.0)):  # arches on the front, the back and the sides
        k.box(f"arch{i}", (0.9, 0.1, 1.9 if x else 2.3), (x, -2.21, 1.0), dark, bevel=0.03)
        k.box(f"arch_b{i}", (0.9, 0.1, 1.9), (x, 2.21, 1.0), dark, bevel=0.03)
    k.box("band", (6.5, 4.5, 0.15), (0, 0, 3.9), gold, bevel=0.02)
    k.roof("roof", 6.4, 4.4, 1.5, 0.6, (0, 0, 4.2), blue, curve=0.25, under=plain, edge=gold)
    for sx in (-1, 1):
        for sy in (-1, 1):
            x, y = sx * 4.1, sy * 2.95
            k.cyl(f"tower{sx}{sy}", 0.78, 0.68, 6.5, (x, y, 1.0), white, v=12, bevel=0.03)
            k.ring(f"tower_band{sx}{sy}", 0.72, 0.05, (x, y, 6.2), gold, seg=16)
            k.box(f"tower_win{sx}{sy}", (0.3, 0.1, 0.6), (x, y - sy * 0.7, 5.6), dark, bevel=0.01)
            k.cyl(f"tower_roof{sx}{sy}", 1.05, 0.03, 2.6, (x, y, 7.5), blue, v=12, smooth=False, bevel=0.02)
            k.ball(f"tower_ball{sx}{sy}", 0.17, (x, y, 10.15), gold, sub=2)
            k.cyl(f"tower_spike{sx}{sy}", 0.05, 0.01, 0.55, (x, y, 10.25), gold, v=6, bevel=0)
    k.cyl("middle", 1.15, 1.05, 4.9, (0, 0, 4.6), white, v=12, bevel=0.03)
    k.ring("middle_band", 1.1, 0.06, (0, 0, 9.2), gold, seg=24)
    k.cyl("middle_roof", 1.6, 0.04, 3.0, (0, 0, 9.5), blue, v=12, smooth=False, bevel=0.02)
    k.ball("middle_ball", 0.25, (0, 0, 12.55), gold, sub=2)
    k.cyl("middle_spike", 0.06, 0.01, 0.55, (0, 0, 12.7), gold, v=6, bevel=0)


# [U-638][U-663] the volcano's mountain for a volcano of radius 24 cells (map_places: foot = kMountainDepth · R · 1.05, crater rim =
# kCraterDepth · R · 1.25, height = 1.15 × the foot radius, as the old drawn cone): its outline (radius, height) as parts of the foot
# radius / the height. src/client/drawn_fx.cpp kVolcanoProfile keeps the same numbers (the lava streams are drawn along it).
UNITS_PER_M = 38.9
VOLCANO_R = 24 * 32 / UNITS_PER_M  # metres
VOLCANO_FOOT, VOLCANO_RIM = 0.42 * 1.05 * VOLCANO_R, 0.15 * 1.25 * VOLCANO_R
VOLCANO_H = VOLCANO_FOOT * 1.15
VOLCANO_PROFILE = [(1.0, 0.0), (0.93, 0.06), (0.84, 0.15), (0.74, 0.28), (0.62, 0.46), (0.53, 0.62), (0.489, 0.86), (0.442, 0.97), (0.4252, 1.0)]


def volcano(k):
    """[U-638][U-663] the mountain of a volcano: a cone of dark basalt with furrows running down, grey ash on the gentler parts, a
    jagged rim, the crater's glowing walls and its lava lake (the streams, the glow and the smoke are drawn by the game on top)"""
    import random
    rnd = random.Random(5)
    rb, rc, H = VOLCANO_FOOT, VOLCANO_RIM, VOLCANO_H
    basalt = k.mat("basalt", (0.09, 0.08, 0.072), rough=0.9, vary=0.45, grain=2.5, top=0.78, top_rgb=(0.2, 0.185, 0.165))
    scorch = k.mat("scorched", (0.08, 0.028, 0.015), rough=0.85, vary=0.35, grain=5)
    crater = k.mat("crater_wall", (0.45, 0.07, 0.015), rough=0.9, emit=0.5, vary=0.5, grain=5, emit_vary=True)
    lava = k.mat("lava_lake", (1.0, 0.2, 0.015), emit=1.7, vary=0.7, grain=5, emit_vary=True)
    crust = k.mat("crust", (0.03, 0.022, 0.02), rough=0.95, vary=0.3, grain=8)
    outer = [(rb * r, H * z) for r, z in VOLCANO_PROFILE]
    inner = [(rc * 0.94, H * 0.995), (rc * 0.82, H * 0.95), (rc * 0.72, H * 0.915), (0.0, H * 0.9)]
    k.lathe("mountain", outer + inner, basalt, seg=72, seed=3, wobble=0.035, gullies=0.07, rough=0.22, steps=2)
    k.lathe("crater_glow", [(rc * 0.9, H * 0.985), (rc * 0.8, H * 0.945), (rc * 0.7, H * 0.925), (0.0, H * 0.92)], crater, seg=48, seed=4, gullies=0.04)
    k.cyl("lake", rc * 0.76, rc * 0.76, 0.06, (0, 0, H * 0.925), lava, v=40, bevel=0)
    for i in range(9):  # cooled crusts floating on the lake
        a, d = rnd.uniform(0, 6.28), rnd.uniform(0.1, 0.6) * rc
        ob = k.lump(f"crust{i}", 40 + i, rnd.uniform(0.35, 0.75), 0.08, crust, rough=0.45, sub=2)
        ob.location = (math.cos(a) * d, math.sin(a) * d, H * 0.93)
    for i in range(16):  # the jagged rim: broken rocks round the crater's edge, scorched red on their inner side
        a = i / 16 * 2 * math.pi + rnd.uniform(-0.12, 0.12)
        ob = k.lump(f"rim{i}", 60 + i, rnd.uniform(0.45, 0.8), rnd.uniform(0.35, 0.9), scorch if i % 3 == 0 else basalt, rough=0.35, sub=2)
        ob.location = (math.cos(a) * rc * 1.02, math.sin(a) * rc * 1.02, H * 0.96)
        ob.rotation_euler = (rnd.uniform(-0.2, 0.2), rnd.uniform(-0.2, 0.2), rnd.uniform(0, 6.28))
    for i in range(6):  # loose blocks on the slopes and at the foot
        a, f = rnd.uniform(0, 6.28), rnd.uniform(0.75, 0.97)
        z = next(H * z1 + (H * z0 - H * z1) * (f - r1) / (r0 - r1) for (r0, z0), (r1, z1) in zip(VOLCANO_PROFILE, VOLCANO_PROFILE[1:]) if r1 <= f <= r0)
        ob = k.lump(f"block{i}", 80 + i, rnd.uniform(0.6, 1.0), rnd.uniform(0.5, 0.9), basalt, rough=0.35, sub=2)
        ob.location = (math.cos(a) * rb * f, math.sin(a) * rb * f, z - 0.1)


def swamp_tree(k, i):
    """[U-638][U-663] a gnarled swamp tree (3 looks): roots arching into the mud, a crooked leaning trunk with knots, bent limbs with
    dark leaf clumps, grey-green moss hanging from them; about 6.5 m high (the game scales it per tree)"""
    import random
    rnd = random.Random(31 + i * 17)
    bark = k.mat("bark", (0.075, 0.052, 0.032), rough=0.85, vary=0.35, grain=14)  # (the colours of the old drawn tree)
    root_m = k.mat("roots", (0.065, 0.046, 0.03), rough=0.9, vary=0.3, grain=10, top=0.7, top_rgb=(0.07, 0.09, 0.035))
    leaf = k.mat("leaf", (0.045, 0.07, 0.022), vary=0.4, grain=5, top=0.45, top_rgb=(0.1, 0.14, 0.042))
    moss = k.mat("moss", (0.25, 0.3, 0.16), vary=0.35, grain=25)
    for j in range(5):  # roots: out of the trunk, arched, into the mud
        a = j / 5 * 2 * math.pi + rnd.uniform(-0.3, 0.3)
        L = rnd.uniform(1.0, 1.6)
        ca, sa = math.cos(a), math.sin(a)
        k.tube(f"root{j}", [(ca * 0.1, sa * 0.1, 0.75), (ca * L * 0.45, sa * L * 0.45, 0.55), (ca * L * 0.8, sa * L * 0.8, 0.2), (ca * L, sa * L, -0.05)],
               [0.24, 0.17, 0.11, 0.06], root_m, v=7)
    lean = rnd.uniform(-0.7, 0.7)
    side = rnd.uniform(-0.4, 0.4)
    bend = [rnd.uniform(-0.35, 0.35) for _ in range(6)]
    trunk = [(0, 0, 0), (lean * 0.15 + bend[0], side * 0.1 - bend[1] * 0.5, 1.1), (lean * 0.45 + 0.25 + bend[2], side * 0.3 + bend[3] * 0.5, 2.2),
             (lean * 0.75 - 0.35 + bend[4], side * 0.5 - bend[5] * 0.5, 3.3), (lean * 0.9 + bend[1], side * 0.7, 4.3), (lean, side, 5.2)]
    k.tube("trunk", trunk, [0.55, 0.42, 0.36, 0.31, 0.26, 0.2], bark, v=10)
    for j in range(3):  # knots
        p = trunk[1 + j]
        k.clump(f"knot{j}", 200 + j, 0.2, (p[0] + 0.25, p[1] - 0.2, p[2]), bark, rough=0.3, squash=1.0, sub=1)
    ends = []
    n_limbs = 3 + i % 2
    for j in range(n_limbs):  # bent limbs, each with a crook halfway
        f = trunk[3 + j % 3]
        a = j / n_limbs * 2 * math.pi + rnd.uniform(-0.4, 0.4)
        out = rnd.uniform(1.9, 3.0)
        knee = (f[0] + math.cos(a) * out * 0.5, f[1] + math.sin(a) * out * 0.45, f[2] + rnd.uniform(0.2, 0.7))
        end = (f[0] + math.cos(a + 0.45) * out, f[1] + math.sin(a + 0.45) * out * 0.8, knee[2] + rnd.uniform(0.4, 0.9))
        k.tube(f"limb{j}", [f, knee, end], [0.17, 0.12, 0.06], bark, v=8)
        ends.append(end)
    for j, e in enumerate(ends):  # dark leaf clumps at the ends and on top
        k.clump(f"leaves{j}", 300 + i * 10 + j, rnd.uniform(0.8, 1.15), (e[0], e[1], e[2] + 0.15), leaf, rough=0.45, squash=0.65)
    top = trunk[-1]
    k.clump("crown", 350 + i, 1.1, (top[0], top[1], top[2] + 0.45), leaf, rough=0.45, squash=0.7)
    for j, e in enumerate(ends):  # moss hanging from the limbs
        for q in range(5):
            f = 0.3 + 0.16 * q
            sx = trunk[3][0] + (e[0] - trunk[3][0]) * f
            sy = trunk[3][1] + (e[1] - trunk[3][1]) * f
            sz = trunk[3][2] + (e[2] - trunk[3][2]) * f - 0.1
            L = rnd.uniform(1.2, 2.8)
            k.tube(f"moss{j}_{q}", [(sx, sy, sz), (sx + 0.08, sy, sz - L * 0.4), (sx - 0.05, sy + 0.05, sz - L * 0.75), (sx + 0.03, sy, sz - L)],
                   [0.1, 0.08, 0.05, 0.015], moss, v=5)


def portal(k):
    """[U-350][U-663] the spirit portal's ring: eight leaning standing stones with glowing spirit runes on their inner faces, a broken
    ring of flagstones between them (the light column over it is the game's effect)"""
    import random
    rnd = random.Random(9)
    stone = k.mat("menhir", (0.13, 0.135, 0.12), vary=0.3, grain=4, top=0.75, top_rgb=(0.06, 0.1, 0.04))
    flags = k.mat("flags", (0.16, 0.16, 0.15), vary=0.3, grain=6)
    rune = k.mat("spirit_rune", (0.3, 0.62, 1.0), emit=2.2, vary=0.05)
    for i in range(8):
        a = i / 8 * 2 * math.pi
        h = rnd.uniform(1.7, 2.4)
        ob = k.lump(f"stone{i}", 400 + i, 0.42, h, stone, rough=0.22, spike=0.4, sub=2)
        ob.location = (math.cos(a) * 3.3, math.sin(a) * 3.3, -0.05)
        ob.rotation_euler = (rnd.uniform(-0.08, 0.08), rnd.uniform(-0.08, 0.08), a)
        ob.scale = (1.0, 0.7, 1.0)
        k.box(f"rune{i}", (0.2, 0.08, 0.6), (math.cos(a) * 2.86, math.sin(a) * 2.86, h * 0.35), rune, bevel=0.015, rot=(0, 0, a + math.pi / 2))
        for j in range(2):  # the flagstones of the ring between this stone and the next
            b = a + (j + 1) / 3 * 2 * math.pi / 8
            if rnd.random() < 0.8:
                fl = k.lump(f"flag{i}_{j}", 500 + i * 3 + j, rnd.uniform(0.35, 0.5), 0.1, flags, rough=0.15, sub=2)
                fl.location = (math.cos(b) * 2.9, math.sin(b) * 2.9, 0)


# [U-657][U-663] the Dota-like runes (RuneKind order; the game's kRuneCol): each its own glowing sign, floating (the game lifts it)
RUNE_COL = [(70, 120, 255), (255, 70, 50), (255, 225, 80), (175, 120, 255), (80, 220, 90), (240, 100, 230), (150, 210, 255), (255, 190, 40),
            (60, 170, 230), (210, 170, 255)]


def rune(k, i):
    """rune i: 0 double damage (crossed blades), 1 haste (swept wings), 2 illusion (three crystals), 3 invisibility (a clear crystal in a
    wisp), 4 regeneration (leaves), 5 arcane (an orb in two rings), 6 shield, 7 bounty (a gold coin), 8 water (a drop), 9 wisdom (an open book)"""
    lin = tuple((c / 255) ** 2.2 for c in RUNE_COL[i])
    glow = k.mat("glow", lin, rough=0.2, emit=2.2, vary=0.1)
    dim = k.mat("dim", tuple(c * 0.35 for c in lin), rough=0.3, emit=0.6, vary=0.1)
    metal = k.mat("silver", (0.6, 0.62, 0.66), rough=0.25, metal=0.9, vary=0.05)
    gold = k.mat("gold", (0.85, 0.6, 0.12), rough=0.25, metal=0.85, vary=0.08)

    def crystal(name, r, z, m=glow, x=0.0, y=0.0):
        return k.ball(name, r, (x, y, z), m, sub=1, scale=(0.62, 0.62, 1.5))
    if i == 0:
        crystal("core", 0.2, 0.42)
        for s in (-1, 1):
            k.box(f"blade{s}", (0.07, 0.03, 0.7), (s * 0.05, 0.12, 0.08), metal, bevel=0.01, rot=(0, s * 0.6, 0))
    elif i == 1:
        crystal("core", 0.18, 0.42)
        for s in (-1, 1):
            k.box(f"wing{s}", (0.42, 0.03, 0.16), (s * 0.24, 0.05, 0.5), dim, bevel=0.01, rot=(0, s * 0.45, s * 0.35))
            k.box(f"wing2{s}", (0.3, 0.03, 0.12), (s * 0.2, 0.08, 0.32), dim, bevel=0.01, rot=(0, s * 0.45, s * 0.35))
    elif i == 2:
        for j in range(3):
            a = j / 3 * 2 * math.pi
            crystal(f"c{j}", 0.13, 0.4 + 0.05 * j, x=math.cos(a) * 0.17, y=math.sin(a) * 0.17)
    elif i == 3:
        k.ball("core", 0.2, (0, 0, 0.42), k.mat("clear", lin, rough=0.05, emit=0.8, alpha=0.4), sub=1, scale=(0.62, 0.62, 1.5))
        k.tube("wisp", [(0.26 * math.cos(t * 0.45), 0.26 * math.sin(t * 0.45), 0.08 + t * 0.035) for t in range(22)], [0.035 * (1 - t / 24) + 0.006 for t in range(22)], dim, v=6)
    elif i == 4:
        crystal("core", 0.18, 0.42)
        for j in range(4):
            a = j / 4 * 2 * math.pi
            k.ball(f"leaf{j}", 0.13, (math.cos(a) * 0.2, math.sin(a) * 0.2, 0.18), dim, sub=2, scale=(1.4, 0.5, 0.25)).rotation_euler = (0.4, 0, a)
    elif i == 5:
        k.ball("orb", 0.17, (0, 0, 0.42), glow, sub=3)
        for j, rot in enumerate(((1.1, 0, 0), (0, 1.1, 0.6))):
            k.ring(f"ring{j}", 0.29, 0.022, (0, 0, 0.42), metal, seg=32).rotation_euler = rot
    elif i == 6:
        k.cyl("shield", 0.3, 0.22, 0.06, (0, 0.03, 0.42), dim, v=6, bevel=0.02, rot=(math.pi / 2, 0, 0)).scale = (1, 1.25, 1)
        k.ring("rim", 0.29, 0.025, (0, 0, 0.42), metal, seg=6).rotation_euler = (math.pi / 2, 0, 0)
        crystal("boss", 0.1, 0.36, y=-0.06)
    elif i == 7:
        k.coin("coin", 0.26, (0, 0, 0.45), gold, gold, k.mat("hole", (0.02, 0.015, 0.01)))
        k.ball("shine", 0.09, (0, -0.1, 0.45), glow, sub=2)
    elif i == 8:
        k.ball("drop", 0.2, (0, 0, 0.32), glow, sub=3)
        k.cyl("tip", 0.18, 0.0, 0.32, (0, 0, 0.4), glow, v=24, bevel=0)
    else:
        for s in (-1, 1):
            k.box(f"page{s}", (0.3, 0.4, 0.03), (s * 0.15, 0, 0.25), k.mat("paper", (0.8, 0.74, 0.58), vary=0.08), bevel=0.01, rot=(0, s * -0.3, 0))
            k.box(f"cover{s}", (0.32, 0.42, 0.02), (s * 0.16, 0, 0.23), dim, bevel=0.01, rot=(0, s * -0.3, 0))
        crystal("eye", 0.12, 0.5)
    k.ring("halo", 0.32, 0.012, (0, 0, 0.06), glow, seg=40, tube=6)  # a thin ring of light under every rune


def item_pouch(k):
    """[U-657][U-663] an item lying on the ground: a tied leather pouch with coins spilling out (the item's icon floats over it)"""
    leather = k.mat("leather", (0.2, 0.09, 0.035), rough=0.6, vary=0.3, grain=18)
    cord = k.mat("cord", (0.45, 0.32, 0.12), vary=0.15)
    gold = k.mat("gold", (0.85, 0.6, 0.12), rough=0.25, metal=0.85, vary=0.08)
    k.sack("pouch", 0.22, (0, 0, 0), leather, cord)
    k.ring("tie", 0.06, 0.015, (0, 0, 0.22), cord, seg=12)
    for j, (x, y) in enumerate(((0.2, -0.12), (0.27, -0.02), (0.15, -0.2))):
        k.cyl(f"coin{j}", 0.05, 0.05, 0.015, (x, y, 0.0), gold, v=14, bevel=0.004)


def item_chest(k):
    """[U-657][U-663] a neutral item on the ground: a small chest bound in bronze with a green gem lock"""
    wood = k.mat("wood", (0.16, 0.08, 0.035), rough=0.6, vary=0.25, grain=16, bands=12.0)
    bronze = k.mat("bronze", (0.5, 0.33, 0.12), rough=0.3, metal=0.8, vary=0.08)
    gem = k.mat("gem", (0.15, 0.85, 0.25), emit=1.8, rough=0.2)
    k.box("chest", (0.5, 0.32, 0.24), (0, 0, 0), wood, bevel=0.015)
    k.cyl("lid", 0.16, 0.16, 0.5, (-0.25, 0, 0.24), wood, v=12, bevel=0.01, rot=(0, math.pi / 2, 0))
    for x in (-0.18, 0.18):
        k.box(f"band{x}", (0.04, 0.34, 0.26), (x, 0, 0), bronze, bevel=0.005)
    k.box("lock", (0.08, 0.04, 0.09), (0, -0.17, 0.18), bronze, bevel=0.01)
    k.ball("gem", 0.03, (0, -0.19, 0.225), gem, sub=2)


def courier(k):
    """[U-657][U-663] the courier: a small winged sky-ferret (an original creature) carrying a satchel; its wings beat (idle: hovering,
    walk: flying on, leaning into the flight). Returns the pose function."""
    import bmesh
    import bpy
    fur = k.mat("fur", (0.42, 0.24, 0.09), rough=0.8, vary=0.25, grain=20)
    belly = k.mat("belly", (0.75, 0.62, 0.42), rough=0.8, vary=0.15, grain=20)
    wing_m = k.mat("wing", (0.32, 0.2, 0.1), rough=0.6, vary=0.3, grain=12)
    tip = k.mat("wing_tip", (0.12, 0.06, 0.03), vary=0.2)
    eye = k.mat("eye", (0.01, 0.01, 0.012), rough=0.15)
    leather = k.mat("satchel", (0.18, 0.06, 0.02), rough=0.55, vary=0.25, grain=18)
    gold = k.mat("gold", (0.85, 0.6, 0.12), rough=0.25, metal=0.85, vary=0.08)
    body = bpy.data.objects.new("body_pivot", None)
    bpy.context.scene.collection.objects.link(body)
    body.parent = k._root
    body.location = (0, 0, 0.5)
    parts = []
    parts.append(k.ball("torso", 0.2, (0, 0.05, 0), fur, sub=3, scale=(0.9, 1.6, 0.85)))
    parts.append(k.ball("chest", 0.16, (0, -0.15, -0.04), belly, sub=2, scale=(0.9, 1.0, 0.9)))
    parts.append(k.ball("head", 0.15, (0, -0.38, 0.1), fur, sub=3, scale=(1.0, 1.1, 0.95)))
    parts.append(k.ball("snout", 0.07, (0, -0.52, 0.06), belly, sub=2, scale=(1.0, 1.2, 0.8)))
    parts.append(k.ball("nose", 0.022, (0, -0.6, 0.08), eye, sub=1))
    for s in (-1, 1):
        parts.append(k.ball(f"eye{s}", 0.03, (s * 0.07, -0.49, 0.15), eye, sub=2))
        parts.append(k.cyl(f"ear{s}", 0.075, 0.0, 0.2, (s * 0.09, -0.34, 0.2), fur, v=10, bevel=0, rot=(0.2, s * 0.35, 0)))
        parts.append(k.cyl(f"leg{s}", 0.035, 0.03, 0.14, (s * 0.09, -0.12, -0.25), fur, v=6, bevel=0, rot=(-0.6, 0, 0)))
        parts.append(k.cyl(f"hind{s}", 0.04, 0.03, 0.16, (s * 0.1, 0.25, -0.24), fur, v=6, bevel=0, rot=(0.7, 0, 0)))
    parts.append(k.tube("tail", [(0, 0.3, 0), (0, 0.5, 0.05), (0, 0.66, 0.18), (0, 0.72, 0.36)], [0.07, 0.09, 0.08, 0.03], fur, v=8))
    parts.append(k.box("satchel", (0.08, 0.2, 0.15), (0.19, 0.05, -0.12), leather, bevel=0.02))
    parts.append(k.box("strap", (0.36, 0.035, 0.02), (0, 0.05, 0.17), leather, bevel=0.005, rot=(0, 0.25, 0)))
    parts.append(k.box("buckle", (0.02, 0.05, 0.04), (0.235, 0.0, -0.06), gold, bevel=0.005))
    for p in parts:
        p.parent = body
    wings = []
    for s in (-1, 1):  # a wing: a pivot at the shoulder, a membrane spread sideways, dark tips
        pv = bpy.data.objects.new(f"wing_pivot{s}", None)
        bpy.context.scene.collection.objects.link(pv)
        pv.parent, pv.location = body, (s * 0.12, -0.05, 0.12)
        me = bpy.data.meshes.new(f"wing{s}")  # the membrane: from the shoulder out to the tip, a scalloped back edge
        bm = bmesh.new()
        bm.faces.new([bm.verts.new((s * x, y, z)) for x, y, z in ((0, -0.12, 0), (0.35, -0.2, 0.04), (0.72, -0.08, 0.02), (0.6, 0.08, 0),
                                                                     (0.42, 0.04, 0), (0.3, 0.16, 0), (0, 0.14, 0))])
        bm.to_mesh(me)
        bm.free()
        w = k._obj(f"wing{s}", me, wing_m)
        w.modifiers.new("thick", "SOLIDIFY").thickness = 0.015
        w.parent = pv
        bone = k.tube(f"wing_bone{s}", [(0, -0.11, 0.01), (s * 0.35, -0.19, 0.05), (s * 0.72, -0.08, 0.03)], [0.025, 0.018, 0.008], tip, v=6)
        bone.parent = pv
        wings.append((pv, s))

    def posed(anim, f, n):
        t = f / n
        beat = math.sin(2 * math.pi * t)
        flying = anim == "walk"
        for pv, s in wings:
            pv.rotation_euler = (0, s * math.radians((50 if flying else 35) * beat - 10), 0)
        body.location.z = 0.5 + (0.03 if flying else 0.05) * math.sin(2 * math.pi * t + 0.8)
        body.rotation_euler.x = math.radians(14 if flying else 0)  # (the head down into the flight)
        bpy.context.view_layer.update()
    return posed


def ward(k, sentry):
    """[U-614][U-663] a ward (Dota-like): a carved wooden stake with a glowing eye at its top, ribbons and a few stones at its foot;
    the sentry ward's eye is blue (it sees the hidden), the ward's green-gold. About 3 m (the game draws wards at half size)."""
    wood = k.mat("stake", (0.16, 0.09, 0.04), rough=0.6, vary=0.3, grain=14, bands=6.0)
    dark = k.mat("carving", (0.05, 0.03, 0.02), vary=0.2)
    stone = k.mat("stones", (0.2, 0.19, 0.17), vary=0.3, grain=5)
    glow = k.mat("eye", (0.3, 0.65, 1.0) if sentry else (0.7, 1.0, 0.25), emit=2.5, vary=0.05)
    cloth = k.mat("ribbon", (0.1, 0.25, 0.7) if sentry else (0.45, 0.6, 0.08), vary=0.15)
    for i in range(4):
        ob = k.lump(f"stone{i}", 600 + i, 0.22, 0.2, stone, rough=0.3, sub=2)
        ob.location = (math.cos(i * 1.7) * 0.32, math.sin(i * 1.7) * 0.32, 0)
    k.cyl("stake", 0.13, 0.1, 2.3, (0, 0, 0), wood, v=8, smooth=False, bevel=0.02)
    for z in (0.7, 1.3, 1.9):
        k.cyl(f"band{z}", 0.125, 0.12, 0.08, (0, 0, z), dark, v=8, smooth=False, bevel=0.01)
    k.cyl("head", 0.2, 0.24, 0.45, (0, 0, 2.3), wood, v=8, smooth=False, bevel=0.03)
    k.ball("eye", 0.13, (0, -0.18, 2.52), glow, sub=2, scale=(1.2, 0.6, 0.8))
    k.box("brow", (0.36, 0.08, 0.06), (0, -0.2, 2.63), dark, bevel=0.01)
    k.cyl("spike", 0.07, 0.0, 0.35, (0, 0, 2.75), dark, v=6, bevel=0)
    for sx in (-1, 1):
        k.flag(f"ribbon{sx}", 0.08, 0.6, (sx * 0.2, 0, 2.35), cloth, wave=0.04, rot=(0, 0, sx * 0.5))


def falcon(k):
    """[U-235][U-663] a messenger falcon (a scout): a sleek brown body, pale breast, hooked beak, long pointed wings; idle = gliding
    with slow beats, walk = flying with full beats. Returns the pose function."""
    import bmesh
    import bpy
    back = k.mat("feathers", (0.18, 0.1, 0.05), rough=0.7, vary=0.3, grain=22)
    breast = k.mat("breast", (0.7, 0.62, 0.48), rough=0.7, vary=0.2, grain=22)
    beak = k.mat("beak", (0.75, 0.55, 0.12), rough=0.4)
    eye = k.mat("eye", (0.01, 0.01, 0.01), rough=0.15)
    body = bpy.data.objects.new("body_pivot", None)
    bpy.context.scene.collection.objects.link(body)
    body.parent, body.location = k._root, (0, 0, 0.4)
    parts = [k.ball("body", 0.12, (0, 0, 0), back, sub=3, scale=(0.85, 2.0, 0.8)), k.ball("breast", 0.1, (0, -0.08, -0.03), breast, sub=2, scale=(0.9, 1.4, 0.8)),
             k.ball("head", 0.085, (0, -0.25, 0.05), back, sub=2), k.cyl("beak", 0.03, 0.0, 0.08, (0, -0.32, 0.05), beak, v=8, bevel=0, rot=(math.pi / 2 + 0.3, 0, 0))]
    for s in (-1, 1):
        parts.append(k.ball(f"eye{s}", 0.015, (s * 0.05, -0.29, 0.08), eye, sub=1))
    me = bpy.data.meshes.new("tail")  # a fanned tail
    bm = bmesh.new()
    bm.faces.new([bm.verts.new(v) for v in ((0, 0.18, 0), (0.1, 0.42, -0.02), (0, 0.45, -0.02), (-0.1, 0.42, -0.02))])
    bm.to_mesh(me)
    bm.free()
    tail = k._obj("tail", me, back)
    tail.modifiers.new("thick", "SOLIDIFY").thickness = 0.015
    parts.append(tail)
    for p in parts:
        p.parent = body
    wings = []
    for s in (-1, 1):
        pv = bpy.data.objects.new(f"wing_pivot{s}", None)
        bpy.context.scene.collection.objects.link(pv)
        pv.parent, pv.location = body, (s * 0.08, -0.04, 0.04)
        me = bpy.data.meshes.new(f"wing{s}")
        bm = bmesh.new()
        bm.faces.new([bm.verts.new((s * x, y, z)) for x, y, z in ((0, -0.08, 0), (0.3, -0.1, 0.02), (0.62, 0.0, 0.0), (0.45, 0.08, 0), (0.25, 0.14, 0), (0, 0.1, 0))])
        bm.to_mesh(me)
        bm.free()
        w = k._obj(f"wing{s}", me, back)
        w.modifiers.new("thick", "SOLIDIFY").thickness = 0.02
        w.parent = pv
        wings.append((pv, s))

    def posed(anim, f, n):
        t = f / n
        beat = math.sin(2 * math.pi * t)
        for pv, s in wings:
            pv.rotation_euler = (0, s * math.radians((45 if anim == "walk" else 12) * beat), 0)
        body.location.z = 0.4 + 0.03 * math.sin(2 * math.pi * t + 0.8)
        bpy.context.view_layer.update()
    return posed


def wall_block(k, kind):
    """[U-667] one cell of a wall a skill raises (CELL_M wide and deep, standing side by side along the wall; the game sets its height):
    stone = fitted rough blocks, ice = a cracked clear block with a jagged top, metal = riveted steel plates"""
    import random
    rnd = random.Random({"stone": 5, "ice": 6, "metal": 7}[kind])
    w = CELL_M
    if kind == "stone":  # (rough rocks side by side: a wall of them reads as one ridge of stone)
        stone = k.mat("stone", (0.3, 0.28, 0.25), vary=0.3, grain=5, top=0.65, top_rgb=(0.38, 0.35, 0.3))
        k.lump("rock", 41, w * 0.6, 1.5, stone, rough=0.3)
        for i in range(3):
            a = i * 2.1 + rnd.uniform(-0.3, 0.3)
            k.lump(f"stone{i}", 50 + i, w * 0.28, rnd.uniform(0.35, 0.6), stone, rough=0.4).location = (math.cos(a) * w * 0.38, math.sin(a) * w * 0.38, 0)
    elif kind == "ice":  # (a block of ice grown up in shards)
        ice = k.mat("ice", (0.5, 0.75, 0.9), rough=0.12, vary=0.15, grain=3, top=0.55, top_rgb=(0.85, 0.94, 0.99))
        k.lump("block", 61, w * 0.6, 1.3, ice, rough=0.22, spike=0.9, sub=2, flat=True)
        for i in range(3):
            a = i * 2.1 + rnd.uniform(-0.3, 0.3)
            k.lump(f"shard{i}", 70 + i, w * 0.25, rnd.uniform(0.5, 0.9), ice, rough=0.2, spike=1.2, sub=2).location = (math.cos(a) * w * 0.35, math.sin(a) * w * 0.35, 0)
    else:
        steel = k.mat("steel", (0.42, 0.44, 0.48), rough=0.35, metal=0.8, vary=0.12, grain=10)
        dark = k.mat("seam", (0.12, 0.13, 0.15), rough=0.5, metal=0.6)
        rivet = k.mat("rivet", (0.62, 0.62, 0.6), rough=0.3, metal=0.9)
        k.box("plate", (w, w, 1.8), (0, 0, 0), steel, bevel=0.03)
        for z in (0.6, 1.2):  # (the seams between the plates, all four sides)
            k.box(f"seam{z}", (w + 0.01, w + 0.01, 0.03), (0, 0, z), dark, bevel=0.005)
        for z in (0.12, 0.72, 1.32):
            for x in (-0.3, 0.0, 0.3):
                for y, ry in ((-w / 2, 0), (w / 2, 0)):
                    k.ball(f"rv{z}{x}{y}", 0.03, (x * w, y, z + 0.08), rivet, sub=1)
        k.box("cap", (w + 0.04, w + 0.04, 0.08), (0, 0, 1.8), dark, bevel=0.02)


def build(mid, out=None):
    """inside Blender: the model `mid` under world_kit's root; returns its pose function (an animated model) or None"""
    import world_kit as k
    if mid == "volcano":
        volcano(k)
    elif mid.startswith("swamp_tree_"):
        swamp_tree(k, int(mid[11:]))
    elif mid == "portal":
        portal(k)
    elif mid.startswith("rune_"):
        rune(k, int(mid[5:]))
    elif mid == "item_pouch":
        item_pouch(k)
    elif mid == "item_chest":
        item_chest(k)
    elif mid == "courier":
        return courier(k)
    elif mid in ("ward", "sentry_ward"):
        ward(k, mid == "sentry_ward")
    elif mid == "falcon":
        return falcon(k)
    elif mid.startswith("shop_"):
        shop(k, mid[5:])
    elif mid == "secret_shop":
        secret_shop(k)
    elif mid.split("_")[0] in ("turret", "inhibitor", "nexus") and mid.count("_") == 1:
        {"turret": turret, "inhibitor": inhibitor, "nexus": nexus}[mid.split("_")[0]](k, mid.split("_")[1])
    elif mid == "air_temple":
        air_temple(k)
    elif mid in FOLIAGE:  # [U-667] trees, bushes, grass: leaf cards cut out by their alpha (foliage.py, one atlas, no bake)
        import foliage
        foliage.build(mid, out).parent = k._root
    elif mid.startswith("wall_"):  # [U-667]
        wall_block(k, mid[5:])
    elif mid.startswith("rock_"):  # height 1 m (the game sizes it per cell); rock_3 carries moss on top
        i = int(mid[5:])
        stone = k.mat("stone", (0.19, 0.18, 0.16), vary=0.25, grain=5, top=0.55 if i == 3 else None, top_rgb=(0.09, 0.15, 0.04) if i == 3 else None)
        k.lump(mid, 11 + i * 7, 0.55, 1.0, stone, rough=0.32)
    elif mid.startswith("iceberg_"):  # tall pointed ice, height 1 m
        i = int(mid[8:])
        ice = k.mat("ice", (0.36, 0.6, 0.78), rough=0.2, vary=0.12, grain=3, top=0.6, top_rgb=(0.8, 0.9, 0.97))
        k.lump(mid, 101 + i * 13, 0.3, 1.0, ice, rough=0.28, spike=0.9, sub=3)


def blender_main():
    import bpy  # noqa: F401
    import frame_fit
    import render_views as rv
    import world_kit as k
    job = json.load(open(sys.argv[sys.argv.index("--") + 1]))
    sc = rv.scene(samples=24, sun_soft=8.0)
    rv.camera(sc, job["ortho"], job["px"], job["anchor"])
    root = k.root()
    posed = build(job["id"], job["out"]) or (lambda *_: None)
    if job.get("glb"):  # [U-667] the real 3D asset instead of the sheet (its moving parts: the empties the pose function turns)
        import bpy
        import glb_export
        if job["id"] in FOLIAGE:  # (already on one atlas, cut out by its alpha: kept as it is)
            glb_export.export(job["glb"], glb_export.joined(root))
            return
        joints = {o.name: o for o in bpy.context.scene.objects if o.type == "EMPTY" and o != root}
        body = glb_export.bake_atlas(root, job["tex"], os.path.join(job["out"], "atlas.png"), GLB_TEAM_MATS, joints)
        glb_export.export(job["glb"], body, glb_export.rig(body, joints, {a: (*GLB_ACTIONS[a], posed) for a in job["frames"]}) if joints else None)
        return
    frames = job.get("frames", {"idle": 1})
    ext = frame_fit.Extent()
    turns = [rv.turn(d, job["dirs"]) for d in range(job["dirs"])]
    for anim, n in frames.items():  # [U-630] every pose must fit (the wings of an animated one)
        for f in range(n):
            posed(anim, f, n)
            ext.add(k.points(), turns, job["pitches"])
    frame_fit.apply(job, ext, sc.camera.data, sc)
    print("TRIANGLES", job["id"], k.triangles(), flush=True)
    rv.render(sc, root, job["out"], frames, posed, job["dirs"], job["pitches"])


def main():
    os.environ["EM_HD"] = "1"
    saved, sys.argv = sys.argv, sys.argv[:1]
    import make_models as mm
    sys.argv = saved
    only = set(filter(None, (sys.argv[1] if len(sys.argv) > 1 else "").split(",")))
    low = bool(os.environ.get("EM_LOW"))
    base = mm.WORK / ("world_low" if low else "world")
    for mid, (ortho, anchor, px, dirs, pitches) in MODELS.items():
        out = mid
        if low:  # the low-detail fallbacks: buildings only (a nation's from its fire look: models/<kind>), 2/3 of the pixels
            if mid.endswith("_earth") or (dirs, pitches) != BUILDING_VIEWS:
                continue
            out, px = mid.removesuffix("_fire"), px * 2 // 3 // 4 * 4
            mm.PACK = mm.ROOT / "resourcepacks" / "default" / "models"
        if only and mid not in only and out not in only:
            continue
        work = base / out
        work.mkdir(parents=True, exist_ok=True)
        anims = ANIMATED.get(mid, ["idle"])
        job = {"id": mid, "out": str(work), "ortho": ortho, "anchor": anchor, "px": px, "dirs": dirs, "pitches": pitches,
               "frames": {a: mm.FRAMES[a] if mid in ANIMATED else 1 for a in anims}}
        blender = ["blender", "-b", "--factory-startup", "-P", str(HERE / "world_models.py"), "--", str(work / "job.json")]
        if not os.environ.get("EM_GLB") and mid not in GLB_ONLY:  # the sprite sheet (the old renderer's fallback)
            (work / "job.json").write_text(json.dumps(job))
            run = subprocess.run(blender, check=True, capture_output=True, text=True)
            tris = next((ln.split()[-1] for ln in run.stdout.splitlines() if ln.startswith("TRIANGLES")), "?")
            mm.WORK = base
            mm.pack({"id": out, "kind": "unit" if mid in ANIMATED else "still", "px": px, "ortho": ortho, "anchor": anchor, "dirs": dirs,
                     "pitches": pitches, "anims": anims})
            print("model", mid, "triangles", tris, flush=True)
        if not low:  # [U-667] the real 3D asset, built again from scratch in its own Blender
            job |= {"glb": str(mm.MODELS3D / f"{mid}.glb"), "tex": GLB_TEX.get(mid, 512 if px <= 128 else 1024)}
            (work / "job.json").write_text(json.dumps(job))
            mm.blender_glb(blender, mid)


if __name__ == "__main__":
    try:
        import bpy  # noqa: F401  (inside Blender)
        blender_main()
    except ImportError:
        main()
