# Manual investigation

These tools use the game client, SDL and the project's real C++ libraries. Start with a desktop Git checkout. Use a Release build for frame timings, or a separate build with symbols to step through a crash.

## Record an isolated run

```sh
cmake --build build --target elemental_moba -j4
python3 debug/manual/capture.py play
python3 debug/manual/capture.py match --seconds 20 --minimum 2 --preset hollow_altars --size 1440x900 --out build/match-A
python3 debug/manual/capture.py loading --size 640x360 --lang pl --at 5 --minimum 4 --limit 25 --touch "1.7:down:0:0.85,0.07;1.9:up:0:0.85,0.07"
python3 debug/manual/capture.py tour --lang en
```

The first command after building starts an interactive session. Exit normally to write `frames.csv`. The match scene starts a practice game with bots and a stationary local player, then saves a frame and quits. The loading example taps **Pause start** and captures it after the usual minimum has passed. Try the same test with `--no-holds` and an earlier `--at 2` to see the disabled state. The tour steps through the menus, including scrolled options and the last page of rules. Use `menu` to capture a single home screen or `replay --replay path/to/match.emr` with a recording you trust.

Each invocation uses a fresh directory, printed on startup. The temporary profile copies tracked game data in the working tree, including edited tracked files. Allow about 1.3 GB of temporary space plus room for screenshots. The tool excludes untracked local champions, settings and server data. It writes the resolution and preferences to `capture.json` and diagnostic output to `client.log`. Sound defaults to the dummy backend. Use `--audio` to listen.

## Read frame timings

```sh
python3 debug/manual/frames.py build/match-A/frames.csv --hz 144 --out build/timing-A
python3 debug/manual/capture.py match --seconds 20 --minimum 2 --preset hollow_altars --size 1440x900 --no-pacing --out build/match-B
python3 debug/manual/frames.py build/match-A/frames.csv --compare build/match-B/frames.csv --hz 144 --out build/comparison
```

Open the new directory's `index.html`. Choose a recording, click the graph and select **250 ms** to inspect nearby frames. Move the slider with the keyboard. **Jump to worst frame** helps locate an isolated stall. The data are embedded and the report makes no external requests. Use `--json` to print the same summary without HTML. Choose `--screen 0` for home, `7` for champion select, `8` for loading and `9` for the match. The default excludes the first second of the chosen screen and reports that peak separately.

Use the actual display rate for `--hz`. This labels the budget in the report. To control the client itself, use `--cap 120` or another explicit rate. Without a cap, stable pacing targets the active display. V-sync can still limit the client when automatic pacing is off. To measure unrestricted throughput use both `--no-vsync --no-pacing`. To separate pacing from V-sync, keep the same explicit cap and use `--no-vsync` in both runs. Compare the same camera and replay when possible.

The 99th percentile is the frame duration which 99% of the sampled frames meet or beat. The report counts frames above 1.5 and 2 times the target budget. A draw spike is a contiguous group above the median draw time plus the larger of 0.8 ms and 80% of that median. A repeating interval is reported when at least five gaps exist and at least 65% are within 15% of the median gap. Treat it as a lead. Screenshot readback can inflate the final frame's finish time. [Timing columns and environment hooks](../../docs/performance.md) explain how to interpret the components.

## Debug a crash

```sh
cmake -S . -B build-symbols -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build-symbols --target elemental_moba -j4
python3 debug/manual/capture.py play --build build-symbols --debugger gdb
```

Reproduce the problem in the window. At the GDB prompt, use `thread apply all bt`, `frame 0`, `info args`, then `up` and `list`. With `--debugger lldb`, use `thread backtrace all`, `frame variable` and `up`. The debugger uses the terminal directly. The capture directory still receives the profile on a normal exit. The two debuggers are optional.

For a simulation-only investigation, use a separate Clang or GCC build on supported Unix systems. Run the suite in its temporary profiles.

```sh
cmake -S . -B build-sanitize -DCMAKE_BUILD_TYPE=Debug -DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer"
cmake --build build-sanitize --target debug_checks -j4
python3 debug/automated/run.py --build build-sanitize --timeout 300
```

## Inspect game content

```sh
cmake --build build --target map_preview sky_timeline dump_content em_view3d -j4
./build/map_preview build/hollow.ppm crescent_hollow
./build/sky_timeline
./build/dump_content --check-champ custom_champions/cinder_ronin.champ
./build/dump_content --check-roster
./build/em_view3d --check --motion --pack resourcepacks/default
```

The preview shows the terrain generator. **Collection → Own maps → Edit** shows the installed, editable terrain. The sky tool lists time, light and elemental modifiers. The viewer can check model files and animation data or render an isolated scene. See the [3D viewer guide](../../docs/en/creators/extra-tools.md#5-em_view3d--3d-viewer-and-checker) and [renderer notes](../../docs/RENDER3D.md) for additional modes.

## Match review

Open [replay.html](replay.html) locally to review the portable track of a new recording. Add the operator's matching TSV to search chat and jump to reports. The viewer makes no network requests. Use [moderation.py](moderation.py) for the corresponding command-line inspection and manual bans. The [operator guide](../../docs/match-controls.md) explains the server switches, retention and privacy.
