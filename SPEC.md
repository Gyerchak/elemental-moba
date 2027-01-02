# SPEC — elemental-moba (user plan)

Source: `zrodla/plan.txt`, `zrodla/MENU.txt`, `zrodla/map/mapplan.txt`.
Only Hubert's ideas are here, tagged `[U-xx]`. Wording is cleaned up, meaning is kept.
Where meaning was unclear → see `OPEN-QUESTIONS.md` (`[?-xx]` link in the line).
Additions outside the plan live in `ENGINE-EXTRAS.md`, never here.

---

## 1. Technical rules

- [U-01] Only C++23 code.
- [U-02] Fully optimised, lowest latency, most stable.
- [U-03] Simple map and models — everything is a placeholder, only for visualisation. Hubert gives adjustment instructions later.
- [U-04] Full open-source philosophy. No shop (no paid store) [?-01]. Anyone can privately host their own game.

## 2. Theme

- [U-05] Avatar: Legend of Aang / Korra / Seven Heavens inspired MOBA about elemental magic.
- [U-06] Default teams: **Team A = Fire Nation**, **Team B = Earth Nation**.
- [U-07] One Avatar per team max. One Dark Avatar per team max.
- [U-08] A unique character (e.g. Korra) can exist only once per game — either normal or dark version.

## 3. Match modes

- [U-09] Basic mode 5v5 (10 players). Default limit up to 32 players in one match.
- [U-10] Draft like League of Legends (pick/ban).
- [U-11] One skill is picked in champion select as the basic ability Q.

## 4. Elemental interactions

| ID | Rule |
|----|------|
| [U-12] | Earth-side minions clear obstacles out of the way while passing. |
| [U-13] | Fire minions carry explosives to clear the way. Minions cannot be blocked for more than 3 s on their path. |
| [U-14] | Fire burns trees and bushes. They regrow; bushes regrow fast. |
| [U-15] | Fire melts ice. |
| [U-16] | Water magic can melt ice [?-02]. |
| [U-17] | Water counters a fire attack: 1 skill blocks 1 skill. |
| [U-18] | Ice wall = weaker, faster-disappearing, more fragile elevated wall. |
| [U-19] | Water cannot stop air / stone attacks. |
| [U-20] | Earth stops air and fire attacks, and partly water. |
| [U-21] | Water can attack from above (from the up side). |
| [U-22] | Air / fire can attack through earth walls if elevated. |
| [U-23] | Some waterbenders can bend trees. |
| [U-24] | Earth walls have a collapse time. |
| [U-25] | Fire creates light at night → higher vision for **everyone**. |
| [U-26] | Waterbending on ice = unlimited resource. On water = very fast water collection. |
| [U-27] | Heavy stone throws: phase 1 raise ground, phase 2 move the stone. Two earthbenders can push it without the first raise. Stone can move in multiple directions. |
| [U-28] | Changing the state of water (water→ice, water→steam…) nerfs every aspect of the ability by 20 % (radius, range, damage…). |
| [U-29] | Melee mages can still use ranged abilities on a special aspect, but they are weak. |

## 5. Time and sky (exact numbers in `docs/time-and-sky.md`)

- [U-30] 1 real minute = 12 game hours (full day/night = 2 min).
- [U-31] Game starts at night, at new moon.
- [U-32] Moon cycle = 30 days (= 60 min). Full moon at 30 min.
- [U-33] Cosmic one-time event: all planets aligned, lasts 3 days (6 min). Starts at 60:00 (U-128).
- [U-34] One-time comet event at 25 min.
- [U-35] Two solar eclipses, at about 25 min and 35 min, only during day time.

## 6. Combat mechanics — League-like

- [U-36] CC types: stun, slow, burn.
- [U-37] Ability kinds: projectile, non-projectile, skillshot, first-person hit (point-and-click), multi-hit.
- [U-38] Projectile blocking.
- [U-39] Stats: movement speed, attack (base + bonus), elemental power (base + bonus; replaces AP), attack speed, per-level stats, melee/ranged.
- [U-40] **Elemental lethality** = flat magic pen. **Elemental penetration** = % magic pen. **No physical lethality.**
- [U-41] Autoattacks on right click.
- [U-42] Cast time.
- [U-43] "S button behaviour on F and G" [?-04].

## 7. Combat mechanics — new

- [U-44] Wall strength. Map walls = 6× typical ability strength.
- [U-45] Elevation change time.
- [U-46] Magic block.
- [U-47] Water magic nerf.
- [U-48] Unstoppable through stone walls / through ice walls.
- [U-49] Water elevation (only on deep water). Ice elevation (only on glacier or deep water).
- [U-50] Underground for earthbenders (short time); underground with movement (short time).
- [U-51] Fire flying, air flying.
- [U-52] Icy surface. Ground attack.
- [U-53] Cast time adjustable by stats. Moving while casting / no moving while casting. Movement speed changed while casting.
- [U-54] Skill speed. Skill radius (width + length, or radius). For radius-only skills, width and length stats count at 1/3 value.
- [U-55] Elemental autoattack speed = mainly attack speed + a little elemental haste.
- [U-56] Elemental autoattack damage = mainly attack + a little elemental power.
- [U-57] Elemental haste and non-elemental haste (two separate stats).
- [U-58] Melee have more effective armor / elemental defence.
- [U-59] New CC / status: cooling, freezing, freezing damage, burning, plant root, ice root, earth root, metal root.

## 8. Resources

| ID | Who | Resource |
|----|-----|----------|
| [U-60] | Waterbenders | **Water** — like mana, but regeneration depends on environment. Has a *water collection range*. |
| [U-61] | Firebenders | **Fuel** — breath / life fuel / rage fuel. |
| [U-62] | Earthbenders | No resource, but slow casting and long cooldowns. |
| [U-63] | Airbenders | No cost, low cooldowns, fast. |
| [U-64] | Non-benders | Ammo / energy. |

## 9. Bending styles and sub-elements

- [U-65] Styles: Water Tribe, Earth, Fire, Air, non-benders.
- [U-66] Water: water, ice, wood (plants), blood, mud, evaporated water.
- [U-67] Air: air, evaporated water.
- [U-68] Earth: earth, lava, metal, earth armouring, metal armouring, mud.
- [U-69] Fire: fire, blue fire, lightning, combustion.

## 10. Controls

- [U-70] Q W E R = abilities, **T = ultimate**.
- [U-71] F, G = special skills (pickable, see §11).
- [U-72] Space = switch ability/attack set (magic / non-magic, usually non-benders); for other creatures: other stance or no stance.
- [U-73] Right click = autoattack / move.
- [U-74] Turn rate (Dota-like but faster: not instant like LoL, not slow like Dota).
- [U-75] Vision based on terrain.

## 11. Special skills (F / G pickable)

- [U-76] **Earth:** metal bending, magma bending, water-style / air-style skill, seismic sense, stone armour, iron armour (only if metal bending is taken first).
- [U-77] **Air:** fly over terrain, fire-style, chi blocking (short duration, low CD, like energy bending), sense skills (fog), increased sound sense.
- [U-78] **Water:** bloodbending one person during full moon (CC like Malzahar R), healing water (self or ally), earth-style skill, nature bending, energy bending (longer CD, longer duration; chi blocking; no-magic; changes water state instead of using environment).
- [U-79] **Fire:** lightning bending, lightning redirection, water-style, air-style, lighting up the area, heat sense.

## 12. Items

- [U-80] Items for mages and non-mages; mages can build both efficiently.
- [U-81] Unique item **Spiritual Water Flask**: drink → 60 s intense flat HP healing + immortality. If you would die: healing stops, 3 s "dead", then revive with 5 × 5 % max-HP heals (1 per second). Cooldown 6 min. Stats: health, elemental haste, elemental power.

## 13. Jungle

- [U-82] Jungle monsters: spirits / evil spirits and (mixed magical) animals.

## 14. Default map (details in `docs/map-layout.md`)

- [U-83] Symmetric. No elevation at all on the default map.
- [U-84] Top lane and bot lane: between the 1st-tier turrets there is a pole (north pole on top, south pole on bot).
- [U-85] Sea between mid and top, and between mid and bot.
- [U-86] Mid = land bridge between Fire Nation and Earth Nation. Tropical climate.
- [U-87] Bases: drylands, deserts, stone lands. Rivers flow there.
- [U-88] All rivers are shallow water (not deep water).
- [U-89] Jungle full of bushes, water sources and trees.

## 15. Map data (`zrodla/map/mapplan.txt`)

- [U-90] Map 16 384 game units; grid cell = 32 units → grid 512 × 512.
- [U-91] Max 32 bits per cell.
- [U-92] Surfaces: land, dryland, glacier, water, sand, stone, wood, deep water, magma, metal, platinum.
- [U-93] Elevation levels −2 … 6. 1 level difference = walkable; 2 levels = not walkable.
- [U-94] Compressed cell layout (implemented in `src/core/cell.hpp`):

| Bits  | Field | Bits |
|-------|-------|------|
| 0–3   | surface enum | 4 |
| 4–7   | elevation (level + 2) | 4 |
| 8–11  | temp set elevation (level + 2, 15 = none) | 4 |
| 12–13 | vision fog | 2 |
| 14–15 | sound fog | 2 |
| 16–17 | skill fog | 2 |
| 18–19 | walkable | 2 |
| 20–21 | ice / stone / temp wall | 2 |
| 22    | temp walkable | 1 |
| 23–24 | tree / burned / destroyed | 2 |
| 25–26 | seismic fog | 2 |
| 27–28 | heat fog | 2 |
| 29–31 | reserved | 3 |

## 16. Menu (`zrodla/MENU.txt`)

