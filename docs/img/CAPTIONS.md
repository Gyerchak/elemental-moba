# Screenshot captions (Elemental MOBA, build 0ac5277, 2026-11-28)

All commands run from the project root `Projekt/elemental-moba/`, real Wayland window (`SDL_VIDEO_DRIVER=offscreen` does NOT work: no Vulkan
headless surface on this machine). Common settings for every game run: `EM_NO_VSYNC=1`, window `--windowed --size 1600 900`
(`<SIZE>` below), shot as BMP then `magick in.bmp -resize '1400x>' -strip out.png`. `$S` = scratch folder. `EM_*` = environment variables.
Game-time facts used: 1 real second = 12 game minutes; match clock 0:30 = midnight, 1:30 = noon, 25:30 = solar eclipse, comet 29:00-31:00.
Bots (the other 9 players) fill the match; "Hubert" is the local player; `--manual` = the local champion does not play itself.

## Game screens

### 01-menu.png
`EM_MENU_SHOT=$S/menu.bmp build/elemental_moba --windowed --size 1600 900`
Main menu over the key art (ice mountain, volcano, pagoda). Three columns: Play (Practice, Watch bots, Multiplayer, Host a match, Host a server,
Match history, Options), Collection (Champions, Items and builds, Loadout setups, Own champions, Interactions, Version) and Create (the five
makers, Quit). Version line says "placeholder build - version official-0.1".

### 02-champion-select.png
`EM_SELECT_STAGE=1 build/elemental_moba --autotest 1 --shot-select --shot $S/sel2.bmp --champ 4 --windowed --size 1600 900`
Champion select / lobby room: searchable champion grid with role and element filters, the skill rows of the highlighted champion (Q / G / H
choices), the 3D stage with the champion model in the middle, team panels (Fire Nation / Earth Nation), team and lobby chat, and the lobby
settings (mode preset, map "Elemental World", mode "Classic", Ready / Start / Leave). The shown champion is Magma Herald (not the `--champ` value).

### 03-champion-select-loadout.png
`build/elemental_moba --autotest 1 --shot-select --shot $S/sel.bmp --champ 0 --windowed --size 1600 900`
Champion select with the loadout overlay open on the Runes tab: marks, seals, glyphs, quintessences, a "Gives in total" sum and a rune
tooltip (Seal of Spirit). Tabs along the top: Runes, Masteries, Specialisation and Keystone, Build, Levelling, Aspects.

### 04-loading-screen.png
`EM_LOADING_SHOT=$S/load.bmp EM_LOADING_SHOT_QUIT=1 EM_LOADING_SHOT_AT=3 build/elemental_moba --autotest 5 --champ 0 --windowed --size 1600 900`
Loading screen 3 s in: ten big splash cards (5 per team) with champion name, player, "ready" state, skill keys, loadout icons and aspects line;
the header says "Everyone is ready: the match starts in 3 s" with a 3:00 limit clock. Two cards show a coloured placeholder disc instead of splash art.

## In match (classic top-down camera, 3D world)

### 05-lane-skirmish.png
`EM_NO_VSYNC=1 EM_CAM=256,256 build/elemental_moba --autotest 40 --shot $S/m3.bmp --champ 0 --start-min 1 --first-wave 1 --windowed --size 1600 900`
Daytime (1:40 on the sky clock) skirmish in the middle of the map: Ember Monk (fire) fires a flame bolt at a group of red and green minions next
to a large Moss Titan boss with its red health bar. Autumn-leaf ground, full HUD: player portraits left, enemy list right, minimap bottom right,
ability bar and stats bottom centre, clock/score and "next: Solar eclipse" top right.

