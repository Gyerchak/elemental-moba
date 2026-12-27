#!/usr/bin/env python3
"""Run the built headless checks serially, each in a fresh disposable profile."""
import argparse
import json
import os
from pathlib import Path
import re
import shutil
import signal
import subprocess
import sys
import tempfile
import time


HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
QUICK = ("check_own_games", "check_creator_sets", "check_camps", "check_runtime", "check_bot_decisions", "check_combat", "check_hollow", "check_audio",
         "check_custom_champions", "check_trios", "check_pacing")
DEEP = ("check_loading", "determinism") + (("fuzz_templates",) if os.name == "posix" else ())
WRAPPED = ("check_trios", "check_loading")
HASH_INTERVAL = 256


def profile(name, cwd):
    # Only the public fixtures each test needs. Never copy a player directory.
    packs = cwd / "resourcepacks"
    if name in ("check_bot_decisions", "check_combat", "check_hollow", "check_camps", "determinism", "fuzz_templates"):
        folder = "resourcepacks/avatar_legends"
        manifest = json.loads((ROOT / folder / "manifest.json").read_text(encoding="utf-8"))
        try:
            assets = [entry["path"] for entry in manifest["assets"]
                      if re.fullmatch(r"(champions_data/[\w.-]+\.champ|data/[\w.-]+\.txt)", entry["path"])]
        except (KeyError, TypeError):
            raise ValueError("invalid avatar_legends manifest") from None
        if not any(path.endswith(".champ") for path in assets):
            raise ValueError("no champions in avatar_legends manifest")
        copy_assets(folder, packs / "avatar_legends", ["pack.txt", *assets])
    if name == "check_hollow":
        copy_assets("custom_maps", cwd / "custom_maps", ("crescent_hollow.emap",))
    if name == "check_audio":
        for pack in ("default", "map_crescent_hollow"):
            copy_assets("resourcepacks/" + pack, packs / pack,
                        ("pack.txt", "music/*.ogg", "music/*.wav", "sounds/**/*.ogg", "sounds/**/*.wav"))

    keep = ("PATH", "SystemRoot", "WINDIR", "PATHEXT", "LD_LIBRARY_PATH", "DYLD_LIBRARY_PATH",
            "LANG", "LC_ALL", "LC_CTYPE")
    env = {key: os.environ[key] for key in keep if key in os.environ}
    for key in ("HOME", "USERPROFILE", "LOCALAPPDATA", "APPDATA", "XDG_DATA_HOME",
                "XDG_CONFIG_HOME", "XDG_CACHE_HOME", "TMP", "TEMP", "TMPDIR"):
        env[key] = str(cwd)
    env.update(SDL_AUDIO_DRIVER="dummy", SDL_VIDEO_DRIVER="dummy", PYTHONUTF8="1")
    if name == "fuzz_templates":
        env["EM_FUZZ_TWICE"] = "1"
    return env


def copy_assets(folder, dest, patterns):
    source = ROOT / folder
    for pattern in patterns:
        files = list(source.glob(pattern))
        if not files and "*" not in pattern:
            raise ValueError(f"missing fixture {folder}/{pattern}")
        for path in files:
            if path.resolve() != path or not path.is_file():
                raise ValueError("fixture must be a regular file inside the source tree")
            target = dest / path.relative_to(source)
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(path, target)


def invoke(command, cwd, env, log, timeout):
    with log.open("wb") as stream:
        process = subprocess.Popen(command, cwd=cwd, env=env, stdin=subprocess.DEVNULL,
                                   stdout=stream, stderr=subprocess.STDOUT,
                                   start_new_session=os.name == "posix")
        try:
            code = process.wait(timeout)
        except BaseException:
            # Also stop any server or fuzz worker before starting another test.
            if os.name == "posix":
                try:
                    os.killpg(process.pid, signal.SIGKILL)
                except ProcessLookupError:
                    pass
                process.wait()
            else:
                try:
                    subprocess.run(["taskkill", "/F", "/T", "/PID", str(process.pid)],
                                   stdout=stream, stderr=subprocess.STDOUT, timeout=10)
                finally:
                    process.kill()
                    process.wait()
            raise
        if code:
            raise ValueError(f"process exited with status {code}")


