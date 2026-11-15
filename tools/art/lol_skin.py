"""[U-485] League of Legends model → our sprite frames (run INSIDE Blender, called by tools/art/lol_skin_make.py).

    blender -b --factory-startup -P tools/art/lol_skin.py -- job.json

Reads the League files directly (no add-ons): .skn (mesh, v1–v4), .skl (new rig format), .anm compressed
(r3d2canm) and uncompressed v4 (r3d2anmd), a texture already converted to PNG. Skinning is done here with numpy:
global joint matrix × inverse bind matrix, weighted per vertex. For every animation of ours (idle / walk / cast /
attack / death) the League animation is sampled at even times; each pose is rendered in the 8 game directions with
the same camera / light as tools/art/blender_models.py, as <anim>_<dir>_<frame>.png.

[U-667] job "glb": <file> = the real 3D model instead (glb_main, plain python3 — no Blender): the League mesh, skeleton (its
joints by their League names, the ones the game asks for renamed: GAME_JOINTS) and every animation of job "anims" as one .glb in our asset format.
"""
import json
import math
import os
import struct
import sys
import time

import numpy as np

try:
    import bpy
except ImportError:  # [U-667] the .glb export (glb_main) runs without Blender
    bpy = None

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

PITCH = math.radians(51.7)  # (same as blender_models.py)
FRAMES = {"idle": 2, "walk": 6, "cast": 3, "attack": 3, "death": 3}


# ---------------------------------------------------------------- League files
def read_skn(path):
    b = open(path, "rb").read()
    magic, major, minor = struct.unpack_from("<IHH", b, 0)
    assert magic == 0x00112233, "not a .skn"
    o = 8
    subs = []
    if major > 0:
        (n,) = struct.unpack_from("<I", b, o)
        o += 4
        for _ in range(n):
            name = b[o:o + 64].split(b"\0")[0].decode(errors="replace")
            sv, vc, si, ic = struct.unpack_from("<4I", b, o + 64)
            subs.append((name, sv, vc, si, ic))
            o += 80
    vtype = 0
    if major == 4:
        o += 4  # flags
    ic, vc = struct.unpack_from("<2I", b, o)
    o += 8
    vsize = 52
    if major == 4:
        vsize, vtype = struct.unpack_from("<2I", b, o)
        o += 8 + 24 + 16  # bounding box + sphere
    idx = np.frombuffer(b, dtype="<u2", count=ic, offset=o).astype(np.int64)
    o += ic * 2
    raw = np.frombuffer(b, dtype=np.uint8, count=vc * vsize, offset=o).reshape(vc, vsize)
    pos = raw[:, 0:12].copy().view("<f4").reshape(vc, 3)
    bones = raw[:, 12:16].astype(np.int64)
    weights = raw[:, 16:32].copy().view("<f4").reshape(vc, 4)
    uv = raw[:, 44:52].copy().view("<f4").reshape(vc, 2)
    nrm = raw[:, 32:44].copy().view("<f4").reshape(vc, 3)  # [U-667]
    return pos, bones, weights, uv, idx.reshape(-1, 3), subs, nrm


def trs(t, q, s):
    x, y, z, w = q
    r = np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
                  [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                  [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])
    m = np.eye(4)
    m[:3, :3] = r * np.asarray(s)[None, :]
    m[:3, 3] = t
    return m


