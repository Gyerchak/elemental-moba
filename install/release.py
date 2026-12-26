#!/usr/bin/env python3
"""Verify the binary set for a numeric tag and make its Linux helper and release notes."""
import hashlib
import os
from pathlib import Path
import re
import sys
import tarfile
from zipfile import ZipFile


def require(ok, message):
    if not ok:
        raise SystemExit(message)


def prepare(tag, root):
    require(re.fullmatch(r"v[0-9]+\.[0-9]+\.[0-9]+", tag), "Expected vMAJOR.MINOR.PATCH")
    version = tag[1:]
    repo = os.environ.get("GITHUB_REPOSITORY", "Gyerchak/elemental-moba")
    base = f"https://github.com/{repo}/releases/download/{tag}"
    stem = f"elemental-moba-{version}"
    helper = "elemental-moba-linux.sh"
    files = {
        f"elemental-moba-setup-{version}.exe": b"MZ",
        f"{stem}-macos.dmg": None,
        f"{stem}-android.apk": b"PK",
        f"{stem}-unsigned.ipa": b"PK",
        f"{stem}-x86_64.AppImage": b"\x7fELF",
        f"{stem}-linux-x86_64.tar.gz": b"\x1f\x8b",
        f"{stem}-1-x86_64.pkg.tar.zst": b"\x28\xb5\x2f\xfd",
        f"elemental-moba_{version}-1_amd64.deb": b"!<arch>\n",
        f"{stem}-1.x86_64.rpm": b"\xed\xab\xee\xdb",
        f"{stem}-container-linux-x86_64.tar.gz": b"\x1f\x8b",
        "elemental-moba-container.sh": b"#!/usr/bin/env bash",
    }
    found = {p.name for p in root.iterdir()} - {helper, "SHA256SUMS"}
    require(found == files.keys(), f"Missing or unexpected release inputs: {sorted(found ^ files.keys())}")
    hashes = {}
    for name, signature in files.items():
        file = root / name
        require(file.is_file() and not file.is_symlink(), f"Unexpected file type for {name}")
        require((128 if name.endswith(".sh") else 1_000_000) < file.stat().st_size < 2**31, f"Unexpected size for {name}")
        with file.open("rb") as stream:
            if signature is None:
                stream.seek(-512, 2)
                signature = b"koly"
            require(stream.read(len(signature)) == signature, f"Wrong format for {name}")
            stream.seek(0)
            hashes[name] = hashlib.file_digest(stream, "sha256").hexdigest()

    with ZipFile(root / f"{stem}-android.apk") as apk:
        require("lib/arm64-v8a/libmain.so" in apk.namelist(), "Missing Android game binary")
    with ZipFile(root / f"{stem}-unsigned.ipa") as ipa:
        require("Payload/elemental_moba.app/elemental_moba" in ipa.namelist(), "Missing iOS game binary")
    with tarfile.open(root / f"{stem}-linux-x86_64.tar.gz", "r|gz") as archive:
        for item in archive:
            if item.name == f"{stem}-linux/VERSION.txt":
                line = archive.extractfile(item).read().decode().strip()
                require(line.startswith(f"Elemental MOBA {version} ("), "Linux version does not match the tag")
                break
        else:
            raise SystemExit("Missing VERSION.txt in Linux archive")

    here = Path(__file__).parent
    cases = "\n".join(f"        {name}) digest={value} ;;" for name, value in hashes.items())
    script = (here / "linux/get.sh").read_text()
    script = script.replace("@VERSION@", version).replace("@BASE@", base).replace("        # @HASHES@", cases)
    (root / helper).write_text(script)
    hashes[helper] = hashlib.sha256(script.encode()).hexdigest()
    (root / "SHA256SUMS").write_text("".join(f"{hashes[f]}  {f}\n" for f in sorted(hashes)))
    notes = (here / "release-notes.md").read_text()
    print(notes.replace("@BASE@", base).replace("@VERSION@", version).replace("@BUILD@", line)
          .replace("@SOURCE@", f"https://github.com/{repo}/blob/{tag}"))


if __name__ == "__main__":
    prepare(sys.argv[1], Path(sys.argv[2]))
