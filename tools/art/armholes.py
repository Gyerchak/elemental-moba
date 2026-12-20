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
    'aang__classic': ([113, 215, 430, 680, 815, 960, 1070], [205, 178, 157, 125, 112, 121, 165],
                      57, 48, 7, 'df9b32 eab540 b87526 e3a342'),
    'mai': ([432, 550, 690, 894, 1060, 1215, 1350, 1410], [201, 168, 155, 135, 115, 124, 132, 156],
            65, 53, 12, '77212b 81222c 671622 76212a'),
    'ming_hua': ([825, 966, 1130, 1290, 1440, 1530], [182, 152, 123, 146, 140, 171],
                 49, 42, 0, '30363f e9d1c1 89cad3 a5dee0'),
    'opal': ([500, 787, 1060, 1200, 1380], [560, 610, 610, 610, 520],
             66, 54, 18, 'cc7221 e86d18 b83112 efb21b'),
    'pli': ([695, 852, 1010, 1160, 1300, 1420], [170, 143, 111, 121, 127, 150],
            52, 42, 20, '42141c e6bfaa 3d2429 d7a584'),
    'toph_beifong__classic': ([391, 480, 610, 716, 790, 877], [181, 155, 133, 149, 166, 192],
                              62, 42, 8, '1f4120 284d28 f7e3bb 314f34'),
    'korra__classic': ([610, 830, 1100, 1210, 1370, 1490, 1550], [226, 181, 119, 142, 165, 165, 205],
                       67, 55, 0, '263857 9f522e e8ded0 aa562e'),
    'jinora': ([510, 645, 758, 920, 1030, 1130, 1210], [193, 159, 144, 111, 121, 127, 147],
               62, 49, 26, '922820 962a33 d38321 e7aa39'),
    'ty_lee': ([615, 765, 918, 1030, 1145, 1250, 1300], [187, 153, 114, 100, 111, 113, 149],
               51, 40, 2, 'ab5261 e099a5 b04c68 f2c6a9'),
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
    'agam': ([760, 860, 1014, 1161, 1250, 1350], [170, 150, 122, 149, 161, 199],
              56, 48, 0, 'c3945d a27346 d9ae75 c18856'),
    'bumi': ([352, 505, 810, 910, 1188, 1408, 1590, 1690], [265, 233, 217, 211, 162, 185, 214, 252],
              80, 67, 22, '214326 307636 ba8c30 2e582a'),
    'bumi_ii': ([805, 905, 1134, 1325, 1470, 1570], [273, 253, 196, 235, 238, 276],
                 88, 71, 0, '46472d 555737 393b28 505131'),
    'daemin': ([678, 778, 988, 1169, 1300, 1400], [210, 190, 139, 155, 153, 191],
                70, 50, 14, '43708a 537f9e 38576a e0ae87'),
    'desna': ([736, 836, 1032, 1204, 1324, 1424], [200, 180, 128, 143, 149, 187],
               71, 55, 0, '1d253c e7e2db fcfaf3 212a41'),
    'equalist_chi_blocker': ([700, 800, 1044, 1244, 1400, 1500], [211, 191, 152, 165, 174, 212],
                              72, 56, 0, '312824 4b372c 91633a 302925'),
    'eska': ([764, 864, 1037, 1196, 1300, 1400], [184, 164, 112, 139, 148, 186],
              69, 57, 0, '1a253e e8e4de fbf5ed 1b263e'),
    'ghazan': ([810, 910, 1253, 1510, 1740, 1840], [272, 252, 215, 244, 264, 302],
                99, 79, 25, '3b2b25 46312b 281c18 483631'),
    'huan': ([778, 878, 1084, 1262, 1390, 1490], [215, 195, 133, 149, 163, 201],
              64, 48, 0, '25361e 54633f 88867b 25391d'),
    'ikki': ([320, 420, 610, 779, 895, 995], [164, 144, 99, 113, 113, 151],
              49, 35, 14, '9e2925 edbf39 862725 e7b087'),
    'jae': ([784, 884, 1064, 1227, 1335, 1435], [204, 184, 149, 169, 178, 216],
             76, 57, 0, 'da9519 f6ba14 e78b11 dfa273'),
    'jeong_jeong': ([604, 704, 981, 1200, 1380, 1480], [243, 223, 165, 184, 188, 226],
                     82, 72, 24, '57251e 73291f 9b6236 67251b'),
    'june': ([792, 892, 1071, 1233, 1340, 1440], [187, 167, 105, 130, 134, 172],
              55, 42, 1, '38121c 52202a 321119 d6a989'),
    'karthik': ([782, 882, 1091, 1270, 1400, 1500], [216, 196, 148, 178, 187, 225],
                 80, 62, 0, 'b44d10 df6714 f5d999 e9961d'),
    'kuruk': ([759, 859, 1112, 1317, 1480, 1580], [220, 200, 160, 193, 232, 270],
               85, 61, 19, '124a69 34779a d9dace b87649'),
    'kyoshi': ([812, 912, 1194, 1416, 1600, 1700], [222, 202, 156, 185, 182, 220],
                80, 57, 13, '183625 244b30 daaa3e 173420'),
    'lin_beifong': ([498, 598, 921, 1167, 1382, 1482], [205, 185, 155, 181, 188, 226],
                     81, 57, 21, '292e3a 787c83 adaeb2 444651'),
    'nisha': ([413, 513, 674, 826, 920, 1020], [156, 136, 100, 120, 124, 162],
               50, 37, 10, 'e7dfc9 617190 d6c799 83604c'),
    'noatak': ([737, 837, 1097, 1307, 1475, 1575], [228, 208, 169, 201, 213, 251],
                81, 67, 25, '1e3341 273f50 162331 1b2c38'),
    'noatak__amon': ([562, 662, 1002, 1258, 1485, 1585], [235, 215, 161, 189, 181, 219],
                      76, 63, 21, '282529 3c373a 171720 302b2f'),
    'pakku': ([707, 807, 1085, 1305, 1486, 1586], [256, 236, 191, 208, 231, 269],
               91, 72, 1, '284662 487193 e8eef4 345875'),
    'pavi': ([384, 484, 645, 797, 891, 991], [154, 134, 104, 118, 120, 158],
              49, 34, 10, '5c6129 929048 674126 85543c'),
    'piandao': ([740, 840, 1082, 1281, 1436, 1536], [218, 198, 139, 175, 179, 217],
                 82, 75, 0, '4d0c14 751825 491019 64131e'),
    'roku': ([612, 712, 1021, 1259, 1463, 1563], [242, 222, 155, 190, 182, 220],
              89, 71, 46, 'a62018 c32818 daa433 b11c15'),
    'sokka': ([612, 712, 959, 1161, 1320, 1420], [221, 201, 146, 179, 171, 209],
               76, 60, 17, '18304a 204062 dacdac 19354f'),
    'sozin': ([838, 938, 1204, 1417, 1589, 1689], [199, 179, 136, 149, 117, 155],
               81, 60, 12, '1f1517 990f14 b32013 241516'),
    'suyin_beifong': ([764, 864, 1086, 1273, 1412, 1512], [200, 180, 127, 148, 149, 187],
                       66, 47, 20, '254126 526549 96854f 355735'),
    'szeto': ([742, 842, 1131, 1357, 1547, 1647], [237, 217, 157, 183, 141, 179],
               71, 67, 27, '241d19 321d1b a67929 231e1c'),
    'tagah': ([930, 1030, 1180, 1325, 1411, 1511], [185, 165, 127, 161, 179, 217],
               71, 51, 3, 'db831c fbba1e b63814 f7be20'),
    'tarrlok': ([571, 671, 1000, 1249, 1468, 1568], [214, 194, 147, 176, 181, 219],
                 77, 57, 38, '1e3e7d 294c90 92b2d8 25467c'),
    'tonraq': ([822, 922, 1165, 1365, 1520, 1620], [273, 253, 205, 232, 259, 297],
                92, 74, 1, '163256 325e8e e2e1db 264570'),
    'unavaatu__unalaq': ([680, 780, 1068, 1293, 1482, 1582], [291, 271, 209, 251, 263, 301],
                          102, 73, 35, '425264 627381 86a1aa 425265'),
    'wan': ([525, 625, 916, 1143, 1334, 1434], [200, 180, 139, 161, 162, 200],
             66, 48, 14, '783021 963c24 b67942 9b4c29'),
    'wei': ([781, 881, 1086, 1263, 1390, 1490], [194, 174, 126, 153, 165, 203],
             69, 48, 0, '183c20 626e64 a1a19d 214b2c'),
    'wing': ([781, 881, 1086, 1263, 1390, 1490], [196, 176, 130, 152, 166, 204],
              69, 49, 0, '1c3e21 656b60 a9a7a5 234b2d'),
    'yakone': ([604, 984, 1223, 1421, 1573, 1673], [209, 189, 132, 154, 148, 186],
                71, 55, 0, '161b2b 202534 181c29 1a1e2d'),
    'yangchen': ([793, 893, 1114, 1301, 1440, 1540], [223, 203, 139, 161, 164, 202],
                  69, 58, 8, 'a8331a e66619 b4401c e9590e'),
    'zi': ([722, 822, 1001, 1163, 1270, 1370], [211, 191, 136, 158, 166, 204],
            69, 49, 0, '292322 3d241f ab6d2b 292323'),
}


