#!/usr/bin/env python3
"""[U-691] The map objects of the League-modes systems (capture points, altars, relics, pads, gates …) as real Blender models
(tools/art/world_kit.py) → resourcepacks/default/models3d/<id>.glb (tools/art/glb_export.py, docs/RENDER3D.md "Asset format").
The game draws such a still map object (a minion-kind unit with a name) by the slug of its name.

    EM_GPU=1 python3 tools/art/mode_models.py [id,id]       (all when none given; one Blender run per model; EM_LOCK=<file>: each
                                                             run waits for the shared test lock)

Ids: spirit_seal (a capture point: a carved pillar with a spirit crystal, the owner's colour in its bands), spirit_altar (a small
capture altar: a dais, four posts, a floating sigil), life_bloom (a health relic: a green-gold glowing bud), wisp_bloom (a heal +
speed relic: a pale blue lantern flower), wind_ring (a speed pad: a ring of pale stones, air swirls, floating leaves),
great_spirit_core (a greater relic: a floating violet crystal over a plinth), frost_pup (a small critter; animated: idle, walk),
spirit_lotus (a power flower), geyser_cone (a blast cone with steaming vents), earth_pillar (an arena pillar), wind_gate (a teleport
pad under a ring of floating stones), surge_cannon (a water-powered launcher), elemental_forge (an anvil station with the four
element gems), mist_gate (a base gate filled with mist), training_dummy, escort_boat (a boat on wheels to escort; animated: idle,
walk), star_well (a floating dark sphere in a glowing disc over a cracked plate); [avl-art] metal_monument (Huan's Monument, a summon
look of the Avatar Legends pack: three twisted steel ribbons on a stone plinth: PACK_OF puts it into that pack). Same style as world_models.py (painted low-poly,
glowing parts, the accent / banner / cloth materials take the team colour); the origin at the foot centre, the front to −y.
"""
import json
import math
import os
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))

from world_models import GLB_ACTIONS, GLB_TEAM_MATS  # noqa: E402  (the same actions and team materials as the other map things)

MODELS = ["spirit_seal", "spirit_altar", "life_bloom", "wisp_bloom", "wind_ring", "great_spirit_core", "frost_pup", "spirit_lotus",
          "geyser_cone", "earth_pillar", "wind_gate", "surge_cannon", "elemental_forge", "mist_gate", "training_dummy", "escort_boat",
          "star_well", "metal_monument"]
PACK_OF = {"metal_monument": "avatar_legends"}  # [avl-art] a pack's own model: into resourcepacks/<pack>/models3d (not the default pack)
ANIMATED = {"frost_pup": ["idle", "walk"], "escort_boat": ["idle", "walk"]}  # (the others are still)
TEX = {mid: 512 for mid in ("life_bloom", "wisp_bloom", "great_spirit_core", "frost_pup", "spirit_lotus", "geyser_cone",
                            "elemental_forge", "training_dummy")}  # (the rest 1024: the big ones)


def facet(ob):
    """flat shading: a cut crystal, a carved stone"""
    for p in ob.data.polygons:
        p.use_smooth = False
    return ob


def pivot(name, parent, loc):
    """an empty the pose function turns (a joint of an animated model)"""
    import bpy
    e = bpy.data.objects.new(name, None)
    bpy.context.scene.collection.objects.link(e)
    e.parent, e.location = parent, loc
    return e


def under(parent, *parts):
    """parts made at places relative to `parent` hung under it (they move with it)"""
    for p in parts:
        p.parent = parent


def leaf(k, name, length, width, r0, a, z, m, lift=0.2):
    """a flat leaf / petal lying out from radius r0 at angle a, its tip lifted by `lift` (radians)"""
    ob = k.ball(name, length / 2, (math.cos(a) * (r0 + length / 2), math.sin(a) * (r0 + length / 2), z), m, sub=2, scale=(1.0, width / length, 0.1))
    ob.rotation_euler = (0, -lift, a)
    return ob


def spiral(k, name, r0, r1, turns, a0, z, m, thick=0.035, n=14):
    """an air-swirl glyph lying flat at height z: a tapering strand winding out from r0 to r1"""
    pts = [((r0 + (r1 - r0) * u) * math.cos(a0 + turns * 2 * math.pi * u), (r0 + (r1 - r0) * u) * math.sin(a0 + turns * 2 * math.pi * u), z)
           for u in (i / (n - 1) for i in range(n))]
    return k.tube(name, pts, [thick * (1 - 0.6 * i / (n - 1)) for i in range(n)], m, v=5)


def sheet(k, name, w, h, loc, m, belly=0.0, ripple=0.0, nx=6, nz=6, stripe=None, thick=0.02):
    """a hanging sheet (a sail, a wall of mist) w wide along x, h high from loc up; belly = how far its middle bulges to −y,
    ripple = waves across it; stripe = (material, first row, last row) in a second material"""
    import bmesh
    import bpy
    me = bpy.data.meshes.new(name)
    bm = bmesh.new()
    vs = [[bm.verts.new(((i / nx - 0.5) * w,
                         -belly * math.sin(math.pi * i / nx) * math.sin(math.pi * j / nz) + ripple * math.sin(i * 1.9 + j * 1.3),
                         j / nz * h)) for i in range(nx + 1)] for j in range(nz + 1)]
    for j in range(nz):
        for i in range(nx):
            f = bm.faces.new((vs[j][i], vs[j][i + 1], vs[j + 1][i + 1], vs[j + 1][i]))
            f.material_index = 1 if stripe and stripe[1] <= j <= stripe[2] else 0
    bm.to_mesh(me)
    bm.free()
    ob = k._obj(name, me, m, loc, smooth=True)
    if stripe:
        me.materials.append(stripe[0])
    ob.modifiers.new("thick", "SOLIDIFY").thickness = thick
    return ob


# ---------------------------------------------------------------- the materials most models share
# (glowing colours stay dark, no channel over ~0.42: the game adds colour × glow × 2.5 (mesh.frag), brighter ones turn white)
def spirit_mats(k):
    return {"stone": k.mat("stone", (0.42, 0.40, 0.36), vary=0.25, grain=5, bands=2.5),
            "plain": k.mat("plain", (0.34, 0.33, 0.30), vary=0.2, grain=5),
            "trim": k.mat("trim", (0.72, 0.52, 0.14), rough=0.3, metal=0.7, vary=0.1),
            "accent": k.mat("accent", (0.40, 0.42, 0.46), rough=0.45, vary=0.12),  # (takes the owner's colour)
            "spirit": k.mat("spirit", (0.04, 0.24, 0.42), emit=2.4, vary=0.05),
            "crystal": k.mat("crystal", (0.15, 0.32, 0.42), emit=2.8, vary=0.05)}


def spirit_seal(k):
    """a capture point (Dominion-like): a round stepped base with a glowing ring inlaid, a carved octagonal pillar with three
    owner-coloured bands and glowing sigils, a capital whose four claws hold a floating spirit crystal in an owner-coloured halo.
    About 4 m high, 3.5 m wide."""
    M = spirit_mats(k)
    k.cyl("step1", 1.75, 1.7, 0.22, (0, 0, 0), M["plain"], v=20, bevel=0.03)
    k.ring("inlay", 1.47, 0.045, (0, 0, 0.22), M["spirit"], seg=40, tube=5)
    k.cyl("step2", 1.25, 1.2, 0.22, (0, 0, 0.22), M["stone"], v=16, bevel=0.03)
    k.ring("band_base", 1.21, 0.05, (0, 0, 0.44), M["accent"], seg=32, tube=5)
    k.cyl("step3", 0.8, 0.75, 0.2, (0, 0, 0.44), M["stone"], v=12, bevel=0.03)
    oct_ = (0, 0, math.pi / 8)  # (an octagon with a flat face to the front)
    k.cyl("shaft", 0.46, 0.36, 2.5, (0, 0, 0.64), M["stone"], v=8, smooth=False, bevel=0.03, rot=oct_)

    def r_at(z):  # the shaft's radius at height z
        return 0.46 - 0.1 * (z - 0.64) / 2.5
    for i, z in enumerate((0.95, 1.9, 2.8)):  # the owner's bands
        k.cyl(f"band{i}", r_at(z) + 0.045, r_at(z + 0.18) + 0.045, 0.18, (0, 0, z), M["accent"], v=8, smooth=False, bevel=0.015, rot=oct_)
    for i in range(4):  # glowing sigils on four faces, between the bands
        a = i * math.pi / 2 - math.pi / 2
        for j, z in enumerate((1.3, 2.2)):
            r = r_at(z + 0.2) * math.cos(math.pi / 8)
            k.box(f"sigil{i}_{j}", (0.13, 0.07, 0.42), (math.cos(a) * r, math.sin(a) * r, z), M["spirit"], bevel=0.015, rot=(0, 0, a + math.pi / 2))
            k.box(f"sigil_bar{i}_{j}", (0.26, 0.07, 0.06), (math.cos(a) * r, math.sin(a) * r, z + 0.28), M["spirit"], bevel=0.01, rot=(0, 0, a + math.pi / 2))
    k.cyl("capital", 0.37, 0.55, 0.24, (0, 0, 3.14), M["stone"], v=8, smooth=False, bevel=0.03, rot=oct_)
    k.ring("capital_rim", 0.53, 0.04, (0, 0, 3.38), M["trim"], seg=24, tube=5)
    for i in range(4):  # the claws holding the crystal
        a = i * math.pi / 2 + math.pi / 4
        c, s = math.cos(a), math.sin(a)
        k.tube(f"claw{i}", [(c * 0.4, s * 0.4, 3.36), (c * 0.46, s * 0.46, 3.62), (c * 0.3, s * 0.3, 3.9)], [0.07, 0.05, 0.015], M["trim"], v=6)
    facet(k.ball("crystal", 0.28, (0, 0, 3.62), M["crystal"], sub=1, scale=(0.68, 0.68, 1.4)))
    k.ring("halo", 0.42, 0.028, (0, 0, 3.62), M["accent"], seg=24, tube=5).rotation_euler = (0.25, 0.1, 0)


