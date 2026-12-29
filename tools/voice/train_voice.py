"""Private offline training for a single authorized character performance (Linux)."""
import argparse
import array
import fcntl
import hashlib
import json
import os
from pathlib import Path
import re
import secrets
import shutil
import subprocess
import sys
import tempfile
import wave

PRIVATE = Path(os.environ.get("EM_RVC_TRAINING_HOME", Path(__file__).resolve().parent / "private")).expanduser().resolve()
APPLIO = Path(os.getenv("EM_APPLIO_ROOT", "~/Applio")).expanduser().resolve()
SERVER = Path(os.getenv("EM_RVC_ROOT", "~/voice-changer/server")).expanduser().resolve()
SLOTS = SERVER / "model_dir"
MAPPING = SERVER / "elemental-voices.tsv"
ID = re.compile(r"[a-z0-9_][a-z0-9_-]{0,71}")
ASSETS = (
    "predictors/rmvpe.pt", "embedders/contentvec/config.json",
    "embedders/contentvec/pytorch_model.bin",
    "pretraineds/hifi-gan/f0G40k.pth", "pretraineds/hifi-gan/f0D40k.pth",
)


def require(ok, message):
    if not ok:
        raise ValueError(message)


def regular(path):
    return not path.is_symlink() and path.is_file() and path.stat().st_size > 0


def check_recordings(folder, destination=None):
    require(folder.is_dir() and not folder.is_symlink(), "Use a dedicated local folder.")
    active, seen = 0.0, set()
    for i, path in enumerate(sorted(folder.iterdir())):
        require(path.suffix.lower() == ".wav" and regular(path),
                "Provide only individual WAV files without links or subfolders.")
        with wave.open(str(path), "rb") as wav:
            rate, count = wav.getframerate(), wav.getnframes()
            require(wav.getnchannels() == 1 and wav.getsampwidth() == 2 and
                    32000 <= rate <= 48000 and 2 <= count / rate <= 60,
                    f"{path.name} requires 2–60 s mono PCM16 at 32–48 kHz.")
            raw = wav.readframes(count)
        key = hashlib.sha256(raw).digest()
        require(len(raw) == 2 * count and key not in seen,
                f"Truncated or duplicate recording {path.name}")
        seen.add(key)
        pcm = array.array("h", raw)
        if sys.byteorder == "big":
            pcm.byteswap()
        require(sum(abs(x) >= 32760 for x in pcm) / count < .001,
                f"Excessive clipping in {path.name}")
        # Count 20 ms windows above about -40 dBFS RMS. This is only a level test.
        window = rate // 50
        loud = sum(sum(x*x for x in pcm[j:j+window]) > window * 328**2
                   for j in range(0, count - window + 1, window))
        require(loud * window >= count * .4, f"Too quiet or sparse {path.name}")
        active += loud * window / rate
        if destination:
            with wave.open(str(destination / f"{i:05}.wav"), "wb") as out:
                out.setparams((1, 2, rate, count, "NONE", "NONE"))
                out.writeframes(raw)
    print(f"{len(seen)} clips, {active:.1f} seconds above threshold")
    require(active >= 300, "Need at least five minutes above threshold.")


def offline(run, *args):
    # Hide existing Applio runs. Its CLI always reads and writes relative to logs/.
    env = dict(os.environ, HF_HUB_OFFLINE="1", TRANSFORMERS_OFFLINE="1",
               TORCH_FORCE_WEIGHTS_ONLY_LOAD="1", PYTHONDONTWRITEBYTECODE="1",
               XDG_CACHE_HOME=str(run / "cache"), TMPDIR=str(run / "tmp"),
               CUDA_CACHE_PATH=str(run / "cache"))
    subprocess.run(["bwrap", "--unshare-net", "--die-with-parent",
                    "--ro-bind", "/", "/", "--dev-bind", "/dev", "/dev",
                    "--bind", run, run, "--bind", run / "logs", APPLIO / "logs",
                    APPLIO / ".venv/bin/python", *args],
                   cwd=APPLIO, check=True, env=env)


