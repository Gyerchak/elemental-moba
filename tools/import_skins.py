"""Offline converter for the desktop client. See docs/skin-import.md."""
import bisect
import hashlib
import io
import json
import math
import os
from pathlib import Path, PurePosixPath
import re
import stat
import struct
import sys
import tempfile
import zipfile
import zlib

MIB = 1024 * 1024
MAX_FILE = 128 * MIB
MAX_TOTAL = 256 * MIB
MAX_ENTRIES = 4096
PACKAGES = (".zip", ".fantome", ".modpkg", ".wad", ".wad.client")
IMAGES = (".png", ".bmp", ".jpg", ".jpeg", ".dds", ".tex")
ASSETS = IMAGES + (".glb", ".skn", ".skl", ".anm")
MOTION_FILES = (".gait.txt", ".clips.txt", ".takes")


def check(ok, reason="invalid or truncated file"):
    if not ok:
        raise ValueError(reason)


def path_name(name):
    name = name.replace("\\", "/").rstrip("/")
    check(0 < len(name) <= 512 and ":" not in name and not re.search(r"[\x00-\x1f]", name)
          and all(p not in ("", ".", "..") for p in name.split("/")), "unsafe member name")
    return name.lower()


def read_file(p):
    check(not p.is_symlink() and p.is_file() and p.stat().st_size <= MAX_FILE, "unsafe or oversized file")
    with p.open("rb") as f:
        data = f.read(MAX_FILE + 1)
    check(len(data) <= MAX_FILE)
    return data


def unpack(data, mode, size):
    check(size <= MAX_FILE, "oversized chunk")
    if mode == 0:
        result = data
    elif mode == 1:
        dec = zlib.decompressobj(31)
        result = dec.decompress(data, size + 1)
        check(dec.eof)
    elif mode == 3:
        try:
            from compression import zstd
            dec = zstd.ZstdDecompressor(options={zstd.DecompressionParameter.window_log_max: 27})
        except ImportError:
            import zstandard
            dec = zstandard.ZstdDecompressor(max_window_size=131072)
            with dec.stream_reader(data) as stream:
                result = stream.read(size + 1)
        else:
            result = dec.decompress(data, size + 1)
            check(dec.eof and not dec.unused_data, "unsupported multi-frame chunk")
    else:
        raise ValueError("unsupported compression")
    check(len(result) == size, "chunk length mismatch")
    return result


def modpkg(data):
    # LeagueToolkit league-mod/crates/ltk_modpkg/src/{read,chunk}.rs, v1.
    magic, version, signature, count = struct.unpack_from("<8sIII", data)
    check(magic == b"_modpkg_" and version == 1, "expected modpkg v1")
    check(count <= MAX_ENTRIES and signature <= MIB)
    cursor = 20 + signature

    def integer():
        nonlocal cursor
        value, = struct.unpack_from("<I", data, cursor)
        cursor += 4
        return value

    def strings():
        nonlocal cursor
        n = integer()
        check(n <= MAX_ENTRIES)
        names = []
        for _ in range(n):
            end = data.index(b"\0", cursor, cursor + 513)
            names.append(path_name(data[cursor:end].decode()))
            cursor = end + 1
        return names

    n = integer()
    check(n <= 256)
    layers = []
    for _ in range(n):
        size = integer()
        check(size <= 512)
        layers.append(data[cursor:cursor + size].decode().lower())
        cursor += size + 4
    paths, wads = strings(), strings()
    cursor = (cursor + 7) & ~7
    row = struct.Struct("<QQBQQQQIII")
    for i in range(count):
        _, at, kind, packed, size, _, _, path, layer, wad = row.unpack_from(data, cursor + row.size * i)
        check(path < len(paths) and at >= cursor + row.size * count and at + packed <= len(data))
        if layer != 0xffffffff and layers[layer] != "base":
            continue
        name = paths[path]
        if wad != 0xffffffff:
            name = wads[wad] + "/" + name
        if not name.startswith("_meta_/"):
            check(kind in (0, 1))
            yield name, at, packed, size, 3 * kind


