#!/usr/bin/env python3
"""[U-710] The fountain's guardian spirit as each team sees it (its own team: raava_spirit, the enemy: vaatu_spirit) as real Blender
models (tools/art/world_kit.py, the helpers of mode_models.py) → resourcepacks/default/models3d/<id>.glb (tools/art/glb_export.py,
docs/RENDER3D.md "Asset format").

    EM_GPU=1 python3 tools/art/spirit_models.py [id,id]     (both when none given; one Blender run per model; EM_LOCK=<file>: each
                                                             run waits for the shared test lock)

Ids: raava_spirit (the light one: a glowing white body, light-blue swirl lines and edges, a gold diamond eye and crest tip),
vaatu_spirit (its negative image: a crimson and black body, red-orange lines, deep purple edges and barbs, sharper swept wing tips, a
serrated trailing edge, two horns, an orange-red eye). An original low-poly design in the painted style of the other map things,
inspired by the show's look: a flat kite / manta body (4 m wingspan, 2.7 m long) hovering 2 m over a faint glow disc, a pointed
crest at the front with a diamond eye mark, the wing edges curving into points, raised glowing lines on the top (an edge line along
each wing, a swirl on each wing flowing out to the tip, a spine with two chevrons: read from a top-down camera), two long trailing
ribbon tendrils (about 3.5 m) and four short side ones. The origin is at the foot point under the body's back half (the box's middle
stays over it with the tendrils trailing), the front to −y; no team colour (each team is shown its own model).

Joints: body (the hover), head (the crest and the eye: the bars sit over it), wing1_L/R, wing2_L/R (each wing bends at two hinges
along y), tail_L0 … 5 / tail_R0 … 5 (the long tendrils), side_L0_0 … 2 … side_R1_2 (the short ones). glb_export.bake_atlas gives
every part one joint; afterwards the wing membrane and the ribbons are re-weighted by position across their hinges (smooth_skin), so
they bend in curves instead of breaking at the joints.
Clips (keys, seconds — slower and with more keys than world_models.GLB_ACTIONS, for a slow float and smooth waves): idle (24, 2.0: a
slow bob, the wings breathing, the tendrils swaying), walk (24, 1.0: a manta glide — the wings undulate, the tendrils ripple in a
travelling wave), attack (24, 1.0: it rears back, then lunges, snaps its wing edges down and whips the two long tendrils over its
back and down in front of its head; the strike, furthest out, at key 10 = 42 %: the game's kStrikeAt).
"""
import json
import math
import os
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))

from mode_models import facet, pivot  # noqa: E402  (the shared helpers of the animated map things)
from world_models import GLB_TEAM_MATS  # noqa: E402

MODELS = ["raava_spirit", "vaatu_spirit"]
ANIMS = ["idle", "walk", "attack"]
ACTIONS = {"idle": (24, 2.0), "walk": (24, 1.0), "attack": (24, 1.0)}  # (keys, seconds: one key per frame or two at 24 fps)
STRIKE_KEY = 10  # the attack's strike: key 10 of 24 = 0.417 of the clip (src/client/world3d.cpp kStrikeAt = 0.42)
TEX = 1024
HALF = 2.0  # half the wingspan (m)
Y0, Z0 = -0.65, 2.0  # the body's middle: in front of the origin (the tendrils trail 3.5 m behind it), hovering 2 m up
H1, B1, H2, B2 = 0.55, 0.25, 1.25, 0.3  # the wing hinges (|x|) and how wide each bend is blended (± m)
ROWS = (0.0, 0.07, 0.17, 0.3, 0.44, 0.58, 0.71, 0.83, 0.93, 1.0)  # the chord rows of the body (0 = the front edge); the first and
#                                                                     last strip of the top are the glowing edge band

