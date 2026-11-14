"""[U-630] The frame of a model sheet must hold the WHOLE model in every pose: a frame that is too small cuts the
picture sharply at its edge in the game (a raised sword, wings, a body falling in the death animation, an emote).

Used inside Blender by tools/art/lol_skin.py and tools/art/art_model_blender.py (job "fit": true): every pose of every
animation is measured in the 8 turns of the model as the game camera sees it (orthographic, tilted by PITCH), then the
frame size (ortho) and the feet line (anchor) are chosen so nothing reaches the edge. The frame grows only when needed;
the pixel size grows with it so the model keeps its detail. The result goes to <out>/fit.json; the packers write it into
sheet.txt (ortho_m, anchor, frame_px), and the game draws the model at the same size as before (size = ortho_m).
"""
import json
import math
import os

import numpy as np

PITCH = math.radians(51.7)  # (the camera of every model script)
MARGIN = 0.04  # metres left free around the model


class Extent:
    """the farthest points of the model on the picture, in metres from the feet point: sideways, up, down"""

    def __init__(self):
        self.side, self.up, self.down = 0.0, 0.0, 0.0

    def merge(self, o):
        self.side, self.up, self.down = max(self.side, o.side), max(self.up, o.up), max(self.down, o.down)

    def add(self, co, turns_deg, pitches_deg=None):
        """co: (N, 3) vertices in Blender space (z up, feet at 0); turns_deg: the model's turns about z for the directions;
        [U-663] pitches_deg: the camera heights it is rendered from (default: the classic one)"""
        co = np.asarray(co, dtype=np.float64)
        for p in pitches_deg or [math.degrees(PITCH)]:
            self._add(co, turns_deg, math.radians(p))

    def _add(self, co, turns_deg, pitch):
        for a in turns_deg:
            c, s = math.cos(math.radians(a)), math.sin(math.radians(a))
            x = co[:, 0] * c - co[:, 1] * s
            y = co[:, 0] * s + co[:, 1] * c
            u = y * math.sin(pitch) + co[:, 2] * math.cos(pitch)  # up on the picture
            self.side = max(self.side, float(np.abs(x).max()))
            self.up, self.down = max(self.up, float(u.max())), max(self.down, float(-u.min()))


def fit(ext, ortho, anchor, px):
    """(ortho, anchor, px) that hold `ext`; the given ones when they already do"""
    up, down, side = ext.up + MARGIN, ext.down + MARGIN, ext.side + MARGIN
    if ortho * anchor >= up and ortho * (1 - anchor) >= down and ortho / 2 >= side:
        return ortho, anchor, px
    o = max(ortho, up + down, 2 * side)
    a = (up + (o - up - down) / 2) / o  # the free height shared above and below
    return round(o, 3), round(a, 4), int(math.ceil(px * o / ortho / 4) * 4)


def window(ext, ppm):
    """[U-639] the picture window of ONE animation at `ppm` pixels per metre: (width, height, feet y from the top) in px.
    Every animation gets its own window (a death fall no longer makes every idle frame 3× bigger); the packer trims each
    frame and places it in the sheet's common frame (lol_skin_make.py)."""
    half = int(math.ceil((ext.side + MARGIN) * ppm))
    up, down = int(math.ceil((ext.up + MARGIN) * ppm)), int(math.ceil((ext.down + MARGIN) * ppm))
    return 2 * half, up + down, up


def aim(cam, scene, w, h, feet):
    """the camera shows a w × h px window with the feet point at (w / 2, feet)"""
    big = max(w, h)
    cam.ortho_scale = big / scene["em_ppm"]
    cam.shift_x, cam.shift_y = 0.0, (feet - h / 2) / big
    scene.render.resolution_x, scene.render.resolution_y = w, h


def apply(job, ext, cam, scene):
    """sets the camera and the picture size; writes <out>/fit.json"""
    o, a, px = fit(ext, job["ortho"], job["anchor"], job["px"])
    cam.ortho_scale = o
    cam.shift_y = a - 0.5
    scene.render.resolution_x = scene.render.resolution_y = px
    os.makedirs(job["out"], exist_ok=True)
    with open(os.path.join(job["out"], "fit.json"), "w") as fh:
        json.dump({"ortho": o, "anchor": a, "px": px}, fh)
    print(f"FIT ortho {job['ortho']} -> {o}, anchor {job['anchor']} -> {a}, px {job['px']} -> {px}", flush=True)