### 06-skills-fire.png
`EM_NO_VSYNC=1 EM_CAST="1@3,2@3.4,3@3.8,4@4.2,5@4.6" build/elemental_moba --autotest 5 --shot $S/c1.bmp --manual --champ 0 --start-min 0.4 --windowed --size 1600 900`
Fire champion (Ember Monk) after casting five skills in a row (practice: level 18, no cooldowns): a ring of fire spikes with an orange glow and
spark particles around the champion and an enemy bot (Mire Weaver) hit by them. Night on the sky clock (00:05 at start 0:24), in front of the red
Fire Nation shop; cooldown numbers 3 / 10 / 8 / 9 / 6 on the ability bar.

### 07-skills-ice.png
`EM_NO_VSYNC=1 EM_CAST="1@3,2@3.4,3@3.8,4@4.2,5@4.6" build/elemental_moba --autotest 5 --shot $S/c3.bmp --manual --champ 6 --start-min 0.5 --windowed --size 1600 900`
Frost Hunter (water / ice) at night: a cluster of blue ice spikes on a light-blue circular ground mark to the right, and a bot (Elder Bamboo) next
to the champion. The yellow message line "Ice Wall: costs more water than you carry..." shows the resource rule of waterbending.

### 08-skills-water.png
`EM_NO_VSYNC=1 EM_CAST="1@3,2@3.4,3@3.8,4@4.2,5@4.6" build/elemental_moba --autotest 5 --shot $S/c2.bmp --manual --champ 5 --start-min 1.3 --windowed --size 1600 900`
Tide Healer (water) by day: a large glowing cyan water bubble/shield on the left of the champion, a small white cast spark on the right. Same
"costs more water than you carry" warning. Not a team fight: only the player and one effect.

### 09-night-sky.png
`EM_NO_VSYNC=1 EM_CAMERA_MODE=2 EM_CAM_PITCH=-20 build/elemental_moba --autotest 3 --shot $S/k4.bmp --manual --champ 0 --start-min 0.5 --windowed --size 1600 900`
Behind-the-champion 3D camera tilted up at midnight (clock 0:33): dark blue starry sky above the Fire Nation base with red pagoda buildings,
a shop and bots. HUD top right shows "Night" and "Moon" badges and "next: Solar eclipse".

### 10-solar-eclipse.png
`EM_NO_VSYNC=1 EM_CAMERA_MODE=2 EM_CAM_PITCH=-25 build/elemental_moba --autotest 3 --shot $S/k5.bmp --manual --champ 0 --start-min 25.45 --windowed --size 1600 900`
Same camera at the darkest point of the solar eclipse (match clock 25:30, noon): the sky is dark with stars in the middle of the day, sight is
down to 5 %, and the HUD badges read "Moon / New moon / Solar eclipse" with the clock text "next: Comet".

### 11-comet-sky.png
`EM_NO_VSYNC=1 EM_CAMERA_MODE=2 EM_CAM_PITCH=-25 build/elemental_moba --autotest 3 --shot $S/k6.bmp --manual --champ 0 --start-min 30.45 --windowed --size 1600 900`
Night during the comet event (clock 30:48): the whole sky has a red/crimson tint and the HUD shows the "Comet" badge (fire power bonus). Honest note:
no comet object is clearly visible in this view, only the red sky and the badge.

### 12-hud-closeup.png
`EM_NO_VSYNC=1 EM_STATS_OPEN=1 EM_SKILL_TIP=3 EM_CAST="1@2.5,2@2.8,3@3.1" build/elemental_moba --autotest 4 --shot $S/hud.bmp --manual --champ 0 --start-min 1.1 --windowed --size 1920 1080`
then `magick hud.bmp -crop 1500x560+210+520 -resize 1400x`. Crop of the bottom HUD: champion portrait with level 18 and name, the expanded stats
panel, ability bar P Q W E R T Y plus G / H specials with cooldown counters, green health and orange resource bars, the 9 item slots, buttons
(SHOP, SCORE, HOME, AA, DEV, QC, PORT, CAM, FAR) and the open tooltip of skill E "Jet Propulsion" with damage, cooldown, range and cost formulas.

