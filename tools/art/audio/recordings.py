"""Fetch the selected VSCO 2 CE (CC0) raw WAVs for rebuilding the score. No game runtime dependency."""

from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from urllib.parse import quote
import hashlib
import subprocess
import sys


def main(folder):
    folder.mkdir(parents=True, exist_ok=True)
    tag, *entries = Path(__file__).with_suffix(".tsv").read_text().splitlines()
    base = "https://raw.githubusercontent.com/sgossner/VSCO-2-CE/" + tag.removeprefix("# ") + "/"

    def fetch(row):
        path, size, oid = row.split("\t")
        dst = folder / Path(path).name
        if not dst.exists():
            subprocess.run(
                [
                    "curl",
                    "--max-time",
                    "45",
                    "--retry",
                    "3",
                    "--silent",
                    "--show-error",
                    "--fail",
                    base + quote(path),
                    "-o",
                    str(dst),
                ],
                check=True,
            )
        if dst.stat().st_size != int(size) or hashlib.sha1(f"blob {size}\0".encode() + dst.read_bytes()).hexdigest() != oid:
            raise RuntimeError(f"Unexpected recording: {dst}")

    with ThreadPoolExecutor(5) as pool:
        list(pool.map(fetch, entries))
    print(len(entries), "verified VSCO 2 recordings")


if __name__ == "__main__":
    main(Path(sys.argv[1]))
