# Headless regression checks

Use a **desktop source checkout** with the game's build dependencies, CMake 3.28+ and Python 3.9+ (standard library). Run from the repository root. No game window, real audio device, AI model or remote server is needed.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target debug_checks -j4
python3 debug/automated/run.py --build build
```

With a multi-config generator, add `--config Release` to both the build command and the runner. On Windows use `py -3` in place of `python3`. If binaries are already built, point `--build` directly at their folder. The runner resolves fixtures from its own source tree. Quote paths containing spaces.

## Choosing checks

```sh
python3 debug/automated/run.py --list
python3 debug/automated/run.py --only check_audio check_pacing
python3 debug/automated/run.py --deep --seed 42 --timeout 300 --out build/report-42
python3 debug/automated/run.py --only determinism --seed 42
```

The default run checks runtime caches, bot decisions, Hollow Altars, audio mixing, custom champions, the trios lobby and frame pacing. `--only` accepts any listed names. `--deep` adds these tests.

| Name | What to inspect |
| --- | --- |
| `check_combat` | Main objective, directional passive, summon orders and double cooldowns. |
| `check_loading` | Local clients exercising loading deadlines, voting, unit control, moderation, retention and playback. |
| `determinism` | Two fresh one-minute `sim_run` processes using the same seed. Each must produce 30 ordered state hashes, one every 256 ticks at 128 Hz. The first differing tick fails the check. CPU time and wall time remain in the logs and are excluded from comparison. |
| `fuzz_templates` (Unix) | Five consecutive seeds cover all five rule modes. Each match runs twice inside a worker, with the fuzzer's own state and gameplay checks. The watchdog uses POSIX process APIs. |

Use seeds from 0 to 2147483647. The default is 1. `--timeout` limits each invocation to 120 seconds by default, including all five matches in a single fuzzer invocation. Raise it for debug or sanitizer builds. Tests run serially. Network fixtures can start local peers. Avoid running multiple suites or games concurrently when measuring performance.

## Results and profiles

The first line prints the location of `report.json`. By default the runner creates a unique folder under the binary directory. `--out` must name a new directory. Each check gets a fresh temporary profile there, dummy SDL drivers and a clean environment without inherited `EM_*` overrides. Only selected game fixtures are copied from the source checkout, including the shipped pack roster, Hollow map or audio assets as needed. Player settings, private champions, replays and server directories are excluded. Review raw logs before sharing, especially crash output that may contain local paths.

The JSON object has `schema` 1, `seed`, `status` (pass or fail) and a `checks` array. Each check records `name`, `status` (pass, fail, timeout or missing), `reason`, elapsed `seconds` and relative `logs` filenames. Exit 0 means every requested check passed. Exit 1 means at least one failed or was missing. Exit 2 indicates a command-line or output-directory error. For a missing executable, build `debug_checks` in the matching configuration and rerun with `--only`.

## Standalone investigations

Run `python3 debug/automated/test_reports.py` for offline tests of CSV parsing, repeated draw spikes, evidence filtering and structured review validation. These use static fixtures with no network or model calls.

These commands read the current checkout directly and respect local content. Use a clean checkout for comparisons. Build `dump_content` separately for the skill audit.

```sh
cmake --build build --target dump_content -j4
python3 debug/automated/skill_audit.py build/dump_content
python3 debug/automated/bot_coverage.py build/sim_run
python3 debug/automated/check_trios.py build/check_trios
python3 debug/automated/check_loading.py build/check_loading
./build/sim_run 1 42 --profile --hash 256 --skills
./build/fuzz_templates 1 1 42 2
```

The last command replays one Unix fuzz case for one minute with seed 42 and mode 2. See [bot checks](../../docs/bot-checks.md) for controlled match comparisons. The skill audit and coverage scripts report leads for manual review. The previous Python paths under `tools/` forward to the corresponding scripts here.

`check_combat` exercises the main objective, directional passives and an independently controlled double. The `check_loading` suite also checks voting, report isolation, manual ban rejection, replay startup without the original roster, and control transfer across a disconnect.