def spirit_altar(k):
    """a small capture altar (Twisted-Treeline-like): a low round dais with an owner-coloured inlay and a glowing ring, four short
    posts with owner-coloured bands and glowing beads, a sigil floating over a socket in the middle. About 1.8 m high, 2.9 m wide."""
    M = spirit_mats(k)
    k.cyl("step", 1.45, 1.4, 0.14, (0, 0, 0), M["plain"], v=16, bevel=0.03)
    k.cyl("dais", 1.2, 1.15, 0.24, (0, 0, 0.14), M["stone"], v=16, bevel=0.03)
    k.cyl("inlay", 0.78, 0.78, 0.025, (0, 0, 0.38), M["accent"], v=16, bevel=0)
    k.ring("glow_ring", 0.95, 0.035, (0, 0, 0.385), M["spirit"], seg=32, tube=5)
    k.cyl("socket", 0.3, 0.24, 0.14, (0, 0, 0.4), M["trim"], v=10)
    k.cyl("socket_glow", 0.2, 0.2, 0.02, (0, 0, 0.54), M["spirit"], v=10, bevel=0)
    for i in range(4):
        a = i * math.pi / 2 + math.pi / 4
        x, y = math.cos(a) * 0.98, math.sin(a) * 0.98
        k.cyl(f"foot{i}", 0.2, 0.18, 0.1, (x, y, 0.38), M["plain"], v=8, smooth=False)
        k.cyl(f"post{i}", 0.13, 0.1, 0.8, (x, y, 0.48), M["stone"], v=6, smooth=False, bevel=0.02)
        k.cyl(f"post_band{i}", 0.14, 0.13, 0.12, (x, y, 0.8), M["accent"], v=6, smooth=False, bevel=0.01)
        k.cyl(f"post_cap{i}", 0.12, 0.16, 0.1, (x, y, 1.28), M["trim"], v=6, smooth=False)
        k.ball(f"bead{i}", 0.08, (x, y, 1.46), M["crystal"], sub=1)
    z = 1.3  # the floating sigil: an owner-coloured outer ring, a glowing inner ring, a four-pointed star, a crystal
    k.ring("sigil_outer", 0.42, 0.03, (0, 0, z), M["accent"], seg=24, tube=5).rotation_euler = (math.pi / 2, 0, 0)
    k.ring("sigil_inner", 0.32, 0.025, (0, 0, z), M["spirit"], seg=24, tube=5).rotation_euler = (math.pi / 2, 0, 0)
    for j in range(2):
        k.box(f"star{j}", (0.1, 0.04, 0.56), (0, 0, z - 0.28), M["spirit"], bevel=0.01).rotation_euler = (0, j * math.pi / 2 + math.pi / 4, 0)
    facet(k.ball("sigil_core", 0.11, (0, 0, z), M["crystal"], sub=1, scale=(0.8, 0.8, 1.3)))


def life_bloom(k):
    """a health relic: a low mound with a pad of broad leaves, a stem, sepals and a half-open bud of glowing green-gold petals round
    a golden heart, a few floating motes of pollen. About 1.2 m."""
    earth = k.mat("earth", (0.16, 0.11, 0.06), rough=0.95, vary=0.3, grain=12)
    lf = k.mat("leaf", (0.12, 0.40, 0.09), rough=0.5, vary=0.25, grain=8)
    lf2 = k.mat("leaf_pale", (0.30, 0.58, 0.13), rough=0.5, vary=0.2, grain=8)
    stem = k.mat("stem", (0.18, 0.34, 0.09), rough=0.6, vary=0.2, grain=10)
    petal = k.mat("petal", (0.16, 0.4, 0.03), emit=2.2, vary=0.08)
    heart = k.mat("heart", (0.42, 0.26, 0.03), emit=2.8, vary=0.05)
    k.lump("mound", 7, 0.42, 0.13, earth, rough=0.3, sub=2)
    for i in range(7):
        a = i * 2 * math.pi / 7 + 0.2
        leaf(k, f"pad{i}", 0.62 if i % 2 else 0.52, 0.26, 0.06, a, 0.1, lf if i % 2 else lf2, lift=0.18)
    k.tube("stem", [(0, 0, 0.1), (0.03, -0.02, 0.4), (-0.01, 0.01, 0.62), (0, 0, 0.74)], [0.055, 0.048, 0.042, 0.04], stem, v=7)
    for i in range(4):  # sepals under the bloom
        a = i * math.pi / 2 + 0.4
        leaf(k, f"sepal{i}", 0.26, 0.12, 0.02, a, 0.7, lf2, lift=0.5)
    for i in range(5):  # the big outer petals, half open
        a = i * 2 * math.pi / 5
        k.ball(f"petal{i}", 0.27, (math.cos(a) * 0.13, math.sin(a) * 0.13, 0.93), petal, sub=2, scale=(0.32, 0.62, 1.0)).rotation_euler = (0, 0.42, a)
    for i in range(5):  # the inner petals, nearly closed
        a = i * 2 * math.pi / 5 + math.pi / 5
        k.ball(f"inner{i}", 0.2, (math.cos(a) * 0.07, math.sin(a) * 0.07, 0.96), petal, sub=2, scale=(0.3, 0.55, 1.0)).rotation_euler = (0, 0.18, a)
    k.ball("heart", 0.12, (0, 0, 0.98), heart, sub=2, scale=(1, 1, 1.25))
    for i, (x, y, z) in enumerate(((0.3, -0.2, 1.05), (-0.28, -0.1, 1.18), (0.05, 0.3, 1.22), (-0.12, -0.32, 0.86))):
        k.ball(f"mote{i}", 0.03, (x, y, z), heart, sub=1)


def wisp_bloom(k):
    """a heal + speed relic: a slender stem that arches over and hangs a pale bell-flower lantern with a light inside and a glowing
    drop under it; tall thin leaves and pale stones at its foot, three wisps floating round it. About 1.25 m."""
    stone = k.mat("pale_stones", (0.5, 0.52, 0.55), vary=0.2, grain=5)
    stem = k.mat("stem", (0.09, 0.22, 0.24), rough=0.6, vary=0.2, grain=10)
    lf = k.mat("leaf", (0.18, 0.38, 0.40), rough=0.5, vary=0.25, grain=8)
    bell = k.mat("bell", (0.28, 0.38, 0.45), rough=0.4, emit=1.0, vary=0.06)
    light = k.mat("wisp", (0.12, 0.3, 0.42), emit=3.0, vary=0.04)
    for i in range(3):
        a = i * 2.2 + 0.5
        k.lump(f"stone{i}", 70 + i, 0.15, 0.12, stone, rough=0.3, sub=2).location = (math.cos(a) * 0.22, math.sin(a) * 0.22, 0)
    for i in range(6):  # tall thin leaves, leaning out
        a = i * 2 * math.pi / 6 + 0.3
        h = 0.42 if i % 2 else 0.32
        k.ball(f"blade{i}", h / 2, (math.cos(a) * 0.1, math.sin(a) * 0.1, h / 2 - 0.02), lf, sub=2, scale=(0.14, 0.05, 1.0)).rotation_euler = (0, 0.35, a)
    k.tube("stem", [(0, 0, 0), (-0.03, 0.0, 0.5), (0.0, 0.0, 0.92), (0.1, 0.0, 1.14), (0.24, 0.0, 1.16), (0.32, 0.0, 1.05), (0.33, 0.0, 0.98)],
           [0.04, 0.035, 0.03, 0.026, 0.022, 0.018, 0.016], stem, v=6)
    x, z = 0.33, 0.7  # the bell: a dome open below, a rim of petal tips flaring out, the light inside, a drop hanging under
    b = k.lathe("bell", [(0.19, 0.0), (0.17, 0.1), (0.12, 0.2), (0.05, 0.27), (0.0, 0.28)], bell, seg=12, loc=(x, 0, z), flat=False)
    b.modifiers.new("thick", "SOLIDIFY").thickness = 0.015
    for i in range(6):
        a = i * math.pi / 3
        k.ball(f"tip{i}", 0.06, (x + math.cos(a) * 0.19, math.sin(a) * 0.19, z + 0.01), bell, sub=1, scale=(1.0, 0.7, 0.3)).rotation_euler = (0, 0.5, a)
    k.ball("light", 0.1, (x, 0, z + 0.1), light, sub=2)
    k.ball("drop", 0.045, (x, 0, z - 0.07), light, sub=1, scale=(1, 1, 1.3))
    for i, (wx, wy, wz) in enumerate(((-0.28, -0.14, 0.72), (0.02, 0.26, 1.02), (-0.16, 0.06, 1.22))):  # wisps with little tails
        k.ball(f"wisp{i}", 0.045, (wx, wy, wz), light, sub=1)
        k.tube(f"wisp_tail{i}", [(wx, wy, wz), (wx + 0.06, wy + 0.02, wz - 0.06), (wx + 0.08, wy + 0.06, wz - 0.13)], [0.03, 0.018, 0.004], light, v=5)