def profile(name, shoulder, elbow, top, trim, inner):
    # Bell-shaped armour, turned hems, and the short sleeves on bare arms
    # have different lengths and cross sections.
    rings = [(-.24, 6, top), (-.18, shoulder*.63, top), (-.07, shoulder*.90, top),
             (.09, shoulder, top)]
    if name in ('azula__classic', 'hakoda', 'kuvira', 'suki__classic', 'bolin__classic',
                'kyoshi', 'wei', 'wing', 'lin_beifong', 'suyin_beifong', 'equalist_chi_blocker', 'roku'):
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
        if name == 'aang__classic':
            side = fade((abs(x-59)/half-.61)/.36) * fade((y-112)/99) * fade((1068-y)/95)
            tint[(y > 664) & (y < 713) & (z > 0) & (abs(x-59) < 121)] = [154, 60, 19]
        elif name == 'mai':
            side *= fade((371-a)/20)
            tint[(y > 997) & (y < 1087)] = [39, 19, 24]
        elif name == 'yakone':
            side = np.maximum(side, fade((a-13)/34) * fade((y-650)/71) * fade((1160-y)/145))
        elif name == 'iroh_ii':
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
            'wan': [180, 108, 72], 'lin_beifong': [67, 68, 79],
            'noatak__amon': [31, 29, 34], 'roku': [154, 28, 22],
            'tarrlok': [34, 62, 117], 'unavaatu__unalaq': [73, 83, 91],
        }[name]
        tint = np.tile(skin, (len(x), 1))
        if name == 'roku':
            tint[y < 903] = [224, 172, 124]
        elif name == 'tarrlok':
            tint[y < 868] = [224, 179, 147]
        elif name == 'jinora':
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
    elif name == 'wan':
        color = 'b97047'
    mesh.tube(el, wrist, fore,
              [(-.16, 5, color), (-.10, radius*.68, color), (.02, radius*.91, color),
               (.24, radius*.90, color), (.40, radius*.78, color),
               (.61, radius*.64, color), (.76, radius*.38, color), (.79, 3, color)], 14)


