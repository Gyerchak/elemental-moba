#!/usr/bin/env python3
"""Run the headless match loading checks with independent, disposable server and client profiles."""
from pathlib import Path
import argparse
import os
import socket
import subprocess
import tempfile
import time


def check(exe, root, case):
    server, client = root / "server", root / "client"
    server.mkdir(exist_ok=True)
    client.mkdir()
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sock.bind(("127.0.0.1", 0))
        port = str(sock.getsockname()[1])
    if case == "votes":
        folder = server / "replays"
        folder.mkdir()
        for stem, owner in (("too-old", port), ("recent", port), ("outside", "0")):
            sample = folder / (stem + ".emr")
            sample.write_bytes(b"fixture")
            sample.with_suffix(".owner").write_text(owner)
            age = time.time() - (7200 if stem == "too-old" else 60)
            os.utime(sample, (age, age))
    log = root / "server.log"
    with log.open("wb") as out, subprocess.Popen([exe, "server", port, case], cwd=server, stdout=out) as host:
        try:
            deadline = time.monotonic() + 10
            while f"READY {port}" not in log.read_text(encoding="utf-8"):
                if host.poll() is not None or time.monotonic() > deadline:
                    raise RuntimeError(f"Local server did not start on port {port}")
                time.sleep(.05)
            subprocess.run([exe, "client", port, case], cwd=client, timeout=45, check=True)
            if host.wait(timeout=10):
                raise RuntimeError(f"Server exited with status {host.returncode}")
            if case == "votes":
                assert not (folder / "too-old.emr").exists() and not (folder / "recent.emr").exists()
                assert (folder / "outside.emr").is_file()
                ledger, = (server / "server_data" / "moderation" / port).glob("*.tsv")
                lines = ledger.read_text().splitlines()
                assert sum("\tREPORT\t" in s for s in lines) == 3 and sum("\tDESCRIPTION\t" in s for s in lines) == 1
                assert any("before the incident" in s for s in lines)
                recording = (server / "replays" / (ledger.stem + ".emr")).read_bytes()
                assert b"Postgame detail" not in recording and b"before the incident" not in recording
                again = root / "clean-replay"
                again.mkdir()
                (again / "server").mkdir()
                (again / "server" / "archived.emr").write_bytes(recording)
                check(exe, again, "archive")
            elif case != "ban":
                assert not (server / "server_data" / "moderation").exists()
        finally:
            if host.poll() is None:
                host.terminate()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable", type=Path)
    binary = parser.parse_args().executable.resolve(strict=True)
    for key in ("EM_LOAD_MIN_S", "EM_LOAD_MAX_S"):
        os.environ.pop(key, None)
    for case in ("votes", "control", "ban", "release", "deadline", "late", "disabled", "practice"):
        with tempfile.TemporaryDirectory(prefix=f"loading-{case}-") as directory:
            check(binary, Path(directory), case)
