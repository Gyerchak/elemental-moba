# Seasons, versions and selectable patches

Open **OwnGames** and choose **Elemental MOBA** or an installed game. The upper arrows select a season. The lower arrows select a version or patch in that season. The selected folder ID appears at the bottom. Choose **Practice**, **Host a match**, **Host a server** or **Join a server**.

1. Select the version you want to build on. You can start from an edited version or another patch.
2. Choose **+ New patch**, enter a patch name and season, and save. For an OwnGame, change only the match settings you want to override. **Edit patch** lets you change its name and season later without changing its ID. Use **Edit version** to move an existing version to a season.
3. For balance changes, choose the new folder ID in the item, loadout or unit maker, or edit its `version.txt`. A main-game patch starts with metadata only. Practice and hosting use the same selected ID.
4. Choose **+ New version** for an independent copy. A copy of a patch freezes its ancestors in nested `inherited/` folders. Later edits to the source no longer flow into the copy.

The main menu's **Game version** list groups builds by season. Its **+ New patch** shortcut uses the current selection. The official build is read-only. In **Game Creators**, choose an existing OwnGame and a base version, enable **Patch**, select sets, then choose **Create patch**. Items, loadouts and unit edits go into the child. Champion sets add a pack to the child's pack list. Maps remain shared by that game. Choose **New game** to start a separate game from a main-game version and selected sets.

## File format

Each build has a unique folder ID within its game. For Elemental MOBA the root is `versions/`. For a custom game it is `versions/own_games/<game>/versions/`. Use the same ID with `--version` and add `--game <game>` for custom games.

The sample [balance-1-1](../versions/balance-1-1/version.txt) changes one setting from [balance-test](../versions/balance-test/version.txt).

```text
base = balance-test
season = 1
patch = 1.1
skill.Fire Bolt.cooldown_ms = 5500
```

This lowers Fire Bolt's cooldown from 6 to 5.5 seconds and keeps all other settings. Choose the parent again to play the previous balance. To make another patch that includes this change, use `base = balance-1-1` in a new folder.

- Put metadata before conditional blocks. A missing `base` means `official-0.1`. A missing `season` inherits the nearest parent's season, with season 1 as the fallback. Omit `patch` for a version. The optional `title` names a main-game version. The folder ID stays stable when a label changes.
- A live parent must be a sibling within the same game. Missing parents, cycles, directory traversal, linked version folders and chains over 32 folders are refused. Selectors omit invalid chains.
- The loader reads parent versions first and the selected version last. Later assignments override earlier values at the same priority. Relative changes apply in sequence. Map-specific settings retain their priority over global settings. Existing `[patch …]` blocks and sorted `patches/*.txt` files remain conditional match rules. Matching blocks run in parent-to-child order above mode and server rules. See [Game setup](game-setup.md).
- OwnGames read `game.cfg` and then each `match.cfg` in order. A patch can contain just `name=October` and `features=19`. The editor omits fields equal to the current inherited values. Language keys in `lang/<code>.txt` override earlier keys. A missing asset in the child's `pack/` falls back to its parents.

## Lobby and replays

In an unlocked main-game lobby, the owner can change **Season** and **1 Version**. The server validates the chosen ID against its own installed builds. OwnGames keep their selected build for the session. Switch in the library before hosting or joining.

Content IDs include the entire chain. Public downloads contain frozen ancestors and use the existing file type and size limits. An OwnGame requires matching local installations. Replays capture the combined parsed rules at match start, including conditional blocks and pack data.

## Verification

Run the `check_own_games` test executable in an empty scratch directory. The fixture creates a synthetic game, patches an edited version, moves it to another season, composes a creator set on top, checks replay text and parent hashes, and checks public copy isolation and invalid parent rejection. It does not need installed games.
