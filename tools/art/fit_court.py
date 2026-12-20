#!/usr/bin/env python3
"""Build a tailored uniform over the supplied Ozai rig. See docs/model-workshop.md.

    python3 tools/art/fit_court.py resourcepacks/avatar_legends/models3d build/court/models3d

The base and skin use their own bind matrices and original channels. No voxel
cut through the waist. The coat is built independently from the arms, with
panels, lining and continuous piping all following the same deformation rule.
"""

import argparse
from math import pi, sin, cos, exp
from pathlib import Path
import numpy as np

from tailor.mesh import Mesh, colour, mix, rgb, ramp

PACK = Path(__file__).resolve().parents[2] / "resourcepacks/avatar_legends"
TAU = 2 * pi
INK = "1c1221"
GOLD = "eeb655"
LIGHT = "ffe191"
BRONZE = "965323"
IRON = "292231"
HAIR = "191421"
SKIN = "dfa37b"


def blend(a, b, t):
    return {a: 1 - t, b: t}


def trunk(x, y, z):
    if y <= 1.16:
        return blend("hips", "spine", ramp(y, 1.01, 1.16))
    return blend("spine", "chest", ramp(y, 1.17, 1.40))


def skirt(x, y, z):
    # The centre panel always bridges the two thighs. Toward each boot,
    # progressively more of the motion comes from that leg.
    left = ramp(x, -0.105, 0.105)
    strength = ramp(y, 0.976, 0.52)
    shin = ramp(y, 0.56, 0.405) * ramp(abs(x), 0.012, 0.111)
    return {
        "hips": 1 - strength,
        "thigh_L": strength * (1 - shin) * left,
        "thigh_R": strength * (1 - shin) * (1 - left),
        "shin_L" if x > 0 else "shin_R": strength * shin,
    }


def striped(base, folds=0, strength=0.1):
    def swatch(i, a):
        x = base[i] if isinstance(base, list) else base
        return colour(x) * (1.0 - strength * 0.5 * (1 + np.cos(folds * a + i * 0.12)))[:, None]

    return swatch


def rim(m, center, width, depth, y, thick, joint, tint=GOLD, skew=0, n=None):
    """Turned edges with a burnished upper bevel and dark underside."""
    x, z = center
    rows = [
        (y + t * thick, width + v, depth + v, x, z)
        for t, v in [(-0.55, -0.002), (-0.42, 0.001), (0.23, 0.002), (0.46, 0), (0.50, -0.002)]
    ]

    def roll(i, a, p):
        p[:, 1] += skew * np.cos(a)

    if m.low:
        rows = [rows[0], rows[2], rows[4]]
    m.loft(
        rows,
        striped([BRONZE, tint, tint] if m.low else ["3b1820", BRONZE, tint, LIGHT, tint], 1, 0.07),
        joint,
        n=n or m.n(28, 14),
        deform=roll,
        caps=False,
    )


def strand(m, path, r, c, joint, closed=False):
    m.cord(path, r, c, joint, sides=m.n(7, 4), closed=closed)


def legs(m):
    m.section = "leggings and boots"
    for sign, side in [(1, "L"), (-1, "R")]:
        foot, shin, thigh = ["%s_%s" % (p, side) for p in ("foot", "shin", "thigh")]

        def leg(x, y, z):
            if y < 0.3:
                return blend(foot, shin, ramp(y, 0.074, 0.178))
            return blend(shin, thigh, ramp(y, 0.46, 0.58))

        x = sign * 0.168
        m.loft(
            [
                (0.068, 0.056, 0.065, x, 0),
                (0.125, 0.051, 0.056, x, 0),
                (0.154, 0.054, 0.064, x, 0.004),
                (0.22, 0.053, 0.066, x, 0.002),
                (0.298, 0.054, 0.062, x * 0.95, -0.004),
                (0.361, 0.057, 0.068, x * 0.92, -0.012),
                (0.367, 0.058, 0.065, x * 0.92, -0.012),
                (0.402, 0.053, 0.063, x * 0.90, -0.012),
                (0.49, 0.046, 0.054, x * 0.84, -0.015),
                (0.555, 0.041, 0.046, x * 0.78, -0.01),
                (0.69, 0.035, 0.041, x * 0.69, -0.004),
                (0.889, 0.027, 0.039, x * 0.56, 0),
                (0.976, 0.022, 0.031, x * 0.46, 0),
            ],
            striped(
                [
                    "1b1420",
                    "261824",
                    "302633",
                    "251d2b",
                    "302633",
                    "211823",
                    "47313a",
                    "221725",
                    "251528",
                    "2a1c30",
                    "482532",
                    "492635",
                    "331726",
                ],
                4,
                0.11,
            ),
            leg,
            m.n(18, 9),
        )

        # Radially shaped toe box with a separate sole and heel.
        def shoe(i, a, p):
            p[:, 0] += sign * np.maximum(0, p[:, 2]) * 0.23
            p[:, 1] += 0.017 * ramp(i, 0, 3) * np.maximum(0.0, np.cos(a)) ** 4

        m.loft(
            [
                (0, 0.064, 0.125, x, 0.054),
                (0.016, 0.067, 0.127, x, 0.054),
                (0.027, 0.066, 0.126, x, 0.054),
                (0.039, 0.065, 0.123, x, 0.052),
                (0.056, 0.063, 0.114, x, 0.047),
                (0.067, 0.06, 0.098, x, 0.036),
                (0.085, 0.055, 0.075, x, 0.015),
                (0.112, 0.051, 0.062, x, 0.006),
                (0.14, 0.052, 0.059, x, 0),
            ],
            striped(["110e1b", "17121d", "50323a", "201724", "382331", "342431", "25192b", "251c28", "211725"], 2, 0.09),
            foot,
            m.n(24, 12),
            shoe,
        )
        rim(m, (x * 0.92, -0.01), 0.061, 0.071, 0.371, 0.018, leg, skew=0.009, n=m.n(20, 10))
        rim(m, (x, 0), 0.055, 0.065, 0.151, 0.012, leg, "af753c", n=m.n(18, 9))