# (glowing colours stay dark, no channel over ~0.42: the game adds colour × glow × 2.5 (mesh.frag), brighter ones turn white;
# emit 2 = full glow, the white hide glows a little to read at night). spiky: the sharper shape; ribbon: the tendrils' top material
LOOKS = {
    "raava_spirit": {"spiky": 0.0, "ribbon": "hide", "mats": {
        "hide": ((0.78, 0.83, 0.88), 0.45), "outer": ((0.72, 0.8, 0.88), 0.45), "belly": ((0.42, 0.52, 0.64), 0.3),
        "edge": ((0.1, 0.32, 0.42), 2.2), "line": ((0.05, 0.27, 0.42), 2.6), "mark": ((0.42, 0.29, 0.05), 2.6),
        "eye": ((0.42, 0.31, 0.07), 3.0), "ring": ((0.06, 0.16, 0.24), 0.5)}},
    "vaatu_spirit": {"spiky": 1.0, "ribbon": "outer", "mats": {
        "hide": ((0.24, 0.025, 0.035), 0.0), "outer": ((0.04, 0.028, 0.032), 0.0), "belly": ((0.03, 0.02, 0.024), 0.0),
        "edge": ((0.13, 0.02, 0.36), 1.8), "line": ((0.42, 0.11, 0.02), 2.6), "mark": ((0.17, 0.02, 0.42), 2.2),
        "eye": ((0.42, 0.15, 0.02), 3.0), "ring": ((0.2, 0.03, 0.06), 0.5)}},
}


# ---------------------------------------------------------------- the body's shape (body-local metres: x across, y back, z up)
def edges(s, spiky):
    """the wing's front and back edge (y) at s = |x| / HALF (0 … 1): a pointed nose, a swept front edge, a concave back edge to a
    pointed tail; both meet at the wing tip (further back on the spiky one)"""
    tip = 0.15 + 0.22 * spiky
    yf = -1.0 + (1.0 + tip) * s ** 1.5 - 0.35 * max(0.0, 1 - s / 0.14) ** 2
    yb = 1.1 - (1.1 - tip) * (1 - (1 - s) ** 2)
    return yf, yb


def thick(s):
    """the body's thickness at s: a domed middle (the torso), thin wings"""
    return 0.025 + 0.3 * math.exp(-(s / 0.2) ** 2)


def lift(s, spiky):
    """the wing's rise at s (a shallow V, the tips curling up)"""
    return 0.16 * s ** 2 + (0.14 - 0.1 * spiky) * s ** 6


def lens(c):
    """the section's thickness over the chord (0 front … 1 back): thickest a little in front of the middle"""
    return math.sin(math.pi * min(1.0, max(0.0, c)) ** 0.85) ** 0.75


def chord_at(x, y, spiky):
    s = min(1.0, abs(x) / HALF)
    yf, yb = edges(s, spiky)
    return s, (y - yf) / max(1e-3, yb - yf)


def top(x, y, spiky):
    """the top surface's height at (x, y)"""
    s, c = chord_at(x, y, spiky)
    return lift(s, spiky) + 0.62 * thick(s) * lens(c)


def B(x, y, z):
    """body-local → model coordinates"""
    return (x, Y0 + y, Z0 + z)


def ramp(e0, e1, x):
    u = min(1.0, max(0.0, (x - e0) / (e1 - e0)))
    return u * u * (3 - 2 * u)


def ease(x):
    return ramp(0.0, 1.0, x)


def tail_path(u, sx):
    """a long tendril's rest path (model coordinates, u = 0 at its root under the tail … 1 at its end): both flow back in the same
    gentle S (ribbons in a breeze, not a pair of horns), drifting a little apart and drooping"""
    return B(sx * (0.3 + 0.12 * u) + 0.38 * math.sin(1.7 * math.pi * u) * u ** 0.8, 0.7 + 3.3 * u, -0.01 - 0.5 * u ** 1.4 + 0.1 * math.sin(2 * math.pi * u))


