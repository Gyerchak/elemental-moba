#!/usr/bin/env python3
"""[U-772] Refine the original five sleeve_fit bodies at both distances.
python3 tools/art/robe_hem.py original_models3d separate_output [ids...]
Inputs are the supplied GLBs from 856c2a37. Requires numpy, scipy and pillow.
"""
import argparse
from io import BytesIO
from pathlib import Path

import numpy as np
from PIL import Image

from armholes import shape_rings, smooth_normals
from portrait_relief import fade, paint_islands, samples
from sleeve_fit import Tailor, read


# Top cut, turned cuff height, calf and ankle radii, toe length and width,
# sole flare, sole, upper leather, lip, welt and strap. Distances in mm.
BOOTS = {
    'asami_sato': (333, 390, 68, 46, 151, 59, 39, '191414 3d291b 513821 674b32 32231c'),
    'katara': (331, 380, 65, 45, 154, 57, 34, '211611 48241a 654536 835e49 34201a'),
    'zuko': (296, 345, 81, 50, 174, 64, 46, '191418 402c27 493329 b68341 2e2022'),
    'iroh': (130, 180, 77, 65, 152, 74, 54, '20140f 51301a 492918 855636 361f19'),
}


def boot(mesh, name, bones, pivots, side, sign, floor):
    # The source relief had several competing outlines for each toe.
    # Loft a single sole and rounded toe into the instep and calf. Bend
    # the leather between the two supplied joints across the ankle.
    _, rim, calf, ankle, toe, width, flare, palette = BOOTS[name]
    sole, upper, lip, welt, strap = palette.split()
    shin, foot = [bones.index(k+side) for k in ('shin_', 'foot_')]
    x, _, _ = pivots[foot]*1000
    leg_x, _, leg_z = pivots[shin]*1000
    heel = -115 if name == 'iroh' else -102
    # Elevation, half width, heel, front, colour.
    profile = [(floor, width*.54, heel+20, toe-18, sole),
               (floor+1, width*.91, heel+4, toe-6, sole),
               (floor+6, width, heel, toe, sole),
               (16, width, heel, toe, sole), (18, width*.98, heel+1, toe-1, lip),
               (21, width*.98, heel+1, toe-1, strap),
               (25, width*.96, heel+2, toe-1, upper), (43, width*.96, heel+4, toe-4, upper),
               (57, width*.93, heel+4, toe-14, upper),
               (68, width*.9, heel+4, toe-38, strap if name == 'zuko' else upper),
               (73, width*.88, heel+4, toe-51, welt if name == 'zuko' else upper),
               (78, width*.87, heel+4, toe-66, upper),
               (96, ankle, heel+5, 58, upper), (112, ankle*.98, heel+6, 32, upper)]
    if name == 'iroh':
        profile += [(127, 69, -102, 27, strap), (136, 73, -106, 30, upper)]
    else:
        profile += [(135, ankle*1.04, -105, 15, lip), (146, ankle, -104, 7, strap),
                    (153, ankle, -104, 7, upper),
                    (191, ankle*.99, -110, -3, upper), (240, ankle*1.08, -119, -4, upper),
                    (rim-68, calf*.89, -125, 3, upper)]
    profile += [(rim-38, calf*.94, -129, 10, strap), (rim-36, calf*1.05, -134, 15, lip),
                (rim-30, calf*1.04, -134, 15, welt), (rim-28, calf*1.04, -134, 15, lip),
                (rim-5, calf*1.05, -135, 16, lip), (rim, calf*1.04, -134, 15, strap),
                (rim+1, calf*.83, -114, 0, sole), (rim+2, 5, -63, -51, sole)]
    first = len(mesh.pos)
    mesh.tube(np.zeros(3), np.array([0., 1., 0.]), shin,
              [(y*.001, radius, color) for y, radius, _, _, color in profile], 20)
    rings = np.array(mesh.pos[first:]).reshape(len(profile), -1, 3)
    for k, (height, radius, back, front, _) in enumerate(profile):
        ring = rings[k]
        phase = ring[:, 2]/(.001*radius)
        calf_mix = fade((height-115)/max(60, rim-115))
        center = x + (leg_x-x)*calf_mix
        z = (back+front)/2 + (front-back)*phase*.5
        # The instep turns out from the ankle. Keep the heel centred.
        outward = fade((z+46)/165) * fade((142-height)/62)
        ring[:, 0] *= 1-.17*np.cos(phase*3)*fade((100-height)/45)
        ring[:, 0] += .001*(center+sign*flare*outward)
        ring[:, 2] = .001*(z+calf_mix*(leg_z+55))
        weight = fade((height-61)/84)
        start = first+k*len(ring)
        mesh.joint[start:start+len(ring)] = [(shin, foot, 0, 0)]*len(ring)
        mesh.weight[start:start+len(ring)] = [(weight, 1-weight, 0, 0)]*len(ring)
    shape_rings(mesh, first, rings.reshape(-1, 3), 20)


