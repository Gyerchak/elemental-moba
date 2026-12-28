"""Offline regression fixtures. Run from a writable scratch directory with Python 3.14."""
from compression import zstd
import io
import json
from pathlib import Path
from struct import pack, unpack_from
import subprocess
import sys
import tempfile
import zipfile

SCRIPT = Path(__file__).resolve().with_name("import_skins.py")


def triangle():
    mesh = pack("<IHHII3H", 0x112233, 0, 0, 3, 3, 0, 1, 2)
    for x, y in ((0, 0), (1, 0), (0, 1)):
        mesh += pack("<3f4x9f", x, y, 0, 1, 0, 0, 0, 0, 0, 1, x, y)
    rig = pack("<3IHHI3i", 139, 0x22fd4fc3, 0, 0, 1, 1, 32, 0, 132)
    transform = pack("<10f", 0, 0, 0, 1, 1, 1, 0, 0, 0, 1)
    rig += pack("<HhhhIf", 0, 0, -1, 0, 8, 1) + transform * 2 + pack("<iH", 6, 0) + b"Head\0"
    tex = pack("<4sHH4B", b"TEX\0", 2, 2, 0, 0, 0, 0) + b"\x00\x00\xff\xff" * 4
    anim = pack("<8sI16xiif12x3i", b"r3d2anmd", 4, 1, 2, .05, 52, 76, 92)
    anim += pack("<10f", 0, 0, 0, 1, 1, 1, 0, 0, 0, 1) + pack("<I4H", 8, 0, 1, 0, 0)*2
    return {"body.skn": mesh, "body.skl": rig, "diffuse.tex": tex, "idle.anm": anim}


def archive(files):
    out = io.BytesIO()
    with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
        for name, data in files.items():
            z.writestr(name, data)
    return out.getvalue()


def modpkg(files):
    header = pack("<8sIIII", b"_modpkg_", 1, 0, len(files), 1)
    header += pack("<I4siI", 4, b"base", 0, len(files))
    header += b"".join(n.encode() + b"\0" for n in files) + pack("<I", 1) + b"Rook.wad.client\0"
    header += bytes(-len(header) % 8)
    offset = len(header) + len(files)*61
    body = b""
    for i, raw in enumerate(files.values()):
        data = zstd.compress(raw)
        header += pack("<QQBQQQQIII", i, offset+len(body), 1, len(data), len(raw), 0, 0, i, 0, 0)
        body += data
    return header + body


def run(root, cwd, ids="rook,"):
    subprocess.run([sys.executable, "-I", str(SCRIPT), str(root), ids, str(root / "pack")], cwd=cwd, check=True)
    cache = cwd / ".skin_cache"
    return (cache / "report.txt").read_text(), [cache / k for k in (cache / "index.txt").read_text().splitlines()]


def check(root):
    folder = root / "custom_skins"
    folder.mkdir()
    files = triangle()
    (folder / "Feathers.modpkg").write_bytes(modpkg(files))
    (folder / "Frost.fantome").write_bytes(archive({"RAW/assets/characters/rook/"+k:v for k,v in files.items()}))
    (folder / "rook__bad.zip").write_bytes(archive({"../../escape": b"data", **files}))
    (folder / "rook__broken.glb").write_bytes(b"glTF")
    (folder / "rook__bad.modpkg").write_bytes(b"_modpkg_")
    (folder / "rook__bad.fantome").write_bytes(archive({"body.skn": files["body.skn"]}))
    (folder / "unknown.zip").write_bytes(archive(files))
    report, dirs = run(root, root)
    assert len(dirs) == 2 and report.count("ERROR") == 5 and not (root/"escape").exists(), report
    model = next(dirs[0].glob("models3d/*.glb")).read_bytes()
    n, = unpack_from("<I", model, 12)
    doc = json.loads(model[20:20+n])
    assert doc["nodes"][0]["name"] == "head" and doc["accessors"][0]["count"] == 3
    assert doc["animations"][0]["name"] == "idle"
    assert doc["images"][0]["mimeType"] == "image/png"
    assert run(root, root)[0].count("cached") == 2
    game = root / "own"
    target = game / "custom_skins" / "rook"
    target.mkdir(parents=True)
    (root / "pack/models3d").mkdir(parents=True)
    (root / "pack/models3d/rook.glb").write_bytes(model)
    (target/"mist.tex").write_bytes(files["diffuse.tex"])
    (target/"silver.glb").write_bytes(model)
    doc["nodes"][1]["children"] = [0, 1]
    chunk = json.dumps(doc).encode()
    chunk += b" " * (-len(chunk)%4)
    bad = pack("<4sIII4s", b"glTF", 2, len(model)-n+len(chunk), len(chunk), b"JSON")
    (target/"cycle.glb").write_bytes(bad + chunk + model[20+n:])
    wad = b"RW\x03\x04" + bytes(264) + pack("<I", 1)
    wad += pack("<QIIIB3xQ", 1, 304, len(model), len(model), 0, 0) + model
    (target/"dusk.zip").write_bytes(archive({"WAD/rook.wad.client": wad}))
    report, dirs = run(root, game)
    assert "cyclic or deep" in report
    assert len(dirs) == 5 and all(game in d.parents for d in dirs), report
    assert any((d / "models3d/rook__mist.albedo.png").is_file() for d in dirs)
    assert not run(root, game, "other,")[1]
    (target/"silver.glb").write_bytes(b"broken")
    assert len(run(root, game)[1]) == 4
    (root / "pack/champions").mkdir()
    lookup = root / "pack/champions/search.txt"
    lookup.write_text("rook = Night Bird | Warden\n")
    (folder / "storm.fantome").write_bytes(archive({"RAW/characters/NightBird/body.glb": model}))
    report, dirs = run(root, game)
    assert any((d / "models3d/rook__storm.glb").is_file() for d in dirs), report
    lookup.write_text("rook = Warden\n")
    assert len(run(root, game)[1]) == 4



