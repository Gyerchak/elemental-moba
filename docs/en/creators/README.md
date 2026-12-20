# Elemental MOBA Makers — index and introduction

Part of the Elemental MOBA documentation, version 0.37.776, 28 Nov 2026

[Main documentation](../DOCUMENTATION.md) · this file is the index of the makers documentation

> **Status: in active development (test state).** The makers work and write real game files, but they are still changing.
> Some of the announced improvements are not in the code yet (see [section 6](#6-status-of-the-work-what-exists-and-what-does-not-yet)).
> This description matches the code as of 28 Nov 2026 (commit `0ac5277`).

---

## Table of contents

1. [What the makers are](#1-what-the-makers-are)
2. [Why they matter](#2-why-they-matter)
3. [All tools in one table](#3-all-tools-in-one-table)
4. [Rules shared by all makers](#4-rules-shared-by-all-makers)
5. [From idea to game — the general workflow](#5-from-idea-to-game--the-general-workflow)
6. [Status of the work: what exists and what does not yet](#6-status-of-the-work-what-exists-and-what-does-not-yet)
7. [Legend of idea origins](#7-legend-of-idea-origins)
8. [Related documents](#8-related-documents)

---

## 1. What the makers are

A **maker** is a separate program with a graphical window in which you create or change game content
**without writing files by hand**. The maker writes exactly the same plain data files that the game reads.

| Term | Meaning |
|---|---|
| **Maker** | a program for creating content: a champion, a map, an item, a unit, or loadout elements (runes, keystones…) |
| **Content** | everything the player sees and uses in a match: champions, maps, items, minions, runes |
| **Game version** | a folder `versions/<name>/` with a `version.txt` file; it changes the game's numbers without touching the official game |
| **Resource pack** | a folder `resourcepacks/<name>/` with images, 3D models and sounds |

The most important rule of the game: **a champion, an item or a unit is just values (numbers and names)**. Every mechanic
(e.g. stun, knockback, an ice wall) is already in the game engine. The maker sets the values of existing mechanics —
it does not add new code. [O]

Five content makers:

1. **Champion maker** — champions (stats, abilities, hitboxes, model, sounds).
2. **Map maker** — maps (terrain, lanes, towers, monster camps, map rules).
3. **Item maker** — items from the shop.
4. **Unit maker** — minions, structures and monsters.
5. **Loadout maker** — what the player chooses before the match: keystones, trees, shards, runes, masteries.

In addition there are the **extra tools**: your own server, voice chat, face and hand tracking, a 3D viewer
and helper scripts — described in [extra-tools.md](extra-tools.md).

---

## 2. Why they matter

The author of the game described the project like this: *"an open-source MOBA, with its own engine for self-hosting and with solutions
that help through the server with game development, and very customizable; more than Minecraft, if that's the point"*. [O]

What this means in practice:

| Feature | How it works | Why it matters |
|---|---|---|
| **Creating without programming** | the maker shows fields, sliders and a preview; the game itself checks correctness after every change | a pupil or a student can design a champion without knowing C++ |
| **The server distributes content** | the server sends custom champions, custom maps and game version files to everyone who joins [O] | no need to install mods by hand: you join the server and you have everything |
| **The official game does not change** | changes to items, units and loadouts go to a separate *game version* | you can experiment without risk; going back to the original means choosing the official version |
| **Quick test** | the *Test in practice* button saves and immediately starts a training match with the result | a short loop: change → test → fix |
| **More than Minecraft-style mods** | in Minecraft the server mostly sends skins and resource packs [B: Minecraft]; here the server also sends the whole gameplay: champions, maps, numbers, rules | this is game development (*game development*) supported by the server |

**Use in a science club (proposal):** each person designs one champion or map, the instructor
starts a server on the local network (LAN), and everyone joins and tests their projects in one match.

---

## 3. All tools in one table

### 3.1 Five content makers

| Maker | Program | What it creates | Output file | Description |
|---|---|---|---|---|
| Champion maker | `em_champion_maker` | a champion: stats, 6 abilities, custom Q/F/G, hitbox, 3D model, sounds, aspects, linked abilities | `custom_champions/<Name>.champ` (+ model, sounds, images in `resourcepacks/default/`) | [champion-maker.md](champion-maker.md) |
| Map maker | `em_map_maker` | a map: terrain, heights, lanes, towers, camps, monsters, minion waves, rules | `custom_maps/<id>.emap` | [map-maker.md](map-maker.md) |
| Item maker | `em_item_maker` | new items and changes to existing ones | lines `item.<Name>.<key> = value` in `versions/<version>/version.txt` (+ icons in `versions/<version>/pack/icons/items/`) | [item-maker.md](item-maker.md) |
| Unit maker | `em_unit_maker` | changes to minions, structures and monsters: numbers, body hitbox, up to 3 abilities | lines `unit.<Name>.<key> = value` in `versions/<version>/version.txt` | [unit-maker.md](unit-maker.md) |
| Loadout maker | `em_loadout_maker` | keystones, trees, tree nodes, shards, classic runes, quintessences, masteries | lines `setup.<kind>.<name>.<key> = value` in `versions/<version>/version.txt` | [loadout-maker.md](loadout-maker.md) |

The makers fall into two groups — this is an important difference:

| Group | Makers | Where they save | How it reaches other players |
|---|---|---|---|
| **Own files** | champions, maps | a file of its own (`.champ`, `.emap`) | the server sends these files to everyone who joins |
| **Game version** | items, units, loadouts | lines in `versions/<version>/version.txt` | a server started with this version sends it to those who join |

### 3.2 Extra tools

| Tool | Program | Purpose | Description |
|---|---|---|---|
| Server | `em_server` | your own game server, with a window or without (`--nogui`) | [extra-tools.md](extra-tools.md#1-em_server--own-server) |
| Voice chat | `em_voice` | a separate voice chat process (started automatically) | [extra-tools.md](extra-tools.md#2-em_voice--voice-chat) |
| Face tracking | `em_face` | control by head movement (camera) | [extra-tools.md](extra-tools.md#3-em_face--face-tracking) |
| Hand tracking | `hands/em_hands.py` | control by hand gestures (camera) | [extra-tools.md](extra-tools.md#4-handsem_handspy--hand-tracking) |
| 3D viewer | `em_view3d` | the bare 3D engine: viewing and checking `.glb` models | [extra-tools.md](extra-tools.md#5-em_view3d--3d-viewer-and-checker) |
| Resource packs, emotes, game versions | (files and folders) | your own graphics, sounds, emotes, your own game version | [extra-tools.md](extra-tools.md) |

---

## 4. Rules shared by all makers

### 4.1 How to start

Every maker can be opened in **three ways**:

1. **From the game menu** — a column with the buttons *Champion maker*, *Map maker*, *Item maker*, *Loadout maker*, *Unit maker*.
   The maker opens **inside the game window**. The *Back to the game* button returns to the menu.
2. **As a separate program** from the game folder:

   ```
   ./build/em_champion_maker
   ./build/em_map_maker
   ./build/em_item_maker
   ./build/em_loadout_maker
   ./build/em_unit_maker
   ```

3. **In an installed game** — through a shortcut in the Start menu / applications menu or the startup script, e.g.
   `elemental-moba --app=em_champion_maker` (file `install/launcher.sh`).

Note: if a **server is running** in the game window, the menu button opens the maker as a **separate program** (the server uses the
same data tables, so the maker cannot run in the same window). [O]

### 4.2 The window

| Feature | Value in the code |
|---|---|
| Graphics | Vulkan (without a Vulkan driver the program shows the message *"This program needs Vulkan"*) |
| Window size | champions and maps: 1600 × 900; items, units, loadouts: 1400 × 860 (the window can be resized) |
| Window title | e.g. "Elemental MOBA - Champion maker" |
| Language | a button in the top right corner (EN / PL); at start the maker takes the language set in the game |
| Shared code | `src/client/tool_shell.cpp` (window, mouse, keyboard), `src/apps/maker_ui.hpp` (selection list, saving the game version) |

The Polish translation of the makers' interface is still incomplete (a full translation is planned, U-756). That is why
this documentation gives the button names **in English, as they are in the code**, and next to them what they mean.

### 4.3 Controls — the same in every maker

| Action | How |
|---|---|
| Entering a number | click a slider or field and **type the number** on the keyboard (no need to drag) [O] |
| Copy / paste | `Ctrl+C` / `Ctrl+V` in text fields |
| Loading a file (image, sound, model) | **paste the path** to the file into the field or **drop the file** onto the window (champion and item makers) |
| Scrolling lists | mouse wheel |
| Hint | hover the mouse over a field — the description appears in the bottom bar |
| Choosing from a list | a selection window with a *Search* field and a *Close* button |
| Undo | champion maker: up to 80 steps; map maker: up to 30 steps; the other makers have no *Undo* |

### 4.4 Save safety rules [O]

1. **Save as new** **never overwrites anything** — when the name is taken, it adds a number
   (e.g. "Ash Monk 2").
2. **Overwrite** needs a **second click**: the button changes to *"Click again to overwrite"*.
3. **The official game never changes.** The item, unit and loadout makers always write to a separate game version.
4. The champion maker **will not save** a champion with an error (message *"fix the problem first: it would not load in the game"*).
5. Leaving a maker in the game window with unsaved changes needs a second click (*"Click again: not saved"*).

### 4.5 Test in practice

The **Test in practice** button in the champion and map makers:

1. saves the current work,
2. starts a training match with the result:
   - in the game window — goes straight to training,
   - as a separate program — runs `elemental_moba --practice-with <file.champ>` (champion)
     or `elemental_moba --practice-map <id>` (map).

In the item, unit and loadout makers the equivalent is **Use it in the game**:
the game sets the chosen game version; training and hosting then run on that version.

### 4.6 Screenshots without a human (for documentation and tests)

The environment variable `EM_TOOL_SHOT=<file.bmp>` makes the maker take a picture of its window after a moment and close,
e.g. `EM_TOOL_SHOT=map.bmp ./build/em_map_maker`. This is how the screenshots in this documentation were made.

---

## 5. From idea to game — the general workflow

```
 idea ──► maker ──► check ──► save file ──► test in training ──► server ──► players ──► match
```

| Step | What you do | Details |
|---|---|---|
| 1. Idea | write in 2–3 sentences what the champion / map / item should do | start from something similar that already exists |
| 2. Maker | open the right maker (see the table in section 3) | you always start a champion from an existing champion (*Starts from*) |
| 3. Check | the maker checks your work as you go | champions: bottom bar *"Cannot be used yet: …"*; maps: the *Check* tab; game versions: `./build/dump_content --check-version <name>` |
| 4. Save | *Save as new* / *Overwrite* (champions, maps) or *Save* (items, units, loadouts) | see table 5.1 |
| 5. Test | *Test in practice* or *Use it in the game* | training with bots |
| 6. Enable | champion: Menu → *Own champions* → enable; map: choose it when playing or hosting; version: choose it in the menu | *Test in practice* in the game window enables the tested champion by itself |
| 7. Server | start the server (`em_server` or *Host a server*) | settings in `server.cfg` |
| 8. Players | players join; the server sends them the content | see table 5.2 |
| 9. Match | everyone plays with the same content | the server enforces the rules (it is "authoritative") |

### 5.1 Where the files go

| What | File | Additional files |
|---|---|---|
| Champion | `custom_champions/<Name>.champ` | model `resourcepacks/default/models3d/<id>.glb`, sounds `resourcepacks/default/sounds/champions/<id>/`, ability images `resourcepacks/default/skills/<id>_<key>.png`, icon and large image `resourcepacks/default/champions/<id>/base/` |
| Map | `custom_maps/<id>.emap` | (the picture of the whole map belongs to the map's resource pack) |
| Items | `versions/<version>/version.txt` (`item.` lines) | icons `versions/<version>/pack/icons/items/<id>.png` |
| Units | `versions/<version>/version.txt` (`unit.` lines) | — |
| Loadouts | `versions/<version>/version.txt` (`setup.` lines) | — |

`<id>` is the name in lowercase with `_` instead of spaces (e.g. "Ash Monk" → `ash_monk`).

### 5.2 How the server passes content to players

| Content | What the server does | What the player's game does |
|---|---|---|
| Custom champions | sends the `custom_champions/*.champ` files (when `server.cfg` has `allow_custom_champions=1`, on by default) | saves them in `custom_champions/_server/` — **never overwrites** the player's own champions |
| Custom maps | sends the `.emap` files | uses the server's maps |
| Game version | sends the version files (with a checksum identifier) | saves a copy as "Server vN DATA" |
| Resource packs | sends the data lines of the lobby packs | the player must have the image files themselves (missing ones are skipped) |
| Custom emotes | passes them on (when `allow_own_emotes=1`) | shows them when the player has enabled this in the options |

Note: the server **does not send** the picture of the whole map (*whole-map picture*) — it belongs to the map's resource pack.

---

## 6. Status of the work: what exists and what does not yet

| Date | Author's report | Status |
|---|---|---|
| 21 Nov 2026 | U-707: "the champion maker has great ideas, but most of them do not work in practice — fix it" | fixed in stage M35 |
| — | U-718: "everything should be settable, in every possible way" — in all five makers | a standing goal |
| 27 Nov 2026 | U-730…U-734, U-743: a separate settings source for each game system, collapsible sections, smooth model rotation with the mouse, many more ability types, multi-part abilities, evolutions, a folder for custom ability types | **queued, not in the code yet** |
| 27 Nov 2026 | U-735: sharing maker data through servers | **planned, not in the code yet** |

---

## 7. Legend of idea origins

The same legend as in the [main documentation](../DOCUMENTATION.md):

| Tag | Meaning |
|---|---|
| **[O]** | the author's own idea (Hubert) |
| **[B: LoL / Dota 2 / Smite / Minecraft / …]** | based on that game |
| **[AI]** | proposed by the AI assistant |

The makers as a whole — the champion, map, item, loadout and unit makers, also opened inside the game window — are
the author's idea **[O]** (reports U-510, U-518, U-529, U-535, U-546). The way they are built and some extras (e.g. the live
preview, building a 3D model from an image) were proposed by the AI assistant — I mark these in the descriptions as **[AI]**.

---

## 8. Related documents

| Document | Contents |
|---|---|
| [../DOCUMENTATION.md](../DOCUMENTATION.md) | the main game documentation |
| [../../champion-file.md](../../champion-file.md) | every key of the `.champ` file (in English) |
| [../../own-champions.md](../../own-champions.md) | 12 custom champions as examples |
| [../../making-a-pack.md](../../making-a-pack.md) | creating resource packs |
| [../../map-layout.md](../../map-layout.md) | layout of the default map (coordinates) |
| [../../game-setup.md](../../game-setup.md) | order: version → map → packs → mode → rules |
