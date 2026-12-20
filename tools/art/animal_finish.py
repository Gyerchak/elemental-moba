#!/usr/bin/env python3
"""[U-719] Finish the supplied Avatar Legends GLBs after art_models and adopt_fan_model.

python3 tools/art/animal_finish.py --raw /path/to/avl-art6/art/raw --source /path/to/original/models3d
Uses numpy, OpenCV, Pillow. Always start with the original exports, including their LODs.
The pack's CREDITS.txt covers the source illustrations and benee's CC BY 4.0 Vaatu.
The four 768px plates come from companion_front/{hei_bai,hei_bai_form,geet,ruhi}.png.
This pass reprojects the artwork, reshapes the panda muzzle and adds ears, paws
and claws on the original bones. Use --only for a subset and --out for staging.
"""
import argparse
from io import BytesIO
from pathlib import Path

import cv2
import numpy as np
from PIL import Image

from skin_models import ROOT, read_glb, write_glb

cv2.setNumThreads(1)
DEST = ROOT / "resourcepacks/avatar_legends/models3d"
TAG = "animalFinish"


def ramp(low, high, value):
    t = np.clip((value - low) / (high - low), 0, 1)
    return t * t * (3 - 2 * t)


def surface_pixels(uv, points, faces, size):
    """Sample the original UV islands and a 2 px bleed for bilinear filtering.
    Work in strips to keep the barycentric interpolation buffers small."""
    atlas = uv * size - .5
    ids = np.zeros((size, size), np.int32)
    for i, triangle in enumerate(np.rint(atlas[faces]).astype(np.int32)):
        cv2.fillConvexPoly(ids, triangle, i + 1)
    ids = cv2.dilate(ids.astype('float32'), np.ones((5, 5), np.uint8)).astype(np.int32) * (ids == 0) + ids
    for start in range(0, size, 128):
        y, x = np.nonzero(ids[start:start + 128])
        y += start
        f = faces[ids[y, x] - 1]
        a, b, c = atlas[f].transpose(1, 0, 2)
        u, v, p = b - a, c - a, np.column_stack((x, y)).astype('float32') - a

        def det(r, s):
            return r[:, 0] * s[:, 1] - r[:, 1] * s[:, 0]

        area = det(u, v)
        area[np.abs(area) < 1e-6] = 1
        wb, wc = det(p, v) / area, det(u, p) / area
        weights = np.maximum(0, np.column_stack((1 - wb - wc, wb, wc)))
        weights /= weights.sum(axis=1, keepdims=True)
        yield y, x, np.einsum("ij,ijk->ik", weights, points[f]).T


def panda(points, normals, active, uv, faces, atlas, raw):
    # Only the normal form. Both forms share one atlas and their bodies overlap in bind space.
    front = np.array(Image.open(raw / "companion_front/hei_bai.png").convert("RGB"))
    if front.shape != (768, 768, 3):
        raise ValueError("Expected the original Hei Bai front plate")
    valid = active[faces].all(axis=1)
    for row, col, (x, y, z) in surface_pixels(uv, points, faces[valid], len(atlas)):
        rgb = atlas[row, col].astype('float32')
        # Wrap the portrait around the cheeks. Fall back to the coat colour outside the portrait.
        sx = np.rint(384 + x * 283).astype(int)
        sy = np.rint(308 - (y - 1.30) * 317).astype(int).clip(0, 767)
        portrait = front[sy, sx].astype('float32')
        weight = ramp(.52, .33, np.abs(x)) * ramp(1.94, 1.78, y) * ramp(1.01, 1.13, y)
        cream = np.array([240, 234, 215], 'float32')
        face = cream + weight[:, None] * (portrait - cream)
        mask = ramp(.78, .97, z) * ramp(.96, 1.11, y)
        rgb += mask[:, None] * (face - rgb)
        # Discard stretched side projections over the sternum and rump.
        chest = ramp(.86, 1.04, z) * ramp(1.14, .93, y)
        rgb += chest[:, None] * (np.array([44, 38, 40]) - rgb)
        rear = ramp(-.94, -1.11, z) * ramp(.88, 1.16, y)
        rgb += rear[:, None] * (cream - rgb)
        rgb += (ramp(1.68, 1.85, y))[:, None] * (cream - rgb)
        atlas[row, col] = np.clip(rgb, 0, 255)
    # The second form has its own face. Keep the side plate from drawing
    # another snout on each cheek, using the same joint partition as above.
    rage = np.array(Image.open(raw / "companion_front/hei_bai_form.png").convert("RGB"))
    for row, col, (x, y, z) in surface_pixels(uv, points, faces[~valid], len(atlas)):
        rgb = atlas[row, col].astype("float32")
        sx = np.rint(384 + x * 339).astype(int)
        sy = np.rint(260 - (y - 1.34) * 350).astype(int).clip(0, 767)
        portrait = rage[sy, sx].astype("float32")
        blend = ramp(1.23, 1.54, z) * ramp(.56, .42, np.abs(x)) * ramp(.79, .93, y)
        cheek = np.array([43, 41, 46])
        colour = cheek + blend[:, None] * (portrait - cheek)
        mask = ramp(1.13, 1.32, z) * ramp(.73, .88, y)
        atlas[row, col] = np.clip(rgb + mask[:, None] * (colour - rgb), 0, 255)
    # Push the nose forward and recess the sides of the flat head. Transport the
    # normals by the inverse transpose of the local deformation.
    x, y, z = points[active].T

    def muzzle(x, y, z):
        snout = np.exp(-(x / .18)**2 - ((y - 1.30) / .145)**2)
        return (.115 * snout - .12 * (x / .55)**2) * ramp(.83, 1.22, z) * ramp(.88, 1.13, y)

    dz = muzzle(x, y, z)
    grad = np.column_stack([(muzzle(*(points[active] + step).T) - dz) / .0001 for step in np.eye(3) * .0001])
    n = normals[active]
    n -= grad * (n[:, 2] / (1 + grad[:, 2]))[:, None]
    normals[active] = n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-8)
    points[active, 2] += dz