def coat(m, royal):
    m.section = "coat and lining"
    # The folded inner robe continues under the sash. Outer panels flare
    # towards the back and terminate in a free hem well away from both wrists.
    steps = m.n(56, 28)
    rows = [
        (0.278, 0.235, 0.159),
        (0.297, 0.235, 0.156),
        (0.346, 0.225, 0.147),
        (0.492, 0.211, 0.134),
        (0.684, 0.194, 0.127),
        (0.832, 0.180, 0.119),
        (0.956, 0.170, 0.111),
        (1.075, 0.146, 0.1),
    ]

    def shape(i, a, p):
        amp = 1.0 - i / (len(rows) - 1)
        p[:, 1] += 0.051 * amp**2 * np.abs(np.sin(a)) ** 1.8
        pleat = 1 + amp * (0.048 * np.cos(a * 12) + 0.016 * np.cos(a * 6))
        p[:, 0] *= pleat
        p[:, 2] = p[:, 2] * pleat - 0.019 * amp

    inner = "381923" if royal else "701526"
    m.loft(rows, striped([INK, inner, inner, inner, inner, inner, inner, INK], 12, 0.27), skirt, steps, shape, False)
    main = "231d2b" if royal else "9d1726"
    dark = "130f1d" if royal else "560e21"

    # Outside mantle, continuously wound from one front edge around the back.
    def dress(h, a, outset=0):
        k = 1 - h
        w = 0.161 + 0.134 * k**0.82
        d = 0.109 + 0.087 * k
        q = a + 0.025 * np.sin(4 * a) * k
        fold = (0.007 * np.cos(12 * q) + 0.004 * np.cos(6 * q)) * k
        return (
            (w + fold + outset) * sin(q),
            1.041 - 0.75 * k + k**3 * (0.068 * sin(q) ** 2 - 0.055 * max(-cos(q), 0.0)),
            (d + fold + outset) * cos(q) - 0.032 * k,
        )

    height = [0, 0.006, 0.016, 0.047, 0.061, 0.071, 0.115, 0.143, 0.152, 0.158, 0.176, 0.28, 0.48, 0.66, 0.80, 0.918, 0.97, 1]
    if m.low:
        height = [0, 0.014, 0.06, 0.073, 0.14, 0.145, 0.156, 0.18, 0.34, 0.62, 0.86, 1]
    ga = m.n(86, 40)

    def line(h, a):
        cut = 0.38 - 0.115 * h
        return cut + (TAU - 2 * cut) * a

    def panel_color(h, a):
        if h < 0.006:
            return colour(INK)
        if h < 0.071:
            return colour(LIGHT if 0.016 <= h <= 0.047 else GOLD if 0.006 <= h < 0.06 else BRONZE)
        if h < 0.143:
            return colour(dark)
        if h < 0.158:
            return colour(GOLD)
        if h < 0.176:
            return colour(BRONZE)
        v = 0.92 + 0.117 * cos(a * 12) - 0.085 * cos(a * 6) + 0.042 * sin(2 * a)
        return mix(main, dark, 0.24 * ramp(h, 0.72, 1)) * v

    p = []
    cols = []
    for h in height:
        angles = [line(h, u) for u in np.linspace(0, 1, ga + 1)]
        p.append([dress(h, a, 0.002 if h < 0.071 else 0) for a in angles])
        cols.append([panel_color(h, a) for a in angles])
    m.grid(p, cols, skirt)
    edge_height = np.linspace(0, 1, m.n(26, 12))
    for sign in (-1, 1):
        # Raised gold binding either side with a black lining.
        for theta, r, color, offset in [(0.022, 0.016, INK, 0.001), (0.029, 0.011, GOLD, 0.011), (0.087, 0.004, BRONZE, 0.007)]:
            if theta == 0.087 and m.low:
                continue
            strand(m, [dress(h, sign * (line(h, 0) + theta), offset) for h in edge_height], r, color, skirt)
        if not m.low:
            for a in (0.58, 1.35, 2.1, 2.93):
                strand(m, [dress(h, sign * a, 0.003) for h in [0.055, 0.08, 0.113, 0.146]], 0.0033, GOLD, skirt)
            for a in (0.92, 1.87, 2.78):
                strand(m, [dress(h, sign * a, 0.001) for h in height[8:]], 0.0026, dark, skirt)
    for h, r, tint in [(0, 0.0065, INK), (0.063, 0.0045, GOLD), (0.155, 0.0035, GOLD)]:
        strand(m, [dress(h, line(h, u), 0.003) for u in np.linspace(0, 1, ga + 1)], r, tint, skirt)
    # Restrained tone-on-tone embroidery. Each stroke follows the pleats.
    # A long top taper keeps the figure readable even in the overhead view.
    if not m.low:
        for sign in (-1, 1):
            for index, a in enumerate((0.66, 1.12, 1.71, 2.25, 2.72)):
                peak = 0.41 - (index % 2) * 0.098
                for direction in [-1, 1]:
                    path = []
                    for t in np.linspace(0, 1, 10):
                        angle = a + direction * 0.125 * sin(pi * t) ** 1.15 + 0.055 * sin(pi * t * 2)
                        path.append(dress(0.174 + t * (peak - 0.174), sign * angle, 0.003))
                    strand(m, path, np.linspace(0.0043, 0.0009, len(path)), "66513c" if royal else "bf4625", skirt)
    m.section = "fitted jacket"
    body = [
        (0.947, 0.163, 0.106),
        (0.999, 0.158, 0.105),
        (1.055, 0.157, 0.102),
        (1.105, 0.171, 0.112),
        (1.14, 0.186, 0.121),
        (1.19, 0.176, 0.117),
        (1.27, 0.184, 0.128),
        (1.34, 0.192, 0.137),
        (1.402, 0.222, 0.153),
        (1.462, 0.239, 0.155),
        (1.505, 0.248, 0.135),
        (1.536, 0.208, 0.112),
        (1.557, 0.135, 0.099),
        (1.574, 0.086, 0.083),
    ]

    def fabric(i, a, p):
        u = (p[:, 1] - 1.09) / 0.46
        f = (0.003 * np.cos(8 * a + u * 1.1) + 0.003 * np.sin(11 * a - u * 2)) * np.maximum(0.0, 1 - u)
        p[:, 2] += f * np.cos(a)
        p[:, 2] += 0.01 * (1.0 - np.cos(2.0 * a)) * 0.5 * np.cos(a)

    m.loft(
        body,
        striped([dark, dark, main, dark, main, main, main, main, main, main, main, dark, dark, INK], 8, 0.13),
        trunk,
        m.n(40, 22),
        fabric,
    )

    def mantle(h, u):
        y, w, d = body[h]
        return w * sin(u), y, d * cos(u) + 0.008

    mid = "7a1326" if royal else "841827"
    for sign in (-1, 1):
        # Flat lapels conform to the thorax, with a folded edge and piped trim.
        for side in (0, pi):
            aa = np.linspace(0, 0.676, m.n(12, 6))
            ids = range(3, len(body) - 1)
            p = [[mantle(h, side + sign * a) for a in aa] for h in ids]
            for row in p:
                for j, (x, y, z) in enumerate(row):
                    row[j] = (x, y, z + (0.007 if side == 0 else -0.022))
            c = np.array([mix(mid, dark, 0.36 * float(k >= 10)) for k in ids])
            m.grid(p, c[:, None, :], trunk, reverse=sign < 0)
            for shift, rr, color in [(0, 0.011, INK), (0.005, 0.0078, GOLD)]:
                strand(
                    m,
                    [(x, y, z + (1 if side == 0 else -1) * (0.004 + shift)) for x, y, z in [row[-1] for row in p]],
                    rr,
                    color,
                    trunk,
                )
    # Layered horizontal chest bindings.
    for y, thick in [(1.48, 0.008), (1.444, 0.006)]:
        aa = np.linspace(-0.671, 0.671, m.n(21, 9))
        strand(m, [(0.239 * sin(a), y - 0.035 * cos(2 * a), 0.158 * cos(a) + 0.017) for a in aa], thick + 0.003, INK, "chest")
        strand(m, [(0.239 * sin(a), y - 0.035 * cos(2 * a), 0.158 * cos(a) + 0.021) for a in aa], thick, GOLD, "chest")

    # Traced border motifs sit above the velvet facing.
    def chestmark(x, y):
        w, d = [np.interp(y, [r[0] for r in body], [r[k] for r in body]) for k in (1, 2)]
        return x, y, d * (1 - (x / w) ** 2) ** 0.5 + 0.019

    for s in (-1, 1):
        for i in range(2):
            velv = "bd4133" if not royal else "9d3837"
            path = [
                chestmark(s * x, y)
                for x, y in [
                    [0.002, 1.225 - i * 0.034],
                    [0.035, 1.238 - i * 0.036],
                    [0.065, 1.268 - i * 0.037],
                    [0.073, 1.306 - i * 0.04],
                    [0.089, 1.34 - i * 0.054],
                    [0.11, 1.355 - i * 0.055],
                ]
            ]
            strand(m, path, [0.002, 0.003, 0.004, 0.004, 0.002, 0.0008], velv, trunk)
    path = [
        chestmark(x, y)
        for x, y in [(-0.004, 1.25), (-0.025, 1.269), (-0.027, 1.29), (-0.009, 1.325), (0.018, 1.35), (0.014, 1.375)]
    ]
    strand(m, path, [0.003, 0.009, 0.009, 0.007, 0.004, 0.0005], "c54c2f" if not royal else "ae6041", trunk)
    m.section = "sash"
    m.loft(
        [(0.991, 0.17, 0.118), (1.021, 0.17, 0.117), (1.087, 0.176, 0.12), (1.113, 0.179, 0.119)],
        striped("4d0f1b", 9, 0.12),
        trunk,
        m.n(32, 14),
    )
    for i, base in enumerate([1.001, 1.028, 1.060, 1.090]):
        taper = [-0.007, 0.008, 0.013, 0.004]
        w = 0.165 + 0.003 * i
        c = ["310b17", "761327", "8c1821", "410c1b"]

        def pleat(j, a, p):
            p[:, 1] += 0.011 * np.cos(a * 2 + i * 0.74) + 0.008 * np.sin(3 * a)

        sect = [(base - 0.010 + 0.012 * j, w + v, 0.116 + v) for j, v in enumerate(taper)]
        m.loft(sect, striped(c, 6, 0.12), trunk, m.n(32, 16), pleat, False)
    # Belt clasp, lozenge and flame-shaped centre.
    for q, z, c in [(1, 0.133, BRONZE), (0.84, 0.141, GOLD), (0.63, 0.145, "5b1722")]:
        m.cord(
            [(-0.048 * q, 1.052, z), (0, 1.052 + 0.051 * q, z), (0.048 * q, 1.052, z), (0, 1.052 - 0.051 * q, z)],
            0.007,
            c,
            trunk,
            sides=m.n(7, 4),
            closed=True,
            axis=(0, 0, 1),
        )
    strand(
        m,
        [(0, 1.027, 0.149), (-0.008, 1.045, 0.15), (0.005, 1.064, 0.15), (0, 1.081, 0.149)],
        [0.003, 0.01, 0.006, 0.001],
        LIGHT,
        trunk,
    )


