#!/usr/bin/env python3
"""[U-772] Fit articulated shoulders to the remaining picture-built bodies.

python3 tools/art/armholes.py original_models3d separate_output [ids...]
Use the supplied pre-fit GLBs (856c2a37), both levels. Inspect idle and attack
before updating the pack index. Requires pillow, numpy and scipy.
"""
import argparse
from io import BytesIO
from pathlib import Path

import numpy as np
from PIL import Image

from portrait_relief import fade, samples, paint_islands
from sleeve_fit import Tailor, merge_weights, read

# Bind-space heights and half-widths in mm traced around the tunic, avoiding
# the painted arms. Shoulder and elbow radii, lateral offset at elbow; then
# side seam, shoulder, trim and inner sleeve colours from the original atlas.
CUT = {
    'korra__classic': ([610, 830, 1100, 1210, 1370, 1490, 1550], [226, 181, 119, 142, 165, 165, 205],
                       67, 55, 0, '263857 9f522e e8ded0 aa562e'),
    'jinora': ([510, 645, 758, 920, 1030, 1130, 1210], [193, 159, 144, 111, 121, 127, 147],
               62, 49, 26, '922820 962a33 d38321 e7aa39'),
    'ty_lee': ([615, 765, 918, 1030, 1145, 1250, 1300], [187, 153, 114, 100, 111, 113, 149],
               51, 36, 2, 'ab5261 e099a5 b04c68 f2c6a9'),
    'mako': ([560, 750, 920, 1105, 1270, 1435, 1520], [224, 193, 173, 135, 161, 181, 190],
             75, 58, 0, '36372d 535241 302b24 444532'),
    'suki__classic': ([585, 775, 970, 1080, 1190, 1330, 1430], [233, 176, 142, 131, 158, 163, 194],
                      83, 53, 12, '22432a 214633 c9983d 213e29'),
    'iroh_ii': ([660, 810, 1000, 1130, 1270, 1430, 1530], [174, 166, 153, 142, 165, 183, 199],
                75, 58, 0, '7e2428 9d282d 632120 8c2326'),
    'gyatso': ([415, 700, 940, 1000, 1160, 1270, 1350], [259, 218, 196, 193, 216, 203, 258],
               94, 80, 3, 'dc9621 f7b62b b66b1e f4a922'),
    'hakoda': ([640, 800, 990, 1150, 1310, 1500, 1620], [272, 228, 201, 188, 214, 249, 279],
               109, 72, 26, '242d43 654229 d4a255 26354c'),
    'bolin__classic': ([600, 755, 965, 1090, 1260, 1370, 1460], [232, 209, 182, 170, 197, 200, 201],
                       84, 64, 15, '474225 79512f af8143 dc9b6b'),
    'azula__classic': ([700, 855, 965, 1050, 1150, 1250, 1315], [177, 154, 122, 116, 135, 141, 181],
                       74, 47, 5, '531728 c7984a f4d076 531728'),
    'kuvira': ([930, 1030, 1130, 1200, 1340, 1415, 1490], [181, 151, 118, 127, 156, 169, 188],
               83, 53, 0, '29351e 647557 a2af95 333c26'),
    'zaheer': ([830, 960, 1080, 1210, 1350, 1480, 1580], [180, 161, 143, 162, 181, 180, 217],
               72, 63, 23, '642628 762d2d 592427 672827'),
}


def profile(name, shoulder, elbow, top, trim, inner):
    # Bell-shaped armour, turned hems, and the short sleeves on bare arms
    # have different lengths and cross sections.
    rings = [(-.24, 6, top), (-.18, shoulder*.63, top), (-.07, shoulder*.90, top),
             (.09, shoulder, top)]
    if name in ('azula__classic', 'hakoda', 'kuvira', 'suki__classic', 'bolin__classic'):
        rings += [(.22, shoulder*1.03, top), (.24, shoulder*1.04, trim),
                  (.26, shoulder*1.03, top), (.36, shoulder, top), (.37, shoulder, trim),
                  (.41, shoulder*.99, trim), (.42, elbow*1.04, '281f1c')]
    elif name == 'korra__classic':
        rings += [(.30, shoulder*.94, top), (.31, shoulder, inner), (.34, shoulder, trim),
                  (.37, shoulder, trim), (.39, shoulder*.96, '252e53'), (.43, shoulder*.91, '243256')]
    else:
        end = .38 if name in ('ty_lee', 'jinora') else .55
        rings += [(end-.10, shoulder*.92, top), (end-.06, shoulder*.99, top),
                  (end-.05, shoulder, trim), (end, shoulder, trim), (end+.01, elbow, inner)]
    rings += [(.64, elbow*1.08, inner), (.84, elbow*1.01, inner), (.95, elbow*1.04, inner),
              (1.02, elbow, inner), (1.11, elbow*.70, inner), (1.15, 5, inner)]
    return rings


