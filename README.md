# Elemental MOBA

Elemental MOBA is a free team arena game about elemental bending. Water puts out fire, air feeds it, and lightning travels through water. In a standard 5v5 match, lead your minions down one of three lanes and destroy the enemy Nation Shrine.

[Install](#install) · [First match](#first-match) · [Controls](docs/playing.md) · [Create a map](docs/creator-workflow.md) · [Build from source](#build-from-source)

![Elemental MOBA main menu artwork](resourcepacks/default/screens/menu.png)

## First match

1. Choose **Play → Tutorial**. Pick a fighter or tank, then select **Choose loadout → Empty loadout → Review loadout → Start tutorial**.
2. Press **I** to shop. Right-click the ground to move or an enemy to attack. Spend a skill point with a **+** button, then press the matching key and left-click to cast.
3. Follow your minions down the road. Take down both turrets and the inhibitor to expose the shrine. [First Pass](docs/tutorial.md) has no opposing champion, so you can learn at your own pace.

For a full game, open **Play → Practice**, choose a preset under **Game loadout**, then switch to **Champions**. Choose your champion and start the match. Bots fill the empty seats. You can set each bot’s difficulty in the lobby.

| Preset | What to expect |
| --- | --- |
| Elemental-Moba | 5v5 on Elemental World. Take the middle bridge or cross the ice on the outer lanes. |
| 3v3: two lanes | Capture Spirit Altars and contest the Web Mother in Crescent Hollow. |
| Frostbridge Brawl | 5v5 with random champions on one lane. No recall. Shop while dead. |
| Spirit Crossing | Hold more seals than the other team to drain its Nation Flame. |
| Ember Pit | Four teams of two fight in rounds inside a closing ring of fire. |

**Play → Host a match** starts a lobby for friends. Click **Invite** and share the link. Other players paste it into **Play → Multiplayer → Direct connect**. See the [player guide](docs/playing.md) for controls, bot settings, spectating and replays.

## Install

The [build workflow](.github/workflows/build.yml) defines the desktop packages below. If you have a source checkout, [build the game locally](#build-from-source).

| Platform | Package |
| --- | --- |
| Windows 10 or 11 | Run the `elemental-moba-setup-<version>.exe` installer. |
| Linux x86-64 | Make the `.AppImage` executable and launch it, or extract the Linux `.tar.gz` and run `bash install.sh` inside it. |
| macOS on Apple silicon | Open the `.dmg` and drag **Elemental MOBA** into **Applications**. |

Linux and Windows use Vulkan. macOS uses Metal. English and Polish are available. For Android and iOS build instructions, touch controls and controller bindings, see [Phones and gamepads](docs/MOBILE.md).

## Collection and creation

**Collection** lets you inspect champions in 3D, plan purchases in **Items and builds**, and link saved **Loadouts** to your champions. **Game rules** lists elemental interactions. The default [Avatar Legends pack](resourcepacks/avatar_legends/pack.txt) contains 72 champions.

**Create** opens five desktop editors. Try **Map maker → New → Tidal pass** for a one-lane draft. Paint terrain, check the routes, press **V** to inspect the map in 3D, then choose **Test in practice**. Testing a draft saves it as a separate copy.

| Make | Standalone program | Where the result lives |
| --- | --- | --- |
| Maps | `em_map_maker` | `custom_maps/*.emap` |
| Champions | `em_champion_maker` | `custom_makers/champions/*.champ` for new files |
| Items, units and loadouts | `em_item_maker`, `em_unit_maker`, `em_loadout_maker` | `versions/<name>/version.txt` |

Enable your own champion under **Collection → Own champions**. After editing items, units or loadouts, open the main menu’s **version selector** and choose your saved version.

[Creator guide](docs/creator-workflow.md) · [Champion file format](docs/champion-file.md) · [Resource packs](docs/making-a-pack.md) · [Example balance changes](versions/balance-test/version.txt)

## Build from source

Use a C++23 compiler and standard library with `std::format` and `std::print`, CMake 3.28 or newer, Ninja, pkg-config, SDL 3.4 or newer, SDL3_ttf and ENet. Vulkan shader headers are included.

On macOS, generate the Metal shaders first with `python3 tools/build_shaders.py --msl` from the repository root. This step uses `glslc` and `spirv-cross`.

From the repository root, check the dependencies, build the desktop targets and launch the game.

```sh
pkg-config --modversion sdl3 sdl3-ttf libenet
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 2
./build/elemental_moba
```

Use `./build/elemental_moba --windowed --lang pl` for a windowed session in Polish. Keep the [resource packs](resourcepacks/) and [language files](lang/) with the game.

For platform-specific setup, see [Linux](install/linux.sh), [macOS with Homebrew](install/macos.sh) and [Windows with MSYS2](install/windows.ps1). The macOS and Windows scripts fetch or update a separate checkout. The Linux script can build and install this checkout. Review the scripts before running them.

### Server and development tools

- Start the server window with `./build/em_server`, or run `./build/em_server --nogui --port 7777` headlessly. Both read `server.cfg`. The client binary also supports `--server` with `--pick-seconds N`, `--unranked` and `--no-matchmaking`.
- Use `./build/sim_run 10 42` for up to ten simulated minutes with seed 42. See [bot checks](docs/bot-checks.md).
- Export the default map with `./build/map_preview build/map.ppm`. Inspect the day and night cycle with `./build/sky_timeline`.
- Identify a build with `bash install/version.sh --line`. [Packaging](install/stage.sh) collects the programs and [game data](install/game-files.txt).

[Match configuration](docs/game-setup.md) · [Map layout](docs/map-layout.md) · [Element interactions](docs/INTERACTIONS.md) · [Time and sky](docs/time-and-sky.md) · [3D renderer](docs/RENDER3D.md) · [Art tools](tools/art/)

## Licence and credits

Elemental MOBA is an unofficial, noncommercial fan project. The [code licence](LICENSE) is PolyForm Noncommercial 1.0.0. Original game assets, data and documentation use [CC BY-NC-SA 4.0](LICENSE-ASSETS.txt). Third-party work retains its own terms. See the [project notice](NOTICE.md) and [Avatar Legends credits](resourcepacks/avatar_legends/CREDITS.txt).