def wad(data):
    magic, major, minor = struct.unpack_from("<2sBB", data)
    check(magic == b"RW" and major in (1, 2, 3), "expected WAD v1–3")
    offset = (0, 8, 100, 268)[major]
    count, = struct.unpack_from("<I", data, offset)
    check(count <= MAX_ENTRIES)
    for i in range(count):
        key, at, packed, size, kind = struct.unpack_from("<QIIIB", data, offset + 4 + i * (24 if major == 1 else 32))
        check(at + packed <= len(data))
        kind &= 15
        if kind != 2:  # no redirects
            yield f"{key:016x}", at, packed, size, 3 if kind == 4 else kind


def assets(files):
    """Member names are lookup keys only. Never extract paths or load code."""
    check(sum(p.stat().st_size for p, _ in files) <= MAX_TOTAL, "input larger than 256 MiB")
    items = {}
    total = entries = 0

    def reserve(size):
        nonlocal total, entries
        total += size
        entries += 1
        check(entries <= MAX_ENTRIES and size <= MAX_FILE and total <= MAX_TOTAL, "package too large")

    def add(name, data):
        if name.endswith((".wad", ".wad.client", ".modpkg")):
            is_wad = not name.endswith(".modpkg")
            for child, at, packed, size, mode in (wad if is_wad else modpkg)(data):
                if not is_wad and not child.endswith(ASSETS):
                    continue
                reserve(size)
                raw = unpack(data[at:at + packed], mode, size)
                if is_wad:
                    # WADs often carry only path hashes. Recognize standalone assets by header.
                    ext = {b"3\x22\x11\0": ".skn", b"TEX\0": ".tex", b"DDS ": ".dds",
                           b"glTF": ".glb", b"\x89PNG": ".png"}.get(raw[:4])
                    if raw[4:8] == b"\xc3\x4f\xfd\x22":
                        ext = ".skl"
                    if not ext:
                        continue
                    child += ext
                key = name + "/" + child
                check(key not in items, "duplicate asset")
                items[key] = raw
        elif name.endswith(ASSETS):
            check(name not in items, "duplicate asset")
            items[name] = data

    for p, rel in files:
        name = path_name(rel)
        check(not name.endswith((".7z", ".rar")), "unpack RAR/7z yourself first")
        if name.endswith((".fantome", ".zip")):
            data = read_file(p)
            # Bound the central directory before zipfile builds its file list.
            end = data.rfind(b"PK\x05\x06", max(0, len(data) - 65557))
            check(end >= 0 and end + 22 <= len(data), "not a ZIP/Fantome package")
            count, directory = struct.unpack_from("<HI", data, end + 10)
            check(count <= MAX_ENTRIES and directory <= 4 * MIB and data[end-20:end-16] != b"PK\x06\x07",
                  "oversized ZIP or ZIP64 unsupported")
            with zipfile.ZipFile(io.BytesIO(data)) as archive:
                check(len(archive.filelist) == count)
                for info in archive.filelist:
                    key = path_name(info.orig_filename)
                    check(not stat.S_ISLNK(info.external_attr >> 16) and not info.flag_bits & 1, "link or encrypted file")
                    reserve(info.file_size)
                    if not info.is_dir() and key.endswith(ASSETS + (".wad", ".wad.client")):
                        check(info.compress_type in (0, 8), "ZIP needs store or deflate")
                        with archive.open(info) as stream:
                            raw = stream.read(info.file_size + 1)
                        check(len(raw) == info.file_size)
                        add(key, raw)
        else:
            reserve(p.stat().st_size)
            add(name, read_file(p))
    return items


