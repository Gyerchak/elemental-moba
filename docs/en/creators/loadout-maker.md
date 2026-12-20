# Loadout maker

Part of the Elemental MOBA documentation, version 0.37.776, 28 Nov 2026

[← Makers index](README.md) · [Main documentation](../DOCUMENTATION.md)

> **Status: in active development (test state).** The maker works and writes game version lines. There is no *Undo* button.
> Tags [O] / [B: …] / [AI] — see the [legend](README.md#7-legend-of-idea-origins).

---

## Table of contents

1. [What it is for](#1-what-it-is-for)
2. [How to start](#2-how-to-start)
3. [Screen layout](#3-screen-layout)
4. [Loadout element fields](#4-loadout-element-fields)
5. [Step by step: a new element](#5-step-by-step-a-new-element)
6. [The output file and manual editing](#6-the-output-file-and-manual-editing)
7. [Where the player chooses this](#7-where-the-player-chooses-this)
8. [Limitations and tips](#8-limitations-and-tips)

---

## 1. What it is for

The maker sets **what players can choose in their loadouts** before the match. [O] (U-535, U-483)

| Kind (tab) | Key in the file | Origin |
|---|---|---|
| *Keystones* | `keystone` | [B: LoL] |
| *Trees* | `tree` | [B: LoL] |
| *Tree nodes* | `node` | [B: LoL] |
| *Shards* | `shard` | [B: LoL] |
| *Classic runes* (marks, seals, glyphs) | `rune` | [B: LoL, old runes] |
| *Quintessences* | `quint` | [B: LoL, old runes] |
| *Masteries* | `mastery` | [B: LoL, old masteries] |

| What | Description |
|---|---|
| Result | lines `setup.<kind>.<name>.<key> = value` in `versions/<version>/version.txt` |
| Code | `src/apps/loadout_maker.cpp` (379 lines) |

---

## 2. How to start

| Way | Command / place |
|---|---|
| From the game menu | Menu → *Loadout maker* |
| As a program | `./build/em_loadout_maker` |

---

## 3. Screen layout

![Loadout maker — keystones](../../img/32-loadout-maker.png)

*The Keystones page: kind tabs, a list of keystones (Elemental Surge, Stoneheart, Tailwind, Fuel the Fire, Chi Rush)
and editing of the chosen keystone.*

| Part | Contents |
|---|---|
| Toolbar | *Game version* (choose or *New version*), *Save*, *Use it in the game*, *Language* |
| Tabs | 7 kinds (the table in section 1) |
| Left side | a list of elements + **Add a new one** |
| Right side | the fields of the chosen element |

---

## 4. Loadout element fields

| Field | Key | Meaning |
|---|---|---|
| *Name* + *Rename* | `name` | the name (renaming) |
| *What it does (text)* + *Set* | `desc` | the description visible to the player |
| *Theme* (trees only) | `theme` | the tree's theme (the same text field; for trees it saves the theme) |
| *Stat it gives* | `stat` | which stat it gives (a new element starts with `elemental_power`) |
| *How much* | `value` | how much (0–500) |
| *A percentage of that stat* | `pct` | ON = a percentage of the stat instead of a fixed value |
| *Ranks* | `max_rank` | number of ranks 1–9 (masteries) |
| *Where does it go* | `place` | the place in the table (e.g. the rune's place: Marks, Seals, Glyphs) |
| *Remove it* | `removed` | withdraws the element |

---

## 5. Step by step: a new element

1. **Game version** — *Game version* → choose a version or *New version*.
2. **Kind** — click a tab, e.g. *Keystones*.
3. **New** — *Add a new one*, choose the place (*Where does it go*), type a name.
4. **Effect** — *Stat it gives* and *How much* (or a percentage).
5. **Description** — *What it does (text)*, so the player knows what they are choosing.
6. **Save** — *Save*.
7. **Play** — *Use it in the game*.

Changing an existing element: choose it in the list, change the fields, *Save*.

---

## 6. The output file and manual editing

Real lines from `versions/balance-test/version.txt`:

```
setup.mastery.Sparks.value = +20%
setup.shard.+6 attack.value = 8
setup.shard.+6 attack.name = +8 attack
```

| Element | Meaning |
|---|---|
| `setup.mastery.Sparks.value = +20%` | the "Sparks" mastery gives 20 % more than officially |
| `setup.shard.+6 attack.value = 8` | the "+6 attack" shard now gives 8 attack… |
| `setup.shard.+6 attack.name = +8 attack` | …and is named that way |

Numbers can be written the same way as in champion files: `8`, `+20%`, `*1.5`.
Checking without the game: `./build/dump_content --check-version <version-name>`.

---

## 7. Where the player chooses this

In the game: Menu → *Loadout setups* (the loadout editor) and the loadout overlay in champion select.

![The loadout editor in the game](../../img/37-loadout-setups.png)

*The "Setups" editor in the game, the Runes tab: a list of ready loadouts, choosing marks / seals / glyphs, quintessences
and the "Gives in total" summary.*

---

## 8. Limitations and tips

| Limitation | Details |
|---|---|
| Stats only | *"A new keystone gives a stat (its own rule needs code)"* — a new element gives only a stat; a special keystone behavior needs C++ code |
| Reach of changes | only in this game version |
| No *Undo* | fix by hand or use *Remove it* |

Tips:

1. **Describe the element in words** (*What it does*) — the player does not see the keys, only the description.
2. **First change an existing element**, then add new ones — it is easier to judge balance.
3. **The `balance-test` version** is a good model for learning the syntax.