def wind_ring(k):
    """a speed pad: a low disc of paving ringed by ten pale standing stones, three glowing air swirls winding out of a small ring of
    light in the middle, an outer glowing ring, leaves and feathers floating over it. About 2.7 m wide, 1 m high."""
    import random
    rnd = random.Random(17)
    pale = k.mat("pale_stone", (0.62, 0.6, 0.55), vary=0.2, grain=5, top=0.7, top_rgb=(0.7, 0.69, 0.65))
    paving = k.mat("paving", (0.46, 0.46, 0.44), vary=0.18, grain=6)
    glyph = k.mat("air_glyph", (0.12, 0.3, 0.42), emit=2.3, vary=0.04)
    lf = k.mat("leaf", (0.42, 0.66, 0.2), rough=0.5, vary=0.2, grain=8)
    feather = k.mat("feather", (0.9, 0.88, 0.82), rough=0.6, vary=0.08)
    k.cyl("disc", 1.08, 1.04, 0.06, (0, 0, 0), paving, v=24, bevel=0.01)
    for i in range(10):
        a = i * 2 * math.pi / 10
        ob = k.lump(f"stone{i}", 110 + i, rnd.uniform(0.2, 0.26), rnd.uniform(0.2, 0.34), pale, rough=0.25, sub=2)
        ob.location, ob.rotation_euler = (math.cos(a) * 1.18, math.sin(a) * 1.18, 0), (0, 0, a)
        ob.scale = (1.0, 0.75, 1.0)
    k.ring("centre", 0.12, 0.025, (0, 0, 0.065), glyph, seg=16, tube=4)
    k.ring("edge", 0.94, 0.025, (0, 0, 0.065), glyph, seg=40, tube=4)
    for j in range(3):
        spiral(k, f"swirl{j}", 0.14, 0.86, 0.55, j * 2 * math.pi / 3, 0.065, glyph)
    for i in range(8):  # floating leaves and feathers, rising in a loose spiral
        a = i * 2 * math.pi / 8 + rnd.uniform(-0.2, 0.2)
        r, z = rnd.uniform(0.35, 0.85), 0.32 + i * 0.08
        if i % 2:
            k.ball(f"leaf{i}", 0.08, (math.cos(a) * r, math.sin(a) * r, z), lf, sub=2, scale=(1.0, 0.45, 0.08)).rotation_euler = (rnd.uniform(-0.5, 0.5), rnd.uniform(-0.5, 0.5), a)
        else:
            k.ball(f"feather{i}", 0.12, (math.cos(a) * r, math.sin(a) * r, z), feather, sub=2, scale=(0.22, 1.0, 0.05)).rotation_euler = (rnd.uniform(-0.6, 0.6), 0.3, a)


def great_spirit_core(k):
    """a greater relic: a stepped octagonal plinth with a glowing rune, a gold cap with four claws, a big faceted violet-blue crystal
    floating over it with three small crystals and two thin orbits round it. About 2 m."""
    stone = k.mat("stone", (0.3, 0.29, 0.33), vary=0.25, grain=5, bands=3.0)
    plain = k.mat("plain", (0.25, 0.24, 0.28), vary=0.2, grain=5)
    trim = k.mat("trim", (0.72, 0.52, 0.14), rough=0.3, metal=0.7, vary=0.1)
    core = k.mat("core", (0.18, 0.06, 0.42), emit=2.6, vary=0.05)
    orbit = k.mat("orbit", (0.08, 0.12, 0.42), emit=2.0, vary=0.05)
    k.cyl("step", 0.75, 0.72, 0.15, (0, 0, 0), plain, v=8, smooth=False, bevel=0.02)
    k.cyl("plinth", 0.5, 0.42, 0.45, (0, 0, 0.15), stone, v=8, smooth=False, bevel=0.02)
    k.cyl("cap", 0.46, 0.58, 0.12, (0, 0, 0.6), trim, v=8, smooth=False, bevel=0.02)
    k.box("rune", (0.12, 0.05, 0.28), (0, -0.44, 0.22), core, bevel=0.01)
    k.box("rune_bar", (0.24, 0.05, 0.05), (0, -0.43, 0.3), core, bevel=0.01)
    for i in range(4):
        a = i * math.pi / 2 + math.pi / 4
        c, s = math.cos(a), math.sin(a)
        k.tube(f"claw{i}", [(c * 0.45, s * 0.45, 0.68), (c * 0.6, s * 0.6, 0.9), (c * 0.5, s * 0.5, 1.12)], [0.06, 0.04, 0.012], trim, v=6)
    facet(k.ball("crystal", 0.36, (0, 0, 1.38), core, sub=1, scale=(0.75, 0.75, 1.55)))
    for i in range(3):
        a = i * 2 * math.pi / 3 + 0.5
        facet(k.ball(f"shard{i}", 0.09, (math.cos(a) * 0.62, math.sin(a) * 0.62, 1.2 + 0.18 * i), core, sub=1, scale=(0.6, 0.6, 1.7)))
    for j, rot in enumerate(((0.5, 0.2, 0), (-0.45, 0.3, 1.2))):
        k.ring(f"orbit{j}", 0.66, 0.018, (0, 0, 1.38), orbit, seg=32, tube=4).rotation_euler = rot


def frost_pup(k):
    """[U-691] a small cosmetic critter (an original creature): a round fluffy white spirit pup with two little curled ice horns,
    round ears, big shining eyes, a wide open smile with its tongue out, frosty cheeks, ice crystals along its back, four stubby legs
    and a bushy tail with a frosted tip. About 0.62 m. Returns the pose function (idle: breathing, tail wagging; walk: a bouncy
    trot)."""
    import bpy
    fur = k.mat("fur", (0.86, 0.89, 0.93), rough=0.9, vary=0.1, grain=25)
    belly = k.mat("belly", (0.78, 0.84, 0.92), rough=0.9, vary=0.1, grain=25)
    ice = k.mat("ice", (0.15, 0.3, 0.42), rough=0.2, emit=1.2, vary=0.06)
    eye = k.mat("eye", (0.02, 0.02, 0.04), rough=0.1)
    shine = k.mat("shine", (0.95, 0.98, 1.0), emit=2.2)
    mouth = k.mat("mouth", (0.25, 0.04, 0.06), rough=0.6)
    tongue = k.mat("tongue", (0.95, 0.38, 0.48), rough=0.4, vary=0.08)
    nose = k.mat("nose", (0.08, 0.1, 0.2), rough=0.3)
    cheek = k.mat("cheek", (0.35, 0.5, 0.75), emit=0.6, vary=0.05)
    body = pivot("body", k._root, (0, 0, 0.28))
    parts = [k.clump("torso", 3, 0.25, (0, 0.02, 0), fur, rough=0.12, squash=0.9, sub=3),
             k.clump("chest", 5, 0.16, (0, -0.12, -0.06), belly, rough=0.15, squash=0.9, sub=2),
             k.ball("nose", 0.025, (0, -0.245, 0.01), nose, sub=1, scale=(1.3, 0.8, 0.9)),
             k.ball("mouth", 0.07, (0, -0.215, -0.065), mouth, sub=2, scale=(1.5, 0.5, 0.75)),
             k.ball("tongue", 0.05, (0, -0.25, -0.1), tongue, sub=2, scale=(0.95, 1.2, 0.4))]
    parts[-1].rotation_euler = (-0.5, 0, 0)
    for s in (-1, 1):
        parts += [k.ball(f"eye{s}", 0.052, (s * 0.095, -0.205, 0.06), eye, sub=2, scale=(1.0, 0.6, 1.1)),
                  k.ball(f"shine{s}", 0.016, (s * 0.085, -0.235, 0.085), shine, sub=1),
                  k.ball(f"cheek{s}", 0.035, (s * 0.165, -0.165, -0.02), cheek, sub=1, scale=(1.0, 0.5, 0.7)),
                  k.ball(f"ear{s}", 0.06, (s * 0.17, 0.0, 0.17), fur, sub=2, scale=(0.8, 0.5, 1.0)),
                  k.tube(f"horn{s}", [(s * 0.08, -0.06, 0.2), (s * 0.11, -0.05, 0.3), (s * 0.15, 0.0, 0.35), (s * 0.18, 0.04, 0.32)],
                         [0.035, 0.026, 0.016, 0.004], ice, v=6)]
        parts[-2].rotation_euler = (0, s * -0.4, 0)
    for i, (y, h) in enumerate(((0.08, 0.1), (0.15, 0.08), (0.2, 0.06))):  # ice crystals along the back
        parts.append(facet(k.cyl(f"crystal{i}", h * 0.35, 0.0, h, (0, y, 0.2 - i * 0.04), ice, v=5, bevel=0, rot=(-0.5 - i * 0.25, 0, 0))))
    under(body, *parts)
    tail = pivot("tail", body, (0, 0.22, -0.02))
    under(tail, k.clump("tail_fluff", 11, 0.09, (0, 0.07, 0.05), fur, rough=0.2, squash=0.9, sub=2),
          k.ball("tail_tip", 0.05, (0, 0.13, 0.1), ice, sub=1))
    legs = []
    for sx, sy, ph in ((1, -1, 1), (-1, 1, 1), (-1, -1, -1), (1, 1, -1)):  # diagonal pairs step together
        e = pivot(f"leg{'L' if sx > 0 else 'R'}{'f' if sy < 0 else 'b'}", body, (sx * 0.12, sy * 0.1, -0.15))
        under(e, k.ball(f"paw{sx}{sy}", 0.065, (0, 0, -0.065), fur, sub=2, scale=(1.0, 1.15, 1.0)))
        legs.append((e, ph))

    def posed(anim, f, n):
        t = f / n
        w = math.sin(2 * math.pi * t)
        if anim == "walk":
            body.location.z = 0.28 + 0.03 * (0.5 - 0.5 * math.cos(4 * math.pi * t))
            body.rotation_euler = (math.radians(5 * math.sin(4 * math.pi * t)), math.radians(4 * w), 0)
            for e, ph in legs:
                e.rotation_euler = (math.radians(34 * w * ph), 0, 0)
            tail.rotation_euler = (0, 0, math.radians(30 * math.sin(4 * math.pi * t)))
        else:
            body.location.z = 0.28 + 0.008 * w
            body.rotation_euler = (math.radians(3 * w), 0, 0)
            for e, _ in legs:
                e.rotation_euler = (0, 0, 0)
            tail.rotation_euler = (0, 0, math.radians(22 * math.sin(4 * math.pi * t)))
        bpy.context.view_layer.update()
    return posed