def shape_rings(mesh, start, points, count):
    # Refit normals across the circumference of a deformed loft.
    sides = count//2 if mesh.low else count
    rings = points.reshape(-1, sides, 3)
    around = np.roll(rings, -1, axis=1)-np.roll(rings, 1, axis=1)
    normal = np.cross(around, np.gradient(rings, axis=0)).reshape(-1, 3)
    mesh.normal[start:] = list(normal/np.linalg.norm(normal, axis=1, keepdims=True))
    mesh.pos[start:] = list(points)


def bell(mesh, base, wrist, fore, sign):
    # Mai's cuffs flare down past the hand, with the gold border just
    # inside the opening. Use the same tapered outline in both meshes.
    start = len(mesh.pos)
    mesh.tube(base, wrist, fore,
              [(-.29, 5, '60202a'), (-.18, 54, '712130'), (.03, 67, '852738'),
               (.11, 72, '622232'), (.13, 74, 'b6813c'), (.19, 76, 'b7843f'),
               (.21, 76, '5e1624'), (.32, 80, '812739'), (.78, 105, '8e2c36'),
               (.98, 117, '802633'), (1., 118, 'b2874e'), (1.03, 117, 'b18349'),
               (1.04, 110, '4c1721'), (1., 59, '4d1822'), (.98, 6, '31131d')], fold=.032)
    points = np.array(mesh.pos[start:])
    across = (points[:, 0]-base[0])*sign
    drop = fade((.040-across)/.095) * fade((base[1]-points[:, 1])/.18)
    points[:, 1] -= .164*drop
    points[:, 2] *= .88
    shape_rings(mesh, start, points, 18)


