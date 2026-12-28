# Entering a game: version → map → resource packs → game mode → rules

[U-698] [U-700] [U-701] — code: `src/game/match/pipeline.hpp` (the levels, game keys, patches, the trace, game loadouts),
`src/game/versions.cpp` (version files and patches), `src/game/match/game_rules.cpp` (rule values, allow lists),
`src/game/match/maps.cpp` (`cur_rules`), `src/game/champions/stat_systems.hpp` (champion stats per system, see
[stat-systems.md](stat-systems.md)).

Every lobby — the practice tool, games with bots, custom games, servers — picks **in this order**. The lobby opens on its
**Game loadout** tab, which shows the five steps; the owner changes them, everybody else sees them. The server is the
authority: it keeps the choice and sends it in every lobby message.

| Step | What it is | What it holds |
|---|---|---|
| 1 Version | `versions/<name>/` (`official-0.1` = the game as built) | the game's numbers (champions, skills, items, loadout tables, units), what exists (allow lists, mods), the version keys below, its **patches** |
| 2 Map | a built-in map or `custom_maps/<id>.emap` | terrain, lanes, minion waves, camps, monsters and their behaviour (unit lines), the map's base settings |
| 3 Resource packs | `resourcepacks/<pack>/`, in order — the first that has a file wins | pictures, models, sounds, music; a pack's `data/` may add version lines (level Version) |
| 4 Game mode | a mode preset (`src/game/match/modes.cpp`) | rule lines and the objects it places; what loadouts may use |
| 5 Rules | the server's rules | the lobby's systems (rule set), the switched mode blocks, the features, the server's own rule lines |

## The priority (lowest first — a higher level wins over every lower one)

1. **Game** — the built-in defaults, and the defaults for the sections that are on (game keys).
2. **Map** — the map's base settings (map file / map maker Settings). A champion's own rule values (`.champ` `rule.<key>`) sit just above the map.
3. **Version** — its changes for every map, then for this map (`map.<id>.<key>`), then for one champion (`rule.<champion>.<key>`);
   the lobby's packs' data (`data/*.txt`, `data/*.json` of a pack: [making-a-pack.md](making-a-pack.md)) come after the version's own lines.
4. **Game mode** — the mode preset's lines.
5. **Rules** — the lobby's systems, the mode blocks the owner switched, the server's own lines (`server.cfg`: `rules = …`).
6. **Patches** — the version's patches whose case holds (on this map, in this mode, with these systems, for this champion).

The same order holds for the rule values (crit damage …), the allow lists (sections, stats, mechanics), every map setting,
the mode numbers, the unit lines and the game keys. The lobby's **Active values** list (and the check program below) shows
every value with the level it came from and what it overrode.

Number lines of a version (`champion.`, `skill.`, `item.`, `setup.`, `aspect.`) change the game's tables; a patch's number
lines change them only while its case holds (the tables are built again when the map, the mode or the systems change).

## File formats

### versions/&lt;name&gt;/version.txt

```
description = Pipeline test
base = official-0.1
rule.crit_damage = 190                  # a rule value, every map
allow.league = 1                        # an allow line, every map
map.*.vision_pct = 110                  # a map setting for every map ([U-698] the id "*")
map.foggy_swamp.day_night = 0           # … for one map
hud.stats = attack, defence, haste      # a game key (below), every map; map.<id>.hud.stats = … for one map
champion.Jeong Jeong.hp = 560           # numbers (as before)
unit.Platypus Bear.gold = 150           # a monster / minion line: over the map's own unit lines
unit.Platypus Bear.same_source = Never  # [U-739] how effects stack on it (champion-file.md §3d)
stack.Stun = Refresh Strongest          # [U-739] the stacking table of one effect, every map (not in a patch)

[patch Swamp altars]                    # a PATCH: until the next [patch …] or the end of the file
desc = Twin Altars on the Foggy Swamp: old runes and masteries only, Jeong Jeong weaker there
when.map = foggy_swamp                  # map ids          (empty = any)
when.mode = twin_altars                 # mode preset ids
when.systems = league                   # core / league / dota / smite: the lobby's systems
when.champion = Jeong Jeong             # names: then only rule.<key> lines, game keys and that champion's own number lines
loadout.parts = runes, quints, masteries
champion.Jeong Jeong.hp = -5%
rule.crit_damage = 160
unit.Swamp Monster.leash = 130          # inside a patch: a setting of the level Patch
```

A patch can also be a file `versions/<name>/patches/<patch>.txt` with the same lines (its name is the file's name unless
it says `name = …`). Inside a patch a map setting is written alone (`day_night = 0`), the map goes in `when.map`. Any
mistake refuses the whole version with the line and the reason (the official numbers stay). Example: `versions/patch-test/`.

### Game keys (any level: version, map file, mode preset, the server's rules, a patch)