def shirshu(points, uv, faces, atlas):
    # The frontal illustration projects a second pink nose onto the chest behind
    # the real nose. Limit the correction to the torso, in units of body height.
    points = points / points[:, 1].max()
    for row, col, (x, y, z) in surface_pixels(uv, points, faces, len(atlas)):
        rgb = atlas[row, col].astype('float32')
        region = ramp(.16, .37, z) * ramp(.69, .50, z) * ramp(.2, .38, y) * ramp(.71, .54, y)
        fur = np.array([130, 93, 124]) + (y - .4)[:, None] * 96
        rgb += region[:, None] * (fur - rgb)
        ear = ramp(.73, .81, y) * ramp(.18, .32, z) * ramp(.52, .43, z)
        rgb += ear[:, None] * (np.array([164, 125, 155]) - rgb)
        foot = ramp(.215, .126, y)
        rgb += foot[:, None] * (np.array([123, 86, 109]) - rgb)
        atlas[row, col] = np.clip(rgb, 0, 255)


def cats(name, points, uv, faces, atlas, raw):
    """The original side and front illustrations show different eye positions."""
    front = np.array(Image.open(raw / f"companion_front/{name}.png").convert("RGB"))
    geet = name == "geet"
    x0, y0, z0 = (-.03, .719, .44) if geet else (-.01, .748, .26)
    coat = np.array([207, 142, 70] if geet else [58, 45, 50])
    for row, col, (x, y, z) in surface_pixels(uv, points, faces, len(atlas)):
        rgb = atlas[row, col].astype("float32")
        sx = np.rint(377 + (x - x0) * (594 if geet else 685)).astype(int)
        sy = np.rint((248 if geet else 212) - (y - y0) * 594).astype(int).clip(0, 767)
        portrait = front[sy, sx].astype("float32")
        width = .183 if geet else .154
        border = ramp(width, width - .05, np.abs(x - x0)) * ramp(.94, .855, y)
        blend = ramp(z0, z0 + .11, z) * ramp(.545, .64, y)
        colour = coat + border[:, None] * (portrait - coat)
        rgb += blend[:, None] * (colour - rgb)
        crown = ramp(.80, .90, y) * ramp(z0 - .18, z0 - .05, z)
        rgb += crown[:, None] * (coat - rgb)
        paw = np.array([111, 63, 42] if geet else [202, 132, 58])
        ankle = ramp(.185, .105, y) * ramp(-.425, -.335, z) if geet else ramp(.185, .105, y)
        rgb += ankle[:, None] * (paw - rgb)
        atlas[row, col] = np.clip(rgb, 0, 255)


