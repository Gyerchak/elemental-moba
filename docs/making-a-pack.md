# Making a resource pack

[U-698] — code: `src/client/resources.*` (finding files), `src/game/packs.*` (manifests, pack data, variants, pack game
loadouts), `tools/pack_index.py` (the indexer). Example: `resourcepacks/sample_variants/` (made only from the game's own
models, textures and sounds). See also [game-setup.md](game-setup.md) for where packs sit among the five steps.

## 1. The order: the first pack wins

The game looks for every file in this order and takes the first it finds:

1. **my packs**, in my order (Options → Graphics, or the lobby's step 3: a click adds / removes one);
2. **the lobby's packs** (the lobby owner's choice; the ones I do not have are skipped);
3. the **version's own pack** (`versions/<name>/pack/`) and the pack it links (`resource_pack = …`);
4. the **map's pack** (`resourcepacks/map_<map id>/`);
5. **default** (`resourcepacks/default/`).

Anything a pack does not have comes from the next one. Nothing has to be complete.

Local sound effects and music can use WAV or Ogg Vorbis. For each requested variant the game checks packs in the
order above and tries WAV first within a pack. A higher-priority Ogg therefore overrides a lower-priority WAV.
Use mono or stereo Vorbis. Network emotes still use WAV. For working examples, see the four stereo loops in
[`map_crescent_hollow`](../resourcepacks/map_crescent_hollow/sounds/ambience).

## 2. What goes where

The same paths as `resourcepacks/default/` (every pack has a `README.txt` listing them; `tools/pack_index.py <pack> --readme`
writes it):

| Folder | What |
|---|---|
| `champions/<id>/base/` | `icon.png`, `splash.png` of a champion without a skin (`<id>`: the name in lower case, `_` for spaces) |
| `champions/<id>/skins/<skin>/` | `icon.png`, `splash.png`, `sounds/*.wav` of a skin |
| `models3d/<id>.glb` | 3D models (`<champion>__<skin>.glb` a skin's, `<id>_lod.glb` far away) — docs/RENDER3D.md |
| `textures/` | the ground: one picture per surface (grass, sand, lava, bush …) |
| `icons/skills/`, `icons/items/`, `icons/stats/` … | icons (`"Fire Lord's Mantle"` → `fire_lords_mantle.png`) |
| `screens/` | menu, stage, loading, victory and defeat pictures |
| `cursors/` | [U-727] the mouse cursor: `<look>_<px>.png` (normal, attack, ally, aim, unavailable; 32, 48, 64, 96 px), `click_0` … `click_3.png` (a click's spark), `cursors.txt` (each look's hotspot: `<look> <x> <y>` as fractions of the picture) |
| `sounds/fx`, `sounds/ui`, `sounds/world` … | sound effects (PCM WAV) |
| `music/` | `menu.wav`, `match.wav` loop with a one-second overlap. `victory.wav` and `defeat.wav` play once. |
| `sounds/ambience/` | `leaves.wav`, `stream.wav`, `highland.wav`, `dusk.wav` crossfade near terrain boundaries. |
| `sounds/world/` | `step_<earth, stone, water, wood or snow>_<0, 1 or 2>.wav` for the local player. |
| `data/` | rules and numbers (section 5) |
| `champions_data/<id>.champ` | [U-719] champions the pack CARRIES (section 6b) |

### pack.txt

```
name = Sample: variants and data
description = Numbered variants and data lines
kind = sample                     # what it is: full, textures, models, sounds, music, skins, map, sample …
lobby = on                        # [U-768] every new lobby starts with this pack on (the owner can still take it off)
author = elemental-moba
loadout = Sample: autumn swamp | official-0.1 | foggy_swamp | sample_variants, autumn_realm | twin_altars | 1 | 0 | the Twin Altars with this pack
```

The old two-line `pack.txt` (the name, then the description) still works.

## 3. The manifest (tools/pack_index.py)

```
python3 tools/pack_index.py resourcepacks/my_pack            # writes my_pack/manifest.json
python3 tools/pack_index.py resourcepacks/my_pack --readme   # … and README.txt (it keeps the pack's own notes: everything from the
                                                             # line "---- the pack's own notes (kept by tools/pack_index.py --readme) ----")
python3 tools/pack_index.py resourcepacks/my_pack --check    # missing files, other sizes, other content, files not listed
python3 tools/pack_index.py --sources my_pack,autumn_realm --map foggy_swamp --kind model   # which pack each file comes from
```

`manifest.json` lists every asset: `id` (the path without the extension), `kind` (model, texture, icon, picture, sound, music,
font, data, text), `path`, `size`, `hash` (BLAKE2b, 8 bytes), and its numbered `variants`; then the `data` files and the pack's
`loadouts`. The game finds the pack's files through it (no disk search) and **checks it when it reads it**: a listed file that
is missing or has another size, or a file that is not listed, means the manifest is old — the game then searches that pack on
the disk and says so in its log. A pack without a manifest is always searched on the disk. **Run the tool after every change.**

## 4. Model variants

Put numbered variants next to an asset: `models3d/wall_ice_01.glb`, `textures/grass_01.png`, `textures/grass_02.png`,
`sounds/ui/buy_01.wav` (two or three digits; the base may be in another pack). The game key `variant.<id>` says which to use,
in order; `base` is the file itself:

```
variant.grass = 01, base                 # the id's file name alone …
variant.models3d/wall_ice = 02, 01, base # … or the whole id
```

It is a setting like any other, so the priority of [game-setup.md](game-setup.md) picks it: a version (`version.txt`, a pack's
data), a map file, a mode preset, the server's rules, a patch. A patch can tie it to the systems:

```
[patch Dota-like look]
when.systems = dota
variant.grass = 02, 01, base
```

## 5. Data in a pack

Numbered rule files such as `data/rules_01.json` and `data/rules_02.json` both load. Number suffixes select
alternatives only for media. A JSON variant list such as `"variant.models3d/altar": [2, "01", "base"]`
tries `altar_02.glb`, then `altar_01.glb`, then `altar.glb`. Use a string to keep a three-digit suffix like `"003"`.

`data/*.txt` holds any lines of a `version.txt` (rules, allow lists, item numbers, units, mode numbers such as the altars'
`capture.*` or a boss's `boss.*`, the objectives' `epic.*`, variants, game keys, `[patch …]` blocks). `data/*.json` holds the same:

```json
{
 "lines": {"map.foggy_swamp.capture.reward_gold": "100"},
 "patches": [
  {"name": "Faster altars", "desc": "the altars are taken faster",
   "when": {"map": "foggy_swamp", "mode": "twin_altars", "systems": "league", "champion": ""},
   "lines": ["capture.ms = 7000", "loadout.parts = runes, quints, masteries"]}
 ]
}
```

(`"lines"` may also be a list of `"key = value"` texts.) A pack's data count **only while it is one of the lobby's packs**: the
server reads its own files and sends the text to every player, so everybody plays by the same numbers. The lines join the level
**Version**, after the version's own lines (the first pack's lines come last: the first pack wins); its patches are patches like
the version's. A line the game refuses drops all of the packs' data, and the lobby says why.

