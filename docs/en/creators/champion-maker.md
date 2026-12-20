# Champion maker

Part of the Elemental MOBA documentation, version 0.37.776, 28 Nov 2026

[← Makers index](README.md) · [Main documentation](../DOCUMENTATION.md)

> **Status: in active development (test state).** The maker works and writes real `.champ` files, but it is still
> being developed. The announced improvements (U-730…U-734, U-743: collapsible sections, smooth model rotation, more ability types,
> multi-part abilities, a folder for custom types) are **not in the code yet**.
> Tags [O] / [B: …] / [AI] — see the [legend](README.md#7-legend-of-idea-origins).

---

## Table of contents

1. [What it is for](#1-what-it-is-for)
2. [How to start](#2-how-to-start)
3. [Screen layout](#3-screen-layout)
4. [Tab 1: Champion](#4-tab-1-champion)
5. [Tab 2: Skills](#5-tab-2-skills)
6. [Tab 3: Hitbox, model, sounds](#6-tab-3-hitbox-model-sounds)
7. [Tab 4: Combined abilities](#7-tab-4-combined-abilities)
8. [Tab 5: Aspects](#8-tab-5-aspects)
9. [Step by step: a new champion](#9-step-by-step-a-new-champion)
10. [Step by step: changing an existing champion](#10-step-by-step-changing-an-existing-champion)
11. [The output `.champ` file and manual editing](#11-the-output-champ-file-and-manual-editing)
12. [Limitations](#12-limitations)
13. [Tips](#13-tips)

---

## 1. What it is for

The Champion maker creates or changes a champion **without writing the file by hand**. [O] (U-510, U-519)

| What | Description |
|---|---|
| Result | a plain text file `custom_champions/<Name>.champ` |
| Extras | a 3D model, sounds and images copied to `resourcepacks/default/` |
| Where the champion works | in training, on servers (the server sends it to players) and in Menu → *Own champions* |
| Code | `src/apps/champion_maker.cpp` (2,927 lines) |

The most important rule: **a champion is just values**. Every mechanic (stun, knockback, wall, shield…) is already
in the engine. The maker chooses and sets existing mechanics — it does not create new ones. [O] (U-462)

---

## 2. How to start

| Way | Command / place |
|---|---|
| From the game menu | Menu → *Champion maker* (opens in the game window) |
| As a program | `./build/em_champion_maker` |
| With a file | `./build/em_champion_maker custom_champions/ash_monk.champ` — the file name from the `custom_champions/` folder |
| From the server | the `em_server` window has a *Champion maker* button |

Extra start options (they open the given place right away):

| Option | Meaning |
|---|---|
| `--tab N` | tab: 0 Champion, 1 Skills, 2 Hitbox/model/sounds, 3 Combined abilities, 4 Aspects |
| `--page N` | ability page (0 = *What it is*, 1 = *Numbers*, …) |
| `--slot c` | key: `p w e r t y q f g`, or `1`…`6` = a combination (the *Combined abilities* tab, `--tab 3`) |

Example: `./build/em_champion_maker --tab 1 --page 2 --slot w` opens the shape of the W ability.

---

## 3. Screen layout

![Champion maker — the Skills tab](../../img/26-champion-maker-skills.png)

*The Skills tab: keys P W E R T Y Q G, ability pages (What it is, Numbers, Shape …), sliders and a live preview
with the champion and test dummies on a grid.*

The screen has **four parts**:

| Part | Place | Contents |
|---|---|---|
| 1. Toolbar | top | file and language buttons |
| 2. Editing panel | left side | 5 tabs with fields |
| 3. Live preview [AI] | right side | 3D model, hitbox, the exact ability hitbox over time |
| 4. Status bar | bottom | a hint, what happened, and errors |

### 3.1 Toolbar

| Button | What it does |
|---|---|
| *New* | an empty champion draft |
| *Open* | a list: your own `.champ` files and built-in champions |
| *Save as new* | asks for a name; saves **next to** the original, never overwrites (an asterisk `*` = there are unsaved changes) |
| *Overwrite* | saves in place of the opened file; needs a **second click** |
| *Test in practice* | saves and starts training with this champion |
| *Undo* | undoes the last change (remembers up to 80 steps) |
| *EN / PL* | changes the language |

The Champion maker has **no** separate *Save* button — there are only *Save as new* and *Overwrite*.

### 3.2 Live preview (right side)

| Element | Description |
|---|---|
| 3D model | dragging the mouse sideways rotates the model (8 directions) |
| Body hitbox | yellow circles |
| Ability hitbox | the exact shape over time: aiming, test dummies, the pink *sweet spot*, the ability image |
| Hitbox system circle | a blue circle: how the champion looks in a system similar to LoL / Dota / Smite |
| View | *Game camera* / *From above*, an *Angle of the camera* slider [O] (U-531) |
| Time | *Play* / *Pause* and a time slider |
| Numbers | e.g. "Damage 120 per hit … Hits 3 of 5 test dummies now" — damage per second and how many dummies are hit |
| Controls | click = aim, wheel = zoom |

### 3.3 Status bar (bottom)

1. **No error** — a green text *"Everything here is checked by the game's own rules after every change."*
2. **With an error** — a red text *"Cannot be used yet: <reason>"*.

After **every** change the maker runs the whole champion text through **the same `.champ` parser that the game uses**.
So what the maker shows as correct will certainly load in the game.

---

## 4. Tab 1: Champion

Here you set the identity and the stats.

### 4.1 Identity

| Field | Values | Notes |
|---|---|---|
| *Champion name* | any unique name | file name = champion name |
| *Starts from* | a built-in champion | **everything is copied**, then you change what you want [O] (U-519) |
| *Element* | Water, Earth, Fire, Air, None | the element |
| *Autoattack element* | the attack element, including fire colors "Fire - Red 600 … Blue 3333" | the fire temperature changes the strength and color [O] (U-534) |
| *Autoattack look* | Auto or one of the looks (Fireball, IceShard, Arrow, Bullet, Dagger …) | the look of the projectile or hit |
| *Role* | Mage, Marksman, Fighter, Tank, Assassin, Support | the role |
| *Range* | Melee, Ranged | close combat / from a distance |
| *Resource* | Water, Fuel, None, Ammo, Energy, Rage, Mana | the resource for abilities |
| *Primary attribute (Dota)* | None, Strength, Agility, Intelligence, Universal | [B: Dota 2] |
| *Mage* | ON / OFF | a mage scales with element power, the others with attack or ability power |
| *Can crit* | ON / OFF | whether the autoattack can crit |
| *Groups* | words, e.g. `Monk Warrior` | ability conditions can ask about them (e.g. +damage against Spirits) |

### 4.2 Stats (*Stats*)

| Group | Fields |
|---|---|
| Basic | health, attack, growth per level, element power per level, defence, elemental defence |
| Movement and attack | move speed, attack range (**edge to edge**), attack speed |
| Resource | maximum and regeneration |
| Size | model size and hitbox size |
| Dota | attributes strength / agility / intelligence + growth [B: Dota 2] |
| Economy | own currency for a last hit / kill assist, experience percentage |
| Own bar | gain per cast / attack / hit / kill, decay, effect at a full bar |

### 4.3 The other groups in this tab

| Group | What it sets |
|---|---|
| *Own rule values* | own rule values; **empty = the map's or game's value** (a game version can change it again) |
| *Autoattack* | attack while walking, attack from deep water, hitting walls, cutting bushes; modes: Single, Splash, Line, Chain |
| *Second form* | a second form: look, model, size, stats (e.g. `attack 20% defence 15`) |
| *Q options* | **shared element abilities to choose from under Q, at most 6** [O] (U-535) |
| *Its own Q, F and G* | own Q, F, G abilities — **only this champion** can choose them |
| *Talents* | levels 10 / 15 / 20 / 25, left and right bonus (works when the *Talents* feature is on) [B: Dota 2] |

---

## 5. Tab 2: Skills

### 5.1 Keys

At the top there are key buttons. Each shows the name of its ability.

| Key | Meaning |
|---|---|
| **P** | passive (works by itself) |
| **W E R T** | normal abilities |
| **Y** | ultimate ability, unlocked from level 6 |
| **Q F G** | the champion's own Q, F, G (optional) |
| Second form Q W E R | abilities in the second form |
| Evolution Q W E R | abilities after evolution (League section) |

Buttons above the pages:

| Button | What it does |
|---|---|
| *Start from a skill* | starts from any existing ability or an `@…` template (then everything can be changed) |
| *Put it on another key* | moves it to another key (*Swap with the skill on this key* — swaps them) |
| *Empty this key* | clears the key |
| *ultimate: yes / no* | whether it is an ultimate ability |

### 5.2 Seventeen ability pages

Every field has a hint. Fields in the League / Dota / Smite sections work **only where that section is allowed**.

| No. | Page | What it sets (examples) |
|---|---|---|
| 1 | *What it is* | name, description, **type** (Bolt, Wave, Burst, Field, Cone, Dash, Wall, Pillar, Tornado, Shield, Heal, Haste, Blink, Transform … — 28 types), element, damage kind (Normal / True / Absolute), aiming (cursor / facing direction), movement while casting |
| 2 | *Numbers* | damage + per rank, scaling (% of element power, % of attack, % of ability power, % of current / max / missing health), range, width, radius, speed, cast time, cooldown, cost, duration, delay, tick, number of casts and the recast window, charges, locks on other abilities, cooldown resets |
| 3 | *Shape* | hitbox shape, drawing with the mouse, *sweet spot* (see 5.3) |
| 4 | *Change with time* | a hitbox that changes over time (see 5.4) [O] (U-510) |
| 5 | *Crowd control* | the control effect (Stun, Root, Slow, Silence, Airborne, Frozen …), duration, strength + per rank, only on the *sweet spot*, the repeat rule, sleep, pinning to a wall, grapple, push, chain |
| 6 | *Conditions* | up to 4 "if … then …" rows (`if1`…`if4`), scaling (moon, sun, hits, waiting …), a mark on the ground |
| 7 | *Projectile* | piercing, what stops the projectile, through walls, dash through units / under the ground, true teleport, mouse steering |
| 8 | *Terrain & resources* | needed terrain or source, destroying trees, burning the ground, wall segments, height |
| 9 | *Movement & objects* | dashes, blinks, walls from a trail, trails, no-dash zones, objects on the ground |
| 10 | *Look & sound* | color, fill, glow, streak, flash, particles, mark on the ground, **ability image (PNG)**, **cast sound (WAV)** |
| 11 | *Ranks & passive* | rank rules, passive effects (e.g. every N seconds, at low health), stats "while learned" |
| 12 | *Attacks & states* | attacks, states, resources |
| 13 | *Dota & Smite* | mechanics of the Dota and Smite section [B: Dota 2 / Smite] |
| 14 | *League section* | mechanics of the League section [B: LoL] |
| 15 | *Marks, summons, evolution* | marks, summons, key evolution |
| 16 | *Bending* | bending the elements [O] |
| 17 | *Vision & stealth* | vision and stealth |

(In the code the list counts pages from *What it is* to *Vision & stealth*; *Shape*, *Change with time* and *Look & sound* have
their own layout instead of a plain list of fields.)

### 5.3 The *Shape* page — shape and *sweet spot*

**Shapes** (13 + Auto): Auto, Circle, Ring, Line, Rect, Cone, Arc, Square, Triangle, Ellipse, Diamond, Hexagon, Star,
Custom.

| Feature | How it works |
|---|---|
| Choosing a shape | click an icon; the preview shows the exact hitbox |
| Size | sliders for range / length, width, radius; for Ring and Arc — *Hole in the middle* |
| **Draw the shape with the mouse** | hold the mouse button in the preview and draw any shape; it becomes the exact hitbox [O] (U-536) |
| Simplifying | the drawn shape is simplified to **at most 24 corners** [AI] (X-270) |
| Corners by hand | for the Custom shape: *Click in the preview to add corners*, *Clear* |

**Sweet spot** (the part of the hitbox that deals more damage) [O] (U-461):

| Field | Values |
|---|---|
| *Bonus damage %* | extra damage; 0 = no *sweet spot* |
| Zone | Auto, Centre, Edge, Tip, Band |
| *Its size %* | what part of the shape (0 = normal) |
| *Starts at %* | only for Band: where the band starts |

### 5.4 The *Change with time* page — hitbox over time

The hitbox can grow, shrink, pulse or rotate during the life of the ability. Between two **keys** it
changes evenly. [O] (U-510)

| Setting | Range |
|---|---|
| Number of keys | at most 6 (*Add a key*, *Remove the last key*) |
| *At % of its life* | the moment of the key: 0–100 % of the lifetime |
| *Size %* / *Length %* | 0–500 % |
| *Turned (degrees)* | rotation −360…360° |
| *Moved along the aim* | a shift along the aiming direction |
| *Repeats every (ms)* | above 0 = the keys repeat (pulsing, spinning) |
| Quick buttons | *Grows*, *Shrinks*, *Sweeps*, *Pulses* |

An ability with several casts (the *Casts* field on the *Numbers* page) can have a **separate shape for each cast**
(*Cast stages*).

---

## 6. Tab 3: Hitbox, model, sounds

![Champion maker — the Hitbox, model, sounds tab](../../img/27-champion-maker-hitbox.png)

*Hitbox circles with sliders, body type buttons, the 3D model of the champion Ember Monk with directions 0–7 and the line "Playing: idle".*

### 6.1 Body hitbox

| Feature | Description |
|---|---|
| Hitbox circles | each circle: *Forward*, *Sideways*, *Radius*, *Swing when walking* |
| **Draw the hitbox with the mouse** | hold the button and outline the body in the preview → the largest fitting circles are created, **at most 6** [O] (U-536) |
| *Hitbox size %* | changes **only the hitbox**; the model and animations stay the same |
| *Hitbox system now* | shows what kind of circle the champion is in a hitbox system similar to LoL / Dota / Smite |

### 6.2 3D model

| Button | What it does |
|---|---|
| *Load a model file* | loads a ready `.glb` model (with a skeleton and animations) |
| *Use what it has already* | uses the model the champion already has (or the base champion's model) |
| *Build a model from a picture or a 3D file* | from an image (png / jpg / webp) or a 3D file (glb / gltf / fbx / obj) Blender builds a `.glb` model with a skeleton in the background [AI] (X-252) |
| *Special: change the size of the model* | only when the model should look larger / smaller than the hitbox [O] (U-536) |
| Animation list | *Animations in the file* — a click plays the animation |

Building a model: the script `tools/art/model_from_file.py`, requires Blender to be installed. It takes a few minutes, and
you can keep working meanwhile (the text *"Blender is building the model..."*).

### 6.3 Pictures and sounds (*Pictures and sounds*)

| Field | Format | Where it goes on save |
|---|---|---|
| *Icon (PNG)* | PNG | `resourcepacks/default/champions/<id>/base/icon.png` |
| *Big picture (PNG)* | PNG (a large image, *splash*) | `resourcepacks/default/champions/<id>/base/splash.png` |
| *Death sound (WAV)* | WAV | `resourcepacks/default/sounds/champions/<id>/death.wav` |
| Cast sound of each ability | WAV | `resourcepacks/default/sounds/champions/<id>/cast_<key>.wav` |

You point to the file by pasting the path or dropping the file onto the window. Working files go temporarily to
`resourcepacks/_maker/` (a folder ignored by git).

---

## 7. Tab 4: Combined abilities

Six slots for combinations (`combo1`…`combo6` in the file). [O] (U-579, U-641)

| Kind | How it works | Settings |
|---|---|---|
| **Keys pressed together** | 2 or 3 keys from Q W E R T Y F G pressed together cast another ability on the last key | the list of keys, *Window (ms)* (the time window), *Any order* / *Only in this order* |
| **The skills meet in the world** | an ability flies through the area of another one, or two hits on one target within 1 s | parts, who, level, what spreads, name, result |

The "meeting" settings:

| Field | Values |
|---|---|
| *Part* | key / element / sub-element / ability type / one specific ability |
| *Who* | ally / own (Avatars only) / both |
| *Level* | minimal / weak / medium / strong |
| *What spreads* | what spreads when they meet |
| Result | *Only the level* / *Its own skill appears* / *Its own skill replaces them* |

The result's own ability is set on the same pages as a normal ability. The *Make it an Avatar* button
turns the champion into an Avatar — only Avatars combine **their own** abilities.

---

## 8. Tab 5: Aspects

An aspect is a small change to one ability that the player chooses in the loadout. A champion has **6 slots**, the player chooses **2**. [O] (U-680)

| Field | Description |
|---|---|
| Name, description | what the player sees |
| Changed lines | e.g. `w.radius = +30%; w.cd_ms = -1000` (a semicolon between lines) |
| *Group* | the same number 1–9 = the player will choose only one of them; 0 = combines with all |
| *ultimate* | needed only for an ultimate ability aspect |
| *As the base has it* / *Empty it* | as the base champion has it / clear the slot |

An aspect changes **one** ability from P W E R T Y — **never Q, F or G**.

---

## 9. Step by step: a new champion

**Goal:** your own champion ready to play.

1. **Open the maker** — Menu → *Champion maker* or `./build/em_champion_maker`.
2. **Choose a base** — in the *Champion* tab click *Starts from* and choose the built-in champion closest to your idea.
   Everything is copied.
3. **Identity** — type a name, set the element, role, resource.
4. **Stats** — health, attack, defence, speed, range.
5. **Abilities** — in the *Skills* tab, for each key P W E R T Y:
   1. click *Start from a skill* and choose a template (e.g. `@bolt`) or an existing ability,
   2. change the name and description on the *What it is* page,
   3. set the numbers on the *Numbers* page,
   4. set the shape on the *Shape* page and watch the preview,
   5. add an effect on the *Crowd control* page.
6. **Check the bottom bar** — fix everything that reports *"Cannot be used yet"*.
7. **Hitbox and look** — in the *Hitbox, model, sounds* tab: draw or adjust the hitbox, load or build a model,
   add an icon, a big picture and sounds.
8. **Optional** — combined abilities, aspects, own Q / F / G.
9. **Save** — *Save as new*, type a name, *Save*.
10. **Test** — *Test in practice*.
11. **Enable in the game** — Menu → *Own champions* → enable the champion. Servers will send it to joining players.

**Checking without starting the game:**

```
./build/dump_content --check-champ custom_champions/<name>.champ
```

---

## 10. Step by step: changing an existing champion

### 10.1 A custom champion (`.champ` file)

1. *Open* → choose the file from the list.
2. Change what is needed.
3. Save:
   - *Overwrite* (two clicks) — saves in the same file,
   - *Save as new* — a copy next to it (the old file stays).

### 10.2 A built-in champion

1. *Open* → choose the champion marked "built in".
2. Change what is needed.
3. Choose how to save:

| Button | Result |
|---|---|
| *Save as new* | a **new** custom champion next to the built-in one (the name with a number, e.g. "Ember Monk 2") |
| *Overwrite* | a file named like the built-in champion with the line `replaces = 1` — it **replaces** the built-in champion everywhere on this computer; deleting the file restores the original |

### 10.3 Changing from training

In training (*Practice tool*) `Ctrl+Shift+S` saves size changes to the custom champion (or to a copy
"<name> Tuned" of the built-in champion). The `-` / `+` keys change the size of the last ability
(with `Ctrl` — the hitbox).

---

## 11. The output `.champ` file and manual editing

### 11.1 What the maker saves

The file `custom_champions/<Name>.champ` is plain text in the `key = value` format:

1. the header `# made with the champion maker`,
2. `base = …` (the base champion) and `name = …`,
3. the champion's keys (`hp`, `element`, …),
4. ability copies (`w = @bolt` or `w = Fire Whip`),
5. ability fields (`w.dmg = …`),
6. combinations (`combo1.…`), the second form (`form.q.…`), evolutions (`evolved.q.…`), the model (`model.…`).

Lines that the maker does not change stay in the file.

### 11.2 Syntax — the most important rules

| Rule | Example |
|---|---|
| One line = one key | `hp = 560` |
| Comment | `# text` at the start of a line or ` # text` after a value |
| Ability from a template | `w = @circle_blast` |
| Existing ability | `w = Lava Pool` |
| Ability field | `<key>.<field> = value`, e.g. `w.dmg = 120` |
| Set a value | `570` or `=570` |
| Add / subtract | `+40` / `-40` |
| Percentage of the previous value | `+30%`, `-20%`, `150%` |
| Multiplication | `*1.5` |
| **A negative value directly** | `=-3300` (just `-3300` means "subtract 3300") |

### 11.3 A short example (illustrative)

```
# My first champion
base = Ember Monk              # base: everything copied from Ember Monk
name = Ash Monk                # a new, unique name
hp = 560
attack = 55
move_speed = 340
attack_range = 470             # edge to edge

w = @circle_blast              # delayed blast at a point
w.name = Cinder Rain
w.dmg = 120
w.dmg_rank = 30                # +30 for each rank above 1
w.ep = 60                      # 60 % of element power
w.radius = 180
w.cd_ms = 8000                 # 8 s cooldown
w.sweet_pct = 40               # +40 % damage in the centre
w.sweet_zone = Centre
w.cc = Slow
w.cc_ms = 1500
w.cc_val = 30                  # 30 % slow
w.key1 = 0 40 40 0 0           # hitbox over time: 40 % at the start …
w.key2 = 100 150 150 0 0       # … 150 % at the end (grows)

aspect1.name = Wide Rain
aspect1.desc = Cinder Rain is 30 % wider
aspect1.change = w.radius = +30%
aspect1.group = 1
```

Before using the file, check it with `./build/dump_content --check-champ custom_champions/ash_monk.champ`.
On **any** error (an unknown key, a bad number) the game skips the file and states the reason.

The full list of keys (in English): [../../champion-file.md](../../champion-file.md).
Examples of ready champions: [../../own-champions.md](../../own-champions.md) and the files `custom_champions/kit_*.champ`.

---

## 12. Limitations

| Limitation | Details |
|---|---|
| A base is required | a champion always starts from a built-in champion (`base =`) |
| Limit numbers | at most 6 aspects (3 per ability), 6 combinations, 6 Q options, 6 hitbox circles, 6 time keys, 24 shape corners |
| Kit rules (`kit_ok`) | at most **1** "click on an enemy" ability; a non-mage's damage must scale with attack or ability power |
| An error = no champion | every parser error makes the file get skipped |
| Models | building a model needs Blender and takes minutes |
| New mechanics | need C++ code — the maker only sets the values of existing mechanics |
| Library of custom types | the folder of custom ability types (U-734) does not exist yet |

---

## 13. Tips

1. **Start from a similar champion.** *Starts from* saves the most work.
2. **Watch the preview after every change.** The dummies show how many targets you hit; the numbers show damage per second.
3. **Read the bottom bar.** When it is red, the maker will not save the champion.
4. **Save often as new.** *Save as new* never breaks anything.
5. **Comments from manual editing disappear after saving in the maker.** The maker rebuilds the file from the keys — lines starting
   with `#` are not preserved. Keep notes in a separate file.
6. **Write negative numbers in the file with `=`** (e.g. `w.cd_rank = =-500`), otherwise they mean subtracting from the base value.
7. **Check without the game:** `./build/dump_content --check-champ <file>`.
