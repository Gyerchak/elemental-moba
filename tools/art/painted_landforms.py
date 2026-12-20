"""[U-773] Painted groves and ridges. Inside Blender with Pillow and numpy, CPU only.

    ALSOFT_DRIVERS=null blender -b --factory-startup -noaudio -t 1 --python-exit-code 1 -P tools/art/painted_landforms.py

Append -- <output directory> [model IDs] for a preview. Each mesh has one atlas and one draw.
Blender's Z up becomes glTF Y up in the project's exporter. Coordinates are in metres.
"""
from math import cos, sin, tau, hypot
from pathlib import Path
import random
import sys
import tempfile

import bpy
import numpy as np
from mathutils import Vector
from PIL import Image, ImageDraw

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import foliage
import glb_export

TREES = ("tree", "tree_1", "tree_2")
# Ink, deep washes, midtone, warm light and sparse gilded tips, sRGB.
PALETTES = [
    ("173a3e", "245348", "347459", "579459", "86a767", "b6c66e", "dfcd79"),
    ("293f38", "3e603f", "5a7b42", "8e9444", "b2a34e", "d6a64c", "eda557"),
    ("14353d", "1f504c", "286558", "427e67", "659876", "8ca66d", "bac784"),
]
TILE = 384


def rgb(code):
    return tuple(bytes.fromhex(code))


def wash(palette, value):
    v = min(len(palette) - 1.001, max(0, value))
    i = int(v)
    return tuple(round(a + (b-a)*(v-i)) for a, b in zip(palette[i], palette[i+1]))


def grain(image, seed, amount):
    rng = np.random.default_rng(seed)
    w, h = image.size
    noise = np.zeros((h, w), np.float32)
    for n, weight in [(12, 1.3), (37, .9), (130, .65), (w, .5)]:
        layer = Image.fromarray(rng.standard_normal((n, n)).astype(np.float32))
        noise += np.asarray(layer.resize((w, h), Image.Resampling.BICUBIC)) * weight
    pixels = np.array(image)
    pixels[:, :, :3] = np.clip(pixels[:, :, :3].astype(float) + noise[:, :, None]*amount, 0, 255)
    return Image.fromarray(pixels)


def stroke(pen, x, y, angle, length, width, colour):
    # A tapered, slightly swept brush mark.
    c, s = cos(angle), sin(angle)
    pen.polygon([(x+c*u*length-s*v*width, y+s*u*length+c*v*width)
                 for u, v in ((-.45, 0), (-.18, -.56), (.17, -.41), (.67, .14), (.28, .29), (-.2, .45))], colour)


def leaves(kind, variant):
    seed = 6203 + kind*17 + variant
    rng = random.Random(seed)
    p = list(map(rgb, PALETTES[kind]))
    im = Image.new("RGBA", (TILE, TILE), p[1]+(0,))
    pen = ImageDraw.Draw(im)
    n = TILE/2
    # Shingle the washes from the rim inwards. Leave little islands of sky between the tips.
    groups = []
    for layer, count in enumerate([16, 13, 10, 6, 2]):
        for i in range(count):
            angle = tau*(i+rng.uniform(-.26, .26))/count + layer*1.7
            r = [129, 99, 74, 42, 16][layer] + rng.uniform(-12, 8)
            x, y = n+r*cos(angle), n+r*sin(angle)
            value = .87 + layer*.66 + [0, -.26, .36][variant] + rng.uniform(-.64, .48)
            groups.append((x, y, angle, value))
            pen.ellipse((x-25, y-24, x+25, y+24), wash(p, value-.48))
    for x, y, a, value in groups:
        tilt = a + rng.uniform(-.9, .9) + (0 if kind == 2 else 1.04)
        for i in range(29):
            length = rng.uniform(17, 47)
            width = length*rng.uniform(.09, .18) if kind == 2 else length*rng.uniform(.28, .56)
            d = tilt + rng.uniform(-1.3, 1.3)
            dist = rng.uniform(7, 23) * (1-i/39)
            u, v = x+cos(d)*dist, y+sin(d)*dist
            tint = value + rng.uniform(-.45, .55) + i*.027
            stroke(pen, u, v, d, length, width, wash(p, tint))
            if i % 4 == 2:
                stroke(pen, u, v-2, d-.08, length*.73, width*.38, wash(p, tint+.84))
        if rng.random() < .32:
            for i in range(4):
                stroke(pen, x+5*i, y+rng.uniform(-6, 6), a+.6*i, 11, 5, wash(p, value+2.55))
    return grain(im, seed, 2.4)