def details(name, lod):
    """Body-space volumes on the existing joints, measured on the original bind poses."""
    if name == "hei_bai":
        # The profile extrusion put the ears on the midline. Give both sides their own pinna.
        for side in (-1, 1):
            yield "head", (side * .39, 1.87, .92), (.154, .161, .112), (42, 33, 38)
            if not lod:
                yield "head", (side * .394, 1.885, 1.006), (.095, .105, .034), (83, 61, 58)
        return
    if name in ("geet", "ruhi"):
        geet = name == "geet"
        x0, z0 = (-.03, .516) if geet else (-.01, .342)
        for side in (-1, 1):
            x = x0 + side * (.157 if geet else .135)
            yield "head", (x, .905, z0), (.073, .109, .058), (128, 69, 33) if geet else (54, 40, 43)
            if not lod:
                yield "head", (x, .91, z0 + .042), (.055, .075, .027), (207, 119, 89)
        for bone, x, z in (("front_lower_L", .13, .356 if geet else .201), ("front_lower_R", -.13, .519 if geet else .36),
                           ("hind_lower_L", .13, -.262 if geet else -.36), ("hind_lower_R", -.13, .023 if geet else -.05)):
            paw = (111, 63, 42) if geet else (202, 132, 58)
            yield bone, (x, .058, z), (.079, .055, .105), paw
            if not lod:
                for toe in (-1, 0, 1):
                    yield bone, (x + toe * .046, .044, z + .074 - abs(toe) * .014), (.033, .04, .052), paw
        return
    if name not in ("nyla", "shirshu"):
        return
    scale = 1 if name == "nyla" else 1.4 / 1.5
    for side in (-1, 1):
        yield "head", np.array((side * .285, 1.28, .63)) * scale, np.array((.09, .118, .068)) * scale, (127, 89, 113)
        if not lod:
            yield "head", np.array((side * .29, 1.29, .68)) * scale, np.array((.061, .082, .03)) * scale, (175, 115, 129)
    for bone, x, z in (("front_lower_L", .228, .205), ("front_lower_R", -.228, .41),
                       ("hind_lower_L", .228, -.62), ("hind_lower_R", -.228, -.48)):
        yield bone, np.array((x, .1, z)) * scale, np.array((.12, .095, .175)) * scale, (123, 86, 109)
        for toe in (-1, 0, 1):
            tip = np.array((x + toe * .073, .065, z + .153 - abs(toe) * .017))
            if not lod:
                yield bone, (tip - [0, -.01, .043]) * scale, np.array((.05, .06, .081)) * scale, (151, 110, 131)
            yield bone, tip * scale, np.array((.033, .035, .064)) * scale, (78, 59, 51)


def add_details(name, lod, doc, views, array, atlas):
    """Join small rounded features to the skinned mesh and store their swatches below the original UVs."""
    names = [doc["nodes"][i]["name"] for i in doc["skins"][0]["joints"]]
    parts = list(details(name, lod))
    if not parts:
        return atlas
    primitive, = doc["meshes"][0]["primitives"]
    fields = primitive["attributes"]
    data = {k: [array(v)] for k, v in fields.items()}
    uv = data["TEXCOORD_0"][0]
    h, w = atlas.shape[:2]
    atlas = np.pad(atlas, ((0, 24), (0, 0), (0, 0)), mode="edge")
    uv[:, 1] *= h / (h + 24)
    # Seat each extruded leg inside its new pad. The profile drawing contains
    # a second set of pointed toes that would otherwise stick out above it.
    seated = set()
    points = data["POSITION"][0]
    joints = data["JOINTS_0"][0]
    for bone, center, radii, _ in parts:
        if "lower" not in bone or bone in seated:
            continue
        seated.add(bone)
        near = joints[:, 0] == names.index(bone)
        scaled = (points[near] - center) / radii
        amount = ramp(2.4, .46, scaled[:, 1])
        scaled[:, 0] *= 1 - amount * .51
        scaled[:, 2] *= 1 - amount * .88
        scaled[:, 1] = scaled[:, 1] * (1 - amount * .67) + .18 * amount
        points[near] = center + scaled * radii
    vertex = len(uv)
    indices = [array(primitive["indices"]).reshape(-1, 3)]
    for slot, (bone, center, radii, colour) in enumerate(parts):
        around, bands = (6, 3) if lod else (12, 6)
        az = np.arange(around) * (2 * np.pi / around)
        el = np.arange(1, bands)[:, None] * (np.pi / bands)
        ring = np.stack([np.cos(az) * np.sin(el), np.broadcast_to(np.cos(el), (bands - 1, around)),
                         np.sin(az) * np.sin(el)], axis=2)
        unit = np.vstack([[0, 1, 0], ring.reshape(-1, 3), [0, -1, 0]])
        norms = unit / radii
        data["POSITION"].append(center + unit * radii)
        data["NORMAL"].append(norms / np.linalg.norm(norms, axis=1, keepdims=True))
        data["JOINTS_0"].append(np.tile([names.index(bone), 0, 0, 0], (len(unit), 1)))
        data["WEIGHTS_0"].append(np.tile([1, 0, 0, 0], (len(unit), 1)))
        atlas[h + 4:, slot * 24:(slot + 1) * 24] = colour
        data["TEXCOORD_0"].append(np.tile([(slot * 24 + 12) / w, (h + 14) / (h + 24)], (len(unit), 1)))
        faces = []
        end = vertex + len(unit) - 1
        for i in range(around):
            a, b = vertex + 1 + i, vertex + 1 + (i + 1) % around
            faces.append((vertex, b, a))
            for _ in range(bands - 2):
                faces += [(a, b, a + around), (b, b + around, a + around)]
                a += around
                b += around
            faces.append((a, b, end))
        indices.append(np.array(faces))
        vertex = end + 1
    for index, chunks in [(v, data[k]) for k, v in fields.items()] + [(primitive["indices"], indices)]:
        a = doc["accessors"][index]
        merged = np.concatenate(chunks).astype(chunks[0].dtype)
        a["count"] = merged.size if index == primitive["indices"] else len(merged)
        views[a["bufferView"]] = merged.tobytes()
    return atlas