def arms(m, royal):
    for sign, side in [(1, "L"), (-1, "R")]:
        upper, fore, hand = ["%s_%s" % (p, side) for p in ("upperarm", "forearm", "hand")]

        def arm(x, y, z):
            if y < 1:
                return blend(hand, fore, ramp(y, 0.852, 0.937))
            if y < 1.36:
                return blend(fore, upper, ramp(y, 1.14, 1.255))
            return blend(upper, "chest", 0.52 * ramp(y, 1.4, 1.568) * ramp(abs(x), 0.31, 0.15))

        m.section = "sleeves"
        base = "252131" if royal else "931624"
        dark = "131322" if royal else "4a0f1d"

        # The arm has a continuous roped sleeve, a gathered elbow and a fitted wrist.
        # A long vambrace covers the transition into the hand.
        def pos(y):
            return sign * (0.307 - 0.031 * ramp(y, 1.27, 1.5) - 0.027 * ramp(y, 1.15, 0.85)), 0.031 - 0.042 * ramp(y, 1.05, 1.36)

        sleeve = [
            (0.865, 0.045, 0.044),
            (0.89, 0.047, 0.045),
            (1.04, 0.068, 0.071),
            (1.086, 0.072, 0.077),
            (1.104, 0.083, 0.086),
            (1.13, 0.089, 0.092),
            (1.158, 0.085, 0.092),
            (1.177, 0.077, 0.085),
            (1.207, 0.08, 0.079),
            (1.23, 0.073, 0.081),
            (1.319, 0.072, 0.084),
            (1.369, 0.08, 0.091),
            (1.432, 0.093, 0.092),
            (1.492, 0.091, 0.088),
            (1.518, 0.073, 0.068),
            (1.545, 0.043, 0.039),
        ]

        def fold(i, a, p):
            if 4 <= i <= 9:
                p[:, 1] += 0.011 * np.sin(a * 2 + 1.57 * i)
                p[:, 0] += 0.007 * np.sin(3 * a + 0.3 * i)

        m.loft(
            [(y, w, d, *pos(y)) for y, w, d in sleeve],
            striped([dark, base, dark, dark, base, base, base, dark, base, dark, base, base, dark, dark, dark, dark], 7, 0.13),
            arm,
            m.n(23, 11),
            fold,
        )
        m.section = "bracers"
        m.loft(
            [(y, r, r * 1.04, *pos(y)) for y, r in [(0.869, 0.051), (0.903, 0.054), (1.04, 0.072), (1.096, 0.081)]],
            striped(["261e29", "382c36", "29212d", "110e19"], 6, 0.21),
            arm,
            m.n(18, 10),
        )
        for y, r, thick, c in [
            (0.879, 0.052, 0.014, GOLD),
            (0.904, 0.055, 0.006, BRONZE),
            (1.084, 0.081, 0.017, GOLD),
            (1.061, 0.078, 0.008, BRONZE),
            (1.342, 0.083, 0.012, GOLD),
        ]:
            if m.low and thick < 0.009:
                continue
            rim(m, pos(y), r + 0.0025, r * 1.045 + 0.0025, y, thick, arm, c, n=m.n(18, 10))
        # Two inlaid chevrons meet on the outside of each bracer.
        for center in [0.93, 0.982]:
            points = []
            for a in np.linspace(-1.85, 1.85, m.n(21, 9)):
                y = center + 0.049 * abs(a)
                x, z = pos(y)
                r = 0.054 + (y - 0.9) * 0.145
                points.append((x + sign * (r + 0.003) * sin(a + 0.22), y, z + (r + 0.005) * cos(a + 0.22)))
            strand(m, points, 0.004, GOLD, arm)
        for a in [1.32, -1.32]:
            line = []
            for y in [0.88, 0.919, 1.02, 1.085]:
                x, z = pos(y)
                r = 0.054 + (y - 0.90) * 0.14
                line.append((x + sign * (r + 0.002) * sin(a + 0.22), y, z + (r + 0.005) * cos(a + 0.22)))
            strand(m, line, 0.0038, GOLD, arm)
        m.section = "hands"
        x = sign * 0.28
        # The palm is oval in plan. Each curled digit is a continuous tapered
        # sweep with its own knuckle and rounded end, all attached to the hand.
        m.loft(
            [
                (0.786, 0.032, 0.037, x, 0.040),
                (0.804, 0.036, 0.044, x, 0.041),
                (0.834, 0.031, 0.043, x, 0.038),
                (0.861, 0.026, 0.035, x, 0.034),
                (0.883, 0.028, 0.034, x, 0.032),
                (0.90, 0.030, 0.038, x, 0.032),
            ],
            striped(["b37457", "d99671", "e8ab83", "e5a984", "a96546", SKIN], 5, 0.035),
            arm,
            m.n(18, 9),
        )
        for i in range(4):
            t = (i - 1.5) * 0.0205
            top = 0.806 - 0.005 * abs(i - 1)
            length = (0.065, 0.072, 0.071, 0.066)[i]
            z = 0.04 + t
            m.cord(
                [
                    (x + sign * 0.007, top, z),
                    (x + sign * 0.013, top - 0.024, z),
                    (x - sign * 0.002, top - length * 0.78, z + 0.002),
                    (x - sign * 0.022, top - length * 0.94, z + 0.002),
                    (x - sign * 0.038, top - length * 0.85, z + 0.003),
                ],
                [0.012, 0.012, 0.0112, 0.009, 0.005],
                [rgb(c) for c in ("c18362", "e9ae88", "e2a583", "c58b67", "b3755a")],
                hand,
                m.n(8, 5),
            )
        m.cord(
            [
                (x - sign * 0.006, 0.842, 0.067),
                (x - sign * 0.024, 0.817, 0.076),
                (x - sign * 0.034, 0.797, 0.083),
                (x - sign * 0.028, 0.774, 0.084),
                (x - sign * 0.025, 0.770, 0.084),
            ],
            [0.015, 0.018, 0.014, 0.011, 0.006],
            SKIN,
            hand,
            m.n(10, 6),
        )

        # Carved gold dart on the centre of each greave.
        foot_joint = "shin_" + side
        path = [
            (sign * 0.172, 0.279, 0.055),
            (sign * 0.172, 0.236, 0.065),
            (sign * 0.174, 0.190, 0.069),
            (sign * 0.178, 0.16, 0.063),
        ]
        m.cord(path, [0.002, 0.007, 0.004, 0.001], BRONZE, foot_joint, m.n(7, 4), 0.65)
        m.section = "pauldrons"

        def shoulder(x, y, z):
            return blend("chest", upper, 0.52 * ramp(abs(x), 0.14, 0.41))

        # A rigid-looking arched plate over a second scale, with a folded lip.
        # The gold perimeter follows the same arch as the shell on all sides.
        def platept(u, t, layer, offset=0):
            mid = sin(u * pi)
            main = layer == 0
            x = 0.112 + u * 0.265 if main else 0.20 + u * 0.155
            y = 1.552 - u * 0.014 - 0.114 * mid if main else 1.427 - 0.026 * u - 0.055 * mid
            dz = 0.124 + 0.029 * mid - 0.046 * u if main else 0.084 + 0.019 * mid - 0.027 * u
            theta = pi * t
            x += 0.015 * u * sin(theta)
            return (
                sign * x,
                y + ((0.057 + 0.099 * mid) if main else (0.082 + 0.039 * mid)) * sin(theta) + offset * 0.5,
                (dz + offset) * cos(theta) - 0.006,
            )

        for layer in (1, 0):
            nu, nv = m.n(20, 9), m.n(18, 9)
            # Inside and outside facets with contrasting warm reflections.
            for off, flip in [(0, False), (-0.012, True)]:
                if m.low and flip:
                    continue
                pp = []
                cc = []
                for u in np.linspace(0, 1, nu + 1):
                    line = []
                    c = []
                    for t in np.linspace(0, 1, nv + 1):
                        line.append(platept(u, t, layer, off))
                        hi = 0.07 + 0.61 * exp(-(((t - 0.37) / 0.24) ** 2)) + 0.18 * exp(-(((t - 0.72) / 0.1) ** 2))
                        c.append(colour("390f18") if flip else mix("181220", "4f3934", hi * 0.92))
                    pp.append(line)
                    cc.append(c)
                m.grid(pp, cc, shoulder, reverse=(sign == 1) ^ flip)
            for t in [0, 1]:
                path = [platept(u, t, layer, 0.004) for u in np.linspace(0, 1, nu + 1)]
                strand(m, path, 0.016 if layer == 0 else 0.012, INK, shoulder)
                path2 = [platept(u, t, layer, 0.012) for u in np.linspace(0, 1, nu + 1)]
                strand(m, path2, 0.010 if layer == 0 else 0.008, "dc993c" if royal else GOLD, shoulder)
                if layer == 0 and not m.low:
                    strand(
                        m,
                        [platept(u, 0.062 if t == 0 else 0.938, layer, 0.004) for u in np.linspace(0, 1, nu + 1)],
                        0.0024,
                        "ae7133",
                        shoulder,
                    )
            for end in [0, 1]:
                path = [platept(end, t, layer, 0.001) for t in np.linspace(0, 1, nv + 1)]
                strand(m, path, 0.009 if end else 0.006, GOLD if layer == 0 else BRONZE, shoulder)
            # Cover the end of each arched pauldron with a smaller inner
            # scale. Its folded rim remains visible in true profile.
            if layer == 0:
                arch = np.linspace(0.0, 1.0, nv + 1)
                rib = np.array([platept(1, t, 0, -0.002) for t in arch])
                p = []
                for h in [0, 0.08, 0.23, 0.49, 0.79, 1]:
                    edge = rib.copy()
                    edge[:, 0] += sign * (0.002 - 0.035 * (1 - h))
                    edge[:, 1] -= 0.078 * (1.0 - h)
                    edge[:, 2] *= 0.84 + 0.16 * h
                    p.append(edge)
                swatches = np.array([rgb(t) for t in (BRONZE, GOLD, "221929", "2d2028", "372c38", "211824")])
                m.grid(p, swatches[:, None], shoulder, reverse=sign < 0)
            if not m.low and layer == 0:
                for u in [0.12, 0.87]:
                    x, y, z = platept(u, 0.12, 0, 0.002)
                    m.loft(
                        [(y - 0.009, 0.003, 0.003, x, z), (y, 0.01, 0.012, x, z), (y + 0.009, 0.003, 0.004, x, z)],
                        GOLD,
                        shoulder,
                        8,
                    )


