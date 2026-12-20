"""[U-780] Fit a static character to a project GLB in a similar rest pose.

blender -b -noaudio --factory-startup --disable-autoexec --python-exit-code 1 \
    -P tools/art/rig_transfer.py -- body.glb rig.glb result.glb [--lod far.glb]

Use a full body without a pedestal or props, Y up, facing +Z in glTF.
Distances check fit, not facing or anatomy. Inspect the result in motion.
"""
import argparse
import copy
from pathlib import Path
import sys
import tempfile

import bpy
import numpy as np
from mathutils.bvhtree import BVHTree

sys.path.insert(0, str(Path(__file__).resolve().parent))
import check_rig
import glb_export
from skin_models import read_glb, write_glb


def geometry(doc, blob, donor=False):
    """Combine the material splits for proximity and adjacency queries."""
    positions, faces, weights = [], [], []
    offset = 0
    for p in doc["meshes"][0]["primitives"]:
        attr = p["attributes"]
        if p.get("mode", 4) != 4 or "indices" not in p or "targets" in p:
            raise ValueError("Use indexed triangles without morph targets")
        xyz = check_rig.stream(doc, blob, attr["POSITION"])
        tri = check_rig.stream(doc, blob, p["indices"]).astype(int).reshape(-1, 3)
        if not len(tri) or tri.min() < 0 or tri.max() >= len(xyz) or not np.isfinite(xyz).all():
            raise ValueError("Invalid positions or triangle indices")
        positions.append(xyz)
        faces.append(tri + offset)
        offset += len(xyz)
        if donor:
            j = check_rig.stream(doc, blob, attr["JOINTS_0"])
            w = check_rig.stream(doc, blob, attr["WEIGHTS_0"]).astype(float)
            if not np.isfinite(w).all() or w.min() < 0 or w.sum(1).min() <= 0 or "JOINTS_1" in attr:
                raise ValueError("Use a donor with up to four valid weights per vertex")
            dense = np.zeros((len(xyz), len(doc["skins"][0]["joints"])))
            np.add.at(dense, (np.arange(len(xyz))[:, None], j), w / w.sum(1)[:, None])
            weights.append(dense)
    return np.concatenate(positions), np.concatenate(faces), np.concatenate(weights) if donor else None


def surface(xyz, faces):
    return BVHTree.FromPolygons(xyz.tolist(), faces.tolist(), all_triangles=True)