def seam(name, atlas, uv, p, tri):
    heights, widths, *_, colors = CUT[name]
    base = np.array(list(bytes.fromhex(colors.split()[0])))
    # Erase only the projections on the tunic, under the moving arms.
    ix = tri[(p[tri, 1].min(1) < heights[-1]*.001) & (p[tri, 1].max(1) > heights[0]*.001)]
    for part in np.array_split(ix, len(ix)//512 + 1):
        row, col, pos = samples(uv * atlas.shape[1::-1], p, part)
        x, y, z = (1000*pos).T
        a = abs(x)
        half = np.interp(y, heights, widths)
        rgb = atlas[row, col].astype(float)
        side = fade((a/half-.72)/.28) * fade((y-heights[0])/100) * fade((heights[-1]-y)/90)
        tint = np.tile(base, (len(x), 1))
        if name == 'iroh_ii':
            tint[y < 815] = [41, 35, 38]
            tint[(y > 1050) & (y < 1100)] = [48, 23, 16]
        elif name == 'korra__classic':
            tint[y < 975] = [121, 132, 156]
            tint[(y >= 975) & (y < 1055)] = [235, 230, 217]
            side *= 1 - fade((-z-90)/50) * fade((y-1040)/100)
        elif name == 'gyatso':
            tint[(y > 852) & (y < 970)] = [126, 28, 37]
        elif name == 'ty_lee':
            tint[(y > 910) & (y < 1040)] = [243, 203, 179]
            tint[(y > 860) & (y < 912)] = [128, 45, 70]
            tint[y > 1040] = [200, 104, 119]
        elif name == 'jinora':
            tint[(y > 880) & (y < 1065)] = [213, 139, 34]
        elif name == 'bolin__classic':
            tint[y < 968] = [86, 54, 35]
        elif name == 'zaheer':
            tint[(y > 1000) & (y < 1100)] = [52, 33, 30]
        paint_islands(atlas, row, col, np.round(rgb+(tint-rgb)*side[:, None]))


def repair(name, atlas, uv, p, tri):
    # Background cuts through the side projection of bare arms (and one
    # trouser leg). Restore the local colour, keeping the original ink.
    for part in np.array_split(tri, len(tri)//512 + 1):
        row, col, pos = samples(uv * atlas.shape[1::-1], p, part)
        x, y, z = (1000*pos).T
        rgb = atlas[row, col].astype(float)
        white = fade((rgb.min(1)-145)/68)
        skin = {
            'korra__classic': [176, 92, 48], 'jinora': [183, 120, 74],
            'bolin__classic': [217, 153, 101], 'ty_lee': [241, 201, 168],
            'mako': [208, 164, 129], 'azula__classic': [241, 205, 184],
        }[name]
        tint = np.tile(skin, (len(x), 1))
        if name == 'jinora':
            tint[(y > 710) & (y < 880)] = [103, 65, 36]
        elif name == 'korra__classic':
            tint[(abs(x) > 400) & (abs(x) < 540)] = [35, 44, 71]
            tint[abs(x) < 220] = [130, 144, 171]
        elif name == 'mako':
            tint[abs(x) < 585] = [44, 40, 35]
        elif name == 'azula__classic':
            tint[y > 864] = [55, 24, 28]
        paint_islands(atlas, row, col, np.round(rgb+(tint-rgb)*white[:, None]))


def duplicate_glove(mesh, p, n, uv, w, j, tri, bones):
    # Hakoda's fitted left forearm ended in an empty point. Transfer his
    # complete right glove to the opposing side and reverse winding.
    indices, order = np.unique(tri, return_inverse=True)
    offset = len(mesh.pos)
    mesh.tri.extend((offset+order.reshape(-1, 3)[:, ::-1]).tolist())
    mesh.pos.extend((p[indices]*[-1, 1, 1]).tolist())
    mesh.normal.extend((n[indices]*[-1, 1, 1]).tolist())
    mesh.weight.extend(w[indices].tolist())
    mesh.uv.extend(uv[indices].tolist())
    mirror = np.array([bones.index(b.replace('_R', '_L')) for b in bones])
    mesh.joint.extend(mirror[j[indices]].tolist())


def smooth_normals(p, n, old, tri):
    # Area-weighted geometric normals across UV seams. Use only on the
    # refitted region, preserving the original face and gauntlet shading.
    _, ids = np.unique(old, axis=0, return_inverse=True)
    ids = ids.reshape(-1)
    a, b, c = p[tri].transpose(1, 0, 2)
    area = np.cross(b-a, c-a)
    sums = np.zeros_like(n)
    for indices in tri.T:
        np.add.at(sums, ids[indices], area)
    normal = sums[ids]
    length = np.linalg.norm(normal, axis=1)
    changed = (np.linalg.norm(old-p, axis=1) > .0001) & (length > 1e-10)
    n[changed] = normal[changed]/length[changed, None]


def cuff(mesh, name, el, wrist, fore, radius, color):
    # Close the inside of the elbow through the full bend. The original
    # projection often narrows to a paper-thin edge at the elbow.
    if name == 'jinora':
        color = 'b17a50'
    elif name == 'bolin__classic':
        color = 'c58d5b'
    elif name in ('azula__classic', 'zaheer'):
        color = '302228'
    elif name == 'korra__classic':
        color = 'ad572d'
    mesh.tube(el, wrist, fore,
              [(-.16, 5, color), (-.10, radius*.68, color), (.02, radius*.91, color),
               (.24, radius*.90, color), (.40, radius*.78, color),
               (.61, radius*.64, color), (.76, radius*.38, color), (.79, 3, color)], 14)


def fit(src, dst, name):
    doc, views, p, n, uv, w, j, tri, image, bones, pivots, labels = read(src, pieces=True)
    heights, widths, shoulder, elbow, shift, colors = CUT[name]
    body = labels == np.bincount(labels).argmax()
    atlas = np.array(Image.open(BytesIO(views[image])).convert('RGB'))
    seam(name, atlas, uv, p, tri[body[tri[:, 0]]])
    # The outer edge of the front silhouette includes parts of the old
    # hands and sleeves. Compress the excess in a continuous lateral field.
    old = p.copy()
    x, y, z = (p*1000).T
    half = np.interp(y, heights, widths)
    blend = body * fade((y-heights[0])/90) * fade((heights[-1]-y)/90)
    t = np.maximum(0, abs(x)/half-.74)
    narrowed = half*(.74+.26*np.tanh(t/.26))
    p[:, 0] += .001*np.sign(x)*np.where(t > 0, narrowed-abs(x), 0)*blend
    p[:, 2] *= 1 - .38*blend*fade((t-.21)/.65)
    for side in 'LR':
        for bone in ('upperarm_', 'forearm_', 'hand_'):
            j[body[:, None] & (j == bones.index(bone+side))] = bones.index('chest')
    merge_weights(j, w)
    # The remaining small islands are flakes of the projection or props.
    arm = np.isin(j, [i for i, b in enumerate(bones) if b.startswith(('forearm_', 'hand_', 'upperarm_'))])
    moving = (w*arm).sum(1) > .5
    arms = ~body & np.isin(labels, np.unique(labels[moving]))
    if name in ('korra__classic', 'bolin__classic', 'ty_lee', 'mako', 'jinora', 'azula__classic'):
        fix = arms.copy()
        if name == 'korra__classic':
            fix |= body & (y < 932) & (y > 310)
        repair(name, atlas, uv, old, tri[fix[tri[:, 0]]])
    if name == 'hakoda':
        arms &= x < 0
    if name == 'jinora':
        # The glider is a series of separate islands carried on the back.
        arms |= ~body
    smooth_normals(p, n, old, tri)
    tri = tri[(body | arms)[tri[:, 0]]]
    mesh = Tailor(p, n, uv, w, j, tri, atlas, src.stem.endswith('_lod'))
    if name == 'hakoda':
        duplicate_glove(mesh, p, n, uv, w, j, tri[arms[tri[:, 0]]], bones)
    for sign, side in ((1, 'L'), (-1, 'R')):
        upper, fore = [bones.index(k+side) for k in ('upperarm_', 'forearm_')]
        sh, el = pivots[[upper, fore]]
        extra = np.array([sign*shift*.001, 0, 0])
        wrist = pivots[bones.index('hand_'+side)]
        cuff(mesh, name, el+extra, wrist, fore, elbow, colors.split()[-1])
        mesh.tube(sh+extra*.4, el+extra, upper, profile(name, shoulder, elbow, *colors.split()[1:]), fold=.028)
    mesh.save(doc, views, image, dst)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('models', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('ids', nargs='*')
    args = parser.parse_args()
    if args.models.resolve() == args.output.resolve():
        parser.error('Choose a separate output directory.')
    args.output.mkdir(parents=True, exist_ok=True)
    for name in args.ids or CUT:
        for suffix in ('.glb', '_lod.glb'):
            f = name + suffix
            fit(args.models / f, args.output / f, name)
            print(f, flush=True)
