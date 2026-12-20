# Unit maker

Part of the Elemental MOBA documentation, version 0.37.776, 28 Nov 2026

[← Makers index](README.md) · [Main documentation](../DOCUMENTATION.md)

> **Status: in active development (test state).** The maker works and writes game version lines. There is no *Undo* button.
> Tags [O] / [B: …] / [AI] — see the [legend](README.md#7-legend-of-idea-origins).

---

## Table of contents

1. [What it is for](#1-what-it-is-for)
2. [How to start](#2-how-to-start)
3. [Screen layout](#3-screen-layout)
4. [Unit fields](#4-unit-fields)
5. [Step by step: changing a unit](#5-step-by-step-changing-a-unit)
6. [The output file and manual editing](#6-the-output-file-and-manual-editing)
7. [Limitations and tips](#7-limitations-and-tips)

---

## 1. What it is for

> *"Minions, structures and monsters set like champions: their numbers, their body and skills they cast by themselves.
> They are bots that use the game's mechanics."* [O] (U-546)

| What | Description |
|---|---|
| Units | minions, structures (turrets, inhibitors, the Nation Shrine), monsters (camps, epic monsters) |
| Result | lines `unit.<Name>.<key> = value` in `versions/<version>/version.txt` |
| Code | `src/apps/unit_maker.cpp` (291 lines) |

---

## 2. How to start

| Way | Command / place |
|---|---|
| From the game menu | Menu → *Unit maker* |
| As a program | `./build/em_unit_maker` |

---

## 3. Screen layout

![Unit maker](../../img/31-unit-maker.png)

*A list of minions, turrets, the Nation Shrine, spirits, bandits, dragons and so on; "Ranged Minion" is open, with percentage sliders,
a hitbox and slots for abilities.*

| Part | Contents |
|---|---|
| Toolbar | *Game version* (choose or *New version*), *Save*, *Use it in the game*, *Language* — as in the Item maker |
| Left side | a list of units; an asterisk `*` = changed in this version |
| Right side | the fields of the chosen unit |

---

## 4. Unit fields

### 4.1 Numbers (a percentage of the usual value)

All numbers are a **percentage of the unit's usual numbers** (100 % = unchanged). Slider range: **10–500 %**.

| Field | Key in the file |
|---|---|
| *Health %* | `hp` |
| *Attack %* | `attack` |
| *Defence %* | `defence` |
| *Elemental defence %* | `elemental_defence` |
| *Move speed %* | `move_speed` |
| *Attack speed %* | `attack_speed` |
| *Attack range %* | `attack_range` |
| *Model and hitbox size %* | `size` |

### 4.2 Body hitbox

*Hitbox of the body*: Usual, Humanoid, Slim, Broad, Beast — key `body`.

The *Hitbox system now* line shows what kind of circle this unit is in a hitbox system similar to League / Dota / Smite.
The body and size set above count only in the Elemental-Moba system. [B: LoL / Dota 2 / Smite]

### 4.3 Abilities cast by itself

*Skills it casts by itself* — **up to 3** abilities (keys `skill1`, `skill2`, `skill3`). You can choose from the champions'
abilities (W E R T Y), Q options and F / G abilities — no passives.

> *"It casts what is ready at the nearest enemy it can reach, without paying for it. A monster casts only at who it fights."*

### 4.4 Returning to the original

*Back to the usual* — removes all changes to this unit from the version.

---

## 5. Step by step: changing a unit

1. **Game version** — *Game version* → choose a version or *New version*.
2. **Unit** — click it in the list on the left.
3. **Numbers** — set the percentages (e.g. *Health %* = 150).
4. **Body** — optionally *Hitbox of the body*.
5. **Abilities** — optionally choose up to 3 abilities.
6. **Save** — *Save*.
7. **Play** — *Use it in the game*.

---

## 6. The output file and manual editing

An example (illustrative) in `versions/<version>/version.txt`:

```
description = Stronger minions
base = official-0.1
unit.Ranged Minion.hp = 150
unit.Ranged Minion.attack_range = 120
unit.Ranged Minion.body = Slim
unit.Ranged Minion.skill1 = Fire Bolt
```

**Unit behavior** (not in the maker, only by hand): a game version and a map file can have the lines
`unit.<Name>.respawn / gold / xp / sight / leash / give_up / aggressive`. The version wins over the map, key by key. [O] (U-698)
An example from `versions/patch-test/version.txt`:

```
unit.Platypus Bear.gold = 150
map.foggy_swamp.unit.Swamp Monster.respawn = 80
```

Checking without the game: `./build/dump_content --check-version <version-name>`.

---

## 7. Limitations and tips

| Limitation | Details |
|---|---|
| Percentages only | the numbers are a percentage of an existing unit — you do not create a new unit from scratch |
| Abilities | at most 3 |
| Behavior | simple casting logic; no custom artificial intelligence |
| No *Undo* | use *Back to the usual* |

Tips:

1. **Change in small steps** (e.g. 110–130 %) and test in training.
2. **Size also changes the hitbox** — a larger unit is easier to hit with abilities.
3. **Abilities from champions** also work on units — a good way to make harder camps in a science club.
