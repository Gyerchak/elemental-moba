#!/usr/bin/env python3
"""[U-772] Fit sleeves to the original arm pivots on the supplied relief models.
The old front silhouette cut across the forearm, leaving part of the arm attached to the torso.
The back and side views also painted extra hands onto the hips. Work from the portrait-relief
GLBs, keeping all joints, clips and bind matrices. Requires NumPy, Pillow and SciPy.

    python3 tools/art/sleeve_fit.py original_models3d output_folder [ids...]
Inspect both distances before replacing the files, then regenerate the pack with tools/pack_index.py.
"""
import argparse
from io import BytesIO
from pathlib import Path

import numpy as np
from PIL import Image
from scipy import sparse

from portrait_relief import fade, paint_islands, samples
from skin_models import read_glb, write_glb


def read(path, *, pieces=False, fitted=False):
    doc, chunk = read_glb(path)
    if bool(doc['asset'].get('extras', {}).get('sleeveFit')) != fitted:
        raise ValueError(f'{path} unexpected sleeve fit')
    views = [chunk[v['byteOffset']:v['byteOffset'] + v['byteLength']] for v in doc['bufferViews']]
    first = doc['meshes'][0]['primitives'][0]

    def array(attr, dims, kind='<f4'):
        acc = doc['accessors'][first['indices'] if attr == 'indices' else first['attributes'][attr]]
        return np.frombuffer(views[acc['bufferView']], dtype=kind).reshape(-1, dims).copy()

    pos, normal = array('POSITION', 3), array('NORMAL', 3)
    uv, weights = array('TEXCOORD_0', 2), array('WEIGHTS_0', 4)
    joints, tri = array('JOINTS_0', 4, 'u1'), array('indices', 3, '<u2')
    image = doc['images'][0]['bufferView']
    skin = doc['skins'][0]
    bones = [doc['nodes'][i]['name'] for i in skin['joints']]
    inverse = views[doc['accessors'][skin['inverseBindMatrices']]['bufferView']]
    pivots = np.linalg.inv(np.frombuffer(inverse, dtype='<f4').reshape(-1, 4, 4).transpose(0, 2, 1))[:, :3, 3]

    # Weld UV seams for connectivity, but keep coincident points with different bone influences distinct.
    unique, ids = np.unique(np.column_stack((pos, weights, joints)), axis=0, return_inverse=True)
    links = ids.reshape(-1)[tri]
    graph = sparse.coo_matrix((np.ones(tri.size), (links.ravel(), links[:, [1, 2, 0]].ravel())), shape=(len(unique), len(unique)))
    count, groups = sparse.csgraph.connected_components(graph, directed=False)
    if not pieces and count != 3:
        raise ValueError(f'Unexpected arm pieces in {path}')
    labels = groups[ids.reshape(-1)]
    body = labels == np.bincount(labels).argmax()
    return doc, views, pos, normal, uv, weights, joints, tri, image, bones, pivots, (labels if pieces else body)


# y and half width in bind space. Below the collar and above the hips, squeeze the old
# contour inside the torso. It had included the arms from the front and side pictures.
WIDTH = {
    'tenzin': ([.13, .21, .38, .76, 1.14, 1.41, 1.56, 1.66], [.23, .28, .266, .24, .207, .219, .20, .21]),
    'zuko': ([.67, .75, .93, 1.05, 1.22, 1.36, 1.45, 1.49], [.29, .161, .14, .133, .154, .165, .158, .29]),
    'katara': ([1.07, 1.13, 1.2, 1.29, 1.36], [.18, .16, .17, .178, .20]),
    'iroh': ([.71, .78, .9, 1.14, 1.28, 1.38, 1.45], [.38, .32, .29, .26, .238, .21, .23]),
    'asami_sato': ([.67, .75, .92, 1.06, 1.18, 1.29, 1.34], [.19, .144, .103, .119, .149, .158, .19]),
}


