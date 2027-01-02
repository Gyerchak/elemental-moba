# PLAN — elemental-moba

One milestone at a time. Every task has its tag: `[U-xx]` = user plan,
`[X-xx]` = Claude idea (see `ENGINE-EXTRAS.md`).
Status: `[x]` done · `[~]` started / simplified · `[ ]` todo.

**State 2026-10-24: a full match is playable** — practice vs 9 bots, host / join over the
network, dedicated server, 128 Hz. Placeholder graphics (coloured circles). Built and run with
clang 22 and GCC 16 (`README.md` → Build / Play).

## M0 — Core data + placeholder map ✔

- [x] Project folder, sources in `zrodla/`, SPEC / EXTRAS / QUESTIONS.
- [x] 32-bit cell + compile-time checks [U-94]; bush field [X-30]; 512×512 grid, step rule [U-90][U-93].
- [x] World clock, moon, eclipses, comet, alignment at 60:00 [U-30..U-35][U-128].
- [x] Night vision, new moon ≈ 0 [U-108][U-115]; light layer + Sky Lantern [U-116..U-118][X-60..X-62].
- [x] Sky buffs, eclipse V-curve + 6 s fire mute [U-107][U-122..U-126]; tenacity / CC amplify [U-127][X-68].
- [x] Element rules, stats, damage, resources, slots, scaling, kit check, XP curve [U-15..U-28][U-39..U-64][U-104..U-121].
- [x] Default map generator + preview [U-83..U-89].
- [x] First real compile (2026-10-24): fixed a clang constexpr order problem in `Cell` and an `isqrt` loop.

## M1 — Simulation loop ✔

- [x] Fixed 128 Hz tick, integer fixed-point positions (Q24.8) [U-102][X-04][X-05].
- [x] Own minimal ECS: unit + effect arrays [X-06][X-83].
- [x] Movement with turn rate [U-74][X-88], A* + string pulling, re-path when walls appear [X-09].
- [x] Status system for all CC through `cc_duration_ms` [U-36][U-59][U-127][X-27]; eclipse mute [U-125].
- [x] **Hitboxes from the 2026-10-23 notes:** model size stat [U-129], body-shaped hitbox moving with the walk [U-130][X-69], fluid skill shapes [U-131][X-70], one touch = hit [U-132][X-71], edge-to-edge autoattack range [U-133].

## M2 — Placeholder renderer ✔

- [x] SDL3 window, top-down camera, coloured circle bodies [U-03][X-17] (SDL 2D renderer, not raw GL).
- [x] Grid map, fog of war per team [U-75][X-10], night darkness + light layer [U-25][U-117].
- [x] Exact skill edges in effects and indicators [U-131]; sense waves drawn [U-141..U-143].
- [x] Debug: tick rate, ping, fps on the HUD; **Alt** = cell bits under the cursor [X-25].

## M3 — Combat ✔

- [x] Right click attack / move, elemental autoattacks [U-41][U-55][U-56][U-73].
- [x] Projectiles, skillshots, 1 point-click (bloodbending), multi-hit fields, multicast [U-37][U-106][U-109].
- [x] Projectile blocking: water counters fire, earth stops air / fire, partly water [U-17][U-20][U-38].
- [x] Cast time, rooted / free / slowed casting, S = stop + cancel [U-42][U-53][?-04].
- [x] Space = switch stance [U-72] — built for the non-bender (fists ↔ knives); other champions have no stance yet.
- [x] Elemental combos + group bending [U-134][U-135][X-72][X-73].

## M4 — Terrain bending ✔ (mostly)

- [x] Stone / ice walls with collapse time, melting [U-15][U-16][U-18][U-24][X-38].
- [x] Elevation change (pillars, 2 levels = unwalkable) [U-45].
- [x] Burning trees / bushes + regrowth [U-14][X-91]; lava → stone wall [X-56]; steam fog [X-57]; lightning on water [X-58].
- [x] Flying (air Flight, fire jets) [U-51][U-77]; seismic sense can't feel flyers [U-142].
- [x] Heavy stone: raise → push, a 2nd earthbender can push it [U-27].
- [x] Water resource from the environment (counts water cells, ice = unlimited) [U-26][U-60][X-89]; no temperature layer [X-26].
- [x] Underground travel [U-50]; water / ice elevation [U-49]; icy surface sliding [U-52].

## M5 — Match structure ✔

- [x] 3 lanes, turrets 3 tiers, inhibitors, nexus turrets, Nation Shrine [X-07]; waves from 1:05 every 30 s, siege, super minions [X-08].
- [x] Earth minions clear walls (1.5 s), fire minions blow them up (2.5 s), never stuck > 3 s [U-12][U-13].
- [x] Gold, XP, levels (no cap), sky XP boosts, per-level stats, respawn, win [U-111][U-122][X-11][X-12]. Measured pace: level ~10 at 15:00, ~18 at 33:00 (target X-64).
- [x] Jungle spirits / animals [U-82]; Face Stealer boss on the spirit island [X-55][X-86]; spirit portals at the poles [X-54].

## M6 — Champions and items

- [x] Data-driven content: champions / skills / items are data tables in C++ (`game/content.cpp`, `core/items.hpp`), not text files yet [X-13]. Roster of 10 [X-59].
- [x] Q picked in champion select [U-11]; F/G special skills per element incl. sandbending for air [U-71][U-76..U-79][U-137].
- [x] Items, element-defensive items, size / speed / cast items, Spiritual Water Flask [U-80][U-81][U-113][U-136][X-46][X-74].
- [x] Skill points in the HUD (+ buttons, Ctrl+key), T at 9 / 18 / 27 [U-111][U-120].
- [x] Fuel by sun height, unlimited fuel in the comet [U-138][U-139].
- [x] Avatar / Dark Avatar / unique character variants [U-07]; unique champion per game is done [U-08].

## M7 — Network ✔ (prediction later)

- [x] enet UDP, server-authoritative, snapshots filtered by team vision, interpolation [X-01][X-02][X-24][X-93].
- [x] Client-side prediction of own movement, lag compensation [X-02][X-03].
- [x] Host match / host server, tick rate setting (default 128 Hz) [U-102][U-103]; headless `--server`. [x] Registration (server.cfg `registration=1`): nickname + password accounts in server_data/accounts_<port>.txt (SCRAM-SHA-256 login, PBKDF2 from scratch: net/accounts.hpp; the password never travels or is stored; 5 wrong passwords per address = 15 min wait).
- [x] Lobby + champion select (teams, unique picks, ready, host starts, bots fill) [U-10]; no bans / timer [X-29][?-29].
- [x] Up to 32 slots [U-09] (tested with 2 clients + 8 bots); reconnect by nickname, bot plays meanwhile [X-22].

## M8 — Menu and versions

- [x] Version picker + auto-fallback on join [U-95][X-14] — one built-in version (`official-0.1`); custom snapshots not yet.
- [x] Per-version sets: runes, builds, skins, special abilities [U-96].
- [x] Resource packs + skin display rules [U-97][U-98] — the settings toggles exist, no skins yet.
- [x] Settings (nickname, quick cast, nicknames, colourblind, minimap, chat) [U-99]; sound / voice not built.
- [x] Single player practice tool + bots; F9 no cooldowns, F10 +1000 gold, F11 level up [U-100][X-21].

