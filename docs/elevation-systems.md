# Elevation systems (U-696)

A map picks what the height of its ground does: map key `elevation` (`elemental`, `league`, `dota`, `smite`) and, for Dota-like,
`elevation_era` (the uphill misses by patch). The map maker shows both under **Rules on this map**; a game version can change
them per map (`map.<id>.elevation = dota`). Code: `src/core/elevation_rules.hpp` (the table), `VisionMap::cast`
(vision.cpp), `World::ground_height` (world.cpp), `World::uphill_miss` (chances.cpp), the cliff check in `World::step_effects`
(effects.cpp).

**The same in every system** (checked for all three games, see sources): walking (a step of 1 level is walked, 2 or more
levels is a cliff; flying, blinks and dashes that pass terrain go over), the 3D terrain mesh, walls / trees / bushes / clouds,
and the core rule that melee never reaches flying or water-lifted units ([U-191]).

Tags: **[S]** = the source says it; **[own]** = my own reasoning (how the rule is put onto our 512 × 512 grid of levels).

## 1. Elemental-Moba (the default) — the game as it was before U-696

Saved exactly, so the default changes nothing (`sim_run 10 1 --hash 1280`: the same 60 hashes before and after, rule sets 0-3).

| Part | What it does |
|---|---|
| Vision | A ray of sight stops at the first cell higher than the viewer's cell (effective height: raised rocks and dents count). That higher cell itself is seen. Trees, stone / metal walls and Full vision fog stop every ray (the blocker is seen). Flying units see like everyone else. |
| Hits | `ground_height` = level × 40 units. Melee autoattacks reach 40 above the attacker's ground (1 level); ground / melee skills reach 40 above the cast point, other skills 160 (U-216). |
| Projectiles | Cliffs never stop them (only walls, trees, the shop). |
| Misses | None from heights. |

## 2. League-like

| Part | Rule |
|---|---|
| Vision | Heights do nothing. Only impassable terrain (our walls / rocks) and brush block sight. [S1][S2] |
| Hits | Flat: `ground_height` = 0 (no terrain height limit on reach). [own: League has no height in its hit rules] |
| Projectiles | Cliffs do not stop them (in League most skillshots fly over terrain; only listed ones are "blocked by terrain"). [S2] |
| Misses | None. |

League's map has height only as a look: the patch notes mention "elevation change" only for visual bugs (VFX, range
indicators drawn across it). [S3][S4]
Exceptions found (none of them about height): "unobstructed vision" of a few abilities sees through terrain (Aurelion Sol,
Kayn, Skarner, Smolder, Talon, Zeri, Zoe) [S1]; nearsight stops it [S1]; player-made terrain (Anivia, Azir, Jarvan IV, Ornn,
Taliyah, Trundle, Yorick) and the Mountainous Rift add terrain during a match [S2]. Our game already has its own versions of
these (open viewers, walls, pillars), so the League-like system adds nothing for them.

## 3. Dota-like

| Part | Rule |
|---|---|
| Vision | Ground vision cannot see higher elevation at all (from the river nothing past its cliffs or ramps) [S5]. Our grid: a ray stops before the first higher cell, which is not seen. |
| Vision from above | Units on higher ground see the lower ground unobstructed by its trees [S5]: trees block only viewers on their own level and one level above [S5]. Our grid: a tree 2+ levels below the viewer does not stop the ray. |
| Flying vision | Not stopped by trees, higher elevation or vision blockers [S5]. Our grid: units with the Flying status; our painted Full-fog cells count as vision blockers; walls still stop it [own]. |
| Hits | Flat: heights never limit reach [own: Dota has no such rule; melee units hit up cliffs within range]. |
| Projectiles | Cliffs do not stop them [own: Dota projectiles ignore terrain]. |
| Uphill miss | Ranged attacks of a unit on a lower terrain level than its target miss **25 %**, whatever the difference and whether the target is seen or not; never melee; True Strike cancels it; rolled apart from evasion (they stack diminishingly) [S6][S7]. Which levels count is checked where the two units stand when the projectile arrives [S6][S8]. |
| Pathing | Levels joined by stairs (walkable) or cliffs (blocked; only forced movement, blinks, unobstructed movement pass) [S8] — the same as ours. |

The uphill miss chance is **still in the current game** (it was not removed); what changed by patch is how it is rolled.
The sub-option `elevation_era`:

| Key | Patches | Rolled | Random | Flying attackers |
|---|---|---|---|---|
| `dota_era` (default) | follows the map's / version's `rule.dota.era` (0 = now → 7.41) | | | |
| `7.41` | 7.41 → now | on arrival | pseudo-random | miss too ("units with free movement now can miss … uphill") [S9] |
| `7.22e` | 7.22e – 7.40 | on arrival | pseudo-random [S10][S7] | exempt (since 7.06) [S7] |
| `7.06` | 7.06 – 7.22d | on arrival | random | exempt [S7] |
| `6.87` | 6.87 – 7.05 | on arrival (6.87 moved all evasion rolls to the impact) [S7] | random | miss too |
| `classic` | before 6.87 (and DotA on Warcraft III) | when the attack leaves | random | miss too |
| `off` | — | never | | |

