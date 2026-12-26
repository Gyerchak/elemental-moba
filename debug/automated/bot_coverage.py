"""[U-752] Run with e.g. flock ../test.lock python3 debug/automated/bot_coverage.py build/sim_run.

Probe active champion keys in short 5v5 skirmishes on the default map. Normal
match statistics and win rates must be measured separately. EM_PACKS selects
the roster as in sim_run. Missing casts include situational skills.
"""

import argparse
import os
import subprocess


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("sim_run")
    parser.add_argument("--level", choices=("expert", "master"), default="master")
    parser.add_argument("--include-own", action="store_true", help="rotate local champions into the drills too")
    args = parser.parse_args()
    env = os.environ.copy()
    for key in ("EM_CUSTOM", "EM_MAP", "EM_PRESET", "EM_SWAP"):
        env.pop(key, None)
    if args.include_own:
        env["EM_CUSTOM"] = "1"
    size = 0
    totals = {}
    runs = 0
    scenarios = [("mid", 0), ("pond", 3), ("retreat", 0), ("retreat", 5), ("close", 1), ("close", 6), ("assist", 2)]
    for drill, offset in scenarios:
        first = 0
        while not size or first < size:
            result = subprocess.run(
                [args.sim_run, "1", str(runs + 1), "--bots", args.level, "--drill", drill],
                env=dict(env, EM_PACK_FIRST=str(first + offset)),
                check=True, capture_output=True, text=True,
            )
            count = own = pack = 0
            for line in result.stdout.splitlines():
                if line.startswith("pack champions in this match:"):
                    pack = int(line.split()[-1])
                if line.startswith("own champions in this match:"):
                    own = int(line.split()[-1])
                if line.startswith("drill\t"):
                    _, name, key, spell, kind, level, rank, casts = line.split("\t")
                    entry = (name, key, spell, kind)
                    old, learned = totals.get(entry, (0, False))
                    totals[entry] = old + int(casts), learned or int(rank) > 0
                    count += 1
            if size and size != own + pack:
                raise RuntimeError("roster size changed during the drills")
            size = own + pack
            if not size or not count:
                raise RuntimeError("expected pack champions and --drill output")
            runs += 1
            first += 10
    names = {key[0] for key in totals}
    if len(names) != size:
        raise RuntimeError(f"expected {size} unique champion names, got {len(names)}")
    used = sum(casts > 0 for casts, _ in totals.values())
    print(f"{runs} skirmishes, {size} champions, {used}/{len(totals)} active skill variants cast")
    for entry, (casts, learned) in sorted(totals.items()):
        if not casts:
            print("unused" if learned else "unlearned", *entry, sep="\t")


if __name__ == "__main__":
    main()