def pose_values(anim, t):
    """the pose at t (0 … 1) of a clip: the body's offset (by back, bz up, m) and turn (pitch: + = nose down, roll), the head's nod,
    the wings' flap (+ = up; 1 inner, 2 outer), the outer wings' twist, their sweep (+ = back), the long tendrils' joints (tail_x: + =
    curl up, tail_z: sideways; splay: their roots spread), the short ones' joints (side_x) — radians"""
    rad = math.radians
    W = 2 * math.pi * t
    p = {"by": 0.0, "bz": 0.0, "pitch": 0.0, "roll": 0.0, "nod": 0.0, "flap1": 0.0, "flap2": 0.0, "twist2": 0.0, "sweep": 0.0,
         "splay": 0.0, "tail_x": [0.0] * 6, "tail_z": [0.0] * 6, "side_x": [0.0] * 3}
    if anim == "walk":  # a manta glide: the wings undulate, the tendrils ripple in a travelling wave
        p.update(bz=0.05 * math.sin(2 * W), pitch=rad(5) + rad(2) * math.sin(W), roll=rad(2) * math.sin(W + 0.5), nod=rad(2) * math.sin(W - 1.0),
                 flap1=rad(14) * math.sin(W), flap2=rad(22) * math.sin(W - 0.9), twist2=rad(9) * math.sin(W - 1.7),
                 tail_x=[rad(12 + 2 * i) * math.sin(W - 1.05 * i - 1.2) for i in range(6)], tail_z=[rad(5) * math.sin(W - 1.05 * i) for i in range(6)],
                 side_x=[rad(14) * math.sin(W - 1.1 * i - 1.4) for i in range(3)])
    elif anim == "attack":  # rear back (to key 6), whip forward (the strike at STRIKE_KEY), recoil and recover
        T = STRIKE_KEY / ACTIONS["attack"][0]
        if t <= 0.25:
            wind, hit = ease(t / 0.25), 0.0
            lunge = hit
        elif t <= T:
            x = (t - 0.25) / (T - 0.25)
            wind, hit = 1 - x * x, x * x
            lunge = hit
        else:  # (the body recoils at once while the tendrils uncurl: their tips are never further out than at the strike)
            x = (t - T) / (1 - T)
            wind, hit = 0.0, 1 - ease(x)
            lunge = (1 - x) ** 2
        p.update(by=0.4 * wind - 0.9 * lunge, bz=0.3 * wind - 0.3 * hit, pitch=-rad(22) * wind + rad(24) * hit, nod=-rad(5) * wind + rad(5) * hit,
                 flap1=rad(26) * wind - rad(24) * hit, flap2=rad(30) * wind - rad(34) * hit, sweep=rad(14) * wind - rad(16) * hit,
                 tail_x=[rad(a) * wind + rad(b) * hit for a, b in zip((40, 25, 20, 15, 12, 8), (110, 70, 0, 0, 20, 40))], splay=rad(12) * hit,
                 side_x=[rad(25) * wind - rad(20) * hit, rad(15) * wind - rad(10) * hit, rad(10) * wind])
    else:  # idle: a slow bob, the wings breathing, the tendrils swaying
        p.update(bz=0.09 * math.sin(W), pitch=rad(2.5) * math.sin(W - 0.9), roll=rad(2) * math.sin(W + 1.1), nod=rad(3) * math.sin(W - 1.5),
                 flap1=rad(6) * math.sin(W - 0.6), flap2=rad(9) * math.sin(W - 1.2), tail_x=[rad(6) * math.sin(W - 0.75 * i) for i in range(6)],
                 tail_z=[rad(4) * math.sin(W - 0.75 * i + 1.3) for i in range(6)], side_x=[rad(8) * math.sin(W - 0.9 * i - 0.4) for i in range(3)])
    return p


