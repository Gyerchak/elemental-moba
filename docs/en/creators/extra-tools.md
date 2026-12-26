# Extra tools

Part of the Elemental MOBA documentation, version 0.37.776, 28 Nov 2026

[← Makers index](README.md) · [Main documentation](../DOCUMENTATION.md)

> **Status: in active development (test state).** Face and hand control, voice chat between two computers
> and the installers have not yet been checked by a human on real hardware ("only a person can check", PLAN M35).
> Tags [O] / [B: …] / [AI] — see the [legend](README.md#7-legend-of-idea-origins).

---

## Table of contents

1. [em_server — own server](#1-em_server--own-server)
2. [em_voice — voice chat](#2-em_voice--voice-chat)
3. [em_face — face tracking](#3-em_face--face-tracking)
4. [hands/em_hands.py — hand tracking](#4-handsem_handspy--hand-tracking)
5. [em_view3d — 3D viewer and checker](#5-em_view3d--3d-viewer-and-checker)
6. [Resource packs step by step](#6-resource-packs-step-by-step)
7. [Own emotes step by step](#7-own-emotes-step-by-step)
8. [Own game version (versions/) step by step](#8-own-game-version-versions-step-by-step)
9. [main_maker — what it is (and what it is not)](#9-main_maker--what-it-is-and-what-it-is-not)
10. [Helper scripts and programs (tools/)](#10-helper-scripts-and-programs-tools)
11. [Tools built into the game](#11-tools-built-into-the-game)

---

## 1. em_server — own server

A server without the game and without joining as a player. It has its own language setting. [O] (U-511, U-537)
Hosting is meant to be "as simple as in Minecraft" — a local network (LAN) and a public address. [B: Minecraft]

Code: `src/apps/server_app.cpp` (315 lines), settings: `src/net/server_config.cpp`.

### 1.1 How to start

| Way | Command |
|---|---|
| A window with all settings | `./build/em_server` |
| Without a window (a computer without a screen) | `./build/em_server --nogui` |
| Script | `bash install/run-server.sh` |
| From the game program | `./build/elemental_moba --server --port 7777` (the same settings from `server.cfg`) |
| From the game menu | Menu → *Host a server* |

The `--nogui` options (they override `server.cfg`): `--port N`, `--bind IP`, `--public IP`, `--map NAME`, `--version NAME`,
`--tick N`, `--unranked`, `--language CODE`. To stop: `Ctrl+C`.

### 1.2 The server window (sections in the order from the code)

| Section | Settings |
|---|---|
| Top bar | *Language*, the *Champion maker* button (opens the Champion maker) |
| State | *Start server* / *Stop server*; number of players, lobby / match, match time, tick load |
| *Identity* | the name in the server list, UDP port, listen address (empty = all), public address, **Find my public IP** (a STUN query), message of the day, password (empty = anyone can join), the LAN and public address with a *Copy* button |
| *Game* | game version, map, mode, systems, soft level cap after 30, training rules (codes, bots fill the teams), training tools for every player |
| *Match features (off by default)* | buyback, courier, neutral items, scepter, talents, invisibility, glyph [B: Dota 2] |
| *Players* | ban phase, voice (team radio / nearby / one shared channel), MMR + LP ranking [B: LoL], skill-based matchmaking, queue, accepting a found match (as in League) [B: LoL], end of selection after a time, duplicate nicknames, unique nicknames with registration and login, forcing the server's textures, **sending custom champions**, passing on custom emotes, spectators, saving replays, allowed systems |
| *Numbers* | tick (Hz), snapshot every N ticks, first wave (s), selection time (s, 0 = off), number of players in the queue, sky start (min), acceptance time (s), minimum loading time and loading timeout (s) |

Important: *"Settings count from the next start. They are kept in server.cfg"* — settings take effect from the next start.

For a new local server, go to **Options → Game → New practice and hosted games** or the hosting screen. Both save the minimum, timeout and break switch in `settings.cfg`. Use the number fields for longer times. When joining another server, everyone follows that server’s timer.

### 1.3 The `server.cfg` file — the most important keys

Format: one line `key=value`; no line = the default value. The file lies in the game folder and is ignored by git.

| Key | Default | Meaning |
|---|---|---|
| `name` | `elemental-moba server` | the name in the server list |
| `motd` | `Welcome!` | message of the day |
| `password` | (empty) | the server password; **never publish a file with a password in it** |
| `port` | `7777` | the game's UDP port |
| `voice_port` | `0` | the voice port; 0 = game port + 1 (7778) |
| `bind_ip` / `public_ip` | (empty) | the listen address / the address shown to others |
| `version` | `official-0.1` | the server's game version (`versions/<name>`) |
| `map`, `mode` | `0`, `0` | the map (number in the list); mode: 0 Classic, 1 Blind Pick, 2 All Random |
| `ruleset` | `0` | systems: 0 all, 1 LoL-like only, 2 Dota only, 3 Smite |
| `tick_hz` / `snap_div` | `128` / `2` | the simulation tick and a snapshot every N ticks |
| `first_wave_ms` | `65000` | the first minion wave (ms) |
| `load_min_s` | `10` | Minimum seconds on the loading screen, capped at `load_max_s`. Zero removes the delay. The server still waits for every player to be ready. |
| `load_max_s` | `180` | Timeout in seconds (1–65,535). If a player is still loading, everyone returns to the lobby. |
| `load_pauses` | `1` | Permit loading breaks. Set to 0 to hide the buttons and refuse break requests. All holds expire at the original timeout. The in-game pause budget is independent. |
| `pick_seconds` | `0` | champion selection time (0 = the host starts by themselves) |
| `ranked` / `matchmaking` | `1` / `1` | MMR + LP ranking / team balancing |
| `queue_mode` / `queue_min` | `0` / `2` | the queue and the number of players to start |
| `match_accept` / `accept_seconds` | `1` / `12` | accepting a found match |
| `allow_custom_champions` | `1` | custom champions sent to those who join |
| `allow_own_emotes` | `1` | players' own emotes passed on |
| `allow_spectators` / `record_replays` | `1` / `1` | spectators / saving replays |
| `registration` | `0` | unique nicknames with registration and login |
| `practice` / `practice_tools` | `0` / `0` | training rules / training tools for everyone |
| `features` | `0` | enabled match features (bits) |
| `rules`, `packs` | (empty) | server rule lines (a semicolon between them), lobby packs |
| `voice_team` / `voice_near` / `voice_all` | `1` / `1` / `0` | allowed voice channels |
| `pauses`, `pause_cooldown_s`, `pause_team_s` | `1`, `300`, `600` | pauses in the match |

### 1.4 Step by step: a server on a local network (e.g. in a science club)

1. Start `./build/em_server`.
2. Set *Identity* → the server name.
3. Set *Game* → the game version and the map.
4. Click *Start server*.
5. Copy the LAN address (*Copy*) and give it to the participants.
6. Participants: Menu → *Multiplayer* → direct connection → paste the address.
7. Custom champions from `custom_champions/` will reach everyone who joins.

For players outside the home network the router must forward **UDP 7777** (game) and **UDP 7778** (voice) to the server computer.
The player must have the game with the same network protocol (the same build) — otherwise the server refuses the connection.

---

## 2. em_voice — voice chat

A separate process, started **automatically** — you do not need to start it by hand. [O] (U-553, U-554)

| Feature | Value |
|---|---|
| Who starts it | the game server: `em_voice --server PORT` (game port + 1); each player: `em_voice --client HOST PORT ID TOKEN` |
| Performance | runs on a separate processor core, so voice does not slow down the game |
| Channels | 0 — nearby (louder the closer; both teams) [B: a Discord mod for LoL]; 1 — team radio (crackle and noise at the start and end); 2 — a shared channel |
| Privacy | the server only passes voices on and stores nothing |
| Audio | 16 kHz, the IMA ADPCM codec, 40 ms packets |
| Player options | microphone off / push to talk (`K`) / always / when the camera sees that I am talking; muting and volume for each player (`Tab`) [B: Valorant] |
| Server policy | which channels are allowed: `voice_team`, `voice_near`, `voice_all` in `server.cfg` |

---

## 3. em_face — face tracking

Controlling by head movement from a camera. [O] (U-551, U-635, U-704)

| Feature | Value |
|---|---|
| When it runs | the game starts it **only** when face control is on (off by default) |
| Build | built only when the ONNX Runtime library is found |
| Models | OpenSeeFace (BSD-2 license), the `face_models/` folder |
| Performance | runs on the last two processor cores |
| Privacy | **does not save or send the image** — it only prints numbers |

Commands:

| Command | Action |
|---|---|
| `em_face --camera N [--camera-name NAME]` | the camera by name, and when it is missing — the N-th (from 0) |
| `em_face --list` | a list of cameras (none is opened) |
| `em_face --image file.png` | one picture, one line — a test without a camera |

Output lines: `F face yaw pitch roll tx ty eyeL eyeR mouth gazeX gazeY noseX` (head angles, eyes, mouth, gaze),
`S fps camera` (once per second), `E message` (a problem, then the end).

In the game: head up / down / sideways = arrow keys, open mouth = stop, eyes closed for 3 s = reset, shifting the
head rotates the directions; sensitivity in degrees; a face indicator in the match.

---

## 4. hands/em_hands.py — hand tracking

Controlling by hand gestures from a camera. This program "owns" the camera, so it also sends the face line. [O] (U-567, U-568, U-704)

| Feature | Value |
|---|---|
| Requirements | Python with the packages: `pip install mediapipe opencv-python` |
| Models | MediaPipe (Apache 2.0 license): `hand_models/hand_landmarker.task`, `face_landmarker.task` |
| When it runs | the game starts it only when hand control is on |
| Privacy | prints only numbers, never an image |

Commands:

| Command | Action |
|---|---|
| `python3 hands/em_hands.py --camera 0 [--camera-name NAME] [--face 1] [--models FOLDER]` | working with a camera |
| `--image FILE` / `--video FILE` | a picture / a video instead of a camera (tests) |
| `--replay FILE` | recorded points (JSON) instead of a camera — **does not need MediaPipe** |
| `--list` | a list of cameras |

Output lines: `K …` (one hand: 21 points in the image and in meters), `F …` (the face as in `em_face`), `S fps camera`,
`E message` (codes: 2 missing Python package, 3 models, 4 / 6 camera).

Modes in the game:

| Mode | Action |
|---|---|
| Fingers = keys | bending a finger = a key (left hand Q W E R T, right hand A D F G B; flat hands: level up / items 1–5) |
| Gestures | pinch, fist, palm, pointing, thumb up / down, swipes, both fists, joined hands → actions you can configure |
| Only bending moves | experimental; levels rise automatically |

---

## 5. em_view3d — 3D viewer and checker

The game's bare 3D engine: the terrain of the default map, structures, trees and N animated champions. It also serves as **quality control
of models** made by Blender. The tool was added by the AI assistant [AI] when moving to real 3D, which the author
asked for [O] (U-667). Code: `debug/manual/view3d.cpp`.

![em_view3d — a crowd of champions](../../img/33-view3d-crowd.png)

*24 animated champion models on grass by the seashore; a line of text gives the mode, MSAA, the hour and the triangle count.*

### 5.1 Options

| Option | Meaning |
|---|---|
| `--units N` / `--trees N` | number of champions / trees |
| `--quality 0..3` | quality (0 low … 3 ultra) |
| `--cam 0..4` | the starting camera |
| `--size WxH` | the window size, e.g. `1600x900` |
| `--hour H` | the hour in the sky |
| `--fog` | a fog of war test |
| `--at X,Y` / `--zoom Z` | the centre of the crowd (cells) / zoom |
| `--frames N` | N frames, the average frame time, end |
| `--shot file.png` | a screenshot after `--frames` (default 90) |
| `--pack FOLDER` | a pack with models (default `resourcepacks/default`) |
| `--check` | checks every `models3d/*.glb` (without a window); exit code 1 on an error |
| `--lineup [--only a,b] [--turn ST] [--anim NAME] [--pose F]` | all models in rows |
| `--fx`, `--fx-record F --minutes M`, `--fx-replay F` | a showcase of ability effects / recording / replaying |
| `--auto-looks` | all autoattack looks |

### 5.2 Keys

| Key | Action |
|---|---|
| `1` … `5` | camera: classic, rotating map, behind the back, first person, free (WASD, right button = look around, Space / C = up / down) |
| `Q` / `E` | rotation |
| wheel | zoom |
| `T` | an hour later |
| `F` | fog of war test |
| `M` | MSAA (edge smoothing) |
| click | choosing a unit |
| `Esc` | exit |

### 5.3 What `--check` verifies

Triangles, bones, texture, dimensions, animations. It is an error when: the texture is not a PNG or is not a single one, the model is not in meters,
lies below the origin, is shifted from the centre, the rest pose ≠ the bind pose, there is no `idle` animation,
`idle` or `walk` does not loop, the body "falls apart".

![em_view3d — effects showcase](../../img/34-view3d-fx-showcase.png)

*The effects showcase (`--fx`): a grid of all elements (ice, fire, water, earth, air, lightning …) in various kinds.*

![em_view3d — a night lake](../../img/35-view3d-night-lake.png)

*The first-person camera (mode 3) at 20:00: a dark lake, trees and a tower on the far shore.*

---

## 6. Resource packs step by step

A resource pack replaces graphics, models and sounds. **The first pack that has the file wins.** [B: Minecraft]
The full description (in English): [../../making-a-pack.md](../../making-a-pack.md).

The order in which files are searched:

1. my packs, in my order (Options → Graphics or step 3 of the *Game loadout* tab in the lobby),
2. lobby packs (chosen by the lobby owner; those missing on my side are skipped),
3. the game version's pack (`versions/<name>/pack/`) and the pack the version points to (`resource_pack = …`),
4. the map's pack (`resourcepacks/map_<map id>/`),
5. `default`.

**Step by step:**

1. **Create a folder** `resourcepacks/my_pack/`.
2. **Add `pack.txt`:**

   ```
   name = My pack
   description = Autumn grass colors
   kind = textures
   author = Science club
   ```

   (`kind`: full, textures, models, sounds, music, skins, map, sample, champions.)
3. **Put the files under the same paths as in `resourcepacks/default/`:**

   | Folder | What |
   |---|---|
   | `champions/<id>/base/` | the champion's `icon.png`, `splash.png` |
   | `champions/<id>/skins/<skin>/` | the skin's icon, image, sounds |
   | `models3d/<id>.glb` | 3D models (`<champion>__<skin>.glb` = a skin, `<id>_lod.glb` = the far-away version) |
   | `textures/` | the ground: one image per surface |
   | `icons/skills/`, `icons/items/`, `icons/stats/` | icons |
   | `screens/` | menu, loading, victory, defeat |
   | `sounds/…`, `music/` | sounds and music (`menu.wav`, `match.wav`) |
   | `emotes/<name>/emote.png` | the look of official emotes |
   | `data/` | rule and number lines (they work when the pack is a lobby pack) |
   | `champions_data/<id>.champ` | champions that the pack **carries** |

4. **Variants (optional):** numbered files `<file>_01`, `<file>_02`; the key `variant.<id> = 02, 01, base` chooses the variant.
5. **Index (optional):** `python3 tools/pack_index.py resourcepacks/my_pack` creates `manifest.json`.
   Run it **after every change** (an old index = the pack is searched on disk).
6. **Check:** `python3 tools/pack_index.py resourcepacks/my_pack --check`.
7. **Enable:** Options → Graphics or in the lobby: step 3 of the *Game loadout* tab.
8. **Where a file comes from:** the *Where each file comes from* button or
   `python3 tools/pack_index.py --sources my_pack --map foggy_swamp`.

A note on sounds: the code loads **WAV** files. The document making-a-pack.md also mentions `.ogg`, but no OGG
decoder was found in the code — use WAV.

---

## 7. Own emotes step by step

[O] (U-414)

1. **Create a folder** `custom_emotes/<name>/` (example: `custom_emotes/example_wave/`).
2. **Add an image** `emote.png` — a PNG, at most **256 × 256 pixels** and **96 KB**.
3. **Optionally add a sound** `sound.wav` — at most **256 KB** (played for about 4 s).
4. **Start the game.** The first 4 folders (alphabetically A–Z) appear in the emote wheel (`Ctrl` + dragging with the right
   mouse button) after the 6 official emotes.
5. **Other players** will see / hear them only when:
   1. the server allows own emotes (`allow_own_emotes=1`),
   2. they have enabled it in the options: Options → Game → *Show other players' own emotes*.

Emotes are sent when you confirm the champion. Official emotes are changed with a resource pack:
`resourcepacks/<pack>/emotes/<name>/emote.png` + `sounds/emote_<name>.wav`.

---

## 8. Own game version (versions/) step by step

A game version changes **numbers and rules** without touching the official game. The Item, Unit and Loadout makers use game versions. [O] (U-95)

1. **Create a folder** `versions/my-version/` (allowed: letters, digits, `-`, `_`).
2. **Create `version.txt`:**

   ```
   description = My version: faster minions and cheaper items
   base = official-0.1
   ```

3. **Add the changes** — one line per change:

   | Prefix | Example |
   |---|---|
   | `champion.` | `champion.Ember Monk.hp = 570` |
   | `skill.` | `skill.Fire Bolt.cooldown_ms = 6000` |
   | `item.` / `setup.` / `unit.` / `aspect.` | (see the makers) |
   | `rule.` | `rule.crit_damage = 190` |
   | `allow.` | `allow.dota = 1` |
   | `map.<id>.` / `map.*.` | `map.foggy_swamp.day_night = 0` |
   | `resource_pack = …` | the resource pack of this version |

4. **Patches (optional)** — a block in `version.txt` or a file `versions/<name>/patches/<patch>.txt`:

   ```
   [patch Swamp altars]
   when.map = foggy_swamp
   when.mode = twin_altars
   champion.Ember Monk.hp = -5%
   ```

5. **The version's graphics (optional)** — the folder `versions/<name>/pack/` (e.g. item icons).
6. **Check:** `./build/dump_content --check-version my-version`. **Any error rejects the whole version** (the official numbers stay).
7. **Use:** choose the version in the game menu or with the *Use it in the game* button in a maker; on a server `version=my-version`
   in `server.cfg` or `--version my-version`.
8. **Players** joining the server get the version files; the game saves them as "Server vN DATA".

Ready-made examples in `versions/`: `balance-test`, `lol-mod`, `patch-test`, `dota-6.88`, `dota-7.07`, `dota-7.23`, `dota-7.33`,
`smite-season-4`, `smite-year-12`. The order of the levels is described in: [../../game-setup.md](../../game-setup.md).

---

## 9. main_maker — what it is (and what it is not)

The program **`em_main_maker` does not exist** — it is neither in `build/` nor in the build description (`CMakeLists.txt`).

| Fact | Details |
|---|---|
| File | `src/apps/main_maker.cpp` (18 lines) |
| Role | the **shared starting point** of all five makers |
| How it works | the same file is compiled 5 times with a different constant `EM_MAKER`: 1 champions, 2 maps, 3 items, 4 loadouts, 5 units |
| Build result | five programs: `em_champion_maker`, `em_map_maker`, `em_item_maker`, `em_loadout_maker`, `em_unit_maker` |

That is why `build/` contains five makers (plus `em_face`, `em_voice`, `em_server`), and the absence of a "main maker" is
intentional, not a build error.

---

## 10. Helper scripts and programs (tools/)

### 10.1 C++ programs (`tools/*.cpp`, built by CMake)

| Program | Purpose |
|---|---|
| `sim_run [minutes] [seed] [--profile] [--hash N]` | a bot match without a window: the result every minute and the winner; `--profile` = times of parts of the simulation; `--hash` = a determinism check |
| `fuzz_templates` | builds random champions from `@` templates and checks that the game does not break |
| `dump_content` | a table of all content; `--check-champ <file>`, `--check-version <name>`, `--check-aspects`, `--interactions`, `--stat-systems`, `--audit`, `--check-icons` |
| `make_default_pack` | temporary icons, images and sounds in `resourcepacks/default` |
| `map_preview out.ppm` | an image of the default map, 1 pixel = 1 cell |
| `sky_timeline` | a table of day, night, the moon and sky events |
| `em_view3d` | see [section 5](#5-em_view3d--3d-viewer-and-checker) |

### 10.2 Python scripts (`tools/`, `tools/art/`, `tools/items/`)

| Script | Purpose |
|---|---|
| `tools/build_shaders.py` | GLSL shaders → SPIR-V → C++ headers |
| `tools/pack_index.py` | the pack index (`manifest.json`), `--readme`, `--check`, `--sources` |
| `tools/lang_fill.py` / `tools/lang_proof.py` | drafts of missing Polish lines / proofreading `lang/pl.txt` with a local language model (Ollama) |
| `debug/automated/skill_audit.py` | looks for abilities whose numbers contradict the description |
| `tools/make_icons.py` | installer icons |
| `tools/make_bundle.sh` | an installation folder / USB stick from the current version |
| `tools/items/dota_items.py` | generates Dota 2-style items as the game's own items |
| `tools/art/gen_art.py`, `hq_art.py`, `views_art.py`, `mob_art.py`, `gen_custom.py` | graphics from a local ComfyUI (icons, images, textures, character views) |
| `tools/art/install_art.py` | copies graphics to `resourcepacks/default` in the game's sizes |
| `tools/art/art_models.py` + `art_model_blender.py` | **image → a 3D model with a skeleton** (Blender without a window) |
| `tools/art/model_from_file.py` | the Champion maker button: an image or a 3D file → a `.glb` model |
| `tools/art/make_models.py`, `world_models.py`, `mode_models.py`, `spirit_models.py`, `skin_models.py` | models: simple units, structures and plants, mode objects, fountain spirits, skins |
| `tools/art/glb_export.py` | the only Blender exporter used by all model scripts |
| `tools/art/make_sounds.py`, `pl_voices.py`, `fl_*.py` | sounds and narrator voices (EN / PL), sounds from FL Studio |
| `tools/art/stat_icons.py`, `item_icons_lol.py`, `smite_item_icons.py`, `place_textures.py` | icons and textures generated by code |
| `hands/em_hands.py` | see [section 4](#4-handsem_handspy--hand-tracking) |

The graphics and sound tools use local AI programs on the author's computer (ComfyUI, Blender, Ollama,
Piper, Chatterbox, faster-whisper) — "nothing leaves this computer". The rule: never ComfyUI and a local language model
at the same time (12 GB of graphics card memory).

---

## 11. Tools built into the game

These are not separate programs — you open them from the game.

| Tool | Where | What it does |
|---|---|---|
| Loadout editor | Menu → *Loadout setups* | saved loadouts: keystone, tree, shards, runes, masteries, aspects, Q / F / G, a shopping plan (≤ 12 steps), skill order |
| Collection | Menu → the *Collection* column | items and own builds, loadouts, the champion encyclopedia ("Champions (all numbers)"), custom champions |
| Interactions | Menu → *Interactions* | every rule of the game systems |
| Training tool | in training | `-` / `+` size of the last ability (`Ctrl` = hitbox), `Ctrl+Shift+R` reset, `Ctrl+Shift+S` save to a custom champion, `Ctrl+Shift+D` developer view |
| Director | `F9` in replays, preview and training | camera, time, camera sequences; `F10` recording a video through ffmpeg |
| The *Game loadout* tab | in every lobby | ready-made combinations: version, map, packs, mode, systems; "where each file comes from" |

![The champion encyclopedia in the game](../../img/38-champion-list.png)

*"Champions - every number": a list of champions and the full text of every ability of the champion Ember Monk with ranks, damage
formulas and cooldowns. A good place to check a champion made in the Champion maker.*
