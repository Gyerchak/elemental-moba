#!/usr/bin/env python3
"""[U-719] Repair the original Avatar Legends profile extrusions after art_models.

python3 tools/art/profile_repair.py --source original/models3d --art /path/to/avl-art/art/raw
Input includes champion_front/unavaatu.png and champion_back/unavaatu.png.
Credits: resourcepacks/avatar_legends/CREDITS.txt and CREDITS-batch3.txt.
"""
import argparse
from io import BytesIO
from pathlib import Path

import cv2
import numpy as np
from PIL import Image

from animal_finish import DEST, ramp, surface_pixels
from skin_models import read_glb, write_glb


def normals(points, faces):
    # Weld UV splits for shading only.
    _, ids = np.unique(points, axis=0, return_inverse=True)
    ids = ids.ravel()
    a, b, c = points[faces].transpose(1, 0, 2)
    cross = np.cross(b - a, c - a)
    n = np.zeros_like(points)
    for vertex in faces.T:
        np.add.at(n, ids[vertex], cross)
    n = n[ids]
    return n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-10)


def plate(path):
    # Extend foreground colours across the white surround. The side of a
    # finger is sometimes just outside the original ink contour.
    rgb = np.array(Image.open(path).convert("RGB"))
    if rgb.shape != (1024, 768, 3):
        raise ValueError(f"Unexpected plate size: {path}")
    # White antialiasing just inside the original outlines also bleeds
    # onto the side relief. Protect only the face motif and the mouth.
    y, x = np.indices(rgb.shape[:2])
    centre = (abs(x - 382) < 70) & (y >= 130) & (y < 449)
    background = (rgb.min(axis=2) > np.where(centre, 211, 69)).astype("uint8")
    _, labels = cv2.distanceTransformWithLabels(background, cv2.DIST_L2, 5, labelType=cv2.DIST_LABEL_PIXEL)
    return rgb[background == 0][labels - 1]


def spirit(mesh, faces, atlas, art, names):
    p = mesh["POSITION"]
    a, b, c = p[faces].transpose(1, 0, 2)
    volume = np.einsum("ij,ij->i", a, np.cross(b, c)).sum() / 6
    if volume >= 0:
        raise ValueError("This pass expects the original inside-out Unavaatu")
    faces[:] = faces[:, ::-1].copy()
    # The trailing ribbons were included in the depth assigned to each leg.
    # Retain the shoulders at the rig's original depth and taper the ribbons
    # behind the shins, with the feet pointing forward (+Z).
    x, y, z = p.T
    heights = [0, .13, .32, .55, .8, 1.05, 1.3, 1.56, 1.9, 2.3]
    centre = np.interp(y, heights, [.15, .12, -.125, -.237, -.17, -.08, .045, .11, .13, .10])
    radius = np.interp(y, heights, [.16, .21, .29, .39, .41, .34, .24, .18, .16, .15])
    core = np.interp(y, heights, [.13, .035, .006, .025, 0, -.02, .04, .11, .13, .11])
    thickness = np.interp(y, heights, [.17, .095, .081, .085, .105, .135, .15, .18, .15, .15])
    ribbon = ramp(.225, .343, np.abs(x)) * ramp(1.59, 1.03, y) * ramp(.12, .31, y)
    # Separate the ribbons from the forearms by the actual skin weights:
    # in the front drawing, their silhouettes cross at the wrists.
    arm_joints = np.array([s.startswith(("upperarm_", "forearm_", "hand_")) for s in names])
    arm = (arm_joints[mesh["JOINTS_0"]] * mesh["WEIGHTS_0"]).sum(axis=1)
    dz = (z - centre) / radius
    body = core + dz * thickness * (1 - .46 * ribbon) - .15 * ribbon
    limb = np.interp(y, [.50, .98, 1.36, 1.73], [-.10, -.065, .065, .09])
    limb += dz * np.interp(y, [.50, .90, 1.37, 1.73], [.031, .046, .075, .11])
    z[:] = body + arm * (limb - body)
    mesh["NORMAL"][:] = normals(p, faces)
    front = plate(art / "champion_front/unavaatu.png")
    back = plate(art / "champion_back/unavaatu.png")
    # Coordinates of the two supplied plates in the original 2.3 m bind pose.
    atlas[:] = [26, 34, 56]
    samples = np.column_stack((p, mesh["NORMAL"][:, 2]))
    for row, col, (x, y, z, nz) in surface_pixels(mesh["TEXCOORD_0"], samples, faces, len(atlas)):
        sy = np.rint(1001 - 421 * y).astype(int).clip(0, 1023)
        sx = np.rint(382 + 421 * x).astype(int).clip(0, 767)
        f = front[sy, sx].astype("float32")
        b = back[sy, 767 - sx].astype("float32")
        # Fine claws and tendrils use the original deep navy on their edges.
        edge = ramp(.04, .53, np.abs(nz))[:, None]
        colour = np.where((nz > 0)[:, None], f, b)
        base = np.array([26, 34, 56])
        detail = ramp(.4, .12, np.abs(x)) * ramp(1.13, 1.49, y)
        edge *= (.48 + .52 * detail)[:, None]
        atlas[row, col] = np.clip(base + edge * (colour - base), 0, 255)