def read_skl(path):
    b = open(path, "rb").read()
    size, token, version = struct.unpack_from("<3I", b, 0)
    assert token == 0x22FD4FC3, "only the new .skl format is supported"
    flags, jc, infc = struct.unpack_from("<HHI", b, 12)
    joff, jidx, infoff = struct.unpack_from("<3i", b, 20)
    joints = []
    for i in range(jc):
        o = joff + i * 100
        jflags, jid, parent, _pad, nhash, radius = struct.unpack_from("<HhhhIf", b, o)
        lt = struct.unpack_from("<3f", b, o + 16)
        ls = struct.unpack_from("<3f", b, o + 28)
        lr = struct.unpack_from("<4f", b, o + 40)
        it = struct.unpack_from("<3f", b, o + 56)
        is_ = struct.unpack_from("<3f", b, o + 68)
        ir = struct.unpack_from("<4f", b, o + 80)
        (noff,) = struct.unpack_from("<i", b, o + 96)
        name = b[o + 96 + noff:].split(b"\0")[0].decode(errors="replace")
        joints.append(dict(id=jid, parent=parent, hash=nhash, name=name, lt=lt, ls=ls, lr=lr, inv=trs(it, ir, is_)))
    infl = list(struct.unpack_from(f"<{infc}H", b, infoff))
    return joints, infl


def elf_lower(s):
    h = 0
    for c in s.lower().encode():
        h = ((h << 4) + c) & 0xFFFFFFFF
        g = h & 0xF0000000
        if g:
            h ^= g >> 24
        h &= ~g & 0xFFFFFFFF
    return h


def quat_48(v0, v1, v2):
    bits = v0 | (v1 << 16) | (v2 << 32)
    mi = (bits >> 45) & 3
    s2 = 1.41421356237
    a = ((bits >> 30) & 0x7FFF) / 32767.0 * s2 - 1 / s2
    b = ((bits >> 15) & 0x7FFF) / 32767.0 * s2 - 1 / s2
    c = (bits & 0x7FFF) / 32767.0 * s2 - 1 / s2
    d = math.sqrt(max(0.0, 1 - (a * a + b * b + c * c)))
    return [(d, a, b, c), (a, d, b, c), (a, b, d, c), (a, b, c, d)][mi]