def reed_tuft(variant):
    # Bending blades with a ridge catching the light along one edge.
    rng = random.Random(37+variant)
    p = list(map(rgb, ("133a39", "205342", "3a714a", "628d4a", "94aa53", "c6be65", "ecc478")))
    im = Image.new("RGBA", (TILE, TILE), p[2]+(0,))
    pen = ImageDraw.Draw(im)
    for blade in range(17):
        root = TILE*.5+rng.uniform(-42, 42)
        spread = rng.uniform(-152, 152)
        h = rng.uniform(212, 351)-abs(spread)*.27-blade*3
        width = rng.uniform(7, 17)
        tint = variant*.22+rng.uniform(-.31, .75)
        last = None
        for step in range(25):
            t = step/24
            x = root+spread*t**1.67
            y = TILE*1.025-t*h+abs(spread)*.27*t**4
            w = width*(1-t*t)
            edge = [(x-w, y), (x+w*.06, y), (x+w, y)]
            if last:
                pen.polygon([last[0], edge[0], edge[1], last[1]], wash(p, tint+4.25*t))
                pen.polygon([last[1], edge[1], edge[2], last[2]], wash(p, tint+3.4*t-.33))
                pen.line([last[1], edge[1]], wash(p, tint+4.71*t+.49), 2)
            last = edge
    return grain(im, 337+variant, 2.4)


def bush():
    # Keep the established footprint of the long-grass cover cell.
    mesh, _ = foliage.grass_patch(13)
    for i in range(len(mesh.mat)):
        mesh.mat[i] = 0
        mesh.uv[4*i:4*i+4] = [uv(i%4, u, v) for u, v in ((0, 1), (1, 1), (1, 0), (0, 0))]
    return mesh


def bark(charred):
    rng = random.Random(487)
    palette = list(map(rgb, ("211f28", "302d32", "52463d", "827062") if charred else
                       ("35262b", "4b3331", "674538", "906045", "b78a5c", "85844c")))
    im = Image.new("RGBA", (TILE, TILE), palette[1])
    pen = ImageDraw.Draw(im)
    for i in range(92):
        x, y = rng.uniform(0, TILE), rng.uniform(-120, TILE)
        length = rng.uniform(50, 350)
        w = rng.uniform(2, 12)
        seq = [(x+6*sin(.026*(y+j*length/8)+x*.07)+rng.uniform(-1, 1), y+j*length/8) for j in range(9)]
        pen.polygon(seq + [(u+w, v) for u, v in seq[::-1]], wash(palette, rng.uniform(.25, 2.6)))
        pen.line(seq, wash(palette, rng.uniform(1, 3.8)), width=rng.randint(1, 3))
    for _ in range(130):
        stroke(pen, rng.uniform(0, TILE), rng.uniform(0, TILE), 1.66, rng.uniform(7, 46), 4, rng.choice(palette[:4]))
    return grain(im, 487, 3)