| Key | Value | Default (by the sections on) |
|---|---|---|
| `loadout.parts` | `keystone, tree, shards, runes, quints, masteries, aspects` (or `all`, `none`). The mode key `pick.loadout <0…31>` (bits: 1 keystone, 2 tree, 4 shards, 8 classic runes + quints, 16 masteries; the aspects stay) is only another way to write this key: it sets `loadout.parts`, so a mode preset and this key are one setting and the levels decide which wins | all |
| `champions` | left to right: `all`, a name, `-`a name (the old words `builtin` and `own` mean `all`: no champion is built in) | `all` |
| `hud.stats` | stats in order (the first six always, the rest with C) | ours: attack, elemental power, defences …; League-like: ability power instead of elemental power; Dota-like: strength / agility / intelligence; + every section's own |
| `tooltip.stats` | `elemental_power, attack, bonus_attack, ability_power, health` | the first three and health; ability power where League / Smite are on |
| `stats.system` | `auto`, `core`, `league`, `dota`, `smite` | `auto` = the lobby's systems |
| `hitbox.system` | ONE of `auto`, `core`, `league`, `dota`, `smite`: the units' hitboxes ([U-712]; `core` = our own body shapes, the others circles: [research/hitbox-systems.md](../research/hitbox-systems.md)) | `auto` = by the rule set (League-like → league …, else core) |
| `turn.system` | ONE of `auto`, `core`, `league`, `dota`, `smite`: how units turn ([U-715]; league / smite at once, dota Dota's rates and 11.5°) | `auto` = by the rule set |
| `hitbox.collision` | `on` or `off`: the Elemental-Moba hitboxes' collision box ([U-761]; on: only a box of `collision_size` % of the hitbox — 50 by default, a .champ key / the unit key `collision` — blocks units, walls, trees and structures, hits use the whole hitbox; the circle systems keep their own walking circles) | `on` |
| `variant.<id>` | numbered variants of an asset in order: `02, 01, base` ([making-a-pack.md](making-a-pack.md)) | none: the file itself |
| `talents` | [U-732] the rule sets with the talent tree on: `core`, `league`, `dota`, `smite` (a list), or `all`, `none` | `dota` |

In the map maker, open **More rules, key by key** → **Game keys** → **Systems with the talent tree on**.
Toggle each system separately. Turning all four off saves `none`. **Unset** removes the override so the
other rules can supply the setting.

[U-732] **Talents** (the Dota-like talent tree, champion-file.md §7a). The game key `talents` says in which picked rule sets
the tree is on at the start; the lobby owner can still switch it per match (Lobby → Features → Talents, it names the
systems), and `allow.talents = 0` at any level forbids it in every system. Its rules (`rule.<key>`, any level, also per
champion `rule.<champion>.<key>`):

| Rule | Default | Meaning |
|---|---|---|
| `talent.level` | 10 | the first tier opens at this level |
| `talent.step` | 5 | levels between two tiers (10 / 15 / 20 / 25) |
| `talent.points` | 1 | skill points a talent costs (0 = free) |
| `talent.late_level` | 27 | from this level the other talent of a tier too, one more each level (0 = never) |

The Dota versions: `dota-6.88` has `talents = none` (no talents before Dota 7.00), `dota-7.07` has
`rule.talent.late_level = 0` (max level 25 then; the late talents came with level 30 in 7.23). Check:
`./build/dump_content --check-version <name>` prints the rule sets with talents and the four levels.

[U-765] **Autoattacks.** The windup (the hit leaves and the attack clip's strike lands at its end; the recovery is the rest)
and how far a started autoattack still lands when its target walks out of range. Rule values (`rule.<key>`, any level, also
per champion `rule.<champion>.<key>`; a champion's own `autos.windup_pct` wins over the windup rules):

| Rule | Default | Meaning |
|---|---|---|
| `attack.windup_melee_pct` | 20 | a melee champion's windup, % of the attack time |
| `attack.windup_ranged_pct` | 15 | a ranged champion's windup, % of the attack time |
| `attack.swing_hold` | 16 | core and League-like: units out of range a started autoattack still lands (10000 = always) |
| `dota.swing_hold` | 250 | Dota-like (hitbox system dota): the same (Dota's attack range buffer) |
| `smite_swing_hold` | 16 | Smite-like (hitbox system smite): the same |

Other units (minions, monsters, turrets) keep a 30 % windup. A move order during the windup cancels the attack at no cost
(the player's own Options can make it wait for the hit instead).

### Setup parts [U-742, U-810]

The lobby owner can open **Game loadout → Match settings → 6 Setup parts**. Scroll down to **Autoattacks**
and use the arrows to select **No range limit**. This applies to the current match and can be saved with a preset.
An attacker still needs to get into range to start each swing. Once a swing starts, moving beyond the original
range cannot by itself cancel the hit or projectile. A stop order, loss of sight during windup, a new target
or a disabling effect can still interrupt the attack.

`auto` keeps the active rules. An explicit `rule.<key>` value takes priority over a setup part.
The history of the six era selectors is in `work/20261109-2130-worktrees/research/setup-history.md`.

| Part key | Versions (`auto` = as before) |
|---|---|
| `turret` | `elemental`, `league_2026`, `league_2025`, `league_s14`, `league_s9`, `league_s6`, `league_s3`, `dota_7.42`, `dota_7.20`, `dota_7.07`, `dota_6.88`, `smite_s11`, `smite2` |
| `fountain` | `elemental`, `league_2026`, `league_2024`, `league_2015`, `league_2009`, `dota_7.42`, `dota_7.25`, `dota_7.23`, `dota_6.88`, `smite_s11`, `smite2` |
| `nexus` | `elemental`, `league_2026`, `dota_7.42`, `dota_7.14`, `smite_s11`, `smite2` |
| `homeguard` | `elemental`, `league_2026`, `league_2025`, `league_2023`, `league_2016`, `league_2014`, `league_2012` |
| `spawns` | `elemental`, `league_2026`, `league_2022`, `league_2017`, `league_2016`, `league_2015`, `league_2013`, `league_2011`, `dota_7.42`, `dota_7.00`, `dota_6.88`, `smite_s11`, `smite2` |
| `minions` | `elemental`, `league_2026`, `league_2025`, `league_2019`, `league_2015`, `league_2011`, `dota_7.42`, `dota_7.05`, `smite_s11`, `smite2` |
| `attack_distance` | `auto`, `unlimited` (sets all three `swing_hold` defaults to 10000) |

As a game key: `turret league_s9` (a version file, a map file, a mode preset, the server's rules, a patch). The lobby owner's
picks are one line, `turret league_s9; fountain dota_7.42`, kept in `server.cfg` as `parts = …` and in a game loadout as
its last field.

### Map file (custom_maps/&lt;id&gt;.emap) — new lines

```
unit.Melee_Minion.hp 120        # a unit line ('_' for the spaces of the name: the map file splits at the first space)
unit.Platypus_Bear.aggressive 0
unit.Swamp_Monster.respawn 80   # behaviour keys: respawn gold xp sight leash give_up (% of its own), aggressive (0 / 1)
unit.Swamp_Monster.max_stacks 3 # [U-739] stacking keys: same_source other_source max_stacks source_is values
hud.stats attack,defence        # any game key
```

### The server's rules (server.cfg)

```
rules = rule.crit_damage 200; allow.denies 0; champions all, -Aang
packs = autumn_realm            # the lobby's resource packs (players who have them use them after their own); none set = the packs
                                # whose pack.txt says "lobby = on" (Avatar Legends); "none" = no packs [U-768]
lobby_versions = 1              # the lobby owner may switch the game version (players without it download it)
parts = turret league_s9; spawns league_2015   # [U-742] the lobby's setup parts (the owner changes them)
```

[U-735] Shared development data (lobby → *Shared data*: send my makers' files, download the missing ones, full sync with a
backup in `sync_backup/<date>_<time>/`) is off by default. In `server.cfg` (one `key=value` a line, no spaces):

```
dev_share=1
dev_share_file_kb=16000
dev_share_upload_mb=64
dev_share_total_mb=1024
```

The biggest file (KB, at most 16000), one upload or download (MB), the whole collection (MB). The collection is
`server_data/shared_dev/<kind>/` with `index.txt` (who sent each file); nothing is taken while a match runs.
Files named in the player's own `dev_share_private.txt` (the game folder, one file name per line, `#` = a comment) are never
sent, moved or replaced by any of the three buttons, and a dedicated server on that PC never offers them to its players.

[U-765] The last-hit marker (a mark on a minion or monster the player's next autoattack kills, from the real damage after its
defences) is off by default: `last_hit_marker=1` in `server.cfg` (or the host's toggle) lets players switch it on in their own
Options (Game → Autoattacks; also off by default). While the server has it off nobody sees it. A practice game of your own on this PC
always allows it (your own setting decides).

### Game loadouts (settings.cfg, the player's own)

```
game_loadout = My swamp | patch-test | foggy_swamp | autumn_realm | twin_altars | 1 | 0 | my evening games | turret dota_7.42
#              name     | version    | map         | packs        | mode        | systems | features | description      | setup parts
```

Version, map and mode may list several ids with `/`: the first that exists is used. An empty map takes the mode's map.
The list starts with **Elemental-Moba**, **3v3: two lanes** and **3v3: early altars**. Entries from installed packs follow,
then **League-like**, **Dota-like**, **Smite-like**, the remaining modes and the player's saved presets.
**Play → 3v3 · Hollow Altars** opens champion selection directly. Use **Game loadout** to [switch altar rules](hollow-altars.md).

## Checking it

`work/…/core-config-scratch/chk-core-config/trace <version> <map> <mode> <systems> [champion] [--all]` (env `RULES=` the
server's lines) prints every value with its level and what it overrode, the game keys, units and champion numbers.

## Migration

- Old versions, maps and settings load as before; new keys are optional.
- **Changed order:** a mode preset now wins over the version's map changes (before: the version won), and the lobby's systems
  (rule set) now sit in the level Rules over the map, the version and the mode (before: the lowest). A version that must win
  over a mode writes a patch.
- `rule.<champion>.<key>` of a version is still the version's most specific line, now under the mode, the rules and patches.