def spirit_lotus(k):
    """a power flower: a lily pad on a little pool, a curved stem with two leaves, a lotus of three big glowing rose-violet pods
    round a ring of pale petals and a gold seed head. About 1.3 m."""
    pool = k.mat("pool", (0.08, 0.2, 0.26), rough=0.2, vary=0.15, grain=6)
    pad = k.mat("pad", (0.14, 0.38, 0.14), rough=0.5, vary=0.2, grain=8)
    stem = k.mat("stem", (0.16, 0.32, 0.12), rough=0.6, vary=0.2, grain=10)
    pale = k.mat("pale_petal", (0.92, 0.78, 0.86), rough=0.5, vary=0.1, grain=8)
    pod = k.mat("pod", (0.42, 0.06, 0.25), emit=2.4, vary=0.06)
    gold = k.mat("seed_head", (0.42, 0.27, 0.04), emit=2.2, vary=0.05)
    k.cyl("pool", 0.55, 0.55, 0.03, (0, 0, 0), pool, v=16, bevel=0)
    k.cyl("pad", 0.45, 0.45, 0.025, (0.08, 0.08, 0.03), pad, v=14, bevel=0)
    k.tube("stem", [(0, 0, 0.03), (0.05, -0.03, 0.35), (0.02, 0.02, 0.65), (0, 0, 0.82)], [0.05, 0.045, 0.04, 0.04], stem, v=7)
    leaf(k, "leaf0", 0.36, 0.2, 0.03, 0.6, 0.4, pad, lift=0.45)
    leaf(k, "leaf1", 0.3, 0.17, 0.03, 3.6, 0.58, pad, lift=0.5)
    z = 0.86
    for i in range(8):  # the ring of pale petals
        a = i * math.pi / 4
        k.ball(f"petal{i}", 0.16, (math.cos(a) * 0.14, math.sin(a) * 0.14, z), pale, sub=2, scale=(0.35, 0.6, 1.0)).rotation_euler = (0, 0.9, a)
    for i in range(3):  # the three big glowing pods, leaning out
        a = i * 2 * math.pi / 3 - math.pi / 2
        k.ball(f"pod{i}", 0.26, (math.cos(a) * 0.2, math.sin(a) * 0.2, z + 0.18), pod, sub=2, scale=(0.5, 0.7, 1.0)).rotation_euler = (0, 0.42, a)
    k.cyl("seed_head", 0.12, 0.1, 0.1, (0, 0, z + 0.05), gold, v=10, bevel=0.02)
    for i in range(5):
        a = i * 2 * math.pi / 5
        k.ball(f"seed{i}", 0.022, (math.cos(a) * 0.06, math.sin(a) * 0.06, z + 0.15), pod, sub=1)


def geyser_cone(k):
    """a blast cone: a squat cone of stone with a hot pool in its crater, four vents round its flanks (each a dark mouth with a
    glowing throat and a sulphur crust), steam rising from the top and two vents. About 1.25 m high, 1.9 m wide."""
    rock = k.mat("rock", (0.36, 0.27, 0.19), vary=0.3, grain=4, bands=4.0, top=0.75, top_rgb=(0.5, 0.42, 0.3))
    crust = k.mat("sulphur", (0.78, 0.6, 0.22), rough=0.8, vary=0.25, grain=10)
    dark = k.mat("vent", (0.03, 0.025, 0.02), vary=0.1)
    hot = k.mat("throat", (0.42, 0.1, 0.01), emit=2.0, vary=0.08)
    pool = k.mat("pool", (0.06, 0.26, 0.42), emit=2.2, vary=0.06)
    steam = k.mat("steam", (0.86, 0.9, 0.95), rough=0.9, emit=1.0, vary=0.06)
    k.lathe("cone", [(0.95, 0.0), (0.88, 0.18), (0.7, 0.45), (0.5, 0.72), (0.36, 0.86), (0.31, 0.9), (0.23, 0.85), (0.0, 0.8)], rock, seg=14,
            seed=5, wobble=0.07, gullies=0.05, rough=0.025, steps=1)
    k.cyl("pool", 0.25, 0.25, 0.02, (0, 0, 0.81), pool, v=12, bevel=0)
    k.ring("pool_crust", 0.27, 0.035, (0, 0, 0.83), crust, seg=16, tube=4)
    for i in range(4):
        a = i * math.pi / 2 + math.pi / 4
        c, s = math.cos(a), math.sin(a)
        lean = 0.95  # (the vent's axis leans out from the cone)
        base = (c * 0.66, s * 0.66, 0.3)
        mouth = (base[0] + c * 0.24 * math.sin(lean), base[1] + s * 0.24 * math.sin(lean), base[2] + 0.24 * math.cos(lean))
        k.cyl(f"vent{i}", 0.13, 0.11, 0.24, base, rock, v=8, bevel=0.01, rot=(0, lean, a))
        k.cyl(f"mouth{i}", 0.08, 0.08, 0.02, mouth, dark, v=8, bevel=0, rot=(0, lean, a))
        k.ball(f"throat{i}", 0.06, mouth, hot, sub=1, scale=(1, 1, 0.5)).rotation_euler = (0, lean, a)
        k.ring(f"crust{i}", 0.11, 0.03, mouth, crust, seg=12, tube=4).rotation_euler = (0, lean, a)
        if i % 2 == 0:
            k.clump(f"vent_steam{i}", 30 + i, 0.1, (mouth[0] + c * 0.08, mouth[1] + s * 0.08, mouth[2] + 0.12), steam, rough=0.3, squash=0.8, sub=2)
    k.clump("steam0", 21, 0.11, (0.06, 0.04, 1.0), steam, rough=0.3, squash=0.75, sub=2)
    k.clump("steam1", 22, 0.08, (0.1, 0.06, 1.17), steam, rough=0.3, squash=0.8, sub=2)


def earth_pillar(k):
    """an arena pillar: a tall rough column of layered brown stone (faceted, mossy where it looks up), dark cracks running down it,
    two jutting ledges, a fallen chunk and pebbles round its foot. About 4.1 m high."""
    import random
    rnd = random.Random(23)
    rock = k.mat("rock", (0.36, 0.28, 0.2), vary=0.3, grain=4, bands=2.0, top=0.72, top_rgb=(0.2, 0.3, 0.1))
    crack = k.mat("crack", (0.04, 0.03, 0.025), vary=0.1)
    pebble = k.mat("pebbles", (0.3, 0.27, 0.24), vary=0.3, grain=6)
    profile = [(0.8, 0.0), (0.74, 0.3), (0.66, 1.0), (0.62, 2.0), (0.58, 3.0), (0.52, 3.6), (0.4, 3.95), (0.22, 4.05), (0.0, 4.08)]
    k.lathe("column", profile, rock, seg=9, seed=12, wobble=0.05, gullies=0.06, rough=0.04, steps=2)

    def r_at(z):
        for (r0, z0), (r1, z1) in zip(profile, profile[1:]):
            if z0 <= z <= z1:
                return r0 + (r1 - r0) * (z - z0) / (z1 - z0)
        return 0.0
    for i, (a, z0, z1) in enumerate(((-1.7, 0.6, 2.4), (-0.9, 1.8, 3.5), (1.2, 0.3, 1.9), (2.6, 2.2, 3.7))):  # cracks running down
        pts = []
        for j in range(6):
            z = z1 - (z1 - z0) * j / 5
            b = a + (0.09 if j % 2 else -0.09)
            pts.append((math.cos(b) * (r_at(z) * 1.04 + 0.01), math.sin(b) * (r_at(z) * 1.04 + 0.01), z))
        k.tube(f"crack{i}", pts, [0.012, 0.03, 0.035, 0.03, 0.02, 0.008], crack, v=4)
    for i, (a, z) in enumerate(((0.5, 1.6), (3.4, 2.7))):  # jutting ledges
        ob = k.lump(f"ledge{i}", 60 + i, 0.32, 0.28, rock, rough=0.3, sub=2)
        ob.location = (math.cos(a) * r_at(z) * 0.9, math.sin(a) * r_at(z) * 0.9, z)
    ob = k.lump("chunk", 70, 0.38, 0.45, rock, rough=0.35, sub=2)
    ob.location, ob.rotation_euler = (0.85, -0.55, 0), (0.2, -0.15, 0.6)
    for i in range(7):
        a = rnd.uniform(0, 2 * math.pi)
        r = rnd.uniform(0.9, 1.3)
        s = rnd.uniform(0.08, 0.18)
        k.lump(f"pebble{i}", 80 + i, s, s * 0.7, pebble, rough=0.3, sub=1).location = (math.cos(a) * r, math.sin(a) * r, 0)


