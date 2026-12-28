#!/usr/bin/env python3
"""[U-771] The game files for a phone (the Android APK's assets, the iOS app; docs/MOBILE.md).
  python3 install/mobile_data.py <out folder>   the files + files.txt (the version line, then one file per line)
  python3 install/mobile_data.py --verify <apk or ipa>   verify packaged files against the tracked data
  python3 install/mobile_data.py --sizes        only what they come to (nothing copied)
The files of install/game-files.txt that git has (no local files), but smaller for a phone: a 3D model with a far version
(<id>_lod.glb) comes only as that one, under its own name (<id>.glb); a skin's model without a far version stays out (the
champion's model shows); no face / hand tracking (no camera control on phones), no server or readme texts."""
import os
import shutil
import subprocess
import sys
import zipfile

SRC = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LEFT_OUT = {"face_models", "hand_models", "hands", "SERVER.txt", "SERVER-README.txt", "README.md",
            "ChampionMedia.html", "docs/champion-media"}


def plan():
    """(from, to) for every file the phone gets, paths from the game folder"""
    with open(os.path.join(SRC, "install", "game-files.txt"), encoding="utf-8") as f:
        roots = [l.strip() for l in f if l.strip() and not l.startswith(("#", "tools/")) and l.strip() not in LEFT_OUT]
    # Private checkouts may track local games. Match the desktop installer.
    out = subprocess.run(["git", "-C", SRC, "ls-files", "-z", "--", *roots, ":(exclude)versions/own_games/**"],
                         capture_output=True, check=True).stdout
    have = {p for p in out.decode("utf-8").split("\0") if p}
    for path in roots:
        if path.startswith(("custom_champions/", "custom_maps/")):
            source = os.path.join(SRC, path)
            if path not in have or not os.path.isfile(source) or os.path.islink(source) or os.path.islink(os.path.dirname(source)):
                sys.exit(f"Missing or non-regular default: {path}")
    files = []
    for p in sorted(have):
        folder, name = os.path.split(p)
        stem = name[:-4]
        if os.path.basename(folder) == "models3d" and name.endswith(".glb"):
            if stem.endswith("_lod") and f"{folder}/{stem[:-4]}.glb" in have:
                files.append((p, f"{folder}/{stem[:-4]}.glb"))
                continue
            if f"{folder}/{stem}_lod.glb" in have or "__" in stem:
                continue
        files.append((p, p))
    return files


def version_line():
    return subprocess.run(
        ["bash", os.path.join(SRC, "install", "version.sh"), "--line"],
        capture_output=True, check=True, text=True,
    ).stdout.strip()


def verify(package):
    """Check the archive itself, including files an asset filter might have dropped."""
    android = package.endswith(".apk")
    root = "assets/" if android else "Payload/elemental_moba.app/"
    required = (["AndroidManifest.xml", "classes.dex", "lib/arm64-v8a/libSDL3.so", "lib/arm64-v8a/libmain.so"]
                if android else [root + "Info.plist", root + "elemental_moba"])
    with zipfile.ZipFile(package) as archive:
        for path in required:
            if not archive.getinfo(path).file_size:
                sys.exit(f"Empty file in package: {path}")
        version, *listed = archive.read(root + "files.txt").decode("utf-8").splitlines()
        current = version_line()
        if version != current:
            sys.exit(f"Wrong version in package: {version!r}, expected {current!r}")
        expected = {b: os.path.join(SRC, a) for a, b in plan()}
        if set(listed) != expected.keys() or len(listed) != len(expected):
            sys.exit("The packaged file list does not match the mobile data plan")
        members = archive.namelist()
        if len(set(members)) != len(members):
            sys.exit("Duplicate archive entries in package")
        for path, source in expected.items():
            if archive.getinfo(root + path).file_size != os.path.getsize(source):
                sys.exit(f"Wrong size in package: {path}")
            with archive.open(root + path) as packaged, open(source, "rb") as original:
                while chunk := packaged.read(1024 * 1024):
                    if chunk != original.read(len(chunk)):
                        sys.exit(f"Wrong bytes in package: {path}")
        for path in members:
            if path.startswith(root) and not path.endswith("/"):
                rel = path[len(root):]
                if (android or rel.partition("/")[0] in {"resourcepacks", "lang", "versions", "custom_emotes", "custom_champions", "custom_maps"}) and rel != "files.txt" and rel not in expected:
                    sys.exit(f"Unexpected data in package: {path}")
        print(f"Verified {len(listed)} files in {version}")


def main():
    if len(sys.argv) == 3 and sys.argv[1] == "--verify":
        return verify(sys.argv[2])
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    files = plan()
    size = sum(os.path.getsize(os.path.join(SRC, a)) for a, _ in files)
    print(f"{len(files)} files, {size / 2**20:.0f} MB")
    if sys.argv[1] == "--sizes":
        return
    dest = sys.argv[1]
    for a, b in files:
        os.makedirs(os.path.dirname(os.path.join(dest, b)), exist_ok=True)
        shutil.copyfile(os.path.join(SRC, a), os.path.join(dest, b))
    version = version_line()
    with open(os.path.join(dest, "files.txt"), "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join([version] + [b for _, b in files]) + "\n")


if __name__ == "__main__":
    main()