def quadruped(mesh, faces, atlas, names, bind, naga, lod):
    # Each original limb is a separate shell. Its projected silhouette also
    # included pieces of neighbouring paws and, on Naga, most of the tail.
    legs = np.array(["_lower_" in key or "_upper_" in key for key in names])
    body = ~legs[mesh["JOINTS_0"][:, 0]]
    if np.any(body[faces].any(axis=1) != body[faces].all(axis=1)):
        raise ValueError("Expected separate leg shells")
    faces = (np.cumsum(body) - 1)[faces[body[faces[:, 0]]]]
    for key in mesh:
        mesh[key] = mesh[key][body]
    coat = np.array([241, 232, 210] if naga else [97, 81, 74])
    for row, col, (x, y, z) in surface_pixels(mesh["TEXCOORD_0"], mesh["POSITION"], faces, len(atlas)):
        # Blend the horizontal cut at the belly into the shoulders.
        fade = ramp(.82, .60, y) if naga else ramp(.75, .53, y) * ramp(-.99, -.78, z)
        rgb = atlas[row, col].astype("float32")
        if naga:
            # Remove the seam across the crown and the projected collar line.
            fade = np.maximum(fade, ramp(1.426, 1.55, y) * ramp(.72, .88, z))
            fade = np.maximum(fade, ramp(.81, 1.01, z) * ramp(1.12, 1.01, y))
        else:
            # A second pair of white profile eyes and a nose under the jaw.
            side = ramp(.22, .30, np.abs(x)) * ramp(.39, .59, z) * ramp(1.0, .86, z)
            fade = np.maximum(fade, side * ramp(88, 125, rgb.min(1)))
            fade = np.maximum(fade, ramp(.50, .69, z) * ramp(.91, .71, z) * ramp(.79, .66, y))
        atlas[row, col] = np.clip(rgb + fade[:, None] * (coat - rgb), 0, 255)
    colours = [coat, coat * .91, coat * .79, [52, 48, 47] if naga else [169, 139, 103]]
    return loft(mesh, faces, atlas, colours, lambda part: paws(part, names, bind, naga, lod))