### 13-shop-in-match.png
`EM_NO_VSYNC=1 EM_OPEN_SHOP=1 build/elemental_moba --autotest 6 --shot $S/shop.bmp --manual --champ 2 --start-min 1.3 --windowed --size 1600 900`
The in-match shop panel (draggable window) open over the map: search box, stat filter list on the left, class tabs (Mage, Marksman, Fighter, Tank,
Assassin, Support), sort buttons, recommended item grid for the class "Tank", an empty inventory row and Sell / Undo. Gold 500.

### 15-terrain-lane-jungle.png
`EM_NO_VSYNC=1 EM_CAM=30,250 build/elemental_moba --autotest 3 --shot $S/v_lane.bmp --manual --champ 0 --start-min 1.2 --windowed --size 1600 900`
Default map, left edge: a paved stone lane running down the picture with autumn-leaf grass on both sides and dense jungle trees at the edges.
Daytime; no units nearby, HUD around it.

### 16-terrain-jungle-rocks.png
`EM_NO_VSYNC=1 EM_CAM=120,330 build/elemental_moba --autotest 3 --shot $S/v_pond.bmp --manual --champ 0 --start-min 1.2 --windowed --size 1600 900`
Jungle in the Fire half: thick trees, bushes and a ridge of grey boulders on orange-brown ground (the camera was aimed at a water source but
shows the nearby rocks, not the pond).

### 17-terrain-glacier-sea.png
`EM_NO_VSYNC=1 EM_CAM=30,40 build/elemental_moba --autotest 3 --shot $S/v_pole.bmp --manual --champ 0 --start-min 1.2 --windowed --size 1600 900`
The north pole: a white-grey cracked glacier surface, an iceberg (low-poly blue-white rocks) bottom right, deep teal sea water, and the paved top
lane leaving to the upper right through autumn ground.

### 18-terrain-sand-turret.png
`EM_NO_VSYNC=1 EM_CAM=90,420 build/elemental_moba --autotest 3 --shot $S/v_base.bmp --manual --champ 0 --start-min 1.2 --windowed --size 1600 900`
Beach / base edge of the Fire Nation: rippled pale sand, dark dryland, a red-and-gold fire shrine or inhibitor with a flame in a ring (bottom left)
and a black-and-red turret (top).

## Other maps

### 19-map-ember-pit.png
`EM_NO_VSYNC=1 EM_CAM=256,256 build/elemental_moba --autotest 6 --shot $S/map_ember_pit.bmp --manual --champ 0 --start-min 1.2 --practice-map ember_pit --windowed --size 1600 900`
Map "Ember Pit" (mode map): a mossy stone crossroads between four big fields of glowing red-yellow lava (magma surface). The minimap shows the 3x3 node grid.

### 20-map-howling-gorge.png
`EM_NO_VSYNC=1 EM_CAM=256,256 build/elemental_moba --autotest 6 --shot $S/map_howling_gorge.bmp --manual --champ 0 --start-min 1.2 --practice-map howling_gorge --windowed --size 1600 900`
Map "Howling Gorge": a single diagonal stone lane with grass strips on each side, on a field of white cracked ice. The minimap shows the one long diagonal.

### 21-map-foggy-swamp.png
`EM_NO_VSYNC=1 EM_CAM=130,256 build/elemental_moba --autotest 5 --shot $S/sw2.bmp --manual --champ 0 --start-min 1.2 --practice-map foggy_swamp --windowed --size 1600 900`
Map "Foggy Swamp" (resource pack map_foggy_swamp, oval arena): paths of orange leaves crossing shallow blue-grey water channels, large dark swamp trees,
and a brown monster at the left. Minimap shows the oval map. `map_elemental_world` is the default map (used in 01-24); crescent_hollow and
seal_ring were also run but their centres are plain, so they are only in 25.

### 36-camera-behind-3d.png
`EM_NO_VSYNC=1 EM_CAMERA_MODE=2 build/elemental_moba --autotest 5 --shot $S/sw3.bmp --manual --champ 0 --start-min 1.3 --practice-map foggy_swamp --windowed --size 1600 900`
Chase camera (camera mode 2) behind the champion at the base on the Foggy Swamp map: tiled stone platform, shop building, a bot, and the blue sea
at the left edge of the map in the background. Shows the real 3D perspective of the world.

