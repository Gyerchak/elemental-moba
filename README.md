# Elemental MOBA

Elemental MOBA is a free team arena game about elemental bending. Water puts out fire, air feeds it, and lightning travels through water. In a standard 5v5 match, lead your minions down one of three lanes and destroy the enemy Nation Shrine.

[Install](#install) · [First match](#first-match) · [Controls](docs/playing.md) · [Create a map](docs/creator-workflow.md) · [Build from source](#build-from-source)

[Pausing, surrender, group orders and server review](docs/match-controls.md) · [Debugging tools](debug/README.md) · [OwnGames](docs/own-games.md)

![Elemental MOBA main menu artwork](resourcepacks/default/screens/menu.png)

## First match

1. Choose **Play → Tutorial**. Pick a fighter or tank, then select **Choose loadout → Empty loadout → Review loadout → Start tutorial**.
2. Press **I** to shop. Right-click the ground to move or an enemy to attack. Spend a skill point with a **+** button, then press the matching key and left-click to cast.
3. Follow your minions down the road. Take down both turrets and the inhibitor to expose the shrine. [First Pass](docs/tutorial.md) has no opposing champion, so you can learn at your own pace.

For a full game, open **Play → Practice**, choose a preset under **Game loadout**, then switch to **Champions**. Choose your champion and start the match. Bots fill the empty seats. You can set each bot’s difficulty in the lobby.

For a shorter match, choose **Play → 3v3 · Hollow Altars**. Pick a champion and two spells, then start. [The Crescent Hollow guide](docs/hollow-altars.md) explains the two eras, the altar race and the Web Mother.

| Preset | What to expect |
| --- | --- |
| Elemental-Moba | 5v5 on Elemental World. Take the middle bridge or cross the ice on the outer lanes. |
| 3v3: two lanes | Hold one altar for speed and both to heal on unit kills. |
| 3v3: early altars | Earn gold on unit kills with one altar and bonus damage with both. |
| Frostbridge Brawl | 5v5 with random champions on one lane. No recall. Shop while dead. |
| Spirit Crossing | Hold more seals than the other team to drain its Nation Flame. |
| Ember Pit | Four teams of two fight in rounds inside a closing ring of fire. |

**Play → Host a match** starts a lobby for friends. Click **Invite** and share the link. Other players paste it into **Play → Multiplayer → Direct connect**. See the [player guide](docs/playing.md) for controls, bot settings, spectating and replays.

**[Live voice effects](docs/live-voice.md)** are included in every desktop installation. Choose **Options → Voice → Built-in** for four local effects or **By champion** for a kit-specific voice. On a supported NVIDIA desktop, the speaker can install GPU support and choose **Get five starter voices** or import an authorized RVC model. Listeners need only the game.

## Install

**[Download the latest release](https://github.com/Gyerchak/elemental-moba/releases/latest)** · [Install and update](docs/install.md) · [Build from source](#build-from-source)

| Platform | Package |
| --- | --- |
| Windows 10 or 11 | Run the `elemental-moba-setup-<version>.exe` installer. |
| Linux x86-64 | Arch package, Ubuntu/Debian DEB, Fedora RPM, AppImage, portable archive or container. See the commands below. |
| macOS on Apple silicon | Open the `.dmg` and drag **Elemental MOBA** into **Applications**. |
| Android ARM64 | Download the `.apk` and open it on the phone. |
| iPhone / iPad, iOS 17+ | Download the unsigned `.ipa` and [sign it for your device](docs/MOBILE.md#ios-ipa). |

Linux and Windows use Vulkan. macOS uses Metal. English and Polish are available. For Android and iOS build instructions, touch controls and controller bindings, see [Phones and gamepads](docs/MOBILE.md).

### Install on Linux

Download the versioned [installer helper](install/linux/get.sh) from the latest release. It verifies the files it downloads. Run it as your normal user.

```bash
curl -fLO https://github.com/Gyerchak/elemental-moba/releases/latest/download/elemental-moba-linux.sh
```

Choose **one** row. The same commands work on distributions based on the listed systems with matching package managers and libraries.

| System | Native install | Container alternative |
| --- | --- | --- |
| Arch Linux | `bash elemental-moba-linux.sh arch` | `bash elemental-moba-linux.sh container` |
| Ubuntu 24.04+ | `bash elemental-moba-linux.sh ubuntu` | `bash elemental-moba-linux.sh container` |
| Fedora | `bash elemental-moba-linux.sh fedora` | `bash elemental-moba-linux.sh container` |
| Debian 13+ | `bash elemental-moba-linux.sh debian` | `bash elemental-moba-linux.sh container` |

Run `elemental-moba` after a native install. The [container method](docs/install.md#linux-containers) uses rootless Podman or a local Docker Engine. For a headless match server, use `bash elemental-moba-linux.sh server` (UDP 7777). [Direct package commands, graphics requirements, updates and removal](docs/install.md).

## Collection and creation

Open **Collection → Own champions** to try [12 optional champions](docs/own-champions.md). **Enable and test** opens practice with your choice already selected. In **Collection → Own maps**, select **Edit** or **Test in practice** beside Crescent Hollow. Updates keep your saved champion and map files.

On the loading screen, select any portrait to inspect its abilities and loadout. **Pause start** requests a break until you select **Ready again** or the original loading deadline arrives. It leaves your in-game pause allowance intact. Hosts can change the default 10-second minimum, 180-second timeout and break permission in **Options → Game → New practice and hosted games**. See [the menu guide](docs/menu-routes.md) for other controls.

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

## Performance and debugging

**Options → Window → Stable FPS** is enabled by default. It targets the active display's refresh rate unless you choose an explicit FPS limit. V-sync is independent.

The [debugging guide](debug/README.md) covers [manual captures and interactive frame reports](debug/manual/README.md), [automated regression and stress tests](debug/automated/README.md) and [optional AI analysis](debug/ai/README.md).

## Licence and credits

Elemental MOBA is an unofficial, noncommercial fan project. The [code licence](LICENSE) is PolyForm Noncommercial 1.0.0. Original game assets, data and documentation use [CC BY-NC-SA 4.0](LICENSE-ASSETS.txt). Third-party work retains its own terms. See the [project notice](NOTICE.md) and [Avatar Legends credits](resourcepacks/avatar_legends/CREDITS.txt).
