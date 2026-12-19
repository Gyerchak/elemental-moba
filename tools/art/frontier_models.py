"""[U-695] First-party map pieces and wildlife. Blender CPU, one session for the whole set.

blender -b --factory-startup -noaudio -t 1 --python-exit-code 1 -P tools/art/frontier_models.py -- [id ...]

The world kit works in metres with -Y forward. Shapes are made in each joint's local frame.
Each family has its own painted swatches, shared across a model's parts by a single UV atlas.
"""
from math import cos, sin, pi, tau
from pathlib import Path
import sys
import tempfile

import bpy
import numpy as np
from mathutils import Vector

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import glb_export as glb
import world_kit as kit
from mode_models import pivot

OUT = HERE.parents[1] / "resourcepacks/default/models3d"
# Ink, hide, crest, light, eyes, bone, bronze, team cloth, timber, iron, leaf, red lacquer.
BASE = "211d30 345d70 68b6a7 86ffe4 ffe07b ffe9bb da9241 e5e2d5 784638 495167 52ad67 cf4136"
PAINT = {
    "sea": "205072 35bcb5 48e9df",
    "fire": "822c32 e7521e ff9529",
    "coal": "393040 935045 ff5e1e",
    "sand": "a1502b e69444 ffd35c",
    "dusk": "402253 944bbc e669e8",
    "night": "28294d 4d4791 9083ff",
    "frost": "246594 86c8f2 c0fffb",
    "marsh": "275446 79a043 c7fa4d",
    "sun": "a33d1f f59d35 ffea76",
    "slate": "494156 9b8374 e2b05a",
    "jade": "145052 23957d 55f7ab",
    "sky": "326077 74dac9 b5f3fd",
    "rose": "642342 ca4679 ffa1a0",
}
INK, HIDE, CREST, LIGHT, EYE, BONE, GOLD, TEAM, WOOD, IRON, LEAF, RED = range(12)
SIDES = (-1, 1)


def radial(r, a, z):
    return r * cos(a), r * sin(a), z


def angles(n):
    return (i * tau / n for i in range(n))


