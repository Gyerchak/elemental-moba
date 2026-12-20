"""[U-667] Closed ring meshes for an upright front view with hanging or spread arms.

Measurements are fractions of standing height, increasing from sole to crown.
An ambiguous silhouette must leave the relief builder's inputs unchanged.
"""
import numpy as np


class Unsupported(ValueError):
    """The drawing cannot be separated into sections reliably."""


def _span(indices, tolerance):
    if not len(indices):
        return indices
    groups = np.split(indices, np.where(np.diff(indices) > tolerance)[0] + 1)
    return max(groups, key=len)


def _smooth(a):
    # Reject isolated ink spikes, then soften the remaining grid steps.
    rows = np.lib.stride_tricks.sliding_window_view(np.pad(a, 2, mode="edge"), 5)
    return np.convolve(np.pad(np.median(rows, axis=1), 1, mode="edge"), [.25, .5, .25], mode="valid")


class _Mesh:
    def __init__(self):
        self.vertices, self.faces, self.parts = [], [], []

    def section(self, part, sides, z, left, right, cy, ry, power):
        """One closed shell. Keep tight spacing at bends and thin trim."""
        if len(z) < 4 or np.any(right <= left) or np.any(ry <= 0):
            raise Unsupported("degenerate cross-section")
        shape = np.column_stack((left, right, cy, ry))
        kept = [0]
        for j in range(2, len(z)):
            i = kept[-1]
            error = np.abs(shape[j - 1] - (shape[j] + shape[j - 2]) / 2)
            if z[j] - z[i] > .014 or error.max() > .0016:
                kept.append(j - 1)
        kept.append(len(z) - 1)
        theta = np.arange(sides) * (2 * np.pi / sides)
        c, s = np.cos(theta), np.sin(theta)
        first = len(self.vertices)
        for i in kept:
            base = len(self.vertices)
            x = (left[i] + right[i]) / 2 + (right[i] - left[i]) / 2 * np.sign(c) * abs(c)**power
            y = cy[i] + ry[i] * np.sign(s) * abs(s)**power
            self.vertices.extend(zip(x, y, np.full(sides, z[i])))
            if i:
                for k in range(sides):
                    a, b = base + k, base + (k + 1) % sides
                    self.faces.append((a - sides, b - sides, b, a))
        for ring, i in ((first, 0), (len(self.vertices) - sides, -1)):
            pole = len(self.vertices)
            self.vertices.append(((left[i] + right[i]) / 2, cy[i], z[i]))
            for k in range(sides):
                a, b = ring + k, ring + (k + 1) % sides
                self.faces.append((b, a, pole) if i == 0 else (a, b, pole))
        self.parts.extend([part] * (len(self.vertices) - first))


