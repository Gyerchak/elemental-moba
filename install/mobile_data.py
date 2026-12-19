#!/usr/bin/env python3
"""[U-771] The game files for a phone (the Android APK's assets, the iOS app; docs/MOBILE.md).
  python3 install/mobile_data.py <out folder>   the files + files.txt (the version line, then one file per line)
  python3 install/mobile_data.py --sizes        only what they come to (nothing copied)
The files of install/game-files.txt that git has (no local files), but smaller for a phone: a 3D model with a far version
(<id>_lod.glb) comes only as that one, under its own name (<id>.glb); a skin's model without a far version stays out (the
champion's model shows); no face / hand tracking (no camera control on phones), no server or readme texts."""
import os
import shutil
import subprocess
import sys

SRC = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LEFT_OUT = {"face_models", "hand_models", "hands", "SERVER.txt", "SERVER-README.txt", "README.md"}


def plan():
    """(from, to) for every file the phone gets, paths from the game folder"""
    with open(os.path.join(SRC, "install", "game-files.txt"), encoding="utf-8") as f:
        roots = [l.strip() for l in f if l.strip() and not l.startswith("#") and l.strip() not in LEFT_OUT]
    out = subprocess.run(["git", "-C", SRC, "ls-files", "-z", "--", *roots], capture_output=True, check=True).stdout
    have = {p for p in out.decode("utf-8").split("\0") if p}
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


def main():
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
    version = subprocess.run(["bash", os.path.join(SRC, "install", "version.sh"), "--line"], capture_output=True, check=True, text=True).stdout.strip()
    with open(os.path.join(dest, "files.txt"), "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join([version] + [b for _, b in files]) + "\n")


if __name__ == "__main__":
    main()