- [U-95] **Version**: current official or own custom snapshot (for hosting only; when joining, auto-fallback to the server's version).
- [U-96] Per selected version: rune & mastery sets, build sets, own skin sets, own special-ability picks per character type, (room for more).
- [U-97] Resource packs: original / own custom textures. Character resource packs (skins).
- [U-98] Character skin display settings: show other players' own skins (default ON); force own/selected skins over server ones (default OFF, group by own / enemy / allies / nicknames, per skin per champion); use only server-native skins (default OFF); option per server (pick by number and name).
- [U-99] Settings: controls, sound, colourblind, HUD, minimap, chat, voice chat, shown nicknames.
- [U-100] Single player (practice tool).
- [U-101] Multiplayer (join server or match lobby).
- [U-102] Host match: server tick rate (default **128 Hz**); force server-only textures (default OFF); allow duplicate nicknames (default OFF).
- [U-103] Host server: tick rate (default 128 Hz); force server-only textures (default OFF); unique nicknames with registration + login (default OFF).

## 17. Added in chat (2026-10-23)

- [U-104] **P = passive** slot for every champion.
- [U-105] **Every skill can have its own passive** (Q, W, E, R, T, F, G).
- [U-106] **Multicasts / recasts** like Taliyah (LoL): several casts of one skill in a window.
- [U-107] Sky events (comet, eclipses, full/new moon, alignment, day/night) give **special effects, buffs and nerfs to different elemental mages**. Concept accepted; concrete effects = X-50…X-53 (numbers are placeholders).
- [U-108] **Moon phase changes vision range at night** (new moon = darkest, full moon = brightest).

## 18. Scaling and targeting (added in chat 2026-10-23)

- [U-109] **Targeted (point-and-click) skills close to 0.** Almost everything is a skillshot / area / projectile.
- [U-110] Any ability can scale with: **elemental power**, **ability rank**, **attack**, **bonus attack**, **champion level**, **stacks** (if the skill has stacks). **Non-mages: always scale with attack / bonus attack.**
- [U-111] **No champion level cap. No ability rank cap.**
- [U-112] Any **size or speed** (range, width, length, radius, projectile speed, cast time, cooldown…) can grow with ability rank or champion level.
- [U-113] **Items** that increase skill sizes / speeds / range.
- [U-114] **Effects** (buffs) that increase casting (cast speed etc.).

## 19. Light, night vision and XP (added in chat 2026-10-23)

- [U-115] **New moon night: vision close to 0.**
- [U-116] **Fire skills give off light** → higher vision for **everyone** (both teams). Extends U-25.
- [U-117] **Light vision** = a new kind of vision. Light works like a layer over the vision fog: a lit area can be seen from far away even at night [?-19].
- [U-118] Firebenders have a skill that **makes light at night** (links U-79 "lighting up the area").
- [U-119] **XP:** level 18 is expected at the standard game time [?-18]. Every level needs more XP than the one before, so the longer the game, the slower the levels (like normal MOBAs). No cap (U-111).
- [U-120] **Ultimate T unlocks / ranks up at levels 9, 18 and 27.** Level 27 is the LoL "level 16" moment (3rd ult rank). Kits have more skills to learn (P, Q, W, E, R, T, F, G), so T comes slower [?-20].
- [U-121] **60:00 = late game.** Game phases can be a bit longer than in LoL. Level 27 (3rd ult rank) is the late-game moment at about 60:00.

## 20. Sky event power and CC (added in chat 2026-10-23)

- [U-122] During the **full moon** and the **comet**, their benders level up **faster** (more XP) [?-21].
- [U-123] Full moon (waterbenders) and comet (firebenders) empower their benders **hugely**, **skill sizes too**. **The comet is stronger** than the full moon.
- [U-124] **Solar eclipse:** elemental power drops **linearly from 100 % to 0 %** at the middle of the eclipse, then **linearly back to 100 %** at its end [?-22].
- [U-125] In the middle of the eclipse **all firebending abilities and autoattacks are muted for 6 s**.
- [U-126] **Planetary alignment:** every skill is stronger for **every elemental mage**.
- [U-127] **Tenacity** (shorter CC on you) and **CC duration increase** effects (longer CC you apply).
- [U-128] **Planetary alignment starts at 60:00** (late game), lasts 6 min → 60:00–66:00.

## 21. Hitboxes, senses, combos (notes 2026-10-23, `zrodla/notes-2026-10-23-hitboxes-senses.txt`)

- [U-129] **Model size** is a statistic. It sets the **hitbox size** (bigger model = bigger hitbox). Items and effects can change it, like the other sizes (U-113, U-114).
- [U-130] **Champion / mob hitbox = simplified shape of the model's core body**, not a circle between the legs. It reaches the farthest edges of the core body (shoulders, belly, butt, tail…) and **moves with the movement animation**.
- [U-131] **Skill hitboxes have fluid shapes**, especially water and fire (not the hard geometric shapes of LoL). The skill indicator / visual still shows the **exact edges** of the skill.
- [U-132] **One hit mode only, on edges:** if even **1 pixel** of a skill hitbox touches the hitbox of a character / mob, it is hit.
- [U-133] **Autoattack range is edge to edge:** from the attacker's hitbox edge to the **closest edge** of the target (room for mechanics: turning, leaning in, model size).
- [U-134] **Combinable skills:** some skill types can be combined with selected elements → **elemental combos**.
- [U-135] **Group bending:** several benders can bend one thing together — e.g. a **tornado that grows** when more airbenders feed it; the same for every element.
- [U-136] **Defensive items against a specific element.**
- [U-137] **Airbenders** can pick the special skill **sandbending**: weaker than the earthbender version, but a lower cooldown.
- [U-138] During the **comet** firebenders have **unlimited fuel**.
- [U-139] **Sun height:** during the day firebenders get slightly more fuel regeneration; it **peaks at noon**.
- [U-140] **Bushes:** you are hidden only when **every pixel of your hitbox** is inside the bush. One pixel outside reveals you.
- [U-141] **Seeing skills:** skills follow normal vision (typical fog of war). Outside vision only an **airbender with a special skill** can detect them, and then only **how they move, as waves** — not what they are.
- [U-142] **Seismic sense (earth):** no direct vision; it shows **waves** inside the seismic sense range, **shared with the whole team**, like Rek'Sai's tremor sense. It **cannot sense flying** things. Other people's earthbending shows as a **different wave** ("the terrain changed under the fog").
- [U-143] **Heat sense (fire):** works the same way, showing **heat sources as waves going outward**. A **frozen / self-frozen** unit has no heat → invisible to it.

## 22. Collision, jungle, controls, eyes and ears (added in chat 2026-10-24)

- [U-144] **Structure hitbox:** towers, inhibitors, Nation Shrines work like a **wall that cannot be modified**; usually they **cannot be bent** by earth / metal bending (exceptions come later).
- [U-145] **Unit hitbox** for every minion, monster and champion — its own collision layer; some champions, monsters or items can have **unit collision enabled**.
- [U-146] **Collision types:** tree, wall, temporary wall, elevation level, deep water… Checked on the **borders of the body**, not its middle: no part of the body may be inside a tree / wall / anything that restricts movement. (Nothing that already exists is changed.)
- [U-147] **Aggressive jungle monsters:** cursed spirits, angry animals, bandits.
- [U-148] **Attack-move:** **A** = attack-move that targets only the **closest champion** (no other entity); **D** = attack-move on anything.
- [U-149] The **shop has a range**.
- [U-150] **Vision depends on the eyes** and is realistic.
- [U-151] What is **outside vision but inside hearing (sound range)** shows as **sound waves** coming out of the fog.
- [U-152] **Bushes:** to **see inside** a bush, the entity's **eyes** must be inside it; to be **invisible** there, its **full hitbox** must be covered (U-140).

## 23. Test round 2: HUD, controls, day light, network (added in chat 2026-10-24)

- [U-153] **Day and night change smoothly**, like real life: early / late night is not as dark, and full visibility comes before and stays after the middle of the day.
- [U-154] Mob **health must not reset randomly** (monsters keep fighting while you fight them).
- [U-155] **Shields** like LoL: an extra part of the health bar, visible for everyone, showing **what kind** of shield it is.
- [U-156] **Minions are less aggressive towards players**, with LoL-like limiting factors.
- [U-157] **More item slots.**
- [U-158] **Autoattacks on / off** in the settings and with a key (default **H**).
- [U-159] Killing minions and champions gives **gold**; option (default ON) to **show the gains** as small transparent text where it died: "+10xp +15g".
- [U-160] **Blind:** the blinded entity has **no vision** (relies on its other senses) and **cannot use targeted abilities or attacks**.
- [U-161] **Tooltips / info** for structures, champions and mobs (hover and left click). On enemies: cooldowns and damages, **no cooldown timers**; on allies: timers too.
- [U-162] **X** (default) = **target champions only** (like LoL): for autoattacks and targeted abilities.
- [U-163] **Quick cast per ability** in the options + **quick cast all** (LoL).
- [U-164] **Left + right click together = camera on yourself**; changeable in the settings.
- [U-165] **Key bindings** can be changed.
- [U-166] **Health bars** like LoL: clean, with **marks every 100 HP and 1 000 HP**; **resource bars visible**.
- [U-167] **Buff / debuff icons** (all ongoing effects) with the **seconds left** and a **duration animation**.
- [U-168] **Skill tooltips:** hover = the most important numbers (damage, cast time, channel time, cast speed…, only what the skill has); hover + **Alt** = the formulas (base + rank + elemental power + level scaling…); hovering the **+** = what the next rank improves.
- [U-169] HUD **keys shown only on their icons** (shop P, recall B, portal V, scoreboard Tab), no loose help text; the icons can be clicked; **channelling bars** (recall and every other) are small, above the abilities.
- [U-170] **Health and resource bars under the skills**; champion **stats on the left** with the **champion icon**, name next to it.
- [U-171] Every champion has **its own icon**; portraits on the side (LoL-like) with **health** and **ultimate availability**; clicking one centres the camera on them.
- [U-172] **File structure** easy to modify: folders for champions, mobs, mechanics, interactions — the base everything else builds on.
- [U-173] The **ping must not grow** — find and fix the cause.
- [U-174] **Every team sees itself bottom-left** (own base bottom-left on the map and minimap, the enemy top-right) — no different feeling between sides.
- [U-175] The **game view is tilted** like LoL (for skins and 3D models), not straight from above; the top-down view stays as a **debug / design option**, chosen in the practice tool before launching (and in the settings).
- [U-176] The **hitbox** is shown in the game view only as a **grey shadow**, opacity adjustable (**default 10 %**); in **debug mode** it stays fully visible (as before). Picked in the practice tool before launching.
- [U-149] (extended) the shop range is a visible **territory** at the base near the spawn.

## 24. Test round 3: loadouts, champion select, resource packs, water, chats, platforms (added in chat 2026-10-24)

**Loadouts (runes, specialisations, keystones)**
- [U-177] **Runes, specialisation trees and keystones** (from the planned menu, U-96) — three systems that work differently, each with **sets** to pick from.
- [U-178] In champion select: pick a **full saved setup** (runes + specialisations + keystone) in one click, then change any subset or detail. Changes are **saved only in the pre-game setup editor**. Nothing picked = play with nothing. By default the **last full setup used on that champion** is loaded. The same for Q and F/G picks; if those were never set, the **first options** are taken, so there is always something to play with.
- [U-179] After a game: a **Continue** button → a post-game lobby with **statistics**, incl. the **impact of the chosen keystone**.

**Champion select and lobby**
- [U-180] Champion select like **LoL**: champion **icons**, sort / filter by **class**, by **element**, **non-mages**, **search by name**, all **alphabetical**; **right click** = add to **favourites**. The same screen in **practice mode** (to tweak runes and masteries there too).
- [U-181] A **ban phase** like LoL (also in lobbies) — **turned off** in the draft modes for now.
- [U-182] Chats: **champion-select chat**, **lobby chat**, **server chat**; in game **team** and **all** chat; **friends**: add friends on a server and chat with people from the friend list.

**Champion data layout**
- [U-183] **Q options and special skills live in their own place** (skill pools, next to the skill and rune data). Champions only say **what kind of bender** they are → they get that element's set.
- [U-184] Champion skills declare in code whether they **turn the caster** while casting, whether they **pass through walls / objects** (most do not), and whether they **aim at the cursor** (some mechanics follow where the champion looks, Cassiopeia-like — an option, not for the current champions).
- [U-185] **Lightning redirection:** a champion with this skill, well timed, sends an incoming lightning bolt towards **where their cursor is**.
- [U-186] **Autoattacks and spells** can each be a **projectile or not** (per champion / skill).
- [U-187] All champions show **every formula and changeable number** at least as clearly as the LoL wiki (even more detailed, like the code).

**Water**
- [U-188] **Deep water:** without a water skill you can only **swim** through it — **slow**, **no spells**. **Freezing** deep water makes it walkable.
- [U-189] **Waterbenders** have mobility on water: **turn water into ice** near them to stand on it, or **elevate themselves on water** (like Korra) and move with it while **casting freely**, incl. special skills.
- [U-190] **Swimming** makes you **more vulnerable**: stronger freezing / icing CC.
- [U-191] **Flying / elevated** units (air flight, water elevation…) **cannot be hit by melee attacks, melee abilities or ground abilities** — clean, clear rules.

**Combat display**
- [U-192] **Damage numbers** like LoL.
- [U-193] **CC timers above characters** (how long the CC still lasts), like LoL.

**Minions, jungle, XP**
- [U-194] Minion behaviour like **LoL 2016**, with **cleanly configurable modifiers**.
- [U-195] **XP range adjustable**; minion XP range **1 000**; monster XP range = minion XP range. Jungle XP is shared by everyone who **attacked it in the last 3 s** and is in XP range; the **killer** needs no range and **counts as N people** (N = number of sharers), every helper counts as 1: 2 people → 2/3 + 1/3, 3 people → 3/5 + 1/5 + 1/5 … Easy to change in one place in the mob code.
- [U-196] **Minions must not get stuck on structures** (turrets, temporary walls): go around them on the **shortest path** back to their destination, no wandering.

**Look, models, sound**
- [U-197] **Resource packs**: folders for **skin packs**, **model packs**, **sound packs**; a **base texture folder** for every champion (no skin). **Sounds and music** are part of packs; the **default pack** has music.
- [U-198] **Placeholder 3D models, animations for spells and everything, placeholder textures**; a **developer mode** shows the current look (no textures).
- [U-199] **Loading screen** with the skins' **splash arts**.
- [U-200] **Skins like Minecraft:** before the game the client sends its skin to the server, the server sends it to every player who allows other players' skins.
- [U-201] **Every sound has its own volume**; **skill sounds have the same range as hearing** (U-151) — sound is a core mechanic tied to the visual sound waves.
- [U-202] **Trees, bushes, walls and other raised things** have simple models.
- [U-203] **Paths** (mine and my allies') shown on the map and minimap.
- [U-204] Non-developer view: **cleaner fog of war** with **smooth edges**.

**Interface and window**
- [U-205] Hovering a minion / creature shows **nothing**; the info window (after a click) is at the **top left**, not next to the unit.
- [U-206] The **time window** goes **top right**; the **minimap bottom right**.
- [U-207] **True fullscreen**; the mouse **cannot leave the window** (default) — an option for windowed / two screens; Esc in game opens **live game options** without leaving the game.
- [U-208] **Much more detailed options**.
- [U-209] **Item tooltips** calculate the **impact** of every non-stat effect (e.g. "−25 % fire damage: X damage prevented"), like some LoL items.

**Custom content, multiplayer, platforms, code**
- [U-210] **Own champion lists** (menu button): picked custom champions join the practice roster; servers / private lobbies may allow them; they must match the base game version — with **any** error they are **ignored**.
- [U-211] **Servers send only core numbers and results**; everything visual (animations, skill display) runs on the client.
- [U-212] **Hosting** a match or server as easy as **Minecraft**; the **multiplayer window** works like Minecraft's (server list, add, direct connect).
- [U-213] Versions for **Windows, Linux and macOS** (own launchers, host and play together) from **one code base**; servers can **restrict systems** (default: all allowed).
- [U-214] Graphics on **Vulkan** (not OpenGL), best C++23 game-dev libraries, tuned.
- [U-215] Code **readable and well organised**: clear names, clear comments, logical order; then hunt bugs, wrong code and slow code; **better ping**.

**Added while building round 3**
- [U-216] **Hitbox height:** some abilities can hit units **in the air** (flying, knocked up) or on **raised terrain**; some abilities can be **aimed higher**. A mechanic only — nothing set up yet.
- [U-217] **Autoattack mechanics:** champions, abilities or items may let you **autoattack while moving**; autoattacks (right clicks) may have **AoE / skill-like hitboxes / unique mechanics** (like Aphelios, Twitch ult). A mechanic only — nothing set up yet.
- [U-218] **Slow resistance**: one for **ice** slows and one for **non-ice** slows.
- [U-219] Clear **stacking rules** for every stat system (defences, haste, attack speed: base + base growth + bonus, move speed: flat + bonus %, items with % stats…) and a good way to **show them** in the menus.
- [U-220] The **item shop** as well designed as LoL's, with all the **sorting**; in the **main menu**: browse all items and **create own builds**. **No recommended items.**
- [U-221] **No critical strikes** at all. Bigger hits get **flashier** numbers — but they are not crits.
- [U-222] **Sweet spots** of skills (a better hit, not a crit) show in **another colour**.
- [U-223] **Physical and elemental damage** text has different colours, and **every element** has its own colour.

## 25. Test round 4: flight, environment, animations, vision, locale, stacking (added in chat 2026-10-24)

**Movement in the air**
- [U-224] Flying with fire is **Jet Propulsion**; the casual air lift gets its **own name**; a **rare** ability **Flight** lets you fly freely over all levels and spaces, with **height control** (aimed like abilities). All rare — kept as possible mechanics.
- [U-249] Every ability and autoattack type says whether it can be used **in the air**: lifted by **yourself**, by an **ally**, by an **enemy**. By default **melee can't be used in the air**, unless you and the target are close enough and on the **same height** (air / water elevation).

**Bending the environment**
- [U-225] **Water and earth benders** can bend the environment and even **temporarily change the base map** (rocks, icebergs). An **airbender** with environment bending can bend created **steam or sandstorms**. A **firebender** can draw the **heat out of lava** made by a lavabender, stopping its ground effects.
- [U-227] Burned trees **regrow after 1 game day** by default. **Lavabending** burns trees too. **Every ability** has a "destroys trees" option: usually fire and magma, sometimes earth, very rarely air (very powerful skills), powerful water skills or plant bending.
- [U-241] **Interactions:** water skills **cool magma** → a **steam cloud** that blocks vision for **both sides** like a wall but can be walked through; **burning trees** leave **smoke** for a while (same rules, airbenders can bend it); **air on a fire area** makes the fire reach further and stronger (attacks there deal the air damage **and +25 % fire**; some passives can push this higher); **fire meeting fire** (ally or enemy, cast at the same time) **clash and cancel** at the middle — the stronger one (more elemental power) gets further and squeezes the weaker one; **lightning +25 %** vs **WET** units (wet from swimming or being hit by water); waterbenders lose wet very fast (**1 s**, changeable), others after **1 game hour**; any **fire hit removes wet** (ally or enemy), and so does waterbending (a water mage casting right away can pull the water out of themselves or allies on the skill's path); **lightning +25 %** vs **iron-armoured** units (adds to the wet bonus).
- [U-247] **Snow bending** for some water mages; air mages that bend the environment can bend snow too; snow gives a **weaker blind**.

**Light and vision**
- [U-228] Keep the **Sky Lantern**; add a **passive that carries fire around yourself**. Fire / light vision should be **more realistic and sensible**.
- [U-244] Firebenders can **carry fire in their hands** (much stronger light). **Any non-firebender** can carry a **lantern** as an extra skill at night: more vision but reveals you (smaller than a fire mage's). **Every fire skill** gives light while casting; abilities have a **"burns the ground"** option: fire hitting the ground leaves it burning for a few seconds.
- [U-234] **Vision ranges adjustable** for every entity and structure in code; fix the light / vision bugs.
- [U-235] Vision through **falcons**: sent to watch a place, they **come back** and show **delayed** information on the map as **ghosts** of what happened there (grey champions walking, grey skills, the enemy champion icon moving with a **grey** border; allies have **green** borders).
- [U-237] The **comet** makes all light **reddish**; the **moon** gives **whiter** light. Comet / full moon / eclipse modifiers come **first** in the order (environment buffs / nerfs), before ability modifiers. **Every modifier** shows **under the bars** and in the selection panel, like LoL.

**Animation and sound**
- [U-226] **Every ability, movement and interaction** can have its own **animation** and **voice / sound / effect**, split into resource packs, skin packs and base-skin packs. Slots: swimming, death, recall, autoattacks, slow / fast movement, flight (self / lifted by ally / lifted by enemy), bloodbent, stunned, electrocuted, special skills, being pushed (generic, with direction: stone / air / ice / water), slows (different forms), blinded (hands over the eyes). Generic Q bender abilities share the same animations for everyone.
- [U-246] **Pings** like LoL (same information) **+ the bait ping**; an **emote wheel**; **Ctrl+1…6** = laugh, taunt, dance, joke… with their own animations and sounds per pack.

**Interface and controls**
- [U-231] **Space** = centre on my champion; **F1…F12** = my teammates in order; **Ctrl+Space** = switch stance.
- [U-232] Lines showing what minions focus: **developer mode only**.
- [U-233] The app must act like a **real game**: no peeking out, no desktop shortcuts while playing.
- [U-236] **Icons in the shop**; **champion icons on the map** at sensible sizes.
- [U-238] Ability tooltips sit **right above the modifier row**; the selection panel shows modifiers under its main part, the items and the stats; **C** expands all statistics (mine and the selected unit's), default = basic stats like LoL; buttons to view **runes etc.** and their tracked values (hover = what each part gives).
- [U-243] **Alt + ability / item key = self-cast.**
- [U-245] Items say whether they can be bought **several times**, **once**, or **one per category**. The shop resembles **LoL's** closely: sorting, **icons**, the tooltip with stats only after **clicking** an item, the **price at the bottom**.

**Rules and code**
- [U-229] **Teleportation** possible in code; for now **no dash teleports** (at most very fast dashes).
- [U-230] LoL and Dota mechanics from their wikis kept in code as **unused** mechanics flagged **LoL_** and **Dota_** (with their interactions), so games / mechanics are easy to mix.
- [U-239] **Languages:** English default, **Polish** too; a structure easy to replace; option to change **only the text** or **text + voice**.
- [U-240] The **cosmic event timing** seems a little out of sync with the original plan — check.
- [U-242] **Stacking rules** for everything: additive, multiplicative, multiplicative %, diminishing returns; defences like LoL; every effect may stack or not, refresh or not, prefer the newest or the first source, stack per source type (e.g. the same item) — all listable.
- [U-248] **Penetration order exactly as LoL** (flat reduction → % reduction → % penetration → flat penetration).

## 26. Test round 4 feedback + answered open questions (2026-10-25)

**Bugs reported**
- [U-250] Occasional **graphical glitches**; **a lot of text hides other text** (overlaps).
- [U-251] **Space does not work at all.** Space = the same as clicking both mouse buttons (centre); **holding** Space keeps the camera centred.
- [U-252] **Pathfinding often gets stuck**: it plans for the unit's centre only, not its edges. Must hold for everything that uses pathfinding.
- [U-253] The **sky power** (cosmic events) does not show clearly enough what it does.
- [U-254] **DPS from passives / timed effects** (burns, fields, damage over time) is **not shown at all**.
- [U-255] The **modifiers still do not show** (under the bars / in the panel).
- [U-256] Night light bugged in **random places**; **fire light does not work correctly** [?-32].

**Art, sound, models**
- [U-257] Generate **placeholder art with local ComfyUI**, many prompts, in the background: icons and textures for everything (champions, skills, items, surfaces, screens).
- [U-258] **Simple 3D models made in Blender** with those textures, as working placeholders [?-34][?-35].
- [U-259] **Placeholder sounds** for everything; **voices** generated with local tools (poor quality is fine).
- [U-260] **Burning / freezing looks on the model**: flames on a burning unit, iced skin on a frozen / chilled one.

**Items**
- [U-261] **More placeholder items** and **build paths like LoL**: bigger items are built from smaller ones; the price = components + a recipe cost.
- [?-01 answer] **No special shop like Dota's** (side / secret shop). The normal shop stays.

**Death recap, announcements**
- [U-262] **Death recap like LoL**: after death a window (expandable) shows **who dealt how much damage, with what** (skill, autoattack, item, passive, effect) and **what type** (physical / element), with graphs. Damage is remembered for the **needed combat time** (the window before the death).
- [U-263] **Announcements**: kills, **multikills** (double … penta), first blood, shutdowns, **turrets destroyed**, **objectives taken** — with a **window / feed** for them and announcer **voice**.

**Answers to open questions → new rules**
- [U-264] [?-03] **Planetary alignment at 60:00**: every bender's **magic** skills get +25 % power, +25 % width, +25 % duration, +25 % DoT duration, +25 % radius, +25 % speed (skill duration and DoT duration become skill modifiers in the system). **Non-benders** get special abilities that let them enter an **elemental magic stance** (access to magic skills).
- [U-265] [?-04] **S does not cancel channels.** **Z = cancel the cast / channel.**
- [U-266] [?-06] The **comet starts at 30:00.**
- [U-267] [?-09] Team size up to 16 v 16 is an adjustable **absolute limit**, same map.
- [U-268] [?-10] Fire fuel: **breath and life are ONE bar** (calm-flame colour); **rage** is a separate bar (chaotic-flame colour).
- [U-269] [?-12] **Every surface matters for bending**: wood (bridges) cannot be bent by most benders; **earthbenders can bend on shallow water**; **stone roads** and **forest paths** exist (earth-based); **glacier is ice** (water) — no earthbending on it.
- [U-270] [?-13] **3 Q options per element** for now (no fixed number later).
- [U-271] [?-16] The ultimate rank rule (T at 9, 18, 27…) is **per champion**, changeable in code.
- [U-272] [?-18] Standard time for level 18 is **between 25 and 66 min**, depends on the game.
- [U-273] [?-20] Leave the levelling as it is now.
- [U-274] [?-25] **Wind Sense is a passive** like the other senses.
- [U-275] [?-27] Sandbending differs per skill — generally it is **earth bent in other ways**.
- [U-276] [?-30] On a dedicated server the match **starts after a lobby timer**; if somebody has not picked, the lobby is **disbanded**. Servers keep **Elo / MMR** after every match, **skill-based matchmaking** with **LP** (on by default), a **player ranking**; servers may turn MMR / matchmaking off.
- [U-277] [?-33] **Custom champions are sent** by the server to every player who joins the lobby (saved into their custom champions folder).
- [U-278] [?-34][?-35] **Make real models** as working placeholders.
- [U-279] A new mage type: **Avatar** — really unique, powerful and hard champions (all elements), with the picking limits from [U-07] (max one Avatar per team).
- [U-280] Find bugs, **optimise**, improve **ping**.

## 27. Round 5 feedback (2026-10-25)

- [U-281] Bug: the practice game did not open (a crash at the match start). Fixed (bot shopping recursion).
- [U-282] Champion select: with the Avatar the picks did not fit. **Make it never happen** (rows wrap, the panel scrolls, nothing leaves the screen).
- [U-283] Champion select filters: **Avatars** and **Dark Avatars** (they still belong to their native element's filter).
- [U-284] No notices on the main menu about missing own versions.
- [U-286] **Wet vs fire:** the first hit from a fire source on a wet unit deals **25 % less**, then the wet status disappears. A fire skill from an **ally** deals no damage (as always) but still removes wet.
- [U-285] Test content: one own champion with its own pictures + model, one own skin (pictures + model) for an existing champion, one own game version (copy of the official one with small balance changes).

- [U-287] A **huge glitch with the ping jumping** was seen once → make the engine work better and flawless (optimisation).
- [U-288] **Terrain changes by time** (trees regrowing, walls falling, lava cooling…) update on **everyone's map at once**, seen or not. **Player-made walls have HP**; every element is more or less effective against each wall kind (own formulas, also for ice); **items / modifiers** add damage to all walls or to one kind; **metal walls**: the strongest and longest lasting; every wall can be **bent by other mages** (own or enemy): divided, moved, destroyed, or used as an **elemental source** (Avatar / Korra / Seven Heavens logic).
- [U-289] **One more skill: Q W E R T Y.** Keys that were on Y move one place right (camera lock → U); **specials F/G → G/H**; what was on H moves right (autoattack → J). Shop not on P. **Holding `** shows the autoattack range circle like LoL, **Ctrl + `** switches it on / off. **X** is a switch by default.
- [U-290] Small graphic glitches still seen.

- [U-291] **Shop on I** (like "item"). **Y is the ultimate**: learned at level 6, ranks at 12, 18 and every 6 levels. Other skills: max rank 2 before level 6, 3 before 12, 4 before 18, … freely. These are the **defaults**; every part can be changed per skill and per champion. A champion may have **0, 1 or 2 ultimates** (ultimate is a property of a skill, not of a key). Skills may have **their own passives** (like P) and **several cast stages** (the system exists, few use it yet). Tooltips and the ally info show whether a skill is an ultimate, its passive, stages and rank rule (like LoL, more details where useful). Replaces the T rule of [U-120] / [U-271].

- [U-292] **Heat Draw on steam:** a firebender's heat-drawing skill turns a steam cloud into **water on the ground**. Units inside the cloud at that moment become **wet (normal time)** and nothing else. Walking on that water — or on **shallow water** or any water on the ground (not swimming) — makes a unit **wet only while it stands there**.

- [U-293] **Freezing through steam:** a waterbender's ice skill passing through a steam cloud condenses the steam **around it** into water on the ground (those there get wet, like with Heat Draw); the rest of the cloud stays. Waterbenders choose whether water taken from a **source** becomes **water or ice** directly.
- [U-294] **Waterbenders carry only a little water:** they cannot create **ice walls** without a big water source nearby — they excel near water sources and on the poles.

- [U-295] Better sounds (FL Studio is installed; mid quality, efficient).

- [U-296] **Non-benders awaken at the planetary alignment (60:00):** a predefined element per champion, else random from the damage taken from champions (÷ 4, the rest: 0 air, 1 water, 2 earth, 3 fire). They get the element's basic skill set (one per element); predisposed non-benders may have their own set.

## 28. Round 6 (2026-10-25) — bugs, systems, architecture, content

**Bugs / fixes**
- [U-297] R cannot be levelled past rank… at level 6 (rank rules must allow it as intended).
- [U-298] Leaving deep water must be simple: the path goes out of the water normally (no exact clicking on the shore). Pathing in general is often bad / blocking; paths also weigh the **travel time** (deep water is much slower).
- [U-299] Minions walk into each other without logic; minions must **not regenerate** health by themselves.
- [U-300] Kill credit: once a champion damaged a champion, a mob / turret cannot take the credit (like LoL, not Dota 2).
- [U-301] If a skill cannot be ranked, do not rank another one instead — only a "cannot level up" notice.
- [U-302] The death recap shows a lot of "unknown": track every damage source correctly.
- [U-303] Selecting the right minion is hard when units are close; an option for attack-move: closest to me or closest to the cursor.
- [U-304] The Face Stealer's model does not match its hitbox. **Models must be tied to the hitbox** (the hitbox defines the model's metrics); an easy way to start models from hitboxes.
- [U-305] Own champions do not appear in champion select. Sorting: group by built-in / own champions outside the standard filters.
- [U-306] Occasional graphics glitches remain; re-check the graphics systems for performance.

**Ranges, mobs, turrets, structures**
- [U-307] The range button also shows **turret ranges, allies' autoattack ranges and jungle monsters' patience ranges**.
- [U-308] Jungle monsters: LoL-like **patience range**, they **regenerate when the fight ends**; gold, XP, health, stats and patience **easy to balance** per monster (all adjustable).
- [U-309] Turrets focus champions that attack champions (better rules); turret damage per target category adjustable; any kind of damage formula; turrets may cast skills later (not set now).
- [U-310] Destroyed turrets / structures: a **destruction animation**, then a **destroyed texture** (end state).
- [U-311] Every unit has a **category** (minion, monster, epic monster, champion, structure …) used by skill interactions and other rules.

**Skills and combat systems**
- [U-312] Default: a single-target projectile that kills its target **disappears** (like hitting a living one); adjustable per skill and per target category (minions, monsters, epic monsters, non-champions …).
- [U-313] Damage / heal formulas can use **current % HP, max % HP, missing % HP**.
- [U-314] Walls made of **parts** (easier to bend in many ways); default part size fixed but adjustable per skill; each wall has a **weight** (from its area; 1 = standard, bendable by every skill). Weak skills cannot bend heavy walls. A stat **elemental strength** (earth, ice for waterbenders, Avatars) scaling skills, with modifiers (additive / multiplicative like the others).
- [U-315] **Sky power** must follow the **element of each skill**, not the champion's nation (the Avatar's water skills feel the moon, his fire skills the sun / comet / eclipse); not shown as a global number — only as each character's modifiers. Full moon / comet / eclipse affect the **sizes** of all kinds of abilities.
- [U-316] No lifesteal, no omnivamp, no healing reduction (a different kind of MOBA).

**Stats, runes, masteries, items, shop**
- [U-317] New stats: an **adaptive resource** stat (raises every resource's amount / regeneration evenly; adjustable), adaptive damage, adaptive attack speed / haste, adaptive penetration, adaptive lethality, **basic ability haste** and **ultimate haste**, physical penetration and lethality (and items for them).
- [U-318] A **classic-runes** system (like old LoL marks / glyphs / seals / quintessences, free, no prices): sections for kinds of stats (defence, utility, offence) with points, quintessences few but strong.
- [U-319] A **classic-masteries** tree (30 / 30 / 30 like old LoL), adjusted for this game.
- [U-320] **Combination rules**: combining certain things / groups of stats gives bonuses.
- [U-321] Items: many more; starting items, early / mid / late items, cost-effective ones, a **mythic tier**, **potions** of many kinds; better build trees. Default sort: price low → high.
- [U-322] Inventory: **10 item slots** in a 3 × 3 box + the **boots slot** (bottom left, no number, no active) + one **special slot** (reserved slot 1: wards or similar, tied to roles, not bought like other items).
- [U-323] **Build creator** in setups (step by step, with texts, like LoL); a shop tab with the saved build; **auto-buy** option (default off; switchable in game settings, not in the shop).
- [U-324] **Auto-levelling** script per champion following the rules: default Q → W → E → R → T, the ultimate whenever possible; priority rules or an exact order; option in setups (default off), switchable in game settings.
- [U-325] The champion list shows **stance stats**; non-benders show their magic stances (or the possibilities) in tabs per element, with a note "available from the planetary alignment at 60:00".

**Map, art, architecture**
- [U-326] The map editable as a **pixel map** (one colour per map thing); a **texture for the whole map** possible (not only the terrain layout).
- [U-327] **Everything adjustable and easy to find**: champions in folders with everything about them (skills, own skills, art, animations, sounds); own champions get **full access** (own skills, defaults for art, everything) in folders. Skill logic and interactions never inside champions — in the skill / interaction systems; folders organised the same way for every system (events, mobs, map, textures …).

**Content, platforms, network**
- [U-328] More champions: every nation in every role (healers only water), creative melee champions, many non-benders (last task).
- [U-329] Windows / macOS builds (exe), also for hosting; check optimisation for them.
- [U-330] The server ping and the server's own processing time shown in the practice debug (to find glitches).
- [U-331] Servers must work on LAN and public IPs like Minecraft — test with a few clients.
- [U-332] Publish on Hubert's GitHub as public.
- [U-333] Ctrl + right click plans movement waypoints (each reached point is removed, movement continues to the next).
- [U-335] The death recap shows the **icon** of what dealt the damage (ability, effect, item); autoattacks have their own icons too.
- [U-334] FL Studio through Wine should be used for sounds (with its plugins).

## 29. Round 7 (2026-10-25)

- [U-336] Not as many item slots as planned (see [U-322]: 10 in a 3 × 3 box + boots slot + special slot).
- [U-337] **Channel interruption rules** for everything: by default most channels break on crowd control; some (e.g. recall) on damage taken. Exactly what interrupts each channel is adjustable (CC kinds, damage, displacement kinds, being lifted by self / ally / enemy …). Like LoL: damage fully absorbed by a **shield does not interrupt** (only damage to HP) — a core mechanic, adjustable in detail.
- [U-338] Random graphics glitches still appear on screen — must be fixed.
- [U-339] **Water as numbers**: the Avatar carries every kind of resource (uses water skills away from water from his own carried water). The water mechanic must be more flexible and useful with numeric values (not just "big source needed"). A waterbender can make a **temporary water source** by moving water out of a source; bending range from a source is **25 % longer**; **ice walls count as water sources** (a skill can take its water from a wall).
- [U-340] Skills that need a source: **first select the source, then the destination**. The same for bending big rocks (first raise a wall / rock, then throw it).
- [U-341] Wall damage: better wall **falling / breaking animations** with a direction.
- [U-342] The shop window can be **moved** (like LoL) and has an **X** button.
- [U-343] The death recap also lists **crowd control** effects and their times.
- [U-344] A **wet** unit does not get the **burning** effect from fire.
- [U-345] Some assassins have abilities that make them **quieter** (reduce others' sound senses). **Seismic Sense** does not work at all while not on the ground (lifted by self, ally or enemy).
- [U-346] The jungle has **stone hills and stone walls** too, not only trees. Most **dashes cannot pass walls**, except the ones over the air.
- [U-347] **Skill lockouts / concurrency**: skills can put other skills on cooldown or block them (all others, chosen ones, non-ultimates …) while casting, channelling or while their effect lasts; how many skills can be bent **at the same time** may be a stat (e.g. an item +1).
- [U-348] The range view (` / Ctrl + `) also shows **water source ranges** for my water skills.
- [U-349] **Fountains of water** in the bases near the shrine and the inhibitors (water mages are not handicapped there).
- [U-350] **Spirit portals** at the far north-west and south-east edges, shown as **beams of light** (Legend of Korra); teleporting takes time (= recall) and the arrival point shows that someone is coming. **Air Nomad temples** in the south-west and north-east as places / decoration.
- [U-351] Turrets and structures give **much more vision** (easy to adjust).
- [U-352] **Elevation rework**: some walls are **round raised rocks** (small / medium / big) = a temporary raised ground level. 1 level up can be walked off; 2 levels only with mobility skills that go over the ground (flight, jet propulsion, water lift carrying self or an ally). **Dents** (−1 / −2) work the same in reverse, drawn differently, and other earthbenders cannot use them like raised rocks. **Thrown rocks collide** with each other (like the fire clash, adjusted: a bigger stone partly passes and deals partial damage with a partial hitbox).
- [U-353] Problems with own champions; search for bugs and fix everything; publish the next patch on GitHub.

## 30. Round 8 (2026-10-28)

- [U-354] The range view (` and Ctrl+`) also shows the **XP range** (where you get experience from dying enemies).
- [U-355] **Portals** stand at the **farthest** NW / SE edges of the map (within ~300 units of the real corner), not just near the edge.
- [U-356] **Lava on the ground** makes far fewer stones. It slowly **melts stone walls** and melts **ice walls** faster; ice cools the lava — while melting ice the lava's remaining time is halved.
- [U-357] **Pathing**: bots still get stuck on walls. The path must keep the unit's real hitbox clear (irregular / unique shapes and sizes, the body moves while walking) on long paths; the player can still go to an exact spot.
- [U-358] Odd **unwalkable spots around the bases**: explain them or remove them. Only skills or real elevated terrain may raise ground, and it must be visible.
- [U-359] **Walls**: much easier to destroy with abilities; varied shapes (thick, long, small, most a single rock). A thrown rock leaves a small rock where it lands (a magma rock leaves a magma rock).
- [U-360] **Natural rocks** are stronger than bent ones, but much softer than now.
- [U-361] Waterbenders' **Ice Path** works on **deep and shallow** water.
- [U-362] **Lava throw** passes through walls — it must not.
- [U-363] **Death by a jungle mob** shows "unknown" — track it properly.
- [U-364] **Epic monsters** (Avatar-universe themed) with effects: one with a stackable effect, one giving gold; respawn timers on Tab and on the map. Big monsters show their HP bar over them; epic monsters show the number on the bar.
- [U-365] **Jungle tuning**: stat growth per respawn, XP, gold, HP etc. adjustable per mob for easy balance; more jungle mobs; camp respawn timers visible on the minimap.
- [U-366] **Jungle buffs**, **jungle items**, **support items** (like LoL).
- [U-367] **Collision for everything**: allies, enemy minions, minions with each other, players, monsters — no one passes through anyone, unless an item / effect allows it. **Spirits** pass by default.
- [U-368] **Displacement time** counts as CC (for the recap, tenacity-like rules, stats).
- [U-369] **Recall and portal channel: 6 s**.
- [U-370] **Moon phase** tracked all the time (0 % new moon → 100 % full moon → back down). Waterbenders gain from the **moon**, not the night: **+0.5 % damage per 1 % moon phase** (exact formula in code). At **full moon**: +25 % to all ranges (also water-based autoattacks) and radius / length, and **−10 % cooldowns** (flat cooldown reduction, not haste — add the stat type if missing). Fix the inaccurate tooltip.
- [U-371] **Post-game screen**: local chat (team / all, default all); **graphs** to pick from (gold, XP, leads, damage dealt over time, healing, highest hit, highest autoattack, damage / min, gold / min, CS / min, damage taken (+ / min), damage to minions, damage to monsters).
- [U-372] **Ping wheel** with icons and sounds; **emote wheel**; official emotes, own emotes (like own skins / champions, server decides if others may bring theirs), emote skins, own sounds per emote.
- [U-373] **Everything visual / audio is configurable in resource packs**: every graphic, animation, sound, picture, ping, SFX, music, model, loading screen, champions on the loading screen, the menu — anything.
- [U-374] **Server content download**: a server with another game version or its own resource packs offers them for download (forced → agree or leave); server-side options. Optional **server password** (separate from login); the client may remember it.
- [U-375] **Named versions + version ID**: users name versions (no name → server name + creation date); every version gets an ID computed from its files (a hash, like Europa Universalis 4 checksums) so clients can see if versions match.
- [U-376] Update everything on GitHub; continue the plan.

## 31. Round 9 (2026-10-29)

- [U-377] **Comet**: firebending gets **2 × the full moon's** bonus for waterbending (full moon water +50 % → comet fire +100 %).
- [U-378] **Bending solid objects like Taliyah's W**: pick a rock (first click), then where it goes (second click) — the rock itself is bent.
- [U-379] **Wall HP shown in 3 states**: untouched (< 1/3 damage), mildly cracked (1/3–2/3), almost torn apart (> 2/3).
- [U-380] **Wall standard for every wall ability**: walls are built from **segments 100 units long**, **33 / 66 / 99 units thick**, raised **1 or 2 levels**. Any shape the skill chooses. A unit whose hitbox fits on a segment is **lifted on top** of it; level 2 traps a unit without mobility. **Segment HP**: abilities **300**, **ice 100**; settable per skill and per rank (skills may raise segment HP per level etc.). Nothing hard-coded beyond these standards; earlier wall rules stay where they do not conflict.
- [U-381] **Ally lightning redirect**: an ally may hit an ally with lightning; the ally can redirect it (ally → ally → enemy).
- [U-382] Keep the established standards; everything configurable.

## 32. Round 10 (2026-10-29)

- [U-383] A **huge bug-hunting session** (simulation, graphics, network, own content).
- [U-384] **Expand the champion setup** (the pre-game setup editor, U-178): what was planned and not made yet — classic runes, masteries 30 / 30 / 30, build creator + auto-buy, auto-levelling [U-318][U-319][U-323][U-324].
- [U-385] Make sure there are **no graphical glitches** at all.
- [U-386] **Stone skills have hitboxes** (e.g. Heavy Stone on Q): units cannot walk through them unless they can pass terrain — done with what the engine already has.
- [U-387] **Jungle monsters must not stand on lanes** — move them into the jungle.
- [U-388] **Metal walls**: VERY SMALL by default (metal is rare), **600 HP** per segment, otherwise like other walls; they **attract lightning** — a lightning strike bends towards them, still hits on the way and anything within **33 units** of the wall's hitbox.

## 33. Round 11 (2026-10-29)

- [U-389] **Graphical glitches are confirmed** — finish everything, then fix them; at the end check the graphics engine once more for glitches and issues.
- [U-390] **About 60 more champions**, really unique and creative, using the existing systems and mechanics.
- [U-391] Systems: Hubert is satisfied with them for now (no big new systems needed).
- [U-392] **Better sounds using FL Studio** (through Wine).
- [U-393] **Autoattacks that hit walls**: some characters can attack walls — a configurable switch of the autoattack.
- [U-394] **Pathing** often avoids thin passes that are clearly crossable — fix.
- [U-395] **No names of the characters Hubert used for comparison** in the game texts (e.g. the water-column ride).
- [U-396] **Animations** for the water-column ride and every other skill without one (use the available gfx / sfx / animation / model tools).
- [U-397] A way to **check every interaction** that exists in the systems.
- [U-398] More abilities that **move water sources on the ground**: from own resource, or from deep / shallow water or another ground source (literally moving it).
- [U-399] **Rocks are lifted first**: every earth skill that throws rock / stone first lifts the rock out of the ground (visible, e.g. during the cast / a channel) — it never appears from nowhere.
- [U-400] **Bigger shopping area**.
- [U-401] **Dark spirits near the portals**.

## 34. Round 12 (2026-10-30)

- [U-402] **"Drawing" skills**: some skills draw a wall or steer their projectiles with the mouse while the cast key is held (move + cast, or cast + control; or two separate skills).
- [U-403] **Cast locks**: most skills lock the caster in place while casting / channelling; some allow moving (or only in specific situations).
- [U-404] **Move the Face Stealer** off the mid lane.
- [U-405] Own champions: a 1:1 copy of a well-known MOBA champion (sword fighter) and one rock-surfing earth mage, with their exact stats / mechanics, to test the engine (own-champions category only; media local only).
- [U-406] **Earthbenders' 3 basic Q skills**: (1) lift a stone and throw it (self, weaker); (2) lift a stone (support: for another skill or another earthbender); (3) push a lifted stone — own or anyone's (team play, stronger). A lifted stone = the smallest wall, own graphic, above the ground, with a hitbox.
- [U-407] **Companion instead of recall**: pick a travel animal (sky bison, polar bear-dog, monkey-cat, the sandal-sniffing tracker, badgermoles, dragon). Recall calls it from the base at 1 000 units/s (time depends on distance), it cannot be interrupted or cancelled; when it arrives it carries the champion back to base at the same speed; the champion can be hit / killed on the way. Keep the old recall in the code as an option.
- [U-408] **Skills by mouse click** on the HUD icons (like other MOBAs).
- [U-409] **Turret kills**: a champion who hit the victim recently gets the kill credit even when a turret / minion / monster last-hits.
- [U-410] **Champion kills give XP**; **gold and XP shared with assists**; assists shown in the kill feed.
- [U-411] **Jungle timers only on the minimap** (all camps while Tab is held) and epic-monster timers at the top of the Tab screen.
- [U-412] **Never use the e-mail address in commits**; remove it from the GitHub contributors.
- [U-413] **Shutdown bounties**, shown nicely in the Tab scoreboard.
- [U-414] **Pings and emotes** must work as the system asked for (wheels, own emotes / sounds).
- [U-415] **Own champions get full graphics and models** (a complete champion add).

## 35. Round 13 (2026-10-30)

- [U-416] **LoL / Dota systems under a flag**: a rule set (Elemental / LoL-like / Dota-like) switches on what those games have and this one leaves out — passives with cooldowns (procs), lifesteal, omnivamp, healing reduction (grievous wounds), denies — so copied champions can work.
- [U-417] **Other players' own emotes**, separate from skins: a server option (on / off) and a player option to show them.
- [U-418] **Setup expansion** with better visualisation: classic runes, masteries 30 / 30 / 30, build creator + auto-buy, auto-levelling.
- [U-419] **PyFLP** on the PC and **sound effects made with FL Studio**.

## 36. Round 14 (2026-10-30)

- [U-420] **Map choice for the lobby**. All maps in the same format as the original; every map has its **own resource pack**, its own **minion paths and minion config** (same minion logic).
- [U-421] A new map **like the deleted 3v3 two-lane map** of LoL (two lanes, a jungle between them, an epic monster at the top centre).
- [U-422] **Lobby owner** chooses the map; **transfer the owner role** to a chosen player; **quit** the lobby; **invite** to the lobby.
- [U-423] **Matchmaking on servers**: first pick the map / mode (like LoL), then queue with other people; the server makes random teams.

## 37. Round 15 (2026-10-30)

- [U-424] Menu → all champions: the list does not scroll and hides a button — fit it to the screen + scrolling.
- [U-425] The two copied champions still show in the own-champions pick list after a restart.
- [U-426] Skills like Heat Draw must not be castable when there is nothing they would act on (no skill burned on nothing) — a system rule for every such skill.
- [U-427] Use FL Studio yourself.
- [U-428] Graphic glitches on screen are still present.
- [U-429] The player can walk away from the companion while recalling; companion speed 1 500; choose the companion in the champion-select lobby too.
- [U-430] In game: own-team portraits a bit lower (they overlap the selected unit's stats); respawn windows higher (they hide the bottom info).
- [U-431] Some skills target "visible enemies"; some should also target SENSED enemies — a mechanic.
- [U-432] Setups: room for graphics + the graphics; a setup is tied to its champions automatically and picked first in a match; runes + masteries can be tweaked in champion select without overwriting the saved setups.
- [U-433] Skill charges (like LoL ammo skills).
- [U-434] Pillar raise and alike: more visible; knock up only enemies (self / allies not); the caster is rooted 0.3 s on cast for such skills; clearer ranges / hitbox display for every skill (e.g. Lift and Throw).
- [U-435] Walls are neutral: the owner and the own team damage them too. A skill option to pass through walls without damaging them.
- [U-436] Drawing skills: better range display, thinner walls; the creator's team sees them at once (no vision needed).
- [U-437] The other earthbending Q skills asked before, and other wall / structure-making skills.
- [U-438] Wall cracking must be visible with HP, natural walls too.
- [U-439] New terrain (natural walls, trees growing back) pushes stuck units out to the closest free spot (skills that trap on purpose excepted).
- [U-440] Elevation stacks additively (1 + 1 = 2 where they overlap), each part with its own timer.
- [U-441] Host a server in the local LAN network.

## 38. Round 16 (2026-10-30)

- [U-442] The two copied champions still did not appear in the pick list.
- [U-443] Every wall is rotatable: its angle follows how it is cast. The map's own walls form natural shapes like real rocks / walls.
- [U-444] Recharging skills (cooldowns / charges): a better, more accurate, more informative animation (like LoL).
- [U-445] The music is mixed oddly.
- [U-446] Whole-screen graphic glitches: important — search deeply for the cause.
- [U-447] "Quick cast all" as a button on the bottom bar next to the autoattack switch, with its own key (N).
- [U-448] Non-benders: no Q to switch to a magic stance; they get a magic stance with a WHOLE SET of skills from the cosmic event at 60:00, with the stance switch.
- [U-449] Practice: bots get random champions (not the same teams every time).
- [U-450] Quick cast must handle the new skill mechanics (source first, drawn, steered …).
- [U-451] Skill previews show every part of a skill (e.g. the burning ground of a fire cone).
- [U-452] A HOLD key for quick cast (e.g. holding the level-up modifier + the skill when there is nothing to level).
- [U-453] The range view (` / Ctrl+`) also shows the hitboxes of visible skills (own and enemy).
- [U-454] One unified game (every system on), with an easy switch to only LoL-like or only Dota-like code — or rather: a choice of GAME MODES (a different thing).
- [U-455] Fix the new map: it should be a unique place of its own.

## 39. Round 17 (2026-10-31)

- [U-456] The Aatrox copy must play like LoL Aatrox: a model, the real skills, and its W (game key E) must really PULL. General engine parts for it: multicast casts with their own shape / size / damage / sweet spot (stage1..3), chains (tether → pull + second hit), skills usable during another cast (free_cast), transformations (Transform: attack %, healing %, speed, size).
- [U-457] Passive procs (and every similar passive) show their own cooldown on the P icon (sweep + seconds).
- [U-458] Multicast skills show clearly which cast is next (pips + the big number) and how long the window stays open before the skill goes on cooldown (a ring + seconds).
- [U-459] Skill visuals are tied to the exact code hitboxes for EVERYTHING, with programmable extra steps (colour, fill, glow, trail, start / impact flash, particles, ground mark) — universal, set per skill (vis.* keys).
- [U-460] Own champions get models from their .champ file (model.body / height / weapon / extras / accent) — Aatrox: winged darkin with a greatsword.

## 40. Round 18 (2026-10-31)

- [U-461] Sweet spots must be VISIBLE: in the range preview before the cast (normal, not quick cast) and on the skill after the cast — for every skill, every cast stage (e.g. Darkin Blade cast 3 = sweet spot in the middle).
- [U-462] Skill shapes are geometric rules that can be combined / configured (more shapes: line, ring, arc, rectangle …), with easy standard templates for building new champions. Champions only hold VALUES; every mechanic lives in the core engine (unified LoL + Dota + own mechanics).
- [U-463] Crit stats: crit chance and crit damage (default 0 % and 175 % of attack), shown only for champions that can use them; the LoL / Dota copies use these defaults.
- [U-464] More power stats: (b) non-elemental magic skills, (c) non-magic skills, (d) all skills — next to elemental power.
- [U-465] Some skills (rarely) reset the autoattack timer when used.
- [U-466] Hearing sense: a unit that does not move is never heard; range = 50 % of the full day vision.
- [U-467] Whole-screen graphic glitches still happen sometimes.
- [U-468] Aatrox Umbral Dash (game R): its passive omnivamp is missing — a general "while learned" passive stat on any skill.
- [U-469] One massive lag froze the game / server — must never happen.
- [U-470] Every rank-scaled value (e.g. the slow duration of Infernal Chains) can grow per rank, and the extended tooltip shows every scaled value as base + growth and what scaled it.
- [U-471] Umbral Dash goes through minions and walls (a general dash setting).
- [U-472] Aatrox's ultimate does not slow: it FEARS minions away. One single ultimate on T; Y gets a totally random skill. Fear is a League of Legends mechanic.
- [U-473] Omnivamp, spellvamp, lifesteal, on-hit mechanics (and fear) all exist in the game code, in one League of Legends mechanics section.
- [U-474] Silence belongs to the League of Legends mechanics. Own mechanics: an effect that disables bending (per element: fire / water / earth / air) — bending skills AND bending autoattacks; silence = all skills, also non-bending; disarm = no autoattacks and no non-magical weapon skills; one for both kinds.
- [U-475] Ability power, magic penetration and % magic penetration in the engine, under the League of Legends section.
- [U-476] A Dota 2 section: the stats, resources and mechanics of Dota 2 that the engine did not have yet.
- [U-477] Update the GitHub repo after all is done.
- [U-478] Buyback, courier, neutral items, Aghanim (scepter) upgrades, talents, invisibility + true sight, glyph: map / game-mode features, turned OFF by default. The 3 LoL items exist only in a modified game version, with their assets tied to the version file and its resource pack.
- [U-479] Resource packs can be mixed like in Minecraft: an ordered list; for the same file the first pack in the order wins.
- [U-480] Bug: Aatrox missing from the own champions (the random Y skill broke the non-mage kit rule; the file was refused silently). The parser now names the reason.
- [U-481] Aatrox's World Ender increases ALL healing (also the omnivamp of Umbral Dash): in the LoL section, "healing received" raises healing from any source.
- [U-482] Non-mages may scale with ability power too (Aatrox scales with nothing magic). LoL-modified stats: skill power (ability power for non-mages only) and magic power (for mages only). Every number can be written as a formula (+30 %, −20 %, ×1.5, +40) — in edits, item effects, anything.
- [U-483] Anything from the setup system (keystones, trees, shards, classic runes, quintessences, masteries) can be added / modified / removed by a changed game version; test changes in the test version.
- [U-484] LoL: self-healing % (heals only done by yourself) and heal & shield power % (mainly support items); LoL polymorph with the exact LoL combination. LoL-modified: buffing increase — EVERY buffing effect (heals, skill damage buffs, jungle buffs and their effects, shields / damage / on-hit / item buffs given to allies …).
- [U-485] Add the Runeforge Aatrox mod (free to use) as an Aatrox skin.
- [U-486] All of Aatrox's animations from the mod, and every animation kind configurable in the base game engine.
- [U-487] Crash on both computers at ~6 min (LAN) + glitches + lag: the server wrote the wall part of a snapshot in another order than the client read it.

## 41. Round 21 (2026-11-01 … 11-04)

- [U-488] Ping and FPS on screen (Options: on / off); Graphics: FPS limit; quality settings for bigger-resolution models (today's = the lowest); smoother animations (more frames; today's = the lowest).
- [U-489] Taliyah W (game key) glitches the game when it hits nothing.
- [U-490] The whole game lags for a while, then recovers (not only graphics).
- [U-491] Companion: the caller moves freely while it comes, can cancel it any time; 3 min cooldown from the moment it is called (also when cancelled).
- [U-492] Damage like LoL: pre-mitigation, post-mitigation, mitigated, pre-penetration damage; true damage (ignores all defensive stats) in every combination; absolute damage (also ignores damage-reduction effects).
- [U-493] CS shown at the top; Rage → "Fire Rage", Fuel → "Fire Fuel".
- [U-494] A camera lock button (key U) on the bottom bar next to AA / QC.
- [U-495] Death: the body lies on the ground (last frame of the death animation) until respawn; dead = untouchable, cannot act. When the death timer ends the companion comes to the body (+50 % speed, no cooldown) and carries it home; every death timer −3 s.
- [U-496] Vulkan only (maybe the screen glitches).
- [U-497] The second map has no own graphics: every map gets base graphics made from its hitboxes, replaceable by resource packs.
- [U-498] Sky power as a clear modifier per champion with elemental damage anywhere in the kit (also when gained later): moon for water, sun / comet for fire, the 60:00 event for every bender; Alt shows every modifier — any tooltip expands with Alt.
- [U-499] Installation scripts for every system; custom skins / champions must work from the GitHub repo (the Aatrox skin did not load on the laptop).
- [U-500] Host the server on the public IP (router: TOTOLINK) and put the address (IP:port) on GitHub as a .txt.
- [U-501] Back to game development: more advanced graphics steps and a Vulkan-only graphics engine.
- [U-502] Graphics quality = resolution only: the original is the highest level, the lower ones are scaled-down (more pixelated) versions of it; everything matches. A whole Effects panel: None / Low / Medium / High, or each effect by hand. Animated water and lava.
- [U-503] Skill particles (sparks, smoke, embers …).
- [U-504] Real 3D art for champions, as good as LoL or better; skills too. (Real shadows + more directions: removed from the plan.) Check for graphic bugs.
- [U-505] The hitch at the match start: found (model sheets decoded on the main thread, also mid-match) and removed; deep check of the Vulkan display.
- [U-506] IP addresses can be copied in the game menu.
- [U-507] Practice tool only: developer view on Ctrl+Shift+D + a small DEV square next to the AA / QC / CAM squares.
- [U-508] Bug hunt: graphics, effects, interactions, systems, skills, statuses; a knock-up animation; everything in the engine; Polish for everything not translated; push.
- [U-509] Halny router (http://192.168.33.1): look for the public IP option and switch it on.
- [U-510] **Champion maker app:** base hitbox (tied to the model), skill generator with every way to change a skill: shapes (square, rectangle, circle, round shapes, triangle, cone, anything), change with time, sweet spots (edges / centre / custom), type, element or other modifier, crowd control, projectile or not, ALL mechanics of all champions and systems. Test-load a model from files, pick its animations, sounds, effects and view them. Very easy, simple, intuitive. Set all stats and key places easily. Output goes to the custom champions. Very detailed hitbox animation even in the most basic skillshots. Skill graphics match the hitbox size; loop or scale gradually with the cast time and skill length. Wall, resource and terrain reliant skills selectable intuitively. In the build next to everything else; also opens from the game's start menu.
- [U-511] **Separate server exe:** hosts only, without the game and without joining as a player, with all existing server settings, connected to them; its own language setting.
- [U-512] Polish locale covers EVERYTHING, also the tool and the server. Voices get their own language version (may be made locally, replacing existing ones).
- [U-513] **MUD:** own graphic; forms when water on the ground dries into the ground (water source down to 50 %). Mud gives: water (50 % less than water on ground), earth (fully accessible), MUD (a resource for both water and earth benders). Shallow water is a source of water, earth and mud and keeps its shallow water look. Fire on mud instantly turns it into normal ground.
- [U-514] **Fire lights bug:** they often last far too long and chaotically. They must imitate the remaining fire on the ground that slowly disappears, giving some more vision where there is little.
- [U-515] **Time:** new moon exactly at 25:00 so the eclipse is realistic; the game starts at the beginning of the night; the comet moves to 29:00.
- [U-516] Bug hunt in both graphic systems and the engine, skill code, each graphic and animation that could cause game-wide glitches, skills that could cause lag or bugs: fix without changing already set logic. Then push everything.
- [U-517] **Practice tool sizes:** `_` (minus) makes smaller, `+` makes bigger, for skills and for the model: temporarily (just to check how it turns out) and saved as a setting, an easy way to grow a skill gradually from its existing shape.
- [U-518] **Map maker / editor** on the same principles as the champion tool: everything about a map can be set; loads existing maps; saves by default as new, or overwrites. Its own program and also in the game's start menu.
- [U-519] The champion maker too: loads existing champions; saves by default as new, or overwrites.
- [U-520] Do everything else in the plan that was not done, to the end, without stopping.
- [U-521] **For later:** the original map's graphics in much better quality, adjustable with the same kind of levels as champions; coming settings: allow / disallow animations and effects, own effects of any kind; then look for bugs again. Champion icons and splash arts in higher quality, more original, less sloppy. Everything made locally.
- [U-522] Hitboxes must not show as circles lying on top of each other: one clean, unified shape of the combined parts.
- [U-523] **For later (after the current work):** fire heat levels as a mechanic: each level has its own graphic and its temperature changes its physics; 9 colour levels with shades matching the heat: red 600, red 800, orange 1000, yellow 1400, white, blue 2000, blue 2500, blue 3000, blue 3333 (°C). The basic level for today's fire is orange: adjust its graphics and physics. Fire sweet spots may have different heat levels in some abilities, looking clean. Better graphics for all skills, the same way as other things in the game, with settings under the champion graphics in the graphics settings. Temperatures given: red 600–1000, orange 1000–1200, yellow 1100–1400, white 1400–1600, blue 1500–3000+.
- [U-524] **After the previous tasks:** waterbending with ice: an ice dash that attaches to a wall of any kind or to a champion and pulls the caster towards it, like arms of water; the other way too: grabbing a champion with water CC (in the series: Korra's father pulling her up, the armless Red Lotus waterbender moving freely). Metalbenders with metal tools do the same (the Beifong police). Water, earth and metal benders can PIN someone into a wall with their element: a CC usable only near walls; it first moves the champion fast towards the wall, then gives the CC; during it: displacement + airborne. CC stacking kinds per skill: stacks the time of the same CC / refreshes the time / refreshes only if the new one is longer. League of Legends sleep (like Lillia and Zoe) and fears of every kind under the LoL part of the system code. Update everything connected: the champion maker and skills, graphics and effect animations for what is new; bug checks in engine and graphic display; locale; GitHub. Make everything work well on Windows and macOS as it does on Linux, then update GitHub again.
- [U-525] **For later:** anything missing an effect, sfx or sound gets one; sounds improved with the existing tools to the best quality, each one can be made; missing models for champions and custom champions; a basic texture pack replacing the auto-generated files, and an alternative texture pack for the map; a texture pack can change anything: map visuals, sounds, animations, animation scripts. Versions downloaded from a server stay well synced with clients and are saved as a new own snapshot named with the server's name and the time: "servername v1 DATE", when the server's content is new "servername v2 DATE"; nothing changed in the packet: no new version.
- [U-526] Public IP 188.191.207.97 goes in the address file on GitHub (it was already there); when all is done push everything and copy the whole game with an install script to the pendrive called Ventoy.
- [U-527] **Maps:** mud as a terrain of the map (swamps).
- [U-528] **Map maker:** more symmetry axes than the team mirrors: more configurations.
- [U-529] **Champion maker** started from the game opens inside the game window, like the map maker.
- [U-530] **Start menu:** buttons are placed unevenly: logical, even spacing.
- [U-531] **Champion maker:** change the angle of looking at the model.
- [U-532] **Map maker:** change the angle of viewing the map and set it as the map's default; "my side is always at the bottom" should be configurable too.
- [U-533] **Skill creator** even better.
- [U-534] **Autoattacks:** only blue fire is listed: list all fire colours, named Fire - Blue, Fire - Orange and so on; the element stays fire.
- [U-535] **Two more creators:** loadouts and items. The champion maker can also change the own Q and design F and G.
- [U-536] **Model size:** changing it breaks skins and animations and the model can be out of sync with the hitbox. Only the hitbox size changes; the model size only with a special setting. Shape comes first: a way to DRAW any hitbox of units or skills.
- [U-537] **Host server:** only the port can be changed: also the address it uses, with an option for the public IP.
- [U-538] **Hitbox area of skills:** adjustable visually too, like a skin for it; only dev mode shows the original sizes.
- [U-539] **Aatrox W** knocks up only on the sweet spots, not on every hit. (Its animation is really good.)
- [U-540] No improvement seen on the Aatrox model; improvement seen on the characters made here.
- [U-541] **Jungle monsters and minions:** still the old graphics; update graphics, vfx, sfx, animations to the quality of the rest; they should be tweakable like other things.
- [U-542] **D key** does not autoattack neutral jungle monsters.
- [U-543] **Companion:** a small weird behaviour when it fast travels.
- [U-544] **Base map:** a much nicer, more logical plan.
- [U-545] **Autoattack lines:** ranged minions and others do not show them; those stay in developer mode.
- [U-546] **Structures, minions, monsters, epic monsters:** an option to use skills and to be set like champions: they are just bots using the game's mechanics.
- [U-547] **Items and builds, any browsing of items:** sort by the amount of stats and by gold efficiency, of the whole item or of selected stats.
- [U-548] **Champion choosing menu:** in the lobby show my own champion's model in the middle, allies' champions at the sides and behind.
- [U-549] **Replay tool:** many options, with all the functions of the League Director tool (a modded tool for LoL replays): camera, what is shown, timeline, sequences. **Practice tool:** camera options for a while, a reset to normal, and changing the perspective the same way as in the replay tool.
- [U-550] **Arrow control:** arrows move the champion; up + down together = S; two arrows = diagonal (like W+A, W+D, S+D, S+A).
- [U-551] **Control by micro movements of the face** (off by default, every part configurable, sensitivity in degrees): head up / down / sideways = the arrows; mouth open = S; both eyes closed 3 s, or 3 s after coming back from out of frame = reset of the base head angles; moving the head sideways (not turning) from the base position turns the base directions; diagonals too. When it is off the tracking process does not run. The camera is chosen in the settings.
- [U-552] **Camera like Smite**, first person too; an option where the map turns instead of the character's base directions; moving the head sideways stays in sync with the camera. To turn the look with arrows: up + down + left / right, or S + left / right.
- [U-553] **Voice chat modes set per server / game:** team, proximity (by position on the map, like the LoL mod with Discord), a shared channel; proximity + team radio together, the radio starting and ending with a walkie-talkie sound. Microphone off / on / push to talk / when the camera sees me speaking. Mute each player on Tab (voice, text or both), own volume per player like Valorant.
- [U-554] **Voice and tracking in processes of their own**, on another part of the processor if possible, on the server and the clients, so they never lag the game.
- [U-555] **Casting only where the eyes literally look:** on by default in first person, off by default in third person.
- [U-556] **Graphics like the video** (water bursts of white foam, a water ring at the feet, ice crystals rising, ice sliding): one more quality step with realistic elements; inspiration for animations and skill types; waterbenders slide on ice.
- [U-557] The shiny particles around any magic element are weird and unnecessary: away.
- [U-558] **Reference for the highest graphics level** (videos of bending from the shows and fan animations): skill animations like that live in the **resource packs**; the base game stays the simplest animations over the hitboxes. The videos also show **how the body moves while casting**.
- [U-559] **Graphic style** to come close to (three linked videos).
- [U-560] **Companions:** pictures of riding animals (sky bison, polar bear dog, shirshu, dragon, komodo rhino, mongoose lizard, cat deer, big lynx-like cats) as reference for better companion graphics.
- [U-561] **New earth skill:** twisting the ground around (displacement by turning the ground), not in the game yet.
- [U-562] **Stormy parts of a map:** natural lightning now and then, at a random place and time inside a chosen area, in a random direction.
- [U-563] **Idea: a robot tank champion** (from a video of a mecha tank).
- [U-564] **Dark spirits** (reference video) for the aggressive jungle monsters, or a monster-based champion.
- [U-565] **The comet** (reference: the comet seen at Ba Sing Se): how it looks while it is there.
- [U-566] Another video file of bending (Downloads/3464f0acf45f01fe88b948b59d677868.mp4).
- [U-567] **Control by hands** (body movements seen by the camera), on / off; on by default when control by the face is on. **Hands up:** the fingers of the left hand from the thumb = Q W E R T (skills); of the right hand from the thumb = A D F G B. **Hands flat down (and moving):** the left hand's fingers level up those skills; the right hand's fingers from the thumb use items 1 2 3 4 5.
- [U-568] **For later:** other hand gestures. **Experimental mode (off by default):** gestures of both hands, like the moves of benders in the Avatar world, only cast the skills (bending), levelling is automatic.
- [U-569] **First:** with "target champions only" OFF, minions are not targeted correctly.
- [U-570] **First:** some minions still show lines instead of animations outside the developer view.
- [U-571] **First:** any server can be set up as a practice tool game: every player gets the practice tools. Options list every practice tool shortcut (adjustable) when it is a practice game. A button to reset everything to the defaults, and one per section.
- [U-572] Bugs and graphics: rare lag (ping jumped to ~100 with much action at once); the ping slowly grows by about 1 ms (progressive slowdown); check every mechanic and combination; graphics maybe not all in place.
- [U-573] **Better bots** (the logic is old and basic).
- [U-574] **Classic recall** (like League of Legends) as a map setting.
- [U-575] **Summoner spells for F / G** in the League of Legends version of the game, working exactly like League's.
- [U-576] **Circles:** the red circles around minions (and any other circle) are not visible outside the developer view (if they have a function they stay in the developer view).
- [U-577] **Map maker:** adjustable map size, standard sizes to pick, size by typing or dragging. **In all makers:** numbers can be typed, not only dragged.
- [U-578] **Map settings:** sky events, day / night, vision range, vision shape … all adjustable in the map maker. Priority: game version changes, then map settings; a game version can list changes for chosen maps.
- [U-579] **Skill combinations:** two or more skills pressed together (window per combination, adjustable; order may matter: W E and E W differ). Example Aatrox: R and W (dash) together in any order in a long window, the hitbox movable until it hits the ground.
- [U-580] **Skill queueing** like League (on by default, a switch on the bottom bar with a key): the next skill pressed while one is cast goes right after it, unless another action (moving, another skill) interrupts.
- [U-581] **Casting out of range:** cast at the farthest point in the same direction (on by default here), or walk into range first (the other way); for every skill that can; a switch on the bottom bar with a key.
- [U-582] **Pathing:** go around the bodies of other units that cannot be walked through, like walls (unless the unit may walk through them). Paths only on the minimap, not on the main map; a click animation on the spot; allies' paths very faint; in the developer view also on the main map; with ` held faintly visible, otherwise not.
- [U-583] **The scoreboard is missing.**
- [U-584] **Spectating everywhere** (even practice: watch bots). Spectator: gold difference, boards, time like in replays, the replay director's camera options and reset, smoother zoom (adjustable), max zoom-out option in the normal game, spectator / replay shortcuts in Options.
- [U-585] **End-of-game graphs:** a whole team, not only players. Average level on the scoreboard in replays / spectating with two decimals (1.05).
- [U-586] **Loadouts visible:** on the loading screen hovering a player shows runes (a key shows everyone's); Q / F / G under the splash arts; in the game a button on a selected enemy shows their loadout on the side (stays even out of sight, until clicked off), with icons, summary of stats and effects; the selected player's tooltip stays until another action.
- [U-587] **Match history** instead of Replays: run the replay from the list, a button for the details like the post-game screen. Post-game also shows loadouts and unique rune effects (damage thanks to them, highest value, times used, gold, XP). Server matches and other versions are included; servers gather that data too.
- [U-588] **Margonem-like mechanics:** a chance for any effect of any skill (X % chance for an effect); items and loadouts can give such chances like a stat. Evasions: evasion, skill evasion, elemental evasion, non-elemental skill evasion, CC evasion, autoattack evasion, elemental autoattack evasion, ranged attack evasion, ranged elemental attack evasion, melee attack evasion. **Unavoidable** (nothing blocks it: all, part, the CC …); something even higher avoids even unavoidable (as if gone from the map). **"Very"**: all damage, CC duration, CC ×2. Criticals: very critical, critical skill damage, critical CC duration, critical CC, critical CC effect, critical damage, critical autoattack damage, critical critical-strike damage.
- [U-589] **League-like: stasis** (the look exactly like League's, the most intuitive).
- [U-590] **Critical skill damage stat** (like Smite): per map rule, per champion modifier, per item, added or fixed. Some skills cannot crit, or have their own modifier (sweet spots can crit too). **Priority of global rules** (e.g. crit damage): 0 game version per champion, 1 game version, 2 the champion's own values, 3 the map, 4 the game. "Very" for all of it.
- [U-591] **Disallowing stats and mechanics** per map, per version, per version of a map: not shown, not available, not working at all. Now: allow the base game, disallow the rest; a version "elemental + LoL" also allows the unique LoL mechanics. Select whole sections, or expand and disallow single stats / mechanics (even base ones). Interactions between skills and other missing things become options in the champion maker.
- [U-592] Then a bug hunt again in every part, especially systems, graphics and engine.

---
*Hubert continues editing the plan later — new ideas get the next free `[U-xx]` number.*
- [U-593] 2026-11-09 · "dodaj także installery dla linuxa windowsa macos, instalujące najlepiej jak się tylko da grę i w każdej wersji jak w każdej grze żeby była aplikacja z ikonką klasyczna i opcja dania skrótu do gry na pulpit, i oczywiście żeby wszystkie działały między sobą z wszystkim bez problemów zrób to po tym jako ostatnie jak zrobisz wszystko i zaktualizuj repo na githubie" — installers for Linux, Windows, macOS: the game installed as an app with its icon, an option for a desktop shortcut; all versions play together (same protocol); done LAST, then the GitHub repo updated.
- [U-594] 2026-11-09 · League section, effects: **execution** (Urgot R threshold; Aurelion Sol E threshold in the middle of the skill), **cooldown resets**, **cooldown reductions**, **after a kill / after taking part in a kill / within x time of taking part**, **eating someone** (like Tahm Kench's current R).
- [U-595] Aatrox (custom skin data, local only): use more of his animations if missing — the pack should hold a lot of them, even his skill animations; easy to change in custom texture packs. Keep the order of rules.
- [U-596] Improve the game lobby, skins, champion select; improve the creating tools.
- [U-597] (after the current ones) Models: the best graphics, effects and animation quality the system can do; try the Aatrox source at higher quality to find the limits. **Animation refresh rate**: skills / animations look low-Hz even at 240 FPS (240 Hz screen) — the animations' own rates should match the best settings and adapt to the FPS.
- [U-598] **Break at about 50 % of the usage limit**, as measured and shown in the occ-box harness.
- [U-599] Core mechanic (also League-like): skills that **stay on the ground** like Olaf's Q: either passable by everything (a small/mid stone) or an unpassable hitbox for a time; **pick up** by walking over it or with a certain skill.
- [U-600] **Pulling towards** as a common engine mechanic (if not there yet).
- [U-601] Champion creator: dashes / flashes / teleports show the **movement animation** toward the direction, with only a thin line on the hitbox and the end direction.
- [U-602] **Conditions (if)** on any mechanic: e.g. Lee Sin Q1 hit → may recast Q2 → dash to it, extra damage on arrival. Any existing mechanic can be a requirement for something.
- [U-603] **Marked ground** (like Taliyah's Q worked ground): a faintly marked area with its own look and range, a light texture change seen by everyone who saw it, an expiry (fixed or scaled), with special effects on certain skills.
- [U-604] **Taunt** in the base system.
- [U-605] **Charm** under the League section (not in the base version).
- [U-606] **Fear and Panic** with their own paths: fear = away in an almost straight line, panic = zig-zag but away.
- [U-607] **Criteria everywhere** (like Cassiopeia R: facing toward → different effect): hit by something, champion type / group, ally champion combos, time of day / event, level thresholds; **scaling** by moon phase, number of hits, level … Do not repeat what exists; inspect existing mechanics code: fix repeats, no dead code.
- [U-608] Structures (towers, nexus, inhibitors) look 2D and **jiggle / shake**, mostly with the camera centred on the champion.
- [U-609] Still **cannot hit minions by clicking** (treated like walking into a wall): treat them like champions (but as minions); **allied minions must not hide enemy hitboxes** — only enemies can hide their allies.
- [U-610] In-game menu: the **buttons do not fit**.
- [U-611] Better **stone** graphics on the map; **more stone walls, fewer trees**. **Iceberg walls** at the poles (a new terrain object), working like walls / trees and regrowing with time (fastest trees, then icebergs, then stones).
- [U-612] League section: **shield breaking** (destroy 100 % or a %; now, or a debuff that destroys / lowers shields gained), also as an item effect with trackable numbers; **healing cut** debuff as an item stat / skill: healing (without regen) and health regen cut separately, both trackable.
- [U-613] **Health regen items**: flat, % of base, or % of total.
- [U-614] 2026-11-09 · Big mechanics list (do not repeat what exists; sections as given):
  - **League section:** damage debuff like Exhaust; omnivamp %, life steal %, spell vamp %, physical / magic / true damage vamp and spell vamp %; on-hit effects + stats on items; items that let on-hits work on skills; chains like Statikk Shiv; double hits like Guinsoo; entering a dead champion (Viego R); stealing an ultimate (Sylas R); Charm; brittle; Ornn-like item upgrades (both kinds); Neeko-like disguise; Zoe-like picking up spells; dash to an ally; Renata Q/W/R; Sejuani passive/frost; Samira passive/W/R; Ryze R / Twisted Fate R (one person) teleports; TF card picking; Senna, Sett, Shaco, Akshan, Shyvana, Sion, Shen, Udyr (new), Twitch, Veigar cage, Viktor (new), Vladimir, Volibear, Zac, Bard, Zeri, Nilah, Maokai, Lissandra, LeBlanc, Kai'Sa, Galio (old and new), Fiora, Ekko R, Corki (old package), Camille W, Cho'Gath R, Aurora, Azir, Bel'Veth, Annie, Akali, Illaoi tentacles, soul taking (repeat part of damage), Soraka / Warwick low-health ally/enemy effects, Swain R — their unique mechanics replicable.
  - **League + Dota:** Yuumi / Io attaching.
  - **Dota section (all Dota mechanics behind the Dota flag):** skill stealing (last cast, any non-ultimate, or any incl. ultimates if set); disabling all passives (break); random damage / effects; old BKB / skill damage reduction for a time.
  - **Smite section:** its unique stats / mechanics not listed anywhere yet.
  - **Core (everywhere):** item actives that work like skills; tracking previous positions / walked paths (e.g. recast grows a wall along the walked path); trails like Singed Q; flip (Singed E) displacement; areas that forbid dashes etc. (Singed W, more customisable); catchable things (Draven axes: lies on the ground for a time, passable hitbox), holding something for a time; attacks split into several hits or merged (2 hits as 1 × 150 %, 1 auto as 3 × 35 %), changing / dividing the element of autos (an Avatar marksman); stacking charges with conditions; immunity to all / chosen cc / cc groups; damage reduction from a source / chosen sources / groups; skills that summon own minions (spirits, animals); walkable shield walls like Braum E made of anything; a projectile wall (Wind Wall) with a fitting name, walls blocking chosen skills / groups / autos; frenzy (self-taunt to the closest / chosen / champions first), Briar-like; traps (expiry, visible or invisible, any skill-like effect when triggered); wait mechanics (Camille Q); invisibility, unhearable, not sensed, detection; transformations (Gnar); upgrading skills with items in the shop and an own currency (Gangplank); giving gold as a skill; things left on the ground to explode later, waiting changes the skill (Gragas Q); heavy projectile autos (Graves); push everyone out (Gragas R) or into the middle; Skarner R (new); untargetable / invulnerable areas (Gwen W); temporary bushes (Ivern W); chained skills (Jarvan E→Q), skill interactions (Jayce E→Q); switching auto modes, ammo-based modes (Aphelios); three-hit passives, passives tied to skills with stacking windows; isolated target effects (Karthus Q); empowering the next skill(s) (Karma R); blocking all damage (Kayle R); undying (Tryndamere R); entering someone (Kayn R) and picking where to leave; passing through walls / chosen wall types / trees; armour shred flat and %; ally-triggered marks (Leona passive) with a chosen trigger; kick out (Lee Sin R) knocking up those on the way, with or without dead bodies, moving dead bodies; revive at base or where one died; attack-speed, attack-damage and cooldown debuffs; Mel W (old/new); auto range up flat / %; vanishing for a time (Master Yi Q) and picking where to come out; buffs for N hits; repeated damage later (Yone E, Zed R); range through walls; more XP / less XP sharing loss; spell shields (all or chosen spells); skill blocks (Pantheon E) every way; an Orianna-like ball (both systems); pinning to a wall (stun if it hits a wall, as a condition); base directions (Poppy R); Qiyana W (take an element from the ground at the cursor — good for Avatars); damage to walls; sight debuff (Quinn Q); stealing armour / any stat (stacking or once, flat or %); abilities inside bushes, attacking bushes; stats only for ranged / melee; Rengar-like empowerment; Rumble-like heat as its own resource; refunding cooldown by a flat time; skills that enable an (empowered) auto; reducing attack damage / any stat; Vel'Koz-like skills; charges that grow over time and do X while charging; per map rule whether skills hit structures; clones (Wukong); Xayah, Xerath (new and old), Xin Zhao, Zaahen, Yone R, Yorick, Ziggs, Zyra, Sivir auto changes, Rammus Q / R, Milio, Lux, Lillia, Kennen, Kha'Zix, Kassadin, Heimerdinger, Ezreal, Ekko (not R), Elise, bleeding, Brand, Anivia, Aatrox — replicable everywhere.
- [U-615] Do all of this with the existing rules order; keep the sections (core / League / Dota / Smite); and check the code for repeats and dead code (U-607).
- [U-616] 2026-11-09 · Option (Options, default ON): autoattacks and targeted skills also pick a unit by its **picture** (the drawn model counts as a hitbox for picking).
- [U-617] 2026-11-09 · **Shop as a clickable building** like League: stands at the side with its own picture and a clickable "hitbox", with a set range (not the small square on the map as now).
- [U-618] **Dashes and units / terrain:** most dashes pass through minions, some cannot; some pass through terrain, some cannot — any kind or chosen ones (check what already exists).
- [U-619] **Shop:** an undo-sell button; a Recommended section like League's; items sorted by stats or by class like League, or both.
- [U-620] **Auto-buy on / off per item set** (based on the selected item set).
- [U-621] **Partial / full skill cooldown resets** with an if-condition (something has to pass).
- [U-622] **Marks over champions** shown graphically when something hit them (e.g. Lee Sin Q1), which other skills can consume; visual signs of effects around champions possible in code, animations and graphics.
- [U-623] **Accept the match** on servers like League (on by default): a found lobby must be accepted. Option (default yes) to end the champion select if someone did not pick in time; can be turned off: the time stops at 0 and the player who did not pick can still pick.
- [U-624] **Any stat increasable by %** (attack +10 %, lethality +10 % …) in a calculation order that conflicts with nothing; **check the order of all stat calculations** for bugs or unintended overpowering.
- [U-625] 2026-11-09 · At the very end, after everything: a folder **laptop-moba** on the Desktop (~/Desktop/laptop-moba) with all the project files copied there, ready to install straight from it.
- [U-626] 2026-11-10 · **Every stat has its own icon, and every thing in a loadout too** — the standard wherever stats show: items, champion stats, the death recap, scaling. Stat icons: small, partly transparent, one light colour (like League of Legends' stat icons — the user's example: a cream axe on transparent for attack damage).
- [U-627] 2026-11-10 · Clicking a **champion's animation / picture** (like minions) also targets them for targeted spells and autoattacks.
- [U-628] **Targeting someone follows them** (the champion keeps chasing the target), for every kind of attack order, attack-move too.
- [U-629] **Sizes:** all structures wider and bigger, both the picture and the hitbox ×2; minions ×2; characters (champions) ×3; jungle monsters ×3, and those whose picture does not match the hitbox get fixed.
- [U-630] **Animations are cut off** by an invisible barrier: a spell / emote / any animation must be drawn as far as it goes, never cut sharply.
- [U-631] 2026-11-11 · (sizes are nice.) **All structures on the map are 3D, not 2D**: 3D models like every other object and unit.
- [U-632] **Autoattack / skill animations start from the hitbox itself**, which looks odd: the start point must be where the skill logically starts (e.g. the height of the hands in the animation).
- [U-633] **Minions hit: a white dot** is still shown (a placeholder left from the old white lines): only in the developer view without textures; otherwise a proper being-hit animation.
- [U-634] 2026-11-11 · **Bushes** must be easy to tell from trees and look like long grass.
- [U-635] **Control by expressions measured by the camera** either still does not exist (for the user) or must be improved; and the user can pick which camera is used for it.
- [U-636] 2026-11-12 · **Champion select is buggy**, especially the loadout details part; **lags and bugs when changing the picked champion**. Find and fix all of it.
- [U-637] **The other camera modes show different graphics** (old 2D images) instead of the same 3D objects: it must be exactly the same world, only another camera angle — every 3D object stays truly 3D from any direction.
- [U-638] **Map: swamps and volcanoes** (they do not exist yet) — places for mud and lava bending. **Rain in storm places is a water source** for waterbenders.
- [U-639] **Aatrox at the highest quality possible**: the new model sizes allow much higher quality of the model and of his skillshots; his skillshots are not shown properly yet, especially the hitbox texture. (Local-only pack.)
- [U-640] **Element interactions: a clear formula and rules**, intuitive, different for own skills, an own skill with an ally's, and against an enemy. Own / ally combinations have 4 levels — every skill still deals its own damage, nothing disappears: **minimal** = only spreads the effects (the generic bonus effect of the interaction); **weak** = + the generic bonus + 5 % damage per ability in the combination; **medium** = + 10 % …; **strong** = + 20 % …. Exact skills, or exact skills of chosen champions with synergies, can have a completely unique outcome. Own interactions only for Avatars and Dark Avatars; when not set in detail they work like ally + ally; they can have completely different outcomes when combined with their own things.
- [U-641] Under champions, a tool for **combined abilities** to code them properly alongside the existing abilities.
- [U-642] Look again for engine quality bugs, lags and bugs everywhere, to be even more sure everything works right.
- [U-643] 2026-11-13 · **Bushes** way higher and covering more area.
- [U-644] Units inside bushes are drawn **less visible (about 75 %)**, like League of Legends.
- [U-645] In the other camera modes much of the graphics glitches — maybe because there is no sky: add a **sky** that matches the moon cycle, the sun's movement, the comet … driven directly by the game's sky code, so it is always right.
- [U-646] Make sure there are no graphic bugs of any kind.
- [U-647] **Champion select**: the champions must be animated and much bigger — now small, like an old version, no details, low quality — the best possible graphics with their animations.
- [U-648] Do everything planned now and before — everything ever asked must be done, no "not yet done" leftovers.
- [U-649] Adjust the **height of trees, rocks, glacier / iceberg walls** etc. to match the enlarged units.
- [U-650] **Autoattacking from inside deep water** is impossible, unless a certain type of autoattack can do it.
- [U-651] **Minions never consider going into water** on their main way.
- [U-652] The **shop looks very 2D** and jiggles oddly.
- [U-653] Minions occasionally **get stuck near structures** while walking.
- [U-654] **Out of range** does not work at all for Aatrox (no change on / off) and only for a few abilities of others: a universal setting for all kinds of abilities, or set in detail per ability in Options near the quick cast options.
- [U-655] **Death recap**: also how much damage I dealt before being killed (to the killer and others); the damage taken from each player can be selected (who did how much — for the assists).
- [U-656] **Own versions of every item** from League of Legends, Dota 2 and Smite — adjusted to the main game system, and for the other game versions (sections).
- [U-657] **Dota section**: secret shop with its special items; courier mechanic and courier shortcuts; dropping items; attacking own minions and denying; Dota's odd item interactions; jungle special items; things to pick up from the map; odd special item uses; anything only possible in Dota goes in the Dota section code. The same for the Smite section.
- [U-658] 2026-11-13 · **Lava bending has a downside**: lava damages the caster and allies too, in any form (thrown lava, lava pools / fields on the ground, lava left on the map …).
- [U-658] 2026-11-13 · **Lava bending has a downside**: lava damages the caster and allies too, in any form.
- [U-659] The **shop model glitches** from other directions; it must be a building made and drawn exactly like the others.
- [U-660] The **secret shop** is made wrongly again: the same kind of 3D object as everything.
- [U-661] Graphics still glitchy, even new ones (especially shops); their **models need improvement**.
- [U-662] Every building looks like a glitchy model; characters do not: **buildings made the same kind of way as characters**.
- [U-663] **Everything universal, under one unified system.**
- [U-664] In the current test the **FPS is much lower than expected** (the ping is improved). Everything should be improved.
- [U-659] 2026-11-13 · **The shop model glitches** whenever it is seen from another direction; it feels vector-drawn, not a standard 3D model. Everything must be consistent in the system: the shop is a building made and drawn exactly like the others.
- [U-660] 2026-11-13 · The **secret shop** is made wrongly again (hand-drawn): it must be the same kind of 3D object as everything. Rule for the whole system: every object that stands on the map is a model made through the same pipeline and drawn by the same code — no hand-drawn (vector) world objects.
- [U-661] 2026-11-13 · Some graphics are still glitchy, even the new ones (especially the shops); their models need improvement.
- [U-662] 2026-11-13 · Every building looks like a glitchy model; the characters' models do not look glitchy at all: buildings should be made the same kind of way as the characters, if that is the only way that works well.
- [U-663] 2026-11-13 · Everything should be universal, under a unified system.
- [U-666] 2026-11-14 · Building textures **shake while the screen moves / the zoom changes**; units do not. Same system as units, so it can never happen.
- [U-667] 2026-11-14 · **Real 3D, not pseudo-3D**: every unit, character, building, minion, monster, object — anything placed on the map — is a real 3D model with programmed (skeletal) movement, not changing pictures; skill animations too; ONE unified 3D system for everything. If the current system is pseudo-3D made of 2D pictures, the whole system is reworked. Champion select: no flash of the champion's icon before the model shows; Aatrox's select animation flashes frames wildly — the select screen shows the real animated 3D model.
- [U-665] 2026-11-14 · **Animations look unclean, low-FPS, with in-between states**: the animation system must not limit their frame rate — they play at the highest rate possible, matching the set FPS, with NO blended in-between states, everywhere in the local game.
- [U-666] 2026-11-14 · Even the newest building textures **shake while the screen moves, especially when the zoom changes**; unit models do not. Find a solution in the graphics system so this can never happen; buildings must use the same system as units for that; everything follows the same systems without complications.
- [U-668] 2026-11-15 · **Champion select**: in the loadout part and around it, the whole UI **shakes very fast** when the mouse moves there.
- [U-669] **The loading screen freezes** (frozen, laggy, does nothing visible).
- [U-670] **The game crashes before the match starts** (found: SIGSEGV in the 3D renderer's texture upload when the GPU had no memory left — ComfyUI was running at the same time; the code did not check failed GPU allocations).
- [U-671] Once everything is done: move every dead file — dead code, dead graphics, files with no use in the current game — out of the project into the box's work folder: work/elemental-moba/xDeadFiles/ (same relative paths).
- [U-669] **The loading screen freezes** (frozen, laggy, does nothing visible).
- [U-670] **The game crashes before the match starts** (found: SIGSEGV in the 3D renderer's texture upload when the GPU had no memory left — ComfyUI was running at the same time; the code did not check failed GPU allocations).
- [U-672] 2026-11-18 · **Combustion can backfire**: if the caster is hit by certain crowd control while casting a combustion skill, it explodes on the caster (and near allies) instead — choose for now the kinds of crowd control that make sense (e.g. stun, knock-up, silence, interrupting displacement; not slows). **Decided (2026-11-18):** the cast breaks as always, and for stun-like holds (stun, fear, hex, polymorph, sleep, charm, taunt, terrify), knock-up, silence and any displacement it also blows up on the caster and the allies the blast touches (the skill's own size and damage × the rule `combustion_backfire_pct`, default 100 %, 0 = off; nobody's kill; enemies are not hit). Slow, root, blind, freeze, mute / subdue and bloodbending only break it. Code: `kIntBackfire` (core/channel_rules.hpp), `World::interrupt` + `World::step_backfires` (mechanics/combat.cpp).

## 42. Round 2026-11-18 (the user's play test)
- [U-673] 2026-11-18 · **Champion select**: the setups (loadout) window is only partly fixed — it still **shakes when scrolled down**, especially scrolled down to the maximum.
- [U-674] **No water / ice switch** for water sources (the K key "source form"): ice and water are both water, so whichever is there is drawn from — remove the switch.
- [U-675] **Walking animation speed must match the movement speed** of the model in game (Aatrox looks great now, but his walk is far too fast for his movement speed) — for every model.
- [U-676] Aatrox's **W**: the third stage (W3) looks good; **W1 and W2 show a weird full-white graphic**.
- [U-677] The **camera lock button is bugged**: once locked it stays locked; it cannot be unlocked again.
- [U-678] The **shop has no hitbox**: units walk right through it; it must block like other buildings.
- [U-679] **Burning trees in stages**: a burning tree first loses its leaves and keeps burning (water can put it out); when it has burnt down fully it becomes a burnt-tree model that can be walked through. All of them regrow as set up; a tree that lost only its leaves regrows them much faster than a whole tree regrows.
- [U-680] **Aspects**: the loadout has **6 options to pick**; every champion has "aspects" — pick **2** of them. They change the skills the champion already has in different ways; a skill can have up to 3 variants; some aspects exclude each other, some stack. Ultimates rarely have aspects; Q and F / G are never changed by aspects (they come from the loadout); the passive can have its own aspect. **Decided (2026-11-19):** "6 options" = every champion offers 6 aspects (in a new sixth loadout tab "Aspects", the loadout had 5 parts) and the player picks 2, saved per champion; each aspect changes one of P W E R T Y through the .champ skill lines (variants of one skill share a group and exclude each other, the rest stack; an ultimate only when marked, 9 of 73 champions), switched off by the mechanic `aspects` of the allow lists. Code: game/loadout/aspects.*, data game/loadout/aspects_data.cpp.
- [U-681] **Emotes** are shown much higher, so they never cover the champion model.
- [U-682] Some **effects' graphics hide too much** of the game (they cover what is under / behind them).
- [U-683] **FPS drops in the jungle**: the trees have far too many polygons.
- [U-684] **Autoattacks look unpolished**: the projectiles do not seem to come from the hands. Improve them, and give every champion its own projectile look fitting its theme (a fireball, a bullet, an arrow, anything).
- [U-685] **Dev mode fully simplified**: only the plain hitboxes, no graphics.
- [U-686] Some **water skills can be drawn** while casting or holding, following the mouse (as earth walls can), at a fixed speed or a changeable speed with a speed cap.

## 43. Round 2026-11-19 (the systems of the other MOBAs, each in its own section)
Research the real systems carefully (wikis, official documentation, patch notes) and replicate how they work exactly, configurable, each in the section of its game; a system that is the same thing in two games exists once (no repeats). Names shown in the game stay our own (elemental); the original names only in code comments and docs.
- [U-687] **League section — roles**: roles to pick in champion select and **role quests** (how they work exactly), **all items tied to roles**; items with modifiers or special effects on jungle monsters / minions / large jungle monsters where they are missing. The League jungle **Smite** (and what belongs to it) lives in the League section code, not in the shared system.
- [U-688] **League section — vision and stealth**: the League vision system: trinkets (yellow ward totem, blue farsight, red sweeper), control (pink) wards, the **old wards** that worked the old ways; **invisibility**, **stealthed traps**, **camouflage** revealed by proximity, **ambush**; skills like Senna's E can affect allies too; **point-and-click abilities can be used on allies** where they make sense (everywhere, if not already); **true sight**, configurable per skill (what it reveals; a few things rarely cannot be revealed). Note: units with stealth **shimmer visually and audibly for 0.6 s** when they take damage while hidden — it shows their position but does not make them targetable or break the stealth.
- [U-689] **League section — epic monsters**: drakes (with all their information in the Tab menu and timers on the map), a Baron-like monster, Voidgrubs-like, Rift Herald-like and Atakhan-like monsters — all possible to add and configure.
- [U-690] **Smite section**: Gold Fury, Fire Giant and the other team objectives and camps (the solo-lane objective to fight for, their kinds of buffs), objects that break when walked through or hit by a skill and give gold (like the vases); the Smite **mouse control** (left click autoattacks where you aim) as an option in the controls menu — its code in the Smite section; every Smite system researched and configurable.
- [U-691] **League modes as systems**: Dominion, Twisted Treeline, Arena, ARAM — every system new to the code from them (capture points, altars, augments, rounds …) available to use on a game mode if wanted, in the League section.
- [U-692] **Dota 2**: check every Dota 2 system against the code; add the missing ones in the Dota section. Code well organised per section of each game's unique systems, without repeats where systems are the same thing.
- [U-693] **Legacy (removed) systems too**: alongside the current ones, the systems these games had before and deleted, wherever well-documented sources show how they used to work — possible to use (switchable / configurable), in the same sections.

## 44. Round 2026-11-21 (setup pipeline, controls, the old 3v3 mode)
- [U-694] **League section — on-attack effects**: bonus effects / damage that trigger the moment a basic attack's windup completes, whether the attack lands or misses (melee: the instant the windup ends; ranged: when the projectile is launched) — misses, blinds and dodges do not cancel them. Most abilities do not trigger them unless they say so (like Ezreal's Q or Katarina's R). Examples: Runaan's bolts, Guinsoo's stacks, Lulu's Pix, Kraken Slayer's stack counting. Contrast: on-hit effects (Blade of the Ruined King) need the attack to land.
- [U-695] Do everything that failed or was left undone, whatever the reason; keep every idea once it was established.
- [U-696] **Map elevation systems to pick** in the map configuration: League's, Dota 2's (and Smite's if it has one) each as an option on a custom map; the current one saved as the default **Elemental-Moba elevation system**.
- [U-697] **League section — a Vilemaw-like epic monster** (the old 3v3 mode's boss), under the right section of the code.
- [U-698] **Entering a game**: every lobby (even the practice tool) first picks **version, map, resource packs, game mode, rules** (the server's rules), each holding everything it needs.
  - **Version**: the obvious things and the less obvious ones — which loadouts, which stats, which champions are available; which stats are shown; which stats tooltips show. Every champion has its stats adjusted for every game system (League, Dota, our own …), so it can be ported to other game rules at once; the version picks which are active; every champion has its defaults; when systems are mixed the original ones are used. Each stat type stores a value 0 = original, 1, 2, 3 … ordered by priority — by how logically similar each game's stat is (scaling, damage types, crowd control, anything that changes with the stat system).
  - **Map**: monsters, minions, their behaviour …; the version can override its base settings (everything well organised).
  - **Game mode**: can change what may be changed in loadouts, with priority over the map, unless a **patch** says otherwise.
  - **Patches**: part of the version files; they override everything (highest priority) and say exactly what they change in which case.
  - **Resource packs**: work as stated before; improve the organisation if it is not readable and intuitive for a person.
- [U-699] **The old 3v3 mode** (League's deleted Twisted Treeline): map, League game system, the old runes + masteries only, the summoner spells and items it had, and these champions (an old pre-rework variant as `<id>1` and the current one as `<id>2`, both shown with the same name, sorted by id): Aatrox, Galio, Volibear, Graves, Ezreal, Udyr, Jarvan, Lucian, Maokai, Ryze, Singed, Swain, Leona, Nautilus, Nami, Soraka, Skarner, Thresh, Viktor, Gragas, Tristana, Draven, Caitlyn, Diana, Alistar — models / animations from modelviewer.lol, data from the League wiki and patch notes, map data from Riot's manifests. **Decided (2026-11-23):** not built as a copy of Riot's map, champions, models or art — a recreation of another company's game content. Built instead: every system of that mode (3v3 on two lanes, altars, the Vilemaw-like boss, old runes + masteries only, its summoner spells and item rules) as our own preset on our own 3v3 two-lane map, with our champions.
- [U-700] **Game-loadout tab** on top of the lobby to pick a ready combination of version / mode / map …: first **Elemental-Moba**, second the 3v3 two-lane preset (U-699), then the rest.
- [U-701] Wherever the engine cannot handle this richness, extend it in the right section — or in the main code when that improves the engine for everything.
- [U-702] Bug: **Every rule** on the Interactions screen cannot be scrolled to the end.
- [U-703] Bug: the **minimap** shows a weird square of fog only (a dark square over part of the map).
- [U-704] **Face control**: it detects well, but on some sides it walks in circles instead of the right direction; up and down are swapped; right and left hands are swapped. Show the arrows / directions and the animated face (a great idea), and the hands it recognises next to the face; a setting to hide the face and hands in game (shown by default); more advanced hand gestures than counting fingers.
- [U-705] **Voice control** as an option (like face control): sounds from the microphone — a e o u i y (the Polish y) for Q W E R T Y; z for the A key; s for D; the English j / Polish ż sound for F; m for G.
- [U-706] **Camera angles** far more configurable: every angle adjustable (also for the director modes when watching).
- [U-707] The **champion maker** has great ideas but most of it is bugged and does not work in practice: fix it.
- [U-708] 2026-11-25 · The user prepared a folder (~/Desktop/TwistedTreelinealikefiles, 11 GB: extracted League of Legends champion models, sounds, splash arts, champion data, Riot manifests and the tools that fetched them) to make the 3v3 mode resemble the old Twisted Treeline as much as possible. **Decided:** not used in the game — it is another company's game content (see U-699); the 3v3 preset stays our own map, champions, models and sounds with the old mode's systems.
- [U-709] 2026-11-26 · Make custom champions from ~/Desktop/modelsbatch1 (16 "subjects": renamed zip archives holding extracted game-file models `data/gamefiles/*.clip.glb`, splash arts, P/Q/E/R ability icons and champion voice lines such as `*_Original_AttackBaron_*.ogg` / `*_Ban.ogg`), with fitting names and abilities. **Decided:** not used — the contents are the same League of Legends champion files as U-708, only renamed; new custom champions are made only from our own pipeline (pictures → models, own sounds).

## 45. Round 2026-11-26 (fountains)
- [U-710] **Fountain guardian of Elemental-Moba** (the core system; League-, Dota- and Smite-like fountains in their own sections — League's was forgotten, Dota's was still open):
  - When an enemy steps into the fountain-spawn area, the team's **spirit** (Raava-like for its own team, Vaatu-like as the enemies see it) **awakens in 1 s** with an animation (it grows larger).
  - It targets the **first targetable enemy** that entered the area (it is blind to untargetable states / skills).
  - Fully awake, it chases; with nobody to chase it goes **back to its own spawn and shrinks in 3 s**. Interrupted while shrinking (e.g. after 1/3 of it), it grows again at the same rate (1 s for a full growth) from the size it has (there 2/3).
  - It has **no hitbox** (passes through everything) and a **melee autoattack with a long melee range**.
  - **Speed:** from fully awake, the **slowest champion's** move speed in the game, **+30 per second** while chasing; going back to spawn only at the base speed; each new charge starts again from the base speed.
  - **Autoattacks:** **1.33 per second**, each **10 % max HP true damage + 50 % max HP elemental damage**, the element **cycling Fire → Air → Water → Earth** every autoattack; **area** hits: **2/3 damage** to everyone but the main target; the area is about **three champions standing in a line, outer edge to outer edge**.
  - **Looks:** after it awakens, a changing **aura of the current element circles it**; its autoattacks have graphics matching their element plus a **shiny (Raava, allies) / dark (Vaatu, enemies)** vibe. Allies see their spirit with a Raava look, enemies with a Vaatu look. Its look comes from the Avatar world's Raava and Vaatu (this is an Avatar-inspired fan game).
- [U-711] Remove what was copied directly from League of Legends and is not needed (the user's go-ahead, 2026-11-26): the locally kept League-based champions and their tools go out of the project (moved to the box's xDeadFiles, rule 20); League-like *mechanics* stay.
- [U-712] **Hitbox shape systems per setup**: the League-like mode replaces every custom-made hitbox of champions, minions and monsters with the typical League-style hitbox — a **perfect circle** with radii like League's (champions, minions, monsters each their usual sizes); the other game-like setups (Dota-like, Smite-like) also get their own circle-based hitbox systems the way those games do it, instead of the custom shapes; the custom shapes stay as the Elemental-Moba system. Pickable as part of the setup.
- [U-713] **Death animations** for minions and monsters (they vanish instantly now, which feels off): quick, League-style minion deaths (look at how those look and make something similar in our system); jungle monsters a little slower than minions, big monsters slower still; epic monsters get their own long, custom death animations.
- [U-714] The Elemental-Moba **hitboxes are too big**: smaller, smoother and closer to a circle — adjust the hitbox of every champion, minion, monster and epic monster again.
- [U-715] **Turn rate**: in the League-like setup the per-champion turn-rate stat is off; in the Dota-like setup turning is even slower in practice (Dota-like turn rates).
- [U-716] The **damage numbers of combined abilities** hide everything: make them see-through, simple and readable, marked uniquely (like critical hits are, but their own style).
- [U-717] The **Game loadout tab**: some things hide each other — organise its UI better.
- [U-718] Check that **everything can be set, in any way imaginable**, in the champion maker, the map maker, the item maker, the loadout maker and the unit maker. Done 2026-12-10 (wt-makers): audited every key the game reads against what each maker writes (docs/maker-coverage.md): champion 486 → 520 of 536 (the rest are older spellings, kept), item 54 → 180 (one key table src/game/item_keys.hpp for the parser and the maker), unit 21 → 28, map 696 → 1226 (rules by key at map / version / patch levels: rules_ui.cpp), loadout 43 → 45, game loadout + description; every slider takes a typed number beyond its bar; round trips: 93 .champ files 0 lines lost, 613 map checks, 9 version files 0 lost.
- [U-719] 2026-11-26 · **Fan-based champions of the Avatar series** (Avatar: The Last Airbender, The Legend of Korra, Seven Havens — there is no Avatar MOBA): their most iconic abilities as skills, their most common attacks as basic attacks, their biggest feats as ultimates. The user asked to make the models from the series' videos. The list: Progress 2026-12-04: all six batches done — 71 champions in resourcepacks/avatar_legends with kits, 6 aspects, sounds, pictures, icons and 3D models (fan-made models for Aang, Toph, Korra, Bolin, Suki, Azula, Appa; skins); polish left: Appa's splash, Hei Bai's monster legs (4 not 6), La's portrait, Nyla's eye bumps, Mecha Tank legs / arm, Yue's face tint.
  - **Avatars:** Korra, Aang, Wan, Pavi, Nisha, Roku, Kyoshi, Szeto, Yangchen, Kuruk. **Dark Avatar:** Unalaq infused with Vaatu (Unavaatu).
  - **Firebenders:** Iroh, Jeong Jeong, Zuko, Azula, Iroh Jr, Sozin, P'Li, Zhao (?: "zi"), Mako.
  - **Waterbenders:** Katara, Pakku, Noatak (plus an Amon skin), Eska, Desna, Tarrlok, Yakone, Tonraq, Daemin, Ming-Hua.
  - **Earthbenders:** Bumi, Toph, Kuvira, Suyin, Lin, Huan, Wei, Wing, Bolin, Ghazan, Agham.
  - **Airbenders:** Aang, Zaheer, Tagah, Tenzin, Gyatso, Opal, Jinora, Ikki, Karthik, Jay.
  - **Non-benders:** Ty Lee, the Equalist chi blocker, Sokka, Suki, Piandao, Bumi Jr, Mai, Asami, Hakoda, June.
  - **Non-human:** the Equalist / Earth-Empire style mecha robots of the occupied South Pole, a sky bison (earthbender as the user wrote), a dragon (firebender; skins Ran, Shaw, Druk, Fang, Sozin's dragon, Wan's white dragon), a badgermole (earthbender), the Ocean Spirit La (waterbender), the Moon Spirit Tui (waterbender; a Yue spirit skin), Geet, Ruhi, Naga, Nyla (the shirshu), Hei Bai.
  - **Decided (2026-11-26):** the series' episodes are not downloaded or turned into models (copyrighted footage; video → rigged model is not workable either); every model, picture and sound is a fan rendition made by our own pipeline from written descriptions. They form their own switchable pack ("Avatar Legends"), so the core game stays the same without it. Aang is one champion (his Avatar State as the ultimate).
  - **How each kit is picked (the user's method):** the character's most **iconic abilities** become its skills; its most **common, basic attacks** become its basic attack; its **biggest feats** become its ultimate and ultimate-level abilities. Every one of them is a main character with its own style in the series, so **every kit must be clearly unique** — no shared generic kits, no two champions playing the same. The general kit rules still hold: almost no point-and-click skills [U-109], non-mage damage scales with attack [U-110], keys and ranks as in [U-291], Q and F / G from the loadout, 6 aspects each [U-680].
  - 2026-11-27 · The user's wish: however long it takes, build them all in the standard Elemental-Moba systems; the 3D models' animations follow the bending motions of the reference clips (~/Downloads/em-refs and the study fx-reference.md / fx-spec.md) **closely enough to feel the same but never as a copied motion** — mimicked and fitted to the game; pictures in a similar style, own poses and compositions; sounds made to match measured qualities of the clips, plus CC0 / CC-BY library recordings.
- [U-720] 2026-11-27 · **After everything else:** a long analysis of **every unique skill in the game**: does its texture / graphic match its hitbox exactly, is it clearly distinct from the others, are its sweet spots (and other zones) visible in the graphics — fix every mismatch. Done 2026-12-17 (wt-skillreview, the Avatar Legends pack): the best look draws the real edge and the zones (sweet spot, ring hole) always, glow lies on the hitbox (was 1.2–3× past it), a wave is a front of heads along its line, polygon decals are the polygon, no ground disc wider than its hitbox, a wall's footprint under its band, one cast_shape rule for the sim's cast and the aim preview, each sub-element its own hue and a vis.colour for 31 skills that looked like another of the same kit; measured on all 394 pack effects: 0 fail (work/20261109-2130-worktrees/skillreview-scratch/REVIEW.md). Jeong Jeong's two walls and Roku's W (geo = Rect wider than deep were one circle of the width: they burned and blocked a disc) fixed 2026-12-18: a Rect is a row of circles along its longer side, a Rect barrier keeps the skill's depth.
- [U-721] **Loading:** no second loading screen — loading runs in the background while the first screen (all the splash arts and the loadouts) stays. It lasts at least **6 s** and at most **3 min**, until every player has loaded successfully; if not everyone has loaded by then, the game is disbanded.
  - 2026-11-27 · **Important, first:** the models load in the background too, while that main loading screen shows the loadouts. The loadout info shows the picked **aspects** with **hover info**, and every other useful detail to check a picked loadout (with detailed numbers on hover). The **splash arts are much bigger**, filling the screen as much as possible: fewer players → even bigger, more players → scaled to fit. Everything fits the screen; the loadout info is placed thoughtfully — see-through, intuitive and readable.
- [U-722] A **pause vote** like Dota's, as a command.
- [U-723] The **group-bending popups** (the labels of skills that met) still hide the action: make them small and see-through, never covering the fight.
- [U-724] Improve **minion pathing, especially around towers**: minions often get stuck on hitboxes on their way.
- [U-725] With U-720: check that every skill's graphics stay **fully in sync when any of its properties is modified** — size / radius / width / length, speed, range, duration, cast time, stage count … changed by items, aspects, stats, ranks, levels, rules or versions: the look must always match the changed hitbox and timing. Done 2026-12-11 (wt-skillsync): checked every skill of every champion cast 5 ways (as is, +40 % size, rank 5 at level 18, Avatar State + scepter + shard, a version line changing size / range / duration / speed / cast time): 4 965 casts, 650 755 tick samples — before: up to 3 203 of 4 277 effects differed, after: 0. Open: projectiles / waves / tornadoes still drawn round their point; polygon ground decals at level 4 are discs.
- [U-726] A **systematic, unified tie between a skill's graphics and its hitbox**: by default both come from the **same script** with the **same modifications**, so they always match; optionally a skill can have its own **custom synced scripts** for graphics and hitbox. Done 2026-12-11 (wt-skillsync): one shape script per effect (src/game/fx_script.*): the sim fills it from the effect, the client from the snapshot, and both draw / test it with the same functions; every modification is in the resolved numbers the server sends (nothing on the client sizes a skill from its definition); custom look scripts (`script`, `look.script`, `look.key1…6`; named: grows, shrinks, sweeps, pulses, appears), the champion maker's Hitbox / Look script switch; 11 kinds of divergence found and fixed (docs/RENDER3D.md §14).
- [U-727] 2026-11-27 · **The mouse cursor** designed after the electrified gauntlet of the Equalists (The Legend of Korra; the user's reference pictures): a mechanical glove of bronze / brass plates with rivets over dark leather, a round glowing green power core on the back of the hand, and blue-white electric sparks — our own drawing in that style, with states (normal, attack over an enemy, ally, aiming a skill, unavailable) and a spark on click. Done 2026-12-04 (wt-fixes1): tools/art/cursors.py draws it (brass plates, rivets, green core, sparks); normal / attack / ally / aim / unavailable, 4 sizes, click sparks; option "Mouse cursor: the system's".

## 46. Round 2026-11-27 (makers, talents, dev data)
- [U-728] The **fountain spirits'** growing and shrinking is not visible enough: asleep they are **tiny**, awake they are full size (the current awake size is fine). Done 2026-11-27: asleep 15 % of the awake size.
- [U-729] The **default hitboxes** of champions, minions, monsters and epic monsters: **even smaller**.
- [U-730] **Champion maker — rule values:** next to the yellow "own rule values" text, a button to pick **from which game system the presets come**. Done 2026-12-04 (wt-maker): "Presets from" button (game system + Dota patch), Take / Take the ones that differ.
- [U-731] **Champion maker — sections** (stats and the rest): expandable and collapsible, **collapsed by default**. Done 2026-12-04 (wt-maker): every maker page in sections, closed at first, Open all / Close all.
- [U-732] **Talents per game system:** talents can be turned on / off per picked game system; and the **Dota-like talent tree** (picking one of two upgrades every few levels that modify the champion) as a full system in the Dota section if it is not complete. Done 2026-12-11 (wt-talents): Dota-like tree — 4 tiers at levels 10 / 15 / 20 / 25, one of two, 1 skill point each, the other sides one a level from 27 (all eight at 30); a talent = a stat bonus and / or a skill change (through the aspect skill-line machinery); default trees from each champion's role and skills (1344 talents, 0 problems), own trees with .champ keys talent<N>.<left|right>.<stat|change|name>; game key `talents` (default dota) sets the lobby's Talents feature; rules talent.points / level / step / late_level; versions dota-6.88 none, dota-7.07 no late talents; HUD tree icon (hover, click or F), champion maker Talents section, bots pick by role. Open: talents do not change evolved / Q / F / G skills; F shared with follow while watching.
- [U-733] **Champion view (maker and collection):** turn the model smoothly by dragging with the mouse to see it from any side; the direction numbers at the bottom are clickable preset orientations. Similar camera handling for the spectator mode. Done 2026-12-04 (wt-maker): drag to orbit (tilt within limits), wheel zoom, clickable preset angles 0-7 and From above, in the maker and the collection; the spectator / director camera glides.
- [U-734] **Champion maker — skill design for full, easy, intuitive customisation:** Done 2026-12-04 (wt-maker): up to 4 timed parts per skill (partN.*), popup style per skill / part, up to 3 evolutions per key (evolved2/3.*), types list (kinds, own types, 213 standard skills), Save this skill / Save as a type / Copy a type, looks and sounds from the game; folders custom_makers/champions, skills, types (docs/champion-file.md §0b). Open: sounds of parts / evolutions are saved but not played yet.
  - far more **default skill types**; an **add** button to add a new type or **copy** an existing one; **custom types** edited and saved in a custom folder (the champion maker's own dataset);
  - the **element and other properties per part** of a skill: a skill can be made of **several parts / types at once**, combined freely as **phases with their own timings**, built on the unified skill code, and combined into one custom skill;
  - the **damage popup type** adjustable per skill / part;
  - many detailed options instead of only standard picks, in expandable sections so nothing hides the rest;
  - an **evolution system**: first pick the number of evolutions, then each evolution starts as a copy of the previous state and is adjusted by hand;
  - **graphics, effects (gfx), sounds and sfx** picked from the loaded game version's defaults (the base official version's when none is picked; with none at all only the dev-mode hitboxes show), adjustable, with own ones addable;
  - everything made is saved in **intuitive custom-maker folders**, easy to use in an own game version and an own resource pack — **single skills and whole champions saved separately**.
- [U-735] **Sharing development data through servers** (a server feature, on when picked): a button to **send all own makers' data** to the server's collection; buttons to **download what is not used / sync without deleting own files**, and a **full sync** with a warning that own makers' data will be lost. Usable in the lobby while no game is running, so people can share their development data easily. Done 2026-12-05 (wt-devsync): server.cfg dev_share (off by default; host toggle) + limits dev_share_file_kb / dev_share_upload_mb / dev_share_total_mb; collection server_data/shared_dev/<kind>/ with index.txt (who sent what); lobby panel "Shared data": Send (new / changed only), Download missing (never overwrites), Full sync (asks first; replaced files moved to sync_backup/<date>_<time>/); safe names, kinds and sizes checked on the server, refused during a match; the player's dev_share_private.txt lists files never sent or replaced (Aatrox stays local).
- [U-736] **Turrets shake too much** while being damaged: a smaller and slower hit sway for buildings. Done 2026-11-27: buildings sway a quarter of a unit's hit throw, over 0.4 s, smoothly.

## 47. Round 2026-11-27 (setups, lobby, UI, bots, tutorial, order of work)
The user's order: **first the Avatar champions** (U-719; their real names, so he can judge them); then the rest; **bots after everything else is done**; the **tutorial after that**; then a **bug / repeat / performance sweep**; then the **Polish translation** of everything (no Polish lines until then); the **code reorganisation absolutely last**.
- [U-737] **Lobby chat:** the team chat leaks outside its window. In the window a **show / mute system messages** switch: shown by default on a server, hidden by default in the player client. Done 2026-12-04 (wt-fixes1): the chat box wraps, clips and scrolls; System messages shown / muted (client default muted, server default shown).
- [U-738] Sometimes minions or allied minions (or both) still have **no death animation** (the rest of it works and looks good). Done 2026-12-04 (wt-fixes1): the server sends every killing hit to each team that saw the death (kHitKill, also for deaths without damage); the client starts the corpse from it.
- [U-739] **One easy system for what stacks and how** — crowd control, damage, areas, buffs …: same source / other sources, refresh / extend / add / strongest wins / never; easy to state in code and in the makers (U-242 covers only non-CC effects so far). Done 2026-12-04 (wt-stacking): one rule `StackRule` (same source / other sources: Refresh, Extend, Add, Strongest, Newest, First, Never; max stacks; source = unit or skill / item; how values combine) at four levels — skill / item, unit, version line `stack.<effect>`, the game table (`usual_stack`); keys same_source, other_source, max_stacks, source_is, values; dropdowns in the champion / item / unit makers; one tooltip line; old cc_rule / fx_* keys still load (docs/champion-file.md §3d).
- [U-740] **"Not … for x time" states** as conditions / statuses: out of combat for x, not damaged for x, not attacked an enemy for x, not crowd-controlled for x, and a general "not been X for x" for creative exceptions (any event). Done 2026-12-04 (wt-stacking): conditions `me_not_been <event> [ms]` / `not_been <event> [ms]` (combat, damaged, attacking, autoattacking, cc, casting, moving, using_item, healed, hit_by_water / earth / fire / air; 5 s by default) in every condition row; item key `quiet = <event> [ms]` (stats count only while quiet, e.g. out-of-combat boots) (docs/champion-file.md §3e).
- [U-741] **Burning trees** feel bugged / inconsistent and are not clear enough. Done 2026-12-04 (wt-fixes1): catching 1 s → burning 6 s → burnt stump 90 s → young tree 30 s → whole after 120 s; spreads only between burning trees on two opposite sides; water saves / puts out; every stage drawn (docs/INTERACTIONS.md).
- [U-742] **More setup parts to pick in the game lobby** (as parts of a setup): **turret behaviour**, the **fountain** mechanic, the **nexus** mechanics (Smite's works very differently from League's and Dota's), **homeguards** (League's and its versions through history, by balance changes), **minion and monster spawn times** (each camp its own time — League's camps do not all spawn at once), **minion behaviour** (League changed it several times) — each with the historical versions. Done 2026-12-09 (wt-setup2): six setup parts as game keys (`turret`, `fountain`, `nexus`, `homeguard`, `spawns`, `minions`), each `auto` (as before) or a historical version — turrets 12 (League 2013–2026, Dota 6.88–7.42, Smite, Smite 2), fountain 10, nexus / ancient / titan 5, homeguard 6, spawn times 12 (every camp its own), minions 9; a version only sets rule defaults (`rule.turret.*`, `rule.minion.*` …: 79 new rule keys), so any rule line still wins; lobby Game loadout tab step 6 (< > per part, what the match really uses and from which level), server.cfg `parts`, game loadouts' last field; docs/game-setup.md lists every version; sources work/20261109-2130-worktrees/research/setup-history.md. Checked: per-part check programs, determinism hash unchanged with `auto`, server test.
- [U-743] **Champion maker:** not improved yet (U-730 … U-734 queued); also change the **view / perspective smoothly with the mouse**. Done 2026-12-04 (wt-maker): with U-730 … U-734.
- [U-744] After everything: check the code for **bugs, unnecessary repeats, and things that only cost performance** without changing the logic.
- [U-745] **The shop:** more intuitive, working better — check the League shop's mechanics (it works perfectly) as the example. Done 2026-12-04 (wt-shop2): League-like shop window in every item set — Recommended / All items tabs, class + stat filters, tier grid, Ctrl+L search (keys no longer reach the game), right-click / double-click buys, context Buy button, Buy parts (dearest first, queues the item), 3-level recipe tree with owned parts and remaining cost, locked items, one of each Legendary (League-like), unlimited undo cleared by combat / leaving / item use, sell 70 % (40 % starters) / Dota 50 % with 10 s full sell-back + stash buying + secret shop / Smite 66 %, Item Queue next to the gold (research: work/20261109-2130-worktrees/research/shop-league.md). Open: Quickbuy panels, Item Sets tab, Polish lines.
- [U-746] **Charges and costs:** a skill with charges can cost resource on every charge, or only on the first cast (the later charges free); easy to set in code and in the champion maker. ("Mana" earlier always meant any resource.) Done 2026-12-03: skill key `cost_first = 1` (code SkillDef::cost_first, champion maker "Cost: first cast only"): only a charge taken from a full stock / a multicast's first cast pays; the later ones are free.
- [U-747] **UI overlaps:** hover info is hidden by kill notifications; the gold amount hides stats (the runes' among them) and even champion names — move it. Done 2026-12-04 (wt-fixes1): tooltips drawn last (above kill feed / banners), the gold on its own plate above the items, names and loadout lines cut to fit.
- [U-748] **Server:** latency slowly grows over a match — near perfect already, but improve efficiency and stability. Done 2026-12-05 (wt-devsync): measured — the sim and the clock offset stay flat; snapshots grew to 2.0–2.4 KB (10 players: 550–660 KB/s upload) and ENet's ping stuck at the worst value. Now the unit table / scoreboard are built once per team, unchanged units cost 1 byte, the slow parts (lights, paths, clouds, walls, camps, pickups) go as changes: 0.69–0.88 KB, 207–256 KB/s at minutes 15–17; the ping is measured by the client (Ping / Pong).
- [U-749] **Tab — drakes:** hovering a drake shows its effects. Done 2026-12-03: hovering any drake icon in the Tab objective bar (a pit, the next drake, the stacks taken, the soul) shows its Dragon Slayer stack and its soul with the era's numbers.
- [U-750] **Epic monster icons / timers not on the minimap** — only in Tab, with a timer there for every big jungle monster too. Done 2026-12-03: objective icons and timers are on the minimap only while Tab is held; Tab has a "Big monsters" row with every big jungle monster's timer (great / epic size, a buff, a team reward, a boss; flag kCampBig).
- [U-751] **Lightning redirection:** a miss (nothing redirected) → 1 s cooldown; a successful redirect → 30 s. Done 2026-12-03: every lightning Redirect skill is back 1 s after its window when it caught nothing; a catch sets its own cooldown (30 s for the three built-in ones and Zuko's), cooldown reduction applies (rule kRedirectMissCdMs).
- [U-752] **Bots** (after everything else): much more intelligent with all the new systems; difficulty levels, more and more intelligent ones, picked per bot like in League lobbies.
- [U-753] **Tutorial** (after the bots): its own tutorial map, not in the normal map list, teaching a new player the basics with missions and explanations of how to do each thing; any champion; its lobby has a tutorial for picking a loadout and a champion.
- [U-754] **Code reorganisation — absolutely last:** every skill in a clear, distinct file structure; each champion's data (stats, skills, its own modifiers) together; whatever makes the code cleanest for a person reading and editing it by hand.
- [U-755] The **post-game graphs** do not seem to work. Done 2026-12-10 (wt-postgame): cause — commit 47673c8e (2026-11-18) deleted the 15 s timeline sampler, so every match had 0 points and the chart was skipped; the sampler is back (+ a last point at the end); new graphs screen (Graphs tab + inline): 16 graphs (gold, XP, gold / XP lead, damage dealt, healing, highest hit / autoattack as bars, damage / gold / CS / damage taken per minute, CS, damage taken, damage to minions / monsters), one y axis, team hue families with lightness steps + marker shapes, legend, cursor tooltip, 2–8 teams, 640×360 … 1920×1080, history records; end messages re-sent to a reconnecting player / late spectator. Also: skill parts' and evolutions' own cast sounds (cast_L…O, H…K, S…V, W…Z) are played.
- [U-756] **Polish:** translate nothing more for now; at the end translate everything still missing in the Polish language pack, as the last task before U-754.

## 48. Round 2026-12-02 (play test)
- [U-757] **Aatrox** — the user's own custom champion (a fan-made model free for non-commercial use; skills as Elemental-Moba implementations) — was moved out by the U-711 cleanup by mistake: restored 2026-12-02 as before, local only (git-ignored, never committed or published).
- [U-758] **Hitboxes and pathing:** the hitboxes are almost perfect now; champions still a little smaller, minions smaller by a tiny amount. Then adjust **pathing for everything**: it is still a little clunky — wrong in some cases, units stuck in a wall while trying to move (the biggest issue), and **pathing while autoattacking / chasing** someone is bad: it should work like League's. Done 2026-12-03 (wt-feel): Elemental-Moba champions 88 % of their body, lane minions 94 %; League-like chase (straight while clear, else a path searched again only when needed); stuck units step aside / walk through allies briefly; monsters walk home on paths.
- [U-759] In the **rain** a waterbender's water refills a little faster. Done 2026-12-02: +25 % regeneration in the rain.
- [U-760] **Snow by day is far too bright** (pure white, nothing visible); fine at night. Some **water skills are too bright on snow**, even at night. Done 2026-12-03 (wt-feel): a soft highlight roll-off in the shader, snow / ice ground 25 % darker in light, glows add less light over bright ground.
- [U-761] **A second hitbox just for collisions** (the user's own engine mechanic; on by default in the Elemental-Moba system, as one choice of the hitbox systems): about **50 % of the size** of the normal hitbox, for every unit (champions, minions, monsters, epic monsters), adjustable per unit. The normal hitbox **no longer blocks** — blocking moves to the collision box, and everything with pass-through rules (units, terrain) uses the collision box. **Drawn** as shadows: the normal hitbox's shadow about 30 % lighter than now, the collision box's shadow twice as dark as that. Done 2026-12-03 (wt-feel): collision box = collision_size % of the hitbox (50 by default; .champ key collision_size, unit key collision, maker sliders; game key hitbox.collision); only it blocks; shadows: the hitbox 30 % lighter, the collision box twice as dark.
- [U-762] Every **melee champion's autoattack range**: +30 % + 20 units, rounded to the nearest 5. Done 2026-12-03 (wt-feel): built-in, own and Avatar Legends melee ranges converted (40 → 70, 45 → 80, 55 → 90 …).
- [U-763] **Aatrox** (local only): his passive — while his charged attack is ready, his autoattack range is +60 units. His **Q1, Q2 and Q3** each get their own graphics; if per-stage graphics are not possible as a system yet, add them to the core engine for every skill. Done 2026-12-04 (wt-looks2): core per-cast looks for every multicast skill — `stageN.vis.<key>` (every `vis.*` key; what a cast does not set is the skill's), the server sends each effect's cast (NetFx `vstage`), the client draws that cast's look; cast clips `cast_<key><cast>` for any key's skill; champion maker: "The look of: The skill / Cast 1 / 2 / 3". New passive key `proc_ready_range` (+ autoattack range while the proc is ready; maker field). Aatrox's local files: W (his Q) casts 1 / 2 / 3 with their own picture, colour, glow, sparks, mark; `p.proc_ready_range = 60`. Done 2026-12-04 (wt-looks2): every multicast skill can give each cast its own look (stageN.vis.*, sent as NetFx.vstage; clips cast_<key><n>; champion maker "The look of: Cast 1-3"); passive key proc_ready_range; Aatrox (local) Q1/Q2/Q3 looks + 60 range while his charged attack is ready.
- [U-764] **Persistent (post-mitigation) damage**: as in League of Legends, and as an own core stat inspired by it (useful as a stat). Done 2026-12-04 (wt-looks2): core stats `post_mitigation_pct`, `post_mitigation_taken_pct`, `post_mitigation_block` (items, champions, skills, buffs, aspects, map / version units; item / unit / champion makers), applied after mitigation and damage reduction (docs/champion-file.md §5c has the whole order); League's rules as the League mechanic `lol_damage_modifiers` (dealt % adds up with damage_dealt on the raw damage, a flat block takes at most 20 % of a hit), from the League wiki pages Damage and Damage modifier. Done 2026-12-04 (wt-looks2): core stats post_mitigation_pct / post_mitigation_taken_pct / post_mitigation_block (items, champions, buffs, aspects, units), League damage modifiers (dealt add, taken multiply, flat block ≤ 20 % of a hit, not on true damage); the pipeline order in docs/champion-file.md §5c.
- [U-765] 2026-12-11 · **Autoattack quality** (the user's answers to P1–P6): **(1) windup** a per-champion % of the attack time (champion maker field), default **melee 20 %, ranged 15 %**. **(2) cancelling the swing by moving**: a setting — default League-like (a move cancels the windup; an attack-timer bar under the health bar shows when moving is safe), option: a move clicked during the windup waits until the hit. **(3) hit feel**: unchanged by default, but options in the settings (hit-stop, flash on the target, stronger hit sound, target lean), and every detail of each editable (amounts, times) for exact tuning. **(4) last-hit marker** (a mark on a minion the next autoattack kills): depends on the server — a server setting (default off) and the player's own setting (default off); when the server has it off, nobody can turn it on. **(5) attack-move**: both versions as a setting, default League-like (A + click attacks the enemy nearest the cursor; a held key = champions only); the user thought it already worked like League — check and fix. **(6) the target leaving range during the swing**: a setting, default as in League. Done 2026-12-14: (1) `autos.windup_pct` per champion (maker field; rule values attack.windup_melee_pct 20 / attack.windup_ranged_pct 15); (2) Options > Game "Moving during the swing": cancel (default) / finish the swing, and the attack-timer bar under the health bar; (3) hit-stop, flash, stronger sound, lean: off by default, every amount and time editable; (4) `last_hit_marker` in server.cfg / hosting (default off) and the player's own switch (default off, greyed when the server has it off); (5) attack-move League-like (default) or classic; (6) swing hold per section as rule values (attack.swing_hold, dota.swing_hold, smite_swing_hold). Protocol 41.
- [U-766] 2026-12-11 · **Autoattack range of EVERY champion**: melee **+100 %**, ranged **+50 %** (built-in, own, Avatar Legends pack; rounded to the nearest 5). Done 2026-12-14: built-in, own and pack champions (the list before / after: work/20261109-2130-worktrees/autoattack-scratch/ranges.md); the default range 70 → 140.
- [U-767] 2026-12-11 · **Release now**: start the public server with the new build (protocol 38) at once; the laptop and installers follow later; then continue the work. Done 2026-12-11 (server started; protocol 41 since 2026-12-14).
- [U-768] 2026-12-11 · **All the newest champions in the user's build by default**: the Avatar Legends champions appeared only after adding the pack in the lobby (step 3). Done 2026-12-11: pack.txt key `lobby = on` — a server started with no packs set (practice, hosting, em_server without a `packs` value) starts its lobby with every such pack; `packs = none` = no packs; avatar_legends has it, so its 71 champions are in every new lobby (168 in total).
- [U-769] 2026-12-11 · **Take every generically made champion out of the game**: all except the Avatar Legends champions and Aatrox — the 73 built-in champions and the own custom_champions files (and the test pack's Sky Monk Tenzo) — moved with all their files (code data exported, pictures, 3D models, sounds, reference art) to a new folder in work/ as old files. The Avatar Legends pack champions (each `base = <built-in>` today) and Aatrox are written out in full first, so they keep working unchanged. Added 2026-12-16: in every champion list (all champions and the own ones) only the Avatar Legends champions and Aatrox remain, everything else is in the old-files folder; and no way for a removed one to come back (e.g. browsing champions, copies received from servers, other packs, the laptop sync). Done 2026-12-18 (wt-generic-out): the 73 built-in champions, the own champions and Sky Monk Tenzo are out, with their pictures, models, sounds, icons, reference art and code — archive: work/20261214-generic-champions/ (files/ at their old paths, source/ the old code, generic_champions/ a ready pack of all 97 that brings them back, README.txt). The 72 Avatar Legends champions and Aatrox are written out in full (no base; dump_content --flatten / --export / --resolved; the resolved dump identical before and after). base = is optional (neutral values) or a pack champion. Offline lists = the default lobby packs + own files; an empty roster never crashes (the lobby says so and offers the default packs); replays / histories name their champions (older ones show "?", older replays are refused with a message); a client leaves a server whose champions need ones it no longer has (nothing saved). Protocol 42.
- [U-770] 2026-12-16 · **Add Ozai** to the Avatar Legends pack (the user forgot him in the batches): the Fire Lord — firebending at its strongest, lightning, the power of Sozin's Comet, flight on jets of fire as the Phoenix King (a skin); kit, aspects, pictures, 3D model and sounds like the other pack champions (U-719). Done 2026-12-16 (wt-ozai, squashed): ozai.champ (Fire, mage: Unflinching Flame stacks, Imperial Sweep, Scarring Palm, Dominion Blast, Twin Lightning, ultimate Phoenix King's Wrath = his own full Sozin's Comet for 8 s), 6 aspects, talents, pictures, 6 skill icons, 3D models + the Phoenix King skin, sounds without voice; docs/avatar-legends-batch7.md. 72 pack champions.
- [U-771] 2026-12-17 · **Phone app (Android and Apple) and consoles**: on the phone, connect to a server by IP and password like on the PC; **watch its live matches and its replays** (the server's stored matches, chosen from a list); also **join and play from the phone**; and the same for a **console**. Plan (Claude): the same client built for Android (Vulkan) and iOS (Metal through SDL_gpu, the macOS CI's MSL shaders) by GitHub Actions (the runners have the Android SDK / NDK and Xcode: nothing big to download here); a phone layout of the menus (server list, IP + password, spectate, replays); a server message that lists its stored replays / histories and sends the chosen one; touch controls for playing (tap / joystick to move, skill buttons, drag to aim, like the phone MOBAs); gamepad controls (SDL gamepads: sticks to move and aim, buttons for skills, a TV-size layout) for consoles. Limits: an iPhone installs only signed apps (a free Apple ID signs for 7 days through Sideloadly / AltStore; an Apple developer account, 99 USD a year, signs for a year and allows TestFlight); the stores will not take a fan game with the series' names, so Android = an APK file; real PlayStation / Xbox / Switch builds need the makers' closed SDKs and dev kits (not possible for an open project): "console" = gamepad play on PC / TV / Steam Deck / Linux handhelds.

## 20 December 2026 · Art direction, skill review and creation

- [U-772] Improve the quality of the existing character models, surfaces, lighting and silhouettes. Use the supplied series reference clips for visual direction. Preserve rigs, animation, skins, scale and gameplay.
- [U-773] Overhaul the look of maps, including the terrain, water and lighting. Keep existing maps, resource packs, surface rules, vision and gameplay compatible.
- [U-774] Deliver a desktop picture of every champion's skill hitboxes for review. Keep all current abilities until the player chooses which to keep and replace. Future replacements should assign the most common basic technique to autoattacks, frequent techniques to basic skills, powerful iconic techniques to longer cooldowns and the greatest feats to ultimates.
- [U-775] Make the creator tools easier to learn and faster to use. Improve the map maker, keep advanced customization accessible and align controls with the game's actual data.

## 20 December 2026 · Game-wide presentation and usability

- [U-776] Give the game a consistent visual identity, reduce clutter, repair rough interactions and improve readability throughout play, menus and creation. Keep the existing systems. Leave skill designs, skill art, animations and hitboxes unchanged until the player reviews them.

## 20 December 2026 · Shared art direction and sound

- [U-777] Bring the base game, including music, sound, scenery, equipment, menus and creators, into one illustrated world. Draw on the visual language of the three eras the player named. Compose original music. Keep U-776's hold on individual skill replacements and their art and animation.

## 20 December 2026 · Performance and reliability

- [U-778] Find and fix lag and bugs throughout the project. Preserve the existing game design, simulation rules and engine architecture. Verify changes with measurements, including working interactions and deterministic simulation comparisons.

## 20 December 2026 · Roster and unfinished work

- [U-779] Check the earlier Ozai request (U-770) first. Make the existing champion easy to locate and try. Revisit earlier failed, unfinished and partially implemented plans across the related projects that still fit the current design. Keep the existing skill review on hold (U-774).

## 20 December 2026 · Character models

- [U-780] Improve the supplied Ozai model, review every other model and improve the process for making 3D characters and their graphics. Prioritize visible geometry, clothing, faces and materials. Retain the existing skills and animations under U-774.
- [U-781] Revise the modeling and graphics workflow as far as needed. Retain the current file layout where it can serve the new workflow and existing packs.

## 26 December 2026 · Own champions

- [U-782] Restore playable own champions, including the existing private example from U-757. Keep the registration and selection rules from U-210 and the privacy rules from U-735.

## 26 December 2026 · Binary releases

- [U-783] Publish built installers and binaries for every supported platform on GitHub Releases. Cover Arch, Ubuntu, Fedora and Debian families with native installation and a container method. Show usable commands on GitHub.

## 26 December 2026 · Two-lane 3v3

- [U-784] Revisit the archived Twisted Treeline discussion and finish the compatible work in U-421, U-691 and U-697–702, U-708. Make both Hollow Altars eras easy to play, with a distinctive map pack, classic setups, era-specific spells and items, two altars and a team boss. Keep the project's original map and mechanics, the current roster, and the private-content rules in U-711 and U-769.

## 26 December 2026 · Custom content and menu access

- [U-785] Make the twelve original U-709 champions and Crescent Hollow editable custom content. Keep player edits on update and keep private files local.
- [U-786] Show loading portraits unobstructed. Place information below them or open it on selection. Give the loading screen a longer, adjustable minimum.
- [U-787] Check the reorganized menus against the earlier game and keep access to all supported actions.

## 26 December 2026 · Loading breaks, diagnostics and frame timing

- [U-788] Players can delay the start on the loading screen. Enable this by default and let the host disable it or change the maximum loading time. Keep the original deadline and the entire in-game pause allowance.
- [U-789] Make the project's debugging tools reusable under `debug/manual`, `debug/automated` and `debug/ai`. Keep conventional automation independent of AI. Include deeper repeatable checks.
- [U-790] Stabilize the default frame rate and offer a switch in Options.

## Match controls and server review

- [U-791] Let local packs open a 3v3 preset directly. Use the supplied roster, map and media in the private profile, converting formats where necessary.
- [U-792] On Elemental World in base mode, make Korg the main neutral objective. This evil spirit attacks the closest champion on sight.
- [U-793] Check directional passives including Perfection, and hide empty resource bars and filler text.
- [U-794] Configure loading and match pause decisions independently. Default to an individual hold during loading and an in-game team vote.
- [U-795] Let teams surrender by vote. Default to full team approval and acceptance by at least one opponent.
- [U-796] Put multi-unit selection, direct orders, independent doubles and control of disconnected allies in the Dota section.
- [U-797] Offer optional reports, review logs, replay markers and fully manual bans with visible reasons and durations. Default to off.
- [U-798] Configure replay count and retention time by server. Carry the original match version forward for playback.

## OwnGames and visual quality

- [U-799] Group complete local games and their separate versions under Collection → OwnGames. Choose a build for practice, hosting or a dedicated server. Keep private game data out of Git and installers.
- [U-800] Keep Hollow Altars independently selectable in the base game. Support optional old and new roster filters in the custom lobby.
- [U-801] Improve character presentation, the clarity of elemental abilities and the overall appearance of the battlefield.
- [U-802] Offer configurable WASD movement and joystick controls alongside click-to-move.
- [U-803] Improve shop browsing, recommendations and purchase planning. Let custom game versions restrict the shop to their own catalogues.

## 27 December 2026 · Creator sets and arena presentation

- [U-804] Save sets in all five makers and combine them into a local game or version. Provide a file guide with direct folder access.
- [U-805] Keep attack animation contact in sync with the hit. Allow textured, animated spell shapes without particle effects and make control areas editable separately.
- [U-806] Shape connected cliffs around walkable ground. Support grouped camps, independent tower targeting and collision radii, and configurable epic attacks. Let packs show capture progress on the ground with an empty centre.
- [U-807] Support historical kit variants, toggles, independent revive conditions and source animation previews. Keep private assets and rosters local.
- [U-808] Fit movement to measured foot travel and clip length, including turns, different model sizes and transitions into attacks. Support model-specific grounding and local movement takes.
- [U-809] Clip the bonus region to the actual shape, preview the next cast at its own size and draw a brief contact effect. Match weapon and impact sounds to the actor and surface when recordings are available.

## 27 December 2026 · Attack distance and objective alignment

- [U-810] Allow lobby and version settings to keep a started autoattack committed when the target moves out of range.
- [U-811] Align capture graphics with the server, support horizontally mirrored camps, preserve sight lines and keep a fixed boss in its lair. Resolve a shared healing pickup for one champion and fade its speed bonus.
- [U-812] Check edition-specific motions, materials and appearances. Support stance actions and separate gestures from local motion libraries.

## 27 December 2026 · Independent combat rules and custom skins

- [U-813] Keep the active game's item catalogue and permitted stats consistent in play, loadouts, shopping, descriptions, formulas and the pregame screens. Hide the celestial cycle when the active setup disables it.
- [U-814] Expose the main game’s detailed match settings to custom games while respecting their locks. Allow the game to default the two summoner spells to D and F.
- [U-815] Import locally supplied skin packages for the main game and custom games on startup and cache the converted models.
- [U-816] Separate physical, magic and true damage from elemental combat. Respect authored ability targeting, rank and damage formulas, terrain interactions and learned passives.

## 28 December 2026 · Independent rulesets, seasons and patches

- [U-817] Custom games can define their own targeting, rankable slots and rune rules. When Q choices are disabled the authored Q is fixed. Missing abilities do not occupy a HUD slot or accept points.
- [U-818] Keep classic marks, seals, glyphs, quintessences and masteries separate from both generations of two-path pages. Validate the selected page against the active version.
- [U-819] Group versions and selectable patches by season. Patches can inherit from edited versions in the same game and override only changed settings.
- [U-820] Let locally supplied models use their original rig, separate form atlas and clip-specific preview bounds.
- [U-821] Check large datasets in independently verifiable portions. Account for each supplied animation, its edition, event or unresolved status, and the material used by the model.
- [U-822] Bind animation variants, confirmed action recoveries, distinct movement states and alternate texture coordinates without overwriting player textures.
- [U-823] Verify the local game and its supplied media end to end within the allowed checks. Preserve draft choices during host rule changes, match replay speed and action sources, and correct exposed props, movement and channel transitions.

- [U-824] Check every local champion edition, primary ability, secondary form, follow-up, item, icon, effect strip and animation binding. Keep observed differences visible and separate source comparisons from runtime results.
- [U-825] Give every champion detailed textures. Inventory each edition, alternate appearance, ability animation, hitbox, sound and voice take. Support champion speech in the shared engine and base packs.
- [U-826] Keep game-specific private data separate from the public engine release. Keep model and animation selection tied to each champion edition while changing characters.
- [U-827] Identify each available champion edition by its own model and skin keys. Make related kits discoverable, preserve appearances in matches and replays, and label shared and missing historical bodies.

- [U-828] Keep numbered cast audio and follow-up cues aligned with the actual release. Support passive triggers and actions without a separate visible projectile.

- [U-829] Optional local GPU conversion of the speaking player’s microphone. Use the player’s RVC model for manual or per-character selection. Receivers and the voice relay require no model.

- [U-830] Include voice replacement with every desktop game installation. Keep local GPU setup and authorized model import optional. Shared code belongs in the public engine repository.

- [U-831] Offer optional verified RVC v2 starter voices from their online source without requiring personal checkpoint files.

- [U-832] Give each supplied champion a detailed surface fitted to its model and retain existing player overrides.
- [U-833] Draw skillshots and impact shapes at their actual positions. Align dash targets, sounds and animation stages with their game events.
- [U-834] Expand historical edition support and correct rank values, damage, marks, cooldowns and passives in the supplied roster.

- [U-835] Replace the remaining placeholder passives with their own resource, movement, targeting, transformation and world interactions.
- [U-836] Support individually fitted alternate historical outfits with independent geometry and material charts. Preserve the source rig, normal player overrides and the original appearance as a fallback.

- [U-837] Fix the ten issues from the 1405 review, including casts at expiry, short interruptions, queued movement, targeting, slot controls, terrain boundaries and rank and form indicators. Add regression checks.
- [U-838] Use historical fixes to check for repeated champion issues. Track sources and edition differences in the game profile. Check ally attachment range for both explicit targets and point casts.

- [U-839] Allow a silent attack-move cursor, a choice of closest target and a separate nearest-enemy key for kiting. Keep the optional Tab attack and Caps Lock scoreboard bindings local.
- [U-840] Recheck movement, aiming, camera tilt, rune choices, the shop and custom games across versions. Keep settings editable per player.

- [U-841] Allow private packs to supply localized skin names, spell artwork, model proportions and animation cues for a shared roster. Preserve saved choices and keep personal data outside the public release.
- [U-842] Check model playback, sound playback and version-specific combat changes. Package the shared engine and private profiles separately.

- [U-843] Resolve projectile flights, fuses, vision samples, waves and delayed parts from the supplied skill records. Keep first-contact rules and release timestamps consistent across tick rates.
- [U-844] Verify passive behavior across the local roster, including directed haste, magic reduction, recovery drops, disguise, marks and revival paths, without altering unrelated kits.
- [U-845] Apply pickup, summoner and active-item behavior through the shared equipment path. Preserve inventory, cooldown and unmodified item values.
- [U-846] Keep held attacks, W controls and apparent no-op casts consistent with their charges, locks, cards and ranks.
- [U-847] Correct secondary casts, transformed bodies, companions, model facing, base textures and lighting from the local packs.
- [U-848] Correct champion growth, shops and field catalogues, and ship the matching engine and media revisions as separate public and private releases.