def collar(m):
    m.section = "collar and neck"

    def neck(x, y, z):
        return blend("chest", "neck", ramp(y, 1.526, 1.681))

    m.loft(
        [
            (1.503, 0.084, 0.085, 0, 0.01),
            (1.548, 0.081, 0.092, 0, 0.016),
            (1.627, 0.068, 0.071, 0, 0.033),
            (1.702, 0.076, 0.082, 0, 0.041),
        ],
        striped(["66241f", "905337", "bf7459", "d89973"], 1, 0.07),
        neck,
        m.n(28, 14),
    )

    def collar_point(t, a, k=0):
        v = abs(sin(a / 2))
        return (
            (0.122 - 0.020 * t + k) * sin(a),
            1.469 + 0.122 * t + 0.036 * v + 0.043 * sin(a) ** 2 - 0.041 * cos(a) * t,
            (0.168 - 0.068 * t + k) * cos(a),
        )

    for sign in (-1, 1):
        pp = []
        cc = []
        for t in [0, 0.16, 0.46, 0.74, 0.85, 0.96, 1]:
            aa = np.linspace(0.014 + t * 0.51, pi, m.n(17, 9)) * sign
            pp.append([collar_point(t, a) for a in aa])
            cc.append(np.array([mix("42121d", "9e2831", 0.58 + 0.21 * cos(a)) for a in aa]))
        m.grid(pp, cc, neck, reverse=sign < 0)
        for t in [0, 1]:
            strand(m, [collar_point(t, a, 0.003) for a in np.linspace(0.014 + t * 0.51, pi, m.n(18, 8)) * sign], 0.007, GOLD, neck)
        # Diagonal binding sits immediately over the inner tunic.
        path = [
            (0, 1.416, 0.179),
            (0.035 * sign, 1.476, 0.169),
            (0.063 * sign, 1.54, 0.127),
            (0.094 * sign, 1.577, 0.099),
            (0.102 * sign, 1.61, 0.043),
        ]
        strand(m, path, 0.017, INK, neck)
        strand(m, [(x, y, z + 0.008) for x, y, z in path], 0.011, GOLD, neck)


