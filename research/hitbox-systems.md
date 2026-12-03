# Hitbox and turn-rate systems of the other MOBAs [U-712] [U-715]

What the game's League-like, Dota-like and Smite-like hitbox systems (`hitbox.system`) and turn-rate systems (`turn.system`) are made
from. Code: `src/game/mobs/hitbox_systems.hpp` (the sizes), `World::apply_hitbox_system` / `body_class` / `move_shape` / `target_gap`
(world.cpp), `World::turn_towards` / `face_min` (movement.cpp), the Dota-like turn rates in `champions/stat_systems.*` (`dota.turn_rate`).
Our map is League's scale (16 384 units across, melee range 125, ranged ~550), so League's and Dota's numbers are used as they are.
Lines marked **~** are our estimates, not published numbers.

## Sources

- L1 https://wiki.leagueoflegends.com/en-us/Unit_size (Gameplay radius redirects here)
- L2 https://wiki.leagueoflegends.com/en-us/Range
- L3 https://wiki.leagueoflegends.com/en-us/Unit_collision
- L4 https://wiki.leagueoflegends.com/en-us/Unit_selection
- L5 https://wiki.leagueoflegends.com/en-us/Turret
- CD https://raw.communitydragon.org/latest/game/data/characters/ (Riot's game data per unit: `overrideGameplayCollisionRadius` =
  gameplay, `pathfindingCollisionRadius` = pathing, `selectionRadius`)
- D1 https://liquipedia.net/dota2/Unit_Size
- D2 https://liquipedia.net/dota2/Attack_Range
- D3 https://liquipedia.net/dota2/Cast_Range
- D4 https://liquipedia.net/dota2/Turn_Rate
- D5 npc_units.txt / heroes: https://github.com/SteamTracking/GameTracking-Dota2/blob/master/game/dota/pak01_dir/scripts/npc/npc_units.txt
- D6 http://blog.dota2.com/2015/03/various-pathfinding-fixes/ (the 11.5° facing tolerance)
- S1 https://smite.fandom.com/wiki/Attack_and_Defense
- S2 https://smite.fandom.com/wiki/Movement_penalty
- S3 https://smite.fandom.com/wiki/SMITE_Version_4.18.4332
- S4 https://wiki.smite2.com/w/Apollo
- S5 https://wiki.smite2.com/w/SMITE_2_Closed_Alpha_1

## League of Legends → League-like