# ---------------------------------------------------------------- parts
def kite(k, name, spiky, mats, n=24):
    """the body: a closed lens-sectioned wing over the whole span (n columns a side, the ROWS along the chord), the tips closed to a
    point; mats = (hide: the middle's top, outer: the outer wings' top, belly: the underside, edge: the glowing edge band and tips)"""
    import bmesh
    import bpy
    me = bpy.data.meshes.new(name)
    bm = bmesh.new()
    K = len(ROWS) - 1
    loops = []
    for i in range(-n + 1, n):
        x, s = HALF * i / n, abs(i) / n
        yf, yb = edges(s, spiky)
        if spiky and 0.2 < s < 0.92:  # a serrated back edge: a spike every 4 columns
            yb += 0.17 * spiky * (0.0, 0.5, 1.0, 0.5)[abs(i) % 4] * min(1.0, (0.92 - s) / 0.15)
        th, z0 = thick(s), lift(s, spiky)
        tops = [bm.verts.new(B(x, yf + c * (yb - yf), z0 + 0.62 * th * lens(c))) for c in ROWS]
        bots = [bm.verts.new(B(x, yf + c * (yb - yf), z0 - 0.38 * th * lens(c))) for c in ROWS[1:-1]]
        loops.append((s, tops + bots[::-1]))

    def mat_of(kk, s):
        if kk >= K:
            return 2
        if kk in (0, K - 1) or s > 0.88:
            return 3
        return 0 if s < 0.5 else 1
    for (sa, a), (sb, b) in zip(loops, loops[1:]):
        for kk in range(2 * K):
            bm.faces.new((a[kk], b[kk], b[(kk + 1) % (2 * K)], a[(kk + 1) % (2 * K)])).material_index = mat_of(kk, max(sa, sb))
    yt = edges(1.0, spiky)[0]
    for sx, (_, lp) in ((-1, loops[0]), (1, loops[-1])):  # the wing tips
        tip = bm.verts.new(B(sx * HALF, yt, lift(1.0, spiky)))
        for kk in range(2 * K):
            bm.faces.new((lp[kk], lp[(kk + 1) % (2 * K)], tip)).material_index = 3
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(me)
    bm.free()
    ob = k._obj(name, me, mats[0], smooth=True)
    for m in mats[1:]:
        me.materials.append(m)
    return ob


def ribbon(k, name, pts, widths, thick_, mats, twist=None, tip=0.1):
    """a flat ribbon through the points (model coordinates): a flat hexagonal section widths[i] wide, thick_[i] thick, lying flat
    (turned by twist[i] about its length), closed at the root and running out to a point `tip` past the last point;
    mats = (top, edge: the slanted sides, seen from above as a border, belly)"""
    import bmesh
    import bpy
    from mathutils import Vector
    me = bpy.data.meshes.new(name)
    bm = bmesh.new()
    P = [Vector(p) for p in pts]
    n = len(P)
    rings = []
    for i, p in enumerate(P):
        t = (P[min(i + 1, n - 1)] - P[max(i - 1, 0)]).normalized()
        side = t.cross(Vector((0, 0, 1)))
        side = side.normalized() if side.length > 1e-4 else Vector((1, 0, 0))
        up = side.cross(t)
        a = twist[i] if twist else 0.0
        sd, u = side * math.cos(a) + up * math.sin(a), up * math.cos(a) - side * math.sin(a)
        w, h = widths[i] / 2, thick_[i] / 2
        rings.append([bm.verts.new(p + q) for q in (sd * w, sd * (w * 0.5) + u * h, -sd * (w * 0.5) + u * h, -sd * w,
                                                    -sd * (w * 0.5) - u * h, sd * (w * 0.5) - u * h)])
    side_mat = (1, 0, 1, 1, 2, 1)  # (the section's six sides: edge, top, edge, edge, belly, edge)
    for a, b in zip(rings, rings[1:]):
        for kk in range(6):
            bm.faces.new((a[kk], a[(kk + 1) % 6], b[(kk + 1) % 6], b[kk])).material_index = side_mat[kk]
    bm.faces.new(list(reversed(rings[0]))).material_index = 2
    end = bm.verts.new(P[-1] + (P[-1] - P[-2]).normalized() * tip)
    for kk in range(6):
        bm.faces.new((rings[-1][kk], rings[-1][(kk + 1) % 6], end)).material_index = 1
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(me)
    bm.free()
    ob = k._obj(name, me, mats[0], smooth=True)
    for m in mats[1:]:
        me.materials.append(m)
    return ob


def gem(k, name, length, w, h, d, loc, m):
    """a flat diamond (an eye mark): `length` along y, w wide, h up, d down, faceted"""
    import bmesh
    import bpy
    me = bpy.data.meshes.new(name)
    bm = bmesh.new()
    vs = [bm.verts.new(p) for p in ((0, -length / 2, 0), (w / 2, 0, 0), (0, length / 2, 0), (-w / 2, 0, 0), (0, 0, h), (0, 0, -d))]
    for i in range(4):
        bm.faces.new((vs[i], vs[(i + 1) % 4], vs[4]))
        bm.faces.new((vs[(i + 1) % 4], vs[i], vs[5]))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(me)
    bm.free()
    return facet(k._obj(name, me, m, loc))


