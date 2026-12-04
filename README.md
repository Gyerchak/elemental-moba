# elemental-moba

Open-source MOBA about elemental bending (Avatar: Aang / Korra / Seven Heavens
inspired). **C++23 only.** Goal: lowest latency, most stable, fully optimised.

## Tag legend (read this first)

Every item in every file has exactly one tag:

| Tag      | Meaning                                                        |
|----------|----------------------------------------------------------------|
| `[U-xx]` | **User plan** — comes from Hubert's files in `zrodla/`.        |
| `[X-xx]` | **Claude idea — outside user plan.** Added because a MOBA engine needs it, or a creative suggestion. Accepted by Hubert (2026-10-23); can still be changed or deleted. |
| `[?-xx]` | **Open question** — the plan is unclear or contradicts itself; the assumption used is a Claude idea. |

In code the same tags appear as comments, e.g. `// [X-07]`.
Search everything outside the plan: `grep -rn "\[X-" .`

## Files

| File                     | What                                                  |
|--------------------------|-------------------------------------------------------|
| `zrodla/`                | Original idea files (copied, never edited).           |
| `SPEC.md`                | User plan, cleaned up and numbered `[U-xx]`.          |
| `ENGINE-EXTRAS.md`       | Everything added outside the plan `[X-xx]`.           |
| `OPEN-QUESTIONS.md`      | Unclear points `[?-xx]` + the assumption used.        |
| `PLAN.md`                | Milestones M0…M22, every task tagged U / X.           |
| `docs/champion-file.md`  | Build own champions: keys, shapes, sweet spots, standard skills, stats, LoL / Dota 2 / own mechanics, switchable features, version mods, resource pack order. |
| `versions/`              | Game versions (balance changes, mods + their own assets): `balance-test`, `lol-mod`. |
| `docs/INTERACTIONS.md`   | Every element / terrain interaction (generated).      |
| `docs/map-layout.md`     | Default map: zones, coordinates, symmetry.            |
| `docs/time-and-sky.md`   | Day/night, moon, eclipses, comet — exact timings.     |
| `CMakeLists.txt`, `src/`, `tools/` | C++23 game (SDL3 + enet). Mechanics by origin: `src/game/mechanics/lol.cpp`, `dota.cpp`, `bending_cc.cpp`. |

## Install [U-593]

Ready installers (no build tools needed), all from one commit so they play together — GitHub *Actions → build →
Artifacts*, or the *Releases* page for a tag `v*`:

| System | Installer |
|---|---|
| Windows 10 / 11 | `elemental-moba-setup-<version>.exe`: Start menu entry with the icon, desktop icon (checkbox), server and makers, uninstaller. Not signed: *More info → Run anyway*. |
| macOS (Apple Silicon) | `elemental-moba-<version>-macos.dmg`: drag *Elemental MOBA* onto *Applications*; the first time right-click → *Open* (macOS 15: *System Settings → Privacy & Security → Open Anyway*). |
| Linux (x86-64) | `elemental-moba-<version>-x86_64.AppImage` (one file), or unpack `elemental-moba-<version>-linux-x86_64.tar.gz` and `bash install.sh` (menu entry, desktop shortcut, `uninstall.sh`). |

The installers show the version: `Elemental MOBA 0.<protocol>.<commits> (protocol N, commit abc1234)` (`bash install/version.sh --line`).
Icons: `python3 tools/make_icons.py` → `install/icons/`. A pendrive folder with everything: `bash tools/make_bundle.sh <folder>`.

### From the source (one script per system) [U-499]

`install/linux.sh` builds and then installs like the package above (`--desktop`, `--no-desktop`, `--system`, `--help`).

| System | Command |
|---|---|
| Linux (Arch / CachyOS, Debian / Ubuntu, Fedora, openSUSE) | `curl -fsSL https://raw.githubusercontent.com/Gyerchak/elemental-moba/main/install/linux.sh \| bash` |
| macOS (Homebrew) | `bash install/macos.sh` |
| Windows (MSYS2) | `powershell -ExecutionPolicy Bypass -File install\windows.ps1` |

Public test server: the address in `SERVER.txt` → in the game *Multiplayer → Direct connect*.

Needs: **SDL 3.4 or newer** and a **Vulkan driver** (the game is Vulkan only; macOS probably cannot run it).

## Build

Needs (already on this PC): CMake, Ninja, clang++ or g++ (C++23), `sdl3`, `sdl3_ttf`, `enet`.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

## Play

```sh
./build/elemental_moba                      # menu: practice, join, host match, host server, settings
./build/em_champion_maker                   # make champions: skills, shapes, hitbox over time, model, sounds (also in the game menu)
./build/em_server                           # only the server, with a window for every setting (kept in server.cfg)
./build/em_server --nogui --port 7777       # the same without any window, for a machine without a screen
./build/elemental_moba --server --port 7777 # dedicated headless server, 128 Hz, pick timer 90 s, ranked (reads server.cfg too)
#   options: --pick-seconds N (0 = off) · --unranked (no MMR / LP) · --no-matchmaking
```

The game may be started from any folder (also from inside `build/`): it finds `resourcepacks/` and `lang/` itself.