def atlas(paint, path):
    # A small hand-selected gradient for each surface, flecks and a brighter upper rim.
    palette = BASE.split()
    palette[1:4] = PAINT[paint].split()
    image = bpy.data.images.new("pigments", 128, 96)
    pixels = np.ones((96, 128, 4), dtype=np.float32)
    y, x = np.indices((32, 32))
    noise = np.random.default_rng(695).uniform(-.024, .024, x.shape)
    shade = .71 + .33 * y / 31 + .03 * np.cos(.55 * x + .21 * y) + noise
    for i, code in enumerate(palette):
        v, u = (i // 4) * 32, (i % 4) * 32
        rgb = np.array(list(bytes.fromhex(code))) / 255
        pixels[v:v+32, u:u+32, :3] = np.minimum(rgb * shade[..., None], 1)
    image.pixels.foreach_set(pixels.ravel())
    image.filepath_raw = str(path)
    image.file_format = "PNG"
    image.save()
    return glb.texture_material("pigments", image)


class Model:
    def __init__(self, paint, size):
        self.paint, self.size = paint, size
        self.root = kit.root()
        self.joints, self.parts = {}, []
        self.parent = self.root
        self.flying = False

    def joint(self, name, at, parent=None):
        self.parent = pivot(name, self.joints[parent] if parent else self.root, at)
        self.joints[name] = self.parent

    def use(self, name):
        self.parent = self.joints[name] if name else self.root

    def part(self, ob, color):
        ob.parent = self.parent
        self.parts.append((ob, color))

    def oval(self, loc, scale, color, tilt=(0, 0, 0), fine=False):
        ob = kit.ball("scale", 1, loc, None, sub=2 if fine else 1, scale=scale)
        ob.rotation_euler = tilt
        self.part(ob, color)

    def post(self, loc, radii, h, color, n=10):
        self.part(kit.cyl("column", *radii, h, loc, None, v=n, bevel=0), color)

    def box(self, loc, size, color, tilt=(0, 0, 0)):
        self.part(kit.box("beam", size, loc, None, bevel=0, rot=tilt), color)

    def ring(self, loc, r, width, color, upright=False, n=16):
        ob = kit.ring("band", r, width, loc, None, seg=n, tube=5)
        if upright:
            ob.rotation_euler.x = pi / 2
        self.part(ob, color)

    def line(self, pts, radii, color, n=6):
        self.part(kit.tube("limb", pts, radii, None, v=n), color)

    def barb(self, a, b, r, color):
        self.line([a, b], [r, .008], color, 5)

    def stone(self, loc, r, h, color):
        x, y, z = loc
        self.post((x, y, z-h*.45), (.01, r), .45*h, color, 6)
        self.post(loc, (r, .01), .55*h, color, 6)

    def mesh(self, path):
        # Merge rigid parts directly. Pack the two horizontal dimensions into U and
        # height into V. Every vertex stays inside its patch even at reduced resolution.
        bpy.context.view_layer.update()
        points, faces, coords, team, glow, groups = [], [], [], [], [], {}
        for ob, color in self.parts:
            first = len(points)
            vertices = [ob.matrix_world @ v.co for v in ob.data.vertices]
            points.extend(vertices)
            groups.setdefault(ob.parent.name, []).extend(range(first, len(points)))
            faces.extend(tuple(first + i for i in f.vertices) for f in ob.data.polygons)
            uv = np.array([(p.x + .57*p.y, p.z) for p in vertices])
            uv = (uv - uv.min(0)) / np.maximum(.001, np.ptp(uv, 0))
            coords.extend(((uv * .76 + .12) + (color % 4, color // 4)) / (4, 3))
            team.extend([float(color == TEAM)] * len(vertices))
            glow.extend([{EYE: .6, LIGHT: .36}.get(color, 0.)] * len(vertices))
        p = np.array(points)
        center = (p.max(0) + p.min(0)) / 2
        center[2] = min(0., p[:, 2].min())
        p = (p - center) * self.size
        for e in self.joints.values():
            if e.parent == self.root:
                e.location -= Vector(center)
            e.location *= self.size
        data = bpy.data.meshes.new("body")
        data.from_pydata(p.tolist(), [], faces)
        data.update()
        layer = data.uv_layers.new(name="atlas")
        for loop in data.loops:
            layer.data[loop.index].uv = coords[loop.vertex_index]
        for attr, values in (("_TEAM", team), ("_GLOW", glow)):
            data.attributes.new(attr, "FLOAT", "POINT").data.foreach_set("value", np.array(values, np.float32))
        data.materials.append(atlas(self.paint, path))
        ob = bpy.data.objects.new("body", data)
        bpy.context.scene.collection.objects.link(ob)
        if self.joints:
            for name, ids in groups.items():
                ob.vertex_groups.new(name=name).add(ids, 1., "REPLACE")
        bpy.context.view_layer.update()
        return ob

    def actions(self):
        # Leg pairs oppose each other, knees flex in the air. Wing tips trail the
        # shoulder. Strike on frame 10/24. Death is held at the end, never reset.
        rest = {name: j.location.copy() for name, j in self.joints.items()}
        dying = 0

        def pose(anim, k, n):
            nonlocal dying
            if anim == "death":
                k, dying = dying, dying + 1
            phase = tau*k/n
            step = 1 if anim == "walk" else 0
            hit = max(0, 1-abs(k-10)/5)**2 if anim == "attack" else 0
            rise = sin(pi*k/n)**2 if anim == "cast" else 0
            fall = min(1., (k/n*1.35)**2) if anim == "death" else 0
            wave = sin(phase)
            for name, j in self.joints.items():
                j.location = rest[name]
                j.rotation_euler = (0, 0, 0)
                if name == "body":
                    j.location.y -= self.size * .26*hit
                    j.location.z += self.size * ((.08 if self.flying else .024)*wave + .05*step*abs(wave) + .09*rise)
                    j.location.z -= rest[name].z * .65*fall
                    j.rotation_euler.x = .18*rise - .25*hit - .4*fall
                    j.rotation_euler.y = .8*fall + .04*wave*step
                elif name == "head":
                    j.rotation_euler = (.04*wave - .26*hit + .27*rise, 0, .13*cos(phase))
                elif name.startswith("tail"):
                    j.rotation_euler.z = .27*sin(phase - int(name[-1])*.7)
                    j.rotation_euler.x = .12*wave + .62*hit
                else:
                    side = 1 if "L" in name else -1
                    if name.startswith("wing"):
                        j.rotation_euler.y = side*(.35*sin(phase*(1+step)) - .5*rise + .55*hit + .85*fall)
                    elif name.startswith("arm"):
                        j.rotation_euler.x = -.3*step*side*wave - 1.1*hit - .8*rise - .05*wave
                        j.rotation_euler.y = -side*.27*rise
                    elif name.startswith(("leg", "knee")):
                        stride = step * side * (-1)**int(name[-1])
                        j.rotation_euler.x = .5*wave*stride if name.startswith("leg") else -.65*max(0, cos(phase)*stride)
                    elif name == "halo":
                        j.rotation_euler.z = .32*wave
                        j.location.z += self.size * (.08*wave + .3*rise)
                    elif name == "jaw":
                        j.rotation_euler.x = -.08*(1+wave) - .55*(hit + rise)
        return {a: (24, t, pose) for a, t in (("idle", 2), ("walk", 1), ("attack", 1), ("cast", 1), ("death", 1))}


def side_name(s):
    return "L" if s > 0 else "R"


def save(name, m, path):
    body = m.mesh(path)
    rig = glb.rig(body, m.joints, m.actions()) if m.joints else None
    glb.export(str(OUT / (name + ".glb")), body, rig)


def petals(m, z, radius, length, count, color, tilt=.34, phase=0):
    for a in angles(count):
        m.oval(radial(radius, a+phase, z), (length, .13, .065), color, (0, -tilt, a+phase))


def base(m, radius):
    m.post((0, 0, 0), (radius, radius*.86), .21, IRON, 12)
    m.post((0, 0, .21), (radius*.86, radius*.80), .075, GOLD, 12)
    m.post((0, 0, .285), (radius*.80, radius*.79), .05, HIDE, 12)


def monument(m, name):
    if name in ("smite_pot", "smite_vase"):
        tall = name == "smite_vase"
        profile = [(0, .25), (.08, .31), (.4, .45), (.65, .35), (.72, .18), (.94 if tall else .76, .2)]
        for (z, r), (h, t) in zip(profile, profile[1:]):
            m.post((0, 0, z), (r, t), h-z, CREST if z in (0, .4) else HIDE, 12)
        m.ring((0, 0, profile[-1][0]), .21, .044, GOLD)
        m.post((0, 0, profile[-1][0]), (.18, .18), .005, INK)
        if tall:
            for s in SIDES:
                m.line([(.27*s, 0, .66), (.49*s, 0, .83), (.37*s, 0, .94), (.19*s, 0, .85)], [.055]*4, GOLD)
        else:
            for a in angles(10):
                m.oval(radial(.415, a, .49), (.05, .06, .095), BONE)
    elif name in ("smite_crate", "bandit_stash"):
        stash = name == "bandit_stash"
        m.box((0, 0, 0), (.9, .64, .5), WOOD)
        for s in SIDES:
            for k in range(4):
                m.box((0, s*.32, k*.125), (.82, .04, .11), HIDE)
            m.box((s*.35, 0, 0), (.09, .73, .54), IRON)
            for x in SIDES:
                m.oval((x*.35, s*.365, .39), (.03, .025, .03), GOLD)
        if stash:
            m.box((0, 0, .48), (.95, .7, .07), GOLD, (-.52, 0, 0))
            for a in angles(9):
                m.stone(radial(.23, a, .55), .1, .32, EYE if cos(a) > 0 else LIGHT)
            m.box((0, -.355, .25), (.17, .05, .22), GOLD)
            m.oval((0, -.39, .36), (.04, .02, .055), INK)
        else:
            for s in SIDES:
                m.box((0, 0, .52), (.99, .1, .04), CREST, (0, 0, .56*s))
    elif name == "nation_banner":
        base(m, .54)
        m.post((0, 0, .3), (.07, .05), 2.45, WOOD)
        m.stone((0, 0, 2.84), .13, .4, GOLD)
        m.line([(-.74, 0, 2.56), (.74, 0, 2.56)], [.05, .05], GOLD)
        for i in range(-4, 5):
            z = .83 + abs(i)*.095
            m.box((.143*i, -.1*cos(i), z), (.145, .09, 2.52-z), GOLD if abs(i) == 4 else TEAM)
        m.stone((0, -.145, 1.77), .27, .93, GOLD)
        m.stone((0, -.23, 1.77), .2, .61, HIDE)
    elif name == "watchtower_camp":
        base(m, 1.35)
        for a in angles(4):
            m.line([radial(.9, a, .26), radial(.53, a, 2.5)], [.19, .13], WOOD)
            m.line([radial(.82, a, .76), radial(.59, a+pi/2, 2.16)], [.07, .07], GOLD)
        for z, col in ((2.34, TEAM), (2.53, GOLD)):
            m.post((0, 0, z), (1.13, 1.14), .19, col, 8)
        m.post((0, 0, 2.72), (.51, .41), .68, LIGHT, 8)
        for a in angles(8):
            m.post(radial(.54, a, 2.67), (.055, .05), .73, INK, 6)
        m.post((0, 0, 3.34), (1.15, .12), .56, HIDE, 8)
        m.stone((0, 0, 3.98), .14, .48, GOLD)
    elif name == "spirit_lotus_pond":
        base(m, 1.75)
        m.post((0, 0, .32), (1.39, 1.4), .05, CREST, 16)
        m.ring((0, 0, .38), 1.1, .027, LIGHT, n=24)
        petals(m, .46, .51, .56, 9, LEAF, .08)
        petals(m, .65, .38, .48, 9, RED, .6)
        petals(m, .79, .23, .42, 7, BONE, .94, .31)
        m.stone((0, 0, 1.06), .16, .6, EYE)
    elif name == "eye_of_wan_shi_tong":
        base(m, .76)
        for s in SIDES:
            m.line([(0, 0, .28), (.76*s, 0, .97), (.92*s, 0, 1.94)], [.21, .13, .015], CREST)
        m.ring((0, 0, 1.56), .68, .067, GOLD, True)
        m.oval((0, 0, 1.56), (.6, .29, .39), BONE, fine=True)
        for s in SIDES:
            m.oval((0, s*.25, 1.56), (.26, .08, .29), LIGHT)
            m.oval((0, s*.32, 1.56), (.095, .03, .22), INK)
    elif name == "totem_of_the_four_winds":
        base(m, 1.)
        m.post((0, 0, .25), (.31, .48), 1.68, HIDE, 6)
        for i in range(4):
            z = .65 + i*.4
            m.ring((0, 0, z), .41, .05, GOLD)
            a = pi*i/2
            m.line([radial(.33, a, z), radial(1.05, a, z+.1), radial(1.24, a+.38, z+.42)], [.19, .12, .01], CREST)
            m.stone(radial(.92, a, z+.19), .14, .42, LIGHT)
        m.stone((0, 0, 2.23), .39, 1.03, LIGHT)
    elif name == "smite_teleporter":
        base(m, 1.46)
        for i, col in enumerate((GOLD, LIGHT, IRON)):
            m.ring((0, 0, 1.64), 1.05 + .14*i, .066, col, True, 24)
        for a in angles(8):
            m.stone((1.33*cos(a), 0, 1.65 + 1.33*sin(a)), .12, .5, CREST)
        m.stone((0, 0, 1.63), .2, .88, LIGHT)
    elif name == "smite_ritual_site":
        base(m, 1.89)
        for a in angles(6):
            m.post(radial(1.29, a, .3), (.2, .13), .7, WOOD, 6)
            m.stone(radial(1.29, a, 1.07), .15, .5, EYE)
            m.line([radial(1.29, a, .4), radial(1.29, a+2*pi/3, .4)], [.027]*2, LIGHT)
        m.ring((0, 0, .42), .53, .05, GOLD)
        m.stone((0, 0, .97), .31, .81, CREST)
    elif name == "spirit_idol":
        base(m, 1.14)
        for z, r in ((.57, .51), (1.14, .69), (1.76, .82)):
            m.post((0, 0, z-.23), (r*.75, r), .47, HIDE, 5)
            m.ring((0, 0, z+.23), .81*r, .05, GOLD, n=10)
        m.stone((0, 0, 2.35), .45, .96, LIGHT)
        for s in SIDES:
            m.barb((s*.52, 0, 1.71), (s*1.04, .14, 2.66), .2, TEAM)
            m.oval((s*.27, -.59, 1.74), (.13, .075, .085), EYE)
    elif name == "ash_effigy":
        base(m, .54)
        m.post((0, 0, .25), (.23, .16), 1.52, WOOD)
        m.line([(-.92, 0, 1.44), (0, 0, 1.19), (.92, 0, 1.44)], [.07, .16, .07], IRON)
        for s in SIDES:
            m.barb((.79*s, 0, 1.4), (.48*s, .03, .41), .16, RED)
        m.oval((0, 0, 1.67), (.38, .27, .39), INK, fine=True)
        m.stone((0, -.23, 1.62), .19, .49, LIGHT)
        m.barb((0, 0, 1.95), (.15, 0, 2.46), .24, CREST)
    elif name == "rune_fire_charge":
        m.oval((0, 0, .44), (.37, .37, .38), LIGHT, fine=True)
        for a in angles(6):
            m.line([radial(.17, a, .07), radial(.4, a+.25, .48), radial(.21, a+.75, 1.1)], [.08, .13, .01], TEAM)
        m.ring((0, 0, .42), .43, .06, GOLD)
    else:
        raise ValueError(name)


def face(m, kind):
    beak = kind == "bird"
    m.oval((0, 0, 0), (.36, .35, .36), HIDE, fine=True)
    for s in SIDES:
        m.oval((s*.19, -.26, .07), (.145, .099, .12), INK)
        m.oval((s*.19, -.33, .066), (.082, .041, .064), EYE)
        m.oval((s*.21, -.27, .16), (.21, .075, .074), CREST, (0, -.38*s, 0))
        if kind in ("ox", "oni", "ram"):
            m.line([(s*.22, 0, .17), (s*.52, .03, .29), (s*.65, -.05, .6), (s*.55, -.22, .77)],
                   [.16, .12, .07, .008], BONE)
        elif kind == "stag":
            for j in range(3):
                m.barb((s*(.28+.21*j), .04, .36+j*.13), (s*(.21+.23*j), .1, .77+j*.17), .079, BONE)
            m.line([(s*.18, 0, .17), (s*.35, 0, .45), (s*.91, .09, .66)], [.13, .095, .03], GOLD)
        elif kind != "owl":
            m.barb((s*.21, .04, .11), (s*.42, .29, .41), .15, CREST)
    if beak:
        m.line([(0, -.28, 0), (0, -.53, -.06), (0, -.56, -.21)], [.15, .076, .01], GOLD)
    elif kind in ("hound", "dragon", "ox", "stag", "ram"):
        m.oval((0, -.32, -.08), (.234, .31, .155), CREST)
        m.oval((0, -.57, -.033), (.17, .082, .081), INK)
        for s in SIDES:
            m.barb((s*.14, -.45, -.1), (s*.15, -.48, -.29), .047, BONE)
        m.joint("jaw", (0, -.22, -.15), "head")
        m.oval((0, -.16, -.045), (.186, .24, .08), INK)
        m.use("head")
    else:
        m.stone((0, -.34, -.08), .075, .225, GOLD)
        for s in SIDES:
            m.barb((s*.26, -.12, -.15), (s*.15, -.24, -.44), .116, BONE if kind == "oni" else CREST)


def legs(m, rows, hoof=False):
    for i, y in enumerate(rows):
        for s in SIDES:
            tag = side_name(s) + str(i)
            m.joint("leg"+tag, (s*.26, y, -.12), "body")
            knee = (.07*s, .12 if i else -.095, -.41)
            m.line([(0, 0, 0), knee], [.192, .125], HIDE)
            m.oval(knee, (.154, .154, .16), GOLD if hoof else CREST)
            m.joint("knee"+tag, knee, "leg"+tag)
            m.line([(0, 0, 0), (0, -.01, -.36)], [.12, .084], INK)
            m.oval((0, -.054, -.38), (.145, .19, .105), IRON if hoof else HIDE)
            if not hoof:
                for q in SIDES:
                    m.barb((.06*q, -.16, -.4), (.068*q, -.29, -.44), .045, BONE)


def wing(m, s, at, length, plumage=False):
    m.joint("wing"+side_name(s), at, "body")
    tip = length*s
    m.line([(0, 0, 0), (tip*.49, -.21, .56), (tip, .28, .69)], [.151, .099, .012], GOLD if plumage else CREST)
    for i in range(7):
        f = i/7
        a = (tip*f, -.17+.4*f, .64*sin(f*1.7))
        b = (tip*(.4 + .67*f), .99-.48*f, .24 + .48*f)
        m.line([a, tuple((x+y)/2 for x, y in zip(a, b)), b], [.178, .18, .008],
               (CREST if i%2 else BONE) if plumage else (HIDE if i%2 else CREST), 5)
    for i in range(4):
        m.oval((tip*(.22+.12*i), -.06, .3+.11*i), (.113, .17, .06), LIGHT)


def tail(m, hook=False, leaf=False):
    m.joint("tail1", (0, .52, .02), "body")
    m.line([(0, 0, 0), (0, .48, .13), (0, .74, .44)], [.202, .136, .097], HIDE)
    m.joint("tail2", (0, .74, .44), "tail1")
    if hook:
        m.line([(0, 0, 0), (0, -.02, .44), (0, -.28, .68), (0, -.44, .42)], [.125, .135, .12, .01], CREST)
        m.oval((0, -.24, .64), (.16, .17, .17), LIGHT)
    else:
        m.line([(0, 0, 0), (0, .28, .14), (0, .71, .12)], [.12, .09, .009], CREST)
        for s in SIDES:
            m.barb((0, .11, .13), (s*.25, .48, .22), .128, LEAF if leaf else GOLD)


def beast(m, name):
    dragon = name.endswith("drake") or name in ("elder_sun_dragon", "ember_sovereign", "elder_cinder")
    bull = name in ("stone_ox", "ox_spirit_king", "spirit_charger")
    stag = name in ("saber_moose_centaur", "spirit_herald")
    m.joint("body", (0, 0, 1))
    m.oval((0, 0, .02), (.45, .78, .42), HIDE, fine=True)
    m.oval((0, -.33, -.035), (.44, .41, .399), CREST, fine=True)
    m.oval((0, .41, .015), (.436, .44, .4), HIDE, fine=True)
    legs(m, (-.41, .41), bull or stag)
    m.use("body")
    if not bull:
        tail(m, name in ("fire_ferret_manticore", "primal_cinder_beast"), name == "mossback_seedling")
    else:
        m.barb((0, .68, 0), (0, .98, -.49), .087, INK)
    m.use("body")
    long = dragon or stag
    neck = (0, -.84, .64 if long else .27)
    m.line([(0, -.39, .03), (0, -.65, .21), neck], [.36, .31, .219], HIDE, 8)
    for i in range(4):
        y = -.61 + i*.27
        z = .46 if i == 0 else .34
        m.oval((0, y, z), (.35, .22, .14), CREST if i%2 else HIDE, (.3, 0, 0))
        if name in ("stone_drake", "stone_ox", "mossback_seedling", "mire_drake"):
            m.stone((0, y, z+.135), .27, .56 if i == 1 else .36, LEAF if m.paint == "marsh" else IRON)
        if name in ("ember_drake", "elder_cinder", "cinderclaw_pup", "primal_cinder_beast"):
            m.barb((0, y, z), (0, y+.27, z+.62-.09*i), .15, LIGHT)
    if name == "mossback_seedling":
        petals(m, .66, .22, .3, 5, LEAF, .4)
        m.stone((0, 0, .81), .13, .39, EYE)
    if name == "saber_moose_centaur":
        m.oval((0, -.52, .49), (.39, .29, .49), IRON)
        arms(m, .54, -.53, "spear")
    if name == "chimera_of_three_nations":
        for s in SIDES:
            m.use("body")
            m.line([(0, -.23, .12), (.52*s, -.38, .36), (.65*s, -.64, .48)], [.24, .22, .18], HIDE)
            m.oval((.65*s, -.66, .5), (.27, .3, .25), LEAF if s < 0 else RED)
            m.barb((.65*s, -.61, .65), (.86*s, -.36, 1.08), .12, BONE)
            m.barb((.65*s, -.79, .46), (.65*s, -1.16, .45), .15, GOLD)
            m.oval((.77*s, -.87, .55), (.08, .055, .061), EYE)
    if bull:
        for i in range(3):
            m.box((0, -.27+i*.27, .3), (1.01, .24, .18), TEAM if name == "stone_ox" else GOLD)
        if name == "ox_spirit_king":
            m.ring((0, .08, .71), .53, .052, EYE, True)
        if name == "spirit_charger":
            m.stone((0, -.21, .74), .35, .98, LIGHT)
    if dragon or name in ("fire_ferret_manticore", "gale_hatchling"):
        for s in SIDES:
            wing(m, s, (s*.25, -.25, .26), 1.52 if dragon else .83, name in ("gale_drake", "elder_sun_dragon", "gale_hatchling"))
    m.joint("head", neck, "body")
    face(m, "dragon" if dragon else "ox" if bull else "stag" if stag else "hound")
    if name == "saber_moose_centaur":
        for s in SIDES:
            m.barb((s*.16, -.44, -.09), (s*.18, -.56, -.53), .076, BONE)
    if name in ("storm_drake", "ember_sovereign", "elder_sun_dragon"):
        m.ring((0, .17, .29), .51, .042, LIGHT, True)
        for i in range(7):
            a = i*pi/6
            m.barb((.45*cos(a), .16, .29+.45*sin(a)), (.73*cos(a), .16, .29+.73*sin(a)), .072, GOLD)
    if name in ("tide_drake", "gale_drake", "mire_drake", "elder_cinder", "primal_cinder_beast"):
        for s in SIDES:
            for i in range(3):
                m.barb((.21*s, -.08, .14-.09*i), ((.58+.07*i)*s, .29, .53-.26*i), .136, LIGHT if i%2 else CREST)
    if name in ("stone_drake", "primal_cinder_beast"):
        m.stone((0, -.08, .48), .27, .61, IRON)
    if name == "storm_drake":
        for s in SIDES:
            m.line([(.19*s, 0, .25), (.29*s, .14, .74), (.14*s, .23, .63), (.3*s, .42, 1.05)], [.112, .076, .071, .008], EYE)


def arms(m, z, y, tool):
    for s in SIDES:
        m.joint("arm"+side_name(s), (s*.41, y, z), "body")
        large = tool == "fist"
        w = .28 if large else .17
        m.oval((s*.115, 0, 0), (w*1.16, w*1.24, w), CREST, fine=True)
        m.line([(0, 0, 0), (.23*s, 0, -.38), (.27*s, -.31, -.61)], [w*.75, w*.64, w*.78], HIDE)
        m.oval((s*.27, -.32, -.61), (w*1.08, w*1.17, w*1.1), IRON if large else HIDE)
        m.ring((s*.26, -.28, -.52), w, .033, GOLD, n=10)
        if large:
            for i in range(-1, 2):
                m.oval((s*.27+i*.126, -.55, -.61), (.081, .085, .139), LIGHT)
            m.barb((s*.12, 0, .1), (s*.4, .11, .45), .131, BONE)
        elif tool == "claws":
            for i in range(-1, 2):
                m.barb((s*.27+i*.082, -.39, -.65), (s*.27+i*.132, -.58, -.89), .052, BONE)
        elif s > 0 and tool in ("spear", "axe", "staff"):
            m.line([(.27, -.35, -1.04), (.27, -.35, .55)], [.051, .043], WOOD)
            m.stone((.27, -.35, .63), .102, .66, BONE if tool == "spear" else LIGHT)
            if tool == "axe":
                for x in SIDES:
                    m.line([(.27, -.35, .46), (.27+x*.36, -.35, .45)], [.119, .23], IRON)
                    m.barb((.27+x*.35, -.35, .54), (.27+x*.37, -.35, .12), .155, BONE)
            elif tool == "staff":
                m.ring((.27, -.35, .65), .24, .04, GOLD, True)
        elif tool in ("staff", "moon"):
            m.stone((s*.27, -.49, -.41), .122, .426, LIGHT)


def sentinel(m, name):
    giant = name in ("ancient_colossus", "magma_colossus", "awakened_colossus", "siege_golem") or name.startswith("smite_titan")
    m.flying = name in ("flame_seer", "moon_spirit_queen", "wight", "wind_harpy", "elder_wind_harpy")
    m.joint("body", (0, 0, 1.18 if m.flying else 1))
    m.post((0, 0, -.28), (.26, .48), .74, HIDE, 8)
    m.oval((0, 0, .4), (.53, .34, .27), HIDE, fine=True)
    for i in range(3):
        m.post((0, 0, -.15+i*.16), (.36+i*.04, .33+i*.04), .092, CREST if i else GOLD, 8)
    m.stone((0, -.377, .32), .173, .54, LIGHT)
    if giant:
        tool = "fist"
        for s in SIDES:
            for j in range(3):
                m.barb((.14*s, .17, .3), (s*(.33+.14*j), .39, 1.18-j*.18), .144, CREST if j != 1 else GOLD)
    elif name in ("tree_dryad", "pond_satyr_spirit", "flame_seer"):
        tool = "staff"
    elif name in ("ashen_oni", "bandit_brute"):
        tool = "axe"
    else:
        tool = "moon" if name == "moon_spirit_queen" else "claws"

    if m.flying:
        for i, a in enumerate(angles(9)):
            m.line([radial(.25, a, -.09), radial(.39, a+.33, -.54), radial(.28, a+.85, -1+i%2*.22)],
                   [.114, .14, .01], CREST if i%2 else HIDE)
    else:
        legs(m, (0,), giant or name == "pond_satyr_spirit")
    arms(m, .42, 0, tool)
    if "harpy" in name:
        for s in SIDES:
            wing(m, s, (.29*s, .25, .48), 1.48 if name.startswith("elder") else 1.17, True)
    m.use("body")
    if name.startswith("smite_titan"):
        for s in SIDES:
            m.box((.49*s, 0, .49), (.42, .62, .16), TEAM, (0, -.22*s, 0))
            m.box((.28*s, 0, -.59), (.25, .5, .47), TEAM, (0, -.18*s, 0))
        m.ring((0, .38, .44), .87, .072, GOLD, True)
    if name in ("siege_golem", "bandit_brute"):
        for s in SIDES:
            m.box((s*.25, .29, -.17), (.42, .18, .77), TEAM if giant else RED)
        if giant:
            for s in SIDES:
                m.line([(s*.39, .39, .43), (s*.39, -.59, .66)], [.19, .131], IRON)
                m.oval((s*.39, -.59, .66), (.112, .039, .1), LIGHT)
    if name in ("ancient_colossus", "awakened_colossus"):
        for i in range(3):
            m.ring((0, 0, -.12 + .23*i), .47, .035, LIGHT)
        m.joint("halo", (0, .37, .88), "body")
        for a in angles(6):
            m.stone((.76*cos(a), 0, .66*sin(a)), .12, .48, GOLD if name == "ancient_colossus" else LIGHT)
    if name in ("moon_spirit_queen", "flame_seer"):
        m.joint("halo", (0, .4, .82), "body")
        if name == "moon_spirit_queen":
            for s in SIDES:
                m.line([(0, 0, -.95), (.84*s, 0, -.58), (1.03*s, 0, .21), (.66*s, 0, .86)],
                       [.24, .176, .11, .008], BONE)
            m.oval((0, 0, .82), (.29, .084, .29), LIGHT, fine=True)
        else:
            m.ring((0, 0, .09), .76, .073, LIGHT, True)
            for a in angles(8):
                m.barb((.64*cos(a), 0, .09+.64*sin(a)), (.98*cos(a), 0, .09+.98*sin(a)), .1, GOLD)
    m.joint("head", (0, -.05, .8), "body")
    if name in ("ancient_colossus", "magma_colossus", "awakened_colossus", "siege_golem"):
        m.oval((0, 0, .04), (.35, .33, .39), IRON, fine=True)
        m.oval((0, -.285, 0), (.32, .109, .125), INK)
        m.stone((0, -.369, .04), .113, .251, EYE)
        if name == "magma_colossus":
            for a in angles(5):
                m.barb(radial(.16, a, .19), radial(.25, a, .66+.16*sin(a)), .114, LIGHT)
        else:
            m.post((0, 0, .22), (.37, .31), .135, CREST, 7)
    else:
        face(m, "bird" if "harpy" in name else "ram" if name == "pond_satyr_spirit" else
             "oni" if name in ("ashen_oni", "cinder_imp") else "owl")
    if name in ("tree_dryad", "elder_wind_harpy", "moon_spirit_queen") or name.startswith("smite_titan"):
        for j in range(-2, 3):
            m.barb((j*.097, .02, .21), (j*.254, .09, .79-abs(j)*.11), .111, LEAF if name == "tree_dryad" else GOLD)
    if name == "tree_dryad":
        petals(m, .65, .25, .28, 7, LEAF)
        m.stone((0, 0, .82), .136, .4, RED)
    if name in ("bandit_brute", "flame_seer", "wight"):
        m.oval((0, -.26, -.114), (.302, .176, .19), RED if name == "bandit_brute" else INK)
        m.post((0, 0, .21), (.49, .15), .22 if name != "wight" else .51, HIDE, 8)
    if name == "cinder_imp":
        m.barb((0, 0, .16), (0, .39, .76), .223, LIGHT)
        tail(m, hook=True)


def phoenix(m, name):
    base(m, 1.48)
    m.post((0, 0, .3), (.85, .42), .63, HIDE)
    m.post((0, 0, .91), (.46, .97), .31, TEAM)
    m.ring((0, 0, 1.2), .97, .056, GOLD)
    m.joint("body", (0, 0, 1.73))
    m.oval((0, 0, 0), (.43, .48, .63), CREST, fine=True)
    m.stone((0, -.46, 0), .163, .5, LIGHT)
    for a in angles(9):
        m.barb(radial(.67, a, -.53), radial(.96, a, .23+.19*sin(3*a)), .197, LIGHT)
    for s in SIDES:
        wing(m, s, (s*.26, .02, .16), 1.53, True)
    m.joint("head", (0, -.28, .51), "body")
    face(m, "bird")
    for s in (-1, 0, 1):
        m.barb((s*.127, .04, .17), (.36*s, .44, .87-.18*abs(s)), .133, TEAM if s else EYE)


def shell(m, name):
    crab = name == "river_crab"
    scorpion = name.endswith("scorpion")
    spider = name in ("web_mother", "shade_mite", "void_lurker")
    m.joint("body", (0, 0, .54))
    m.oval((0, 0, 0), (.67 if crab else .42, .53, .34), HIDE, fine=True)
    if spider:
        m.oval((0, .49, .21), (.51, .65, .49), INK, fine=True)
        for i in range(-1, 2):
            m.stone((.24*i, .53, .665-.108*abs(i)), .13, .177, LIGHT)
    else:
        for i in range(4):
            m.oval((0, -.26+i*.18, .16), (.68 if crab else .39, .142, .219-.014*i), CREST if i%2 else IRON)
    if scorpion:
        tail(m, hook=True)
    for s in SIDES:
        if name == "dune_scorpion":
            for i in range(3):
                m.barb((s*.19, i*.18, .24), (s*.41, .32+i*.18, .76-i*.117), .128, GOLD)
        if name == "web_mother":
            for i in range(3):
                m.barb((s*.29, .41+i*.14, .45), (s*.56, .61+i*.12, .95-i*.18), .106, CREST)
        if name == "void_lurker" and s > 0:
            m.ring((0, .71, .58), .44, .054, LIGHT, True)
        if crab or scorpion:
            m.joint("arm"+side_name(s), (s*.34, -.21, 0), "body")
            m.line([(0, 0, 0), (s*.38, -.2, .07), (s*.39, -.54, .12)], [.117, .144, .125], HIDE)
            m.oval((s*.37, -.57, .12), (.234, .269, .221), CREST, fine=True)
            for x in SIDES:
                m.line([(s*.37+x*.108, -.68, .14), (s*.37+x*.178, -.89, .14), (s*.37+x*.071, -1.05, .14)],
                       [.112, .091, .009], GOLD if scorpion else BONE)
        count = 4 if spider else 3
        for i in range(count):
            tag = side_name(s)+str(i)
            spread = (i - (count-1)/2) * .31
            m.joint("leg"+tag, (s*.29, spread*.59, -.04), "body")
            knee = (.54*s, spread, .02 if crab else .36)
            m.line([(0, 0, 0), knee], [.107, .086], HIDE)
            m.oval(knee, (.11, .13, .115), GOLD if i%2 else CREST)
            m.joint("knee"+tag, knee, "leg"+tag)
            m.line([(0, 0, 0), (.24*s, spread*.55, -.51-knee[2])], [.091, .018], INK)
        m.use("body")
    m.joint("head", (0, -.43, .035), "body")
    m.oval((0, 0, 0), (.29, .24, .24), HIDE)
    for s in SIDES:
        m.barb((.12*s, -.128, -.08), (.06*s, -.33, -.238), .064, BONE)
        if crab:
            m.line([(.14*s, -.08, .08), (.25*s, -.14, .39)], [.073, .045], HIDE)
            m.oval((.25*s, -.14, .41), (.11, .11, .12), EYE)
        else:
            for i in range(3 if spider else 1):
                m.oval(((.085+i*.08)*s, -.209+i*.053, .067+i*.036), (.053, .069, .07), LIGHT if i else EYE)


def abyss(m, name):
    # Slit-mawed spirits with a hovering crown or a segmented, burrowing body.
    grub = name == "gloom_grub"
    m.flying = not grub
    m.joint("body", (0, 0, .37 if grub else 1.21))
    m.oval((0, .09, 0), (.47, .51, .43), HIDE, fine=True)
    if grub:
        for i in range(4):
            m.oval((0, i*.21, -.05), (.41-.035*i, .27, .33), CREST if i%2 else HIDE, fine=True)
            for s in SIDES:
                m.barb((s*.23, i*.21, -.18), (s*.43, i*.21, -.36), .087, INK)
    else:
        for i, a in enumerate(angles(9)):
            m.line([radial(.26, a, .01), radial(.53, a+.33, -.58), radial(.41, a+1, -.99+.19*cos(a*3))],
                   [.14, .084, .01], CREST if i%3 else LIGHT)
        arms(m, .015, -.07, "claws")
        m.use("body")
    if name == "thorned_spirit":
        for a in angles(10):
            m.line([radial(.27, a, .17), radial(.91, a, .48), radial(1.13, a, 1.15)], [.14, .1, .011], LEAF)
    if name == "great_gloom":
        m.joint("halo", (0, .19, .45), "body")
        for a in angles(9):
            m.stone((1.02*cos(a), .15, .95*sin(a)), .139, .53, LIGHT)
        for s in SIDES:
            m.line([(.29*s, 0, .21), (.63*s, 0, .69), (.29*s, 0, 1.32)], [.176, .115, .016], GOLD)
    m.joint("head", (0, -.37, .1 if grub else .29), "body")
    m.oval((0, 0, 0), (.52, .43, .5), INK, fine=True)
    for a in angles(10):
        top = sin(a)
        m.barb((.47*cos(a), -.24, .46*top), (.24*cos(a), -.47, .23*top), .103, BONE)
        if name == "ravaging_spirit":
            m.barb((.42*cos(a), -.18, .42*top), (.87*cos(a), .15, .87*top), .13, CREST)
    m.oval((0, -.425, 0), (.142, .067, .209), LIGHT)
    if name == "hungering_spirit":
        for s in SIDES:
            m.line([(.4*s, -.14, 0), (.67*s, -.39, -.24), (.4*s, -.75, -.58)], [.158, .098, .017], GOLD)


# Map slug, palette and uniform scale. All variants keep the same bind pose for their family.
CATALOG = {
    monument: {
        "smite_pot": ("sand", .78), "smite_vase": ("sea", 1.), "smite_crate": ("sand", .92),
        "bandit_stash": ("rose", 1.), "smite_teleporter": ("sea", 1.), "smite_ritual_site": ("dusk", 1.),
        "nation_banner": ("fire", 1.), "spirit_lotus_pond": ("sea", .91), "watchtower_camp": ("jade", 1.),
        "eye_of_wan_shi_tong": ("sky", .86), "spirit_idol": ("dusk", .9), "totem_of_the_four_winds": ("sky", .95),
        "ash_effigy": ("coal", .87), "rune_fire_charge": ("fire", .84),
    },
    phoenix: {"smite_phoenix": ("sun", 1.), "smite_phoenix_earth": ("jade", 1.), "smite_phoenix_fire": ("fire", 1.)},
    beast: {
        "ember_drake": ("fire", 1.), "tide_drake": ("sea", .97), "gale_drake": ("sky", .96),
        "stone_drake": ("slate", 1.04), "storm_drake": ("night", 1.), "mire_drake": ("marsh", 1.),
        "elder_sun_dragon": ("sun", 1.27), "ember_sovereign": ("fire", 1.13), "elder_cinder": ("coal", .87),
        "stone_ox": ("slate", .86), "ox_spirit_king": ("sun", 1.19), "spirit_charger": ("dusk", 1.06),
        "spirit_herald": ("night", 1.13), "primal_cinder_beast": ("coal", 1.12),
        "fire_ferret_manticore": ("fire", .81), "chimera_of_three_nations": ("sky", .87), "saber_moose_centaur": ("sand", .83),
        "gale_hatchling": ("sky", .52), "mossback_seedling": ("marsh", .52), "cinderclaw_pup": ("fire", .5),
    },
    sentinel: {
        "ancient_colossus": ("jade", 1.52), "magma_colossus": ("fire", 1.42), "awakened_colossus": ("coal", 1.5),
        "smite_titan": ("slate", 3.26), "smite_titan_fire": ("fire", 3.26), "smite_titan_earth": ("jade", 3.26),
        "siege_golem": ("slate", .92), "ashen_oni": ("coal", 1.07), "bandit_brute": ("sand", .96),
        "pond_satyr_spirit": ("sea", .9), "tree_dryad": ("marsh", .92), "flame_seer": ("fire", .96),
        "moon_spirit_queen": ("frost", 1.12), "wind_harpy": ("sky", .72), "elder_wind_harpy": ("sea", .87),
        "cinder_imp": ("fire", .6), "wight": ("night", .93),
    },
    shell: {
        "river_crab": ("fire", .84), "sand_scorpion": ("sand", .82), "dune_scorpion": ("slate", .93),
        "void_lurker": ("night", .8), "shade_mite": ("dusk", .49), "web_mother": ("rose", 1.32),
    },
    abyss: {
        "great_gloom": ("night", 1.19), "gloom_grub": ("dusk", .86), "hungering_spirit": ("dusk", 1.15),
        "ravaging_spirit": ("rose", 1.2), "thorned_spirit": ("marsh", 1.12),
    },
}


if __name__ == "__main__":
    selected = set(sys.argv[sys.argv.index("--")+1:]) if "--" in sys.argv else set()
    unknown = selected.difference(*(set(group) for group in CATALOG.values()))
    if unknown:
        raise ValueError(unknown)
    with tempfile.TemporaryDirectory() as work:
        for build, group in CATALOG.items():
            for slug, (palette, scale) in group.items():
                if selected and slug not in selected:
                    continue
                glb.scene()
                model = Model(palette, scale)
                build(model, slug)
                save(slug, model, Path(work) / (slug+".png"))