def train(project, source):
    require(shutil.which("bwrap"), "Bubblewrap required for offline mode.")
    for asset in ASSETS:
        require(regular(APPLIO / "rvc/models" / asset), f"Missing local dependency {asset}")
    run = project / secrets.token_hex(8)
    require(not run.is_relative_to(source.resolve()), "Use a separate input directory.")
    require(not source.resolve().is_relative_to(PRIVATE), "Keep recordings separate from private runs.")
    run.mkdir(parents=True)
    require(run.resolve() == run, "Linked private folders are unsupported.")
    print("Private run", run.name, flush=True)
    for folder in ("logs", "speech", "tmp", "cache"):
        (run / folder).mkdir()
    check_recordings(source, run / "speech")
    name = "em_" + run.name
    logs = run / "logs" / name
    common = ["--model-name", name, "--sample-rate", "40000"]
    offline(run, "core.py", "preprocess", *common, "--dataset-path", run / "speech",
            "--cpu-cores", "4", "--cut-preprocess", "Automatic")
    require(any((logs / "sliced_audios").glob("*.wav")), "No slices from preprocessing.")
    offline(run, "core.py", "extract", *common, "--gpu", "0", "--cpu-cores", "4",
            "--f0-method", "rmvpe", "--embedder-model", "contentvec", "--include-mutes", "0")
    require(regular(logs / "config.json") and
            len((logs / "filelist.txt").read_text().splitlines()) >= 8,
            "Feature extraction incomplete.")
    offline(run, "core.py", "train", *common, "--gpu", "0", "--batch-size", "4",
            "--total-epoch", "100", "--save-every-epoch", "25", "--save-only-latest",
            "--vocoder", "HiFi-GAN", "--pretrained", "--index-algorithm", "Faiss")
    weights = list(logs.glob(f"{name}_100e_*s.pth"))
    index = logs / f"{name}.index"
    require(len(weights) == 1 and regular(weights[0]) and regular(index),
            "No unique final checkpoint and index. Check Applio logs.")
    offline(run, "-I", "-c", """
import sys, torch
m = torch.load(sys.argv[1], map_location="cpu", weights_only=True)
if not (m["version"] == "v2" and m["f0"] == 1 and len(m["config"]) == 18
        and m["config"][-1] == 40000 and m["vocoder"] == "HiFi-GAN"
        and m["weight"]["emb_g.weight"].shape[0] == 1):
    raise ValueError("Unexpected RVC checkpoint")
""", weights[0])
    receipt = {p.name: digest(p) for p in (weights[0], index)}
    (run / "complete.json").write_text(json.dumps(receipt))
    print("Ready for local review. Run", run.name)


def digest(path):
    require(regular(path), "Missing or linked output.")
    with path.open("rb") as file:
        return hashlib.file_digest(file, "sha256").hexdigest()


def inventory(scope, hero):
    require(SLOTS.is_dir() and not SLOTS.is_symlink() and not MAPPING.is_symlink(),
            "Check EM_RVC_ROOT and model_dir. Links are unsupported.")
    old = MAPPING.read_bytes() if MAPPING.exists() else b""
    reserved = set()
    for row in old.decode("utf-8").splitlines():
        if not row.strip() or row.lstrip().startswith("#"):
            continue
        s, h, slot, pitch = row.split("\t")
        require(ID.fullmatch(s) and ID.fullmatch(h) and 0 <= int(slot) < 500
                and -24 <= int(pitch) <= 24, "Check existing TSV rows.")
        reserved.add(int(slot))
        require((s, h) != (scope, hero), f"Already mapped to slot {slot}. No changes.")
    free = [n for n in range(500) if n not in reserved and not os.path.lexists(SLOTS / str(n))]
    require(free, "No free slots.")
    return old, free


