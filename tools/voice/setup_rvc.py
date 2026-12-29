"""Install the optional Elemental MOBA CUDA speech runtime for this user."""
import argparse
import hashlib
import os
from pathlib import Path
import platform
import subprocess
import sys
import urllib.request
import uuid
import venv

WINDOWS = sys.platform == "win32"
PACK = "server/voice_changer/RVC/inferencer/rvc_models/infer_pack"
PREDICTOR = "rvc/lib/predictors/RMVPE.py"
RAW = "https://raw.githubusercontent.com/"
OKADA = RAW + "w-okada/voice-changer/f1caf8e7c39fd0d6866202be27bf142790191a51/"
APPLIO = RAW + "IAHispano/Applio/085197e738ce9dd4c0bae1e0a74df5de25b89444/"
RESOURCES = ("https://huggingface.co/IAHispano/Applio/resolve/"
             "fa013c74c160d5d9964da9b128b0485f3312a105/Resources/")
SOURCES = {
    "attentions.py": "e7ec2d0bc2f86ab0b00947e834e0f7576c5d203f27073bf43ec40bc46984cab6",
    "commons.py": "08c041d28b06f2103b67b9c6133612e64cf16a06e43039c750b3ab89b76bf263",
    "models.py": "27e2f6943c2ed55e208f76ab7e555b591b211b5e2d390315a0cbdb305ffe0829",
    "modules.py": "3a7dd0ff1bc0f308757a0f7bb359eacfe1e5b292f5953f93c565b4efe7f54f2d",
    "transforms.py": "d3999b6417a9ce2e5557444ccde168625bf19cb60511664decf7e74fc7e74900",
}
RMVPE = "75eb5e640b1b5ac96eb5eea3d5bb2f82a4e3aa63834051980f1afda75054de07"
ASSETS = {
    "embedders/contentvec/config.json":
        (1388, "2ddde063b795d38d9051a7215a092fecf4cfe148b54251e38de51d88d356898b"),
    "embedders/contentvec/pytorch_model.bin":
        (378342945, "d8dd400e054ddf4e6be75dab5a2549db748cc99e756a097c496c099f65a4854e"),
    "predictors/rmvpe.pt":
        (181184272, "6d62215f4306e3ca278246188607209f09af3dc77ed4232efdd069798c4ec193"),
}
# SHA-256 from the official https://download.pytorch.org/whl/cu128/torch/ index.
TORCH = {
    ("linux", 11): "c9a7ca4c74fae10a58e6175b4b2cea953f9322bb6562bbf339ad6a05f52190ad",
    ("linux", 12): "d252cf975fb18c94a85336323ad425f473df56dab35a44b00399bd70c7a3b997",
    ("win32", 11): "90ef0c2454e5296a9fb021ddd42252e4ce1abe2c0a4988a173ef90a6cded0bf5",
    ("win32", 12): "7c78215c3af4f62e63f2b2e360f1722fc719b0853c7ac22666483d9810613a4c",
}
PACKAGES = ("numpy==2.3.5", "scipy==1.17.1", "librosa==0.11.0", "numba==0.63.1",
            "transformers==5.13.1")


def download(url, dest, digest, limit=1024**2):
    print("Downloading", dest.name, flush=True)
    dest.parent.mkdir(parents=True, exist_ok=True)
    checksum = hashlib.sha256()
    with urllib.request.urlopen(url, timeout=120) as response, dest.open("xb") as out:
        if not response.url.startswith("https://"):
            raise ValueError(f"Insecure redirect for {dest.name}")
        while block := response.read(1024**2):
            limit -= len(block)
            if limit < 0:
                raise ValueError(f"Unexpected size for {dest.name}")
            out.write(block)
            checksum.update(block)
    if checksum.hexdigest() != digest:
        raise ValueError(f"SHA-256 mismatch for {dest.name}")