def loft(mesh, faces, atlas, colours, build):
    h, w = atlas.shape[:2]
    atlas = np.pad(atlas, ((0, 32), (0, 0), (0, 0)), mode="edge")
    mesh["TEXCOORD_0"][:, 1] *= h / (h + 32)
    for i, colour in enumerate(colours):
        atlas[h + 4:, i * 64:(i + 1) * 64] = colour
    chunks = {key: [v] for key, v in mesh.items()}
    polygons = [faces]
    count = len(mesh["POSITION"])

    def part(profile, bone, second, shade, steps):
        """Loft horizontal rings downwards.
        Each row gives the ring centre, half-width, half-depth and lower-joint influence."""
        nonlocal count
        rings = np.asarray(profile)
        theta = np.arange(steps) * 2 * np.pi / steps
        pos = np.repeat(rings[:, None, :3], steps, axis=1)
        pos[:, :, 0] += rings[:, 3:4] * np.cos(theta)
        pos[:, :, 2] += rings[:, 4:5] * np.sin(theta)
        pos = pos.reshape(-1, 3)
        tris = []
        for i in range(steps):
            a, b = i, (i + 1) % steps
            for _ in range(len(rings) - 1):
                tris += [(a, b, a + steps), (b, b + steps, a + steps)]
                a += steps
                b += steps
        k = len(pos) - steps
        for i in range(1, steps - 1):
            tris += [(0, i + 1, i), (k, k + i, k + i + 1)]
        tris = np.array(tris)
        chunks["POSITION"].append(pos)
        chunks["NORMAL"].append(normals(pos, tris))
        chunks["TEXCOORD_0"].append(np.tile([(shade * 64 + 32) / w, (h + 18) / (h + 32)], (len(pos), 1)))
        chunks["JOINTS_0"].append(np.tile([bone, second, 0, 0], (len(pos), 1)))
        lower = np.repeat(rings[:, 5], steps)
        chunks["WEIGHTS_0"].append(np.column_stack((1 - lower, lower, np.zeros((len(pos), 2)))))
        polygons.append(tris + count)
        count += len(pos)

    build(part)
    for key, parts in chunks.items():
        mesh[key] = np.concatenate(parts)
    return np.concatenate(polygons), atlas


def arms(part, names, bind, lod):
    # Both hands share a silhouette with ribbons in the original drawing.
    # Bridge the cut at the elbows in joint-local proportions. Overlap the
    # shoulder and the start of the forearm even when the idle pose bends.
    for side in ("L", "R"):
        upper, lower = (names.index(joint + "_" + side) for joint in ("upperarm", "forearm"))
        wrist = names.index("hand_" + side)
        profile = []
        for t, radius, bend in [(-.115, .052, 0), (0, .108, 0), (.22, .116, 0),
                                (.5, .091, 0), (.75, .082, 0), (.91, .073, .16),
                                (1., .082, .55), (1.11, .073, .88), (1.25, .048, 1)]:
            center = (bind[upper] + t * (bind[lower] - bind[upper]) if t <= 1
                      else bind[lower] + (t - 1) * (bind[wrist] - bind[lower]))
            profile.append((*center, radius * 1.09, radius, bend))
        part(profile, upper, lower, 0, 9 if lod else 16)


def paws(part, names, bind, naga, lod):
    for i, name in enumerate(names):
        if "_upper_" not in name:
            continue
        j = names.index(name.replace("_upper_", "_lower_"))
        x, y, z = bind[i].astype(float)
        front = name.startswith("front")
        r = (.141 if naga else .172) * (1 if front else .86)
        knee = bind[j, 1]
        # Shift the buried shoulder towards the trunk. The top cap stays inside
        # the coat as the upper leg swings about its original pivot.
        part([(x * .79, y + .33, z, .5*r, .72*r, 0),
              (x, y + .22, z, 1.13*r, 1.48*r, 0),
              (x, y + .07, z, 1.21*r, 1.43*r, 0),
              (x, y - .045, z, 1.07*r, 1.25*r, 0),
              (x, knee + .075, z + (.056 if not front else -.024), .89*r, 1.04*r, .1),
              (x, knee, z, .78*r, .94*r, .56),
              (x, .186, z - .023, .72*r, .86*r, 1),
              (x, .092, z + .01, .79*r, .84*r, 1),
              (x, .061, z + .02, .53*r, .67*r, 1)], i, j, 0, 8 if lod else 16)
        part([(x, .178, z + .012, .54*r, .64*r, 0),
              (x, .134, z + .04, .96*r, 1.09*r, 0),
              (x, .072, z + .062, 1.04*r, 1.22*r, 0),
              (x, .015, z + .05, .94*r, 1.12*r, 0)], j, 0, 1, 8 if lod else 14)
        for toe in (-1, 0, 1):
            tx, tz = x + toe * .64*r, z + 1.28*r - abs(toe)*.014
            if not lod:
                part([(tx, .114, tz, .20*r, .28*r, 0),
                      (tx, .076, tz, .40*r, .54*r, 0),
                      (tx, .034, tz, .40*r, .55*r, 0),
                      (tx, .009, tz, .31*r, .42*r, 0)], j, 0, 1, 10)
            length = .035 if naga else .09
            part([(tx, .077, tz + .24*r, .13*r, .16*r, 0),
                  (tx, .056, tz + .37*r, .2*r, .24*r, 0),
                  (tx, .028, tz + .5*r + length*.55, .11*r, .115*r, 0),
                  (tx, .004, tz + .5*r + length, .02*r, .024*r, 0)], j, 0, 3, 5 if lod else 8)
    if naga:
        part([(0, 1.16, -.48, .09, .12, 0), (0, .98, -.61, .14, .16, 0),
              (0, .82, -.716, .14, .157, .62), (0, .56, -.795, .123, .135, 1),
              (0, .32, -.894, .122, .16, 1), (0, .207, -.969, .095, .13, 1),
              (0, .176, -1.08, .015, .023, 1)], names.index("tail1"), names.index("tail2"), 0, 8 if lod else 14)