- **Practice:** menu → *Single player* → pick champion, Q option, F/G specials → *Start*. Bots fill 5 v 5.
- **LAN / internet:** one player → *Host match* (port 7777, UDP); others → *Multiplayer: join* → IP.

### Controls (all keys can be changed in Options → Controls)

| Key | Action |
|-----|--------|
| Right click | move / attack (range is edge to edge [U-133]) |
| Q W E R T Y, G H | skills (Y = ultimate: level 6 / 12 / 18 …; G H = the two specials): shows the exact shape, left click casts (Options → Quick cast) [U-289] |
| Ctrl + Q…Y, or the **+** buttons | learn / rank up a skill (skills: max rank 2 before level 6, 3 before 12 …; ultimate Y at 6 / 12 / 18 …) |
| Alt + skill / item key | cast on yourself [U-243] |
| A | attack-move to the cursor, **closest champion only** [U-148] |
| D | attack-move to the cursor, anything |
| X (switch) | target champions only (right click + targeted skills) [U-162] |
| J | autoattack on / off [U-158][U-289] |
| K | waterbenders: water from puddles / steam comes as **water** or **ice** (switch) [U-293] |
| ` (hold) | my autoattack range circle · **Ctrl + `** = always on / off [U-289] |
| S | stop moving / attacking (a cast or channel goes on) [U-265] |
| Z | cancel the cast / channel (recall, portal) [U-265] |
| Space | camera on me; **hold** = the camera stays on me · **Ctrl+Space** switch stance [U-231][U-251] |
| F1 … F12 | camera on teammate 1 … 12 |
| U | camera lock · mouse wheel zoom · both mouse buttons = camera on me |
| B | recall (8 s) · **I** shop (buy inside the gold ring at your fountain) · **1–8** item actives |
| V | spirit portal (stand on a pole) |
| C | all statistics (mine + the clicked unit) [U-238] |
| Tab | scoreboard · **events ▾** (top right) = all announcements of the match |
| After dying | **Death recap ▸** button = who hit you with what (graphs) [U-262] |
| Left click on a unit | its info panel (top left) |
| Ctrl + left click, drag | ping wheel: danger, enemy missing, on my way, assist me, bait [U-246] |
| Ctrl + 1 … 6 | emotes: laugh, taunt, dance, joke, wave, cheer |
| Enter | team chat · `/all text` everyone · `/w name text` a friend · `/friend name` add a friend |
| Esc | game menu with live options (the match keeps running) |
| Ctrl+Shift+N / G / L | practice only: no cooldowns / +1000 gold / level up |

Start options: `--windowed` (a window instead of fullscreen), `--server` (dedicated server).
Languages: `lang/<code>.txt` (Polish included). Resource packs: `resourcepacks/<name>/`
(the placeholder default pack is made by `./build/make_default_pack`). Own champions: `custom_champions/*.champ`.

### Art, models and sounds (all placeholders, made on this PC)

```sh
python3 tools/art/gen_art.py --comfy-out <ComfyUI output folder>   # ComfyUI must run; skips existing pictures
python3 tools/art/install_art.py                                    # art/raw → resourcepacks/default (PNG)
python3 tools/art/art_models.py                                     # champions, monsters, minions, companions from their art → models3d/<id>.glb + <id>_lod.glb
python3 tools/art/hq_art.py avatar <id>,…                           # the Avatar Legends pack's pictures (ComfyUI; then: install avatar <id>,…)
python3 tools/art/skin_lod.py <id__skin>,…                          # a skin's own far model <id__skin>_lod.glb from its model (Blender)
python3 tools/art/make_models.py                                    # the placeholder units without art (Blender) → models3d/<id>.glb
python3 tools/art/world_models.py                                   # buildings, shops, trees, rocks, icebergs, walls … → models3d/<id>.glb
python3 tools/art/make_sounds.py                                    # effects (numpy) + announcer EN (piper-tts) / PL (espeak-ng)
```

### Own content (tests made for Hubert, 2026-10-25)

- **Own champion:** `custom_champions/sky_monk_tenzo.champ` → Menu → *Own champions* → enable *Sky Monk Tenzo*.
- **Resource pack:** `resourcepacks/hubert-test/` → Options → Graphics → pack *hubert-test*: Tenzo's pictures, and an Ember Monk skin *comet* (its pictures; pick it under *Skin* in champion select — [U-667] a skin's 3D look is `models3d/ember_monk__comet.glb`, which it has not got yet: the base model shows).
- **Own version:** `versions/balance-test/version.txt` → Menu → *Version* (click to switch). Practice / hosting then run it.

### Tools

```sh
./build/sim_run 60          # headless bot match, prints per-minute score and the winner
./build/map_preview build/map.ppm && magick build/map.ppm build/map.png
./build/sky_timeline        # day / night / moon / events table
# automated client test (offscreen screenshot):
SDL_VIDEO_DRIVER=offscreen ./build/elemental_moba --autotest 40 --shot shot.bmp --champ 0
```

## Licence

Noncommercial only. The code is under the PolyForm Noncommercial License 1.0.0 (`LICENSE`); our art, models, sounds and game data are under CC BY-NC-SA 4.0 (`LICENSE-ASSETS.txt`); third-party files keep their own licences. Details, and the Avatar fan-work notice: `NOTICE.md`.
