# Debug Elemental MOBA

Start in a desktop checkout with a [configured build](../README.md#build-from-source). The Python tools use the standard library with Python 3.10 or later. Run the commands from the repository root. The tools find the source tree from their own locations.

| Goal | Start here | Output |
|---|---|---|
| See a problem, inspect a replay or attach a native debugger | [Manual tools](manual/README.md) | Interactive session, frames CSV, screenshot and client log |
| Compare stutter in two runs | [Frame report](manual/README.md#read-frame-timings) | Offline HTML with zoom and a per-frame breakdown, plus metrics JSON |
| Check a build or reproduce a regression | [Automated checks](automated/README.md) | Exit status, report JSON and one log per check |
| Prepare evidence for a coding assistant or get a local model review | [AI tools](ai/README.md) | Filtered case, cited evidence and a suggested follow-up test |

## One-minute setup

```sh
cmake --build build --target elemental_moba debug_checks -j4
python3 debug/automated/run.py --build build
```

Use `--deep` for repeated seeded simulations, real server connections and the Unix template stress test.
On Windows use `py -3` in place of `python3`. With a multi-configuration generator add `--config Release` to the build and automated runner, and pass `--build build/Release` to the manual capture tool.

## A reproducible bug report

Include the revision, operating system, window size, map, active settings, exact steps and when the problem first becomes visible. Give the first failing check and seed if present. For a hitch, include the two timing reports and the display refresh rate. For network issues, say which process was hosting and which was playing.

The automated runner and manual capture tool create disposable game profiles. Keep performance runs separate from other games, renders, profilers and model inference. Inspect screenshots, replays and raw logs for names, chat or addresses before attaching them anywhere. Nothing in the automated suite needs an AI model.