def wind_gate(k):
    """a teleport pad (hex-gate-like): a round stone pad with a pale inlay, glowing air swirls and ring, four low marker stones, and
    standing over it a ring of eight floating stones on a thin circle of light (it faces the front). About 3.2 m wide, 3 m high."""
    stone = k.mat("stone", (0.48, 0.47, 0.44), vary=0.22, grain=5, bands=2.0)
    pale = k.mat("pale", (0.62, 0.61, 0.57), vary=0.15, grain=6)
    floating = k.mat("float_stone", (0.55, 0.54, 0.5), vary=0.25, grain=4, top=0.7, top_rgb=(0.3, 0.42, 0.2))
    glyph = k.mat("air_glyph", (0.12, 0.3, 0.42), emit=2.3, vary=0.04)
    trim = k.mat("trim", (0.72, 0.52, 0.14), rough=0.3, metal=0.7, vary=0.1)
    k.cyl("pad", 1.6, 1.55, 0.22, (0, 0, 0), stone, v=16, bevel=0.03)
    k.cyl("inlay", 1.3, 1.3, 0.02, (0, 0, 0.22), pale, v=16, bevel=0)
    k.ring("pad_ring", 1.3, 0.03, (0, 0, 0.235), glyph, seg=40, tube=4)
    k.ring("pad_trim", 1.56, 0.035, (0, 0, 0.22), trim, seg=32, tube=4)
    for j in range(3):
        spiral(k, f"swirl{j}", 0.12, 1.15, 0.5, j * 2 * math.pi / 3, 0.245, glyph)
    for i in range(4):  # low marker stones round the edge (left, right, back corners)
        a = i * math.pi / 2 + math.pi / 4
        k.cyl(f"marker{i}", 0.16, 0.12, 0.45, (math.cos(a) * 1.45, math.sin(a) * 1.45, 0.22), stone, v=6, smooth=False, bevel=0.02)
        k.ball(f"marker_glow{i}", 0.06, (math.cos(a) * 1.45, math.sin(a) * 1.45, 0.7), glyph, sub=1)
    zc, R = 1.65, 1.2  # the ring of floating stones in the x–z plane
    k.ring("gate_light", R, 0.03, (0, 0, zc), glyph, seg=48, tube=4).rotation_euler = (math.pi / 2, 0, 0)
    for i in range(8):
        a = i * 2 * math.pi / 8 + math.pi / 8
        ob = k.lump(f"float{i}", 140 + i, 0.2, 0.36, floating, rough=0.3, sub=2)
        ob.location = (math.cos(a) * (R - 0.18), 0.0, zc + math.sin(a) * (R - 0.18))  # (its foot towards the middle, centred on the ring)
        ob.rotation_euler = (0, math.pi / 2 - a, 0)


def surge_cannon(k):
    """a launcher (bridge-cannon-like): a stone base, a wooden turntable on a bronze ring, two cheeks holding a stave-built barrel
    pointing forward and up at 45° with bronze hoops, a flared muzzle full of glowing water, a spiral of water round the barrel, a
    glass water tank behind it piped to the breech. About 3 m long, 2.4 m high."""
    plain = k.mat("plain", (0.36, 0.35, 0.32), vary=0.2, grain=5)
    planks = k.mat("planks", (0.36, 0.22, 0.1), vary=0.25, grain=18, bands=9.0)
    staves = k.mat("staves", (0.3, 0.18, 0.08), rough=0.55, vary=0.25, grain=16, bands=6.0)
    bronze = k.mat("bronze", (0.55, 0.36, 0.13), rough=0.3, metal=0.8, vary=0.08)
    water = k.mat("water", (0.03, 0.2, 0.42), emit=2.2, vary=0.06)
    tank = k.mat("tank", (0.05, 0.18, 0.4), rough=0.1, emit=1.4, vary=0.08)
    k.cyl("base", 1.25, 1.2, 0.3, (0, 0, 0), plain, v=12, smooth=False, bevel=0.03)
    k.ring("table_ring", 1.02, 0.04, (0, 0, 0.3), bronze, seg=32, tube=4)
    k.cyl("table", 1.0, 1.0, 0.14, (0, 0, 0.3), planks, v=16, bevel=0.02)
    for sx in (-1, 1):
        k.box(f"cheek{sx}", (0.16, 0.95, 0.72), (sx * 0.44, -0.05, 0.44), planks, bevel=0.03)
        k.box(f"cheek_top{sx}", (0.2, 0.5, 0.08), (sx * 0.44, -0.05, 1.12), bronze, bevel=0.015)
    th = math.radians(45)
    d = (0.0, -math.sin(th), math.cos(th))  # the barrel's axis (forward and up)
    p0 = (0.0, 0.05, 1.0)  # the trunnions

    def along(t):  # a point on the axis, t metres from the trunnions
        return (p0[0] + d[0] * t, p0[1] + d[1] * t, p0[2] + d[2] * t)
    rot = (th, 0, 0)
    k.cyl("axle", 0.07, 0.07, 1.1, (-0.55, 0.05, 1.0), bronze, v=8, bevel=0, rot=(0, math.pi / 2, 0))
    k.cyl("barrel", 0.34, 0.29, 2.0, along(-0.6), staves, v=12, bevel=0.02, rot=rot)
    for i, t in enumerate((-0.5, 0.1, 0.75, 1.3)):
        k.cyl(f"hoop{i}", 0.36 - 0.025 * i, 0.36 - 0.025 * i, 0.08, along(t), bronze, v=12, bevel=0.01, rot=rot)
    k.cyl("muzzle", 0.3, 0.4, 0.22, along(1.4), bronze, v=12, bevel=0.02, rot=rot)
    k.cyl("muzzle_water", 0.33, 0.33, 0.03, along(1.55), water, v=12, bevel=0, rot=rot)
    k.ring("muzzle_swirl", 0.37, 0.045, along(1.64), water, seg=20, tube=5).rotation_euler = rot
    k.ball("breech", 0.3, along(-0.6), bronze, sub=2)
    u, w = (1.0, 0.0, 0.0), (0.0, math.cos(th), math.sin(th))  # (two directions across the axis)
    pts = []
    for i in range(16):  # a spiral of water round the barrel
        t, phi = -0.35 + 1.6 * i / 15, i / 15 * 2.5 * 2 * math.pi
        c = along(t)
        pts.append(tuple(c[j] + 0.4 * (math.cos(phi) * u[j] + math.sin(phi) * w[j]) for j in range(3)))
    k.tube("water_spiral", pts, [0.03 + 0.015 * math.sin(math.pi * i / 15) for i in range(16)], water, v=5)
    k.cyl("tank_post", 0.08, 0.08, 0.35, (0, 0.8, 0.44), planks, v=8)
    k.cyl("tank_cup", 0.18, 0.28, 0.12, (0, 0.8, 0.76), bronze, v=12, bevel=0.01)
    k.ball("tank", 0.3, (0, 0.8, 1.08), tank, sub=2)
    k.ring("tank_band", 0.3, 0.025, (0, 0.8, 1.08), bronze, seg=20, tube=4).rotation_euler = (math.pi / 2, 0, 0)
    k.tube("pipe", [(0, 0.62, 0.92), (0, 0.5, 0.75), (0, 0.42, 0.62)], [0.045, 0.045, 0.045], bronze, v=6)