## Post-game

### 22-postgame-statistics.png
`SZ=1920x1080: EM_NO_VSYNC=1 EM_POSTGAME=0 build/elemental_moba --autotest 3 --shot $S/pgh0.bmp --manual --champ 0 --windowed --size 1920 1080`
"VICTORY" screen, tab Statistics: per player level, K/D/A, CS, gold, damage, taken, heal, shield, vision and the keystone impact line, my team above,
enemy team below, the local player highlighted in yellow. The numbers are MADE UP by the test hook `EM_POSTGAME` (no match was played).

### 23-postgame-damage.png
`EM_NO_VSYNC=1 EM_POSTGAME=1 build/elemental_moba --autotest 3 --shot $S/pgh1.bmp --manual --champ 0 --windowed --size 1920 1080`
Same screen, tab "Damage record (Alt)": dealt / before defence / stopped, taken / before defence / stopped, best hit, best auto, minions, monsters.
Also made-up numbers. (Page 2 "Loadouts and keystones" exists: `EM_POSTGAME=2`.)

## Maps (offline tools)

### 24-map-preview-default.png
`build/map_preview $S/mp_default.ppm default && magick $S/mp_default.ppm -filter point -resize 1024x 24-map-preview-default.png`
Top-down colour plot of the default map: diagonal deep-blue sea, sand beaches, glacier corners with ice, brown lane paths (mid, top, bottom), jungle with
dark tree groves, light-blue rivers and ponds, two base circles bottom-left (Fire) and top-right (Earth), 1 pixel = 1 cell (512 x 512).

### 25-map-previews-all.png
`build/map_preview $S/mp_<id>.ppm <id>` for default, foggy_swamp, seal_ring, howling_gorge, ember_pit, crescent_hollow; labelled
`magick montage`. Overview of the six built-in map layouts (note: `map_preview` falls back to the default map for ids it does not know).

## Maker tools (each in its own window; picture taken by the tool itself)

### 26-champion-maker-skills.png
`EM_MAKER_TOUR=$S/tour_champion/t build/em_champion_maker` (file `t_1_p_01_0000.bmp`)
Champion maker, tab Skills: skill slots P W E R T Y Q G, sub-tabs (What it is, Numbers, Shape, ...), many sliders (damage, range, width, speed) and the
live preview with the champion and test dummies on a grid plus a time slider.

### 27-champion-maker-hitbox.png
`EM_MAKER_TOUR=$S/tour_champion/t build/em_champion_maker` (file `t_2_p_00_0000.bmp`)
Champion maker, tab "Hitbox, model, sounds": hitbox circles with offset/radius sliders, body type buttons and the 3D model preview of the red-robed Ember Monk
with direction buttons 0-7 and the "Playing: idle" animation line.

### 28-map-maker-terrain.png
`EM_TOOL_SHOT=$S/mk/map.bmp build/em_map_maker`  (a tour variant: `EM_MAKER_TOUR=... build/em_map_maker`, `t_map0.bmp`)
Map maker, Terrain tab: brush/rectangle/line/fill tools, symmetry, the paint palette (grass, sand, glacier, lava, tree, bush, rock, walls ...) and the
whole-map canvas with a lane, turret markers (T1..T3) and base objects on an empty grass map.

### 29-map-maker-lanes.png
`EM_MAKER_TOUR=$S/tour_map/t build/em_map_maker` (file `t_map2.bmp`)
Map maker, Lanes tab: three lane buttons, "Add a lane", "Remove this lane", automatic turret placement, mirror to the opposite lane, the lane's point
and turret coordinates, and the selected lane highlighted yellow on the canvas.

### 30-item-maker.png
`EM_MAKER_TOUR=$S/tour_item/t build/em_item_maker` (file `t_item2_top.bmp`)
Item maker: list of all items with prices on the left, the first item "Long Spear" open on the right with price slider, recipe slots and stat sliders
(health, attack, elemental power, defence, speed, haste ...).