def face(m):
    """Match the supplied base portrait to one contoured face. The UV outline
    runs along cheek, chin and beard. Sides and rear have independent depth.
    The second outfit shares this face instead of a different skull."""
    m.section = "portrait"
    # row in a 512-square portrait, extent from centre in px, depth at midline,
    # depth at the temples. Extra rings isolate lips, chin, orbit and hairline.
    profile = [
        (374, 2, 0.140, 0.137),
        (362, 14, 0.145, 0.128),
        (349, 26, 0.149, 0.111),
        (334, 35, 0.151, 0.093),
        (322, 42, 0.147, 0.079),
        (307, 51, 0.142, 0.065),
        (293, 58, 0.144, 0.059),
        (280, 63, 0.146, 0.047),
        (269, 67, 0.144, 0.037),
        (257, 70, 0.141, 0.032),
        (250, 72, 0.137, 0.033),
        (242, 73, 0.136, 0.030),
        (233, 74, 0.136, 0.029),
        (222, 75, 0.135, 0.029),
        (210, 75, 0.135, 0.022),
        (203, 75, 0.134, 0.021),
        (197, 75, 0.134, 0.021),
        (190, 74, 0.138, 0.022),
        (183, 73, 0.141, 0.024),
        (177, 73, 0.142, 0.025),
        (166, 73, 0.141, 0.026),
        (148, 72, 0.137, 0.027),
        (133, 68, 0.133, 0.029),
        (119, 65, 0.125, 0.031),
        (105, 58, 0.112, 0.033),
        (92, 44, 0.099, 0.037),
    ]
    if m.low:
        profile = [profile[i] for i in [0, 2, 4, 6, 7, 9, 10, 11, 13, 15, 17, 19, 21, 23, 25]]
    p = []
    uv = []
    for py, w, front, temple in profile:
        x = np.sin(np.linspace(-pi / 2, pi / 2, m.n(45, 23)))
        dx = x * w
        y = np.full(len(x), 1.74 - (py - 200) * 0.00094)
        z = temple + (front - temple) * np.maximum(0, 1 - x * x) ** 0.38

        # The orbital wall curbs the eye sockets. Add a bridge, tip, nostril
        # wings, angled cheekbones, lower lip, jaw and tapering beard.
        def g(cy, sy, cx, sx):
            return np.exp(-(((py - cy) / sy) ** 2) - ((abs(dx) - cx) / sx) ** 2)

        z += 0.013 * g(222, 40, 0, 10) + 0.026 * g(242, 15, 0, 14) + 0.008 * g(247, 8, 14, 9)
        z -= 0.009 * g(201, 14, 37, 21)
        z += 0.006 * g(181, 12, 39, 26) + 0.010 * g(228, 24, 51, 17)
        z += 0.004 * g(278, 7, 0, 33) + 0.008 * g(313, 13, 0, 22)
        z -= 0.004 * g(294, 7, 0, 25)
        p.append(np.stack((dx * 0.00118, y, z), -1))
        uv.append(np.stack(((256 + dx) / 512, np.full(len(x), py / 512)), -1))
    m.grid(p, "ffffff", "head", uv=uv)
    # Back of the jaw and skull. Separate ears avoid duplicating a portrait
    # edge at grazing angles. The hair cap overlaps only the temple seam.
    rear = []
    for py, w, front, temple in profile:
        a = np.linspace(pi / 2, 3 * pi / 2, m.n(25, 11))
        back = max(-0.077, temple - (0.006 + 0.108 * ramp(py, 374, 267)))
        rear.append(
            np.stack(
                (w * 0.00118 * np.sin(a), np.full(len(a), 1.74 - (py - 200) * 0.00094), temple + (temple - back) * np.cos(a)), -1
            )
        )
    colors = [mix("1e1522", "ba7858", ramp(py, 311, 237)) for py, w, f, t in profile]
    m.grid(rear, np.array(colors)[:, None, :], "head")
    for s in (-1, 1):
        m.loft(
            [
                (1.701, 0.005, 0.009, s * 0.085, 0.025),
                (1.717, 0.013, 0.012, s * 0.091, 0.025),
                (1.744, 0.016, 0.018, s * 0.092, 0.022),
                (1.76, 0.013, 0.014, s * 0.091, 0.02),
                (1.765, 0.005, 0.008, s * 0.091, 0.019),
            ],
            striped(["a3654a", "c58761", "dc9b70", "e8ae81", "c18158"], 1, 0.09),
            "head",
            m.n(12, 7),
        )
        if not m.low:
            strand(m, [(s * 0.102, 1.719, 0.03), (s * 0.108, 1.742, 0.028), (s * 0.099, 1.756, 0.028)], 0.0026, "8b4738", "head")
        # Trim the beard at its side plane.
        if not m.low:
            ids = [0, 2, 4, 5, 6, 7, 9, 11]
            strand(
                m,
                [(s * (profile[i][1] * 0.00118 - 0.0003), 1.74 - (profile[i][0] - 200) * 0.00094, profile[i][3]) for i in ids],
                [0.001, 0.0035, 0.004, 0.004, 0.003, 0.003, 0.002, 0.001],
                HAIR,
                "head",
            )