def dense(xy, step=0.07):
    """a polyline [(x, y), …] cut into pieces about `step` long (its corners kept)"""
    out = [xy[0]]
    for (x0, y0), (x1, y1) in zip(xy, xy[1:]):
        n = max(1, math.ceil(math.hypot(x1 - x0, y1 - y0) / step))
        out += [(x0 + (x1 - x0) * j / n, y0 + (y1 - y0) * j / n) for j in range(1, n + 1)]
    return out


def strip(k, name, xy, r, m, spiky, keep=None):
    """a raised glowing line lying on the body's top through body-local points [(x, y), …]; keep = (c0, c1): its points held
    between these chord fractions (clear of the edge lines)"""
    pts = []
    for x, y in dense(xy):
        if keep:
            s, c = chord_at(x, y, spiky)
            yf, yb = edges(s, spiky)
            y = yf + min(keep[1], max(keep[0], c)) * (yb - yf)
        pts.append(B(x, y, top(x, y, spiky) + 0.45 * r))
    n = len(pts)
    return k.tube(name, pts, [r * min(1.0, 0.4 + 0.6 * min(i, n - 1 - i) / 3) for i in range(n)], m, v=6)


def curve(pts_fn, n, joints):
    """a path sampled evenly by its length: the points [n + 1] and the joint heads at 0, 1/joints, …, (joints − 1)/joints of it plus
    its end (model coordinates)"""
    from mathutils import Vector
    fine = [Vector(pts_fn(i / 400)) for i in range(401)]
    acc = [0.0]
    for a, b in zip(fine, fine[1:]):
        acc.append(acc[-1] + (b - a).length)

    def at(frac):
        want = frac * acc[-1]
        for j in range(1, len(acc)):
            if acc[j] >= want:
                f = (want - acc[j - 1]) / max(1e-9, acc[j] - acc[j - 1])
                return fine[j - 1].lerp(fine[j], f)
        return fine[-1].copy()
    return [at(i / n) for i in range(n + 1)], [at(i / joints) for i in range(joints)] + [fine[-1].copy()], acc[-1]