def bare_foot(mesh, bones, side, sign):
    # The front and rear projections made two heels on the same ankle.
    # Trace the instep and five toes below the retained trouser cuff.
    shin, foot = (bones.index(b+side) for b in ('shin_', 'foot_'))
    ankle = np.array([.158 if sign > 0 else .004, .074, -.009])
    mesh.tube(ankle+[0, .144, -.012], ankle, shin,
              [(0, 9, '946029'), (.09, 52, 'ab6a29'), (.23, 55, 'c78336'), (.32, 54, 'aa6221'),
               (.33, 48, '63351a'), (.35, 38, 'b87452'), (.43, 36, 'edb391'),
               (.77, 32, 'f9c5a6'), (.91, 37, 'fac097'), (1.11, 33, 'efac88'), (1.14, 6, 'd78960')], 16)
    axis = np.array([.42*sign, 0, .907])
    across = np.array([.907*sign, 0, -.42])
    base = ankle-[0, .036, 0]
    first = len(mesh.pos)
    mesh.tube(base-.044*axis, base+.113*axis, foot,
              [(0, 5, 'ac664b'), (.07, 25, 'de9673'), (.22, 38, 'f3b893'), (.40, 41, 'fac09e'),
               (.55, 38, 'fec8a4'), (.71, 39, 'f8bf9a'), (.89, 46, 'fbc59e'), (1, 38, 'e09169')], 16, .79)
    # Lower the instep towards the toes while keeping the sole on the ground.
    points = np.array(mesh.pos[first:])
    slope = fade(((points-base) @ axis - .014)/.10)
    points[:, 1] = .003 + (points[:, 1]-.003)*(1-.59*slope)
    shape_rings(mesh, first, points, 16)
    for i, size in enumerate((13, 11, 10, 9, 8)):
        start = base + .084*axis + (.019*i-.036)*across - [0, .020, 0]
        mesh.tube(start, start+axis*(.063-.006*i), foot,
                  [(0, size, 'd98660'), (.49, size, 'f1b18c'), (.85, size*.93, 'ffcdad'),
                   (1, size*.32, 'c27556')], 8)


def staff(mesh, el, wrist, hand, fore):
    # The supplied front painting shows a staff gripped just below the
    # folded fins. The baked silhouette had welded its foot to the cloak.
    grip = wrist + [-.055, -.044, .017]
    mesh.tube(el, wrist, fore, [(-.27, 21, 'bd7531'), (.03, 45, 'e29c3e'),
                                (.85, 52, 'e5a545'), (.91, 54, 'ba7030'), (1.14, 53, 'cc853a'),
                                (1.19, 43, '9f5d28'), (1.20, 6, '5b3220')])
    mesh.tube(wrist, grip, hand, [(-.18, 20, 'cb855b'), (.28, 29, 'ffcf9c'),
                                  (.72, 39, 'efb783'), (1.13, 34, 'e4a77b'), (1.29, 15, 'b76a4a')])
    up = np.array([-.018, 1., 0.])
    mesh.tube(grip-.81*up, grip+.43*up, hand,
              [(0, 5, '3d1f15'), (.01, 11, '70402a'), (.52, 11, '8d5832'), (.84, 11, '7e482c'),
               (.85, 16, '34201c'), (.875, 15, '5f361f'), (.94, 37, '86512a'),
               (.98, 22, '5e3926'), (1, 4, 'b28351')], 12, fold=.08)
    for i in range(4):
        base = grip + [.006, .016*(i-1.5), .011]
        mesh.tube(base, base+[-.036, -.002, 0], hand,
                  [(0, 7, 'da996c'), (.38, 9, 'f8bf90'), (.80, 8, 'efb584'), (1, 4, 'aa6348')], 8)


