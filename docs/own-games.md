# OwnGames

Open **Collection → OwnGames**. The **OwnGames** button beside Practice and the selector in the two hosting forms open the same library. **3v3 · Hollow Altars** still starts the standard standalone mode.

1. Choose **+ New game**, enter the game name and choose a mode, map and rules. List resource packs in priority order, separated by commas. Save to create v1.
2. Select **+ New version** to copy the chosen version's rules, patches and version pack. Edit the new entry separately. The arrow buttons cycle between versions. **Make default** decides what opens when no version is specified.
3. Choose **Practice**, **Host a match**, **Host a server** or **Join a server**. The client closes its current session and opens the selected build. To switch back, choose **Elemental MOBA** in the library.

## Combine creator sets

1. In the champion, map, item, loadout or unit maker, choose **Create set**, select saved entries and give the set a name. The game stores the set under `custom_makers/sets/`.
2. Open **Game Creators**, select sets, and enter a name for the result. Choose **Create game** or select an existing game and choose **Create version**. A new version keeps the previous version available.
3. If two sets supply different definitions for the same entry, choose which one to keep. After changing sets on disk, use **Refresh**.

**Create else** lists the supported file types, examples and an **Open folder** button for each location.

## Game files

The library is in `versions/own_games/` under the game directory. Each game is a separate folder. Its name on disk is the ID used on the command line. The selected game has its own settings, maps, custom champions, replays and server files. Shared assets such as fonts can come from the base installation.

| Relative path inside a game | Contents |
|---|---|
| `game.cfg` | Name, description, default_version, map, preset, systems and packs |
| `versions/v1/version.txt` | Balancing rules in the existing game version format |
| `versions/v1/match.cfg` | Name and overrides for this version, including optional features and parts |
| `versions/v1/pack/` and `versions/v1/patches/` | Version assets and conditional changes |
| `resourcepacks/my_pack/` | Game assets and champion definitions in `champions_data/` |
| `custom_maps/` | Maps exported from the map maker |
| `lang/` | Optional language overrides |
| `versions/v1/lang/` | Overrides for this version, including item names |
| `old.txt` | One older champion ID per line for games that opt in with `editions=1` |

The game menu does not import content from remote servers automatically. Install the same game and version on both computers. Compare the gameplay data if the server refuses a mismatch. The network still sends the normal match data to players in the lobby. Keep private games on trusted servers.

## Pack presentation and match rules

Create `fx/style.txt` inside the pack. Choose one spell style from `drawn`, `soft` and `animated`. The two additional flags below are independent and optional.

```text
animated
ground_altars
painted_minions
```

- `animated` plays the ability's texture frames on its shape. It suppresses particle emitters. Set the picture, frames and playback in the [champion definition](champion-file.md).
- `ground_altars` leaves the middle of the altar open. The floor ring and HUD show capture progress and time remaining. The server still tracks ownership, vision and buffs. The hidden pedestal has no selection box or health bar.
- `painted_minions` preserves the colours baked into lane minion models. Status effects can still change their appearance.

### Audio

Store character sounds in `sounds/champions/<id>/`. The client checks `attack` at release and can use a short `attack_voice` when the weapon recording is missing. An impact checks `hit_tower`, `hit_stone`, `hit_metal`, `hit_wood` or `hit_flesh` as appropriate, then `hit_auto`. Cast files are named after the key, such as `cast_q.ogg`. Standard effects remain available when a clip is missing. Keep duplicate projectile sounds short and avoid including windup and impact in both files.

### Match rules

In the game version, `shop.allow` accepts a comma-separated list of item names. The same catalogue applies to player and bot purchases. The capture rules include `capture.radius` in world units, `capture.ms`, `capture.unlock_ms`, `capture.seal_ms` and `capture.interrupt_ms` in milliseconds. Use `capture.damage_interrupt` to pause a contributor on damage, and `capture.no_stealth` to exclude hidden champions. Presentation flags never change those rules.

## Dedicated server

Use the game and version selectors in the server window, set `own_game=my-game` and `version=v1` in the base server.cfg, or use one of these commands from the game directory.

```sh
./build/elemental_moba --own-games
./build/elemental_moba --game my-game --version v1 --play-game
./build/em_server --nogui --game my-game --version v1
./build/elemental_moba --server --game my-game --version v1
```

Omit `build/` in an installed game. The server uses the saved build's map, mode, systems and packs. Stop a running server before switching. Enabling a private game never adds it to the public distribution. Back up the entire game directory before replacing an installation.