def png(raw):
    from PIL import Image
    if raw.startswith(b"TEX\0"):
        w, h, extended, kind, resource, flags = struct.unpack_from("<HH4B", raw, 4)
        check(kind in (0, 1, 3) and not extended and resource == 0, "unsupported TEX format")
        check(0 < w <= 4096 and 0 < h <= 4096)
        size = ((w + 3) // 4) * ((h + 3) // 4) * (8 if kind == 1 else 16) if kind else w * h * 4
        check(len(raw) >= 12 + size)
        # Mip zero comes last in TEX.
        image = (Image.frombytes("RGBA", (w, h), raw[-size:], "bcn", (kind, "DXT1" if kind == 1 else "DXT5"))
                 if kind else Image.frombytes("RGBA", (w, h), raw[-size:], "raw", "BGRA"))
    else:
        image = Image.open(io.BytesIO(raw), formats=("PNG", "BMP", "JPEG", "DDS"))
        check(max(image.size) <= 4096, "texture exceeds 4096 pixels")
    out = io.BytesIO()
    image.convert("RGBA").save(out, "PNG", compress_level=2)
    return out.getvalue()


def glb(data, atlas=False):
    """Check buffer ranges and the graph before the renderer walks imported nodes."""
    magic, version, length, n, kind = struct.unpack_from("<4sIII4s", data)
    check((magic, version, length, kind) == (b"glTF", 2, len(data), b"JSON") and n <= 8*MIB, "invalid GLB 2")
    m, kind = struct.unpack_from("<I4s", data, 20+n)
    check(kind == b"BIN\0" and 28+n+m == length)
    doc = json.loads(data[20:20+n])

    def validate_tree(value, depth=0):
        check(depth <= 48, "GLB JSON too deep")
        if isinstance(value, (dict, list)):
            for child in value.values() if isinstance(value, dict) else value:
                validate_tree(child, depth + 1)
        elif isinstance(value, (int, float)):
            check(math.isfinite(value) and abs(value) <= 2147483647, "invalid GLB number")

    validate_tree(doc)
    for field in ("nodes", "meshes", "animations", "skins", "images", "materials", "textures", "accessors", "bufferViews"):
        check(isinstance(doc.get(field, []), list))
    for texture in doc.get("textures", []):
        check(type(texture["source"]) is int and 0 <= texture["source"] < len(doc["images"]))
    check(0 <= m - doc["buffers"][0]["byteLength"] <= 3)
    check(doc["asset"]["version"] == "2.0" and len(doc["buffers"]) == 1 and "uri" not in doc["buffers"][0])
    nodes, meshes = doc["nodes"], doc["meshes"]
    skins, images = doc.get("skins", []), doc.get("images", [])
    check(0 < len(nodes) <= 4096 and len(skins) <= 1 and len(images) <= 32)
    check(not atlas or len(images) == 1, "an alternate atlas requires a single-image model")
    parent = {}
    for i, node in enumerate(nodes):
        for c in node.get("children", []):
            check(type(c) is int and 0 <= c < len(nodes) and c not in parent)
            parent[c] = i
        if "skin" in node:
            check(node["skin"] == 0 and skins)
    for i in range(len(nodes)):
        depth = 0
        while i in parent:
            i = parent[i]
            depth += 1
            check(depth <= 256, "cyclic or deep node graph")
    for skin in skins:
        js = skin["joints"]
        check(0 < len(js) <= 256 and all(type(j) is int and 0 <= j < len(nodes) for j in js))
    views, accs = doc["bufferViews"], doc["accessors"]
    for v in views:
        start, size = v.get("byteOffset", 0), v["byteLength"]
        check(v["buffer"] == 0 and type(start) is type(size) is int and 0 < size <= m and 0 <= start <= m-size)
    for a in accs:
        check(0 <= a["bufferView"] < len(views) and "sparse" not in a)
        v = views[a["bufferView"]]
        step = {5120:1, 5121:1, 5122:2, 5123:2, 5125:4, 5126:4}[a["componentType"]]
        width = step * {"SCALAR":1, "VEC2":2, "VEC3":3, "VEC4":4, "MAT4":16}[a["type"]]
        count, off, stride = a["count"], a.get("byteOffset", 0), v.get("byteStride", width)
        check(all(type(x) is int for x in (count, off, stride)) and 0 < count <= 3000000 and 0 <= off
              and width <= stride <= 252 and off + (count-1)*stride + width <= v["byteLength"])
    pixels = 0
    for image in images:
        check("uri" not in image and 0 <= image["bufferView"] < len(views), "embed images in GLB")
        v = views[image["bufferView"]]
        pos = 28+n + v.get("byteOffset", 0)
        check(v["byteLength"] >= 33 and data[pos:pos+8] == b"\x89PNG\r\n\x1a\n", "expected embedded PNG")
        w, h = struct.unpack_from(">II", data, pos+16)
        pixels += w*h
        check(0 < w <= 4096 and 0 < h <= 4096 and pixels <= 32*MIB)
    vertices = indices = samples = 0

    def accessor(index):
        check(type(index) is int and 0 <= index < len(accs))
        return accs[index]

    for node in nodes:
        if "mesh" not in node:
            continue
        check(0 <= node["mesh"] < len(meshes))
        for p in meshes[node["mesh"]]["primitives"]:
            check(p.get("mode", 4) == 4, "only triangle meshes are supported")
            at = p["attributes"]
            pos = accessor(at["POSITION"])
            check(pos["type"] == "VEC3" and all(accessor(k)["count"] == pos["count"] for k in at.values()))
            if "JOINTS_0" in at:
                check(accessor(at["JOINTS_0"])["componentType"] in (5121, 5123))
            vertices += pos["count"]
            if "indices" in p:
                ix = accessor(p["indices"])
                check(ix["type"] == "SCALAR" and ix["componentType"] in (5121, 5123, 5125))
                indices += ix["count"]
            else:
                indices += pos["count"]
            check(vertices <= 1000000 and indices <= 3000000)
    check(vertices >= 3 and indices % 3 == 0 and indices, "no triangles")
    for anim in doc.get("animations", []):
        for c in anim["channels"]:
            s = anim["samplers"][c["sampler"]]
            samples += accessor(s["input"])["count"] + accessor(s["output"])["count"]
            check(samples <= 4000000)
    # Canonicalize keys and escapes so Python and the compact client JSON reader
    # see precisely the same object, even with duplicate or escaped input keys.
    text = json.dumps(doc, ensure_ascii=False, allow_nan=False, separators=(",", ":")).encode()
    text += b" " * (-len(text) % 4)
    header = struct.pack("<4sIII4s", b"glTF", 2, 28+len(text)+m, len(text), b"JSON")
    return header + text + data[20+n:]


# Mesh, bind-pose and clip conversion adapted from this project's earlier
# tools/art/lol_skin.py (027f0359). Input values here are bounded byte arrays.
def read_skn(path):
    b = path
    magic, major, minor = struct.unpack_from("<IHH", b, 0)
    check(magic == 0x00112233 and major <= 4, "invalid SKN")
    o = 8
    subs = []
    if major > 0:
        (n,) = struct.unpack_from("<I", b, o)
        o += 4
        check(n <= 512)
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
    check(3 <= vc <= 65536 and 3 <= ic <= 3000000 and ic % 3 == 0 and 52 <= vsize <= 80)
    idx = np.frombuffer(b, dtype="<u2", count=ic, offset=o).astype(np.int64)
    o += ic * 2
    raw = np.frombuffer(b, dtype=np.uint8, count=vc * vsize, offset=o).reshape(vc, vsize)
    pos = raw[:, 0:12].copy().view("<f4").reshape(vc, 3)
    bones = raw[:, 12:16].astype(np.int64)
    weights = raw[:, 16:32].copy().view("<f4").reshape(vc, 4)
    uv = raw[:, 44:52].copy().view("<f4").reshape(vc, 2)
    nrm = raw[:, 32:44].copy().view("<f4").reshape(vc, 3)  # [U-667]
    check(idx.max() < vc and all(np.isfinite(a).all() for a in (pos, weights, uv, nrm)))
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
    b = path
    size, token, version = struct.unpack_from("<3I", b, 0)
    check(token == 0x22FD4FC3, "expected modern SKL")
    flags, jc, infc = struct.unpack_from("<HHI", b, 12)
    joff, jidx, infoff = struct.unpack_from("<3i", b, 20)
    check(0 < jc <= 256 and 0 < infc <= 256 and joff >= 0 and infoff >= 0, "invalid SKL joints")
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
        check(0 <= o + 96 + noff < len(b))
        name = b[o + 96 + noff:o + 96 + noff + 256].split(b"\0")[0].decode(errors="replace")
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
    b = path
    magic = b[:8]
    tracks = {}
    if magic == b"r3d2canm":
        (jc, fc, jcc, dur, fps) = struct.unpack_from("<iiiff", b, 24)
        tmin = np.array(struct.unpack_from("<3f", b, 68)); tmax = np.array(struct.unpack_from("<3f", b, 80))
        smin = np.array(struct.unpack_from("<3f", b, 92)); smax = np.array(struct.unpack_from("<3f", b, 104))
        foff, jcoff, hoff = struct.unpack_from("<3i", b, 116)
        check(0 < jc <= 256 and 0 < fc <= 80000 and 0 < dur <= 20 and min(foff, hoff) >= 0)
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
        check(0 < tc <= 256 and 0 < fc <= 1000 and tc * fc <= 80000 and 0 < fc * fdur <= 20)
        check(0 <= voff <= qoff <= foff <= len(b))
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
    pos = bisect.bisect_left(keys, t, key=lambda k: k[0])
    if t <= keys[0][0]:
        return keys[0][1]
    if 0 < pos < len(keys):
        (t0, a), (t1, b) = keys[pos-1], keys[pos]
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


def rigged_glb(job):
    """[U-667] the League mesh, skeleton and animations (job "anims": key → League .anm) → ONE .glb in our asset format
    (docs/RENDER3D.md): metres (the model job["height"] high), Y up, the front +Z, the origin under the feet, the texture inside.
    League space is glTF's with x mirrored: every matrix is mirrored (A · M · A⁻¹ — exact, no resampling of the rig); the joints'
    rest = the bind pose (from the inverse bind matrices), each animation sampled at GLB_FPS from the League keys (idle / walk /
    run / channel / dance end on their first pose: they loop)."""
    import json as js
    import struct as st
    global np
    import numpy as np
    pos, bones, weights, uv, tris, _subs, nrm = read_skn(job["skn"])
    joints, infl = read_skl(job["skl"])
    by_id = {j["id"]: i for i, j in enumerate(joints)}
    check(len(by_id) == len(joints) and all(j["parent"] < 0 or by_id.get(j["parent"], i) < i
                                            for i, j in enumerate(joints)), "invalid SKL hierarchy")
    check(all(k in by_id for k in infl) and np.all((weights == 0) | (bones < len(infl))), "SKN/SKL mismatch")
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
    png = job["texture"]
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
        for track in tracks.values():
            for keys in track.values():
                keys.sort(key=lambda k: k[0])
        count = max(2, int(round(dur * GLB_FPS)))
        times = np.linspace(0.0, dur, count + 1).astype(np.float32)
        tr_of = [tracks.get(j["hash"]) or tracks.get(elf_lower(j["name"])) or {} for j in joints]
        check(any(tr_of), f"{key} animation and skeleton share no joint names")
        samplers, channels = [], []
        t_acc = add(times, F, "SCALAR", minmax=True)
        accs[t_acc]["min"], accs[t_acc]["max"] = [float(times[0])], [float(times[-1])]
        # (a body the animation carries far away is pulled back to at most half its height from its spot: the game moves the unit)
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
    # The game falls back from run to walk but not the other way round.
    # Reuse the same accessors if the only supplied movement loop is a run.
    if "run" in job["anims"] and "walk" not in job["anims"]:
        run = next(a for a in anims if a["name"] == "run")
        anims.append(dict(run, name="walk"))
    doc = {"asset": {"version": "2.0", "generator": "elemental-moba tools/import_skins.py"}, "scene": 0,
           "scenes": [{"nodes": [len(joints), len(joints) + 1]}], "nodes": nodes,
           "skins": [{"joints": list(range(len(joints))), "inverseBindMatrices": inv_acc, "skeleton": len(joints)}],
           "meshes": [{"primitives": [{"attributes": attrs, "indices": ind, "material": 0}]}],
           "materials": [{"pbrMetallicRoughness": {"baseColorTexture": {"index": 0}, "metallicFactor": 0.0, "roughnessFactor": 0.7}}],
           "textures": [{"source": 0, "sampler": 0}], "samplers": [{"magFilter": 9729, "minFilter": 9987}],
           "images": [{"bufferView": img_view, "mimeType": "image/png"}], "animations": anims,
           "accessors": accs, "bufferViews": views, "buffers": [{"byteLength": len(blob)}]}
    text = js.dumps(doc, allow_nan=False, separators=(",", ":")).encode()
    text += b" " * (-len(text) % 4)
    blob += b"\0" * (-len(blob) % 4)
    return st.pack("<4sIII4s", b"glTF", 2, 28+len(text)+len(blob), len(text), b"JSON") + text + st.pack("<I4s", len(blob), b"BIN\0") + blob


GLB_FPS = 20  # [U-667]
GAME_JOINTS = {"head": ("Head",), "armR": ("R_Buffbone_Glb_Hand_Loc", "R_Hand"), "armL": ("L_Buffbone_Glb_Hand_Loc", "L_Hand")}  # [U-667]


def slug(text):
    return re.sub("[^a-z0-9]+", "_", text.lower()).strip("_")[:64]


def stem(name):
    name = PurePosixPath(name).name.lower()
    for ext in PACKAGES + ASSETS:
        if name.endswith(ext):
            return name[:-len(ext)]
    return name


def discover(root, ids):
    """Explicit target directories take precedence over names inside the package."""
    seen = 0

    def children(d):
        nonlocal seen
        entries = []
        for p in d.iterdir():
            seen += 1
            check(seen <= MAX_ENTRIES, "too many input files")
            if not p.name.startswith("."):
                entries.append(p)
        return sorted(entries)

    def walk(d, depth=0):
        check(depth <= 12, "directory nesting too deep")
        for p in children(d):
            check(not p.is_symlink(), "symbolic link in source")
            if p.is_dir():
                yield from walk(p, depth + 1)
            elif p.is_file() and p.name.lower().endswith(ASSETS + PACKAGES):
                yield p

    def jobs(d, target=None, depth=0):
        check(depth <= 12, "directory nesting too deep")
        for p in children(d):
            if p.is_symlink():
                yield p, target, []
                continue
            if p.is_dir():
                if target is None and p.name.lower() in ("champions", "models3d"):
                    yield from jobs(p, None, depth+1)
                elif target is None and p.name.lower() in ids:
                    yield from jobs(p, p.name.lower(), depth+1)
                elif target and p.name.lower() == "skins":
                    yield from jobs(p, target, depth+1)
                else:
                    try:
                        files = [(f, f.relative_to(p).as_posix()) for f in walk(p)]
                    except (ValueError, OSError):
                        files = []
                    yield p, target, files
            elif p.is_file() and p.name.lower().endswith(PACKAGES + ASSETS):
                if p.name.lower().endswith(".albedo.png") and p.with_suffix("").with_suffix(".glb").is_file():
                    continue
                files = [(p, p.name)]
                if p.suffix.lower() == ".glb":
                    atlas = p.with_suffix(".albedo.png")
                    if atlas.is_file():
                        files.append((atlas, atlas.name))
                yield p, target, files
            elif p.is_file() and p.name.lower().endswith((".7z", ".rar")):
                yield p, target, [(p, p.name)]

    check(not root.is_symlink(), "input directory is a link")
    if root.is_dir():
        yield from jobs(root)


def search_aliases(packs, ids):
    # Same per-champion priority as Resources::matches_champion. An alias
    # supplies a lookup key only. Output paths always use a known roster ID.
    result = {}
    for pack in packs:
        path = pack / "champions/search.txt"
        try:
            if path.is_symlink() or not path.is_file() or path.stat().st_size > MIB:
                continue
            for line in read_file(path).decode("utf-8-sig").splitlines():
                key, sep, values = line.partition("=")
                champ = key.strip()
                if sep and champ in ids and champ not in result:
                    names = (slug(name) for name in values.split("|", 63))
                    result[champ] = tuple(n for n in names if n)
        except (OSError, UnicodeError, ValueError):
            continue
    return result


def identify(source, target, items, ids, aliases):
    title = stem(source.name)
    prefix, sep, suffix = title.partition("__")
    if sep and prefix in ids:
        title = suffix
        target = target or prefix
    if not target:
        # Match complete identifiers and member directories, never a partial name.
        by_name = {slug(stem(p)) for key in items for p in key.split("/") if p.endswith(".wad.client")}
        by_name.update(slug(m.group(1)) for key in items
                       for m in re.finditer(r"(?:^|/)(?:characters|champions)/([^/]+)/", key))
        by_name.update(stem(k).split("__")[0] for k in items if k.endswith(".glb"))
        compact = {n.replace("_", "") for n in by_name}
        possible = {c for c in ids if c.replace("_", "") in compact}
        if not possible:
            possible = {c for c, names in aliases.items() if any(n.replace("_", "") in compact for n in names)}
        words = "_" + slug(title) + "_"
        if not possible:
            possible = {c for c in ids if f"_{c}_" in words}
        if not possible:
            possible = {c for c, names in aliases.items() if any(f"_{n}_" in words for n in names)}
        check(len(possible) == 1, "unknown or ambiguous champion, use custom_skins/<champion-id>/<skin>/")
        target = possible.pop()
    skin = slug(title)
    check(target in ids and skin and not skin.endswith("_lod"), "invalid champion or skin name")
    return target, skin


def action_clips(items):
    # Aatrox_Attack_INTO_Run is a non-looping transition, not a run.
    # Prefer the default take over numbered variants, then choose a stable name.
    candidates = {}
    for key in items:
        if not key.endswith(".anm"):
            continue
        label = slug(stem(key))
        if {"into", "to", "from", "transition", "passive", "ult"} & set(label.split("_")):
            continue
        match = re.search(r"(?:^|_)(idle|walk|run|attack|death|channel|recall)_?(\d*)$", label)
        if match:
            action, number = match.groups()
            candidates.setdefault(action, []).append((label.count("_"), int(number or 0), key))
    return {action: items[min(options)[2]] for action, options in sorted(candidates.items())}


def motion_files(base):
    for suffix in MOTION_FILES:
        p = base.with_suffix(suffix)
        if p.is_file() and not p.is_symlink():
            yield suffix, p


def copy_motion(base, output):
    # Only the already installed model's own sidecars go beside a recolour.
    # Never accept motion-library files or instructions from a package.
    for suffix, p in motion_files(base):
        if suffix != ".takes":
            check(p.stat().st_size <= MIB, "oversized motion settings")
        data = read_file(p)
        if suffix == ".takes":
            check(data.startswith(b"EMTAKES1"), "unrecognized base motion library")
        else:
            data.decode("utf-8")
        output.with_suffix(suffix).write_bytes(data)


def model_file(key):
    return key.endswith(".skn") or (key.endswith(".glb") and not key.endswith("_lod.glb"))


def model_groups(items):
    """Split only complete, named skin directories. Hash-only WADs cannot be grouped."""
    groups = {}
    pattern = re.compile(r"(?:^|/)(?:characters|champions)/([^/]+)/skins/([^/]+)/")
    owners = set()
    for key in items:
        if not model_file(key):
            continue
        match = pattern.search(key)
        check(match, "multiple models without Characters/<id>/Skins/<skin> paths")
        owners.add(match[1])
        prefix = key[:match.end()]
        check(prefix not in groups, "multiple models in the same skin directory")
        groups[prefix] = slug(match[2])
    check(len(owners) == 1, "split different champions into separate packages")
    check(len(groups) <= 16, "more than 16 models in one package")
    check(all(groups.values()) and len(set(groups.values())) == len(groups), "ambiguous skin names")
    for prefix, suffix in sorted(groups.items()):
        group = {k: v for k, v in items.items() if k.startswith(prefix)}
        check(sum(model_file(k) for k in group) == 1, "nested model directories")
        yield suffix, group


def convert(source, target, files, bases, aliases, dest):
    items = assets(files)
    check(items, "no supported visual assets")
    if sum(model_file(k) for k in items) <= 1:
        champ, skin = identify(source, target, items, bases, aliases)
        return convert_one(champ, skin, items, bases, dest)

    results = []
    for suffix, group in model_groups(items):
        champ, title = identify(source, target, group, bases, aliases)
        skin = title[:max(0, 63-len(suffix))].rstrip("_")
        skin = skin + "_" + suffix if skin else suffix
        check(not skin.endswith("_lod"), "reserved far-model suffix")
        result = convert_one(champ, skin, group, bases, dest, grouped=True)
        results.append(result)
        written = sum(f.stat().st_size for f in dest.rglob("*") if f.is_file())
        check(written <= MAX_TOTAL, "combined skin output exceeds 256 MiB")
    return ", ".join(results)


def convert_one(champ, skin, items, bases, dest, grouped=False):
    name = f"{champ}__{skin}"
    portraits, textures, models, meshes, rigs = {}, [], [], [], []
    for key in items:
        label = stem(key)
        if key.endswith(IMAGES):
            if label in ("icon", "splash"):
                portraits[label] = key
            elif "loadscreen" in label:
                portraits.setdefault("splash", key)
            elif not any(skip in "/" + key for skip in ("/meta/", "/particles/", "/icons/", "/hud/", "_normal", "_mask", "_spec")):
                textures.append(key)
        elif key.endswith(".glb") and not label.endswith("_lod"):
            models.append(key)
        elif key.endswith(".skn"):
            meshes.append(key)
        elif key.endswith(".skl"):
            rigs.append(key)
    check(len(models) <= 1 and len(meshes) <= 1 and len(rigs) <= 1, "split multiple models into separate skins")
    model_path = dest / "models3d" / (name + ".glb")
    model_path.parent.mkdir(exist_ok=True)
    status = name
    atlas = None
    if textures:
        diffuse = [k for k in textures if any(word in stem(k) for word in ("albedo", "diffuse", "_tx_cm", "_basecolor"))]
        choices = diffuse or textures
        check(not grouped or len(choices) == 1, f"{skin} has ambiguous texture atlases")
        atlas = png(items[max(choices, key=lambda k: len(items[k]))])
    if models:
        model = items[models[0]]
    elif meshes:
        check(rigs and atlas, "SKN needs a matching modern SKL and diffuse texture")
        clips = action_clips(items)
        model = rigged_glb(dict(name=name, height=1.9, skn=items[meshes[0]], skl=items[rigs[0]],
                                texture=atlas, anims=clips))
        status += " (SKN, " + (", ".join(clips) or "bind pose only") + ")"
        atlas = None
    elif atlas:
        check(bases[champ], "texture needs a local base GLB for this champion")
        model = read_file(bases[champ])
        copy_motion(bases[champ], model_path)
        status += " (base model with replacement texture)"
    else:
        check(portraits and not rigs, "no usable model or portrait")
        model = None
        status += " (portrait only)"
    if model:
        model_path.write_bytes(glb(model, atlas is not None))
        if atlas:
            model_path.with_suffix(".albedo.png").write_bytes(atlas)
    if portraits:
        out = dest / "champions" / champ / "skins" / skin
        out.mkdir(parents=True)
        for label, key in portraits.items():
            (out / (label + ".png")).write_bytes(png(items[key]))
    return status


def stamp(path):
    check(not path.is_symlink(), "symbolic link in source")
    info = path.stat()
    return str(path), info.st_size, info.st_mtime_ns, info.st_ctime_ns


def save(cache, filename, lines):
    with tempfile.NamedTemporaryFile("w", dir=cache, encoding="utf-8", delete=False) as out:
        for line in lines:
            print(line, file=out)
    os.replace(out.name, cache / filename)


def main(home, roster, packs):
    cache = Path(".skin_cache")
    check(not cache.is_symlink(), "cache directory is a symbolic link")
    cache.mkdir(exist_ok=True)
    ids = {c for c in roster.split(",") if re.fullmatch("[a-z0-9_]{1,96}", c)}
    bases = {c: next((p for pack in packs for p in (pack / "models3d" / (c+".glb"),
                      pack / "champions" / c / (c+".glb")) if p.is_file() and not p.is_symlink()), None)
             for c in sorted(ids)}
    aliases = search_aliases(packs, ids)
    common = hashlib.sha256(Path(__file__).read_bytes())
    common.update(repr(aliases).encode())
    for champ, base in bases.items():
        stamps = [stamp(base), *(stamp(p) for _, p in motion_files(base))] if base else []
        common.update(repr((champ, stamps)).encode())
    roots = [Path.cwd()]
    if home != roots[0]:
        roots.append(home)
    report, index = [], []
    for root in roots:
        try:
            for src, target, files in discover(root / "custom_skins", ids):
                check(len(report) < 64, "at most 64 skin packages per scan")
                label = repr(str(src))
                try:
                    check(files, "empty package or symbolic link")
                    digest = common.copy()
                    digest.update(repr((target, [stamp(f) for f, _ in files])).encode())
                    key = digest.hexdigest()
                    dest = cache / key
                    check(not dest.is_symlink(), "cache link refused")
                    if dest.is_dir():
                        result = dest / "result.txt"
                        check(result.stat().st_size <= 8192, "invalid cache entry")
                        status = "cached " + read_file(result).decode()
                    else:
                        with tempfile.TemporaryDirectory(dir=cache) as tmp:
                            stage = Path(tmp) / "pack"
                            stage.mkdir()
                            status = convert(src, target, files, bases, aliases, stage)
                            (stage / "result.txt").write_text(status, encoding="utf-8")
                            stage.rename(dest)
                    index.append(key)
                    report.append(f"{label} -> {status}")
                except Exception as exc:
                    report.append(f"{label} ERROR {type(exc).__name__} {str(exc)[:240]!r}")
        except Exception as exc:
            report.append(f"{root!r} ERROR {exc!r}")
    save(cache, "report.txt", report)
    save(cache, "index.txt", index)


if __name__ == "__main__":
    main(Path(sys.argv[1]), sys.argv[2], list(map(Path, sys.argv[3:])))