def read_anm(path):
    """→ duration, {joint hash: {"r": [(t, q)], "t": [(t, v)], "s": [(t, v)]}}"""
    b = open(path, "rb").read()
    magic = b[:8]
    tracks = {}
    if magic == b"r3d2canm":
        (jc, fc, jcc, dur, fps) = struct.unpack_from("<iiiff", b, 24)
        tmin = np.array(struct.unpack_from("<3f", b, 68)); tmax = np.array(struct.unpack_from("<3f", b, 80))
        smin = np.array(struct.unpack_from("<3f", b, 92)); smax = np.array(struct.unpack_from("<3f", b, 104))
        foff, jcoff, hoff = struct.unpack_from("<3i", b, 116)
        hashes = struct.unpack_from(f"<{jc}I", b, hoff + 12)
        for h in hashes:
            tracks[h] = {"r": [], "t": [], "s": []}
        for i in range(fc):
            t16, ji, v0, v1, v2 = struct.unpack_from("<5H", b, foff + 12 + i * 10)
            t = t16 / 65535.0 * dur
            joint, kind = ji & 0x3FFF, ji >> 14
            if joint >= jc:
                continue
            tr = tracks[hashes[joint]]
            if kind == 0:
                tr["r"].append((t, quat_48(v0, v1, v2)))
            elif kind == 1:
                tr["t"].append((t, tmin + (tmax - tmin) * np.array([v0, v1, v2]) / 65535.0))
            else:
                tr["s"].append((t, smin + (smax - smin) * np.array([v0, v1, v2]) / 65535.0))
        return dur, tracks
    if magic == b"r3d2anmd":
        (version,) = struct.unpack_from("<I", b, 8)
        if version != 4:
            raise ValueError(f"r3d2anmd v{version} not supported (v4 only)")
        # v4 (read from the files): track count, frame count, frame time, offsets (+12) of vectors / quaternions / frames;
        # every frame has one entry per track: joint hash, translation / scale / rotation index
        tc, fc, fdur = struct.unpack_from("<iif", b, 28)
        voff, qoff, foff = struct.unpack_from("<3i", b, 52)
        vec = np.frombuffer(b, dtype="<f4", count=(qoff - voff) // 4, offset=voff + 12).reshape(-1, 3)
        quats = np.frombuffer(b, dtype="<f4", count=(foff - qoff) // 4, offset=qoff + 12).reshape(-1, 4)
        for f in range(fc):
            for k in range(tc):
                h, ti, si, ri, _ = struct.unpack_from("<I4H", b, foff + 12 + (f * tc + k) * 12)
                tr = tracks.setdefault(h, {"r": [], "t": [], "s": []})
                t = f * fdur
                tr["t"].append((t, vec[ti])); tr["s"].append((t, vec[si])); tr["r"].append((t, quats[ri]))
        return fc * fdur, tracks
    raise ValueError(f"unknown animation format {magic!r}")


def sample(keys, t, default, quat=False):
    if not keys:
        return default
    keys = sorted(keys, key=lambda k: k[0])
    if t <= keys[0][0]:
        return keys[0][1]
    for (t0, a), (t1, b) in zip(keys, keys[1:]):
        if t0 <= t <= t1:
            u = 0.0 if t1 <= t0 else (t - t0) / (t1 - t0)
            a = np.asarray(a, dtype=float); b = np.asarray(b, dtype=float)
            if quat:
                if np.dot(a, b) < 0:
                    b = -b
                q = a * (1 - u) + b * u
                return q / max(1e-9, np.linalg.norm(q))
            return a * (1 - u) + b * u
    return keys[-1][1]


def pose(joints, tracks, t):
    """skin matrices (joint index → 4×4) at time t; joints without a track keep the bind pose"""
    by_id = {j["id"]: i for i, j in enumerate(joints)}
    glob = [None] * len(joints)
    for i, j in enumerate(joints):  # parents come first in .skl
        tr = tracks.get(j["hash"]) or tracks.get(elf_lower(j["name"])) or {}
        lt = sample(tr.get("t"), t, j["lt"]); ls = sample(tr.get("s"), t, j["ls"]); lr = sample(tr.get("r"), t, j["lr"], quat=True)
        m = trs(lt, lr, ls)
        p = j["parent"]
        glob[i] = glob[by_id[p]] @ m if p >= 0 and p in by_id else m
    return [glob[i] @ joints[i]["inv"] for i in range(len(joints))]


# ---------------------------------------------------------------- [U-667] the real 3D model: League files → .glb, no Blender
def _mat_q(m):
    """a 3 × 3 rotation → quaternion (x, y, z, w)"""
    t = np.trace(m)
    if t > 0:
        s = math.sqrt(t + 1.0) * 2
        q = ((m[2, 1] - m[1, 2]) / s, (m[0, 2] - m[2, 0]) / s, (m[1, 0] - m[0, 1]) / s, 0.25 * s)
    else:
        i = int(np.argmax(np.diag(m)))
        j, k = (i + 1) % 3, (i + 2) % 3
        s = math.sqrt(1.0 + m[i, i] - m[j, j] - m[k, k]) * 2
        q = [0.0] * 4
        q[i], q[j], q[k], q[3] = 0.25 * s, (m[j, i] + m[i, j]) / s, (m[k, i] + m[i, k]) / s, (m[k, j] - m[j, k]) / s
    q = np.array(q)
    return q / np.linalg.norm(q)


def _decompose(m):
    """4 × 4 → translation, rotation quaternion (x, y, z, w), scale"""
    sc = np.linalg.norm(m[:3, :3], axis=0)
    return m[:3, 3].copy(), _mat_q(m[:3, :3] / sc[None, :]), sc


def glb_main(job):
    """[U-667] the League mesh, skeleton and animations (job "anims": key → League .anm) → ONE .glb in our asset format
    (docs/RENDER3D.md): metres (the model job["height"] high), Y up, the front +Z, the origin under the feet, the texture inside.
    League space is glTF's with x mirrored: every matrix is mirrored (A · M · A⁻¹ — exact, no resampling of the rig); the joints'
    rest = the bind pose (from the inverse bind matrices), each animation sampled at GLB_FPS from the League keys (idle / walk /
    run / channel / dance end on their first pose: they loop)."""
    import json as js
    import struct as st
    pos, bones, weights, uv, tris, _subs, nrm = read_skn(job["skn"])
    joints, infl = read_skl(job["skl"])
    by_id = {j["id"]: i for i, j in enumerate(joints)}
    jb = np.vectorize(lambda x: by_id.get(int(x), 0))(np.array([infl[b] if b < len(infl) else 0 for b in bones.reshape(-1)]).reshape(bones.shape))
    P = np.diag([-1.0, 1.0, 1.0])
    lo, hi = (pos * [-1, 1, 1]).min(axis=0), (pos * [-1, 1, 1]).max(axis=0)
    k = job["height"] / max(1e-6, hi[1] - lo[1])
    feet = np.array([(lo[0] + hi[0]) / 2, lo[1], (lo[2] + hi[2]) / 2])  # (mirrored League space)
    A = np.eye(4)
    A[:3, :3] = k * P
    A[:3, 3] = -k * feet
    lin = np.eye(4)
    lin[:3, :3] = k * P
    lin_inv = np.linalg.inv(lin)
    # rest: G'_j = A · G_j · lin⁻¹ (G_j the League bind global = inverse of its inverse bind matrix); the locals from them
    G = [A @ np.linalg.inv(j["inv"]) @ lin_inv for j in joints]
    parent = [by_id.get(j["parent"], -1) if j["parent"] >= 0 else -1 for j in joints]
    rest = [np.linalg.inv(G[parent[i]]) @ G[i] if parent[i] >= 0 else G[i] for i in range(len(joints))]
    ibm = np.stack([np.linalg.inv(g).T.reshape(-1) for g in G]).astype(np.float32)  # (column-major)

    def local(i, tr, t):  # a joint's local matrix at time t, mirrored into our space
        L = trs(sample(tr.get("t"), t, joints[i]["lt"]), sample(tr.get("r"), t, joints[i]["lr"], quat=True), sample(tr.get("s"), t, joints[i]["ls"]))
        return (A if parent[i] < 0 else lin) @ L @ lin_inv
    v = (A[:3, :3] @ pos.T).T + A[:3, 3]
    n = (P @ nrm.T).T
    n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)
    idx = tris[:, ::-1].astype(np.uint32).ravel()  # (the mirror turns the winding: reversed)
    w = weights / np.maximum(weights.sum(axis=1, keepdims=True), 1e-9)
    # the binary buffer: accessors one after another (4-byte aligned)
    blob, views, accs = bytearray(), [], []

    def add(arr, comp, kind, target=None, minmax=False):
        arr = np.ascontiguousarray(arr)
        while len(blob) % 4:
            blob.append(0)
        view = {"buffer": 0, "byteOffset": len(blob), "byteLength": arr.nbytes}
        if target:
            view["target"] = target
        blob.extend(arr.tobytes())
        views.append(view)
        a = {"bufferView": len(views) - 1, "componentType": comp, "count": int(arr.shape[0]), "type": kind}
        if minmax:
            a["min"], a["max"] = arr.min(axis=0).tolist(), arr.max(axis=0).tolist()
        accs.append(a)
        return len(accs) - 1
    F, U16, U32 = 5126, 5123, 5125
    attrs = {"POSITION": add(v.astype(np.float32), F, "VEC3", 34962, True), "NORMAL": add(n.astype(np.float32), F, "VEC3", 34962),
             "TEXCOORD_0": add(uv.astype(np.float32), F, "VEC2", 34962), "JOINTS_0": add(jb.astype(np.uint16), U16, "VEC4", 34962),
             "WEIGHTS_0": add(w.astype(np.float32), F, "VEC4", 34962)}
    ind = add(idx, U32, "SCALAR", 34963)
    png = open(job["texture"], "rb").read()
    while len(blob) % 4:
        blob.append(0)
    views.append({"buffer": 0, "byteOffset": len(blob), "byteLength": len(png)})
    blob.extend(png)
    img_view = len(views) - 1
    inv_acc = add(ibm, F, "MAT4")
    names = [j["name"] for j in joints]
    for ours, league in GAME_JOINTS.items():  # (the joints the game asks for by name: bars over `head`, effects from `armR`)
        k = next((names.index(n) for n in league if n in names), -1)
        if k >= 0:
            names[k] = ours
    nodes = []
    for i, j in enumerate(joints):
        t, q, s = _decompose(rest[i])
        nodes.append({"name": names[i], "translation": t.tolist(), "rotation": q.tolist(), "scale": s.tolist(),
                      "children": [c for c in range(len(joints)) if parent[c] == i]})
    roots = [i for i in range(len(joints)) if parent[i] < 0]
    nodes.append({"name": "armature", "children": roots})
    nodes.append({"name": job.get("name", "model"), "mesh": 0, "skin": 0})
    anims = []
    loop = {"idle", "idle2", "walk", "run", "channel", "emote_dance", "form_idle", "form_walk"}
    some = np.concatenate([pos[::max(1, len(pos) // 600)], np.ones((len(pos[::max(1, len(pos) // 600)]), 1))], axis=1)
    some_j, some_w = jb[::max(1, len(pos) // 600)], weights[::max(1, len(pos) // 600)]

    def middle(tracks, t):  # where the posed body's middle stands (x, z in our space)
        skin = pose(joints, tracks, t)
        p = sum(some_w[:, q:q + 1] * np.einsum("vij,vj->vi", np.stack([skin[j] for j in some_j[:, q]]), some)[:, :3] for q in range(4))
        p = (A[:3, :3] @ p.T).T + A[:3, 3]
        return p[:, [0, 2]].mean(axis=0)
    home = middle({}, 0.0)
    for key, f in job["anims"].items():
        dur, tracks = read_anm(f)
        count = max(2, int(round(dur * GLB_FPS)))
        times = np.linspace(0.0, dur, count + 1).astype(np.float32)
        tr_of = [tracks.get(j["hash"]) or tracks.get(elf_lower(j["name"])) or {} for j in joints]
        samplers, channels = [], []
        t_acc = add(times, F, "SCALAR", minmax=True)
        accs[t_acc]["min"], accs[t_acc]["max"] = [float(times[0])], [float(times[-1])]
        # (as the sheets: a body the animation carries far away is pulled back to at most half its height from its spot)
        pull = []
        for t in times:
            sh = middle(tracks, float(t)) - home
            far = float(np.hypot(*sh))
            pull.append(sh * (1 - 0.5 * job["height"] / far) if far > 0.5 * job["height"] else np.zeros(2))
        for i in range(len(joints)):
            if not tr_of[i] and not (parent[i] < 0 and any(np.any(p) for p in pull)):
                continue
            ms = [local(i, tr_of[i], float(t)) for t in times]
            if parent[i] < 0:
                for m, p in zip(ms, pull):
                    m[0, 3] -= p[0]
                    m[2, 3] -= p[1]
            if key in loop:  # (a loop ends on its first pose)
                ms[-1] = ms[0]
            parts = [_decompose(m) for m in ms]
            for path, col, kind in (("translation", 0, "VEC3"), ("rotation", 1, "VEC4"), ("scale", 2, "VEC3")):
                vals = np.stack([p[col] for p in parts]).astype(np.float32)
                if path == "rotation":  # (neighbouring keys on the same side: no long way round)
                    for r in range(1, len(vals)):
                        if np.dot(vals[r], vals[r - 1]) < 0:
                            vals[r] = -vals[r]
                samplers.append({"input": t_acc, "output": add(vals, F, kind), "interpolation": "LINEAR"})
                channels.append({"sampler": len(samplers) - 1, "target": {"node": i, "path": path}})
        anims.append({"name": key, "samplers": samplers, "channels": channels})
    doc = {"asset": {"version": "2.0", "generator": "elemental-moba tools/art/lol_skin.py"}, "scene": 0,
           "scenes": [{"nodes": [len(joints), len(joints) + 1]}], "nodes": nodes,
           "skins": [{"joints": list(range(len(joints))), "inverseBindMatrices": inv_acc, "skeleton": len(joints)}],
           "meshes": [{"primitives": [{"attributes": attrs, "indices": ind, "material": 0}]}],
           "materials": [{"pbrMetallicRoughness": {"baseColorTexture": {"index": 0}, "metallicFactor": 0.0, "roughnessFactor": 0.7}}],
           "textures": [{"source": 0, "sampler": 0}], "samplers": [{"magFilter": 9729, "minFilter": 9987}],
           "images": [{"bufferView": img_view, "mimeType": "image/png"}], "animations": anims,
           "accessors": accs, "bufferViews": views, "buffers": [{"byteLength": len(blob)}]}
    text = js.dumps(doc, separators=(",", ":")).encode()
    text += b" " * (-len(text) % 4)
    blob += b"\0" * (-len(blob) % 4)
    os.makedirs(os.path.dirname(job["glb"]), exist_ok=True)
    with open(job["glb"], "wb") as fh:
        fh.write(st.pack("<III", 0x46546C67, 2, 12 + 8 + len(text) + 8 + len(blob)))
        fh.write(st.pack("<II", len(text), 0x4E4F534A) + text)
        fh.write(st.pack("<II", len(blob), 0x004E4942) + bytes(blob))
    print(f"GLB {job['glb']} triangles {len(tris)} joints {len(joints)} actions {','.join(job['anims'])}", flush=True)


GLB_FPS = 30  # [U-667]
GAME_JOINTS = {"head": ("Head",), "armR": ("R_Buffbone_Glb_Hand_Loc", "R_Hand"), "armL": ("L_Buffbone_Glb_Hand_Loc", "L_Hand")}  # [U-667]


# ---------------------------------------------------------------- Blender
def scene(job):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    sc.cycles.device = "CPU"
    if os.environ.get("EM_GPU"):  # [U-597] render on the graphics card (as tools/art/art_model_blender.py)
        prefs = bpy.context.preferences.addons["cycles"].preferences
        for kind in ("OPTIX", "CUDA"):
            try:
                prefs.compute_device_type = kind
                prefs.get_devices()
                if any(d.type == kind for d in prefs.devices):
                    for d in prefs.devices:
                        d.use = d.type == kind
                    sc.cycles.device = "GPU"
                    break
            except TypeError:
                pass
    sc.cycles.samples = job.get("samples", 12)
    sc.cycles.use_denoising = True
    if sc.cycles.device == "GPU":  # [U-639] denoised on the card too (on the processor it was most of the time of a frame)
        sc.cycles.denoiser = "OPTIX"
    sc.render.use_persistent_data = True  # [U-639] the scene stays loaded between the thousands of small pictures
    sc.cycles.filter_width = job.get("filter", 1.5)  # [U-639] 1.0 = sharper edges (the game shows the frames bigger than rendered)
    sc.render.film_transparent = True
    sc.render.image_settings.file_format = "PNG"
    sc.render.image_settings.color_mode = "RGBA"
    sc.view_settings.view_transform = "Standard"
    world = bpy.data.worlds.new("w")
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs[0].default_value = (0.55, 0.58, 0.65, 1)
    world.node_tree.nodes["Background"].inputs[1].default_value = 0.6
    sc.world = world
    sun = bpy.data.lights.new("sun", "SUN")
    sun.energy = 2.6
    so = bpy.data.objects.new("sun", sun)
    so.rotation_euler = (math.radians(40), math.radians(-25), math.radians(-30))
    sc.collection.objects.link(so)
    cam = bpy.data.cameras.new("cam")
    cam.type = "ORTHO"
    cam.ortho_scale = job["ortho"]
    co = bpy.data.objects.new("cam", cam)
    sc.collection.objects.link(co)
    sc.camera = co
    co.location = (0, -30 * math.cos(PITCH), 30 * math.sin(PITCH))
    co.rotation_euler = (math.pi / 2 - PITCH, 0, 0)
    cam.shift_y = job["anchor"] - 0.5
    sc.render.resolution_x = sc.render.resolution_y = job["px"]
    return sc


def main():
    job = json.load(open(sys.argv[sys.argv.index("--") + 1]))
    if job.get("glb"):  # [U-667]
        glb_main(job)
        return
    import frame_fit  # [U-630]
    pos, bones, weights, uv, tris, _subs, _nrm = read_skn(job["skn"])
    joints, infl = read_skl(job["skl"])
    jb = np.array([infl[b] if b < len(infl) else 0 for b in bones.reshape(-1)]).reshape(bones.shape)
    by_id = {j["id"]: i for i, j in enumerate(joints)}
    jb = np.vectorize(lambda x: by_id.get(int(x), 0))(jb)
    # League (y up, left-handed) → Blender (z up): (x, y, z) → (−x, −z, y); the model faces −Y like ours
    def to_blender(p):
        return np.stack([-p[:, 0], -p[:, 2], p[:, 1]], axis=1)
    bind = to_blender(pos)
    lo, hi = bind.min(axis=0), bind.max(axis=0)
    scale = job["height"] / max(1e-6, hi[2] - lo[2])
    centre = np.array([(lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2, lo[2]])

    sc = scene(job)
    root = bpy.data.objects.new("root", None)
    sc.collection.objects.link(root)
    me = bpy.data.meshes.new("lol")
    me.from_pydata(((bind - centre) * scale).tolist(), [], tris.tolist())
    uvl = me.uv_layers.new()
    loop_uv = np.array([(uv[v][0], 1.0 - uv[v][1]) for poly in me.polygons for v in poly.vertices], dtype=np.float32)
    uvl.data.foreach_set("uv", loop_uv.reshape(-1))
    for p in me.polygons:
        p.use_smooth = True
    ob = bpy.data.objects.new("lol", me)
    ob.parent = root
    sc.collection.objects.link(ob)
    # textures: one for everything, or per sub-mesh ({"default": png, "<sub-mesh name>": png})
    texs = job["texture"] if isinstance(job["texture"], dict) else {"default": job["texture"]}
    mats = {}
    def material_for(path):
        if path not in mats:
            mat = bpy.data.materials.new(os.path.basename(path))
            mat.use_nodes = True
            nt = mat.node_tree
            bsdf = nt.nodes["Principled BSDF"]
            bsdf.inputs["Roughness"].default_value = 0.7
            img = nt.nodes.new("ShaderNodeTexImage")
            img.image = bpy.data.images.load(path)
            img.interpolation = "Cubic"  # [U-639] the 512 px League texture is magnified: smooth, not blocky
            nt.links.new(img.outputs["Color"], bsdf.inputs["Base Color"])
            if os.path.basename(path).startswith("glow_"):  # [U-639] a glowing look (World Ender): its bright parts light up
                nt.links.new(img.outputs["Color"], bsdf.inputs["Emission Color"])
                bsdf.inputs["Emission Strength"].default_value = 0.8
            me.materials.append(mat)
            mats[path] = len(me.materials) - 1
        return mats[path]
    tri_mat = np.zeros(len(tris), dtype=np.int32)
    for name, _sv, _vc, si, ic in _subs or [("", 0, 0, 0, len(tris) * 3)]:
        tri_mat[si // 3:(si + ic) // 3] = material_for(texs.get(name, texs["default"]))
    me.polygons.foreach_set("material_index", tri_mat)

    out = job["out"]
    os.makedirs(out, exist_ok=True)
    v4 = np.concatenate([pos, np.ones((len(pos), 1))], axis=1)
    home = ((bind - centre) * scale)[:, :2].mean(axis=0)

    def posed(tracks, t):
        skin = pose(joints, tracks, t)
        res = np.zeros((len(pos), 3))
        for k in range(4):  # 4 influences per vertex
            w = weights[:, k:k + 1]
            if not np.any(w):
                continue
            mats = np.stack([skin[j] for j in jb[:, k]])  # (V, 4, 4)
            res += w * np.einsum("vij,vj->vi", mats, v4)[:, :3]
        co = (to_blender(res) - centre) * scale
        # [U-630] the model stays on its spot: an animation that carries the whole body far away (a death that flies off) is
        # pulled back to at most half its height from the feet point; the game moves the unit itself. Small lunges stay.
        shift = co[:, :2].mean(axis=0) - home
        far, limit = float(np.hypot(*shift)), 0.5 * job["height"]
        if far > limit:
            co[:, :2] -= shift * (1 - limit / far)
        return co

    done = {}  # key → (frames, fps), for packing
    plan = []  # (anim, tracks, [times])
    for anim, spec in job["anims"].items():
        sp = spec if isinstance(spec, dict) else {"file": spec}
        dur, tracks = read_anm(sp["file"])
        # frames: by length (`rate` per second, default 5), at least 2, at most `max` (job["max_frames"]); fps so it plays at
        # real speed, or over `time` seconds when given [U-597]
        n = FRAMES.get(anim) if job.get("fixed_frames") else max(2, min(sp.get("max", job.get("max_frames", 5)), round(dur * sp.get("rate", 5))))
        hold = anim in ("death",) or anim.startswith("cast") or anim.startswith("form_cast") or "attack" in anim or anim == "crit"
        done[anim] = (n, max(1, round(n / max(0.1, sp.get("time") or dur))))
        plan.append((anim, tracks, [dur * (f / max(1, n - 1) if hold else f / n) for f in range(n)]))  # one-shot animations end on their last pose
    turns = [90 - d * 45 for d in range(8)]
    ppm = job.get("ppm")  # [U-639] pixels per metre: every animation is rendered in its own window (frame_fit.window)
    windows = {}
    if ppm or job.get("fit"):  # [U-630] a frame big enough for every pose (wings, swings, the fall of the death animation)
        ext = frame_fit.Extent()
        for anim, tracks, times in plan:
            one = frame_fit.Extent()
            for t in times:
                one.add(posed(tracks, t), turns)
            print(f"EXTENT {anim}: side {one.side:.2f} up {one.up:.2f} down {one.down:.2f} m", flush=True)
            ext.merge(one)
            if ppm:
                windows[anim] = frame_fit.window(one, ppm)
                done[anim] = (*done[anim], *windows[anim])  # (frames, fps, width, height, feet y)
        if ppm:
            sc["em_ppm"] = ppm
        else:
            frame_fit.apply(job, ext, sc.camera.data, sc)
    base_mats = np.zeros(len(me.polygons), dtype=np.int32)
    me.polygons.foreach_get("material_index", base_mats)
    for anim, tracks, times in plan:
        sp = job["anims"][anim] if isinstance(job["anims"][anim], dict) else {}
        # [U-639] an animation may wear another texture (World Ender: the glowing body)
        me.polygons.foreach_set("material_index", np.full(len(base_mats), material_for(sp["texture"]), dtype=np.int32) if sp.get("texture") else base_mats)
        if ppm:
            frame_fit.aim(sc.camera.data, sc, *windows[anim])
        started = time.time()
        for f, t in enumerate(times):
            if all(os.path.exists(os.path.join(out, f"{anim}_{d}_{f}.png")) for d in range(8)):
                continue  # [U-597] rendered by a stopped run already
            me.vertices.foreach_set("co", posed(tracks, t).astype(np.float32).reshape(-1))
            me.update()
            for d in range(8):
                root.rotation_euler.z = math.radians(turns[d])
                sc.render.filepath = os.path.join(out, f"{anim}_{d}_{f}.png")
                bpy.ops.render.render(write_still=True)
        print(f"ANIM DONE {anim} {time.time() - started:.1f} s", flush=True)
    with open(os.path.join(out, "frames.json"), "w") as fh:
        json.dump(done, fh)
    with open(os.path.join(out, "done"), "w") as fh:
        fh.write("ok")


if __name__ == "__main__":  # (blender -P runs it as __main__ too)
    main()