## M10 — Hubert's test round 1 (2026-10-24) — built, waiting for Hubert's test

- [x] Keyboard: text input only while typing (an IME swallowed every key); keys by keycode or position; on-screen key counter.
- [x] Reason shown when an order does nothing; floating damage numbers + autoattack slash [X-103]; auto-acquire [X-99].
- [x] Collision layers on body borders: terrain, trees, walls, structures, units [U-144..U-146][X-94..X-96].
- [x] Aggressive jungle camps [U-147][X-97]; A / D attack-moves [U-148][X-98]; shop range [U-149][X-100].
- [x] Vision from the eyes (210° cone, 160 behind) [U-150][X-101]; seeing into bushes needs the eyes inside [U-152][X-104].
- [x] Sound waves from outside vision [U-151][X-102]. Camera free by default, Y lock, F1 centre.
- [x] Not run by Claude (Hubert tests himself).

## M11 — Test round 2 (2026-10-24) — built, waiting for Hubert's test

- [x] Ping fix: snapshots as unreliable fragments [X-105]; client network thread [X-125].
- [x] Code in folders: champions / skills / mobs / mechanics / match / ai / loadout / reference [U-172][U-215].
- [x] Smooth day light [U-153][X-106]; monster leash [U-154][X-107]; shields on bars [U-155]; calmer minions [U-156]; 8 slots [U-157].
- [x] Autoattack switch H [U-158]; gold / XP pop-ups [U-159]; blind rules [U-160]; info panel [U-161]; X champions only [U-162].
- [x] Quick cast per skill [U-163]; both buttons = camera [U-164]; key bindings saved in settings.cfg [U-165].
- [x] LoL-like bars with 100 / 1000 marks [U-166]; buffs with timers [U-167]; skill tooltips normal / Alt / + [U-168]; HUD icons [U-169][U-170]; portraits [U-171].
- [x] Your team always bottom-left [U-174]; tilted game view + developer view [U-175]; hitbox shadow 10 % [U-176].

## M12 — Test round 3 (2026-10-24) — built, waiting for Hubert's test

- [x] Runes, specialisation trees, keystones + saved setups + per-champion defaults [U-177][U-178][X-113].
- [x] Post-game statistics with keystone impact [U-179]; LoL-like champion select with filters / search / favourites [U-180].
- [x] Ban phase (off by default) [U-181]; chats: lobby, team, all, whisper / friends [U-182]. [x] Friends per server (settings.cfg `friend=server|name`): requests (send / accept / decline / remove) through the server, who is online (mutual lists only), chat from the list; champion select "Friends" panel, the server list's column (screens/friends.cpp).
- [x] Q options and specials in skill pools [U-183]; skill switches: turning, walls, aim [U-184]; lightning redirection [U-185]; projectile or not [U-186].
- [x] Champion wiki screen [U-187]; water: swimming, Ice Path, Water Spout, swim weakness, height rules [U-188..U-191][X-115][X-116].
- [x] Damage numbers [U-192]; CC timers [U-193]; LoL-2016 minions [U-194][X-114]; XP rules [U-195]; minion pathing around structures [U-196].
- [x] Resource packs: folders, default pack generator, icons / splashes / sounds / music used [U-197]. Ground and model textures not used yet.
- [x] Placeholder 3D models (cylinders) + animation cues for every slot; developer view [U-198][U-226]. Real models: with the 3D renderer.
- [x] Loading screen [U-199]; Minecraft-like skin upload [U-200]; volumes + positional sounds in hearing range [U-201].
- [x] Tree / bush / wall models [U-202]; path lines [U-203]; smooth fog [U-204]; info panel top-left on click [U-205]; time top-right [U-206].
- [x] True fullscreen + mouse kept inside + keyboard grab in a fullscreen match; Esc = live game menu [U-207][U-233].
- [x] Options: 7 pages [U-208]; item impact in the item tooltip [U-209].
- [x] Own champions: files, validation, practice roster [U-210]; servers: every player needs the same files [?-33].
- [x] Server sends numbers only [U-211]; Minecraft-like server list / direct connect / easy hosting [U-212]; platform restriction [U-213].
- [x] Windows / macOS builds: the code is portable (SDL3, enet, C++23) but not built or tested on them here [U-213].
- [x] Vulkan renderer [U-214][?-34]. M34 replaced the sprite world with live 3D meshes [U-667].
- [x] Height reach [U-216]; autoattack shapes + attack while moving (mechanic only) [U-217]; slow resist [U-218]; stacking rules [U-219].
- [x] LoL-like shop with icons, categories, sorting, tooltip after click, price at the bottom; menu item browser + own builds; no recommended items [U-220][U-236][U-245].
- [x] No crits; flashy big hits; sweet spots; damage colours per element [U-221..U-223][X-117].

## M13 — Test round 4 (2026-10-24) — built, waiting for Hubert's test

- [x] Jet Propulsion / Updraft names, Sky Ascension (rare free flight with height) [U-224]; air use rules per skill [U-249].
- [x] Environment bending: Earthshape, Iceberg, Heat Draw, air blows clouds away [U-225]. Changes are temporary (15–20 s).
- [x] Trees regrow after 1 game day; lava burns trees; "destroys trees" / "burns ground" per skill [U-227][U-244].
- [x] Fire in Hand, lanterns for everyone else, fire light while casting [U-228][U-244][X-120].
- [x] Teleports only on purpose; blinks are very fast dashes [U-229].
- [x] LoL_ / Dota_ reference mechanics (unused) [U-230].
- [x] Space / F1–F12 / Ctrl+Space [U-231]; Alt self-cast [U-243]; pings + bait + wheel, emotes Ctrl+1–6 [U-246][X-123].
- [x] Sight table for every unit kind [U-234]; falcons with ghost replays [U-235][X-121].
- [x] Comet red / moon white light; modifiers under bars and in the info panel [U-237]; C = all stats, loadout page [U-238].
- [x] English and Polish UI, skill names, items and descriptions [U-239][U-756]. Character names retain their spelling.
- [x] Cosmic timing checked → matches the plan [U-240][?-31].
- [x] Wet + lightning bonuses, water cools lava → steam, smoke, air empowers fire, fire clashes [U-241][X-119][X-124].
- [x] Effect stacking rules and text [U-242]. Per-effect and per-source overrides arrived with [U-739].
- [x] Penetration order [U-248]. Air skills can take snow from clouds, ice and glaciers [U-247] via `World::find_snow`.
- [x] Not tested by Claude (Hubert tests himself).

## M14 — Test round 5 (2026-10-25) — built (clang + GCC), waiting for Hubert's test