def hashes(log):
    result = []
    for line in log.read_bytes().splitlines():
        if line.startswith(b"hash "):
            match = re.fullmatch(rb"hash (\d+) ([0-9a-f]{16})", line)
            if not match or int(match[1]) != (len(result) + 1) * HASH_INTERVAL:
                raise ValueError("malformed or out-of-order state hash")
            result.append(match[2])
    if len(result) != 60 * 128 // HASH_INTERVAL:
        raise ValueError(f"incomplete one-minute simulation ({len(result)} hashes)")
    return result


def check(name, args, out):
    target = "sim_run" if name == "determinism" else name
    exe = args.build / (target + (".exe" if os.name == "nt" else ""))
    result = dict(name=name, status="pass", reason="", logs=[])
    if not exe.is_file():
        result.update(status="missing", reason=f"build target {target}")
        return result

    command = [str(exe)]
    if name in WRAPPED:
        command = [sys.executable, str(HERE / (name + ".py")), *command]
    elif name == "check_custom_champions":
        command.append("fixture")
    elif name == "determinism":
        command.extend(["1", str(args.seed), "--profile", "--hash", str(HASH_INTERVAL)])
    elif name == "fuzz_templates":
        command.extend(["5", "1", str(args.seed)])

    previous = None
    try:
        for index in range(2 if name == "determinism" else 1):
            log = out / (f"{name}-{index + 1}.log" if name == "determinism" else name + ".log")
            with tempfile.TemporaryDirectory(dir=out, prefix="profile-") as directory:
                cwd = Path(directory)
                env = profile(name, cwd)
                result["logs"].append(log.name)
                invoke(command, cwd, env, log, args.timeout)
            if name == "determinism":
                current = hashes(log)
                if previous is not None:
                    for tick, (first, second) in enumerate(zip(previous, current), start=1):
                        if first != second:
                            raise ValueError(f"state hash mismatch at tick {tick * HASH_INTERVAL}")
                previous = current
            if name == "fuzz_templates" and b"matches 5 with problems 0" not in log.read_bytes().splitlines():
                raise ValueError("missing clean fuzzer summary")
    except subprocess.TimeoutExpired:
        result.update(status="timeout", reason=f"exceeded {args.timeout} seconds")
    except OSError as exc:
        result.update(status="fail", reason=f"fixture or process error (errno {exc.errno})")
    except ValueError as exc:
        result.update(status="fail", reason=str(exc))
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", type=Path, default=ROOT / "build", help="directory with CMake executables")
    parser.add_argument("--config", help="executable subdirectory for multi-config generators")
    parser.add_argument("--out", type=Path, help="new report directory (default: unique directory under build)")
    parser.add_argument("--seed", type=int, default=1)
    parser.add_argument("--timeout", type=int, default=120, help="seconds per invocation")
    parser.add_argument("--list", action="store_true", help="list available checks and exit")
    group = parser.add_mutually_exclusive_group()
    group.add_argument("--deep", action="store_true", help="include longer checks")
    group.add_argument("--only", choices=QUICK + DEEP, nargs="+", help="run specific checks")
    args = parser.parse_args()
    if args.list:
        print("Quick", *QUICK)
        print("Additional deep checks", *DEEP)
        return 0
    if not 0 <= args.seed <= 2147483647 or args.timeout < 1:
        parser.error("seed must be 0..2147483647 and timeout must be positive")
    args.build = (args.build / (args.config or "")).resolve()
    try:
        if args.out:
            out = args.out.resolve()
            out.mkdir(parents=True)
        else:
            out = Path(tempfile.mkdtemp(prefix="checks-", dir=args.build))
    except OSError as exc:
        parser.error(f"cannot create report directory: {exc}")
    print(out / "report.json", flush=True)
    report = dict(schema=1, seed=args.seed, status="pass", checks=[])
    names = args.only or (QUICK + DEEP if args.deep else QUICK)
    for name in dict.fromkeys(names):
        start = time.monotonic()
        result = check(name, args, out)
        result["seconds"] = round(time.monotonic() - start, 3)
        report["checks"].append(result)
        if result["status"] != "pass":
            report["status"] = "fail"
        print(result["status"], name, result["seconds"], result["reason"], flush=True)
    (out / "report.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    return int(report["status"] != "pass")


if __name__ == "__main__":
    sys.exit(main())
