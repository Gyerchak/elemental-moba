#!/usr/bin/env python3
"""Profile a desktop client from a clean Git snapshot without touching a player's settings."""
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
DATA = ("resourcepacks", "lang", "versions", "custom_emotes", "custom_maps", "custom_champions")


def snapshot(folder):
    # Use the index for the file list only. Local changes to tracked files are useful while debugging.
    files = subprocess.run(["git", "-C", str(ROOT), "ls-files", "-z", "--", *DATA],
                           check=True, stdout=subprocess.PIPE).stdout
    for raw in files.split(b"\0"):
        if not raw:
            continue
        rel = Path(os.fsdecode(raw))
        source = ROOT / rel
        if rel.parts[0] not in DATA or source.resolve() != source or not source.is_file():
            raise ValueError(f"unsafe or missing tracked file {rel}")
        target = folder / rel
        target.parent.mkdir(exist_ok=True, parents=True)
        shutil.copyfile(source, target)
    # A missing game root would let the client fall back to another profile.
    if not all((folder / name).is_dir() for name in ("resourcepacks", "lang")):
        raise ValueError("use a complete source checkout with Git metadata and game data")


def session(args, profile, out, game):
    snapshot(profile)
    prefs = ["settings_version=5", "name=Tester", "face_on=0", "voice_keys_on=0",
             f"vsync={int(not args.no_vsync)}", f"fps_limit={args.cap}", f"stable_frames={int(not args.no_pacing)}",
             f"load_min_s={args.minimum}", f"load_max_s={args.limit}", f"load_pauses={int(not args.no_holds)}"]
    (profile / "settings.cfg").write_text("\n".join(prefs) + "\n", encoding="utf-8")
    env = {k: v for k, v in os.environ.items() if not k.startswith("EM_")}
    env.update(EM_NO_SECRET_SAVE="1", EM_PERF_FILE=str(out / "frames.csv"), EM_FRAME_STATS="1",
               EM_R3D_UPLOAD_STATS="1", EM_TIME_GRID="1", EM_NET_STATS="1", EM_NET_LOG="1")
    if not args.audio:
        env["SDL_AUDIO_DRIVER"] = "dummy"
    command = [str(game), "--windowed", "--size", *args.size.split("x"), "--quality", str(args.quality),
               "--lang", args.lang]
    if args.scene in ("match", "loading", "replay"):
        if args.scene == "replay":
            command += ["--replay", str(args.replay.resolve())]
        elif args.preset:
            env["EM_PRESET"] = args.preset
        if args.preset and args.preset.startswith("hollow_altars"):
            env["EM_RULESET"] = "1"
        command += ["--autotest", str(args.seconds), "--manual", "--champ", str(args.champion)]
        if args.scene == "loading":
            env.update(EM_LOADING_SHOT=str(out / "loading.bmp"), EM_LOADING_SHOT_AT=str(args.at), EM_LOADING_SHOT_QUIT="1")
        else:
            command += ["--shot", str(out / "match.bmp")]
    elif args.scene == "tour":
        env["EM_SCREEN_TOUR"] = str(out / "screen")
    elif args.scene == "menu":
        env.update(EM_MENU_SHOT=str(out / "menu.bmp"), EM_MENU_SHOT_AT=str(args.at))
    if args.touch:
        env["EM_TOUCH"] = args.touch
    if args.keys:
        env["EM_KEYS"] = args.keys
    if args.pad:
        env["EM_PAD"] = args.pad
    if args.debugger == "gdb":
        command = ["gdb", "-nx", "-q", "-ex", "set pagination off", "-ex", "run", "--args", *command]
    elif args.debugger == "lldb":
        command = ["lldb", "--no-lldbinit", "-o", "run", "--", *command]

    info = {k: v for k, v in vars(args).items() if k not in ("debugger", "build", "replay", "out", "touch", "pad", "keys")}
    info["source"] = subprocess.check_output(["git", "-C", str(ROOT), "rev-parse", "--short", "HEAD"], text=True).strip()
    (out / "capture.json").write_text(json.dumps(info, indent=2) + "\n", encoding="utf-8")
    if args.debugger:
        return subprocess.run(command, cwd=profile, env=env).returncode
    with (out / "client.log").open("wb") as stream:
        result = subprocess.run(command, cwd=profile, env=env, stdout=stream, stderr=subprocess.STDOUT,
                                timeout=None if args.scene == "play" else args.timeout)
    if result.returncode:
        raise ValueError(f"client exited with status {result.returncode}. See client.log")
    if not (out / "frames.csv").is_file() or (out / "frames.csv").stat().st_size <= 90:
        raise ValueError("client produced no frame data. See client.log")
    if args.scene != "play" and not any(p.stat().st_size > 54 for p in out.glob("*.bmp")):
        raise ValueError("capture ended before the requested screen appeared. See client.log")
    return 0


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("scene", choices=["match", "loading", "menu", "tour", "play", "replay"])
    parser.add_argument("--build", type=Path, default=ROOT / "build", help="folder containing the executable")
    parser.add_argument("--out", type=Path, help="new directory, defaults to a unique folder under the build")
    parser.add_argument("--seconds", type=int, default=12, help="play time for match or replay")
    parser.add_argument("--at", type=float, default=3, help="seconds into the menu or loading screen")
    parser.add_argument("--size", default="1440x900")
    parser.add_argument("--lang", choices=["en", "pl"], default="en")
    parser.add_argument("--quality", type=int, choices=range(4), default=3)
    parser.add_argument("--champion", type=int, default=0, help="roster index for a local match")
    parser.add_argument("--preset", help="game preset ID such as hollow_altars")
    parser.add_argument("--replay", type=Path, help="file for the replay scene")
    parser.add_argument("--no-vsync", action="store_true", help="turn off V-sync, keep the pacer available")
    parser.add_argument("--no-pacing", action="store_true", help="turn off automatic display pacing")
    parser.add_argument("--cap", type=int, default=0, help="explicit FPS cap, 0 uses the chosen pacing mode")
    parser.add_argument("--minimum", type=int, default=10)
    parser.add_argument("--limit", type=int, default=180)
    parser.add_argument("--no-holds", action="store_true")
    parser.add_argument("--audio", action="store_true", help="use real speakers instead of the dummy backend")
    parser.add_argument("--timeout", type=int, default=120, help="process timeout, disabled for play and interactive debuggers")
    parser.add_argument("--debugger", choices=("gdb", "lldb"), help="interactive native debugger instead of log capture")
    for option in ("touch", "keys", "pad"):
        parser.add_argument("--" + option, help="input script for EM_" + option.upper())
    args = parser.parse_args()
    size = args.size.split("x")
    if len(size) != 2 or not all(n.isdecimal() and len(n) <= 5 and 240 <= int(n) <= 16384 for n in size):
        parser.error("--size must be WIDTHxHEIGHT, each in 240–16384")
    if not (0 <= args.minimum <= args.limit <= 65535 and args.limit > 0 and 0 <= args.cap <= 1000
            and args.seconds > 0 and 0 <= args.at <= 65535 and args.timeout > 0 and args.champion >= 0):
        parser.error("check the timer, champion or FPS arguments")
    if args.scene == "replay" and (not args.replay or not args.replay.is_file()):
        parser.error("replay requires --replay FILE")
    game = args.build.resolve() / ("elemental_moba.exe" if os.name == "nt" else "elemental_moba")
    if not game.is_file():
        parser.error(f"build the desktop game first. Missing {game}")
    try:
        if args.out:
            out = args.out.resolve()
            out.mkdir(parents=True)
        else:
            out = Path(tempfile.mkdtemp(prefix="capture-", dir=game.parent))
        print(out, flush=True)
        with tempfile.TemporaryDirectory(prefix="profile-", dir=out) as folder:
            return session(args, Path(folder), out, game)
    except (OSError, ValueError, subprocess.SubprocessError) as error:
        parser.error(str(error))


if __name__ == "__main__":
    sys.exit(main())