- [x] Space centres (hold = stays), old settings migrated; Z cancels casts [U-251][U-265].
- [x] Pathfinding uses the body size (shadowed variable bug) [U-252][X-127].
- [x] Real font text, Polish letters, cut long text [U-250][X-128]; game finds its data folder [X-129].
- [x] Modifiers under bars / panel / my row with names and numbers; sky box with chips + next event; sky banners [U-253][U-255][X-130].
- [x] Burns through shields with numbers; damage tags [U-254][X-131]; death recap window with graphs [U-262][X-132].
- [x] Announcements + events window + announcer voice EN (Piper) / PL (espeak) [U-263][X-133].
- [x] Item build paths, 18 new items, tiers in the shop, bots build items [U-261][X-134].
- [x] ComfyUI art: 220 icons / splashes / textures / screens; textured ground [U-257].
- [x] Blender placeholder models → animated sprite sheets (8 directions), trees, bushes, structures [U-258].
- [x] Burning (red glow + flames) and frozen (iced) looks [U-260]; placeholder sounds per skill shape + element [U-259].
- [x] Light bugs [U-256][X-140]; comet 30:00, alignment rules [U-264][U-266]; surfaces + bending [U-269].
- [x] Calm flame / rage [U-268]; 3 Q per champion [U-270]; ult step per champion [U-271]; Wind Sense passive [U-274].
- [x] Avatar Kyren + pick rules [U-279]; non-bender magic stances [U-264].
- [x] Pick timer, MMR / LP / tiers / ranking / matchmaking [U-276]; custom champions sent by the server [U-277].
- [x] Compression + lighter light updates [U-280].
- [x] Dark Avatar roster entry [U-719] and live 3D rendering [U-667].

## M15 — Round 5 fixes + test content (2026-10-25)

- [x] Crash at match start fixed [U-281]; champion select never overflows [U-282]; Avatar filters [U-283]; no menu notices [U-284].
- [x] Own game versions work (versions/<name>/version.txt) [U-95][X-143]; test version `balance-test`.
- [x] Test own champion `Sky Monk Tenzo` + test pack `hubert-test` (his pictures + model, Ember Monk "comet" skin with model) [U-285][X-144].

## M16 — Performance, walls, sixth skill (2026-10-25)