class Template:
    def __init__(self, path):
        d, self.blob = read_glb(path)
        self.doc = d
        if (len(d.get("skins", [])) != 1 or len(d.get("meshes", [])) != 1 or
                len(d["skins"][0]["joints"]) < 4 or not d.get("animations") or
                not any(n.get("skin") == 0 and n.get("mesh") == 0 for n in d["nodes"])):
            raise ValueError("Choose an animated project GLB with one skinned mesh and at least four joints")
        self.xyz, self.faces, self.weights = geometry(d, self.blob, True)
        self.height = np.ptp(self.xyz[:, 1])
        if self.height <= 0 or np.ptp(self.xyz[:, 0]) > self.height * 1.2:
            raise ValueError("Choose an upright character rig")
        self.tree = surface(self.xyz, self.faces)
        self.signature = check_rig.rig(d, self.blob)

    def project(self, hits, faces):
        # Barycentric coordinates of closest points, including edges and tips.
        triangles = faces[[h[2] for h in hits]]
        delta = self.xyz[triangles].astype(float) - np.array([tuple(h[0]) for h in hits])[:, None, :]
        area = np.linalg.norm(np.cross(np.roll(delta, 1, axis=1), np.roll(delta, -1, axis=1)), axis=2)
        area[area.sum(1) < 1e-14] = 1
        return np.einsum("nt,ntj->nj", area / area.sum(1)[:, None], self.weights[triangles])

    def regions(self, pts, f, strength):
        """Measure connected regions after welding UV seams."""
        parent = np.arange(len(pts))
        a, b = f.ravel(), np.roll(f, 1, axis=1).ravel()
        while True:
            x, y = parent[a], parent[b]
            if np.array_equal(x, y):
                break
            np.minimum.at(parent, np.maximum(x, y), np.minimum(x, y))
            parent = parent[parent]
        _, ids, counts = np.unique(parent, return_inverse=True, return_counts=True)
        ids = ids.ravel()
        low, high = np.full(len(counts), np.inf), np.full(len(counts), -np.inf)
        np.minimum.at(low, ids, pts[:, 1])
        np.maximum.at(high, ids, pts[:, 1])
        span = (high - low) / self.height
        share = np.bincount(ids, weights=strength) / counts
        return ids, span, share

    def separate_arms(self, pts, f, w):
        """Reproject sleeves and body onto their own donor regions."""
        names = [self.doc["nodes"][j].get("name", "").lower() for j in self.doc["skins"][0]["joints"]]
        arm = np.array([name.startswith(("upperarm", "forearm", "hand")) for name in names])
        if not arm.any():
            return

        strength = w[:, arm].sum(1)
        ids, span, share = self.regions(pts, f, strength)
        sleeves = (share > .55) & (span > .22)
        blend = None
        if sleeves.sum() < 2:
            # Temporarily omit the shoulders from the connectivity graph.
            # Below the armpits an upright scan has two hanging sleeves,
            # even if hands and cloth are closer than the sampling error.
            height = (pts[:, 1] - self.xyz[:, 1].min()) / self.height
            for cut in (.69, .65, .61):
                below = f[height[f].max(1) < cut]
                ids, span, share = self.regions(pts, below, strength)
                sleeves = (share > .6) & (span > .16)
                centers = np.bincount(ids, weights=pts[:, 0]) / np.bincount(ids)
                if (centers[sleeves] < 0).any() and (centers[sleeves] > 0).any():
                    blend = np.clip((cut - height) / .07, 0, 1)
                    break
            else:
                return

        # Restrict both the search triangles and the final influences. This
        # still allows the elbow and wrist to bend within each arm.
        body = (share < .25) & (span > .25)
        strength = self.weights[:, arm].sum(1)
        for mask, allowed, region in ((sleeves, arm, strength > .25), (body, ~arm, strength < .1)):
            rows = np.flatnonzero(mask[ids])
            faces = self.faces[region[self.faces].all(1)]
            if not len(rows) or not len(faces):
                continue
            tree = surface(self.xyz, faces)
            hits = [tree.find_nearest(p) for p in pts[rows]]
            values = self.project(hits, faces)
            values[:, ~allowed] = 0
            values /= values.sum(1)[:, None]
            if blend is not None:
                # Restore the original shoulder mix gradually at the cut.
                values = w[rows] + blend[rows, None] * (values - w[rows])
            w[rows] = values
        if blend is not None and "hips" in names:
            # Detect a continuous hem crossing between the shins, not two
            # separate legs. Support its centre from the waist to avoid a
            # sharp change of swinging leg at the middle of the cloth.
            x = pts[:, 0] / self.height
            cloth = body[ids] & (height < .38) & (height > .06)
            crosses = (x[f].min(1) < 0) & (x[f].max(1) >= 0)
            if np.any(crosses & cloth[f].all(1)):
                rows = body[ids] & (height < .48)
                support = .65 * np.clip(1 - (x[rows] / .14)**2, 0, 1)**2
                support *= np.clip((.48 - height[rows]) / .16, 0, 1)
                w[rows] *= 1 - support[:, None]
                w[rows, names.index("hips")] += support

    def transfer(self, xyz, faces):
        # UV and material boundaries must not split open during animation.
        pts, inverse = np.unique(xyz, axis=0, return_inverse=True)
        inverse = inverse.ravel()
        hits = [self.tree.find_nearest(p) for p in pts]
        distances = np.array([hit[3] for hit in hits]) / self.height
        # A small fragment can be near the skin while entire limbs are missing.
        tree = surface(xyz, faces)
        back = [tree.find_nearest(p)[3] / self.height for p in self.xyz[::max(1, len(self.xyz) // 4096)]]
        error = max(np.percentile(distances, 95), np.percentile(back, 95))
        print(f"Surface distances / height: p95 (both ways) {error:.2%}, max source {distances.max():.2%}")
        if error > .075 or distances.max() > .17 or max(back) > .17:
            raise ValueError("Poor fit. Match the rig's rest pose and facing, remove props or choose a closer rig")

        w = self.project(hits, self.faces)
        f = inverse[faces]
        self.separate_arms(pts, f, w)

        # Relax uncertain projections along connected cloth, never across air
        # gaps between sleeves, legs or torso. Pin exact surface matches.
        a, b = f.ravel(), np.roll(f, 1, axis=1).ravel()
        src, dst = np.r_[a, b], np.r_[b, a]
        count = np.bincount(dst, minlength=len(pts)).clip(min=1)[:, None]
        blend = np.clip(distances[:, None] / .025, 0, .75)
        for _ in range(5):
            accum = np.zeros_like(w)
            np.add.at(accum, dst, w[src])
            w += blend * (accum / count - w)
        joints = np.argsort(-w, axis=1)[:, :4]
        values = np.take_along_axis(w, joints, axis=1)
        return joints[inverse].astype("<u2"), (values / values.sum(1)[:, None])[inverse].astype("<f4")

    def combine(self, source, output):
        d, blob = read_glb(source)
        xyz, faces, _ = geometry(d, blob)
        joints, values = self.transfer(xyz, faces)
        views = [blob[v.get("byteOffset", 0):][:v["byteLength"]] for v in d["bufferViews"]]
        for image in d.get("images", []):
            if image.get("mimeType") != "image/png" or "bufferView" not in image:
                raise ValueError("Embed the source textures as PNG for the game renderer")

        def append(data, accessor):
            accessor["bufferView"] = len(views)
            views.append(data)
            d["bufferViews"].append({"buffer": 0})
            d["accessors"].append(accessor)
            return len(d["accessors"]) - 1

        start = 0
        for primitive in d["meshes"][0]["primitives"]:
            attrs = primitive["attributes"]
            n = d["accessors"][attrs["POSITION"]]["count"]
            for name, stream, component in (("JOINTS_0", joints, 5123), ("WEIGHTS_0", values, 5126)):
                attrs[name] = append(stream[start:start+n].tobytes(), dict(componentType=component, type="VEC4", count=n))
            start += n

        # Copy only the live rig streams. Blender never re-samples the keys.
        mapping = {}

        def copy_stream(index):
            if index not in mapping:
                acc = self.doc["accessors"][index].copy()
                acc.pop("byteOffset", None)
                mapping[index] = append(check_rig.stream(self.doc, self.blob, index).tobytes(), acc)
            return mapping[index]

        for field in ("scene", "scenes", "nodes", "skins", "animations"):
            d[field] = copy.deepcopy(self.doc[field])
        skin = d["skins"][0]
        skin["inverseBindMatrices"] = copy_stream(skin["inverseBindMatrices"])
        for clip in d["animations"]:
            for sampler in clip["samplers"]:
                for key in ("input", "output"):
                    sampler[key] = copy_stream(sampler[key])
        write_glb(output, d, views)
        tris, signature, clips = check_rig.inspect(output)
        if signature != self.signature:
            raise ValueError("Export changed bind matrices, nodes or animation data")
        print(f"Verified {tris} triangles, {clips} unchanged clips")


def fit(source, donor):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    importer = {".glb": bpy.ops.import_scene.gltf, ".gltf": bpy.ops.import_scene.gltf,
                ".obj": bpy.ops.wm.obj_import, ".fbx": bpy.ops.import_scene.fbx}
    importer[source.suffix.lower()](filepath=str(source))
    objects = [o for o in bpy.context.scene.objects if o.type == "MESH" and len(o.data.polygons)]
    if not objects or any(o.find_armature() or o.data.shape_keys for o in objects):
        raise ValueError("Provide a static rest-pose mesh without armatures or shape keys")
    glb_export.select(objects)
    bpy.ops.object.parent_clear(type="CLEAR_KEEP_TRANSFORM")
    bpy.ops.object.make_single_user(object=True, obdata=True)
    if len(objects) > 1:
        bpy.ops.object.join()
    ob = bpy.context.active_object
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    # Uniform fit. Work in Blender axes (X, -Z, Y).
    bounds = np.array(ob.bound_box)
    size = np.ptp(bounds, axis=0)
    if size[2] <= 0 or size[0] > size[2] * 1.2 or min(size) < .035 * size[2]:
        raise ValueError("Expected an upright full body with depth. Check axes and remove scenery")
    target = donor.xyz[:, [0, 2, 1]] * [1, -1, 1]
    scale = donor.height / size[2]
    ob.scale = (scale,) * 3
    ob.location = (target.min(0) + target.max(0)) / 2 - bounds.mean(0) * scale
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    return ob


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("template", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--lod", type=Path)
    args = parser.parse_args(sys.argv[sys.argv.index("--") + 1:])
    if args.source.suffix.lower() not in {".glb", ".gltf", ".obj", ".fbx"}:
        parser.error("Use a static GLB, glTF, OBJ or FBX")
    outputs = [args.output] + ([args.lod] if args.lod else [])
    if len(set(p.resolve() for p in outputs)) != len(outputs) or any(
            p.suffix.lower() != ".glb" or p.exists() or p.is_symlink() for p in outputs):
        parser.error("Choose distinct new .glb output files")
    donor = Template(args.template.resolve())
    ob = fit(args.source.resolve(), donor)
    args.output.parent.mkdir(exist_ok=True, parents=True)
    with tempfile.TemporaryDirectory(dir=args.output.parent) as tmp:
        staged = []
        for i, out in enumerate(outputs):
            glb_export.thinned(ob, (16000, 4000)[i])
            if i:
                for image in bpy.data.images:
                    if image.source == "FILE" and min(image.size) > 256:
                        image.scale(image.size[0] // 2, image.size[1] // 2)
            glb_export.select([ob])
            static = Path(tmp).resolve() / f"static{i}.glb"
            bpy.ops.export_scene.gltf(filepath=str(static), use_selection=True, export_animations=False,
                                      export_vertex_color="ACTIVE", export_all_vertex_colors=False)
            path = Path(tmp) / f"result{i}.glb"
            donor.combine(static, path)
            staged.append(path)
        for path, out in zip(staged, outputs):
            out.parent.mkdir(exist_ok=True, parents=True)
            with out.open("xb") as file:
                file.write(path.read_bytes())
            print("GLB", out)


if __name__ == "__main__":
    main()