# ---------------------------------------------------------------- the model
def spirit(k, mid):
    """inside Blender: the spirit `mid` under world_kit's root. Returns (the pose function, the skin's chains for smooth_skin)"""
    import bpy
    from mathutils import Vector
    L = LOOKS[mid]
    spiky = L["spiky"]
    M = {key: k.mat(key, rgb, rough=0.35, emit=emit, vary=0.06 if emit else 0.12, grain=3.0) for key, (rgb, emit) in L["mats"].items()}
    world = {"root": Vector((0, 0, 0))}

    def joint(name, parent, p):
        e = pivot(name, parent, tuple(Vector(p) - world[parent.name]))
        world[name] = Vector(p)
        return e

    def hang(e, *parts):
        """parts made in place (model coordinates) hung under the joint e (no joint is turned at rest: only its place counts)"""
        for p in parts:
            p.parent = e
            p.location = Vector(p.location) - world[e.name]

    # a faint ring of glow on the ground under it (still: on the root; a solid disc read as a plate)
    k.ring("glow_ring", 0.95, 0.022, (0, Y0, 0.012), M["ring"], seg=32, tube=4)
    body = joint("body", k._root, B(0, 0, 0))
    parts = [kite(k, "kite", spiky, (M["hide"], M["outer"], M["belly"], M["edge"]))]
    # the raised lines on the top: an edge line along each wing's front and back, a swirl on each wing flowing out to the tip, a
    # spine with two chevrons (the spiky one: angular)
    r = 0.036
    per_turn = 5 if spiky else 16
    steps = 8 if spiky else 24  # (the spiky one's lines: a few straight pieces)

    def along_edge(sx, c, s0, s1):  # a line at chord fraction c from s0 to s1
        return [(sx * s * HALF, edges(s, spiky)[0] + c * (edges(s, spiky)[1] - edges(s, spiky)[0])) for s in [s0 + (s1 - s0) * j / steps for j in range(steps + 1)]]
    for sx in (-1, 1):
        sd = "L" if sx > 0 else "R"
        parts.append(strip(k, f"lead_{sd}", along_edge(sx, 0.11, 0.1, 0.94), r, M["line"], spiky))
        parts.append(strip(k, f"trail_{sd}", along_edge(sx, 0.89, 0.14, 0.9), r, M["line"], spiky))
        yf, yb = edges(0.475, spiky)
        cx, cy, r0, r1, turns = 0.95, (yf + yb) / 2, 0.05, 0.27, 1.3
        nn = max(5, int(turns * per_turn))
        sw = []
        for j in range(nn + 1):
            u = j / nn
            a = -math.pi / 2 - (1 - u) * turns * 2 * math.pi
            sw.append((sx * (cx + (r0 + (r1 - r0) * u) * math.cos(a)), cy + (r0 + (r1 - r0) * u) * math.sin(a)))
        ex, ey = sw[-1]
        tx, ty = sx * 0.9 * HALF, sum(edges(0.9, spiky)) / 2
        for j in range(1, 9 if not spiky else 4):  # the tail: flowing out to the wing tip
            u = j / (8 if not spiky else 3)
            sw.append(((1 - u) ** 2 * ex + 2 * u * (1 - u) * (ex + sx * 0.4) + u * u * tx, (1 - u) ** 2 * ey + 2 * u * (1 - u) * (ey + 0.05) + u * u * ty))
        parts.append(strip(k, f"swirl_{sd}", sw, r, M["line"], spiky, keep=(0.24, 0.76)))
    parts.append(strip(k, "spine", [(0, -0.42), (0, 1.0)], r, M["line"], spiky))
    for i, y0 in enumerate((0.2, 0.58)):
        pts = [(-0.5, y0 + 0.32), (0, y0), (0.5, y0 + 0.32)] if spiky else [(x, y0 + 0.32 * (x / 0.5) ** 2) for x in [-0.5 + j / 8 for j in range(9)]]
        parts.append(strip(k, f"chevron{i}", pts, r * 0.9, M["line"], spiky))
    hang(body, *parts)
    # the head: the diamond eye with its outline, the crest pointing forward (a gold tip; the spiky one: two horns)
    ye = -0.78
    head = joint("head", body, B(0, ye, top(0, ye, spiky)))
    zt = top(0, ye, spiky)
    ring = dense([(0, ye - 0.29), (0.19, ye), (0, ye + 0.29), (-0.19, ye), (0, ye - 0.29)], 0.06)
    hp = [gem(k, "eye", 0.38, 0.24, 0.09, 0.03, B(0, ye, zt + 0.01), M["eye"]),
          k.tube("eye_ring", [B(x, y, top(x, y, spiky) + 0.02) for x, y in ring], [0.026] * len(ring), M["line"], v=5)]
    zc = top(0, -1.1, spiky)
    crest = k.cyl("crest", 0.14, 0.0, 0.5, B(0, -1.1, zc - 0.03), M["outer"] if spiky else M["hide"], v=6, bevel=0, rot=(math.pi / 2 + 0.1, 0, 0))
    crest.scale = (1.0, 0.5, 1.0)
    tipm = k.cyl("crest_tip", 0.07, 0.0, 0.24, B(0, -1.52, zc - 0.07), M["mark"], v=6, bevel=0, rot=(math.pi / 2 + 0.1, 0, 0))
    tipm.scale = (1.0, 0.6, 1.0)
    hp += [crest, tipm]
    if spiky:  # two horns curving forward and out
        for sx in (-1, 1):
            z = top(sx * 0.2, -0.95, spiky)
            hp.append(k.tube(f"horn{sx}", [B(sx * 0.2, -0.95, z - 0.02), B(sx * 0.3, -1.15, z + 0.12), B(sx * 0.42, -1.32, z + 0.2), B(sx * 0.5, -1.45, z + 0.18)],
                             [0.07, 0.05, 0.025, 0.004], M["mark"], v=6))
    hang(head, *hp)
    # the wings: two hinges along y each side
    wing1, wing2 = {}, {}
    for sx in (-1, 1):
        sd = "L" if sx > 0 else "R"
        wing1[sx] = joint(f"wing1_{sd}", body, B(sx * H1, 0, lift(H1 / HALF, spiky)))
        wing2[sx] = joint(f"wing2_{sd}", wing1[sx], B(sx * H2, 0, lift(H2 / HALF, spiky)))
    chains = []
    ribbon_mats = (M[L["ribbon"]], M["edge"], M["belly"])
    # the two long tendrils from the back (tail_path)
    tails = {}
    for sx in (-1, 1):
        sd = "L" if sx > 0 else "R"
        pts, heads, length = curve(lambda u, sx=sx: tail_path(u, sx), 32, 6)
        es, parent = [], body
        for i in range(6):
            parent = joint(f"tail_{sd}{i}", parent, heads[i])
            es.append(parent)
        u = [i / 32 for i in range(33)]
        rib = ribbon(k, f"tail_{sd}", pts, [(0.27 - 0.05 * spiky) * (1 - 0.65 * v) + 0.03 for v in u],
                     [0.06 - 0.035 * v for v in u], ribbon_mats, twist=[0.35 * math.sin(1.7 * math.pi * v + 0.5) for v in u], tip=0.16)
        hang(es[0], rib)
        if spiky:  # a barb at the end
            d = (pts[-1] - pts[-2]).normalized()
            hang(es[-1], ribbon(k, f"tail_barb_{sd}", [pts[-1] - d * 0.06, pts[-1] + d * 0.12, pts[-1] + d * 0.3], [0.06, 0.34, 0.1], [0.05, 0.05, 0.03],
                                (M["mark"], M["mark"], M["belly"]), tip=0.16))
        chains.append(([e.name for e in es], heads))
        tails[sx] = es
    # the short side tendrils from the back edge (the inner pair on the body, the outer on the inner wings)
    sides = {}
    for sx in (-1, 1):
        sd = "L" if sx > 0 else "R"
        sides[sx] = []
        for j, (s, ang, ln, w0) in enumerate(((0.27, 0.35, 1.45, 0.21), (0.46, 0.66, 1.1, 0.18))):
            yb = edges(s, spiky)[1]
            root = Vector(B(sx * s * HALF, yb - 0.1, lift(s, spiky)))

            def path(u, root=root, ang=ang, ln=ln, sx=sx):
                return root + Vector((sx * ln * (math.sin(ang) * u + 0.15 * u * u), ln * math.cos(ang) * u, -0.28 * ln * u ** 1.5))
            pts, heads, length = curve(path, 14, 3)
            es, parent = [], (body if j == 0 else wing1[sx])
            for i in range(3):
                parent = joint(f"side_{sd}{j}_{i}", parent, heads[i])
                es.append(parent)
            u = [i / 14 for i in range(15)]
            hang(es[0], ribbon(k, f"side_{sd}{j}", pts, [w0 * (1 - v) ** 0.7 + 0.02 for v in u], [0.04 - 0.02 * v for v in u], ribbon_mats,
                               twist=[sx * 0.3 * v for v in u], tip=0.1 + 0.08 * spiky))
            if spiky:
                d = (pts[-1] - pts[-2]).normalized()
                hang(es[-1], ribbon(k, f"side_barb_{sd}{j}", [pts[-1] - d * 0.04, pts[-1] + d * 0.08, pts[-1] + d * 0.2], [0.04, 0.2, 0.06], [0.04, 0.04, 0.02],
                                    (M["mark"], M["mark"], M["belly"]), tip=0.1))
            chains.append(([e.name for e in es], heads))
            sides[sx].append(es)
    rest = body.location.copy()

    def posed(anim, f, n):  # (pose_values on the joints)
        p = pose_values(anim, f / n)
        body.location = rest + Vector((0, p["by"], p["bz"]))
        body.rotation_euler = (p["pitch"], p["roll"], 0)
        head.rotation_euler = (p["nod"], 0, 0)
        for sx in (-1, 1):
            wing1[sx].rotation_euler = (0, -sx * p["flap1"], sx * p["sweep"])  # (the left wing is +x: −y turn lifts it)
            wing2[sx].rotation_euler = (p["twist2"], -sx * p["flap2"], sx * p["sweep"] * 0.5)
            for i, e in enumerate(tails[sx]):
                e.rotation_euler = (p["tail_x"][i], 0, p["tail_z"][i] + (sx * p["splay"] if i == 0 else 0.0))
            for es in sides[sx]:
                for i, e in enumerate(es):
                    e.rotation_euler = (p["side_x"][i], 0, 0)
        bpy.context.view_layer.update()
    return posed, chains