- [x] Wet vs fire [U-286]. Profiler + pathfinding budget: worst tick 42 → 7 ms [U-287].
- [x] Terrain changes by time public; walls with HP, effectiveness, wall items, metal walls, walls as sources, cracks [U-288].
- [x] Skills Q W E R T Y + specials G H, keys moved, shop O, attack range on `, X switch [U-289].
- [x] Fog fade (no stepping edges); champion select / HUD fit 1024 px [U-290].
- [x] Moving whole walls by bending [?-41].

## M17 — Ultimate on Y, rank rules per skill (2026-10-25)

- [x] Y = ultimate (6 / 12 / 18 / every 6), others 2 / 3 / 4 …; all per skill + per champion; 0–2 ultimates; skill passives; tooltips + ally info show it [U-291].
- [x] Shop on I; settings v4.
- [x] Heat Draw turns steam into puddles; wet while standing on ground water [U-292].
- [x] Ice through steam condenses it; source form water / ice (K); ice patches; ice walls need a big water source [U-293][U-294].

## M18 — Rounds 6 + 7 (2026-10-25 … 10-28)

- [x] Bugs: ult level up, deep water paths (250 % cost), minion spacing, kill credit, recap names + icons + CC, unit picking, attack-move, own champions live reload + origin filter [U-297..U-310][U-335][U-343][U-353].
- [x] Monster table, turret rules, unit categories, projectile stop / pass rules, % HP formulas [U-307..U-313].
- [x] Ten item slots (special + 8 + boots), movable shop, channel rules (6 s recall / portal), wet → no burn [U-322][U-337][U-342][U-344][U-369].
- [x] Wall HP + break / crumble animations, structure collapse, rock outcrops, water fountains, portals as light beams [U-341][U-346][U-349][U-350].
- [x] Water as numbers + source first, then destination [U-339][U-340][U-348].
- [x] Classic runes, masteries 30/30/30, many items / mythics / potions, build creator + auto-buy, auto-levelling [U-317..U-324].
- [x] Champion folders + full custom champions, pixel-map editing, Windows / macOS builds, LAN / public test [U-326..U-331].
- [x] Quiet assassins, skill lockouts, elevation rework (raised rocks / dents), Air Nomad temples [U-345][U-347][U-350][U-352].
- [x] More champions (last) [U-328].

## M19 — Round 8 (2026-10-28)

- [x] XP range ring in the range view [U-354]; portals in the far corners [U-355].
- [x] Lava: few rocks, melts walls (ice fast, halves the lava time) [U-356]; softer walls, breakable natural rocks (2 × HP, grow back) [U-359][U-360].
- [x] Varied rock shapes (mostly single rocks); thrown rocks / magma rocks stay [U-359]; map rocks are real walls → lava / rock bolts stop at them [U-362].
- [x] Odd blocked spots around bases removed (rock cores left without trees) [U-358].
- [x] Paths: body-size look-ahead smoothing, cliffs block, second try only one size thinner [U-357].
- [x] Recap / kill feed never "unknown" (killer kind sent) [U-363]; displacement = timed CC [U-368].
- [x] Moon: +0.5 % water power per 1 % phase all month; full moon +25 % ranges (water autos too), cooldowns × 0.90 [U-370].
- [x] Everybody collides (allies, minions, monsters); spirits, ghost items and the Mist Dancer pass [U-367].
- [x] Jungle: growth per respawn, respawn timers per monster, buff camps (Ember, Wan Shi Tong's Wisdom), epic Lion Turtle (team stacks) + Sun Dragons (team gold), timers on minimap / map / Tab, HP numbers on big monsters [U-364..U-366].
- [x] Jungle / support items [U-366]; buff passes to the killer.
- [x] Post-game chat + graphs [U-371]; ping + emote wheels, own emotes / sounds [U-372].
- [x] Everything in resource packs [U-373]; server download of versions / packs, server password [U-374]; named versions + file hash ID [U-375].

## M20 — Round 9 (2026-10-29)

- [x] Comet = 2 × full moon [U-377]; rock bending source-first (Taliyah W-like) [U-378]; wall cracks in 3 states [U-379].
- [x] Wall segments 100 × 33/66/99, levels 1/2, lifting, segment HP 300 / ice 100 per skill + rank [U-380].
- [x] Ally → ally lightning redirect [U-381]; no koi spirits in the jungle (Knowledge Seeker).
- [x] Walls in free shapes drawn by the player; wall numbers per skill in kits and the maker.


- [x] Text chat (Enter) [X-23].
- [x] Replays, spectator [X-19][X-20]; audio + sound fog [X-18]; ping wheel / voice [X-23]; PL/EN [X-28].

## M21 — Round 17: Aatrox, universal skill look, clearer timers (2026-10-31)
- [x] Cast stages, chains with pull, free casts, Transform [U-456][X-203..X-205].
- [x] Passive proc cooldown on the P icon [U-457]; multicast pips / window ring / seconds [U-458].
- [x] Programmable skill look on the exact hitbox (vis.*) [U-459]; own champion models from .champ (model.*) [U-460].
- [x] `dump_content --check-champ FILE` validates an own champion file.
- [x] Fear status (Aatrox ult uses a slow for now); lifesteal on Umbral Dash; skill icons for the copy.

## M22 — Round 18: shapes, sweet spots, stats, LoL mechanics (2026-10-31)
- [x] Geo shapes + sweet zones visible before / after the cast; standard skill templates; docs/champion-file.md [U-461][U-462].
- [x] Crits, arcane / martial / skill power, rank growth for every number + tooltips, aa reset, ghost dashes [U-463..U-465][U-470][U-471].
- [x] LoL mechanics module (vamp kinds, on-hit, crits, fear); Aatrox: one ult on T (fears minions), random Y, dash omnivamp [U-468][U-472][U-473].
- [x] Hearing only from moving units, 600 range [U-466]; glitch guards [U-467]; freeze: watchdog logs + no fast-forward [U-469].
- [ ] The original intermittent freeze still needs a reproduction. Keep the frame and tick watchdogs enabled.

## M23 — Rounds 19–20: crowd control kinds, LoL / Dota sections, features, mods, pack order (2026-10-31)
- [x] Silence → LoL; own Chi Block / Disarm / Subdue [U-474]. LoL AP + magic pen [U-475]. Dota 2 module [U-476].
- [x] Switchable Dota features, off by default [U-478]; LoL items only in versions/lol-mod with its own pack [U-478].
- [x] Resource packs in order, first wins [U-479]. GitHub updated [U-477].

## M24 — Round 21 (2026-11-04)
- [x] Crash at ~6 min + glitches + lag: snapshot order fixed, end marker [U-487] (likely also U-489, U-490).
- [x] Ping / FPS toggle, FPS limit [U-488 part]; CS on top, fire fuel / fire rage [U-493]; camera button [U-494].
- [x] Companion free while coming, cancel, 3 min cooldown [U-491]; body + companion fetch, timers −3 s [U-495].
- [x] Damage types + record [U-492]; Vulkan only [U-496]; map textures per match [U-497]; sky modifiers per kit element + Alt [U-498].
- [x] Install scripts, SERVER.txt, Aatrox sheet ≤ 4096 px [U-499][U-500].
- [x] NEXT — graphics quality setting (Low = today; Medium / High = models rendered at 2× / 3× px, chosen per pack folder
      models_hd/; make_models.py + lol_skin_make.py get a --px option) [U-488].
- [x] NEXT — smoother animations: render 2–3× more frames (FRAMES table / max_frames) for Medium / High; the client
      already plays any frame count [U-488].
- [x] NEXT — "Alt expands everything": item tooltips, status chips, the stats panel (formula lines like the skill tooltip).
- [x] NEXT — damage record also in the post-game stats (pre / post / mitigated per champion).
- [ ] External network and router verification requires the deployed server. The old test champion left the active roster under [U-769].

## M25 — Vulkan graphics engine (2026-11-04)
- [x] SDL GPU renderer locked to Vulkan + SPIR-V shaders; bloom, grade, vignette, sharpen; frame blending; soft shadows; skill glow; light pools; quality setting; HD model pipeline [U-501].
- The following graphics list records the original M25 proposal. M26 and M34 cover the effects, live lighting, freely turning cameras and meshes. The sheet-specific steps are historical.
      1. Real 3D art instead of the placeholder models (the biggest visual gain; shaders cannot add detail).
      2. Animated water and lava: a mask texture from the map cells + a scrolling shader (ground is a static texture today).
      3. Particles for skills (sparks, smoke, embers) with the same additive soft discs; heat haze over lava.
      4. Real shadows from the sun direction; more than 8 model directions.
      5. Multi-page sheets, so converted League skins can use more pixels (now 100 px to fit 4096).
      6. A real 3D engine on SDL_GPU (a rewrite of the drawing; big).

## M26 — Quality levels, effects panel, art models (2026-11-04)
- [x] Quality = resolution only (original on top); Effects panel [U-502]; animated water + lava [U-502]; particles [U-503]; champion models from the art [U-504].
- [x] Rendering all 71 champions (tools/art/art_models.py, resumable; commits itself at the end).
- The original TRELLIS proposal was superseded by the live mesh workflow in [RENDER3D](docs/RENDER3D.md).
- [x] Same art treatment for monsters / minions / structures (they have no full-body art yet: ComfyUI first).
- [x] Softer map: coasts and walls are still blocky (cell by cell); blend neighbouring cells when painting the ground.

## M27 — Hitch, bug hunt, Polish (2026-11-05)
- [x] Background model loading with a loading bar [U-505]
- [x] Copy addresses in the menu [U-506]; practice developer mode + DEV square [U-507]
- [x] Bug hunt: statuses, interactions, death / respawn, items [U-508]; knock-up animation; looks for statuses without one
- [x] Polish catalog coverage and format validation [U-756]. Native-speaker playtesting remains useful.
- [x] Vulkan validation rerun on this build
- Still open: TRELLIS weights (user download), monster / minion art, softer map coasts

## M28 — Champion maker, server app, mud, sky (2026-11-05)
- [x] em_champion_maker [U-510]; em_server [U-511]; mud [U-513]; fire lights [U-514]; sky [U-515]; practice sizes [U-517]
- [x] Polish tools and server UI [U-756]. The later voice work is recorded under [U-512] in M35.
- Open idea: the maker builds a 3D model from a picture (tools/art/art_models.py) with one button

## M29 — For later [U-521] (2026-11-06)
- [x] Original map graphics in much better quality, same kind of quality levels as champions
- [x] Settings: allow / disallow animations and effects; own effects of any kind
- [x] Champion icons and splash arts (icons all, splash 49 of 72; finish with hq_art.py splash): higher quality, more original, less sloppy
- [x] Everything made locally; then another bug hunt
- [x] Fire heat levels [U-523]: red 600, red 800, orange 1000 (basic), yellow 1400, white, blue 2000, 2500, 3000, 3333: own graphic and physics each; heat in fire sweet spots
- [x] All skill graphics better, with settings under the champion graphics [U-523]
- [x] Ice dash / water arms: attach to walls or champions, pull self or grab them; metal cables too; pin into a wall (near walls only: fast move, then CC; displacement + airborne) [U-524]
- [x] CC time rules per skill: stack / refresh / refresh if longer; LoL sleep; every kind of fear in lol.cpp [U-524]
- [x] Update maker, graphics, effects, locale; bug checks; Windows and macOS work like Linux; push [U-524]
- [x] Missing effects, sfx, sounds; better sounds; missing models for own champions; basic + alternative texture pack; packs change anything [U-525]
- [x] Server versions saved as "server v1 DATE", new only when the content changed [U-525]

## M30 — Makers, director, plan of the map (2026-11-06)
- [x] Mud ground, symmetries, turning maps, makers in the window, menu, hitbox apart from model, drawn hitboxes, fire colours, item, loadout and unit makers, server address, item sorting, lobby stage, replay and practice director, base map plan [U-527..U-549]
- [x] Structures with art-based models (towers and nexus are still the old shapes)
- [x] Own sound for each monster and minion kind
- [x] Perspective and free camera rotation in M34 [U-667].

## M31 — The rest of the plan (2026-11-07)
- [x] Own champion moves at once, server corrects [X-02]; thrown skills start ahead by half the ping [X-03]; push-to-talk voice chat with the team [X-23]
- [x] Stone Push moves a whole wall [?-41]; Sinkhole and dents, thrown rocks collide [U-352]; Air Nomad temples [U-350]
- [x] Buildings for each nation, own sound and burst for every monster, minion and structure, shots coloured by who throws them, team rings on minions [U-541]
- Still open, and why:
  - [x] Live 3D renderer and freely turning camera [U-667].
  - Earlier tool proposals were superseded by the 3D asset and Polish speech workflows.
  - [x] The loadout maker can assign a keystone effect and postgame counter [U-718]. Polish text is covered by [U-756].
  - [ ] Checks only a person can do: real matches, clicks in the makers, voice between two computers, Windows and macOS programs

## M32 — Cameras, face, hands, voice (2026-11-08 … 09)
- [x] Cameras: the map turns, behind the champion, first person; arrow control [U-550][U-552]
- [x] Face control (em_face), hand control and bending gestures (hands/em_hands.py), camera chosen by name, live diagram, fallback from hands to face [U-551][U-567][U-568][U-635]
- [x] Voice chat as its own program: near, team radio, shared; mutes and volumes per player [U-553]
- [x] Drawn skill look from the video study; casting poses per element for every art champion [U-556][U-558]
- [x] Companions (3 new), Ground Twist, storm places, Iron Warden, dark spirits, the comet, Gale Wall [U-560 … U-566]

## M33 — The big wave, in parallel branches (2026-11-09 … 12)
- [x] Snapshots as changes against the acknowledged one (6 times smaller) [U-572]; better bots [U-573]
- [x] Map: classic recall, sizes, sky / vision settings, more stone walls, icebergs [U-574][U-577][U-578][U-611]
- [x] Casting: queueing, out-of-range modes, pathing round bodies, dash rules, combinations, cooldown resets [U-579 … U-582][U-618][U-621]
- [x] Lobby: scoreboard everywhere, match accept, watching everywhere, team graphs, match history [U-583 … U-587][U-623]
- [x] Shop as a building, undo, recommended, class filter, auto-buy per item set [U-617][U-619][U-620]
- [x] Rules: chances, evasions, critical skill damage, rule values with priorities, allow lists per map / version [U-588][U-590][U-591]
- [x] Mechanics: stat order checked [U-624]; core lists A and B, conditions, scaling, marked ground [U-599 … U-607][U-612 … U-615][U-622]
- [x] Sections: League-like [U-594][U-589], Dota-like and Smite-like [U-614]
- [x] Graphics: steady buildings, smooth motion at any frame rate, loadouts visible, lobby and makers tidied [U-586][U-596][U-597][U-601][U-608]
- [x] Stat and loadout icons [U-626]; no light glow [glow]; sizes ×2 / ×3, picking by picture, targets followed, animations not cut, 3D buildings, hand start points, hit reaction, grass bushes [U-627 … U-634]
- [x] Installers: Windows setup, macOS .dmg, Linux installer + AppImage, built in CI [U-593]
- Still open, and why:
  - [x] Linux AppImage and tar package launched locally.
  - [ ] Windows and macOS installers still need checks on their target systems.
  - [ ] Face and hand control with a real camera; voice between two computers; real matches with people: only a person can check
  - [x] The data templates cover throws, summon behaviour, map pickups and fountain pickups [U-614]. Shrines and scepter skill changes use the Dota-like section [U-657].
  - The sprite direction limit ceased to apply when the game adopted mesh animation [U-667].


## M34 — Real 3D, the last wave (2026-11-12 … 18)
- [x] Champion select fixed and bigger, animated 3D champions [U-636][U-647]; no shaking loadout panel [U-668]
- [x] Map: swamps and volcanoes [U-638]; bushes higher and wider, units in them 75 % visible [U-643][U-644]; heights of trees, rocks, icebergs [U-649]
- [x] Element interactions as one formula, combined abilities in the champion maker [U-640][U-641]
- [x] Simulation hunt: no autoattacks from deep water, minions keep out of water and no longer stick at buildings [U-650 … U-653]; out of range per ability [U-654]; death recap with damage dealt [U-655]
- [x] Own versions of every League, Dota 2 and Smite item; Dota section (secret shop, courier, drops, deny, runes, neutral items) [U-656][U-657]
- [x] Lava hurts its caster and allies too [U-658]
- [x] Every object on the map is a model of one system, shops and secret shop included [U-659 … U-663]
- [x] REAL 3D [U-667]: one renderer for units, buildings, objects, effects, the sky and the ground (Vulkan via SDL_gpu, skeletal animation on the GPU, 338 .glb models, 3D skins); the 2D world removed; smooth animation at any frame rate [U-665]; nothing shakes with the camera or zoom [U-666]; the same graphics in every camera mode, with a sky [U-637][U-645]
- [x] Frame time 2–3 ms [U-664]; loading 8 s → 1.8 s and in the background [U-669]; no crash when the GPU is out of memory [U-670]
- [x] Combustion can backfire [U-672]: a cast of a combustion skill broken by a stun-like hold (stun, fear, hex, polymorph, sleep, charm, taunt, terrify), knock-up, silence or any displacement (knock, pull, throw, carry) blows up on the caster and the allies the blast touches instead of just stopping (next tick, the skill's own size, picture and damage × the rule `combustion_backfire_pct`, 100 % by default, 0 = it only breaks; nobody's kill); slow, root, blind, freeze, mute / subdue and bloodbending only break it. Built; to play: cast Ember Monk's R and stun / knock it up / silence it during the 0.35 s cast
- [x] The full audit of every request [U-648] and the last bug hunts [U-642][U-646]: the audit's open items built (wt-fin-*, final-*), sanitizer runs clean, same-seed hashes equal in every rule set
- [x] Dead files moved out to the box's `work/elemental-moba/xDeadFiles/` [U-671] (old 2D models, unused sounds / textures, unused code saved as .removed.txt)
  - Conditional on playtest feedback for [U-672]. Consider other elemental backfires, a switch per skill and whether nearby enemies should also take blast damage. The current rule affects the caster and allies.

## M35 — The other MOBAs' systems, setup pipeline, controls (2026-11-18 … 26) — protocol 37
- [x] Champion select / camera / minimap / maker fixes [U-673][U-677][U-702][U-703][U-706][U-707]; no water / ice switch [U-674]; walk speed by stride [U-675]; Aatrox W [U-676]; solid shops [U-678]; trees burn in stages [U-679]; aspects [U-680]; emotes higher [U-681]; lighter effects [U-682]; light jungle trees [U-683]; autoattack looks from the hand [U-684]; dev mode = hitboxes [U-685]; drawn water skills [U-686]
- [x] League section: roles, role quests, jungle and Spirit Strike [U-687]; vision and stealth (wards, trinkets, camouflage, shimmer, true sight) [U-688]; epic monsters (drakes, Great Gloom, grubs, Herald, Atakhan, Vilemaw-like) [U-689][U-697]; on-attack effects [U-694]; modes as blocks + legacy modes, 2–8 teams [U-691]
- [x] Smite section [U-690]; Dota section and the merges of systems that were twice [U-692]; legacy eras everywhere [U-693]
- [x] Elevation systems per map: Elemental (default), League-, Dota-, Smite-like [U-696]
- [x] Entering a game: version → map → packs → mode → rules, patches on top, champion stats per game system, pack manifests and variants, the Game loadout tab [U-698][U-700][U-701]
- [x] The old 3v3 mode's systems as our own Hollow Altars preset on our own Crescent Hollow map, tuned from a study of how it played [U-699]; 12 original own champions on the core systems
- [x] Face control fixed, hands shown, gestures; voice control by sounds [U-704][U-705]; Polish announcer voice (Chatterbox) [U-512]
- [x] Release: protocol 37, pushed, CI installers for Windows / macOS / Linux green, public server restarted, ~/Desktop/laptop-moba made
- [x] The directly copied League content removed [U-711]: the local Aatrox and Taliyah (champion files, pictures, 3D models), the League-mod importer (`lol_skin.py`, `lol_skin_make.py`, `lol_maps/`), their `.gitignore` lines and the bundle's local tarball; moved to the box's `xDeadFiles/`. League-like *mechanics* stay
- Still open, and why:
  - [ ] Real people: two PCs, real camera / microphone, the installers on Windows and macOS, the feel of the new modes — only a person can check
  - [ ] Copying a bundle to the designated removable drive requires the drive to be present.
  - [x] Dedicated 3D models for epic monsters and section objects [U-695]. Checked stat conversions at levels 1, 18 and 30 across 72 champions. Competitive balance still needs live player feedback.
  - [x] Dota-like fountain, late talents, lane standards, supply gifts and legacy income item. Smite-like legacy starters, tiered actives and a boss execute [U-692][U-693].

## 2026-12-19 · Mobile and server replays [U-771]

- [x] Server replay browser, IP and password connection, spectator controls, touch input, gamepad bindings and scalable menus. See [Mobile and gamepads](docs/MOBILE.md).
- [x] Protocol 43 added browsing. The protocol 44 player accepts named rosters from recordings made on 42, 43 and 44. Gameplay changes can still cause old replays to diverge.
- [x] Android and iOS packaging scripts. Local storage checks cover interrupted copies, updates and player files.
- [x] ARM64 APK built locally with NDK r28. The signed archive passed asset, signature and 16 KB alignment checks. All 14 iOS shaders converted to Metal source.
- [ ] Test the Android package on a phone and build and test a signed iOS app with Xcode. Controller support covers PCs and handhelds. Native console targets require separate development kits.

## 2026-12-19 · Bot difficulty [U-752]

- [x] The lobby owner can set the level of one bot or all bots. The server controls queue matches. Practice remembers the last group setting.
- [x] Five levels from Intro to Master. The table in `src/game/ai/bot_level.hpp` sets reaction times, aim and decision rules. Expert and Master use role-aware draft picks, skill data, attack timing, positioning, counter-items and objectives. Master also covers undefended waves and allies under attack.
- [x] Protocol 44 sends per-team seat levels in the lobby and records them after the champion names. Protocol 42 and 43 replays use Intermediate for missing levels.
- [x] Roster drills and special-case checks. See [Bot checks](docs/bot-checks.md) for what the measurements cover.

## 2026-12-19 · Tutorial, review, Polish and data layout

- [x] [First Pass](docs/tutorial.md) teaches champion selection, loadouts and nine in-match tasks on a private map [U-753]. The lesson can be cleared with basic attacks.
- [x] Vision, light, translation lookup and replay indexing review [U-744]. A direct comparison covered 80 visibility scenes. Replay browsing returned the newest 200 of 206 records. Self haste and empowered attack bleed use independent values.
- [x] Polish [U-756]. Run `python3 tools/lang_fill.py --check` after rebuilding `dump_content`. The catalog contains 12,608 distinct keys. The scanner checks known UI labels, abilities, templates and format arguments.
- [x] [Shared skills](src/game/skills/README.md), [template index](src/game/skills/templates/INDEX.md) and [champion file sections](docs/champion-file.md) [U-754]. All eight data exports were identical before and after the layout change.

## 20 December 2026 · Graphics and creators

- [x] [U-772] Local mesh occlusion, bounded near-model refinement, corrected face projections and selected sleeve fits. Existing rigs and gameplay hitboxes retained.
- [x] [U-773] Terrain materials, atmosphere, moving foliage, projected model shadows, painted trees and ridges, detailed watchtowers and per-pack landscape settings.
- [x] [U-774] [Review tool](tools/hitbox_atlas/README.md) for a printable atlas and an offline decision sheet. The sheet includes conditional options and blocked Q entries.
- [x] [U-775] [Creator workflow](docs/creator-workflow.md) with 3D map inspection, terrain stamps, lane and mode editing, version controls, previews and draft protection.
- [ ] Ability replacement awaits review of the individual diagrams. Preserve all existing abilities until the player decides.

## 20 December 2026 · Follow-up on earlier work [U-779]

- [x] [U-770] The existing Ozai and Phoenix King skin are in Avatar Legends. Search titles, names or moves in Collection → Champions, switch skins and choose **Test in practice**. The client resolves names after the server sends the roster. Single-file checks no longer try to register an active pack file twice.
- [x] [U-718, U-775] Copies of all 19 maps retain the temple, alternate camps, breakable props, ritual sites and teleporters. [The editor](docs/creator-workflow.md) can manipulate these markers and distinguishes an explicit game default from inheritance. Unknown records survive the normal open/edit/save path.
- [x] [U-573, U-752] Bots use the mode's recall restrictions, walk within reach of actual pickups, and respect team vision for the Dota-style threat checks. [Decision checks](docs/bot-checks.md) cover ten targeted scenarios.
- [x] [U-771] Touch release and centering, menu and focus transitions, first stick input and the spectator scoreboard use the active input state. Android and iOS archive verification compares the version and actual bytes of every planned asset.
- [x] [U-593] Linux packaging starts in a fresh staging directory, including retries. The USB installer picks the most recent version numerically.
- [x] [U-778] [Client and simulation measurements](docs/performance.md) cover frame times, texture upload volume, map copies, shop data and fog. Retain the watchdogs while investigating the old intermittent freeze.
- [ ] Keep skill changes pending the hitbox review. Real-device, two-machine and public deployment checks still need the corresponding hardware or release session.

## 20 December 2026 · Model workshop [U-780]

- [x] Rebuilt the supplied court outfits in separate layers. Reviewed the four-angle captures and the extended arm poses. Preserved the original rigs and clips. Fitted 150 GLBs in the Avatar Legends pack, including distance versions.
- [x] [Model workshop](docs/model-workshop.md) covers the creator's optional side and back pictures, front-only fallback, fitted costumes, multi-angle renderer and motion checks.
- [x] Desktop packages include the picture conversion scripts. Existing GLB files open directly. Producing new models from pictures still requires Python 3 and Blender.

## 20 December 2026 · Character creation and motion checks [U-781]

- [x] Reuse the GLB and champion file layout. Build a fitted body from aligned views or transfer a rig to an artist's static mesh. Preview and save a verified pair. Keep the relief option available.
- [x] Adapt the supplied Ozai views into the selectable Court Robes outfit with the same 23 animation clips. Document the optional local sculpting workflow in the [model workshop](docs/model-workshop.md).
- [x] Check 398 GLBs in the three shipped model folders. Correct excessive stretching on 50 meshes while retaining all 1,070 clips in those files. Check the most affected poses in the game viewer. Small lining and ankle intersections remain possible during deep bends.

## 26 December 2026 · Own champions [U-782]

- [x] Start a practice pick directly from Collection → Own champions. The maker and the collection use the same confirmed lobby selection. A refused file reports the problem instead of picking another champion with the same name.
- [x] Keep private definitions and their test copies on the local machine. Use the same enabled files for practice and local replay playback. Shared hosts take the enabled, shareable files in roster order. Dedicated servers retain their allow switch.
- [x] Check practice, changing packs, hosts, guests, private files and duplicate names with `check_custom_champions` and a new test directory. Inspect both menu languages and play a match from each champion folder.

## 26 December 2026 · Cross-platform releases [U-783]

- [x] Package Windows, macOS, Android, iOS and Linux from the same tagged revision. Include native Arch, DEB and RPM packages, portable Linux files, a Docker/Podman image, install helpers and checksums.
- [x] Gate publication on the complete asset set, mobile checks, Linux package manager installs and isolated server startup. Document [installation](docs/install.md) and render commands in the release notes.

## 26 December 2026 · Hollow Altars [U-784]

- [x] Add a direct practice entry, list both eras together, enforce three seats per team on the server and keep the six-player event separate.
- [x] Apply classic setup and spell restrictions during selection and play. Preserve the starting Lamp and show active role objectives only.
- [x] Show both captures and the boss clock, announce the winning side and correct the Crest, Swamp boss and AI vision rules.
- [x] Supply original terrain, four ambient loops and two directional effects. Support local Vorbis, ordered variants, numbered JSON data and full game loadouts in manifests.
- [x] Check [the mode](docs/hollow-altars.md) in both languages, full bot matches, headless rules, the mixer and a real loopback lobby. Make the final interaction rules reachable on short screens.

## 26 December 2026 · Custom content and menu access [U-785–787]

- [x] Restore only the [twelve original champions](docs/own-champions.md) as standalone custom files. Open and test the editable Crescent Hollow map from Collection. Keep the existing map slot and protect custom content during installation.
- [x] Fit splash art above a separate name and progress strip. Selecting a portrait opens its abilities and loadout. Start at a 10-second minimum, adjustable for practice, hosting and the dedicated server.
- [x] Compare [menu routes](docs/menu-routes.md) before and after the redesign, repair nested navigation and test the English and Polish screens.

## 26 December 2026 · Loading breaks, diagnostics and frame timing [U-788–790]

- [x] Server-authoritative loading breaks with independent player state, deadline, reconnect and spectator handling. Protocol 45. Keep the in-game pause budget separate.
- [x] Publish [manual, automated and AI-assisted debugging tools](debug/README.md), isolated desktop profiles, offline frame reports, a serial test runner and structured local model review.
- [x] Pace to the active display or manual limit, discard missed deadlines, reuse visibility calculations for unchanged structures and recheck the result against full ray casting.

## 26 December 2026 · Match controls and review [U-791–798]

- Practice accepts `--practice-preset ID`. Pack authors can set the width-to-height ratio of loading cards in `screens/loading_aspect.txt`. A separate local profile uses these hooks.
- Korg guards the main epic camp in base mode. Older replay formats keep the previous encounter. Directional marks are easier to see, respect fog and clear on expiry. An empty resource bar no longer draws.
- The [match controls guide](docs/match-controls.md) covers separate pause ballots, surrender, group orders, private review and retention. Protocol 46 carries the new actions. Newly recorded matches keep version data and a portable observation track.
- `debug/automated/check_combat.cpp` exercises the objective, directional passive and double. `check_loading.py` drives local clients through the votes, moderation, retention, playback and ownership changes.

## 26 December 2026 · OwnGames [U-799–801]

[OwnGames](docs/own-games.md) supports separate profiles with named revisions, selectable defaults and a shared local and server setup. Each revision can choose its own map, mode, packs and gameplay rules. The default game keeps its own 3v3 shortcut. Private profile data is excluded from Git and release staging. The graphics pass adjusts silhouette shading and ground contrast, ties known projectiles to their caster and joins trail samples into tapered strokes. Four existing team combinations now reference the available Air Blade skill.

## 26 December 2026 · Movement and shop [U-802–803]

Options → Controls keeps separate keyboard bindings for click-to-move and WASD. Gamepad and touch include aim sensitivity, targeting priority and adjustable dead zones. The shop supports a pinned quick-buy shelf, recommendation cards, multiword searches and a purchase queue. Version-specific catalogues also govern bot targets and component orders.

## 27 December 2026 · Custom arenas and combat [U-804–807]

[Game Creators](docs/own-games.md) combines saved sets, checks for conflicts and explains the folders for manual editing. Custom arenas can use continuous cliff faces, grouped camp resets, tier-specific structures and floor-only altar indicators. The server controls attack release and the client fits the contact frame to it. Packs can supply animated spell surfaces, model detail textures and lobby preview clips. The [champion guide](docs/champion-file.md) describes the new controls. Deep checks cover creator sets, camps, capture rules, combat and attack timing.

## 27 December 2026 · Movement and hit feedback [U-808–809]

Walking follows interpolated ground travel and the full clip's stride. Packs can tune the gait and rig origin and bind a motion from their own take library. Directional hit regions use the cast polygon for both the warning and the strike. Combat sound selection accounts for the attacker's equipment and the target material. Intermediate bots learn active skills across available slots, and boss rallies have a time limit. Skill definitions can opt into a finite rank progression.

## 27 December 2026 · Attack distance and objective alignment [U-810–812]

The [match setup](docs/game-setup.md) controls autoattack distance for all hitbox systems. Map rules support a horizontal camp reflection and resource-aware relics. The client draws capture rings from server points and uses [pack assets](docs/own-games.md) for cliff scenery, fixed lairs, painted materials and stance motions. The simulator applies version overrides before spawning units. A sidestep checks the intervening terrain from the unit’s actual position before committing to a detour. The private roster and map checks stay with the custom game.

## 27 December 2026 · Match profiles and skin import [U-813–816]

The [custom game guide](docs/own-games.md) covers the non-elemental combat profile, shop catalogue, summoner bindings and host controls. The desktop [skin importer](docs/skin-import.md) accepts local packages and records a per-game conversion report. The game-specific ability ledger, video references and data stay separate from the public engine.

## 28 December 2026 · Protocol 47 [U-817–820]

[Season selection](docs/season-patches.md) groups builds by their parent game. [Rune pages](docs/rune-pages.md) are stored separately and checked by the server. An authored kit can lock Q, omit slots and include rankable passives. The renderer supports local alternate-form textures. The release excludes private games.

## 28 December 2026 · Animation coverage and materials [U-821–822]

[OwnGames](docs/own-games.md#timing-and-optional-clips) recognizes staged animation keys, action recoveries and a second UV set. The client uses optional action hints in the existing protocol 47 snapshot. The standalone validation records explicitly distinguish a confirmed binding, an equivalent motion, a fallback and an unresolved source label. Live match verification remains open.

## 28 December 2026 · Local preflight [U-823]

Verified the active pack against the private copy and the archived inputs. Host changes keep temporary rune selections and restore the previous unlocked Q when valid. Structure tooltips omit inactive attack stats. Champion animation follows replay speed, visible source cues and confirmed releases. Loader options for independent skeleton roots, carried props and channel fades are documented in [OwnGames](docs/own-games.md#timing-and-optional-clips). Offline pose rendering and compile-time checks cover reference data and state changes. A live match and interactive browser playback remain unverified.

## 28 December 2026 · Skill and shop checks [U-824]

The [champion format](docs/champion-file.md) supports exact rank values, health payments, recast prices and rank-dependent charges. The HUD uses the same base curves as the server. Instant and staged effects use match time, and two-way form changes on shared rigs select the outgoing action. Targeted items validate the enemy before consuming the activation. Compile-time checks cover costs, stocks, event timing and replay behavior. The private game holds the edition-by-edition comparisons and the remaining differences.

## 28 December 2026 · Champion media [U-825]

The client supports [voice and effect variants](docs/champion-audio.md), [fitted atlases](docs/own-games.md#champion-editions) and [collision outlines](docs/skill-effects.md). Visible direct hits can carry a source slot in unused bits of protocol 47. Base speech is original synthesized English with neutral stock voices. Private source files stay in the local game. The inventories distinguish named clips, substitutions, approximate assignments and unknown triggers. Offline checks cover bindings, files and sampled poses. Live play remains unverified.

## 28 December 2026 · Edition selection and distribution [U-826]

A draft preview no longer reuses another champion's model or clip state while loading. Desktop packages include the base champion media index and its tables. Mobile packages omit the desktop browser. Private game data ships separately.

## 28 December 2026 · Edition families and model-only skins [U-827]

An opt-in edition list groups related champion IDs and exposes the model status in the draft. The patch can restrict picks to a single available edition per family. Optional protocol 47 appearance keys and a bounded replay extension retain model-only skin selections when the exact kit and skin are installed. See [skin transport](docs/skin-transport.md).

## 28 December 2026 · Cast, passive and follow-up signals [U-828]

Timed completions carry their stage without repeating the cast animation. Manually split projectiles retain the recast stage. Allied champions can signal an accepted passive and secondary shields, blinks, transforms and terrain-only rings through five short-lived snapshot stamps. [Event mapping](docs/champion-audio.md)

## Live voice conversion [U-829]

[Voice settings](docs/live-voice.md) select a local GPU model or an exact game and champion assignment. The desktop voice helper converts outgoing audio before network encoding, with bounded buffering and independent receive playback. Missing models or errors mute transmission. Training from authorized speech is a separate opt-in tool.

## Portable voice effects [U-830]

Four native effects and deterministic per-kit settings work on desktop without an external runtime. The optional [GPU setup](tools/voice/SETUP.md) and model importer are available from the main menu. The installer ships code and documentation. Personal voices and checkpoints remain local.

## Starter voice catalog [U-831]

The speaker can opt into a separate five-model catalog. Its source, digests and installer are documented in [voice setup](tools/voice/SETUP.md). The worker supports RVC v2 with and without explicit pitch input. Existing personal slot numbers and kit assignments remain independent.

## Champion surfaces and skillshots [U-832–834]

The renderer now accepts double-resolution atlases over the existing position-checked charts. Aim guides and world cues distinguish in-flight projectiles, single-target contact and ground impacts. The simulation reads optional per-slot rules for mark ownership, ranked scaling, timed effects and movement. Model and kit files remain in their own game profiles.

[Material format and match checks](docs/champion-surfaces.md)

## Innate abilities and historical outfits [U-835–836]

A passive can now select one of twelve named behaviors. The on-screen passive control and the stance shortcut can target the active ones. Owner-only counters retain the existing snapshot size. The renderer can select an adapted historical rig and fitted chart, with the original motion library. [Controls, profile keys and checks](docs/innate-abilities.md)

## Cast, movement and selection fixes [U-837–838]

Temporary abilities expire with the body. Short disables can end a beam or a hop between pulses. Finish-swing release keeps one pending hop direction. The client handles empty virtual trinkets, concealed mimics, untargetable spirits, paid ranks and tied form progress. Both ally attachment paths now check the same distance and eligibility. Homing bounces switch their target lock on each new leg. A hostile burst bound to an enemy checks that the primary target still exists at release. See the [regression checks](docs/innate-abilities.md#regression-checks).

## Local kiting controls and shared play rules [U-839–840]

The nearest-enemy action uses the local visible snapshot and issues a standard attack only when a target is within body-edge range. The scoreboard shortcut and cursor prompt are local preferences. Test with check_kite_controls and check_classic_camera. Check camera alignment on both map sides and verify a movement order remains in place on an empty scan.

The first wave now uses the selected body system before a player joins. Optional combat-profile modes require explicit selection. Test the mode transitions with check_hollow, wave timing with check_wave_profile and independent defense placements with check_away_structures. Roster sharing requires opt-in at both ends. See docs/own-games.md.

## Imported models and skill overrides [U-841–842]

The loader retains 16-bit joint indices, sorts imported animation keys and supports direct aliases for embedded clips. Selectable abilities are refreshed after version overrides. The shop and the HUD agree on credit. The tests in check_model_placement and check_own_games cover key ordering and ability registration. Private profiles and personal settings remain separate from engine installers.

## 2 January 2027 · Skill flights, passives and active items [U-843–848]

Flights resolve first contact, returns, attachments and repeated hits from the supplied records. Aurora Q returns to the caster, Xayah R shares one hit across its feathers, Fizz R follows its carrier, Zilean Q chains two bombs, and LeBlanc Q/R, Vladimir R, Neeko W and Master Yi Q keep separate marks, copies and strikes. Fast waves sweep between simulation steps, delayed parts keep their release timestamp, and transformed bodies use their own rigs. See [skill effects](docs/skill-effects.md).

Passive checks cover the full roster: Janna's directed haste, Kassadin's magic reduction, Dr. Mundo's guard and regeneration, Kalista's spears, Twitch's venom, Neeko's disguise, Zaahen's revival and Seraphine's echo are among the verified entries. Single-use summoner pickups, Zoe W's volley and thirteen active items use the existing equipment path. Camille Q and the W controls keep their charge and timing rules.

Champion data, growth curves, shops and field catalogues were corrected against the supplied records. The model loader resolves base textures, facing and lighting with the local packs; alternate forms, companions and secondary casts bind their own motion and media. The public engine carries no private game data or personal settings.