def deploy(run, args):
    require(run.resolve() == run and regular(run / "complete.json"),
            "Expected a completed private run.")
    logs = run / "logs" / ("em_" + run.name)
    require(logs.resolve() == logs, "Linked run output.")
    receipt = json.loads((run / "complete.json").read_text())
    weights, index = list(logs.glob(f"em_{run.name}_100e_*s.pth")), logs / f"em_{run.name}.index"
    require(len(weights) == 1, "Missing or ambiguous weights.")
    outputs = [weights[0], index]
    require(receipt == {p.name: digest(p) for p in outputs}, "Output changed after training.")
    lock = os.open(SERVER, os.O_RDONLY | os.O_DIRECTORY)
    try:
        fcntl.flock(lock, fcntl.LOCK_EX)
        old, free = inventory(args.scope, args.hero)
        require(args.slot in free, "Requested slot occupied, reserved or outside 0–499.")
        slot = SLOTS / str(args.slot)
        slot.mkdir()
        for p in outputs:
            shutil.copyfile(p, slot / p.name)
            require(digest(slot / p.name) == receipt[p.name], "Slot copy failed.")
        params = dict(slotIndex=args.slot, name=args.hero, voiceChangerType="RVC",
                      modelFile=weights[0].name, indexFile=index.name, defaultTune=args.pitch,
                      modelType="pyTorchRVCv2", version="v2", samplingRate=40000, f0=True,
                      embChannels=768, embOutputLayer=12, useFinalProj=False,
                      embedder="hubert_base", speakers={"0": args.hero}, isONNX=False)
        (slot / "params.json").write_text(json.dumps(params, indent=2))
        with tempfile.NamedTemporaryFile(dir=SERVER, delete=False) as tmp:
            tmp.write(old)
            if old and not old.endswith(b"\n"):
                tmp.write(b"\n")
            tmp.write(f"{args.scope}\t{args.hero}\t{args.slot}\t{args.pitch}\n".encode())
        require(not MAPPING.is_symlink() and (MAPPING.read_bytes() if MAPPING.exists() else b"") == old,
                "Mapping changed. Slot left unassigned.")
        os.replace(tmp.name, MAPPING)
    finally:
        os.close(lock)
    print("Installed slot", args.slot, "Refresh the local models under Options → Voice.")


def main():
    parser = argparse.ArgumentParser(description=__doc__, allow_abbrev=False)
    parser.add_argument("scope")
    parser.add_argument("hero")
    parser.add_argument("--recordings", type=Path)
    parser.add_argument("--confirm-authorized-speech", action="store_true", help=(
        "I have the speaker's informed permission and all rights to train and use this "
        "single isolated spoken performance. No music, singing, public figures or scraped packs."))
    action = parser.add_mutually_exclusive_group()
    action.add_argument("--train", action="store_true")
    action.add_argument("--deploy", metavar="RUN")
    parser.add_argument("--slot", type=int)
    parser.add_argument("--pitch", type=int, default=0)
    args = parser.parse_args()
    require(ID.fullmatch(args.scope) and ID.fullmatch(args.hero), "Invalid scope or hero ID.")
    project = PRIVATE / args.scope / args.hero
    require(project.resolve() == project, "No linked project paths.")
    if args.train or args.recordings or args.deploy is not None:
        require(args.confirm_authorized_speech, "Review --help before confirming rights.")
    if args.deploy is not None:
        require(re.fullmatch("[a-f0-9]{16}", args.deploy) and args.slot is not None
                and -24 <= args.pitch <= 24 and not args.recordings,
                "Deployment requires a run ID, slot and optional pitch from -24 to 24.")
        deploy(project / args.deploy, args)
        return
    require(args.slot is None and not args.pitch, "Slot and pitch apply only to deployment.")
    _, free = inventory(args.scope, args.hero)
    print(f"{args.scope}/{args.hero} has no explicit mapping. First free slot {free[0]}.")
    if args.train:
        require(args.recordings, "Specify a dedicated --recordings folder.")
        train(project, args.recordings)
    else:
        if args.recordings:
            check_recordings(args.recordings)
        print("Plan only. Applio 40 kHz RVC v2, GPU 0, 100 epochs. Deployment is separate.")


if __name__ == "__main__":
    os.umask(0o077)
    try:
        main()
    except (OSError, EOFError, ValueError, wave.Error, subprocess.CalledProcessError) as error:
        raise SystemExit(f"Stopped. {error}") from error
