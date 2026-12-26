# Measuring Elemental MOBA performance

Use a Release build. Close other test clients and run one workload at a time. For a useful comparison, keep the map, game version, resource packs, screen size, camera, graphics settings, seed and bot levels fixed. Record the first visible frame separately from play after loading. A hidden or unfocused window can change presentation timing.

## Simulation

```sh
cmake --build build --target sim_run check_runtime check_audio -j4
./build/check_runtime
./build/check_audio
./build/sim_run 8 7 --bots master --profile --hash 1280 --skills > master.log
grep '^hash' master.log > master.hash
```

At 128 Hz there are 7.8125 ms available per tick. The profile separates unit updates, visibility, lights, bots and other simulation tasks. Compare the hash lines between builds using `cmp baseline.hash master.hash`. Time the full run separately. The headless tool runs as quickly as the processor allows.

`check_runtime` checks the fog filter against a direct 3×3 reference, every map for independent copies, custom replacements and item name and recipe lookup after edits. `check_audio` uses SDL's dummy audio device. Neither needs a GPU.

## Client

**Stable FPS** is on by default in **Options → Window**. With no explicit cap, the desktop client follows the active display, including fractional refresh rates. A manual limit takes priority. Time spent waiting for presentation counts toward the interval. After a stall the limiter skips missed deadlines. The simulation and network keep their own clocks.

The [manual capture and analysis tools](../debug/manual/README.md) can launch an isolated game and turn these measurements into an offline interactive report. To compare two builds, keep the same explicit limit and display. `EM_NO_VSYNC=1` is a diagnostic override that disables both V-sync and automatic pacing. Set just the V-sync option to off if you want to measure the pacer.

The environment variables below opt into local measurements. They are off by default. Give each recording an unused filename in a writable location. Absolute paths remain unambiguous if the launcher changes directories.

```sh
EM_PERF_FILE="$PWD/frames.csv" EM_FRAME_STATS=1 EM_R3D_UPLOAD_STATS=1 EM_TIME_GRID=1 EM_NET_STATS=1 ./build/elemental_moba
```

Play a match, then exit normally to finish the CSV and renderer summaries. To measure a replay of the same match, add `--replay` and the recorded file. Compare the same camera at the same time. For uncapped testing use `EM_NO_VSYNC=1` and disable the frame limit in an isolated profile.

For a menu transition, repeat the same click at the same time after launch. The client prepares up to six common characters per menu, champion selection or loading frame for the first 168 such frames. A direct launch into practice or a replay has fewer opportunities to do that work. Compare both paths and include one run with the player's usual frame cap.

| Column | Meaning |
| --- | --- |
| `seconds` | Elapsed time in the client loop |
| `screen` | Screen at the end of the frame. Menu 0, champion select 7, loading 8, game 9, results 10. |
| `frame_ms` | Wall time from one frame's finish to the next, including waits |
| `input_ms` | Work before polling the network, including event processing and previous frame diagnostics |
| `network_ms` | Client time spent polling and processing messages. This is separate from network round-trip latency. |
| `draw_ms` | Updating the screen and scheduling rendering, including any synchronous asset loads |
| `finish_ms` | Presentation, screenshot work, text cache maintenance and intentional FPS limiting |
| `snapshots` | New accepted snapshots during this frame |

The first 120,000 frames stay in memory until normal exit. The CSV omits account data, chat and addresses. Use the 95th and 99th percentiles to see uneven frames. Include the maximum and a count over your frame budget to catch single stalls. `EM_R3D_UPLOAD_STATS` reports actual texture transfer volume and the equivalent full-grid volume for the same update calls. It does not measure total GPU bandwidth.