def clean(name, atlas, uv, p, tri, body):
    """Remove hands projected onto the hips, and background leaking onto the boots."""
    for main in (True, False):
        ix = tri[body[tri[:, 0]] == main]
        if not main and name == 'zuko':
            continue
        if main:
            ix = ix[p[ix, 1].min(1) < WIDTH[name][0][-1]]
        # Work in batches to bound temporary texel arrays.
        for part in np.array_split(ix, max(1, len(ix) // 512)):
            if not len(part):
                continue
            row, col, pos = samples(uv * atlas.shape[1::-1], p, part)
            rgb = atlas[row, col, :3].astype(float)
            x, y, z = pos.T
            a = np.abs(x)
            half = np.interp(y, *WIDTH[name])
            side = fade((a / half - .72) / .28)

            def mix(value, amount):
                rgb[:] += (value - rgb) * amount[:, None]

            if name == 'tenzin':
                # The back view supplied a second pair of sleeves below the hands.
                mix([163, 91, 33], fade((a - .195) / .062) * fade((y - .176) / .084) * fade((1.45 - y) / .17))
                mix([95, 23, 28], fade((a - .16) / .067) * fade((y - 1.058) / .024) * fade((1.177 - y) / .021))
            if name == 'zuko':
                # The boot toe and the inside of both knees were painted white.
                mix([64, 46, 43], fade((rgb.max(1) - 74) / 42) * (y < .39))
                mix([49, 36, 44], fade((rgb.min(1) - 81) / 55) * (y < .86))
                mix([59, 43, 53], fade((rgb.max(1) - 91) / 76) * (y >= .39) * (y < .62))
                mix([75, 53, 39], fade((.24 - y) / .10) * fade((z - .08) / .06))
                mix([78, 27, 34], side * fade((y - .61) / .18) * fade((1.49 - y) / .08))
                mix([50, 28, 30], side * fade((1.12 - y) / .02) * fade((y - 1.026) / .018))
            if name == 'katara':
                if main:
                    mix([30, 82, 119], fade((a - .058) / .046) * fade((1.18 - y) / .06) * fade((y - .82) / .08) * fade((.121 - abs(z)) / .062))
                    mix([30, 99, 142], fade((a - .136) / .035) * fade((y - .67) / .07) * fade((.97 - y) / .06) * (z < .06))
                    mix([49, 28, 17], fade((rgb.max(1) - 90) / 52) * (y < .38))
                else:
                    # Moving bare arm and bracelet. The original palms keep their ink between the fingers.
                    t = (a - .139) * .73 + (1.238 - y) * .68
                    mix([172, 87, 51], fade((t - .112) / .022) * fade((.505 - t) / .018))
                    mix([208, 190, 133], fade((.016 - abs(t - .466)) / .004))
                    mix([183, 97, 60], fade((rgb.max(1) - 90) / 54) * (t > .50))
            if name == 'asami_sato' and not main:
                # The inside edges of both gauntlets picked up a strip of trousers.
                inner = fade((np.where(x < 0, .224, .165) - a) / .025)
                mix([124, 85, 44], inner * fade((y - .83) / .025))
                mix([69, 48, 34], inner * fade((.87 - y) / .02) * (x < 0))
                mix([218, 202, 180], inner * fade((.87 - y) / .02) * (x > 0))
            if name == 'asami_sato' and main:
                mix([106, 28, 33], side * fade((y - .78) / .05) * fade((1.34 - y) / .08))
                mix([28, 25, 31], side * fade((y - .48) / .12) * fade((.86 - y) / .05))
                mix([31, 26, 34], fade((rgb.max(1) - 60) / 36) * (y < .82) * (y > .40))
                mix([51, 35, 25], fade((rgb.max(1) - 107) / 72) * (y < .36))
            if name == 'iroh':
                if not main:
                    mix([232, 173, 125], (.57 + .43 * fade((rgb.max(1) - 51) / 88)) * (y < .78))
                else:
                    # The tea cup in the front painting is held by a third painted hand.
                    # Run the existing diagonal sash through that part of the tunic.
                    q = fade((y - .85) / .09) * fade((1.337 - y) / .075) * fade((z + .08) / .095)
                    mix([168, 169, 91], q)
                    mix([107, 86, 37], side * fade((y - .76) / .14) * fade((1.38 - y) / .08) * .50)
                    stripe = np.abs(x - .70 * (y - 1.24))
                    mix([83, 53, 28], q * fade((.072 - stripe) / .01))
                    mix([135, 91, 47], q * fade((.061 - stripe) / .008))
                    mix([105, 68, 34], fade((a - .155) / .12) * fade((y - .17) / .08) * fade((.86 - y) / .05))
                    mix([80, 46, 29], fade((y - .77) / .04) * fade((.94 - y) / .027) * side)
                    mix([61, 43, 29], fade((rgb.max(1) - 102) / 76) * (y < .22))
            paint_islands(atlas, row, col, np.round(rgb))


# Each sleeve is a loft of measured rings along a bone. Radius in mm, colour in sRGB.
# The deep overlap at the joints works at both ends of a punch.
def sleeve(name):
    if name == 'tenzin':
        return [(-.22, 7, '5f1c1e'), (-.16, 51, '8e2c29'), (-.04, 81, '9c3432'), (.28, 91, '852629'),
                (.53, 89, '752026'), (.55, 89, 'b77836'), (.60, 92, 'd99846'), (.61, 75, '63221c'),
                (.62, 70, 'c07724'), (.86, 73, 'efa741'), (1.01, 71, 'cd7824'), (1.14, 62, 'b56820'), (1.19, 9, 'a35e23')]
    if name == 'zuko':
        return [(-.22, 6, '652028'), (-.19, 40, '7b222d'), (-.09, 65, '932b34'), (.08, 77, '8a252c'), (.39, 68, '79232b'), (.63, 69, '712129'),
                (.84, 77, '6c1f28'), (.94, 84, '711c22'), (.95, 86, 'bc8947'), (1.02, 89, 'e0b15f'), (1.03, 85, '452528'), (1.04, 30, '38212b'), (1.05, 4, '2d1d24')]
    if name == 'iroh':
        return [(-.31, 8, '8f8747'), (-.25, 55, 'a9a05f'), (-.14, 84, 'c3bc71'), (.09, 105, 'bcb16c'), (.32, 99, 'bfb971'),
                (.58, 93, '9c954f'), (.63, 96, 'b3a966'), (.72, 98, 'b2ab60'), (.84, 89, '978f50'), (.94, 95, 'ac9f5d'),
                (1.03, 101, 'a19852'), (1.14, 92, '9a914d'), (1.22, 56, '81773d'), (1.26, 6, '65542f')]
    if name == 'asami_sato':
        return [(-.47, 5, '5d181f'), (-.35, 40, '80282e'), (-.09, 55, '8e292f'), (.19, 63, '7e2129'), (.55, 61, '61171f'),
                (.58, 66, '3b1319'), (.67, 66, '52191d'), (.70, 56, '301820'), (.72, 49, '762730'), (1., 48, '72232a'), (1.14, 35, '40171b'), (1.17, 5, '35131b')]
    return [(-.25, 4, 'e0ddca'), (-.19, 39, 'e6e2d3'), (-.06, 67, 'fffde9'), (.12, 77, 'efead6'), (.28, 76, 'eae2ca'),
            (.32, 81, 'eae4cf'), (.37, 73, 'cfcdbf'), (.38, 64, '32527c'), (.46, 63, '214871'), (.47, 59, 'fff3d4'),
            (.51, 58, 'f2e7cb'), (.52, 52, 'a75b39'), (.61, 45, 'ab5934'), (.66, 6, 'aa5b32')]


class Tailor:
    """Loft a cuff, sleeve or finger around an axis between two points in bind space."""

    def __init__(self, pos, normals, uv, weights, joints, triangles, atlas, low):
        # Cut away only the old disconnected strips. No unused vertices in the upload.
        keep, order = np.unique(triangles, return_inverse=True)
        self.pos, self.normal, self.uv, self.weight, self.joint = [a[keep].tolist() for a in (pos, normals, uv, weights, joints)]
        self.tri = order.reshape(-1, 3).tolist()
        self.atlas = atlas
        self.palettes = {}
        self.low = low

    def tube(self, start, end, bone, profile, sides=18, thin=1., fold=0.):
        if self.low:
            sides = max(5, sides // 2)
        k = len(self.pos)
        direction = end - start
        unit = direction / np.linalg.norm(direction)
        axis = np.cross([0, 0, 1.], unit)
        axis /= np.linalg.norm(axis)
        forward = np.cross(unit, axis)
        colors = tuple(c for _, _, c in profile)
        slot = self.palettes.setdefault(colors, len(self.palettes))
        h, width = self.atlas.shape[:2]
        theta = 2 * np.pi * np.arange(sides)[:, None] / sides
        radial = axis * np.cos(theta) * thin + forward * np.sin(theta)
        rings = []
        for along, mm, _ in profile:
            radius = mm * .001 * (1 + fold * np.cos(5 * theta + along))
            rings.append(start + along * direction + radius * radial)
        rings = np.array(rings)
        around = np.roll(rings, -1, axis=1) - np.roll(rings, 1, axis=1)
        normals = np.cross(around, np.gradient(rings, axis=0))
        normals /= np.linalg.norm(normals, axis=2, keepdims=True)
        for r, points in enumerate(rings):
            self.pos.extend(points)
            self.normal.extend(normals[r])
            self.weight.extend([(1, 0, 0, 0)] * sides)
            self.joint.extend([(bone, 0, 0, 0)] * sides)
            self.uv.extend([((4 + r * 8) / width, 1 + (slot * 16 + 8) / h)] * sides)
            if r:
                for i in range(sides):
                    a = k + (r - 1) * sides + i
                    b = k + (r - 1) * sides + (i + 1) % sides
                    self.tri.extend(((a, b, a + sides), (b, b + sides, a + sides)))
        last = k + (len(profile) - 1) * sides
        for i in range(1, sides - 1):
            self.tri.extend(((k, k + i + 1, k + i), (last, last + i, last + i + 1)))

    def save(self, doc, views, img, dst):
        # A compact strip at the bottom of the original atlas. One swatch per
        # ring. Sampling adjacent colours gives a shaded transition along the cloth.
        h, width = self.atlas.shape[:2]
        rows = []
        for palette in self.palettes:
            colors = np.array([list(bytes.fromhex(c)) for c in palette], dtype=np.uint8)
            rows.append(colors[np.minimum(np.arange(width) // 8, len(colors) - 1)])
        atlas = np.concatenate((self.atlas, np.repeat(rows, 16, axis=0))) if rows else self.atlas
        uv = np.array(self.uv)
        uv[:, 1] *= h / len(atlas)
        buffer = BytesIO()
        Image.fromarray(atlas).save(buffer, 'PNG')
        views[img] = buffer.getvalue()
        if len(self.pos) > 65535:
            raise ValueError('Mesh too large for these index buffers')
        prim = doc['meshes'][0]['primitives'][0]
        for attr, values, kind in [('POSITION', self.pos, '<f4'), ('NORMAL', self.normal, '<f4'), ('WEIGHTS_0', self.weight, '<f4'),
                                   ('JOINTS_0', self.joint, 'u1'), ('TEXCOORD_0', uv, '<f4'), ('indices', np.ravel(self.tri), '<u2')]:
            acc = doc['accessors'][prim['indices'] if attr == 'indices' else prim['attributes'][attr]]
            arr = np.array(values, dtype=kind)
            views[acc['bufferView']] = arr.tobytes()
            acc['count'] = len(arr)
            if attr == 'POSITION':
                acc.update(min=arr.min(0).tolist(), max=arr.max(0).tolist())
        doc['asset'].setdefault('extras', {})['sleeveFit'] = 1
        write_glb(dst, doc, views)


def merge_weights(joints, weights):
    # A shoulder vertex might already have part of its weight on the chest.
    # Combine repeated joint indices, leaving unused channels at zero.
    for i in range(1, 4):
        for k in range(i):
            same = (joints[:, k] == joints[:, i]) & (weights[:, k] > 0) & (weights[:, i] > 0)
            weights[same, k] += weights[same, i]
            weights[same, i] = 0
            joints[same, i] = 0


def fit(src, dst, name):
    doc, views, p, n, uv, w, j, tri, image, bones, joints, body = read(src)
    atlas = np.array(Image.open(BytesIO(views[image])).convert('RGB'))
    clean(name, atlas, uv, p, tri, body)
    # Pull in the painted silhouette, retaining belt, tunic, sword hilts and head.
    y, a = p[:, 1], np.abs(p[:, 0])
    half = np.interp(y, *WIDTH[name])
    mask = body & (y > WIDTH[name][0][0]) & (y < WIDTH[name][0][-1])
    v = np.maximum(a / half - .7, 0)
    x = np.where(v == 0, a, half * (.7 + .3 * np.tanh(v / .3)))
    tuck = fade((a - half - .018) / .075) * fade((1.28 - y) / .22)
    p[mask, 0] = (np.sign(p[:, 0]) * x * (1 - .39 * tuck))[mask]
    p[mask, 2] *= 1 - .63 * tuck[mask]
    if name == 'tenzin':
        # Pull the bulges behind the robe in where the cuffs had ended.
        p[:, 2] *= 1 - .18 * fade((.87 - y) / .16) * fade((y - .18) / .13)
        p[:, 0] *= 1 - .16 * fade((a - .217) / .06) * fade((.79 - y) / .12) * fade((y - .22) / .08)
    if name == 'asami_sato':
        # Tuck the inner edge of the gauntlet against its own arm.
        for sign, edge, shift in ((1, .162, -.008), (-1, .219, -.037)):
            mask = ~body & (p[:, 0] * sign > 0)
            x = np.where(a > edge, a, edge - .016 * np.tanh((edge - a) / .020))
            p[mask, 0] = sign * (x[mask] + shift)
    if name == 'zuko':
        # The boot toe and the back of the robe were extruded past the silhouette.
        p[:, 2] -= np.maximum(0, p[:, 2] - .10) * .65 * fade((.32 - y) / .10)
        p[:, 2] += np.maximum(0, -p[:, 2] - .135) * .8 * fade((.76 - y) / .08)
        p[:, 1] -= .058 * fade((p[:, 2] - .055) / .09) * fade(y / .14) * fade((.26 - y) / .05)
    # Arm motion belongs to the free arm, never the painted outline of the torso.
    for k in ('upperarm_L', 'upperarm_R'):
        j[body[:, None] & (j == bones.index(k))] = bones.index('chest')
    merge_weights(j, w)
    if name in ('zuko', 'tenzin'):
        # The old arms ended in scabbards or strips of cloth.
        tri = tri[body[tri[:, 0]]]
    if name == 'iroh':
        # Keep the original hands, ending inside each cuff.
        tri = tri[body[tri[:, 0]] | (y[tri].min(1) < .795)]
    mesh = Tailor(p, n, uv, w, j, tri, atlas, src.stem.endswith('_lod'))
    if name == 'asami_sato':
        # The glove cut a notch out of the right trouser leg. Follow the same thigh
        # joint with a short, tapered insert under the hem of the jacket.
        mesh.tube(np.array([-.077, .841, -.004]), np.array([-.096, .602, -.016]), bones.index('thigh_R'),
                  [(0, 25, '1e1922'), (.10, 58, '201c24'), (.29, 72, '19151e'), (.58, 76, '18151c'),
                   (.8, 64, '211d23'), (1, 39, '201c23')], sides=16, thin=.88)
    for sign, side in ((1, 'L'), (-1, 'R')):
        upper, fore, hand, tip = [bones.index(t) for t in ('upperarm_' + side, 'forearm_' + side, 'hand_' + side, 'arm' + side)]
        sh, el, wr, end = joints[[upper, fore, hand, tip]]
        extra = np.array([sign * {'zuko': .027, 'iroh': .027, 'tenzin': .029, 'katara': 0, 'asami_sato': .008}[name], 0, 0])
        mesh.tube(sh + extra * .4, el + extra, upper, sleeve(name), fold=.045)
        if name == 'tenzin':
            mesh.tube(el + extra, wr, fore, [(-.16, 7, 'b96d22'), (-.12, 49, 'd8892c'), (.13, 69, 'e69933'), (.34, 73, 'e39a39'),
                                             (.62, 86, 'e69a36'), (.82, 94, 'ec9f39'), (.91, 97, 'be7123'), (.93, 98, '792925'),
                                             (1., 102, '551f22'), (1.03, 68, '3b1a1c'), (1.04, 7, '321418')], fold=.045)
        if name == 'iroh':
            mesh.tube(el + extra, wr, fore, [(-.20, 7, '746530'), (-.14, 64, '9c9359'), (.10, 102, 'aa9c5e'), (.22, 97, '8a844f'), (.33, 99, 'b0a869'), (.62, 114, 'aca461'),
                                             (.86, 122, 'a29852'), (.92, 124, '7a6a37'), (.93, 116, '4d311e'), (1.04, 113, '734720'),
                                             (1.06, 51, '492f1f'), (1.07, 8, '322315')], fold=.04)
        if name == 'zuko':
            mesh.tube(el + extra, wr, fore, [(-.14, 5, '361c19'), (-.09, 49, '381d1c'), (.13, 52, '573631'), (.24, 53, '59362c'),
                                             (.25, 55, 'c6904e'), (.31, 54, 'c6995c'), (.32, 52, '261b1a'), (.43, 47, '422925'),
                                             (.81, 37, '422621'), (.84, 39, 'b67a44'), (.90, 38, 'daae64'), (.91, 35, '462822'),
                                             (1., 34, '34221f'), (1.05, 19, '513427')])
        if name in ('zuko', 'tenzin'):
            v = end - wr
            mesh.tube(wr, end, hand, [(-.12, 18, 'd59d75'), (.01, 33, 'efba91'), (.32, 45, 'ffd6af'),
                                      (.52, 44, 'f3bc98'), (.6, 33, 'dfab82'), (.62, 7, 'cb8158')], 14, .70)
            for i, length in enumerate((.39, .51, .5, .43)):
                base = wr + v * .45 + [0, 0, (i - 1.5) * .021]
                mesh.tube(base, base + v * length + [-sign * .019, .004, 0], hand,
                          [(0, 10, 'd39372'), (.26, 12, 'f5ba92'), (.68, 10, 'f0b18b'), (.89, 9, 'e4ab81'), (1, 3, 'b77f61')], 8)
            mesh.tube(wr + v * .19 + [0, 0, .022], wr + v * .60 + [-sign * .017, 0, .051], hand,
                      [(0, 12, 'd9a084'), (.4, 16, 'ffd4ad'), (.8, 13, 'edb599'), (1, 4, 'dfb393')], 10)
    mesh.save(doc, views, image, dst)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('models', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('ids', nargs='*')
    args = parser.parse_args()
    if args.models.resolve() == args.output.resolve():
        parser.error('Choose a separate output directory to keep the pre-fit bodies.')
    args.output.mkdir(parents=True, exist_ok=True)
    for name in args.ids or WIDTH:
        if name not in WIDTH:
            parser.error(f'No measured fit for {name}')
        for suffix in ('.glb', '_lod.glb'):
            f = name + suffix
            fit(args.models / f, args.output / f, name)
            print(f, flush=True)