Three radii (L1, L3, L4): the **gameplay radius** is the hitbox (skillshots, edge range); the **pathing radius** is for walking ("a
unit's center cannot intersect with another unit's pathing radius, unless one of them is ghosted"); the **selection radius** is only
for the mouse (we pick by the picture, [U-616]). Our system: hit circle = gameplay radius, walking circle = pathing radius.

| Unit | Gameplay | Pathing | Ours (hit / walk) |
|---|---|---|---|
| Champion (most; Ahri, Jinx, Zed; target dummies) | 65 | 35 (30–50) | 65 / 35 |
| Big champion (Alistar, Braum, Sejuani, Cho'Gath base) | 80 | 50 | 80 / 50 (our broad and beast bodies) |
| (small: Annie, Teemo, Amumu) | 55 | | — (no tier for our slim bodies: most champions are slim) |
| Melee / caster minion | 48 | 35.7 | 48 / 36 |
| Siege / super minion | 65 | 55.7 / 55.5 | 65 / 56 |
| Small camp (small wolf, raptor, krug) | 50 | — | 50 / ~30 |
| Medium (Greater Murk Wolf 80, Crimson Raptor 75, Gromp 120 / 40) | 75–120 | 40 | 80 / ~40 |
| Great (Blue Sentinel 131 / 30, Red Brambleback 120 / 60) | 120–131 | 30–60 | 125 / 45 |
| Epic (Drakes, Elder) | 125 | 1 | 125 / ~60 |
| Boss (Baron Nashor) | 105 | 0 | 105 / ~60 |
| Turret | 88.4 (L5, CD) | 125 | 88 / 125 |
| Inhibitor | not published | 213.75 | ~214 / 214 |
| Nexus | not published | 304 | ~304 / 304 |

Exceptions (L1, not used: our champions are our own): Ivern 70, Warwick 74.75, Malphite 82.4 … 108, Zac 56 … 108, Cho'Gath up to 172.
Drakes' and Baron's pathing radius of 1 / 0 would let units walk inside them in our engine (the pit holds Baron in League): ~60.

**Ranges (L2):** "basic attacks always use edge range" (range + both gameplay radii) → ours: autoattacks edge to edge, as always.
"Unit-targeted spells are generally centred" → League-like: a targeted skill's range is centre to centre (`World::target_gap`).
"Direction-targeted skillshots generally use center to edge range" → as ours: a skillshot flies its range from the caster's centre and
hits what its shape touches. Auras: centred (as ours).

**Size (L1, L2):** size modifiers change the gameplay radius; the attack range stat does not change. Ours: in League-like a champion's
circle grows and shrinks with its size changes (items, effects: the model-size stat beyond the champion's own); the [U-629] size rules
(champions × 3 …) do not apply (the radii are already at the map's scale).

**Turning:** no turn-rate field in the champion data (CD); facing changes "immediately on move command" (https://wiki.leagueoflegends.com/en-us/Kalista);
turn rates exist only inside some abilities (Aurelion Sol W 180°/s). League-like: units face at once.

## Dota 2 → Dota-like

**Collision size** (hull) "cannot be passed through by other units" and blocks paths; **bound radius** is for attack range, unit-target
cast range and area reach (D1). Phased units ignore collision. Our system: hit circle = bound radius, walking circle = collision size.

| Unit | Collision | Bound | Ours (hit / walk) |
|---|---|---|---|
| Hero (122 of them), every neutral creep, Roshan | 27 | 24 | 24 / 27 |
| Small heroes (Meepo, Lycan …), ranged creeps, wards | 18 | 8 | ranged minion 8 / 18 |
| Melee creep (also super and mega) | 36 | 16 | 16 / 36 |
| Siege creep | 40 | 16 | 16 / 40 |
| Tower, fountain | 144 | 144 | 144 / 144 |
| Barracks | 160 | 144 | inhibitor 144 / 160 |
| Ancient (Radiant; Dire 389.96 / 373.96) | 314.73 | 298.73 | nexus 299 / 315 (both sides) |

**Ranges (D2, D3, D5):** attack range + attacker's bound radius + target's bound radius = edge to edge (as ours). "AttackRangeBuffer
250 — extra range … without canceling": Dota-like keeps a started swing up to 250 beyond the range. Cast range: D1 says + the target's
bound radius, D3 says edge to edge (+ 250 for unit targets): we keep edge to edge. **Units collide** (heroes, creeps; lane creeps walk
into a blocker): ours already body-block ([U-367]); the walking circles are Dota's hulls.

**Turn rate (D4, D5, D6):** radians per 0.03 s. 180° takes (1/30)·π / T: 0.5 → 0.21 s, 0.6 → 0.175 s, 0.9 → 0.116 s. Heroes: 0.6 the base
(~87 heroes: Sven, Axe, Lina), 0.7 (19: Pudge, Sniper), 0.8 (9: Mars, Windranger), 0.9 (13: Shadow Fiend, Earthshaker, Faceless Void),
1.0 (Kez). Lane creeps 0.5, most neutrals 0.9, Roshan and towers 1.0. A unit acts (walks, attacks, casts) once it faces within 11.5°
(D6). Some casts ignore turning (Torrent, Sticky Napalm …): ours = a skill's `turns_caster` off ([U-184]).
Dota-like: champions 0.6 by default (`dota.turn_rate = 0.7` in a .champ; built-in: Wind Nomad 0.9, Avatar Kyren 0.8, Mist Dancer 0.8,
Storm Daughter / Frost Hunter / Chi Blocker 0.7), minions 0.5, monsters 0.9, bosses 1.0; walking, autoattacks and casts wait for 11.5°.
In our stat's unit (100 = one turn a second): 0.6 → 286, 0.9 → 429, ours 400 (Elemental-Moba: 4 turns a second, acts within 60°).

## Smite → Smite-like

**No hitbox sizes are published** (searched smite.fandom.com, wiki.smite2.com): neither a radius nor a shape for gods, minions, jungle
camps, Gold Fury, Fire Giant, Titan, Phoenix or towers. What the sources say: some gods' basic attacks "had a larger hitbox than
intended" (S3); a Hi-Rez developer (https://hirezajax.tumblr.com/post/165343727888/ — read only as a search snippet, the page did not
load): skins never change a god's "collision area (hit box)", ranged gods "have the same width (radius) basics"; in Smite 2 "you are prevented from moving further into a character's collision" (S5) — gods collide. Basic attacks are
skillshots (S1); Smite 2: ranged basic 8.8 m long, projectile radius 0.48 m; melee 1.92 m (S4).

Our estimate: 8.8 m ≈ our 550 units → ~62.5 units a metre. One circle for hits and walking, **one size for every god** (no tiers are
documented): god ~45 (~0.7 m), melee / archer minion ~28, brute / champion minion ~56, small camp ~40, medium ~50, great ~75, epic
(Gold Fury) ~150, boss (Fire Giant) ~175, tower ~110, phoenix ~150, titan ~160. Sizes never change ("skins keep the hitbox").
**Turning:** no turn-rate stat; the god faces the camera / aim (S2: backpedal and strafe penalties) → Smite-like: units face at once.

## Elemental-Moba (ours, the default)

The custom bodies of core/hitbox.hpp (3–5 circles moving with the walk) × the size rules ([U-629]). [U-714] made them smaller and
rounder, [U-729] a quarter smaller again, [U-758] champions 88 % and lane minions 94 % of those bodies (`kChampionBodyPct`,
`kMinionBodyPct`, World::size_pct; Elemental-Moba system only; the pictures and the monsters keep their sizes). Reach in game units:

| Body | at 100 %: before → U-714 → U-729 | in the game (× the size rule): … → U-729 → U-758 | width × depth (at 100 %) |
|---|---|---|---|
| Humanoid (champions, most monsters) | 38 → 25 → 19 | champion × 3: 114 → 75 → 57 → 50 (monsters stay 57) | 38 × 35 |
| Slim | 31 → 21 → 16 | champion × 3: 93 → 63 → 48 → 42 | 30 × 30 |
| Broad | 51 → 31 → 24 | champion × 3: 153 → 93 → 72 → 63 | 48 × 41 |
| Minion | 26 → 20 → 16 | lane minion × 2: 52 → 40 → 32 → 30 | 32 × 26 |
| Beast | 106 → 39 → 30 | champion × 3: 318 → 117 → 90 → 79 | 36 × 58 |
| Epic monster (Face Stealer, humanoid at 480 %) | | 182 → 120 → 91 (unchanged) | |
| Tower / Nation Shrine | 75 / 140 (unchanged) | × 2: 150 / 280 | |

Turning: 4 turns a second, acts within 60°.

## Minion pathing [U-724]

Lane minions per system, from the research: League-like ranges 110 / 550 / 300 / 170 (melee / caster / siege / super, the minion pages
of wiki.leagueoflegends.com), Dota-like 100 / 500 / 690 / 100 (npc_units.txt AttackRange), Smite-like ~100 / 450 / 300 / 150 (none
published), ours 40 / 470 / 300 / 50. Fixes (code [U-724]): paths keep clear of every cell a structure touches; a chasing minion walks
to a free place round its target; a blocked minion steps aside for 0.4 s; boxed in, it re-picks the closest target; units slide out of
a structure along its body. Measured (5 v 5 bots, 12 min, seed 7; minions not moving for over 1 s with somewhere to go):

| System | before | after |
|---|---|---|
| Elemental-Moba | 914 minion-s (1.69 %; 638 at turrets; 167 s inside a structure) | 50 (0.11 %; 5 at turrets; 7 s inside) |
| League-like | 9 881 (14.1 %) | 160 (0.30 %) |
| Dota-like | 21 880 (28.3 %) | 200 (0.42 %) |
| Smite-like | 7 073 (11.4 %) | 80 (0.15 %) |

## Pathing for everything [U-758]

**Measure** (`World::measure_stuck`, printed by `sim_run`; play never runs it): a unit that wants to walk (`move_towards` asked this
tick, or a chase that has no way on) but is still within 24 units of where it was over 0.5 s ago is stuck; each such tick counts by who
(champions, lane minions, monsters, others), by what is one step ahead on its way (wall, tree, cliff, structure, units, a minion's
water edge, nothing) and by place (8 × 8 cells). `stuckdump` / `chasebench` / `scen` (the worker's scratch check programs) printed
the stuck units with what blocked them, and the chase times.

**Causes found and fixed** (movement.cpp, combat.cpp, jungle.cpp, minions.cpp):
- A move's last step walked to the clicked point itself even when `path_to` had moved the goal off a place the body cannot stand on:
  bots pushed into their own turret (and into tree clusters) for the rest of the move. Now only when the way ends in the point's cell.
- Monsters walked home in a straight line (one stood against a tree for 7 min) and chased straight into walls: paths now; a camp mate
  standing on the home spot is home enough (two monsters pushed into each other for the rest of the match).
- A second path search one size thinner led bodies into passes they do not fit through (the first search already takes every pass
  the exact circle test fits): gone; no way for the body = the best part of the way.
- Sliding: the axis steps and the ±45° / ±90° tries swapped sides from tick to tick (the unit shook in place against a wall corner);
  now the smallest free turn (22.5° steps to 90°), on the side that worked last.
- Re-path when blocked counted only ticks with no movement at all; a unit sliding to and fro never re-pathed. Now also "no headway"
  (`World::no_headway`: walking but not 16 units on in 0.6 s); minions step aside / drop an unreachable target on it too.

**Moving to attack, like League** (wiki.leagueoflegends.com: Basic_attack — the champion moves until "its attack range meets the
target's gameplay radius", then attacks, and "may finish its movement at a slightly closer distance"; the windup is cancelled when the
target moves too far away; Range — basic attacks use edge range): `World::chase` walks straight at the target while the way to where it
would stand keeps its body clear (re-aimed every tick, nothing searched), else on a path searched again only when the target has left
the path's end by a quarter of the way left (2 cells at least) or the walk gets no headway; never straight into a wall. The attack starts
the moment the edge-to-edge gap is within range; a started swing holds 16 units past the range (Dota-like: 250, its attack range
buffer); between swings a chaser that was walking closes in to 16 units (a quarter of a short range) inside its range, so a walking
target does not take it in and out of range every other tick (walk / stand / walk: the jitter).
