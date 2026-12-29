#!/usr/bin/env python3
"""Install five optional, checksum-pinned AISO RVC v2 voices for Elemental MOBA."""

import argparse
import hashlib
from http.client import HTTPException
import json
import os
from pathlib import Path
import tempfile
from urllib.request import urlopen


REVISION = "7d79573baa21f2a8196dd949d3c4e4be3e7b4d03"
BASE = f"https://huggingface.co/wok000/vcclient_model/resolve/{REVISION}/rvc_v2_chihaya_jinja/"
VOICES = (
    ("HOWATTO", "Soft", 55074309, "8fc32652b8ec472615af3f6661a50a195dd54990e0f517bd0dbd66db59813146"),
    ("KAKKOII", "Cool", 55074309, "ae33b60655a59ecb37135892ed4a95ba326b412d6589dea251fced95e18aef31"),
    ("SARASARA", "Smooth", 55074757, "ff8c3058dc6ef17f46bd178190cd38fdf46fc06f1d47c12fae55a0cc54398a4e"),
    ("SITTORI", "Mellow", 55074309, "7696d020ced92d9d5502ca40943ee7d35120988a92b70909fa099fc4e24a8477"),
    ("SYAKITTO", "Crisp", 55074757, "569257d45848dada4ba604dfb9a60496d3043eb112e82c81d71eb37be942be50"),
)
NOTICE = """\
# AISO RVC v2 voice models

The five AISO models are HOWATTO, KAKKOII, SARASARA, SITTORI and SYAKITTO.
Created by 鶴乃 (Tsuruno) and distributed by ちはや神社 (Chihaya Jinja).
The original release and v2 update were published in 2023.

[Publisher and licensing terms](https://booth.pm/en/items/4701666) ·
[W-Okada sample distribution](https://huggingface.co/wok000/vcclient_model/blob/7d79573baa21f2a8196dd949d3c4e4be3e7b4d03/rvc_v2_chihaya_jinja/description.txt)

## MIT License

Copyright (c) 2023 鶴乃 (Tsuruno)

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
"""


def destination():
    if os.name == "nt":
        local = Path(os.environ.get("LOCALAPPDATA") or Path.home() / "AppData/Local")
        return local / "Elemental MOBA/rvc-starters"
    return Path.home() / ".local/share/elemental-moba/rvc-starters"


def check_path(path):
    if not path.is_absolute() or path.is_symlink() or path.resolve() != path:
        raise ValueError(f"Expected an absolute path without links: {path}")


def publish(path, data, stage):
    check_path(path)
    if path.exists():
        if not path.is_file() or path.stat().st_size != len(data) or path.read_bytes() != data:
            raise ValueError(f"Existing file differs, leaving it untouched: {path}")
        return
    temp = stage / path.name
    temp.write_bytes(data)
    # A hard link publishes a complete file and fails if another writer won.
    os.link(temp, path)


def verify(path, size, digest):
    check_path(path)
    if path.is_file() and path.stat().st_size == size:
        with path.open("rb") as file:
            if hashlib.file_digest(file, "sha256").hexdigest() == digest:
                return
    raise ValueError(f"Wrong size or SHA-256 for {path.name}. Check the source or existing slot.")


def fetch(path, folder, size, digest):
    if folder is None:
        source = urlopen(BASE + path.name, timeout=90)
    else:
        local = folder / path.name
        if not local.is_file() or local.is_symlink():
            raise ValueError(f"Expected an extracted file: {local}")
        source = local.open("rb")
    with source, path.open("xb") as output:
        remaining = size
        while block := source.read(min(1024 * 1024, remaining + 1)):
            remaining -= len(block)
            if remaining < 0:
                raise ValueError(f"Oversized download or file: {path.name}")
            output.write(block)
    verify(path, size, digest)


def install(root, folder):
    slots = root / "model_dir"
    check_path(root)
    check_path(slots)
    slots.mkdir(mode=0o700, parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=root) as work:
        stage = Path(work)
        publish(root / "AISO-LICENSE.md", NOTICE.encode(), stage)
        for index, (voice, tone, size, digest) in enumerate(VOICES):
            filename = f"V2-AISO-{voice}.pth"
            info = dict(slotIndex=index, name=f"AISO {voice} ({tone})", modelFile=filename,
                        modelType="pyTorchRVCv2Nono", voiceChangerType="RVC",
                        isONNX=False, f0=False, samplingRate=40000)
            metadata = (json.dumps(info, indent=2) + "\n").encode()
            slot = slots / str(index)
            check_path(slot)
            print(f"[{index + 1}/{len(VOICES)}] {filename}", flush=True)
            if slot.exists():
                verify(slot / filename, size, digest)
                params = slot / "params.json"
                check_path(params)
                if (not params.is_file() or params.stat().st_size != len(metadata)
                        or params.read_bytes() != metadata):
                    raise ValueError(f"Existing slot differs, leaving it untouched: {slot}")
                continue
            # Keep completed slots across retries. A failed transfer never creates a slot.
            pending = stage / str(index)
            pending.mkdir()
            fetch(pending / filename, folder, size, digest)
            (pending / "params.json").write_bytes(metadata)
            pending.rename(slot)
        publish(root / "READY", b"1\n", stage)


def main():
    parser = argparse.ArgumentParser(description=__doc__, allow_abbrev=False)
    parser.add_argument("--install", action="store_true", help="Confirm installation without a prompt")
    parser.add_argument("--from-dir", type=Path, help="Offline folder containing five V2-AISO-*.pth files")
    args = parser.parse_args()
    try:
        root = destination()
        source = args.from_dir if args.from_dir else "huggingface.co/wok000/vcclient_model"
        print(f"AISO by Tsuruno (MIT), five voices, 275 MB\nFrom {source}\nTo {root}", flush=True)
        if not args.install and input("Install now? [y/N] ").strip().lower() not in ("y", "yes"):
            parser.exit(1, "Installation cancelled.\n")
        install(root, args.from_dir)
    except (EOFError, KeyboardInterrupt):
        parser.exit(1, "Installation cancelled. Run again to reuse completed slots.\n")
    except (OSError, ValueError, RuntimeError, HTTPException) as error:
        parser.exit(1, f"Installation failed: {error}\nRun again to reuse completed slots.\n")
    print("All five starter voices are ready.")


if __name__ == "__main__":
    main()