def smooth_skin(body, chains):
    """after bake_atlas (every part weighted 1 to its joint): the wing membrane (and the lines on it) blended body → wing1 → wing2
    by |x| across the hinges, each ribbon blended between its neighbouring joints by where it lies along the chain (chains: [(joint
    names, their heads + the end), …]) — smooth bends instead of breaks"""
    me = body.data
    names = {g.index: g.name for g in body.vertex_groups}
    for name in ["wing1_L", "wing2_L", "wing1_R", "wing2_R"] + [n for jn, _ in chains for n in jn]:  # (a joint no part hangs on has none yet)
        if body.vertex_groups.get(name) is None:
            body.vertex_groups.new(name=name)
    groups = {g.name: g for g in body.vertex_groups}
    member = {}
    for v in me.vertices:
        for g in v.groups:
            if g.weight > 0:
                member.setdefault(names[g.group], []).append(v.index)

    def put(i, ws, clear):
        for name in clear:
            if ws.get(name, 0.0) > 1e-4:
                groups[name].add([i], ws[name], "REPLACE")
            else:
                groups[name].remove([i])
    for i in member.get("body", []):
        x = me.vertices[i].co.x
        a, b = ramp(H1 - B1, H1 + B1, abs(x)), ramp(H2 - B2, H2 + B2, abs(x))
        if a > 0:
            sd = "L" if x > 0 else "R"
            put(i, {"body": 1 - a, f"wing1_{sd}": a - b, f"wing2_{sd}": b}, ("body", f"wing1_{sd}", f"wing2_{sd}"))
    for jn, pts in chains:
        n = len(jn)
        for i in member.get(jn[0], []):
            p = me.vertices[i].co
            best = (1e9, 0, 0.0)
            for j in range(n):
                a, d = pts[j], pts[j + 1] - pts[j]
                f = min(1.0, max(0.0, (p - a).dot(d) / max(1e-9, d.length_squared)))
                dist = (a + d * f - p).length
                if dist < best[0]:
                    best = (dist, j, f)
            _, j, f = best
            if f < 0.5 and j > 0:
                ws = {jn[j]: 0.5 + f, jn[j - 1]: 0.5 - f}
            elif f >= 0.5 and j < n - 1:
                ws = {jn[j]: 1.5 - f, jn[j + 1]: f - 0.5}
            else:
                ws = {jn[j]: 1.0}
            put(i, ws, jn)


