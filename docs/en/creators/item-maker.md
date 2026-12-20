# Item maker

Part of the Elemental MOBA documentation, version 0.37.776, 28 Nov 2026

[← Makers index](README.md) · [Main documentation](../DOCUMENTATION.md)

> **Status: in active development (test state).** The maker works and writes game version lines. There is no *Undo* button.
> Tags [O] / [B: …] / [AI] — see the [legend](README.md#7-legend-of-idea-origins).

---

## Table of contents

1. [What it is for](#1-what-it-is-for)
2. [How to start](#2-how-to-start)
3. [Screen layout](#3-screen-layout)
4. [Item fields](#4-item-fields)
5. [Step by step: a new item](#5-step-by-step-a-new-item)
6. [Step by step: changing a built-in item](#6-step-by-step-changing-a-built-in-item)
7. [The output file and manual editing](#7-the-output-file-and-manual-editing)
8. [Limitations and tips](#8-limitations-and-tips)

---

## 1. What it is for

The maker creates **new items** and **changes built-in items**. [O] (U-535)

> *"The official game never changes: items live in a game version. Players who join that version get them."*

| What | Description |
|---|---|
| Result | lines `item.<Name>.<key> = value` in `versions/<version>/version.txt` |
| Icon | `versions/<version>/pack/icons/items/<id>.png` |
| Other lines in the file | the maker **leaves them unchanged** — it changes only lines starting with `item.` |
| Code | `src/apps/item_maker.cpp` (430 lines), shared: `src/apps/maker_ui.hpp` |

---

## 2. How to start

| Way | Command / place |
|---|---|
| From the game menu | Menu → *Item maker* |
| As a program | `./build/em_item_maker` |

---

## 3. Screen layout

![Item maker](../../img/30-item-maker.png)

*The item list with prices on the left; on the right the first item, "Long Spear", is open, with a price slider, slots for
parts and stat sliders.*

### 3.1 Toolbar

| Button | What it does |
|---|---|
| *Game version: …* | choose a game version; *New version* = "a copy of the official game with your changes" |
| *New item* | a new item (asks for a name; the starting price is 500) |
| *Save* | saves to `version.txt` (an asterisk `*` = unsaved changes) |
| *Use it in the game* | saves and sets this version in the game; training and hosting then run on it |
| *Language* | changes the language |

The first change with no version chosen **asks for the name of a new version by itself** (suggestion: `my-items`) — the official game stays.

### 3.2 Left and right side

| Side | Contents |
|---|---|
| Left | a list of all items with the price, a *Search* field; an asterisk `*` = an item changed in this version |
| Right | the fields of the chosen item; the header shows the price, the recipe cost and the tier (Basic, Epic, Legendary, Mythic) |

---

## 4. Item fields

### 4.1 Basic

| Field | Values |
|---|---|
| *Price* | 0–6000 gold |
| *Made of (parts)* | up to **3** parts (the build path) [B: LoL] |
| *Group* | None, Boots, ElementWard, Special |
| *How many one champion may carry* | Many, One, OnePerGroup |
| *Mythic (one per champion)* | ON / OFF — one such item per champion [B: LoL] |
| *Taken off the shop* | ON = the item is withdrawn from the shop |
| *Walks through units* | ON = the carrier walks through units |

### 4.2 What it gives (*What it gives*)

Sliders of fixed values, among others:

| Group | Stats |
|---|---|
| Survival | health, defence, elemental defence, tenacity, resistance to water / earth / fire / air, resistance to slows |
| Attack | attack, attack speed %, crit chance and crit damage, on-hit damage, % of max health on hit |
| Element magic | element power, elemental and non-elemental haste, cast speed, elemental penetration and lethality, stronger crowd control |
| Abilities | ability speed, width, length, range, radius |
| Healing | life steal, omnivamp, spell vamp |
| Other | move speed (fixed and %), damage to walls, model and hitbox size % |

**Any other stat** → *Add a stat*: any other game stat, as a **fixed value** or a **percentage of that stat**
(*A percentage of that stat*). The `x` button next to a stat sets it to 0.

### 4.3 Use and behavior

| Field | Values |
|---|---|
| *Use (key)* | the active ability: None, LotusTile, SpiritFlask, Falcon, Shadow, SpellImmunity, Ward, SentryWard, Cleanse, Sprint, Reveal, Stasis, Blink, Bulwark, Barrier, Use |
| *Use: cooldown (ms)* | the cooldown of the use |
| *Used up when used* | ON = disappears after use (e.g. totems) |
| *Aura* | the other stats for allies within this range [B: Dota 2] |
| *Sold only where this is allowed* | a section item: sold only where this mechanic is allowed |
| *Its stats count for* | Both, Melee, Ranged — for whom the stats count |

### 4.4 Icon

*Icon (PNG), goes with the version* — paste the path to a PNG file or drop the file onto the window, then *Load*.
The icon goes to the version's pack: `versions/<version>/pack/icons/items/<id>.png`
(`<id>` = the name in lowercase, `_` instead of spaces and hyphens, without apostrophes).

---

## 5. Step by step: a new item

1. **Game version** — click *Game version* and choose a version or *New version* (give a name, e.g. `my-items`).
2. **New item** — *New item*, type a name, *OK*.
3. **Price and parts** — set *Price* and *Made of (parts)*.
4. **Stats** — set the sliders in *What it gives*; add others with *Add a stat*.
5. **Behavior** — optionally *Use (key)*, *Aura*, *Group*.
6. **Icon** — point to a PNG file, *Load*.
7. **Save** — *Save*.
8. **Play** — *Use it in the game* → training or hosting with this version.

---

## 6. Step by step: changing a built-in item

1. Choose a game version (as above).
2. Click the item in the list on the left (the *Search* field helps to find it).
3. Change the fields. The item gets an asterisk `*` in the list.
4. *Save* → *Use it in the game*.

The official item stays untouched — the change works only in this game version.

---

## 7. The output file and manual editing

The file `versions/<version>/version.txt` is plain text. Example (illustrative):

```
description = My items
base = official-0.1
item.Long Spear.cost = 400
item.Cinder Edge.cost = 500
item.Cinder Edge.from = Long Spear
item.Cinder Edge.attack = 20
item.Cinder Edge.pct_attack_speed = 10
item.Cinder Edge.active = Sprint
item.Cinder Edge.active_cd_ms = 60000
```

| Element | Meaning |
|---|---|
| `description` | the version description (the maker adds "Made with the makers" when it is missing) |
| `base = official-0.1` | the version starts from the official game |
| `item.<Name>.<key>` | one item key; the name may contain spaces |
| `pct_<stat>` | a percentage of that stat instead of a fixed value |
| `from` | parts separated by commas |

Keys written by the maker: `cost`, `from`, `group`, `limit`, `active`, `active_cd_ms`, `consumed`, `aura`, `mech`,
`for_range`, `ghost`, `removed`, `mythic` and stat names (`health`, `attack`, `elemental_power`, …).

**Any error in `version.txt` rejects the whole version** (the official numbers stay). Checking without the game:

```
./build/dump_content --check-version <version-name>
```

More about game versions: [extra-tools.md](extra-tools.md#8-own-game-version-versions-step-by-step)
and [../../game-setup.md](../../game-setup.md).

---

## 8. Limitations and tips

| Limitation | Details |
|---|---|
| Mechanics | only existing active abilities and effects — new behavior needs code |
| Reach of changes | changes reach players **only** through this game version |
| No *Undo* | fix a wrong change by hand, or do not save and open the version again |
| Dota active abilities | visible but not selectable here (they need their own item numbers) |

Tips:

1. **One version per experiment** — it is easier to compare and go back.
2. **The asterisk in the list** shows what you have already changed in this version.
3. **You can also edit the version by hand** in a text editor — the maker keeps your lines other than `item.`.