def hair(m, royal):
    m.section = "hair"

    def locks(x, y, z):
        return blend("chest", "head", ramp(y, 1.47, 1.735))

    # Gathered hair with a widow's peak above the brows. Back locks overlap
    # in depth so the silhouette still reads when the head turns.
    haircap = [
        (1.700, 0.089, 0.092, 0, 0.013),
        (1.735, 0.095, 0.102, 0, 0.018),
        (1.771, 0.099, 0.108, 0, 0.019),
        (1.804, 0.098, 0.114, 0, 0.015),
        (1.825, 0.089, 0.102, 0, 0.007),
        (1.843, 0.071, 0.091, 0, -0.006),
        (1.855, 0.05, 0.07, 0, -0.023),
        (1.864, 0.022, 0.035, 0, -0.026),
    ]

    def sweep(i, a, p):
        f = np.maximum(0.0, np.cos(a))
        p[:, 1] += 0.108 * f**1.65 * (1.0 - i / 7) ** 1.8
        p[:, 1] -= 0.015 * f**46 * (1.0 - i / 7) ** 2
        p[:, 2] += 0.027 * f**4 * (1.0 - i / 7) ** 1.3
        p[:, 0] *= 1 + 0.016 * np.cos(18 * a - 0.25 * i)
        p[:, 2] += 0.002 * np.cos(18 * a - 0.25 * i)

    m.loft(
        haircap,
        striped(["161220", "201a26", "2b2030", "251d2c", "382b35", "292031", "231b28", "17121f"], 18, 0.37),
        "head",
        m.n(56, 24),
        sweep,
        False,
    )
    for s in (-1, 1):
        # Locks beside the cheeks narrow independently below the shoulder.
        path = [
            (s * 0.084, 1.778, 0.073),
            (s * 0.084, 1.743, 0.058),
            (s * 0.087, 1.690, 0.064),
            (s * 0.093, 1.624, 0.091),
            (s * 0.108, 1.562, 0.127),
            (s * 0.119, 1.50, 0.157),
            (s * 0.123, 1.430, 0.17),
            (s * 0.119, 1.362, 0.173),
            (s * 0.117, 1.299, 0.17),
            (s * 0.103, 1.255, 0.165),
        ]
        radii = [0.009, 0.008, 0.01, 0.012, 0.013, 0.013, 0.012, 0.009, 0.006, 0.0009]
        m.cord(path, radii, "1e1724", locks, m.n(11, 6), 0.61, axis=(1, 0, 0))
        if not m.low:
            m.cord(
                [(x - s * 0.002, y, z + r * 0.56) for (x, y, z), r in zip(path, radii)], np.array(radii) * 0.147, "51404a", locks, 5
            )
    layers = m.n(13, 7)
    for j in range(layers):
        h = j / (layers - 1) * 2 - 1
        length = (0.78 if royal else 0.55) - 0.156 * abs(h) ** 1.67 + 0.025 * cos(14 * h)
        # Spine and shoulders carry the lower locks in a deep bow.
        path = []
        widths = []
        for t in (0, 0.12, 0.27, 0.46, 0.64, 0.78, 0.90, 0.965, 1.0):
            x = (
                h
                * (0.041 + (0.138 if royal else 0.075) * ramp(t, 0, 0.56) * (0.99 + 0.11 * cos(t * 5)))
                * (0.99 - 0.18 * ramp(t, 0.70, 1.0))
                + 0.009 * sin(7 * h + t * 4) * t
            )
            z = -0.053 - (0.159 if royal else 0.139) * ramp(t, 0, 0.72) + 0.043 * h * h * t - 0.019 * sin(pi * t)
            z -= 0.040 * ramp(t, 0, 0.32) * (1 - 0.83 * abs(h))
            if t > 0.7:
                z -= 0.009 * (1 - abs(h))
            path.append((x, 1.815 - length * t, z))
            widths.append((0.020 if m.low else 0.014) + (0.030 if royal else 0.022) * sin(pi * t) ** 0.78)
        widths[-2] *= 0.48
        widths[-1] = 0.0011
        weights = lambda x, y, z: blend("chest", "head", ramp(y, 1.46, 1.75)) if y > 1.315 else trunk(x, y, z)
        m.cord(path, widths, mix("1a1520", "382832", 0.24 + 0.19 * cos(j * 2.7)), weights, m.n(10, 6), 0.70, axis=(1, 0, 0))
        if not m.low:
            m.cord(
                [(x - 0.005, y, z - 0.69 * r) for (x, y, z), r in zip(path, widths)],
                np.array(widths) * 0.085,
                "46323a",
                weights,
                5,
                0.65,
            )
    # Fine, swept bands at the temples. The part stays on the skull.
    if not m.low:
        for sign in (-1, 1):
            for i in range(7):
                aa = 0.12 + i * 0.215
                path = []
                for t in np.linspace(0, 1, 7):
                    y = 1.795 + 0.052 * t - 0.031 * sin(aa) ** 2 * (1 - t)
                    a = aa + 0.51 * t
                    x = (0.098 - 0.031 * t**2) * sin(a)
                    z = 0.013 + (0.128 - 0.012 * t - 0.028 * t * t) * cos(a) - 0.014 * t
                    path.append((x * sign, y, z))
                strand(m, path, [0.001, 0.002, 0.003, 0.003, 0.003, 0.002, 0.0008], "362836", "head")
    if not royal:
        m.loft(
            [
                (1.815, 0.026, 0.032, 0, -0.043),
                (1.838, 0.047, 0.05, 0, -0.046),
                (1.881, 0.054, 0.056, 0, -0.045),
                (1.908, 0.044, 0.045, 0, -0.045),
                (1.921, 0.021, 0.027, 0, -0.045),
            ],
            striped(["191420", "271a23", "392631", "30202a", "211723"], 11, 0.35),
            "head",
            m.n(32, 14),
        )
        rim(m, (0, -0.046), 0.049, 0.056, 1.852, 0.021, "head", GOLD)
        for s in (-1, 1):
            m.cord(
                [(0, 1.856, 0.006), (s * 0.071, 1.86, 0.008), (s * 0.093, 1.871, 0.009)],
                [0.005, 0.006, 0.001],
                GOLD,
                "head",
                m.n(10, 5),
            )
        m.loft(
            [
                (1.847, 0.011, 0.01, 0, 0.032),
                (1.858, 0.023, 0.013, 0, 0.034),
                (1.877, 0.022, 0.013, 0, 0.029),
                (1.897, 0.013, 0.008, 0, 0.024),
                (1.916, 0.002, 0.003, 0.004, 0.019),
            ],
            striped([BRONZE, GOLD, "ef7e23", "ffc94b", LIGHT], 4, 0.18),
            "head",
            m.n(15, 9),
        )


