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
| `screens/` | menu, loading, victory, defeat pictures |
| `sounds/fx`, `sounds/ui`, `sounds/world` … | sound effects (`.wav`, `.ogg`) |
| `music/` | `menu.wav`, `match.wav` |
| `data/` | rules and numbers (section 5) |

### pack.txt

```
name = Sample: variants and data
description = Numbered variants and data lines
kind = sample                     # what it is: full, textures, models, sounds, music, skins, map, sample …
author = elemental-moba
loadout = Sample: autumn swamp | official-0.1 | foggy_swamp | sample_variants, autumn_realm | twin_altars | 1 | 0 | the Twin Altars with this pack
```

The old two-line `pack.txt` (the name, then the description) still works.

## 3. The manifest (tools/pack_index.py)

```
python3 tools/pack_index.py resourcepacks/my_pack            # writes my_pack/manifest.json
python3 tools/pack_index.py resourcepacks/my_pack --readme   # … and README.txt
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

Each `loadout = …` line of `pack.txt` (copied into the manifest) adds an entry to the lobby's **Game loadout** tab, right after
Elemental-Moba and the 3v3 preset. Its fields: name | version | map | packs | mode | systems | features | description (an empty
`packs` = this pack).

## 7. Checking a pack

1. `python3 tools/pack_index.py resourcepacks/my_pack --readme`, then `--check` (0 problems).
2. Start a practice, open the lobby's Game loadout tab: the pack's entry is there; pick it; step 3 lists the packs in order;
   "Active values" shows the pack's lines at the level Version and its patches at the level Patch.
3. Only your own work goes into a pack: no files taken from other games.