def elemental_forge(k):
    """an anvil station: a stone forge with a glowing fire mouth in front, a dark stone anvil with a horn and a glowing bar on it, a
    bronze tray of coals and embers, a short chimney, and the four element gems (fire, water, earth, air) on gold sockets at the
    corners. About 1.55 m high."""
    stone = k.mat("stone", (0.32, 0.3, 0.28), vary=0.25, grain=5, bands=3.0)
    slab = k.mat("slab", (0.4, 0.38, 0.35), vary=0.2, grain=6)
    anvil = k.mat("anvil", (0.16, 0.16, 0.18), rough=0.45, vary=0.15, grain=8)
    trim = k.mat("trim", (0.72, 0.52, 0.14), rough=0.3, metal=0.7, vary=0.1)
    dark = k.mat("dark", (0.03, 0.025, 0.02), vary=0.1)
    ember = k.mat("ember", (0.42, 0.1, 0.01), emit=2.4, vary=0.1)
    coal = k.mat("coal", (0.05, 0.04, 0.035), rough=0.9, vary=0.2)
    gems = {"fire": (0.42, 0.05, 0.01), "water": (0.02, 0.12, 0.42), "earth": (0.08, 0.38, 0.03), "air": (0.42, 0.38, 0.2)}
    k.box("forge", (1.3, 0.95, 0.6), (0, 0, 0), stone, bevel=0.04)
    k.box("top", (1.42, 1.06, 0.1), (0, 0, 0.6), slab, bevel=0.03)
    k.box("mouth", (0.6, 0.06, 0.32), (0, -0.46, 0.1), dark, bevel=0.01)
    k.box("fire", (0.5, 0.05, 0.22), (0, -0.48, 0.12), ember, bevel=0.01)
    k.box("mouth_arch", (0.72, 0.08, 0.07), (0, -0.48, 0.42), trim, bevel=0.01)
    k.box("anvil_foot", (0.42, 0.32, 0.12), (-0.12, -0.05, 0.7), anvil, bevel=0.02)
    k.box("anvil_waist", (0.22, 0.2, 0.2), (-0.12, -0.05, 0.82), anvil, bevel=0.02)
    k.box("anvil_face", (0.6, 0.28, 0.13), (-0.12, -0.05, 1.02), anvil, bevel=0.02)
    k.cyl("anvil_horn", 0.1, 0.01, 0.32, (0.18, -0.05, 1.085), anvil, v=8, bevel=0, rot=(0, math.pi / 2, 0))
    k.box("hot_bar", (0.36, 0.06, 0.04), (-0.14, -0.06, 1.15), ember, bevel=0.01, rot=(0, 0, 0.2))
    k.cyl("tray", 0.22, 0.26, 0.08, (0.4, 0.22, 0.7), trim, v=12, bevel=0.01)
    for i in range(5):
        a = i * 2 * math.pi / 5
        k.ball(f"coal{i}", 0.07, (0.4 + math.cos(a) * 0.12, 0.22 + math.sin(a) * 0.12, 0.8), coal if i % 2 else ember, sub=1, scale=(1, 1, 0.7))
    k.ball("embers", 0.08, (0.4, 0.22, 0.81), ember, sub=1, scale=(1, 1, 0.6))
    k.cyl("chimney", 0.2, 0.15, 0.85, (-0.42, 0.3, 0.7), stone, v=8, smooth=False, bevel=0.02)
    k.ring("chimney_glow", 0.14, 0.03, (-0.42, 0.3, 1.55), ember, seg=12, tube=4)
    for (name, rgb), (sx, sy) in zip(gems.items(), ((-1, -1), (1, -1), (1, 1), (-1, 1))):
        x, y = sx * 0.6, sy * 0.43
        k.cyl(f"socket_{name}", 0.08, 0.06, 0.06, (x, y, 0.7), trim, v=8)
        facet(k.ball(f"gem_{name}", 0.07, (x, y, 0.83), k.mat(f"gem_{name}", rgb, rough=0.2, emit=2.4, vary=0.05), sub=1, scale=(0.9, 0.9, 1.4)))


def mist_gate(k):
    """a base gate: two stone pillars on feet with owner-coloured bands and gold capitals, a lintel with an owner-coloured emblem and
    two owner-coloured banners, a threshold, and between the pillars a rippling wall of pale glowing mist with brighter wisps drifting
    across it. About 4.6 m wide, 4.2 m high."""
    stone = k.mat("stone", (0.4, 0.39, 0.37), vary=0.22, grain=5, bands=2.0)
    plain = k.mat("plain", (0.33, 0.32, 0.3), vary=0.2, grain=5)
    trim = k.mat("trim", (0.72, 0.52, 0.14), rough=0.3, metal=0.7, vary=0.1)
    accent = k.mat("accent", (0.40, 0.42, 0.46), rough=0.45, vary=0.12)
    banner = k.mat("banner", (0.36, 0.36, 0.38), vary=0.12)
    mist = k.mat("mist", (0.3, 0.36, 0.42), rough=0.9, emit=1.0, vary=0.08, grain=3)
    wisp = k.mat("mist_wisp", (0.36, 0.4, 0.42), emit=2.4, vary=0.04)
    k.box("threshold", (2.9, 1.0, 0.12), (0, 0, 0), plain, bevel=0.03)
    for sx in (-1, 1):
        x = sx * 1.78
        k.box(f"foot{sx}", (0.98, 0.98, 0.3), (x, 0, 0), plain, bevel=0.04)
        k.box(f"pillar{sx}", (0.72, 0.72, 3.3), (x, 0, 0.3), stone, bevel=0.04)
        for z in (1.2, 2.6):
            k.box(f"band{sx}_{z}", (0.78, 0.78, 0.18), (x, 0, z), accent, bevel=0.02)
        k.box(f"capital{sx}", (0.88, 0.88, 0.15), (x, 0, 3.45), trim, bevel=0.02)
        k.flag(f"banner{sx}", 0.5, 1.2, (x, -0.47, 3.62), banner)
    k.box("lintel", (4.6, 0.86, 0.45), (0, 0, 3.6), stone, bevel=0.04)
    k.box("lintel_cap", (4.8, 1.0, 0.12), (0, 0, 4.05), plain, bevel=0.03)
    k.cyl("emblem", 0.3, 0.3, 0.05, (0, -0.43, 3.82), accent, v=16, bevel=0.01, rot=(math.pi / 2, 0, 0))
    k.cyl("emblem_rim", 0.36, 0.36, 0.03, (0, -0.43, 3.82), trim, v=16, bevel=0.01, rot=(math.pi / 2, 0, 0))
    sheet(k, "mist", 2.86, 3.5, (0, 0, 0.1), mist, ripple=0.05, nx=10, nz=10, thick=0.06)
    for i, z in enumerate((0.5, 1.15, 1.9, 2.6, 3.2)):  # brighter wisps drifting across, in front and behind
        y = -0.09 if i % 2 == 0 else 0.09
        k.tube(f"wisp{i}", [(-1.3 + 0.2 * (i % 2), y, z), (-0.6, y * 1.4, z + 0.12), (0.2, y, z - 0.08), (0.9, y * 1.3, z + 0.1), (1.3, y, z + 0.02)],
               [0.012, 0.045, 0.05, 0.04, 0.012], wisp, v=5)


def training_dummy(k):
    """a target dummy: crossed feet, a wooden post, a straw torso tied with rope and a cloth wrap, a painted target on its chest with
    two arrows in it, a crossbar of arms with straw ends, a straw head. About 2 m."""
    wood = k.mat("wood", (0.3, 0.18, 0.09), rough=0.6, vary=0.25, grain=14)
    straw = k.mat("straw", (0.72, 0.58, 0.26), rough=0.9, vary=0.25, grain=30, bands=14.0)
    rope = k.mat("rope", (0.45, 0.35, 0.2), vary=0.15, grain=20)
    wrap = k.mat("wrap", (0.45, 0.14, 0.1), vary=0.15, grain=12)
    red = k.mat("target_red", (0.62, 0.07, 0.05), rough=0.6, vary=0.08)
    cream = k.mat("target_cream", (0.85, 0.78, 0.6), rough=0.6, vary=0.08)
    fletch = k.mat("fletching", (0.9, 0.88, 0.85), vary=0.08)
    for i, a in enumerate((math.pi / 4, -math.pi / 4)):
        k.box(f"foot{i}", (1.0, 0.16, 0.12), (0, 0, 0), wood, bevel=0.02, rot=(0, 0, a))
    k.cyl("post", 0.08, 0.07, 1.95, (0, 0, 0), wood, v=8)
    k.cyl("torso", 0.27, 0.3, 0.78, (0, 0, 0.72), straw, v=12, bevel=0.03)
    for z in (0.82, 1.42):
        k.ring(f"rope{z}", 0.295, 0.022, (0, 0, z), rope, seg=16, tube=4)
    k.cyl("wrap", 0.305, 0.31, 0.12, (0, 0, 1.25), wrap, v=12, bevel=0.01, rot=(0.12, 0, 0))
    for i, (r, h, m) in enumerate(((0.2, 0.03, red), (0.14, 0.04, cream), (0.075, 0.05, red))):
        k.cyl(f"target{i}", r, r, h, (0, -0.255, 1.05), m, v=16, bevel=0.005, rot=(math.pi / 2, 0, 0))
    k.cyl("arms", 0.06, 0.06, 1.15, (-0.575, 0, 1.36), wood, v=8, rot=(0, math.pi / 2, 0))
    for sx in (-1, 1):
        k.ball(f"hand{sx}", 0.1, (sx * 0.6, 0, 1.36), straw, sub=2, scale=(1.4, 1.0, 1.0))
        k.ring(f"hand_rope{sx}", 0.075, 0.018, (sx * 0.5, 0, 1.36), rope, seg=12, tube=4).rotation_euler = (0, math.pi / 2, 0)
    k.ball("head", 0.2, (0, 0, 1.78), straw, sub=2, scale=(1.0, 1.0, 1.1))
    k.ring("neck_rope", 0.11, 0.025, (0, 0, 1.6), rope, seg=12, tube=4)
    for i, (x, z, rx, rz) in enumerate(((0.06, 1.1, 1.35, 0.25), (-0.11, 0.98, 1.45, -0.3))):  # two arrows stuck in the target
        d = (math.sin(rx) * math.sin(rz), -math.sin(rx) * math.cos(rz), math.cos(rx))  # (the arrow's direction: out of the target)
        k.cyl(f"arrow{i}", 0.012, 0.012, 0.5, (x, -0.2, z), wood, v=5, bevel=0, rot=(rx, 0, rz))
        at = (x + 0.37 * d[0], -0.2 + 0.37 * d[1], z + 0.37 * d[2])
        for j, size in enumerate(((0.07, 0.006, 0.11), (0.006, 0.07, 0.11))):
            k.box(f"fletch{i}_{j}", size, at, fletch, bevel=0, rot=(rx, 0, rz))


