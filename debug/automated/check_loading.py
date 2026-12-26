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
    server.mkdir()
    client.mkdir()
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sock.bind(("127.0.0.1", 0))
        port = str(sock.getsockname()[1])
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
        finally:
            if host.poll() is None:
                host.terminate()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable", type=Path)
    binary = parser.parse_args().executable.resolve(strict=True)
    for key in ("EM_LOAD_MIN_S", "EM_LOAD_MAX_S"):
        os.environ.pop(key, None)
    for case in ("release", "deadline", "late", "disabled", "practice"):
        with tempfile.TemporaryDirectory(prefix=f"loading-{case}-") as directory:
            check(binary, Path(directory), case)