def check_multi(root):
    from PIL import Image
    folder = root / "custom_skins"
    folder.mkdir()
    prefix = "WAD/Rook.wad.client/ASSETS/Characters/Rook/Skins/"
    base = triangle()
    base["Rook_Run01.anm"] = base["idle.anm"]
    base["Rook_Attack_INTO_Run.anm"] = b"not a loop"
    other = triangle()
    other["body.skl"] = other["body.skl"].replace(b"Head", b"Foot")
    other["diffuse.tex"] = other["diffuse.tex"][:12] + bytes((0, 255, 0, 255)) * 4
    files = {prefix + skin + "/" + key: data for skin, group in (("Base", base), ("Skin01", other)) for key, data in group.items()}
    files[prefix+"Base/voice.ogg"] = b"ignore"
    files[prefix+"Base/motion.takes"] = b"ignore"
    (folder/"pair.fantome").write_bytes(archive(files))
    (folder/"binary.modpkg").write_bytes(modpkg(files))
    for key, data in files.items():
        dest = folder / "loose" / key
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_bytes(data)
    broken = dict(files)
    del broken[prefix+"Skin01/body.skl"]
    (folder/"missing.zip").write_bytes(archive(broken))
    (folder/"duplicate.zip").write_bytes(archive({**files, prefix+"Base/other.skn": base["body.skn"]}))
    (folder/"ambiguous.zip").write_bytes(archive({**files, prefix+"Base/extra_diffuse.tex": other["diffuse.tex"]}))
    report, dirs = run(root, root)
    assert len(dirs) == 3 and report.count("ERROR") == 3, report
    for cache in dirs:
        outputs = sorted(f for f in cache.rglob("*") if f.is_file() and f.name != "result.txt")
        assert len(outputs) == 2, outputs
        for f, tail, joint, colour in zip(outputs, ("_base", "_skin01"), ("head", "Foot"), ((255, 0, 0), (0, 255, 0))):
            assert f.suffix == ".glb" and f.stem.startswith("rook__") and f.stem.endswith(tail)
            data = f.read_bytes()
            n, = unpack_from("<I", data, 12)
            doc = json.loads(data[20:20+n])
            assert doc["nodes"][0]["name"] == joint
            assert {a["name"] for a in doc["animations"]} == ({"idle","walk","run"} if tail == "_base" else {"idle"})
            view = doc["bufferViews"][doc["images"][0]["bufferView"]]
            start = 28+n+view["byteOffset"]
            image = Image.open(io.BytesIO(data[start:start+view["byteLength"]]))
            assert image.convert("RGB").getpixel((0,0)) == colour
    assert run(root, root)[0].count("cached") == 3


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(dir=Path.cwd()) as scratch:
        check(Path(scratch))
    with tempfile.TemporaryDirectory(dir=Path.cwd()) as scratch:
        check_multi(Path(scratch))
    print("Skin import regression checks passed")
