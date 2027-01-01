# The one 3D renderer (U-667)

**Rule:** everything that stands on the map — champions, minions, monsters, buildings, shops, trees, rocks,
walls, skill effects — is a real 3D model drawn by ONE renderer, from any camera. No pictures rendered
from 3D, no in-between frames. 2D stays only for the HUD and menus.

Phase A (this document's code) is the foundation: `src/render3d/` + the viewer `em_view3d`.
Phases B–D (at the end) moved the game onto it; since D8 it is the game's only world (no 2D world, no sprite sheets).

---

## 1. Where it runs

- The game window keeps SDL3's **gpu renderer** (Vulkan). The 3D renderer uses **the same GPU device**:
  `SDL_GetGPURendererDevice(renderer)`. No second device, no second window.
- The 3D pass draws into a **target texture of the SDL renderer** (`SDL_CreateTexture(…, TARGET)`);
  its GPU texture comes from `SDL_PROP_TEXTURE_GPU_TEXTURE_POINTER`. With MSAA the pass draws into
  its own multisample texture and **resolves** into that one.
- Order in a frame:
  1. `SDL_FlushRenderer()` — what the 2D renderer recorded so far runs first.
  2. Our own command buffer: one copy pass (instances, joints, changed terrain chunks, light map),
     one render pass (sky → terrain → still models → skinned models → later: effects), submit.
  3. `SDL_RenderTexture(picture)` — the 2D renderer draws the 3D picture, then the post effects
     (`PostFx`, unchanged: the picture goes into its scene texture) and the HUD on top.
- Depth: `D32_FLOAT`, **reversed** (near = 1, far = 0, compare "greater"): exact from the eyes in
  first person (near plane 4 units = 10 cm) to the far side of the map.

## 2. World space

- Render space = **game units**: x = east, **y = up**, z = the game's y (south). 32 units = one cell,
  38.9 units = 1 m (`kUnitsPerMetre`).
- Models are in **metres** (glTF). A model's placement matrix scales metres → units and applies the
  size rules (U-629: champions ×3, minions ×2, buildings ×2 …): `place(at, yaw, kUnitsPerMetre × size)`.
- A model's front is **+Z**; `yaw_to(fx, fy)` turns it to the game's facing.

## 3. Cameras (`camera.hpp`)

One `Camera` = view + projection + eye. The same world for every mode (U-637):

| mode | camera |
|---|---|
| Classic | orthographic, 51° down by default, adjustable from 20° to 89° in 0.1° steps. The side setting and the map control 180° rotation for team 1. |
| Turning (1) | perspective, 51° tall, 1500 units / zoom away, 0.92 rad high; the map turns with yaw |
| Behind (2) | over the shoulder, as far back as the body is big (×3 champions) |
| First person (3) | from the model's eyes |
| Free | director / spectator: any eye, yaw, pitch, fov |

Practice and matches read the classic pitch from `cam_tune_0`. The client scales north–south distances by the sine of the angle and heights by its cosine. The renderer uses the same ground scale for the 3D camera. Its 51.7° fallback only applies when the caller omits tilt. Debug view looks straight down and the director can override the angle.
`Camera::ray(px, py)` gives the picking ray; `to_screen` places names and health bars.

## 4. Terrain (`terrain.hpp`)

- A real mesh from the 512 × 512 grid: each cell **corner** height = the mean elevation of the cells
  around it × `kLevelUnits` (24 units = 0.62 m per level). One level slopes, two make a cliff.
- **16 × 16 chunks** of 32 × 32 cells, each culled by its box; only the chunks a change touches are
  rebuilt (a skill raising ground = `set_terrain(grid)` again: it compares the cells).
- The look per cell goes to the GPU as a 512² picture: texture layer (surface, tree floor, burned,
  bush, ice …) and flags (water, lava, under trees, dent). The shader mixes the four cells around a
  pixel with **wavy borders** (no square cells), from a **texture array** of the pack's ground textures.
- Water and lava are animated in the shader (noise from an exact integer hash: a sin() hash turned blocky far from the origin); lava
  glows.
- **Fog of war and night**: a 512² light map (the same RGBA the 2D view packs: rgb = tint, a = amount)
  multiplies the ground AND every model at its place (`set_light_map`).

## 5. Models

### Asset format
- **One `.glb` per model** in `resourcepacks/<pack>/models3d/<id>.glb`.
- Y up, metres, the origin at the **middle of the base**, front = +Z.
- **One base-colour texture** (an atlas). Vertex colour multiplies it.
- Optional vertex attributes: **`_TEAM`** (0…1: this part takes the team colour, keeping its shading),
  **`_GLOW`** (0…1: shines by itself).
- Animated models: **one skin** (≤ 1,024 joints), named animations **idle, walk, attack, cast, death**
  (+ extras: run, recall, emotes, each skill's own …). Translation / rotation / scale, linear or step.
- **Bodies made from art** (phase B, `art_model_blender.py`): joints `root` (the body's place: lifts and falls), `hips`, `spine`,
  `chest`, `neck`, `head` (bars and names sit over it), `upperarm_R/L`, `forearm_R/L`, `hand_R/L`, `armR` / `armL` (the fists: no
  skin, at the fingertips — effects and projectiles start at `armR`), `thigh_R/L`, `shin_R/L`, `foot_R/L` (`_R` = the body's right,
  −x). Clips: idle, walk, run, attack, attack2, crit, cast, dash, death, recall, ride, swim, emote_wave / cheer / laugh / taunt /
  dance / joke; an attack's blow lands at **42 %** of its clip (the [U-558] element styles time their release to it). Animals
  (companions, `quad_main`): `root`, `hips`, `spine`, `chest`, `neck`, `head`, `tail1/2`, `front_upper_R/L`, `front_lower_R/L`,
  `hind_upper_R/L`, `hind_lower_R/L`; clips idle, walk, run, attack, death. (The League-skeleton importer `lol_skin.py` and the local Aatrox were removed [U-711].)
  For humanoid front pictures, leave a visible gap between the sleeve and a long coat where they separate. On opaque
  pictures, the generator can recover a narrow underarm gap closed by grid sampling when the gap still connects to the
  background. Transparent pictures use their alpha channel to define the silhouette.
- **Far models**: `<id>_lod.glb` = the same skeleton and clips on about 4 k triangles (animals 3 k) with half the texture. The game
  draws a unit (or a companion) by its far model when it is small on the screen: under 260 / 170 / 100 px tall at Low / Medium /
  High, never at Ultra (12 % margin both ways: no flicker); the clips are mapped by name (`GameView::lod3d`). Each outfit uses its own reduced mesh from the same folder.
  A missing or incompatible sibling keeps the full mesh visible. [U-683] Still models too: the trees' `tree_lod`, `tree_1_lod`, `tree_2_lod` (24–32 triangles) are drawn for a whole
  32 × 32 chunk when even its biggest tree at the chunk's nearest point to the eye is under that size (`statics3d`).
- **Ids** (the game's `model3d`): champions by their slug; `minion_melee|ranged|siege|super` plus each nation's
  `minion_<type>_fire|_earth`; monsters by their slug; `companion_<animal>`; buildings `<kind>_fire|_earth` (turret, inhibitor, nexus,
  shop) and `secret_shop`, `air_temple`; `tree` (also `tree_1` slender, `tree_2` pine; [U-679] each one's `_bare` leafless and
  `_burned` burnt-down stump, `tree_burned` the round one's; [U-683] 96–206 triangles: few big leaf clusters), `bush` (the long grass of one
  bush cell), `shrub_0…2`, `swamp_tree_0…2`, `rock_0…3`, `iceberg_0…2`, `wall_stone|ice|metal` (one cell of a skill wall, 0.82 m
  wide and deep, 1.5 / 1.3 / 1.8 m high), `volcano`, `portal`, `rune_0…9`, `item_pouch|chest`, `courier`, `ward`, `sentry_ward`,
  `falcon`; [U-310] the rubble a destroyed structure leaves: `turret_rubble_fire|earth`, `inhibitor_rubble_fire|earth`,
  `nexus_rubble_fire|earth`, `structure_rubble` (any other structure: grey stone and timber); [U-657] models for the systems that place
  things: `shrine` (a healing shrine, Dota-like, 3.5 m wide), `smite_deployable` (a placeable totem, 2 m), `water_tentacle` (animated:
  idle, attack; 3 m), `plant_sapling` (1.2 m), `sand_soldier` (animated: idle, walk, attack; joints hips, head, arm_L / arm_R; 1.9 m),
  `spirit_chime` (a small floating pickup, 0.5 m, mostly glow). All made by `tools/art/world_models.py` and clean under `em_view3d --check`.
  **Skins** use `<champion>__<skin>.glb` and optionally `<champion>__<skin>_lod.glb` in the same pack.
  See the [model workshop](model-workshop.md) for fitted meshes, rig transfer and the motion check.
- Made by Blender scripts through ONE exporter, `tools/art/glb_export.py`:
  - `bake_atlas(root, tex_px, png, team_mats, joints)` — a kit model (the parts under one empty): modifiers
    applied, `_TEAM` / `_GLOW` per vertex from each part's material, every painted colour × a soft ambient
    occlusion **baked into one atlas**, the parts joined into one mesh;
  - `rig(body, joints, actions)` — moving parts (joint empties) → an armature (a still `root` bone + one
    bone per joint) with one looping action per animation, sampled from the sheet's own pose function;
  - `texture_material(name, img)` — the one material (champions: the picture is the atlas; their own
    armature with soft weights is built in `art_model_blender.py`);
  - `export(path, body, rig)` — writes the `.glb` (PNG texture, every action = a named animation) and
    prints `GLB <path> triangles … joints … actions …`.
  - Drivers: `world_models.py` (map things: buildings, trees, rocks, volcano, swamp trees, portal, runes,
    dropped items, courier, wards, falcon), `make_models.py` + `blender_models.py` (placeholder units,
    companions), `art_models.py` + `art_model_blender.py` (champions). `EM_GLB=1` = only the `.glb`.
  - [U-695] `frontier_models.py` builds the Dota-like and Smite-like objects, epic monsters, jungle
    companions and Wight. Run `blender -b --factory-startup -noaudio -t 1 --python-exit-code 1 -P tools/art/frontier_models.py -- river_crab ember_drake`
    to rebuild just those two models. Omit the names to write all 65 to the default pack.
    Each uses one 128 × 96 PNG palette atlas. The largest is 2,180 triangles, so the same mesh serves on phones
    and at a distance. The 51 moving models use the common rig exporter with idle, walk, attack, cast and death
    clips. The 14 stationary objects use the same material pipeline. The renderer looks up each slug first and
    caches a fallback for older installs that lack its model.
- **`em_view3d --check`** reads every `models3d/*.glb` through `glb.cpp` (no window): triangles, joints,
  texture size, box, team / glow share, each animation (and how far it moves the body), and the problems:
  not a PNG, not one texture, not metres, under the origin, origin off the middle, corners on no joint,
  rest pose ≠ bind pose, no idle, idle / walk that do not loop, a body flying apart. Exit code 1 on any.
  `em_view3d --lineup` stands every model in rows (3 m each, the moving ones walking) to look at them.

- **`em_view3d --studio DIR`** exports one `DIR/<basename>.png` per GLB in `<pack>/models3d`.
  Each sheet shows front, 45°, profile and back at one scale, fitted to that model's posed geometry.
  The stage uses neutral lighting, no team tint and the same skinning as champion select.
  The default pose is the start of `idle`, or rest if absent. For a held pose, pass a single
  `--anim` name and `--pose` as a fraction of that clip's duration (0 to 1).
  `--size 2560x960` is the default **whole sheet** size. Use a width divisible by four.
  `--quality 2` requests 4× MSAA. The log gives the actual sample count and clip time.
  Omit `--only` for the whole pack, or pass comma-separated basenames and prefix patterns.
  A missing selection, requested clip, unreadable model or failed write stops the batch with exit code 1.
  Use separate output folders for comparisons as matching PNG names are overwritten.

  ```sh
  build/em_view3d --studio build/stills --pack resourcepacks/avatar_legends --only 'ozai*'
  build/em_view3d --studio build/poses --pack resourcepacks/avatar_legends --only ozai,ozai__phoenix_king --anim idle --pose 0.25
  ```

### Destroyed structures, the map's one picture, skill cues
- [U-310] A destroyed turret / inhibitor / nexus sinks (1.2 s, out of sight); from 55 % of the sinking its rubble model (`<kind>_rubble_<nation>`,
  else `structure_rubble`) rises out of the ground and stays until the structure lives again (`unit3d`).
- [U-326] One picture for the whole map: the map file's line `ground_picture <1…100>` (`MapDef::ground_picture`; the map maker's slider and
  its slot "Picture of the whole map", the pack file `textures/map_picture.png`) is stretched over the 512 × 512 cells; `terrain.frag`
  mixes it into the ground colour by that percentage (100 = instead of the surfaces' textures, less = over them; water and lava still
  show on top). `Renderer::set_map_picture`. The picture lives in the map's resource pack (a server sends the map file, not the picture).
- Test hooks: `em_view3d --fx --pic-test <png>` (a test picture on a line, a cone, a circle and a rectangle skill, all cast east),
  `EM_KILL_TURRET=<ms>` (the first Fire turret dies), `EM_TEST_CUES=<0..4>` (water ride, haste, root, blink, magic stance on the human champion,
  moved to the middle of the map: use `EM_CAM=256,256`), `EM_MAP_PICTURE=<%>` (the map picture without a map file).
- [U-396] `GameView::skill_cues3d`: the skills that make no effect of their own but change the body: the water column (WaterRide: flowing
  streaks, rings, spray), haste (wind streaks), flight / Avatar State (a whirling cloud), root (vines), a blink (flashes at both places), a magic stance (`anim_flags` bit 64: a violet ring and sparks).

### In the game (`src/client/world3d.cpp`)
- **Ids**: units by `model_id` (minions and buildings by their nation: `nation3d`, `<kind>_fire|_earth` first; wards are units named
  Ward / Sentry Ward → `ward`, `sentry_ward`); a champion in its **skin**: mine as chosen in champion select, another player's as the
  server sent it (Options: other players' skins; found among my own skins by its splash picture), with "force own skins" the one I
  chose for that champion (`skin3d`); a champion's own model in its folder is also read from `champions/<champion>/<id>.glb`.
- **Cells**: trees (`tree`, `tree_1`, `tree_2` by the cell; [U-679] by its stage: whole, `<id>_bare` while it burns — flames up it,
  `effects3d` — or after its fire was put out, `<id>_burned` once it burnt down), shrubs (`shrub_0…2` on one in five of the
  other tree cells), long grass (`bush`), swamp trees, rocks, icebergs; walls raised by skills = `wall_stone|ice|metal` pieces, one per
  cell (a segment: along its length and across its thickness), as high as their look. Behind the champion and in first person, trees
  fade out from 2600 units, grass and shrubs from 1500 (the see-through pattern; no popping).
- **Loading** ([U-669]): `Renderer::load_model_async` reads the .glb and its pictures on three worker threads; `Renderer::pump(ms)`
  makes them on the GPU a slice at a time (a model's buffers, then one texture) — the loading screen pumps 12 ms a frame and shows the
  real progress, the match 2 ms a frame; a model asked for later draws its far model or the placeholder until it is ready. Textures of
  models that are not champions are made at 1024 px (the far models' size): the models' GPU memory in a match 1571 → 899 MiB.
- **No GPU memory** ([U-670]): every allocation, map and command buffer goes through `r3d::gpu::` (logged once per kind, nullptr
  back); textures fall back to white and are made again later, a frame that cannot be made is skipped, the renderer and its ground
  start again every 3 s. `EM_R3D_FAIL_ALLOC=N`: N % of them fail (a test).

### The reader (`glb.cpp`)
No library: a small JSON parser, accessors (all component types, normalised, strided), meshes into
**one vertex list** (44 bytes / vertex), parts grouped by texture / two-sided / cut-out, materials
(base colour factor + texture, emissive → glow, double-sided, alpha cut-out), PNG images through
`SDL_LoadPNG_IO`, the skin (joints in parent-first order, inverse bind matrices, the armature node
above them), animations. A still mesh hanging under a joint (a weapon in a hand) moves with that joint.

### Still models — instancing
Every still model is drawn **once per part for all its copies**: a per-instance stream (80 bytes:
placement 3 × 4, tint, team colour, first joint). Culled per instance by a sphere.

### Skinned models — GPU skinning, animation at render time
- `AnimState` per unit: the clip, when it started, speed (an attack fitted to the attack speed), loop.
- `evaluate()` samples every channel **at the exact render time**, interpolated between keys
  (slerp for rotations): animation runs at the full frame rate, never as pictures (U-665, U-597).
- **Cross-fade only when the clip changes** (walk → attack, 0.15 s); the same clip restarting snaps
  to its start with no blend.
- The joints' matrices (3 × 4 each) for all units go into **one storage buffer** per frame;
  `skin.vert` blends 4 joints per vertex. Measured: 0.4 µs per 9-joint skeleton on the CPU.

### Fountain spirits (U-710): the Raava / Vaatu look
**Design note.** The fountain guardian is our own spirit in the look of the Avatar world's two great spirits (The Legend of Korra,
Book 2): **Raava**, the spirit of light and peace, and **Vaatu**, the spirit of darkness and chaos. Both are flat, kite- / manta-ray-like
spirits with long wispy tendrils that fly and duel in the air; the art book calls them "negative images" of each other, imagined fused
back to back; Raava is a glowing white-and-light-blue spirit with swirling line patterns and a diamond eye, Vaatu the same shape in
dark red and black (other sources: purple with orange highlights); Vaatu's pattern grows more detailed and he gains tendrils as chaos
grows, and he attacks with tendrils and energy beams. Sources (read 2026-11-26; Fandom pages only through search-result quotes):
avatar.fandom.com/wiki/Raava, …/wiki/Vaatu, …/wiki/File:Vaatu_attacks.png ("light-blue spirit with swirling patterns and a diamond eye" /
"dark red-and-black … diamond eye"), …/wiki/The_Legend_of_Korra—The_Art_of_the_Animated_Series,_Book_Two:_Spirits ("negative images"),
…/wiki/Battle_during_Harmonic_Convergence_(9,829_BG) (tendrils and energy beams), …/wiki/Transcript:Beginnings,_Part_1,
…/wiki/Dark_Avatar, tvtropes.org Recap/TheLegendOfKorraS2E7BeginningsPartOne (purple with orange highlights). Our models are an original
low-poly design inspired by that look, not copies of the show's drawings.
- **Models** (`tools/art/spirit_models.py`, Blender → `models3d/raava_spirit.glb`, `vaatu_spirit.glb`): a flat kite body (4 m wingspan)
  hovering 2 m over a faint glow disc, a pointed crest with a diamond eye, raised glowing lines (wing edges, a swirl on each wing, a
  spine), two long trailing ribbon tendrils and four short side ones. raava_spirit: glowing white, sky-blue lines, gold eye and crest tip;
  vaatu_spirit: crimson and black, red-orange lines, purple barbs, sharper wings, two horns. Clips: `idle` (the float), `walk` (the
  ribbon flow of a glide), `attack` (rear back, lunge, the tendrils whip down; the strike at 42 %).
- **Per viewer** (`client/fountain_look.cpp`): the server sends one unit "Fountain Spirit"; each client picks the model by its own
  team — its team's spirit as Raava, the enemies' as Vaatu (`GameView::spirit_model`). A spectator sees both with the light look, tinted
  in each team's colour.
- **Size**: asleep half, awake whole — the server's `model_pct` (the unit's `model_size`, from −50 % to 0); it grows in 1 s and shrinks in
  3 s, so the picture grows and shrinks with it. Before its first wake the spirit has no unit: the client draws it asleep over the
  fountain (`sleeping_spirits3d`); after it, every team sees its unit through the fog (nobody is hit by a spirit they cannot see).
- **Effects** (`fountain_fx3d`): awake, a turning ring and motes of its next element (fire flames, air sparks, water drops, earth flecks,
  `NetUnit::pad_model` = 2 + element) circle it, with Raava's shine (a soft halo, gold-white stars) or Vaatu's darkness (purple-black
  smoke, red glints); each autoattack: the element's melee impact (the usual autoattack look), a stroke of the element from the spirit
  to the target, a burst, stars or smoke flying out, and its hit area (three champions wide) flashing on the ground. No health bar, no
  hitbox on the ground (it has none).

## 6. Light, sky, shadows
- `sky_light(SkyState)`: the **sun from the sky clock** (rises east at 06:00, orange when low), the
  **moon** at night as bright as its phase; sky / ground ambient; a distance haze for the perspective cameras.
- The sky shader (`sky.frag`, [U-645]): horizon → zenith, the sun's disc and glow, the stars at night (fixed places, a twinkle), the
  moon on its arc lit from the sun's side as a ball (its phase is the clock's), the eclipse (the dark moon slides over the sun, the
  corona, the day darkens), the five planets in a row during the alignment, the comet with its red glow (the classic camera sees no
  sky: its comet is `Effects::comet`). `EM_SKY_MS=<ms>` sets the sky's moment in a test.
- **Shadow map (next step, by quality):** one 2048² (High) / 4096² (Ultra) depth map from the sun,
  fitted to the visible ground; a depth-only pass with the same instance streams (still + skinned);
  PCF 3 × 3 in `mesh.frag` / `terrain.frag`. Off on Low.

## 7. Skill effects in 3D (phase C) — `effects.*`, `effects_looks.cpp`, `shaders/fx_*`
Effects are geometry in the renderer's own pass (`Renderer::effects()`, one `Effects` per renderer):
- **The opaque pass also writes each pixel's depth value** into a second colour target (R32F, multisampled like the picture and
  resolved): the effects read it (soft particles, decals). Depth MSAA cannot be resolved in SDL_gpu, so this is the way.
- **Solid effect meshes** (rock prisms, ice spikes and shards, boulders) are drawn *with* the opaque world (they hide and are
  hidden), cel faces (lit / mid / dark by the sun) with an **ink edge** (face-edge distance in uv), `fx_solid.frag`.
- **Then one blended pass** over the same picture and depth (depth tested, not written): first the **ground decals** in the order
  given, then the effects **back to front by group** — a group is one effect (or one flame, one particle); inside a group its layers
  keep the order they were given (the drawn look is painted like the 2D one: rim → orange → yellow → core). Glowing particles last.
  Alpha or additive per primitive.
- **Billboards / particles** (`FxSprite`, instanced, 64 B): facing the eye, long along a world axis (flames, sparks, rain) or flat on
  the ground; the shape is drawn by the fragment shader (glow, disc, ring, flame teardrop, star with an edge, cel puff with its
  shadow crescent, spark, fleck) — crisp at any size, **soft** where they meet the ground / a model (quality ≥ 1).
- **Ribbons / trails / beams** (`ribbon`, `band`, `bolt_line`): strips through points, width and colour per point, facing the eye
  (or lying in a given plane); patterns: flat, water streaks running along the flow, a soft glow across, dashes, a picture.
  Lightning = a jagged line in three layers (flat cyan bands in the drawn look, additive glows in the soft one), forks.
- **Ground decals** (`FxDecal`): a box over the ground (back faces: never cut by the camera, even inside it); the fragment finds
  the ground point under the pixel from the depth value and paints the **exact hitbox** (a union of the server's circles, a polygon,
  a ring) — only on ground that faces up. Looks: plain fill + edge (telegraphs, levels 0–3, hitbox outlines, sweet spots), glow,
  scorch, frost, glowing cracks, marked ground (U-603), twisting ground (U-561), lava pool, water pool, shock rings, a skill's **own
  picture** laid on its hitbox along its direction (U-639), a storm's shadow.
- **Hands** (U-632): `find_hand(model, "armR")` once per model (the arm's farthest skinned point), `hand_point(...)` every frame
  from the posed joints; `Effects::set_hands` — a projectile's first point is the nearest hand of its team, it glides to its own
  path over 250 units (as the 2D `from_hand`).
- **Real time** everywhere (`Renderer::begin`'s time): every wobble, flicker and spin moves every frame (U-665).
- **Quality** (`set_quality`, from `Renderer::set_quality`): particles 300 / 1 200 / 3 000 / 7 000, flames / rocks / spikes 50–100 %,
  soft particles from 1.

### Walking speed, autoattack looks, developer view ([U-675] [U-684] [U-685])
- **Walk cycle = distance covered.** The server counts one step cycle per 90 units for everyone (`walk_phase`). The client takes the clip's own
  stride instead: `r3d::clip_stride(model, clip)` (anim.cpp, once per model + clip, cached in `GameView::stride3d_`) follows the feet (vertices
  whose strongest joint is a foot / toe; animals: a lower leg; else the lowest vertices) through one cycle: stride = how far a foot swings
  (back to front) / the share of the cycle it spends moving back. `unit3d` plays `walk_cycles * clamp(90 / (stride x model size), 0.4, 2.5)`;
  an unknown stride (0) keeps the old rate. Checked: the procedural champions 0.7-1.2 m, animals 0.2-1.1 m.
- **Autoattack looks** (`AutoLook`, content.hpp): Fireball, BlueFlame, Spark, Powder, WaterOrb, IceShard, Steam, Thorn, Blood, RockShard, Lava,
  MetalShard, MudBall, Gust, WindBlade, Arrow, Bullet, ChiDart, Dagger. `auto_look_of(champion)`: its `auto_look` key (`.champ`
  `auto_look = Arrow`, the champion maker's "Autoattack look"), else the theme table in roster.cpp (by name), else by its sub-element. The
  server sends a champion's autoattack with `vchamp` = the champion and `vslot` = 9; the client gives `FxOwn::auto_look`, and the projectile
  leaves THAT champion's `armR` hand (`FxHand::champ`) at the strike (42 % of the attack clip). `Effects::auto_projectile` draws the core,
  trail and extras; `Effects::auto_impact` the impact (a melee attack: the swing's arc too). `em_view3d --auto-looks` shows all of them.
- **Developer view**: `Renderer::set_models_hidden(true)` (no model is drawn: units, buildings, trees, rocks, walls), no particles / glow /
  cues / windups / hits / tethers / labels / marked ground; what stays are flat hitboxes: units and buildings (team colour + white edge, the
  ground layer), blocking cells (`GameView::dev_cells`: trees, rocks, walls) and the skills' hitboxes (`FxView::dev`).

### The description table (`Effects::add(NetFx, FxView, FxOwn, NetFxPoly*)`)
The reference was the 2D code it replaced (`drawn_fx.cpp`, `realistic_fx.cpp`, `world_draw.cpp` draw_world / draw_fx_look,
`skill_objects.cpp`, `particles.cpp`; removed by D8, in git history):

| FxView | what is drawn |
|---|---|
| `dev` | flat fill of the real hitbox + a white outline (developer view) |
| level 0 | the hitbox: fill (`vfill` or by kind) + a lighter 1.5 px edge; projectiles as balls out of the hand; boulders |
| level 1 / 2 / 3 | + a hotter core (55 % circles, the heat's core colour), + a glow on the ground, + a stronger core |
| level 4 `drawn` | the drawn look (U-558, fx-spec.md): water ribbons in three blues with white streaks, rings, splashes, pools; ice spikes and shards with frost puffs; steam puffs with hooks; layered flames and lobed fireballs (blue fire, combustion, comet ×1.25); inked rock prisms with dust, pebbles and shock rings, lava cracks → lava pool, metal stripes, rolling boulders; air strokes / tornado / Gale Wall; cyan lightning with forks, charging arcs, strike flicker |
| level 4 soft | the soft look (U-556): light, foam, ripples, smoke, crystals, dust |
| every level | particles (trail + bursts), the glow under it, trails (`vtrail`), start / end flashes and marks (`vflash`, `vmark_ms`), `vglow` edge, telegraphs (edge + sweet spot), own pictures (U-639), feeds label |
| map / objects | natural sky bolts (warm white, U-562), eruption rocks (U-638), barriers, orbs, dropped things (U-614) |

### What the game calls (phase D)
Per frame between `Renderer::begin` and `end`:
1. `fx.set_hands(...)` — every champion's `hand_point` (+ team).
2. for each `net.cur.fx` (the look size U-538 applied first): `fx.add(f, view, own, poly)`; `view` from Options (`fx_skills`,
   `drawn_fx()`, `dev_mode`, `show_hitboxes_real`, `fx_glow`, particles, `comet_q_`); `own.picture` = `Renderer::fx_picture(surface)`
   of the skill's own sheet (once per sheet), frames / fps / mode from `SkillDef::vis`; `poly` for `Geo::Custom`.
3. `fx.marked(...)` for `CloudKind::Marked` clouds, `fx.storm(...)` per storm place, `fx.hit(...)` per new hit (the unit's middle,
   its size, the element colour, the hit's age), `fx.chain(...)` per tether, `fx.shield(...)` per shielded unit, `fx.comet(q)`.
4. Mix labels: `fx.label(at, text, colour, alpha, scale)`; after `end()`, `fx.screen_labels()` gives their pixels for the HUD.
5. The comet's red wash stays a 2D rectangle over the picture (`draw_comet_tint`).
6. Also the game's own: bending particles (`burst3d` / `trail3d`: dust of a knock-up, ice under a surfer, a death, a transformation),
   light columns (portals), a wall breaking, flames on burning units, the held thing's spinner, the volcano's lava streams, glow and
   smoke, the storms' clouds, the thunder of a natural strike.

`em_view3d --fx` shows all of it; `--fx-record F --minutes M` + `--fx-replay F` play a bot match's real effects (`net_fx()`).

## 8. Picking
A click / the cross makes `Camera::ray`; units are **capsules** (foot → head at their size), buildings
boxes (phase D), the ground by marching `Terrain::height` along the ray (phase D). The nearest hit wins (U-609, U-616, U-627: the
drawn body is the hitbox for picking). `em_view3d --pick unit` checks it.

## 9. Quality levels

| level | MSAA | filtering | shadows | extras |
|---|---|---|---|---|
| 0 Low | 1× | trilinear | off | half-rate far skinning (later), LOD 2 |
| 1 Medium | 2× | trilinear | off | LOD 1 |
| 2 High | 4× | 8× anisotropic | 2048² | |
| 3 Ultra | 8× | 8× anisotropic | 4096² | LOD 0 everywhere |

(MSAA falls back to what the GPU supports.)

## 10. Shaders and platforms
- GLSL in `src/render3d/shaders/` (`*.vert`, `*.frag`, shared `common.glsl`).
- `python3 tools/build_shaders.py` → **SPIR-V** words in `shaders_spv.hpp` (committed; building the
  game needs no shader compiler). Vulkan = Linux and Windows.
- **macOS** (Metal): the CI's macOS job installs `shaderc` + `spirv-cross` with Homebrew and runs
  `tools/build_shaders.py --msl` → `shaders_msl.hpp` (not committed). Bindings follow SDL's Metal order
  through `--msl-decoration-binding` (`EM_MSL` moves the joints buffer behind the uniform buffer).
- The renderer picks the format at run time: `SDL_GetGPUShaderFormats(device)` has SPIR-V → SPIR-V;
  only MSL → the MSL header if it was built in (`__has_include`); neither → `init()` fails with the reason (no 3D).

## 11. Numbers (phase A, `em_view3d`, RTX 3060, 1920 × 1080, vsync off)
150 skinned champions (13 k triangles each, 9 joints) + 5000 tree instances + 1872 rocks + 30 buildings:

| camera | MSAA 4× | MSAA 8× |
|---|---|---|
| classic | 1.89 ms (529 FPS) | 2.80 ms (357 FPS) |
| turning | 1.78 ms (561 FPS) | 2.59 ms (386 FPS) |
| behind | 1.88 ms (531 FPS) | 3.11 ms (322 FPS) |
| first person | 1.14 ms (879 FPS) | 1.49 ms (672 FPS) |
| free | 2.17 ms (461 FPS) | 2.78 ms (360 FPS) |
| worst case: all 150 champions + 2600 instances in view, 3 M triangles | 3.02 ms (332 FPS) | 4.38 ms (228 FPS) |

Target 240 FPS = 4.17 ms: met everywhere at 4×; at 8× only the worst case misses by 0.2 ms →
champion **LODs** (phase B) bring it back (13 k → ~4 k triangles at distance).

## 12. Files
| file | what |
|---|---|
| `src/render3d/math3d.*` | vectors, quaternions, matrices, reversed-depth projections, frustum |
| `src/render3d/model.hpp`, `glb.cpp` | the model data and the .glb reader |
| `src/render3d/anim.*` | animation state, render-time sampling, cross-fade, skinning matrices |
| `src/render3d/terrain.*` | the terrain mesh and the per-cell look |
| `src/render3d/camera.*` | the five cameras, rays, capsule picking |
| `src/render3d/renderer.*` | device interop, pipeline cache, uploads, the pass, sky light |
| `src/render3d/effects.*`, `effects_looks.cpp` | phase C: the effect primitives and their pass; the description table (NetFx → primitives) |
| `src/render3d/shaders/*` | GLSL + generated SPIR-V |
| `src/render3d/fx_noise.hpp` | the effects' fixed and moving random numbers |
| `src/client/world3d.cpp` | the game's side: the frame, models, units, cells, statics, picking, champion select, effects3d, the sky's moment |
| `debug/manual/view3d.cpp` | `em_view3d` (`--check`, `--lineup`) |
| `tools/art/glb_export.py` | Blender: the one exporter (atlas bake, rig from joint empties, export) |
| `tools/art/art_model_blender.py` (`glb` job) | Blender: champion armature + actions |
| `tools/art/world_models.py` (`EM_GLB=1`) | Blender: buildings, trees, rocks, map things, courier, wards as .glb |
| `tools/art/blender_models.py` (`make_models.py EM_GLB=1`) | Blender: placeholder units, companions as .glb |

---

## 13. Migration

### Phase B — every model as `.glb` (art; Blender, one job at a time through the lock)
Can run **in parallel with C** (different files). Inside B, the three lists can be split between
workers, each running its Blender jobs through the shared lock.

1. **B1 champions** — `tools/art/art_models.py EM_GLB=1` for all champions (exists; ~70 jobs).
   Improve the body: a real side/back (more than an inflated picture: a second picture or modelled
   back), hands/feet bones, more actions (run, recall, emotes, per-style casts), a LOD 1 (~4 k tris).
   Files: `tools/art/art_model_blender.py`, `art_models.py`, `glb_export.py`.
2. **B2 minions, monsters, companions** — `tools/art/make_models.py EM_GLB=1` (`blender_models.py`: one
   bone per joint empty — hip, neck, shoulders / four legs; done: the rhino-lizard and running-lizard
   companions) for every placeholder unit; the same for `mob_art.py` models. Files: those scripts.
3. **B3 still things** — `world_models.py EM_GLB=1` for every id (shops, secret shop, all turrets /
   inhibitors / nexuses of both nations, air temple, trees, rocks, icebergs; done: the volcano, swamp
   trees, portal, runes, dropped items, courier, wards, falcon), plus the missing ones: bushes as grass
   clumps, wall blocks (skills), map decor. Better trees
   (alpha-cut leaf cards: `alpha_cut` already works). Files: `world_models.py`, `world_kit.py`.
4. **B4 local Aatrox**: removed [U-711] with the League-based champions (the importer `lol_skin.py` is in the box's xDeadFiles).

### Phase C — effects in 3D (code; parallel with B)
Files: new `src/render3d/effects.*`, shaders `fx.vert` / `fx.frag`, `renderer.*` (a blended pass).
1. Ribbons, billboards / particles, effect meshes, ground decals (section 7).
2. A translation table: each `FxKind` / `SkillDef` look → 3D effect parameters (today's
   `drawn_fx.cpp`, `realistic_fx.cpp`, `skill_objects.cpp`, `particles.cpp` are the reference).
3. Effect start points from joints (U-632). Check in `em_view3d` with `EM_FX_SHOWCASE`-like scenes.

### Phase D — switch the game over (code; after A, uses B's models as they come)
Strictly in order; each step builds and plays:
1. `src/client/game_view.*`: own a `r3d::Renderer`; init it from `App` (`app.cpp`) after the renderer.
   Draw the 3D picture into PostFx's scene texture; HUD after. Behind a setting first ("3D world").
2. Units: `world_draw.cpp` `draw_units` → per unit an `AnimState` (from its net animation slot, start
   time and speed), `evaluate`, `draw_skinned`; sizes from the size rules; bush units at 75 % (U-644).
3. Buildings, shop, trees, rocks, walls, bushes → instances (`camera3d.cpp` uprights list becomes the
   instance list; `mesh3d.*` wall blocks become a `.glb` or a generated mesh).
4. Terrain: `Renderer::set_terrain(net.seen)` every changed tick; `set_light_map(fog_px_)`.
5. Cameras: `camera3d.cpp` modes → `make_camera`; the director (`director.cpp`) → `CamMode::Free`.
6. Picking: `building_hit`, unit clicks, `aim_x_` → rays (section 8).
7. Champion select / lobby (U-647, U-667): the real animated model in a small 3D view
   (a second `Renderer` frame into its own texture); no icon flash.
8. Remove the 2D world: `sprites.*` world sheets (keep sprites for UI icons only), `models/`,
   `models_hd/`, `models_lobby/` sheets, `render_views.py` sheet rendering, `make_models.pack`,
   `frame_fit.py`, the ground texture painter of the classic view, `ground_rt_`, `draw_model`,
   `mesh3d.*`; move `kUnitsPerMetre` from `client/sprites.hpp` to `core/`. **Done** (see below).

**D1–D7 done** (`src/client/world3d.cpp`; Options → Graphics "3D world", on by default; `EM_WORLD3D=0 / 1` in a test). Per frame
(`draw_world3d`): the 3D camera (classic: the flat view's own numbers, its tilt = asin(the view's squash), so the 2D drawing keeps its
ground; the turning cameras: `camera_begin`'s input) → the **ground layer** (`draw_world` as a ground pass into a target texture the
terrain shader lays on the ground, `Renderer::set_ground_overlay`) → `begin` → the **top layer** (bars, names, damage numbers and the
other 2D cues into a second texture while `draw_units` / `statics3d` give the models to the renderer) → `effects3d` (phase C) → `end` →
the 3D picture, the top layer over it, the effects' labels. Models: `models3d/<id>.glb` read the first time asked (and during the
loading bar), else a placeholder made in code (`placeholder3d`: figure, tower, crystal, block, lump, grass). Units: `unit3d` (the
animation state from `anim_key`, attacks timed to the hit, bars over the `head` joint, picking capsule, the `armR` fist for effects);
cells: `cells3d_update` (instances per 32 × 32 chunk); picking: `unit_at` = rays against the bodies (`EM_PICK_CHECK=1` checks it);
champion select: `lobby_model3d` (a second renderer in its stage mode).

**D8 done**: the setting and its switch are gone; the 3D world is the only world (the developer view too). Removed (moved to
work/elemental-moba/xDeadFiles): `sprites.*`, `mesh3d.*`, `particles.*`, `drawn_fx.cpp`, `realistic_fx.cpp`, `water.frag`, the sheet
folders `models/`, `models_hd/`, `models_lobby/`, the turning cameras' billboard / ground-texture path, `draw_model`, the terrain rows,
the classic ground painter (the minimap keeps a pixel per cell), the sheet pipeline in tools/art; `kUnitsPerMetre` is in
`core/grid.hpp`, `fx_noise.hpp` in render3d/. Still drawn in 2D by design: the ground layer (rings, the aim, clouds of mud / puddles /
smoke, ghosts, shadows and hitboxes, paths, pings, sense waves, tethers' circles) laid on the 3D ground, and over the picture the cues:
status signs, bars, names, modifiers, CC timers, emotes, damage numbers, rewards, the comet's red wash; the HUD, menus, icons, splash
art, the minimap. The champion maker shows the champion's 3D model.

**Parallel:** B1, B2, B3, B4 and C at the same time (separate files). D1–D4 can start right away with
the phase A test models and fill in as B delivers; D5–D7 after D1; D8 last, alone.

## 14. A skill's look and its hitbox: one shape script [U-726] [U-725]

**The rule.** Every effect has ONE shape script (`game/fx_script.hpp`, `struct FxScript`): its point, direction, Geo, the resolved
radius / width / length / inner / corners, its flow and seed (the wobble), its sweet spot, its flight (`left` / `total`), `q` (the
phase of its keys) and `life`. The sim fills it from the Effect (`World::script_of`), the client from the snapshot (`net::fx_script`,
`net/protocol.hpp`), and both evaluate it with the same functions: `script_shape` / `script_shape_at` (the circles), `script_poly`
(the polygon), `script_sweet` / `script_sweet_at` (the sweet spot drawn / tested), `script_pieces` (the plain shape tiled by circles),
`script_bounds` (a circle round it). Every modification of a skill (rank, item, aspect, stat, Avatar State, scepter,
shard, practice size, a version line, a multicast's cast, an empowered cast, the hitbox keys) is already in the numbers the sim
resolves, and the server sends those numbers, so the look follows them by construction; nothing on the client sizes a skill from
its SkillDef.

**The two paths (before U-726).** Hitbox: `cast_skill` (resolved numbers, the stage's sizes, the empowered cast) → the Effect →
`animate_hitbox` (keys: size %, length %, turn, forward over the life / flight / `key_loop_ms`) → `shape_of` / `fx_poly` / the sweet
test in `effect_hits`. Look: `net_fx` (the Effect's numbers) → interpolation (`game_view.cpp`) → `look_sized` (vis.size_pct) →
`Effects::add` → `look_levels` (levels 0–3) / `look_drawn` · `look_soft` · `look_plant` (level 4) / `fx_look` (glow, particles,
trail, flash, mark); the wind-ups (`skill_objects.cpp`) and the aim preview (`game_view.cpp`) from the SkillDef.

**Where the look computed on its own (found, then fixed):**

| # | Where (before) | What differed | Now |
|---|---|---|---|
| D1 | `skill_objects.cpp` windups | the cone being cast from the SkillDef's base range / width / radius and `cast_ms`: no rank, item, aspect, stat or empowered size, no stat-changed cast time | NetUnit `cast_range cast_width cast_radius cast_ms` = `World::cast_sized` (the sim's own numbers), drawn from an FxScript (`script_shape`, `script_sweet`) |
| D2 | `effects_looks.cpp` `add` / `look_levels` | the wobble on the client's clock (`now × 30`), not the server's tick | `FxView::tick` = the server's tick of the frame, `script_shape_at` |
| D3 | `look_drawn` / `look_soft` / `look_plant` | level 4 drawn on a disc `max(radius, width/2, 12)` round the point: a cone at the caster, lines / rings / arcs as discs | a shape that is no disc gets the look on each of its circles (`script_pieces`), a polygon on one disc round it, every sprite kept on the shape (`Effects::clip_pieces_` / `clip_poly_`); projectiles, waves, tornadoes and the lightning beam keep their own shape-aware looks |
| D4 | `fx_look`, `look_levels` | glow, flash, sparks, impact and mark round the point | round `script_bounds` (the whole shape); particles on each piece |
| D5 | `Effects::add` | a blast's look timed from its telegraph (its first sight), so a longer delay showed a fading blast at the hit | timed from the first armed sight (`Track::armed`) |
| D6 | `look_levels` | a growing picture (vis.mode 2) scaled on its own | `picture_script`: the named script `appears` on the look |
| D7 | `look_sized` | vis.size_pct | kept on purpose, now part of `look_script` |
| D8 | `look_levels`, `sweet_shape` | the Tip sweet spot was never drawn | `script_sweet`: the whole shape while the flight is in its last part (the flight from `life`, `net::fx_flies`) |
| D9 | `net_fx` | the twist sent as degrees / 3 | unchanged (a decoration of the ground under a field, not its hitbox) |
| D10 | `game_view.cpp` aim preview | a float copy of the stage sizing | `stage_sized` (the sim's rule); the per-kind minimum radii of the preview stay its own |
| D11 | `world_draw.cpp` | a transformation's ring | unchanged (a decoration) |

**Custom synced scripts.** By default the look IS the hitbox script. A skill may add its own LOOK script: `look.key1 … look.key6`
(+ `look.key_count`) in the same format as the hitbox keys, or a named one (`look.script = grows / shrinks / sweeps / pulses /
appears`; the hitbox: `script = …`). The look keys are laid ON TOP of the hitbox now (`look_script`: `posed` by `hit_pose` at the same
`q`), so they get the same resolved parameters and the same clock (`key_loop_ms` is shared); the hitbox never reads them. The server
sends `q` (NetFx `keyq`, 0 … 255, the old `pad5`), the client glides it between snapshots (round a loop, never back). Champion maker:
page "Change with time": "Hitbox script" / "Look script" and the quick buttons; its preview uses the same functions. Keys:
`docs/champion-file.md` §3 "Shape scripts".

**Wire.** NetFx stays 64 bytes (`pad5` → `keyq`). NetUnit + 8 bytes at its end (`cast_range`, `cast_width`, `cast_radius` int16,
`cast_ms` uint16; 0 when not casting; XOR-delta like the rest).

**The check** (a program in the work folder: every skill of every champion, built-in, own and the avatar_legends pack, five ways: as it
is, the practice size +40 %, rank 5 at level 18, Avatar State + scepter + shard, a version line of +30 % range / radius / width,
+20 % speed and cast time, +30 % duration): every tick of every effect, the sim's hitbox against the client's evaluation of the
snapshot, and the wind-up against the cone it becomes.
Result (166 champions × 5 ways: 4 965 casts, 3 926 with effects, 786 skills, 4 277 effects, 650 755 tick samples; effects that differed
at least once, before → after): the drawn hitbox's wobble clock 3 203 → 0, the level-4 look's placement 800 → 0, glow / flash /
sparks / mark 945 → 0, the Tip sweet spot 240 of 265 → 0, a blast's look timing 545 of 656 → 0, the wind-up's size 298 of 570 → 0
(10 charge-ups one tick of charge short, ≤ 1 %: the last snapshot before the key is let go), the wind-up's time 10 of 570 → 0; the
look script = the hitbox, the key phase (± 4/1000), the life and the flight on the client: 0 differences. Not covered by it: the aim
preview's own minimum radii, the twist and the transformation ring (decorations), projectiles / waves / tornadoes still drawn round
their point (size from radius / half width), the ground decals of a level-4 look on a polygon (its sprites are kept on it).

## Imported skin and clip controls

Each vertex stores four 16-bit joint indices. Joint weights still use four normalized bytes. The renderer binds the index attribute as USHORT4. An imported skin may have up to 1,024 joints. Clips can reference non-deforming bones as well as weighted bones.

Place `authored_mesh 1` in a model’s .gait.txt file to keep the supplied vertices and normals at all quality levels. A motion row such as `cast_e embedded spell3_dash` gives a missing game slot a second name for an existing animation on the same rig. Embedded rows leave already named slots intact. They cannot chain to another alias or change the timing.