def fit(src, dst, name):
    doc, views, p, n, uv, w, j, tri, image, bones, pivots, labels = read(src, pieces=True)
    heights, widths, shoulder, elbow, shift, colors = CUT[name]
    body = labels == np.bincount(labels).argmax()
    atlas = np.array(Image.open(BytesIO(views[image])).convert('RGB'))
    if name != 'opal':
        seam(name, atlas, uv, p, tri[body[tri[:, 0]]])
    # The outer edge of the front silhouette includes parts of the old
    # hands and sleeves. Compress the excess in a continuous lateral field.
    old = p.copy()
    x, y, z = (p*1000).T
    if name == 'aang__classic':
        x -= 59
    half = np.interp(y, heights, widths)
    blend = body * fade((y-heights[0])/90) * fade((heights[-1]-y)/90)
    t = np.maximum(0, abs(x)/half-.74)
    narrowed = half*(.74+.26*np.tanh(t/.26))
    p[:, 0] += .001*np.sign(x)*np.where(t > 0, narrowed-abs(x), 0)*blend
    p[:, 2] *= 1 - .38*blend*fade((t-.21)/.65)
    # Restore the cloth volume that the original forearm cut took out
    # of the hips. Move the entire section, keeping UV seams together.
    if name == 'unavaatu__unalaq':
        p[:, 0] -= .093 * body * fade((-x-26)/85) * fade((y-420)/250) * fade((335+x)/120) * fade((1330-y)/250)
    if name == 'tarrlok':
        p[:, 0] += .041 * np.sign(x) * body * fade((abs(x)-36)/76) * fade((y-375)/260) * fade((1190-y)/260)
    for side in 'LR':
        for bone in ('upperarm_', 'forearm_', 'hand_'):
            j[body[:, None] & (j == bones.index(bone+side))] = bones.index('chest')
    merge_weights(j, w)
    # The remaining small islands are flakes of the projection or props.
    arm = np.isin(j, [i for i, b in enumerate(bones) if b.startswith(('forearm_', 'hand_', 'upperarm_'))])
    moving = (w*arm).sum(1) > .5
    arms = ~body & np.isin(labels, np.unique(labels[moving]))
    if name in ('korra__classic', 'bolin__classic', 'ty_lee', 'mako', 'jinora', 'azula__classic',
                'lin_beifong', 'noatak__amon', 'roku', 'tarrlok', 'unavaatu__unalaq', 'wan'):
        fix = arms.copy()
        if name == 'korra__classic':
            fix |= body & (y < 932) & (y > 310)
        repair(name, atlas, uv, old, tri[fix[tri[:, 0]]])
    if name == 'mai':
        # Keep the existing detailed knife fans from the painting and
        # bind them to each wrist. The separate moving pieces are flakes.
        fans = body & (abs(x) > 382) & (y > 803) & (y < 991)
        p[fans] = old[fans] + [0, .068, .011]
        p[fans, 2] *= 1.24
        tri = tri[np.all(fans[tri], 1) | np.all(~fans[tri], 1)]
        for sign, side in ((1, 'L'), (-1, 'R')):
            mask = fans & (x*sign > 0)
            j[mask] = [bones.index('hand_'+side), 0, 0, 0]
            w[mask] = [1, 0, 0, 0]
        arms[:] = False
    if name == 'aang__classic':
        # Both separate pieces were sections of cape rather than hands.
        arms[:] = False
        # The bottom of the painted staff reached below the cloak.
        tri = tri[np.all(y[tri] > 170, axis=1)]
        edge = body * fade((-x-173)/41) * fade((339-y)/97)
        p[:, 0] += edge*(-.082-p[:, 0])*.93
        p[:, 1] += edge*fade((239-y)/104)*.069
    if name in ('pli', 'opal'):
        # Discard thin, detached strips from the back projection.
        arms &= np.isin(labels, np.argsort(-np.bincount(labels))[1:3])
    if name == 'hakoda':
        arms &= x < 0
    if name == 'ty_lee':
        p[:, 2] += arms * fade((1060-y)/130) * fade((y-711)/72) * (p[:, 2]+.01)*.15
    if name in ('jinora', 'roku', 'sokka', 'kyoshi'):
        # Preserve the glider, headpieces and sheathed equipment.
        arms |= ~body
    # A few collapsed triangles in the original headpiece have no surface.
    a, b, c = p[tri].transpose(1, 0, 2)
    tri = tri[np.linalg.norm(np.cross(b-a, c-a), axis=1) >= 1e-10]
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
        if name == 'aang__classic':
            bare_foot(mesh, bones, side, sign)
        if name == 'mai':
            bell(mesh, el+extra, wrist, fore, sign)
            tip = pivots[bones.index('arm'+side)]
            mesh.tube(wrist, tip, bones.index('hand_'+side),
                      [(-.16, 20, 'dbac98'), (.08, 29, 'fddcbe'), (.34, 39, 'f9d5bd'),
                       (.61, 34, 'efc6af'), (.92, 14, 'ab6d64'), (1., 5, '905550')], 12)
        elif name == 'aang__classic' and side == 'L':
            mesh.tube(el, wrist, fore,
                      [(-.22, 6, '9c5822'), (-.12, 41, 'd68938'), (.13, 49, 'eca93f'),
                       (.81, 57, 'e29c3e'), (.84, 58, 'a76326'), (.98, 58, 'c47727'),
                       (1., 55, '784329'), (1.01, 7, '5a3620')], fold=.039)
            hand = bones.index('hand_L')
            tip = pivots[bones.index('armL')]
            mesh.tube(wrist, tip, hand, [(-.18, 19, 'ce915e'), (.13, 30, 'f8bf95'),
                                        (.42, 34, 'fdd0a0'), (.54, 28, 'f5bb91'), (.62, 8, 'db9566')], 12, .74)
            for i, length in enumerate((.39, .48, .50, .43)):
                base = wrist+(tip-wrist)*.43+[.002, 0, (i-1.5)*.016]
                mesh.tube(base, base+(tip-wrist)*length+[-.018, 0, 0], hand,
                          [(0, 8, 'cd855d'), (.29, 9, 'fdd1a6'), (.83, 7, 'efa878'), (1, 3, 'cc8859')], 8)
            mesh.tube(wrist+[0, -.021, .016], wrist+[-.009, -.070, .037], hand,
                      [(0, 10, 'efb381'), (.43, 13, 'efb385'), (1, 5, 'e39865')], 8)
        elif name == 'aang__classic' and side == 'R':
            staff(mesh, el, wrist, bones.index('hand_R'), fore)
        else:
            cuff(mesh, name, el+extra, wrist, fore, elbow, colors.split()[-1])
        mesh.tube(sh+extra*.4, el+extra, upper, profile(name, shoulder, elbow, *colors.split()[1:]), fold=.028)
    pos = np.asarray(mesh.pos, dtype=np.float32)
    a, b, c = pos[np.asarray(mesh.tri)].transpose(1, 0, 2)
    if (not np.isfinite(pos).all() or not np.allclose(np.sum(mesh.weight, axis=1), 1)
            or not np.allclose(np.linalg.norm(mesh.normal, axis=1), 1, atol=.001)
            or np.max(mesh.joint) >= len(bones)
            or abs(np.ptp(pos[:, 1])-np.ptp(old[:, 1])) > .01
            or np.any(np.linalg.norm(np.cross(b-a, c-a), axis=1) < 1e-10)):
        raise ValueError(f'Check geometry or skinning in {src}')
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
        if name not in CUT:
            parser.error(f'No measured fit for {name}')
        for suffix in ('.glb', '_lod.glb'):
            f = name + suffix
            fit(args.models / f, args.output / f, name)
            print(f, flush=True)