def hull_at(t, L, W, H):
    """a boat hull's section at t (0 = the bow at −y, 1 = the stern): (y, half width, keel height, gunwale height) — a pointed bow,
    a blunt stern, the keel rising at both ends, the sheer rising to the bow"""
    f = math.sin(math.pi / 2 * t / 0.45) if t < 0.45 else 1 - 0.45 * ((t - 0.45) / 0.55) ** 2
    return ((t - 0.5) * L, max(0.03, W / 2 * f), 0.28 * (max(0.0, 0.4 - t) / 0.4) ** 1.5 + 0.1 * (max(0.0, t - 0.75) / 0.25) ** 2,
            H + 0.28 * (max(0.0, 0.35 - t) / 0.35) ** 2 + 0.06 * (max(0.0, t - 0.8) / 0.2) ** 2)


def hull(k, name, L, W, H, m, deck_m, n=12, ring=8):
    """a boat's hull L long (bow to −y), W wide, H deep at the middle (hull_at), closed by a flat deck in deck_m"""
    import bmesh
    import bpy
    me = bpy.data.meshes.new(name)
    bm = bmesh.new()
    rings = []
    for i in range(n + 1):
        y, w, zb, zt = hull_at(i / n, L, W, H)
        pts = []
        for j in range(ring + 1):  # from the left gunwale down round the bottom to the right one
            phi = math.pi + math.pi * j / ring
            c, s = math.cos(phi), math.sin(phi)
            pts.append(bm.verts.new((w * math.copysign(abs(c) ** 0.7, c), y, zt + (zt - zb) * math.copysign(abs(s) ** 1.2, s))))
        rings.append(pts)
    for a, b in zip(rings, rings[1:]):
        for j in range(ring):
            bm.faces.new((a[j], a[j + 1], b[j + 1], b[j]))
        bm.faces.new((a[ring], a[0], b[0], b[ring])).material_index = 1
    bm.faces.new(rings[0])
    bm.faces.new(list(reversed(rings[-1])))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(me)
    bm.free()
    ob = k._obj(name, me, m)
    me.materials.append(deck_m)
    return ob


def escort_boat(k):
    """[U-691] a small boat to escort: a wooden hull on a cart of two beams and four spoked wheels, owner-coloured rails along its
    gunwales, a mast with a canvas sail striped in the owner's colour and an owner-coloured pennant, crates and a barrel on deck, a
    spirit lantern hanging from a curved bow post. About 3 m long, 2.7 m high. Returns the pose function (idle: it rocks gently on
    its cart; walk: the wheels roll, the hull rocks and bobs)."""
    import bpy
    wood = k.mat("wood", (0.32, 0.18, 0.08), rough=0.55, vary=0.25, grain=14)
    planks = k.mat("planks", (0.4, 0.24, 0.11), vary=0.25, grain=18, bands=9.0)
    deck = k.mat("deck", (0.52, 0.36, 0.2), vary=0.2, grain=16)
    dark = k.mat("dark", (0.06, 0.04, 0.03), vary=0.1)
    bronze = k.mat("bronze", (0.55, 0.36, 0.13), rough=0.3, metal=0.8, vary=0.08)
    canvas = k.mat("canvas", (0.82, 0.76, 0.62), vary=0.1, grain=12)
    banner = k.mat("banner", (0.36, 0.36, 0.38), vary=0.12)
    accent = k.mat("accent", (0.38, 0.4, 0.44), rough=0.45, vary=0.12)
    glow = k.mat("lantern", (0.42, 0.24, 0.05), emit=2.4, vary=0.05)
    # the cart (still): two beams on two axles
    for sx in (-1, 1):
        k.box(f"beam{sx}", (0.14, 2.3, 0.14), (sx * 0.4, 0, 0.32), wood, bevel=0.02)
    for sy in (-1, 1):
        k.cyl(f"axle{sy}", 0.05, 0.05, 1.42, (-0.71, sy * 0.85, 0.32), bronze, v=8, bevel=0, rot=(0, math.pi / 2, 0))
    wheels = []
    for sx in (-1, 1):
        for sy in (-1, 1):
            e = pivot(f"wheel{'L' if sx > 0 else 'R'}{'f' if sy < 0 else 'b'}", k._root, (sx * 0.66, sy * 0.85, 0.32))
            parts = [k.ring(f"rim{sx}{sy}", 0.29, 0.04, (0, 0, 0), wood, seg=12, tube=4),
                     k.cyl(f"hub{sx}{sy}", 0.08, 0.08, 0.14, (-0.07, 0, 0), bronze, v=12, bevel=0.01, rot=(0, math.pi / 2, 0))]
            parts[0].rotation_euler = (0, math.pi / 2, 0)
            for i in range(6):
                parts.append(k.box(f"spoke{sx}{sy}_{i}", (0.04, 0.05, 0.27), (0, 0, 0), wood, bevel=0, rot=(i * math.pi / 3, 0, 0)))
            under(e, *parts)
            wheels.append(e)
    # the boat (rocks on the cart)
    boat = pivot("hull", k._root, (0, 0, 0.46))
    L, W, H = 3.0, 1.15, 0.55
    parts = [hull(k, "boat_hull", L, W, H, planks, deck)]
    for sx in (-1, 1):  # owner-coloured rails along the gunwales
        rail = [hull_at(0.08 + 0.86 * i / 7, L, W, H) for i in range(8)]
        parts.append(k.tube(f"rail{sx}", [(sx * (w - 0.025), y, zt + 0.02) for y, w, _, zt in rail], [0.04] * 8, accent, v=6))
    parts.append(k.tube("bow_post", [(0, -1.42, 0.7), (0, -1.55, 0.95), (0, -1.5, 1.2), (0, -1.38, 1.3)], [0.06, 0.05, 0.04, 0.03], wood, v=6))
    parts += [k.cyl("mast", 0.065, 0.05, 1.9, (0, 0.05, 0.5), wood, v=8),
              k.cyl("yard", 0.035, 0.035, 1.3, (-0.65, 0.0, 1.95), wood, v=6, bevel=0, rot=(0, math.pi / 2, 0)),
              k.cyl("boom", 0.035, 0.035, 1.2, (-0.6, 0.0, 0.95), wood, v=6, bevel=0, rot=(0, math.pi / 2, 0)),
              sheet(k, "sail", 1.2, 0.98, (0, -0.02, 0.97), canvas, belly=0.14, stripe=(banner, 2, 3)),
              k.flag("pennant", 0.16, 0.3, (0.09, 0.05, 2.36), banner, wave=0.04),
              k.ball("mast_knob", 0.05, (0, 0.05, 2.41), bronze, sub=1)]
    for i, (x, y, s, r) in enumerate(((-0.22, 0.75, 0.36, 0.3), (0.2, 0.85, 0.3, -0.2))):
        parts.append(k.box(f"crate{i}", (s, s, s), (x, y, 0.5), planks, bevel=0.02, rot=(0, 0, r)))
        parts.append(k.box(f"crate_band{i}", (s * 1.03, s * 1.03, s * 0.12), (x, y, 0.5 + s * 0.44), dark, bevel=0.01, rot=(0, 0, r)))
    parts.append(k.cyl("barrel", 0.17, 0.18, 0.42, (0.05, 1.22, 0.5), planks, v=10, bevel=0.02))
    parts.append(k.cyl("barrel_hoop", 0.185, 0.185, 0.04, (0.05, 1.22, 0.75), bronze, v=10, bevel=0.005))
    before = set(bpy.data.objects)
    k.lantern("bow_lantern", (0, -1.38, 1.28), glow, dark, size=0.1, cord=0.1)
    parts += [o for o in bpy.data.objects if o not in before]
    under(boat, *parts)
    calls = {}

    def posed(anim, f, n):
        calls[anim] = calls.get(anim, 0) + 1
        if calls[anim] > n:  # (rig() asks for key 0 again to close the loop: the wheels then stand two spokes on, not turned back)
            f = n
        t = f / n
        w = math.sin(2 * math.pi * t)
        if anim == "walk":
            boat.location.z = 0.46 + 0.02 * (0.5 - 0.5 * math.cos(4 * math.pi * t))
            boat.rotation_euler = (math.radians(1.8 * math.sin(4 * math.pi * t)), math.radians(2.5 * w), 0)
            for e in wheels:
                e.rotation_euler = (2 * math.pi / 3 * t, 0, 0)  # (6 spokes: a third of a turn looks the same as none)
        else:
            boat.location.z = 0.46 + 0.01 * w
            boat.rotation_euler = (math.radians(1.0 * math.sin(2 * math.pi * t + 1.0)), math.radians(2.5 * w), 0)
            for e in wheels:
                e.rotation_euler = (0, 0, 0)
        bpy.context.view_layer.update()
    return posed