def finish(src, dst, name, art):
    doc, blob = read_glb(src)
    extras = doc["asset"].setdefault("extras", {})
    if "profileRepair" in extras:
        raise ValueError(f"Already repaired: {src}")
    views = [blob[v.get("byteOffset", 0):][:v["byteLength"]] for v in doc["bufferViews"]]
    primitive, = doc["meshes"][0]["primitives"]
    fields = primitive["attributes"]

    def buffer(index, replacement=None):
        a = doc["accessors"][index]
        view = a["bufferView"]
        if "byteStride" in doc["bufferViews"][view] or a.get("byteOffset", 0):
            raise ValueError("Expected separate attribute buffers")
        dtype = {5126: "<f4", 5123: "<u2", 5121: "u1"}[a["componentType"]]
        if replacement is None:
            return np.frombuffer(views[view], dtype).reshape(a["count"], -1).copy()
        data = np.asarray(replacement, dtype=dtype)
        if not np.isfinite(data).all():
            raise ValueError(f"Nonfinite values in {src}")
        a["count"] = len(data)
        if "min" in a:
            a.update(min=data.min(0).tolist(), max=data.max(0).tolist())
        views[view] = data.tobytes()

    mesh = {key: buffer(i) for key, i in fields.items()}
    indices = primitive["indices"]
    faces = buffer(indices).reshape(-1, 3)
    image = doc["images"][0]["bufferView"]
    atlas = np.array(Image.open(BytesIO(views[image])).convert("RGB"))
    skin, = doc["skins"]
    names = [doc["nodes"][i]["name"] for i in skin["joints"]]
    bind = np.linalg.inv(buffer(skin["inverseBindMatrices"]).reshape(-1, 4, 4).transpose(0, 2, 1))[:, :3, 3]
    lod = "_lod" in src.stem
    if name == "unavaatu":
        spirit(mesh, faces, atlas, art, names)
        faces, atlas = loft(mesh, faces, atlas, [[30, 39, 62]], lambda part: arms(part, names, bind, lod))
    else:
        faces, atlas = quadruped(mesh, faces, atlas, names, bind, name == "naga", lod)
    n = len(mesh["POSITION"])
    if n > 65535 or faces.max() >= n or faces.min() < 0 or any(len(v) != n for v in mesh.values()):
        raise ValueError(f"Invalid mesh in {src}")
    for key, i in fields.items():
        buffer(i, mesh[key])
    buffer(indices, faces.reshape(-1, 1))
    out = BytesIO()
    Image.fromarray(atlas).save(out, format="PNG")
    views[image] = out.getvalue()
    extras["profileRepair"] = 1
    write_glb(dst, doc, views)
    print(dst.name, n, len(faces), flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path, required=True)
    parser.add_argument("--art", type=Path, required=True)
    parser.add_argument("--out", type=Path, default=DEST)
    models = ("unavaatu", "naga", "badgermole")
    parser.add_argument("--only", nargs="+", choices=models, default=models)
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    for key in args.only:
        for suffix in (".glb", "_lod.glb"):
            finish(args.source / (key + suffix), args.out / (key + suffix), key, args.art)