def spirit(points, uv, atlas):
    # Undo the 30 degree lean from adopt_fan_model.spirit_rig. Anchor the
    # existing diagonal insignia to the chest, on both sides of the thin mesh.
    x, y, z = points.T
    down = 2.03 - (.8660254 * y - .5 * z)
    uv[:, 0] = (819 - 320 * x + 157 * down) / 2048
    uv[:, 1] = (1831 - 157 * x - 320 * down) / 2048
    np.clip(uv, .02, .99, out=uv)
    # Separate the overlapping tendrils against the black body in grazing light.
    for row in range(len(atlas)):
        rgb = atlas[row].astype('float32')
        atlas[row] = np.clip(rgb * [1.73, 1.4, 1.25] + [39, 23, 49], 0, 255)


def finish(src, dst, name, raw):
    doc, blob = read_glb(src)
    extras = doc["asset"].setdefault("extras", {})
    if TAG in extras:
        raise ValueError(f"{src} is already finished")
    views = [bytearray(blob[v.get("byteOffset", 0):][:v["byteLength"]]) for v in doc["bufferViews"]]
    primitive, = doc["meshes"][0]["primitives"]
    fields = primitive["attributes"]
    if set(fields) != {"POSITION", "NORMAL", "TEXCOORD_0", "JOINTS_0", "WEIGHTS_0"}:
        raise ValueError(f"{src} has unexpected attributes")

    def array(index):
        a = doc["accessors"][index]
        view = a["bufferView"]
        if "byteStride" in doc["bufferViews"][view] or a.get("byteOffset", 0):
            raise ValueError("Expected separate attribute buffers")
        dtype = {5126: "<f4", 5123: "<u2", 5121: "u1"}[a["componentType"]]
        return np.frombuffer(views[view], dtype, offset=a.get("byteOffset", 0)).reshape(a["count"], -1)

    points, uv = (array(fields[k]) for k in ("POSITION", "TEXCOORD_0"))
    faces = array(primitive["indices"]).reshape(-1, 3)
    image = doc["images"][0]["bufferView"]
    atlas = np.array(Image.open(BytesIO(views[image])).convert("RGB"))
    if name == "hei_bai":
        joints = array(fields["JOINTS_0"])
        names = [doc["nodes"][i]["name"] for i in doc["skins"][0]["joints"]]
        panda(points, array(fields["NORMAL"]), joints.max(axis=1) < names.index("look1"), uv, faces, atlas, raw)
    elif name in ("geet", "ruhi"):
        cats(name, points, uv, faces, atlas, raw)
    elif name == "unavaatu__vaatu":
        spirit(points, uv, atlas)
    else:
        shirshu(points, uv, faces, atlas)
    atlas = add_details(name, "_lod" in src.stem, doc, views, array, atlas)
    for key in ("POSITION", "TEXCOORD_0", "NORMAL"):
        a = doc["accessors"][fields[key]]
        data = array(fields[key])
        if not np.isfinite(data).all():
            raise ValueError(f"Bad {key} in {src}")
        if "min" in a:
            a.update(min=data.min(0).tolist(), max=data.max(0).tolist())
    out = BytesIO()
    Image.fromarray(atlas).save(out, format="PNG")
    views[image] = out.getvalue()
    extras[TAG] = ("Insignia UV and colour adjustment, original by benee (CC BY 4.0, see CREDITS.txt)"
                   if name == "unavaatu__vaatu" else "Surface projection repair")
    write_glb(dst, doc, views)
    print(dst.name, flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path, required=True)
    parser.add_argument("--raw", type=Path, required=True)
    parser.add_argument("--out", type=Path, default=DEST)
    targets = ("hei_bai", "nyla", "shirshu", "unavaatu__vaatu", "geet", "ruhi")
    parser.add_argument("--only", nargs="+", choices=targets, default=targets)
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    for name in args.only:
        for suffix in (".glb", "_lod.glb"):
            finish(args.source / (name + suffix), args.out / (name + suffix), name, args.raw)