Pseudo-random (PRD): the N-th uphill attack since the last miss misses with N × C, C = 0.0847 for 25 % [S11] (our 847 / 10 000,
at most 12 tries).

Not part of elevation, not done here (the Dota section's own vision, U-692): **caster vision** — attacking or casting a
unit-target spell at an enemy within 1800 gives that enemy 150-radius vision around the attacker for 2 s [S5]. It is what
reveals a high-ground attacker in Dota; our League-like attack reveal (Mech::AttackReveal) is the nearest thing we have.

## 4. Smite-like

Smite has **no elevation rule** that the wikis or patch notes describe: searching both wikis for elevation / high ground /
uphill finds nothing about rules [S12][S13]. What it has is 3D geometry: "Geometry — map walls, regions where players
normally can't move through"; "LoS — Line of Sight, the area that a team can see"; dashes stop at walls, leaps go over walls,
teleports go through [S12]. Projectiles are written per ability as "stops on walls" (most) or "passes through walls" [S13];
the map's jungle "islands" got more **height** and length "to block long lines of sight" [S14] — so in Smite the height of
geometry is what hides things, physically; some vision is "granted through line of sight blockers" [S13].

| Part | Rule |
|---|---|
| Vision | Plain 3D line of sight over the height map [own]: eyes 60 units above the ground (flying: +120), a cell is seen when 40 units above it are in sight; the steepest ground so far on a ray hides what is under its line. So a cliff hides the plateau behind its edge from below, and hides the ground right under the cliff from someone standing back on the plateau (both ways). Walls, trees, bushes, clouds as always. |
| Hits | Flat: `ground_height` = 0 [own]. |
| Projectiles | A cliff is geometry: a skill projectile that enters a cell 2+ levels above the cell it comes from stops as at a wall; skills that pass stone walls (and through_walls skills) pass it; going down is free [own, from "stops on walls"]. |
| Misses | None (Smite basic attacks miss only by aim). |

## Sources

- [S1] League of Legends Wiki, Sight: https://leagueoflegends.fandom.com/wiki/Sight
- [S2] League of Legends Wiki, Terrain: https://leagueoflegends.fandom.com/wiki/Terrain
- [S3] League of Legends Wiki, V8.7 patch notes ("on-ground indicator now properly renders over elevation change"): https://leagueoflegends.fandom.com/wiki/V8.7
- [S4] League of Legends Wiki, V7.4 patch notes (range indicators "across elevation change"): https://leagueoflegends.fandom.com/wiki/V7.4
- [S5] Liquipedia Dota 2, Vision (Elevation, Trees, Flying Vision, Caster Vision): https://liquipedia.net/dota2/Vision
- [S6] Liquipedia Dota 2, Evasion (Uphill Miss Chance, True Strike, equations): https://liquipedia.net/dota2/Evasion
- [S7] Liquipedia Dota 2, Evasion/Changelogs (6.87, 7.06, 7.22e): https://liquipedia.net/dota2/Evasion/Changelogs
- [S8] Liquipedia Dota 2, Map (height levels, stairs and cliffs, uphill miss at impact, pathing): https://liquipedia.net/dota2/Map
- [S9] Dota 2 official patch notes 7.41 (2026-03-24): https://www.dota2.com/patches/7.41 — affected: Batrider in Firefly, Dragon Knight's Elder Dragon Form with Scepter, Lina in Flame Cloak, Terrorblade's Reflection
- [S10] Dota 2 official patch notes 7.22e ("Low ground miss and miss debuff chance is now Pseudo Random"): https://www.dota2.com/patches/7.22e
- [S11] Liquipedia Dota 2, Pseudo-random distribution (C for 25 % = 0.084744): https://liquipedia.net/dota2/Pseudo-random_distribution
- [S12] SMITE Wiki, Common Terms (Geometry, LoS, Dash, Leap, Teleport, FoW): https://smite.fandom.com/wiki/Common_Terms
- [S13] SMITE 2 Wiki, god pages ("stops on walls" / "passes through walls", e.g. Susano, Cu Chulainn; Scylla's sentinel "through line of sight blockers"): https://wiki.smite2.com/w/Susano , https://wiki.smite2.com/w/Scylla
- [S14] SMITE 2 Wiki, Open Beta 2 patch notes ("Increased height of some islands to block long lines of sight into other jungle camp areas"; "Added more length to some islands to block long lines of sight through the jungle paths"): https://wiki.smite2.com/w/SMITE_2_Open_Beta_2
