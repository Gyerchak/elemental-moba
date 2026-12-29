#!/usr/bin/env python3
"""Copy a trusted local RVC v2 F0 export into a new Elemental MOBA voice slot."""

import argparse
from contextlib import contextmanager
import json
import os
from pathlib import Path
import re
import shutil
import stat
import tempfile


ID = re.compile(r"[a-z0-9_][a-z0-9_-]{0,71}")
MAX_TABLE = 256 * 1024


def require(condition, message):
    if not condition:
        raise ValueError(message)


def server_root():
    override = os.getenv("EM_RVC_ROOT")
    if override:
        return Path(override)
    home = Path.home()
    legacy = home / "voice-changer/server"
    if (legacy / "model_dir").is_dir():
        return legacy
    if os.name == "nt":
        local = Path(os.getenv("LOCALAPPDATA") or home / "AppData/Local")
        return local / "Elemental MOBA/rvc/server"
    return home / ".local/share/elemental-moba/rvc/server"


def check_path(path):
    require(path.is_absolute() and ".." not in path.parts, f"Expected an absolute path: {path}")
    if os.name == "nt":
        require(not path.drive.startswith("\\\\") and not path.is_reserved()
                and all(":" not in part for part in path.parts[1:]), f"Expected a local path: {path}")
    require(path.resolve() == path and not path.is_symlink(), f"Linked path: {path}")


@contextmanager
def install_lock(root):
    if os.name == "nt":
        import msvcrt

        lock = root / ".elemental-import.lock"
        check_path(lock)
        with lock.open("a+b") as handle:
            handle.seek(0)
            msvcrt.locking(handle.fileno(), msvcrt.LK_NBLCK, 1)
            yield  # Closing the handle releases the lock.
    else:
        import fcntl

        # Use the same directory lock as train_voice.py.
        descriptor = os.open(root, os.O_RDONLY | os.O_DIRECTORY)
        try:
            fcntl.flock(descriptor, fcntl.LOCK_EX)
            yield
        finally:
            os.close(descriptor)


def read_table(path):
    check_path(path)
    try:
        info = path.stat()
    except FileNotFoundError:
        return b""
    require(stat.S_ISREG(info.st_mode) and info.st_size <= MAX_TABLE,
            f"Expected a regular TSV up to {MAX_TABLE} bytes: {path}")
    return path.read_bytes()


def choose_slot(slots, table, requested, key):
    reserved = set()
    for line in table.decode("utf-8").split("\n"):
        line = line.removesuffix("\r")
        if not line or line.startswith("#"):
            continue
        fields = line.split("\t")
        require(len(fields) == 4 and all(ID.fullmatch(v) for v in fields[:2])
                and all(re.fullmatch(r"-?[0-9]+", v) for v in fields[2:])
                and 0 <= int(fields[2]) < 500 and -24 <= int(fields[3]) <= 24,
                "Invalid elemental-voices.tsv row. Check the existing assignments.")
        require("/".join(fields[:2]) != key, f"{key} already has an assignment.")
        reserved.add(int(fields[2]))
    for number in range(500):
        if requested is not None and requested != number:
            continue
        if number not in reserved and not os.path.lexists(slots / str(number)):
            return number
    raise ValueError("No free slot. Choose an unused, unmapped number from 0 to 499.")


def install(args):
    source = args.model.expanduser().absolute()
    check_path(source)
    require(source.suffix.lower() == ".pth" and source.is_file() and source.stat().st_size,
            "Expected a nonempty local .pth file.")
    name = source.stem if args.name is None else args.name.strip()
    require(name.strip() and name.isprintable() and len(name.encode("utf-8")) <= 160,
            "Choose a printable --name up to 160 UTF-8 bytes.")
    require(args.map is None or (args.map.count("/") == 1
            and all(ID.fullmatch(v) for v in args.map.split("/"))),
            "Use --map scope/hero_id with exact lowercase IDs.")
    require(-24 <= args.pitch <= 24 and (args.map or args.pitch == 0),
            "Pitch must be between -24 and 24 and requires --map.")

    root = server_root()
    slots = root / "model_dir"
    check_path(root)
    check_path(slots)
    slots.mkdir(mode=0o700, parents=True, exist_ok=True)
    mapping = root / "elemental-voices.tsv"
    with install_lock(root):
        old = read_table(mapping)
        number = choose_slot(slots, old, args.slot, args.map)
        if args.map:
            key = args.map.replace("/", "\t")
            separator = b"\n" if old and not old.endswith(b"\n") else b""
            updated = old + separator + f"{key}\t{number}\t{args.pitch}\n".encode()
            require(len(updated) <= MAX_TABLE, "Assignment would exceed the game TSV limit.")

        slot = slots / str(number)
        slot.mkdir(mode=0o700)
        print(f"Created slot {number} in {slot}")
        # Never deserialize a checkpoint in the importer. Publish metadata last.
        with source.open("rb") as src, (slot / "voice.pth").open("xb") as dst:
            shutil.copyfileobj(src, dst)
            require(dst.tell() == source.stat().st_size > 0, "Incomplete model copy.")
        params = dict(slotIndex=number, name=name, voiceChangerType="RVC",
                      modelFile="voice.pth", indexFile="", defaultTune=args.pitch,
                      modelType="pyTorchRVCv2", version="v2", samplingRate=args.rate,
                      f0=True, embChannels=768, embOutputLayer=12, useFinalProj=False,
                      embedder="hubert_base", speakers={"0": name}, isONNX=False)
        with (slot / "params.json").open("x", encoding="utf-8") as file:
            json.dump(params, file, indent=2)
        if args.map:
            with tempfile.NamedTemporaryFile(dir=root, delete=False) as tmp:
                tmp.write(updated)
            require(read_table(mapping) == old, "Mapping changed. Slot left unassigned.")
            os.replace(tmp.name, mapping)
            print(f"Mapped {args.map} to slot {number}, pitch {args.pitch:+d}.")
    print("Refresh local models in Options > Voice. The worker checks the weights at first use.")


def main():
    parser = argparse.ArgumentParser(description=__doc__, allow_abbrev=False)
    parser.add_argument("model", type=Path, help="Trusted, single-speaker 768-channel .pth export")
    parser.add_argument("--confirm-authorized", action="store_true", required=True,
                        help="I trust the source and have permission to use this model and voice.")
    parser.add_argument("--rate", type=int, required=True, choices=(32000, 40000, 48000),
                        help="Model sample rate in Hz")
    parser.add_argument("--name", help="Display name (defaults to the file stem)")
    parser.add_argument("--slot", type=int, help="Unused slot 0-499 (default: first free)")
    parser.add_argument("--map", metavar="SCOPE/HERO_ID", help="Exact assignment, e.g. base/hero_id")
    parser.add_argument("--pitch", type=int, default=0, help="Mapping pitch in semitones (-24 to 24)")
    args = parser.parse_args()
    try:
        install(args)
    except (OSError, ValueError, RuntimeError) as error:
        parser.exit(1, f"Import failed: {error}\n")


if __name__ == "__main__":
    main()
