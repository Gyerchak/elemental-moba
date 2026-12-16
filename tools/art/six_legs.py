#!/usr/bin/env python3
"""[avl-polish] A four-legged side picture (facing left) → the same animal on SIX legs: FLUX counts no legs (it drew four every time),
so the picture is made by hand from the four-legged one: the body is stretched between the front and the hind legs (a strip of
columns with no leg under it, repeated), and a middle pair is set into the new room (a copy of the far front leg, behind the near
legs, and a copy of the near front leg). Hei Bai's rage monster (research/avatar-legends-design.md entry 68: a six-legged monster).

    python3 tools/art/six_legs.py <id>        art/raw/companion_side/<id>_form.png (the four-legged one is kept in art/raw/old/ the
                                              first time), numbers: avatar_b6.SIX_LEGS_B6

Then art_models.py with `model.form_legs = 6` (or `model.legs = 6`) in the champion's file builds the six-legged rig
(art_model_blender.quad_look: pieces 5 / 6, the bones mid_upper / mid_lower)."""
import shutil
import sys
from pathlib import Path

import numpy as np
from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))
from avatar_b6 import SIX_LEGS_B6  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
WHITE = 3 * 245  # (the sum of a background pixel's channels at least)


def six_legs(a, cut, s0, s1, ins, far_dx, near_dx, boundary=(385, 360, 590), top=440, belly=450):
    """a: the picture (rows × columns × RGB, white background) → the picture with the body `ins` columns longer at column `cut`,
    filled with the columns s0 … s1 stretched, the legs' boxes starting at row `top`; the far front leg lies left of `boundary` (x for the
    rows above / below the row boundary[2]); belly: from this row down the new room is cleared of the strip's bits of legs"""
    h, w, _ = a.shape
    idx = np.minimum(((np.arange(ins) + 0.5) * (s1 - s0) / ins).astype(int), s1 - s0 - 1)
    out = np.concatenate([a[:, :cut], a[:, s0:s1][:, idx], a[:, cut:]], axis=1)
    out[belly:, cut:cut + ins] = 255
    ys, xs = np.arange(h)[:, None], np.arange(w)[None, :]
    far_part = xs < np.where(ys < boundary[2], boundary[0], boundary[1])
    for part, x0, x1, dx, behind in ((far_part, 165, 390, far_dx, True), (~far_part, 340, 556, near_dx, False)):
        box = a[top:750, x0:x1]
        m = (box.astype(int).sum(axis=2) <= WHITE) & part[top:750, x0:x1]
        tgt = out[top:750, x0 + dx:x1 + dx]
        if behind:  # (the far leg only where nothing is drawn yet)
            m &= tgt.astype(int).sum(axis=2) > WHITE
        tgt[m] = box[m]
    return out


def main():
    cid = sys.argv[1]
    pic = ROOT / "art" / "raw" / "companion_side" / f"{cid}_form.png"
    old = ROOT / "art" / "raw" / "old" / "companion_side" / f"{cid}_form.png"
    if not old.exists():
        old.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy(pic, old)
    out = six_legs(np.asarray(Image.open(old).convert("RGB")), *SIX_LEGS_B6[cid])
    Image.fromarray(out).save(pic)
    print(pic.relative_to(ROOT), out.shape[1], "x", out.shape[0])


if __name__ == "__main__":
    main()