def stone(kind, variant):
    seed = 817 + 63*kind + variant
    rng = random.Random(seed)
    p = list(map(rgb, ("2c3440", "434f57", "656e73", "838583", "a49d8a", "c4b998", "e0cba6")))
    green = list(map(rgb, ("253d38", "38564a", "5a7549", "8b9549", "b4ae65", "cbc574")))
    cap = variant >= 2
    mid = [2.3, 2.65, 2.22, 2.6][kind] + (.69 if cap else 0)
    im = Image.new("RGBA", (TILE, TILE), wash(p, mid))
    pen = ImageDraw.Draw(im)
    for i in range(64):
        x, y = rng.uniform(-40, TILE+40), rng.uniform(-10, TILE)
        stroke(pen, x, y, rng.uniform(-.35, .3) if cap else rng.uniform(1.34, 1.85),
               rng.uniform(60, 300), rng.uniform(14, 78), wash(p, mid+rng.uniform(-.6, .35)))
    # Fine mineral seams and broken strata. The side UV runs from foot to lip.
    for i in range(19):
        x = rng.uniform(-140, TILE)
        y = rng.uniform(-30, TILE+20)
        n = rng.randint(2, 8)
        line = [(x, y)]
        for _ in range(n):
            line.append((line[-1][0]+rng.uniform(14, 55), line[-1][1]+rng.uniform(-14, 9)))
        pen.line(line, wash(p, mid-rng.uniform(.38, 1.3)), width=rng.randint(1, 4))
        pen.line([(x, y+3) for x, y in line[:3]], wash(p, mid+.64), width=2)
    for i in range(410):
        stroke(pen, rng.uniform(0, TILE), rng.uniform(0, TILE), rng.uniform(-.6, .3),
               rng.uniform(2, 23), rng.uniform(1, 5), wash(p, mid+rng.uniform(-1, .7)))
    # Moss clings to the brow, spilling over the seams in little groups.
    count = [5, 9, 2, 26][kind]
    for _ in range(count):
        x, y = rng.uniform(0, TILE), rng.uniform(0, TILE) if cap else rng.uniform(-8, 35)
        for i in range(38):
            a, b = rng.gauss(x, 20), rng.gauss(y, 17)
            stroke(pen, a, b, rng.uniform(-1, .3), rng.uniform(12, 66), rng.uniform(4, 24),
                   wash(green, (1.45 if cap else .8)+i*.038+rng.uniform(-.48, .39)))
            if i > 24:
                stroke(pen, a, b, -.17, 8, 3, wash(green, 3.88))
    # Traces of pale stone along the upper edge of each bed.
    if not cap:
        for i in range(120):
            stroke(pen, rng.uniform(0, TILE), rng.uniform(2, 13), rng.uniform(-.12, .12),
                   rng.uniform(12, 56), rng.uniform(1, 5), wash(p, mid+rng.uniform(.25, 1.6)))
    return grain(im, seed, 3.5)