def install(root):
    applio = root / "Applio"
    (root / "server/model_dir").mkdir(parents=True)
    for name, digest in SOURCES.items():
        download(f"{OKADA}{PACK}/{name}", root / PACK / name, digest)
    download(APPLIO + PREDICTOR, applio / PREDICTOR, RMVPE)

    env = applio / ".venv"
    venv.create(env, with_pip=True)
    python = env / ("Scripts/python.exe" if WINDOWS else "bin/python")
    minor = sys.version_info.minor
    tag = f"cp3{minor}"
    target = "win_amd64" if WINDOWS else "manylinux_2_28_x86_64"
    wheel = ("https://download-r2.pytorch.org/whl/cu128/"
             f"torch-2.11.0%2Bcu128-{tag}-{tag}-{target}.whl"
             f"#sha256={TORCH[sys.platform, minor]}")
    clean = {k: v for k, v in os.environ.items() if not k.upper().startswith("PIP_")}
    clean.update(PIP_CONFIG_FILE=os.devnull, HF_HUB_OFFLINE="1",
                 TRANSFORMERS_OFFLINE="1", HF_HUB_DISABLE_TELEMETRY="1")
    pip = [python, "-I", "-m", "pip", "--isolated", "--disable-pip-version-check"]
    subprocess.run([*pip, "install", "--no-input", "--only-binary=:all:",
                    "--index-url", "https://pypi.org/simple", wheel, *PACKAGES],
                   env=clean, check=True)
    subprocess.run([*pip, "check"], env=clean, check=True)
    subprocess.run([python, "-I", "-c", """
import sys
import torch
import numpy
from scipy.signal import resample_poly
from transformers import HubertConfig, HubertModel
sys.path.extend(sys.argv[1:])
from infer_pack.models import SynthesizerTrnMs768NSFsid
from RMVPE import RMVPE0Predictor
if not torch.cuda.is_available():
    raise SystemExit("CUDA is unavailable. Check your NVIDIA GPU and driver.")
print("CUDA device 0:", torch.cuda.get_device_name(0))
""", (root / PACK).parent, (applio / PREDICTOR).parent], env=clean, check=True)

    for name, (size, digest) in ASSETS.items():
        download(RESOURCES + name, applio / "rvc/models" / name, digest, size)
    with (root / "READY").open("xb") as marker:
        marker.write(b"1\n")


def main():
    parser = argparse.ArgumentParser(description=__doc__, allow_abbrev=False)
    parser.add_argument("--install", action="store_true", help="consent already given")
    args = parser.parse_args()
    if (sys.implementation.name != "cpython" or sys.version_info.major != 3 or
            (sys.platform, sys.version_info.minor) not in TORCH or sys.maxsize < 2**32 or
            platform.machine().lower() not in ("amd64", "x86_64")):
        sys.exit("Use x64 CPython 3.11 or 3.12 on Windows or Linux.")
    if WINDOWS:
        parent = Path(os.getenv("LOCALAPPDATA", "")) / "Elemental MOBA"
    else:
        parent = Path.home() / ".local/share/elemental-moba"
    if not parent.is_absolute():
        sys.exit("Cannot identify the user data directory.")
    root = parent / "rvc"
    if os.path.lexists(root):
        if not root.is_symlink() and (root / "READY").is_file() and (root / "READY").read_bytes() == b"1\n":
            print("Already installed at", root)
            return
        sys.exit(f"Existing directory left untouched. Move it aside before retrying: {root}")
    print("Optional NVIDIA GPU voice conversion for Elemental MOBA.")
    print("Downloads several GB from GitHub, PyTorch, PyPI and Hugging Face.")
    print("Installs Python packages and two helper models. No character voices included.")
    print("Destination:", root, flush=True)
    if not args.install and input("Type INSTALL to continue: ").strip() != "INSTALL":
        sys.exit("Cancelled.")
    # Keep the venv at its final absolute path. Only READY enables discovery.
    root.mkdir(mode=0o700, parents=True, exist_ok=False)
    try:
        install(root)
    except BaseException:
        partial = root.with_name("rvc-incomplete-" + uuid.uuid4().hex)
        try:
            root.rename(partial)
        except OSError:
            partial = root
        print("Incomplete installation kept at", partial, file=sys.stderr)
        raise
    print("Installed. Import a compatible RVC v2 voice to use conversion.")


if __name__ == "__main__":
    try:
        main()
    except subprocess.CalledProcessError as error:
        sys.exit(f"Runtime setup failed (exit {error.returncode}). See diagnostics above.")
    except (OSError, ValueError, EOFError) as error:
        sys.exit(f"Runtime setup failed: {error}")
