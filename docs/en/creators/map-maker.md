# Map maker

Part of the Elemental MOBA documentation, version 0.37.776, 28 Nov 2026

[← Makers index](README.md) · [Main documentation](../DOCUMENTATION.md)

> **Status: in active development (test state).** The maker works and writes real `.emap` files. The `custom_maps/` folder
> is empty for now — no custom map has been saved in the repository yet.
> Tags [O] / [B: …] / [AI] — see the [legend](README.md#7-legend-of-idea-origins).

---

## Table of contents

1. [What it is for](#1-what-it-is-for)
2. [How to start](#2-how-to-start)
3. [Screen layout and map view](#3-screen-layout-and-map-view)
4. [Terrain tab](#4-terrain-tab)
5. [Objects tab](#5-objects-tab)
6. [Lanes tab](#6-lanes-tab)
7. [Settings tab](#7-settings-tab)
8. [Check tab](#8-check-tab)
9. [Step by step: a new map](#9-step-by-step-a-new-map)
10. [Step by step: changing an existing map](#10-step-by-step-changing-an-existing-map)
11. [The output `.emap` file](#11-the-output-emap-file)
12. [Limitations](#12-limitations)
13. [Tips](#13-tips)

---

## 1. What it is for

The Map maker creates or changes a map **without writing the file by hand**. Left side: what you edit (tabs).
Right side: the map, always live. [O] (U-518)

| What | Description |
|---|---|
| Result | the file `custom_maps/<id>.emap` |
| Who reads it | the game, training and servers; the server sends the map to players |
| Replacing | a file with the id of a built-in map **replaces** that map on this computer and on the servers you host |
| Code | `src/apps/map_maker.cpp` (1,928 lines), file format: `src/game/match/map_file.cpp` |

A map in the game is a grid of cells (the default map: 512 × 512). Each cell has a surface, height, walkability,
walls, trees, bushes and "fogs" that block sight, sound, abilities and senses.

---

## 2. How to start

| Way | Command / place |
|---|---|
| From the game menu | Menu → *Map maker* |
| As a program | `./build/em_map_maker` |
| With a file | `./build/em_map_maker <file>` |
| On a chosen tab | `--tab N` (0 Terrain, 1 Objects, 2 Lanes, 3 Settings, 4 Check) |

---

## 3. Screen layout and map view

![Map maker — the Terrain tab](../../img/28-map-maker-terrain.png)

*The Terrain tab: tools (brush, rectangle, line, fill), symmetry, the palette (grass, sand, glacier, lava,
tree, bush, rock, walls …) and the whole map with a lane, towers (T1…T3) and base objects on plain grass.*

### 3.1 Toolbar

| Button | What it does |
|---|---|
| *New* | a new map: choose *Three lanes*, *Two lanes* or *One lane* — "empty ground, ready to paint" |
| *Open* | built-in maps and your own files — you can change one and save it as a new map |
| *Save as new* | saves as a new map — never overwrites (the id gets a number, e.g. `my_map_2`) |
| *Overwrite* | overwrites the opened file; for a built-in map — replaces it; a **second click** confirms |
| *Test in practice* | saves and starts training on this map (`elemental_moba --practice-map <id>`) |
| *Undo* | undoes a change (up to 30 steps) |
| *Language* | changes the language |

The *Check* tab shows the number of problems in brackets, e.g. "Check (2)".

### 3.2 Controlling the map view

| Action | How |
|---|---|
| Zoom | mouse wheel |
| Panning | the middle mouse button or `Space` + drag |
| Rotating the view | *Turn left* / *Turn right* (by a quarter turn) |
| Set as default | *Make this view the map's default* — rotates the map data; everyone starts with this view [O] (U-532) |
| Cell grid | the *Cell grid* switch |
| Earth side | dimmed markers show the mirror image (the Earth team's side) |

---

## 4. Terrain tab

### 4.1 What the brush paints (*What it paints*)

| Layer | Values |
|---|---|
| *Ready made* | ready-made sets — see table 4.2 |
| *Ground* | 14 surfaces; changes only the ground, walkability stays |
| *Height* | levels from −2 to 6; **a difference of 2 or more levels is impassable — these are cliffs** |
| *Walking* | Blocked, Walkable, Only flying, Only benders |
| *Wall* | None, Ice wall, Stone wall, Metal wall |
| *Tree* | None, Tree, Burned, Destroyed |
| *Bush* | None, Bush, Burned |
| *Blocks sight / sound / skills / seismic sense / heat sense* | None, Partly, Fully, Like a bush — what blocks sight, sound, abilities, the seismic sense, the heat sense |

### 4.2 Ready-made sets (*Ready made*)

| Set | Description from the code |
|---|---|
| Grass | ordinary ground: walkable, earth can be bent |
| Dry land | dry ground, it can be bent |
| Sand, Stone floor, Stone road, Forest path | sand, stone floor, stone road, forest path |
| Shallow water | walkable; a source of water, earth and mud |
| Mud | a swamp: slows, earth can be bent, half a source of water |
| Deep water | not walkable; swimming is possible only where the game allows it |
| Glacier | unlimited water for waterbenders |
| Lava | burns; lights up the surroundings |
| Wood floor / bridge | wood / a bridge — no earth to bend |
| Metal floor | a metal floor |
| Tree | blocks movement, sight and abilities; fire burns it |
| Bush | hides those standing inside |
| Rock | real rock: blocks, can be smashed, is a source for bending |
| Ice wall, Metal wall | walls (a metal one attracts lightning) |
| Clear objects | removes trees, bushes and walls, leaves the ground |

### 4.3 Tools

| Tool | Action |
|---|---|
| *Brush* | painting by dragging |
| *Rectangle* | a rectangle by dragging |
| *Line* | a line (width = brush size) |
| *Fill* | fills a connected area of the same kind |
| *Scatter* | paints only some of the cells — for forests and bushes |
| *Pick from map* | click a cell: its value becomes the current one |

Brush size: **1–80**; a round brush (*Round brush*) or a square brush (*Square brush*).

### 4.4 Symmetry (12 modes) [O] (U-528)

Everything you paint also appears in the other places of the chosen symmetry.

| Mode | Meaning |
|---|---|
| Off | only where you paint |
| Mirror of the two teams | a point mirror: both teams have the same side |
| Left - right / Top - bottom | vertical / horizontal axis |
| Diagonal, falling / Diagonal, rising | a diagonal axis ↘ / ↗ |
| Four corners | left-right and top-bottom together |
| Both diagonals | both diagonal axes |
| Four turns | the same thing rotated 4 times by 90° |
| All eight | all axes together |
| Free axis | an axis at any angle (*Angle of the axis*) |
| Turning copies | any number of copies around a movable centre (*How many copies*) |

The **Copy this half to the other** button copies the Fire side (the upper left side of the diagonal) to the Earth side.

**Objects always use the two-team mirror** — regardless of the chosen painting symmetry.

---

## 5. Objects tab

Choose an object and click on the map. **Drag** to move; the **right button** removes.
You set the **Fire side** — the Earth side is always its mirror (dimmed markers).
The required objects (base, fountain, Shrine, tier 1 and 2 turrets, inhibitor) cannot be removed — they can only be
dragged (message *"this one is required: drag it instead"*).

| Object | Marker | Description |
|---|---|---|
| Base centre | BASE | the centre of the Fire base (required) |
| Fountain | FTN | the start and respawn of champions; the shop is around it (required) |
| Nation Shrine | NEX | destroying it wins the match (required) |
| Pole, Spirit island | POL, ISL | optional |
| Spirit portal | POR | optional: channeling teleports to the second portal |
| Shrine turret | TUR | turrets by the Shrine — as many as you like |
| Jungle camp | CMP | calm spirits and animals |
| Aggressive camp | AGR | attacks anyone who comes near |
| Buff camp | BUF | the killer gets a buff |
| Dark spirit | DRK | a dark spirit |
| Epic monster | EPC | **one per map, no mirror** |
| Any monster | MON | any monster anywhere; mirrored by default (*Which monster*) |
| Storm | STM | a stormy place: random lightning strikes [O] (U-562) |
| Swamp | SWP | a swamp: slows, a source of mud and water [O] (U-638) |
| Volcano | VOL | a volcano with lava that sometimes erupts |
| Secret shop | SEC | a secret shop with its own items [B: Dota 2] |
| Power / Bounty / Wisdom rune spot | PWR, BNT, WIS | spots for power, bounty and wisdom runes [B: Dota 2] |

---

## 6. Lanes tab

![Map maker — the Lanes tab](../../img/29-map-maker-lanes.png)

*The Lanes tab: lane buttons, Add a lane, Remove this lane, automatic turrets, mirroring to the opposite lane,
the coordinates of points and turrets, and the lane highlighted in yellow.*

A lane leads from the Fire base to the Earth base — minions walk along it.

| Button | What it does |
|---|---|
| *Lane 1, 2, 3 …* | choose a lane |
| *Add a lane* | a new lane |
| A click on the map | a new point at the end of the lane; points and turrets can be dragged; the right button removes |
| **Place turrets automatically** | places turrets (tiers 1–3) and an inhibitor evenly on the Fire half |
| *Add the base turret* | adds a base turret |
| **Mirror to the opposite lane** | the opposite lane becomes a mirror of this one — both teams have the same road |
| *Remove this lane* | removes the lane |

---

## 7. Settings tab

### 7.1 Basic

| Setting | Range / values |
|---|---|
| *Map name*, *Description* | name and description (visible when choosing a map) |
| Map pack | by default `map_<id>` — the game takes these files first when playing on this map |
| *Each team sees its own base at the bottom* | ON: the map rotates for the Earth side; the player can change this in the options [O] (U-174) |
| *Map size (cells)* | 128 / 192 / 256 / 384 / 512 or freely with the slider (64…512); outside the frame deep water is blocked [O] (U-577) |
| *Players per team* | 1–10 |

### 7.2 Minion waves (*Minion waves*)

| Setting | Range |
|---|---|
| *Melee minions* / *Ranged minions* | 0–12 per wave |
| *A siege minion every N waves* | 0–20 (0 = never) |
| *First wave (s)* | 1–600 s |
| *Between waves (s)* | 5–300 s |

### 7.3 Match features (*Match features this map turns on*)

Switches for features that are off by default: buyback, courier, neutral items, scepter, talents,
invisibility, glyph. [B: Dota 2]

### 7.4 Map rules (*Rules on this map*)

**Where the changes go** — three levels (the later one wins: game → this map → game version for every map → game version for this map):

| Level | Saved in |
|---|---|
| *This map* | the `.emap` file |
| *A game version: every map* | lines in `versions/<version>/version.txt` |
| *A game version: this map* | lines `map.<id>.…` in `versions/<version>/version.txt` |

Rule settings:

| Setting | Values |
|---|---|
| Rule values and what is allowed | empty = the game's value; the champion's value and the game version win over the map |
| *Classic recall* | ON: `B` channels for 8 s and teleports to the base [B: LoL]; OFF: a travel companion arrives |
| *Day and night* | OFF: it is always day |
| *Skills hit structures* | OFF: abilities do not hurt turrets, inhibitors and shrines (autoattacks do) |
| Sky events | Solar eclipse, Full moon, Comet, Planetary alignment — each separately ON / OFF |
| *Length of a day (s)* | 30–600 s |
| *Vision range %* | 30–300 % |
| *Vision shape* | Eyes (210°), Circle (all around), Narrow cone (120°) |
| *Elevation system* | Elemental or similar to League / Dota / Smite [B: LoL / Dota 2 / Smite] |
| Runes | how many seconds between power / bounty / wisdom runes (0 = never) [B: Dota 2] |
| Storm, swamps, volcanoes | storm size, how often lightning strikes; how many swamps and volcanoes are used, their radius, how often they erupt |
| Textures | an own texture for each surface (grass, sand, lava …) |

### 7.5 Look and accuracy

| Setting | Meaning |
|---|---|
| *Whole-map picture covers the ground (%)* | 0 = the whole-map picture is not used; 100 = replaces the ground textures; in between — lies on top of them [O] (U-326) |
| *Terrain exactly as painted* | OFF: camps get a clearing, the base gets ponds, epic monsters get fords; ON: exactly what you painted |

---

## 8. Check tab

A playability list. **Click a line to see the place on the map.**

| Color | Meaning |
|---|---|
| (no lines) | *"Everything is fine: this map can be played."* — the map is playable |
| red | will not work |
| yellow | will work, but will not be fair |

Example messages from the code:

| Message | What to do |
|---|---|
| *You cannot walk from one fountain to the other* | connect the bases with a walkable road |
| *The fountain stands on a cell nobody can walk on* | move the fountain |
| *The shrine stands on a blocked cell* | move the Nation Shrine |
| *The terrain is not mirrored: the two sides are not equal* | use *Copy this half to the other* |
| *Something stands outside the playable square of the map* | move the object into the frame |
| *A map needs at least one lane* | add a lane |
| *Lane N: a point cannot be reached on foot* | fix the lane point |
| *Lane N: it needs two turrets and an inhibitor* | *Place turrets automatically* |
| *Lane N: it does not mirror its opposite lane* | *Mirror to the opposite lane* |

---

## 9. Step by step: a new map

**Goal:** your own playable map.

1. **New map** — *New* → choose the number of lanes.
2. **Terrain** — the *Terrain* tab:
   1. turn on the *Mirror of the two teams* symmetry,
   2. paint the ground (*Ready made* → Grass, Sand, Shallow water …),
   3. add heights (*Height*), trees and bushes (*Scatter*).
3. **Objects** — the *Objects* tab: base, fountain, Shrine, camps, an epic monster.
4. **Lanes** — the *Lanes* tab:
   1. draw the lane points,
   2. *Place turrets automatically*,
   3. *Mirror to the opposite lane*.
5. **Settings** — the *Settings* tab: name, size, number of players, waves, rules.
6. **Check** — the *Check* tab, until *"Everything is fine"* appears.
7. **Save** — *Save as new*, give a name.
8. **Test** — *Test in practice*.
9. **Play** — choose the map when playing or hosting. The server will send it to players.

---

## 10. Step by step: changing an existing map

1. *Open* → choose a map ("built in" = built-in, "own file" = your own).
2. Change what is needed.
3. Save:

| Button | Result |
|---|---|
| *Save as new* | a new map next to it (the original stays) |
| *Overwrite* | your own file: overwrites it; **a built-in map**: the file with its id replaces it on this computer and on your servers — deleting the file restores the original |

Small map changes (e.g. turning off the night) can also be done **without a map file** — in a game version, e.g.
`map.foggy_swamp.day_night = 0` in `versions/<version>/version.txt`.

---

## 11. The output `.emap` file

The file `custom_maps/<id>.emap` is **mixed**:

| Part | Format | Contents |
|---|---|---|
| Header | text | `EMAP1`, then settings: one line = a key and values separated by spaces |
| Cells | binary | `cells N`, then pairs of numbers (how many cells, the cell value) — run-length encoding |

Example header lines (the format from `map_file.cpp`):

```
EMAP1
id my_map
name My map
team_size 5
base 40 471
lane 40 450 28 400 ...
camp 110 300
epic 170 170 Lion Turtle
melee 3
cells 123456
```

Other header keys: `desc`, `pack`, `fountain`, `nexus`, `pole`, `portal`, `structs`, `aggro_camp`, `buff_camp`,
`storm`, `swamp`, `volcano`, `secret_shop`, `rune_power / rune_bounty / rune_wisdom`, `spot`, `exact_terrain`,
`turn_for_team`, `ranged`, `siege_every`, `first_ms`, `period_ms`, `features`, `ground_picture`, rule lines, unit
lines (`unit.<Name>.respawn / gold / xp / sight / leash / give_up / aggressive`).

**Do not edit `.emap` in an ordinary text editor** — the binary part is easily damaged. Use the Map maker or the
`map.<id>.…` lines in a game version.

The layout of the default map (coordinates, zones): [../../map-layout.md](../../map-layout.md).

---

## 12. Limitations

| Limitation | Details |
|---|---|
| Size | at most 512 × 512 cells |
| Team symmetry | the Earth side's objects are always a mirror of the Fire side — no asymmetric team setup |
| Epic monster | one, no mirror |
| Whole-map picture | the server **does not send** it — it belongs to the map's resource pack |
| Cells | a binary part — editing only in the maker |

---

## 13. Tips

1. **Turn on symmetry from the start.** A map without symmetry will not pass the check (a yellow "not mirrored" line).
2. **Start from a built-in map** if you only want to change something: *Open* → change → *Save as new*.
3. **Check often.** The *Check* tab shows the number of problems in its name.
4. **Cliffs:** a height difference of 2 or more levels blocks passage — this is how terrain walls are built.
5. **Your own map graphics:** make a pack `resourcepacks/map_<id>/` (e.g. textures, the whole-map picture) —
   see [extra-tools.md](extra-tools.md#6-resource-packs-step-by-step).