def crown(m):
    m.section = "crown"
    # A brow band and a pair of individually overlapping feathers. The
    # tips rake backward and the intersections are buried in the plumes.
    m.loft(
        [
            (1.777, 0.101, 0.121, 0, 0.012),
            (1.784, 0.103, 0.124, 0, 0.012),
            (1.811, 0.104, 0.119, 0, 0.012),
            (1.817, 0.101, 0.114, 0, 0.012),
        ],
        striped([INK, "9b521e", "ebaa47", "6f361e"], 12, 0.16),
        "head",
        m.n(38, 18),
    )
    for y, d in [(1.783, 0.127), (1.813, 0.121)]:
        rim(m, (0, 0.012), 0.103, d, y, 0.009, "head")
    for s in (-1, 1):
        for i in range(7):
            k = i / 6
            path = []
            r = []
            for t in np.linspace(0, 1, m.n(8, 5)):
                x = 0.017 + 0.119 * t + 0.014 * sin(pi * t) + 0.011 * (1 - k) * t
                y = 1.806 + 0.016 * k + (0.021 + 0.10 * k) * t * t - 0.008 * (1.0 - k) * sin(t * pi)
                z = 0.133 - 0.104 * t**1.36 - 0.014 * k + 0.018 * sin(t * pi)
                path.append((x * s, y, z))
                r.append(0.0012 + 0.014 * (1.0 - t) + 0.0065 * sin(pi * t))
            m.cord(
                path,
                r,
                [mix("7c3b1c", "ffd260", 0.16 + 0.77 * t - 0.1 * (i % 2)) for t in np.linspace(0, 1, len(path))],
                "head",
                m.n(9, 5),
                0.5,
                axis=(0, 1, 0),
            )
            if not m.low or i % 2 == 0:
                m.cord(
                    [(x, y + 0.004, z + q * 0.5) for (x, y, z), q in zip(path, r)], np.array(r) * 0.138, LIGHT, "head", m.n(5, 3)
                )
    # The central crest has its own keel, neck, brow and downturned beak.
    m.loft(
        [
            (1.755, 0.002, 0.003, 0, 0.143),
            (1.784, 0.019, 0.012, 0, 0.145),
            (1.801, 0.018, 0.016, 0, 0.143),
            (1.821, 0.026, 0.018, 0, 0.144),
            (1.843, 0.023, 0.017, 0, 0.139),
            (1.868, 0.013, 0.014, 0, 0.144),
            (1.886, 0.019, 0.018, -0.003, 0.149),
            (1.899, 0.014, 0.013, -0.009, 0.149),
            (1.903, 0.006, 0.009, -0.012, 0.15),
        ],
        striped([BRONZE, GOLD, "82451c", "d68828", GOLD, LIGHT, GOLD, LIGHT, BRONZE], 6, 0.175),
        "head",
        m.n(19, 10),
    )
    m.cord(
        [(-0.006, 1.894, 0.16), (-0.019, 1.889, 0.168), (-0.035, 1.886, 0.169), (-0.041, 1.877, 0.17)],
        [0.008, 0.01, 0.006, 0.001],
        GOLD,
        "head",
        m.n(10, 5),
    )
    m.cord([(-0.011, 1.891, 0.165), (-0.016, 1.891, 0.167)], [0.0024, 0.0025], INK, "head", m.n(8, 4))


