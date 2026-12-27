# OwnGames

Open **Collection → OwnGames**. The **OwnGames** button beside Practice and the selector in the two hosting forms open the same library. **3v3 · Hollow Altars** still starts the standard standalone mode.

1. Choose **+ New game**, enter the game name and choose a mode, map and rules. List resource packs in priority order, separated by commas. Save to create v1.
2. Select **+ New version** to copy the chosen version's rules, patches and version pack. Edit the new entry separately. The arrow buttons cycle between versions. **Make default** decides what opens when no version is specified.
3. Choose **Practice**, **Host a match**, **Host a server** or **Join a server**. The client closes its current session and opens the selected build. To switch back, choose **Elemental MOBA** in the library.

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

## Dedicated server

Use the game and version selectors in the server window, set `own_game=my-game` and `version=v1` in the base server.cfg, or use one of these commands from the game directory.

```sh
./build/elemental_moba --own-games
./build/elemental_moba --game my-game --version v1 --play-game
./build/em_server --nogui --game my-game --version v1
./build/elemental_moba --server --game my-game --version v1
```

Omit `build/` in an installed game. The server uses the saved build's map, mode, systems and packs. Stop a running server before switching. Enabling a private game never adds it to the public distribution. Back up the entire game directory before replacing an installation.