### 31-unit-maker.png
`EM_MAKER_TOUR=$S/tour_unit/t build/em_unit_maker` (file `t_unit1.bmp`)
Unit maker: list of minions, turrets, nation shrine, spirits, bandits, drakes etc.; "Ranged Minion" open with percentage sliders (health, attack,
defence, speed, range, size), hitbox and the "Skills it casts by itself" slots.

### 32-loadout-maker.png
`EM_MAKER_TOUR=$S/tour_loadout/t build/em_loadout_maker` (file `t_loadout0_keystone.bmp`)
Loadout maker, Keystones page: tabs (Keystones, Trees, Tree nodes, Shards, Classic runes, Quintessences, Masteries), the keystone list (Elemental Surge,
Stoneheart, Tailwind, Fuel the Fire, Chi Rush) and the editor of the selected keystone (name, description, stat). Mostly empty form fields.

`em_main_maker` does not exist in `build/` (only the five makers above plus `em_face`, `em_voice`, `em_server`), so it was not captured.

## 3D viewer (em_view3d)

### 33-view3d-crowd.png
`EM_NO_VSYNC=1 build/em_view3d --shot $S/v3/a.png --size 1600x900 --frames 90 --cam 0 --hour 11`
Standalone renderer test scene: 24 red-robed champion models (animated, in different poses, one lying down) on grass with clover, next to a rippled
cyan sea edge (top-left). HUD text line top-left prints mode, MSAA, hour and triangle count (0.40 M).

### 34-view3d-fx-showcase.png
`EM_NO_VSYNC=1 build/em_view3d --shot $S/v3/c.png --size 1600x900 --frames 90 --fx`
The skill-effect showcase: a grid of every element (rows/columns of ice, fire, water, earth, air, lightning, ...) in several kinds (ground marks, spikes,
projectiles, shields, rings, beams), plus champions casting at the bottom. Good reference for the "elemental effects" look.

### 35-view3d-night-lake.png
`EM_NO_VSYNC=1 build/em_view3d --shot $S/v3/d.png --size 1600x900 --frames 90 --cam 3 --hour 20 --units 12 --at 256,256`
First-person style camera (mode 3) at 20:00: a dark lake with rippled water, trees and a turret on the far shore, grass close up and a dusk sky.

## Collection screens

### 14-item-browser.png
`EM_SCREEN_TOUR=$S/tour/t build/elemental_moba --windowed --size 1600 900` (file `t_41_items.bmp`)
"Items and builds" browser: search, stat filters, class tabs, sort options, a grid of ~100 item icons coloured by tier, and the "My builds" panel on the right.

### 37-loadout-setups.png
`EM_SCREEN_TOUR=$S/tour/t build/elemental_moba --windowed --size 1600 900` (file `t_34_setups0.bmp`)
"Setups - runes, masteries, keystone, build, levelling" editor, tab Runes: preset setups list on the left (Mage, Fighter, Tank default), mark / seal / glyph
choices, quintessence rows and the "Gives in total" summary on the right.

### 38-champion-list.png
`EM_SCREEN_TOUR=$S/tour/t build/elemental_moba --windowed --size 1600 900` (file `t_22_champ0.bmp`)
"Champions - every number": champion list on the left, and for Ember Monk (Mage, Fire) the full text of every skill with ranks, damage formulas and
cooldowns. Text is small (the page is data-dense).

## Not captured

- Lobby / "Host a match" setup screen: no env or CLI hook; the only way is a mouse click, and no safe input injection is available (`ydotool`
  daemon not running, `xdotool` is X11-only, `grim` is not installed). The champion select room (02) shows the lobby panels instead.
- A real team fight: bots do not meet the player on a short test run; 05 (skirmish with minions and a boss) and 06-08 (skills on their own or on one bot)
  are the closest.
- A visible comet object (11 shows only the red sky and badge).
