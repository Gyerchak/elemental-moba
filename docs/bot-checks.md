# Bot difficulty and verification [U-752]

Choose a level on each empty seat in champion select. The owner can also set all the seats together. Left-click or tap to increase difficulty, right-click to go back. A practice lobby remembers the last group choice. For a dedicated server, set `bot_level` in `server.cfg` or use **Bot difficulty** in the server window. Queue matches use the server setting.

| Level | Reaction delay | What changes |
| --- | ---: | --- |
| Intro | 900 ms | Moves in lane, buys items and uses basic attacks. |
| Beginner | 600 ms | Tries last hits, uses single skills and retreats at low health. |
| Intermediate | 300 ms | Uses combos, dodges, wards and helps the team. |
| Expert | 220 ms | Accounts for the attack windup, cast stages, skill shape, enemy builds, waves and team strength. |
| Master | 180 ms | Also covers exposed lanes, protects threatened allies and estimates incoming damage before committing. |

See the [level table](../src/game/ai/bot_level.hpp) for the actual parameters and [bot decisions](../src/game/ai/bots.cpp) for the logic. Protocol 44 records each slot's level. Older compatible recordings use Intermediate.

## Reproducing the checks

Build `sim_run` and `dump_content` in the game folder. Run one simulation at a time. Each command below measures a different part of the game.

```sh
./build/dump_content --check-roster
./build/sim_run 8 7 --bots master --profile --hash 1280 --skills
python3 debug/automated/bot_coverage.py build/sim_run
python3 debug/automated/bot_coverage.py build/sim_run --include-own
```

Compare the lines starting with `hash` between builds. An eight-minute run at 128 Hz yields 48 checkpoints. The performance report lists total CPU time and wall time by subsystem. A tick at 128 Hz has 7.8125 ms available. The bot estimate is only part of that budget.

The coverage tool rotates champions through short high-level skirmishes with different health, terrain and starting positions. It reports each active Q–Y variant separately. Some abilities depend on nearby allies, light, water, projectiles or a wall behind the target. An unused key in one drill requires a focused test.

The local 73-champion check on 19 December observed 429 of 439 variants over 56 skirmishes. Focused setups exercised the other ten with competing skills on cooldown. The pack-only check observed 426 of 433 in 56 skirmishes, with seven more in targeted setups. These results establish that the bots can cast the abilities in suitable conditions. They do not measure tactical quality.

## Paired matches

For a comparison, keep the same map, seed and starting lineup in each pair and exchange the difficulty settings.

```sh
EM_PACK_FIRST=30 ./build/sim_run 48 1 --skills --profile --bots expert:master
EM_PACK_FIRST=30 ./build/sim_run 48 1 --skills --profile --bots master:expert
```

The first argument caps the simulated match length in minutes. The second selects the seed. Repeat with other seeds and lineups. Count a draw or an unfinished game separately. A short drill can show changes in casting, positioning and survival. Use completed games to assess victories.

## Checking blocked movement

The Expert vs Master command above also checks a route past a stone ridge. Before the path retry change, one champion stopped at cell (359, 295) for 183.8 seconds. The route kept starting with the same step along the wall. A retry now favors a step toward open ground and still allows a narrow passage when it is the only exit.

Read both movement counters. The `stuck: bots` line samples an unmoving bot with a move or attack-move order after one second. It now runs in ordinary matches as well as presets. The `stuck champions` line counts attempted walks with at most 24 units of net movement over half a second, including sliding and congestion. The `stuck places` coordinates mark the centers of eight-by-eight groups of cells. To find the exact cell, set `EM_TRACE` to the champion's name and `EM_TRACE_MORE=1` for the same match.

## Focused decisions

Run the following from the game directory with the default champion pack installed.

```sh
cmake --build build --target check_bot_decisions -j4
./build/check_bot_decisions
```

These checks use real mode rules. They cover shop and low-health decisions under two no-recall modes, ordinary recall and companion refill. They also check that bots walk into pickup range, keep the separate rally distance for epic monsters and respond only to threats the team can see for Dota-style buyback and building protection. The program fails on a mismatched decision even in a Release build.