def fabric(atlas, uv, p, tri, name):
    low, high = {'tenzin': (.17, 1.1), 'iroh': (.18, .96), 'asami_sato': (.32, .88),
                 'katara': (.32, .96), 'zuko': (.27, .73)}[name]
    ix = tri[(p[tri, 1].min(1) < high) & (p[tri, 1].max(1) > low)]
    for part in np.array_split(ix, len(ix)//512+1):
        row, col, pos = samples(uv*atlas.shape[1::-1], p, part)
        rgb = atlas[row, col].astype(float)
        x, y, z = (pos*1000).T
        a = abs(x)
        if name == 'tenzin':
            # Carry the back panel past the concavity where the side
            # drawing stamped an orange oval on the cloak.
            side = fade((a-58)/48)*fade((1070-y)/130)*fade((y-178)/64)
            edge = fade((18-z+.033*(y-500))/19)
            color = np.array([224, 144, 43])+edge[:, None]*[-125, -118, -15]
            color += (np.cos(31*np.arctan2(z, a))*4)[:, None]
            color[(y < 322)] = [201, 158, 66]
        elif name == 'iroh':
            side = fade((a-195)/68)*fade((980-y)/120)*fade((y-180)/55)
            color = np.tile([123, 80, 46], (len(a), 1))
            color[(y > 740) & (y < 831)] = [65, 37, 22]
            color[y >= 831] = [161, 154, 89]
            side = np.maximum(side, fade((233-y)/50))
            color[y < 210] = [71, 40, 23]
        else:
            side = fade((rgb.max(1)-71)/72)*fade((high*1000-y)/65)
            if name == 'asami_sato':
                color = [28, 24, 31]
                side = np.maximum(side, fade((115-a)/46)*fade((810-y)/35))
            elif name == 'zuko':
                color = [54, 42, 51]
                side = np.maximum(side, fade((116-a)/36))*fade((603-y)/40)
            else:
                color = [61, 58, 64]
                side = np.maximum(side, fade((82-a)/38))*fade((600-y)/45)
        paint_islands(atlas, row, col, np.round(rgb+(color-rgb)*side[:, None]))


def fit(src, dst, name):
    doc, views, p, n, uv, w, j, tri, image, bones, pivots, labels = read(src, pieces=True, fitted=True)
    extras = doc['asset']['extras']
    if extras.get('hemFit'):
        raise ValueError(f'{src} already fitted')
    extras['hemFit'] = 1
    body = labels == np.bincount(labels).argmax()
    atlas = np.array(Image.open(BytesIO(views[image])).convert('RGB'))
    fabric(atlas, uv, p, tri[body[tri[:, 0]]], name)
    old = p.copy()
    x, y, z = (old*1000).T
    if name in ('tenzin', 'iroh'):
        # Shape the two outer sides around an elliptical section. Keep
        # the centre panels, hanging belt and separate legs untouched.
        if name == 'tenzin':
            radius = np.interp(y, [210, 305, 480, 770, 970], [251, 243, 230, 214, 193])
            influence = fade((abs(x)-48)/62)*fade((y-185)/112)*fade((990-y)/220)
            depth = 208
        else:
            radius = np.interp(y, [180, 320, 565, 780, 940], [299, 328, 310, 281, 253])
            influence = fade((abs(x)-125)/104)*fade((y-143)/114)*fade((975-y)/147)
            depth = 243
        r = np.hypot(x/radius, (z+15)/depth)
        weight = body*influence*fade((r-.29)/.19 if name == 'tenzin' else (r-.55)/.27)
        scale = 1+weight*(1/np.maximum(.46, r)-1)*(.973 if name == 'tenzin' else .86)
        p[:, 0] *= scale
        p[:, 2] = (p[:, 2]+.015)*scale-.015
        smooth_normals(p, n, old, tri)
    if name in BOOTS:
        # Keep the cloth above each new cuff.
        tri = tri[np.all(y[tri] > BOOTS[name][0], 1)]
    low = src.stem.endswith('_lod')
    mesh = Tailor(p, n, uv, w, j, tri, atlas, low)
    if name in BOOTS:
        for side, sign in (('L', 1), ('R', -1)):
            boot(mesh, name, bones, pivots, side, sign, y.min())
    pos = np.asarray(mesh.pos, dtype=np.float32)
    a, b, c = pos[np.asarray(mesh.tri)].transpose(1, 0, 2)
    if (not np.isfinite(pos).all() or not np.allclose(np.sum(mesh.weight, axis=1), 1)
            or not np.allclose(np.linalg.norm(mesh.normal, axis=1), 1, atol=.001)
            or np.any(np.linalg.norm(np.cross(b-a, c-a), axis=1) < 1e-10)
            or abs(pos[:, 1].min()-old[:, 1].min()) > .0001):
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
    for name in args.ids or [*BOOTS, 'tenzin']:
        if name not in BOOTS and name != 'tenzin':
            parser.error(f'No measured fit for {name}')
        for suffix in ('.glb', '_lod.glb'):
            f = name+suffix
            fit(args.models/f, args.output/f, name)
            print(f, flush=True)