def build(source, out, low, royal):
    m = Mesh(source, low)
    # This cut was measured on the supplied 1.92 m rigs. Fail early when
    # someone substitutes an unrelated rig for the same pack id.
    landmarks = {"hips": 0.960, "chest": 1.344, "head": 1.77, "hand_L": 0.87, "hand_R": 0.87, "foot_L": 0.115, "foot_R": 0.115}
    for joint, expected_y in landmarks.items():
        if joint not in m.joints or abs(m.pivots[m.joints[joint], 1] - expected_y) > 0.025:
            raise ValueError(f"{source}: adjust the pattern for {joint} before building")
    legs(m)
    coat(m, royal)
    arms(m, royal)
    collar(m)
    face(m)
    hair(m, royal)
    if royal:
        crown(m)
    m.export(out, PACK / "champions/ozai/base/icon.png")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    if args.source.resolve() == args.output.resolve():
        parser.error("Choose a separate output directory so the supplied rigs remain available")
    args.output.mkdir(exist_ok=True, parents=True)
    for royal in (False, True):
        for low in (False, True):
            name = "ozai" + ("__phoenix_king" if royal else "") + ("_lod" if low else "") + ".glb"
            build(args.source / name, args.output / name, low, royal)


if __name__ == "__main__":
    main()