def atlas(tiles, name, directory):
    canvas = Image.new("RGBA", (TILE*2, TILE*2))
    for i, tile in enumerate(tiles):
        canvas.paste(tile, (TILE*(i%2), TILE*(i//2)))
    path = directory / (name+".png")
    canvas.save(path)
    return bpy.data.images.load(str(path))


def uv(tile, u, v):
    return ((tile%2 + .024 + u*.952)*.5, 1 - (tile//2 + .024 + v*.952)*.5)


def branch(mesh, points, radii, sides, light=1, blunt=False):
    first = len(mesh.uv)
    mesh.tube(points, radii, sides, light, blunt=blunt)
    mesh.uv[first:] = [uv(0, 4*u, 1-v) for u, v in mesh.uv[first:]]


def leaf_pad(mesh, centre, radii, angle, tilt, tile, light, sides, detailed, rng):
    # Convex sloping crowns. The rim dips, and turns into shadow before the irregular cut edge.
    cx, cy, cz = centre
    rx, ry, rz = radii
    rx *= 1.06
    ry *= 1.06
    def vertex(x, y, z, value):
        pos = (cx + cos(angle)*x*rx - sin(angle)*y*ry, cy + sin(angle)*x*rx + cos(angle)*y*ry,
               cz + z*rz + tilt*x*rx)
        normal = Vector((cos(angle)*x - sin(angle)*y, sin(angle)*x + cos(angle)*y, .65+.52*z)).normalized()
        i = len(mesh.v)
        mesh.v.append(pos)
        return i, uv(tile, .5+.5*x, .5+.5*y), (value*.93, value, value*.96, 1), normal
    def face(*vs):
        indices, coords, colours, normals = zip(*vs)
        mesh.face(indices, coords, 0, colours, normals)
    peak = vertex(.04, -.04, 1, light)
    rings = []
    for r, h, v in ([(.54, .74, .89), (1, -.13, .52)] if detailed else [(1, -.08, .61)]):
        ring = []
        for j in range(sides):
            a = tau*j/sides
            ring.append(vertex(r*cos(a), r*sin(a), h+rng.uniform(-.18, .16), light*v))
        rings.append(ring)
    for j in range(sides):
        face(peak, rings[0][j-1], rings[0][j])
        if detailed:
            face(rings[0][j-1], rings[1][j-1], rings[1][j], rings[0][j])


def crowns(kind):
    # Pad centres and horizontal radii are chosen separately for each silhouette.
    if kind == 0:  # broad zelkova, reaching sideways and up
        return [(-1.19, -.19, 2.42, 1.54, 1.12, .94), (.65, -1.02, 2.13, 1.48, 1.37, 1.04),
                (1.33, .29, 2.88, 1.4, 1.25, 1.15), (-.41, 1.2, 2.65, 1.79, 1.45, 1.13),
                (-.83, -.65, 3.19, 1.48, 1.16, 1.27), (.46, .22, 3.78, 1.73, 1.57, 1.15),
                (-.43, .48, 4.3, 1.28, 1.15, 1.27)]
    if kind == 1:  # narrow golden elm with a split leader
        return [(-.6, .78, 2.25, 1.16, .95, 1.6), (.68, .16, 2.71, 1.17, 1.04, 1.35),
                (-.2, -.8, 3.09, 1.33, 1.05, 1.36), (-.8, .14, 3.74, 1.17, .87, 1.37),
                (.31, .49, 4.2, 1.41, 1.05, 1.38), (.03, -.34, 4.92, 1.07, .96, 1.39)]
    # Pine with offset whorls and a steep summit.
    return [(-.53, .13, 1.16, 2.03, 1.72, 1.13), (.76, -.43, 1.59, 1.79, 1.56, 1.14),
            (-.08, .68, 2.12, 1.88, 1.55, 1.21), (-.55, -.57, 2.78, 1.54, 1.24, 1.2),
            (.25, .02, 3.29, 1.6, 1.38, 1.24), (-.17, .22, 4.01, 1.19, 1.1, 1.27),
            (.09, -.15, 4.73, .84, .74, 1.48)]


def tree(kind, stage):
    mesh = foliage.Mesh()
    rng = random.Random(131 + kind)
    lod, bare, broken = stage == "_lod", stage == "_bare", stage == "_burned"
    h = [4.69, 5.37, 5.21][kind]
    trunk = [(0, 0, 0), (.07, .03, h*.18), (-.13, -.04, h*.43),
             (.15, .12, h*.69), (-.12, .06, h)]
    if kind == 2:
        trunk = [(x*.27, y*.27, z) for x, y, z in trunk]
    if broken:
        top = [1.1, 1.45, 1.26][kind]
        branch(mesh, [trunk[0], (.06, 0, top*.61), (.04, .03, top)], [.32, .21, .17], 7, .82, True)
        for i in range(3):
            a = tau*i/3 + kind
            branch(mesh, [(.27*cos(a), .27*sin(a), .1), (1.32*cos(a), 1.32*sin(a), .08)], [.11, .047], 4)
        return mesh
    if bare:
        top = [3.1, 3.33, 5.07][kind]
        trunk = [(x, y, z*top/h) for x, y, z in trunk]
    if lod:
        branch(mesh, [trunk[0], trunk[2], trunk[4]], [.26, .15, .066], 4)
    else:
        branch(mesh, trunk, [.32, .208, .158, .124, .074], 5, .93, bare)
        for i in range(3):
            a = i*tau/3 + kind
            branch(mesh, [(0, 0, .47), (.49*cos(a), .49*sin(a), .034)], [.163, .032], 3, .76)
    pads = crowns(kind)
    for i, (x, y, z, rx, ry, rz) in enumerate(pads):
        angle = rng.uniform(-.34, .34) + i*2.4
        if not lod and (hypot(x, y) > .64 or bare):
            # Keep each broken limb on the trunk, including after its top has burned away.
            level = (z-.63)*(trunk[-1][2]/h)
            start = Vector((np.interp(level, [q[2] for q in trunk], [q[0] for q in trunk]),
                            np.interp(level, [q[2] for q in trunk], [q[1] for q in trunk]), level))
            if bare and kind == 2:
                distance = 1.32-.107*i
                x, y = distance*cos(angle), distance*sin(angle)
            mid = Vector((x*.65, y*.57, level + (.25 if bare else .37)))
            end = Vector((x, y, level + .69 if bare else z+.37*rz))
            branch(mesh, [start, mid, end], [.119, .073, .027], 3, .89, bare)
            if bare:
                branch(mesh, [mid, mid+Vector((-.38*y, .38*x, .31))], [.053, .012], 3, .78, True)
        if bare:
            continue
        shape_rng = random.Random(421+kind*37+i)
        detailed = i >= len(pads)-2 if lod else i > 0
        leaf_pad(mesh, (x, y, z), (rx, ry, rz), angle, .16*sin(1.7*i+kind),
                 1+i%3, .67+.33*(i+1)/len(pads), 5 if lod else 7, detailed, shape_rng)
    return mesh


def shrub(kind):
    mesh = foliage.Mesh()
    rng = random.Random(139+kind)
    for i in range(4):
        a = i*2.4+kind
        x, y = (.32*cos(a), .32*sin(a)) if i < 3 else (0, 0)
        z = .17+i*.118
        branch(mesh, [(0, 0, 0), (x, y, z+.36)], [.056, .013], 3)
        leaf_pad(mesh, (x, y, z), (.68, .54, .52+i*.096), a, -.25, 1+i%3, .64+.105*i, 6, True, rng)
    # The tilted outer leaves and the stem bases end at the soil plane.
    mesh.v = [(x, y, max(0, z)) for x, y, z in mesh.v]
    return mesh


def ledge(mesh, rng, centre, radii, height, angle, n, tile, profile, tone_rgb):
    # A tilted split column. A shared, uneven contour keeps the beds aligned.
    x, y = centre
    rx, ry = radii
    offset = rng.uniform(-.18, .18)
    rim = []
    for j in range(n):
        a = angle + tau*(j + rng.uniform(-.24, .24))/n
        scale = rng.uniform(.85, 1.15)
        rim.append((cos(a)*scale, sin(a)*scale, rng.uniform(-.068, .038)))
    def face(vertices, coords, values):
        points = [Vector(mesh.v[i]) for i in vertices]
        norm = (points[1]-points[0]).cross(points[-1]-points[0]).normalized()
        colours = [(*(v*c for c in tone_rgb), 1) for v in values]
        mesh.face(vertices, coords, 0, colours, [norm]*len(points))
    rings = []
    for h, s, _ in profile:
        ring = []
        for u, v, delta in rim:
            ring.append(len(mesh.v))
            mesh.v.append((x+rx*(u*s+offset*h), y+ry*(v*s+.08*h), height*max(0, h*(1+delta+.084*u))))
        rings.append(ring)
    for level, (a, b) in enumerate(zip(rings, rings[1:])):
        h, _, light = profile[level]
        h2, _, light2 = profile[level+1]
        for j in range(n):
            u = rng.uniform(.01, .53)
            w = rng.uniform(.25, .44)
            tone = rng.uniform(.76, 1)
            face([a[j-1], a[j], b[j], b[j-1]], [uv(tile, u, 1-h), uv(tile, u+w, 1-h),
                  uv(tile, u+w, 1-h2), uv(tile, u, 1-h2)], [tone*light]*2+[tone*light2]*2)
    centre_id = len(mesh.v)
    mesh.v.append((x+rx*offset, y+ry*.08, height))
    top = rings[-1]
    cap = [uv(tile+2, .5+u*.425, .5+v*.425) for u, v, _ in rim]
    for j in range(n):
        face([centre_id, top[j-1], top[j]], [uv(tile+2, .5, .5), cap[j-1], cap[j]], [.91, 1, 1])


def rock(kind):
    rng = random.Random(511+kind)
    mesh = foliage.Mesh()
    # Broad shoulder, twin peaks, narrow diagonal and mossy steps.
    shelf = [(0, 1, .49), (.36, .86, .68), (.45, .91, .81), (.85, .78, .92), (.97, .58, 1)]
    twin = [(0, 1, .5), (.68, .87, .84), (.79, .69, .66), (.89, .74, .83), (.98, .59, 1)]
    ridge = [(0, 1, .49), (.48, .85, .68), (.72, .66, .88), (.98, .35, 1)]
    steps = [(0, 1, .48), (.56, .91, .81), (.62, .68, .67), (.89, .67, .91), (.98, .58, 1)]
    chips = [(0, 1, .51), (.69, .8, .87), (.99, .6, 1)]
    profile = (shelf, twin, ridge, steps)[kind]
    tint = ((.9, .98, 1), (1, .94, .84), (.82, .91, 1), (.92, 1, .91))[kind]
    specs = [(.53, .57, .51, .38), (.31, .54, .93, .31), (.49, .52, .66, .36), (.45, .48, .68, .4)]
    w, d, second, width = specs[kind]
    ledge(mesh, rng, (-.115, .04), (w, d), 1, kind, 9, 0, profile, tint)
    ledge(mesh, rng, (.25, -.115), (width, .43), second, kind+.61, 7, 1, profile, tint)
    for i in range(4):
        a = i*tau/4 + kind*.4 + .74
        ledge(mesh, rng, (.41*cos(a), .45*sin(a)), (.19, .23), rng.uniform(.23, .6), a, 6, i%2, chips, tint)
    xmin, ymin, _ = np.min(mesh.v, axis=0)
    xmax, ymax, zmax = np.max(mesh.v, axis=0)
    mesh.v = [((x-(xmax+xmin)/2)*1.21/(xmax-xmin), (y-(ymax+ymin)/2)*1.17/(ymax-ymin), z/zmax) for x, y, z in mesh.v]
    return mesh


def main():
    args = sys.argv[sys.argv.index("--")+1:] if "--" in sys.argv else []
    output = Path(args[0]).resolve() if args else HERE.parents[1] / "resourcepacks/default/models3d"
    names = set(args[1:])
    bpy.ops.wm.read_factory_settings(use_empty=True)
    with tempfile.TemporaryDirectory() as work:
        def save(name, mesh, tiles, mask):
            image = atlas(tiles, name, Path(work))
            material = foliage.materials(image)[int(mask)]
            material.name = name + "_wash"
            model = mesh.object(name, [material])
            glb_export.export(str(output / (name+".glb")), model)
        for kind, root in enumerate(TREES):
            for stage in ("", "_lod", "_bare", "_burned", "shrub"):
                name = f"shrub_{kind}" if stage == "shrub" else root+stage
                if names and name not in names:
                    continue
                mesh = shrub(kind) if stage == "shrub" else tree(kind, stage)
                mask = stage not in ("_bare", "_burned")
                tiles = [bark(not mask)]
                if mask:
                    tiles += [leaves(kind, v) for v in range(3)]
                save(name, mesh, tiles, mask)
        if not names or "bush" in names:
            save("bush", bush(), [reed_tuft(v) for v in range(4)], True)
        for kind in range(4):
            name = f"rock_{kind}"
            if not names or name in names:
                save(name, rock(kind), [stone(kind, i) for i in range(4)], False)


if __name__ == "__main__":
    main()