def blender_main():
    import bpy
    import glb_export
    import world_kit as k
    job = json.load(open(sys.argv[sys.argv.index("--") + 1]))
    glb_export.scene(samples=24)
    root = k.root()
    posed, chains = spirit(k, job["id"])
    joints = {o.name: o for o in bpy.context.scene.objects if o.type == "EMPTY" and o != root}
    body = glb_export.bake_atlas(root, job["tex"], os.path.join(job["out"], "atlas.png"), GLB_TEAM_MATS, joints)
    smooth_skin(body, chains)
    glb_export.export(job["glb"], body, glb_export.rig(body, joints, {a: (*ACTIONS[a], posed) for a in job["anims"]}))


def main():
    import make_models as mm
    only = set(filter(None, (sys.argv[1] if len(sys.argv) > 1 else "").split(",")))
    for mid in MODELS:  # each built from scratch in its own Blender
        if only and mid not in only:
            continue
        work = mm.WORK / "spirits" / mid
        work.mkdir(parents=True, exist_ok=True)
        job = {"id": mid, "out": str(work), "glb": str(mm.MODELS3D / f"{mid}.glb"), "tex": TEX, "anims": ANIMS}
        (work / "job.json").write_text(json.dumps(job))
        mm.blender_glb(["blender", "-b", "--factory-startup", "-P", str(HERE / "spirit_models.py"), "--", str(work / "job.json")], mid)


if __name__ == "__main__":
    try:
        import bpy  # noqa: F401  (inside Blender)
        blender_main()
    except ImportError:
        main()