def star_well(k):
    """a dark black-hole object: a cracked dark ground plate with violet light in its cracks and a little void crater, over it a
    floating sphere of black, a thin bright ring of light round it facing the front, a tilted accretion disc of three glowing bands
    (gold-white inside, orange, violet outside) and five dark shards orbiting with glowing tips. About 3.2 m wide, 2.4 m high."""
    import random
    rnd = random.Random(41)
    plate = k.mat("plate", (0.12, 0.11, 0.13), vary=0.3, grain=5)
    rubble = k.mat("rubble", (0.16, 0.15, 0.17), vary=0.3, grain=6)
    crack = k.mat("crack", (0.2, 0.04, 0.42), emit=2.4, vary=0.05)
    void = k.mat("void", (0.008, 0.006, 0.012), rough=0.25, vary=0.05)
    halo = k.mat("halo", (0.4, 0.36, 0.42), emit=3.0, vary=0.03)
    discs = [k.mat("disc_hot", (0.42, 0.3, 0.1), emit=3.0, vary=0.05), k.mat("disc_mid", (0.42, 0.1, 0.02), emit=2.4, vary=0.06),
             k.mat("disc_out", (0.2, 0.03, 0.42), emit=2.2, vary=0.06)]
    shard = k.mat("shard", (0.1, 0.08, 0.16), rough=0.2, vary=0.1)
    k.cyl("plate", 1.35, 1.3, 0.14, (0, 0, 0), plate, v=12, smooth=False, bevel=0.03)
    k.cyl("crater", 0.42, 0.42, 0.012, (0, 0, 0.14), void, v=12, bevel=0)
    for i in range(6):  # glowing cracks running out from the crater
        a = i * 2 * math.pi / 6 + rnd.uniform(-0.3, 0.3)
        pts = [(math.cos(a + 0.12 * (-1) ** j) * r, math.sin(a + 0.12 * (-1) ** j) * r, 0.145) for j, r in enumerate((0.42, 0.65, 0.9, 1.15, 1.3))]
        k.tube(f"crack{i}", pts, [0.035, 0.03, 0.025, 0.02, 0.01], crack, v=4)
    for i in range(6):  # broken stone round the edge
        a = rnd.uniform(0, 2 * math.pi)
        k.lump(f"rubble{i}", 150 + i, rnd.uniform(0.12, 0.22), rnd.uniform(0.1, 0.2), rubble, rough=0.35, sub=1).location = (math.cos(a) * 1.4, math.sin(a) * 1.4, 0)
    zc = 1.75
    k.ball("void", 0.55, (0, 0, zc), void, sub=3)
    k.ring("halo", 0.6, 0.028, (0, 0, zc), halo, seg=40, tube=4).rotation_euler = (math.pi / 2, 0, 0)
    tilt = (0.32, 0.12, 0)
    for i, (R, r) in enumerate(((0.8, 0.17), (1.11, 0.17), (1.41, 0.15))):  # (the bands overlap: one disc)
        ob = k.ring(f"disc{i}", R, r, (0, 0, zc), discs[i], seg=40, tube=5)
        ob.scale, ob.rotation_euler = (1, 1, 0.14), tilt
    for i in range(5):
        a = i * 2 * math.pi / 5 + 0.3
        loc = (math.cos(a) * 1.55, math.sin(a) * 1.55, zc + rnd.uniform(-0.55, 0.45))
        facet(k.ball(f"shard{i}", 0.12, loc, shard, sub=1, scale=(0.5, 0.5, 1.6))).rotation_euler = (rnd.uniform(-0.6, 0.6), rnd.uniform(-0.6, 0.6), a)
        k.ball(f"shard_glow{i}", 0.035, (loc[0], loc[1], loc[2] + 0.17), crack, sub=1)


def metal_monument(k):
    """[avl-art] Huan's Monument (the Avatar Legends pack's summon look Metal Monument): three twisted steel ribbons spiralling up
    from a square stone plinth round each other, a band of green-silver metal holding them, a faceted steel spire on top and small
    metal shards hanging in the air beside it; a thin green glow along the plinth's edge. About 3.4 m high."""
    import random
    rnd = random.Random(60)
    stone = k.mat("stone", (0.4, 0.4, 0.38), vary=0.2, grain=5, bands=1.5)
    steel = k.mat("steel", (0.58, 0.6, 0.62), rough=0.3, metal=0.9, vary=0.12, grain=10)
    green = k.mat("green_metal", (0.36, 0.52, 0.42), rough=0.35, metal=0.8, vary=0.12, grain=8)
    glow = k.mat("glow", (0.2, 0.55, 0.32), emit=2.2, vary=0.05)
    k.box("plinth", (1.15, 1.15, 0.34), (0, 0, 0), stone, bevel=0.04)
    k.box("step", (0.82, 0.82, 0.12), (0, 0, 0.34), green, bevel=0.02)
    for i, (x, y) in enumerate(((0.58, 0), (-0.58, 0), (0, 0.58), (0, -0.58))):  # the glowing seam round the plinth's top
        k.box(f"seam{i}", (0.03 if x else 1.1, 1.1 if x else 0.03, 0.025), (x, y, 0.315), glow, bevel=0)
    z0, z1 = 0.46, 3.0
    for j in range(3):  # three ribbons turning one and a half times round the middle, closer together as they rise
        pts, radii = [], []
        for t in (i / 14 for i in range(15)):
            a = 2 * math.pi * (j / 3 + 1.5 * t)
            r = 0.34 * (1 - t) + 0.1 * t + 0.05 * math.sin(6 * math.pi * t)
            pts.append((math.cos(a) * r, math.sin(a) * r, z0 + (z1 - z0) * t))
            radii.append(0.085 * (1 - t) + 0.045 * t)
        k.tube(f"ribbon{j}", pts, radii, steel if j else green, v=6, smooth=False)
        tip = pts[-1]  # each ribbon curls out at the top
        k.tube(f"curl{j}", [tip, (tip[0] * 2.4, tip[1] * 2.4, tip[2] + 0.18), (tip[0] * 3.0, tip[1] * 3.0, tip[2] + 0.05)],
               [0.045, 0.035, 0.012], steel, v=5, smooth=False)
    k.ring("band", 0.24, 0.045, (0, 0, 1.75), green, seg=20, tube=5)
    k.cyl("spire", 0.13, 0.0, 0.5, (0, 0, 2.9), steel, v=5, bevel=0, smooth=False)
    for i in range(5):  # small shards hanging in the air beside it
        a = rnd.uniform(0, 2 * math.pi)
        r, z = rnd.uniform(0.55, 0.75), rnd.uniform(1.0, 2.6)
        sh = k.cyl(f"shard{i}", 0.06, 0.0, rnd.uniform(0.18, 0.3), (math.cos(a) * r, math.sin(a) * r, z), steel, v=4, bevel=0, smooth=False)
        sh.rotation_euler = (rnd.uniform(-0.6, 0.6), rnd.uniform(-0.6, 0.6), rnd.uniform(0, 3))


def build(mid):
    """inside Blender: the model `mid` under world_kit's root; returns its pose function (an animated model) or None"""
    import world_kit as k
    return globals()[mid](k)


def blender_main():
    import bpy
    import glb_export
    import world_kit as k
    job = json.load(open(sys.argv[sys.argv.index("--") + 1]))
    glb_export.scene(samples=24)
    root = k.root()
    posed = build(job["id"]) or (lambda *_: None)
    joints = {o.name: o for o in bpy.context.scene.objects if o.type == "EMPTY" and o != root}  # (the moving parts: the empties the pose function turns)
    body = glb_export.bake_atlas(root, job["tex"], os.path.join(job["out"], "atlas.png"), GLB_TEAM_MATS, joints)
    glb_export.export(job["glb"], body, glb_export.rig(body, joints, {a: (*GLB_ACTIONS[a], posed) for a in job["anims"]}) if joints else None)


def main():
    import make_models as mm
    only = set(filter(None, (sys.argv[1] if len(sys.argv) > 1 else "").split(",")))
    for mid in MODELS:  # each built from scratch in its own Blender
        if only and mid not in only:
            continue
        work = mm.WORK / "modes" / mid
        work.mkdir(parents=True, exist_ok=True)
        out = mm.ROOT / "resourcepacks" / PACK_OF[mid] / "models3d" if mid in PACK_OF else mm.MODELS3D  # [avl-art]
        job = {"id": mid, "out": str(work), "glb": str(out / f"{mid}.glb"), "tex": TEX.get(mid, 1024), "anims": ANIMATED.get(mid, ["idle"])}
        (work / "job.json").write_text(json.dumps(job))
        mm.blender_glb(["blender", "-b", "--factory-startup", "-P", str(HERE / "mode_models.py"), "--", str(work / "job.json")], mid)


if __name__ == "__main__":
    try:
        import bpy  # noqa: F401  (inside Blender)
        blender_main()
    except ImportError:
        main()