def build(front, prof, height, joints, torso):
    """Fit the two sleeves first. Their inside seams delimit the chest below the shoulders."""
    rows = slice(front["bottom"], front["top"] - 1 if front["top"] else None, -1)
    mask = front["mask"][rows]
    n = len(mask)
    if n < 80 or not mask.any(axis=1).all():
        raise Unsupported("too few complete rows")
    z = (np.arange(n) + .5) / n
    z[0], z[-1] = 0., 1.
    cy = prof["yc"][rows] / height
    side = prof.get("side_half")
    if side is not None:
        side = side[rows] / height
    x = (np.arange(mask.shape[1]) + .5 - front["mid"]) / n
    edges = [((np.where(np.diff(np.r_[False, row, False]))[0] - front["mid"]) / n).reshape(-1, 2)
             for row in mask]
    left = np.array([e[0, 0] for e in edges])
    right = np.array([e[-1, 1] for e in edges])
    if np.max(right - left) > 1.05 or np.median((right - left)[z > .88]) > .26:
        raise Unsupported("expected an upright figure with a distinct head")
    axis = mask[:, np.argmin(abs(x))]
    if not axis[(z > .5 * torso) & (z < .76 * torso)].all():
        raise Unsupported("off-centre torso")
    mesh = _Mesh()
    J, arms = joints.copy(), {}
    shoulder = J["upperarm_R"][0][2] / height
    for part, (name, sign, edge) in enumerate((("R", -1, left), ("L", 1, right)), 1):
        outside = sign * edge
        inner, flank = np.zeros(n), np.zeros(n)
        for i, e in enumerate(edges):
            # Several detached fingers can appear on one scanline.
            # If the legs split above the wrist, start at the near thigh.
            body = np.flatnonzero(e[:, 0] < 0) if sign < 0 else np.flatnonzero(e[:, 1] > 0)
            if len(body):
                k = body[-1] if sign < 0 else body[0]
                if sign < 0 and k > 0:
                    inner[i], flank[i] = -e[k - 1, 1], -e[k, 0]
                elif sign > 0 and k + 1 < len(e):
                    inner[i], flank[i] = e[k + 1, 0], e[k, 1]
        free = ((z > .34 * torso) & (z < shoulder) & (flank > .028) &
                (inner > .055) & (outside - inner < .16))
        gap = _span(np.flatnonzero(free), max(2, round(.018 * n)))
        if len(gap) < .064 * n or z[gap[0]] > shoulder - .16:
            raise Unsupported(f"cannot trace the {name} sleeve to the hand")
        start, seam = gap[0], gap[-1]
        # A long prop alongside a thigh would otherwise become part of it.
        below = (z < z[start]) & (z > .22) & (flank > .035) & (outside - flank > .04)
        if below.sum() > .032 * n or np.any(outside[max(0, start - n // 25):start] > flank[start] + .065):
            raise Unsupported(f"object extends below the {name} hand")
        if z[start] > .55 or z[seam] < .46 * torso:
            raise Unsupported(f"unexpected {name} arm pose")
        # Carry the opening up inside the shoulder. The two shells overlap
        # only at the socket so raising an arm never pulls on the waist.
        end = np.searchsorted(z, shoulder + .026)
        band = np.arange(start, end + 1)
        h = z[band]
        cap = np.clip((h - z[seam]) / max(.01, shoulder - z[seam]), 0, 1)
        width = np.median((outside - inner)[gap[-max(3, n // 25):]])
        outer = outside[band]
        seam_x = np.interp(band, gap, inner[gap])
        inside = np.where(band > seam, outer - np.clip(width, .05, .09), seam_x)
        inside = np.maximum(.018, inside - .012 * cap)
        chest = np.interp(band, gap, flank[gap])
        chest = np.where(band > seam, inside + .045 * cap, chest)
        edge[band] = sign * np.minimum(outer, chest)
        a, b = _smooth(inside), _smooth(outer)
        centre = (a + b) / 2
        radius = np.maximum(.007, (b - a) / 2)
        taper = np.sqrt(np.clip(1 - (np.maximum(h - shoulder, 0) / .028)**2, .08, 1))
        taper *= np.sqrt(np.clip((h - h[0]) / .012, .12, 1))
        radius *= taper
        sx = np.interp(shoulder, h, centre)
        tip_x = centre[0]
        length = np.hypot(sx - tip_x, shoulder - h[0])
        if not .25 < length < .51 or abs(sx) > .21 or np.max(radius) > .095:
            raise Unsupported(f"unexpected {name} arm length or width")
        wrist = h[0] + .085 * (shoulder - h[0]) / length
        elbow = (shoulder + wrist) / 2
        # Preserve arm volume for diagonal sleeves: horizontal cuts are
        # wider than their normal section. Flatten the palm beyond the cuff.
        depth = radius * np.clip((shoulder - h[0]) / length, .58, 1)
        depth *= np.interp(h, [wrist - .035, wrist, shoulder], [.74, 1., 1.08])
        # A narrow front outline can be an edge-on palm. Keep enough
        # volume at the wrist, while still rounding off the fingertips.
        depth = np.maximum(depth, taper * np.interp(h, [wrist, elbow, shoulder], [.017, .024, .027]))
        y = np.full_like(h, np.interp(shoulder, z, cy))
        mesh.section(part, 20, h, sign * centre - radius, sign * centre + radius, y, depth, .94)
        points = [np.array([sign * np.interp(q, h, centre), q]) * height for q in (shoulder, elbow, wrist, h[0])]
        arms[name] = (*points, np.median(radius) * height, 1.)
        tail = points[-1] + (points[-1] - points[-2]) * .35
        pivots = [(u, y[0] * height, v) for u, v in points + [tail]]
        for k, bone in enumerate(("upperarm_" + name, "forearm_" + name, "hand_" + name, "arm" + name)):
            J[bone] = pivots[k], pivots[k + 1]

    # Find the hem from the opening between the legs. A floor-length
    # costume has no split. Tuck each leg a few rings inside the hem.
    gap = _span(np.flatnonzero(~axis & (z < .49 * torso)), max(2, round(.012 * n)))
    hem = gap[-1] + 1 if len(gap) > .035 * n and z[gap[0]] < .14 else 0
    if hem:
        for part, (name, sign) in enumerate((("R", -1), ("L", 1)), 3):
            inside, outside = [], []
            for i, row in enumerate(mask[:hem]):
                xs = sign * x[row]
                xs = xs[xs < sign * (left[i] if sign < 0 else right[i])]
                xs = xs[xs > 0]
                if len(xs):
                    inside.append(max(.001, xs.min() - .5 / n))
                    outside.append(xs.max() + .5 / n)
                else:
                    inside.append(np.nan)
                    outside.append(np.nan)
            ok = np.flatnonzero(np.isfinite(inside))
            if len(ok) < .85 * hem:
                raise Unsupported("expected two standing legs")
            start = ok[0]
            idx = np.arange(start, min(n, hem + max(3, round(.03 * n))))
            h = z[idx]
            a, b = [_smooth(np.interp(idx, ok, np.array(arr)[ok])) for arr in (inside, outside)]
            centre = sign * (a + b) / 2
            taper = np.interp(h, [z[hem], h[-1]], [1, .45])
            radius = np.maximum(.008, (b - a) / 2) * taper
            depth = radius * 1.08
            y = cy[idx].copy()
            if side is not None:
                depth = np.clip(side[idx] * taper, .65 * radius, 2.2 * radius)
            else:
                toe = np.interp(h, [.02, .075], [.032, 0.])
                y -= toe
                depth += toe
            mesh.section(part, 24, h, centre - radius, centre + radius, y, depth, .85)

    a, b = _smooth(left[hem:]), _smooth(right[hem:])
    h = z[hem:]
    radius = np.maximum(.005, (b - a) / 2)
    neck = J["neck"][0][2] / height
    ratio = np.interp(h, [0, .47 * torso, shoulder, neck, neck + .03], [.66, .76, .61, .94, 1.13])
    depth = radius * ratio
    if side is not None:
        depth = np.clip(side[hem:], .55 * depth, 1.65 * depth)
    mesh.section(0, 40, h, a, b, cy[hem:], depth, .89)
    return (np.asarray(mesh.vertices) * height, mesh.faces, np.asarray(mesh.parts),
            J, arms, z[hem] < .25 * torso)


def paint_coordinates(vertices, parts, joints, height):
    """Project the edges of each ring onto cloth inside that same piece.

    The side drawing shows a hanging sleeve in front of the ribs and hips,
    even for an A-pose. Reserve it for the head and below the fingertips.
    """
    points = vertices.copy()
    h = points[:, 2] / height
    shoulder = joints["upperarm_R"][0][2] / height
    neck = joints["neck"][0][2] / height
    # The arm can hang lower in the profile than it does in the front.
    cuff = min(shoulder - .43, *(joints["arm" + s][0][2] / height for s in "RL"))
    upper = np.clip((h - shoulder) / max(.035, neck - shoulder), 0, 1)
    lower = np.clip((cuff - h) / .04, 0, 1)
    visible = np.where(parts == 0, upper + lower, (parts >= 3) * lower)
    for part in np.unique(parts):
        inside = parts == part
        # A decimated ring may retain just a few points. Estimate its full
        # extent from the unmodified horizontal contours wherever possible.
        _, row = np.unique(h[inside], return_inverse=True)
        x = points[inside, 0]
        lo, hi = np.full(row.max() + 1, np.inf), np.full(row.max() + 1, -np.inf)
        np.minimum.at(lo, row, x)
        np.maximum.at(hi, row, x)
        centre = (hi[row] + lo[row]) / 2
        radius = (hi[row] - lo[row]) / 2
        # Preserve the centre of the face, clothing and belt pixel for pixel.
        # At a tangent the neighbouring painted arm or white outline would
        # otherwise stretch all the way around the torso and inside the legs.
        limit = .81 if part else .73 + .18 * (upper[inside] + lower[inside])
        points[inside, 0] = centre + np.clip(x - centre, -limit * radius, limit * radius)
    return points, visible


def fit_projection(uv, parts, picture):
    """Keep texture lookups inside each view's ink line, at source resolution.

    The low-res grid conservatively includes a whole cell even if just one
    pixel is dark. This matters on a narrow sleeve, where a cell can span
    half its width. A mirrored back may also have slightly different seams.
    """
    px = picture["px"]
    h, w = px.shape[:2]
    grid = picture["mask"].shape[0]
    scale = h / grid
    top = picture["top"] * scale
    bottom = (picture["bottom"] + 1) * scale
    pad = min((bottom - top) * .1, max(2, (bottom - top) * .009))
    y = np.clip((1 - uv[:, 1]) * h, top + pad, bottom - pad)
    for part in (1, 2):
        sleeve = parts == part
        if sleeve.any():
            y[sleeve] = np.minimum(y[sleeve], y[sleeve].max() - pad)
    uv[:, 1] = 1 - y / h
    alpha = px.shape[2] == 4 and px[..., 3].min() < .5
    border = np.concatenate((px[0], px[-1], px[:, 0], px[:, -1]))
    bg = np.median(border[:, :3], axis=0)
    # Group by piece and projected row. The three views need independent
    # limits, particularly where a glove lies close to the waist.
    key = parts * h + y.astype(int)
    order = np.argsort(key)
    for indices in np.split(order, np.flatnonzero(np.diff(key[order])) + 1):
        row = px[int(y[indices[0]])]
        ink = row[:, 3] > .7 if alpha else np.abs(row[:, :3] - bg).max(axis=1) > .065
        edges = np.flatnonzero(np.diff(np.r_[False, ink, False]))
        if not len(edges):
            continue
        left, right = edges[::2], edges[1::2]
        x = uv[indices, 0] * w
        overlap = np.minimum(x.max(), right) - np.maximum(x.min(), left)
        k = overlap.argmax()
        lo, hi = left[k], right[k]
        if overlap[k] < -4 * scale:
            continue
        # White clothing, teeth and the gap under a hem can split one
        # ring into multiple runs. Keep the full interior between them.
        if parts[indices[0]] == 0 and y[indices[0]] > top + .04 * (bottom - top):
            keep = overlap > 0
            if keep.any():
                lo, hi = left[keep].min(), right[keep].max()
        width = hi - lo
        margin = min(.32 * width, max(.84 * scale, .075 * width))
        uv[indices, 0] = np.clip(x, lo + margin, hi - margin) / w
    return uv