## 6. A pack's own game loadout

Each `loadout = …` line in `pack.txt` adds a preset after **Elemental-Moba** and the two **3v3** entries.
The indexer copies all nine fields to the manifest. The last two are optional. An empty packs field selects this pack.

```text
loadout = name | version | map | packs | mode | systems | features | description | parts
loadout = Moon watch | official-0.1 | crescent_hollow | | hollow_altars | 1 | 0 | Evening games | turret league_s9
```

See [game setup](game-setup.md) for the part overrides and [Hollow Altars](hollow-altars.md) for the mode IDs.

## 6b. Champions a pack carries [U-719]

A pack can bring whole champions: own-champion files ([champion-file.md](champion-file.md)) in `champions_data/<id>.champ`, with
their pictures, models and sounds in the usual folders of the same pack (`champions/<id>/base/`, `models3d/<id>.glb`,
`sounds/champions/<id>/`, `icons/skills/`). Example: `resourcepacks/avatar_legends/` (the Avatar Legends pack).
[U-734] Saved skills (`skills_data/<name>.skill`, the champion maker's format: [champion-file.md](champion-file.md) §0b) may be named by
its champions (`w = Spark Bolt`); the server sends those champions with the skill's lines written out.

- They play **only while the pack is one of the lobby's packs** (the lobby's step 3, or the server's `packs = …`). With the pack off
  nothing of them is there: the roster, the numbers and every match are exactly as without the pack.
- The **server** reads them from its own `resourcepacks/<pack>/champions_data/` (the first pack's first, each pack's files by
  name), puts them after the own champions (`custom_champions/`; an own champion or an earlier pack's of the same name wins) and
  sends them to every player who joins, the same way as the own champions (players save them in `custom_champions/_server/`).
  A player without the pack plays them with the default look.
- The lobby owner switches a pack on or off: its champions join or leave at once; the players get the new list, and a pick of a
  champion that left is taken back.
- The pack's `data/` lines count with them (section 5): a pack whose champions need a mechanic of a section switches it on there
  (`allow.style = 1` …).
- Check one: `./build/dump_content --check-champ resourcepacks/<pack>/champions_data/<id>.champ`. Bots with them:
  `EM_PACKS=<pack> ./build/sim_run <minutes> <seed>` (`EM_PACK_FIRST=k`: start at the k-th champion). A practice match:
  `EM_PACKS=<pack> ./build/elemental_moba --autotest … --champ <n>` (the pack's champions come after the built-in ones and the own
  champions that are switched on).
- `tools/pack_index.py` lists them in the manifest (kind `champion`, key `champions`) and counts them in the README.

## 7. Checking a pack

1. `python3 tools/pack_index.py resourcepacks/my_pack --readme`, then `--check` (0 problems).
2. Start a practice, open the lobby's Game loadout tab: the pack's entry is there; pick it; step 3 lists the packs in order;
   "Active values" shows the pack's lines at the level Version and its patches at the level Patch.
3. Only your own work goes into a pack: no files taken from other games.

## Champion search terms

An optional file named champions/search.txt gives players additional ways to find a champion. Put one champion on each line. Use its folder name on the left and a list of searchable phrases on the right, as shown below.

    ember_guard = Ash Captain | Strażnik Popiołu

The first active pack with a matching folder key wins. The collection, draft, loadout and build lists search these phrases alongside the name, role, element and the names of the passive and W through Y. Matching ignores case and Polish accents. Search terms have no effect on which champions can enter a match. Regenerate the pack manifest after editing this file.
