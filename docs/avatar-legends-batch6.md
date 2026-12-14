# Avatar Legends pack, batch 6: spirits, beasts, the mecha and the twins (U-719)

Eleven fan champions of the Avatar series, in the pack `resourcepacks/avatar_legends/` (they play while the pack is one of the
lobby's packs: docs/making-a-pack.md 6b). Design: `research/avatar-legends-design.md` entries 61 – 71 (work folder). Kits, aspects
and sounds are our own; nothing was taken from the shows or from other games. Check one:
`./build/dump_content --check-champ resourcepacks/avatar_legends/champions_data/<id>.champ`.

| Champion | Element (sub) | Role | Kit in one line |
|---|---|---|---|
| **Appa** | Earth, as the batch list says (his paws: physical) | Tank | Out of combat every ally within 250 heals 1 % a second; a tail slap that throws back, a heavy landing over walls, Yip Yip (a 5 s flight with 2 riders), a bellow that frightens, and the Evacuation Flight: 8 s in the air with 4 riders who cast from his back. |
| **Naga** | none (a polar bear dog) | Fighter | Momentum: running straight builds +30 % speed in 3 s, full speed empowers her next bite; a snapping bite, a charge that carries enemies along, a dive under the snow, a pounce that bowls them aside, and the Frozen Stampede: 1 000 through everything with one ally on her back. |
| **Nyla** | none (a shirshu) | Assassin | Senses enemy champions under 50 % health and runs at them faster; a paralysing tongue (stun), a scent that reveals every enemy within 900, a climb over walls onto a revealed enemy, a bite +60 % on a stunned enemy, and Run Them Down (speed, true sight, double haste). |
| **Dragon** | Fire | Mage | Its scales take 50 % less fire damage; a breath of fire it steers with the cursor, a tail sweep, a burning dive over walls, the Dance of the Masters (a ring of fire), and the Sun Warrior's Judgment: a great fan of fire (allies it touches get a shield). |
| **Badgermole** | Earth | Tank | Blind, it feels every unit on the ground (+10 % to them, −25 % to flyers); a burrow under walls that throws up, a tunnel network (a portal), a cave-in, a rock hide (a shield), and Mother Mountain: enemies stumble (slowed, a little damage), allies sheltered (less damage). |
| **La** | Water | Mage | The Ocean Spirit, never shown killed. Heals by the water; a water pillar that lifts it and 2 allies, the arm of the ocean that draws every enemy in, a great tidal wave, a whirlpool, and Koizilla: 10 s a giant, its bending 40 % stronger, a wave breaking out every 2 s. |
| **Tui** | Water | Support | The Moon Spirit (Yue skin), never shown killed. At night heals itself and every ally within 500 and hits 20 % harder; a moonbeam, the tide's pull, a silver shield on an ally, a reflection for it and the allies near, and Moon's Embrace: allies inside cannot be hurt and heal. |
| **Hei Bai** | none (a forest spirit) | Tank | Out of combat near trees it heals 2 % a second; a bamboo grove (a bush that slows), a sonic blast (a shockwave), a spirit doorway to any ally on the map, the six-legged rage form, and the Rampage: two charges through walls and trees. |
| **Mecha Tank** | none (a machine) | Marksman | Armour plating (25 % less physical damage); a rocket fist that flies back, a grapple cable, electric arcs round its hull, a missile pod, and Siege Mode: rooted 6 s, +400 skill range, 20 % armour penetration, the cannon a long line shot. |
| **Wei** | Earth (metal) | Marksman | +10 % skills with Wing near; discs that ricochet once; a three-cast disc volley (each bounces twice), a disc catch (reflect), a meteorite chunk, a cable dash, and the Disc Storm: five bouncing discs in a fan. |
| **Wing** | Earth (metal) | Fighter | +10 % skills with Wei near; a boulder lifted then thrown, a Metal Clan wall 500 long, a metal plate (a shield), a hand-off dash to an ally, and the Boulder Fan: three boulders that knock up. |

Every one has 6 aspects, one of them on the ultimate. Skill names are unique in the game (a skill is found by its name on the
wire): the Dragon's dance is *Dance of the Masters* (24 letters at most), Wing's passive is *Brother's Rhythm* (Wei has *Twin
Rhythm*), Naga's pounce *Snow Pounce* stays apart from Ruhi's *Pounce* (it bowls aside and chills, no stun), Nyla's climb and bite
from Geet's (onto a revealed enemy; +60 % on a stunned one). Twin plays: La's *Tidal Wave* and Tui's *Moonbeam* make *Yin and Yang*,
Wei's *Disc Volley* and Wing's *Boulder Lift* make *Shattered Disc* (both strong).

Melee autoattack ranges are on the U-762 scale: Appa 240, Naga 215, Badgermole 215, Hei Bai 230. No voices anywhere in the batch:
roars, screams and bellows are shockwaves.

## Engine additions (core, everywhere; keys in [champion-file.md](champion-file.md) 3b2)

- **E5 passengers** (`passengers`, `passenger_range`, `passenger_cast`, SkillDef end block): casting the skill, up to N ally
  champions within the range (0 = 250) board and ride along for the skill's time (a flight, an updraft, a ride) or a dash's way.
  They move with the carrier, fly while it flies or rides water (ground skills miss them; `lifted_by = kAirAlly`), take no room on
  the ground (no unit collision), cast (1) or cast and autoattack (2) or only ride (0); a move click on the ground steps a rider
  off, never in the air; they are off at the end, when the carrier falls or teleports. `World::board_passengers`,
  `passenger_step`, `get_off` (mechanics/legends.cpp), the refusal "a passenger only rides" in `can_cast_now`. Appa (R, Y), Naga
  (Y), La (W), and **Yangchen's Air Spouts** (batch 3: her stand-in waited for E5; now up to 4 allies within 220 rise with her).
- **The condition `fighting`** (`CondIf::Fighting`, at the end of the enum): hurt or hurting something in the last 5 s (or the
  row's ms). With `refuse` on a passive: it works only out of combat (Appa, Hei Bai).
- **A passive's ally heal / shield in a radius**: with a `radius`, `proc_heal_ally` / `proc_shield_ally` go to every ally
  champion within it, not only the nearest one (Appa, Tui).
- **Momentum** (`momentum_ms`, `momentum_pct` on a passive): speed builds while the champion runs on in one direction, a sharp turn
  halves it, stopping or Break loses it; full speed is the passive's `proc = 10` (Naga's empowered bite).
- **Element resists as stats** (`StatKey::ResistWater / ResistEarth / ResistFire / ResistAir`, at the end of the enum; the names
  `resist_water` … for `learned.*`, items, stat changes): the items' resists (`after_element_resist`, at most 60 %), counted on
  the sub-elements too (fire: blue fire, lightning, combustion). The Dragon's scales.
- **`spirit_return`** (a champion key): a spirit is never shown killed. The feed says it was driven back / returns to the Spirit
  World, the banners and the death recap say so (client: announce.cpp, the English text through `tr()`), and its body sinks away in
  a glow of water instead of a death pose (world3d.cpp, world_draw.cpp). La, Tui.
- Champion maker: rows for the new keys (page "Bending"), a button for `spirit_return`; the skill tooltip names a skill's
  passengers (how many, how near, ride / cast / attack) and a passive's momentum; the passengers' default reach is one constant
  (`kPassengerReach`, content.hpp).
- **A fix found on the way: an autoattack mode's shape.** `World::auto_extras` took the shape (splash, line, chain) of the first
  autoattack mode always, so a second mode's shape never applied: Azula's ultimate (its chain-lightning mode) did not chain, nor
  did the second mode of the own champion `custom_champions/kit_storm_courier.champ`. It takes the mode in use now (`auto_def`).
  The Mecha Tank's Siege Mode line needs it.
- A rule found on the way (not changed): a **rooted** champion does not autoattack either (movement.cpp: no move, no attack step).
  So Siege Mode plants the Mecha Tank with a leash (held where it stands) instead of a root.

No wire change: `kProtocol` is untouched; the new enum values are at the ends (CondIf::Fighting, the four resist StatKeys), the
new Unit / ChampionDef / SkillDef fields are not sent (a champion's file travels as text).

## The pack's rules for them (data/avatar_legends.txt)

`allow.leash` (the Dota-like section's leash): the Mecha Tank's Siege Mode holds it where it stands while its cannon fires. The
Badgermole's tunnel uses `allow.portals` (on since batch 3); E5, momentum, the resists, `fighting` and `spirit_return` are core.

## Stand-ins (what the design asks and the engine does not do)

- Appa's "10 % less damage while riding" is a self DamageReduction on his flights (R, Y), not tied to carrying someone.
- Naga's ice road (a trail of ice behind the stampede) is a self haste of 15 % for 4 s: trail pieces would deal the full hit each
  tick. Her ultimate carries one rider (E5) instead.
- The Dragon's Judgment heals the allies it touches in the design; it gives them a shield of 150 (an area skill gives a status,
  not a heal).
- The Badgermole's Mother Mountain is a field (enemies slowed and grazed, allies take 15 % less), not a raised mountain: a raised
  pillar never rises under allies.
- La's Water Pillar is an Updraft with passengers (WaterSpout needs water under the caster). Koizilla has no "no healing after".
- Tui's Moon's Embrace does not cleanse; the full moon's silence is not there.
- The Mecha Tank's "+25 % lightning damage taken": not done. Resists stop at 0, and a Metal sub would make it a metalbender (immune
  to metal shackles — the metalbenders of the series tear mechas apart). Siege Mode's charged lance (hold to charge 750 → 1 450)
  is its second autoattack mode: a line shot 750 long, 400 farther, 60 % harder, a little slower, for the 6 s (no charging).
- Hei Bai's Rampage goes through walls and trees (a dash over them) instead of breaking the walls on its way.
- Wei's and Wing's passives: the "+1 ricochet" (Wei) and "stones fly 15 % farther" (Wing) near the twin are not there (a passive's
  condition rows change damage only); the +10 % is.
- Appa has no model of ours: the fan-made Appa (`models3d/appa.glb`, see CREDITS.txt) is his model; our pipeline made his
  pictures only (`tools/art/avatar_b6.py NO_MODEL_B6`).
- Yue's face was lavender-blue in the front picture (a ghost's face on the model), her hair pink-brown and her gown mint green in the
  side picture: `tools/art/yue_tint.py` makes the three pictures one colour (a pale warm skin on the face and the hands, silver hair,
  the front's pale blue gown; the old pictures kept in `art/raw/old/`), then `art_models.py tui__yue` baked the model and its far model again.
- The Mecha Tank's rigid-parts rig was mended (avl-polish): its right arm's bones lay along the cannon barrel on its shoulder plate
  (the arm's hand is looked for well under the shoulder now, `skeleton(machine=True)`), the part edges keep a narrow soft band at each
  joint (`rigid_weights`, no wedge of stretched triangles at a bent knee), and what the side picture cannot see (the far leg, an arm
  beside the hull) takes the side picture all the same (`paint(see_through=True)`; it was the front picture stretched sideways: black
  and white streaks as soon as a leg walked).
- Hei Bai's rage monster has six legs (avl-polish: FLUX drew four every time, so its side picture is made by hand from the four-legged one,
  `tools/art/six_legs.py`; the champion file's `model.form_legs = 6` makes `art_model_blender.quad_look` build a middle pair of legs on the
  bones `mid_upper_R/L`, `mid_lower_R/L`, stepping with the other side's front leg).

## How they were made

- Sounds: `python3 tools/art/make_sounds.py --avatar appa,naga,nyla,dragon,badgermole,la,tui,hei_bai,mecha_tank,wei,wing` (the
  batch-6 rows of `AVATAR_SND`, after the design's sound tags, voice-less). A row's `"death"` entry replaces the fall-and-thud
  death sound: La and Tui fade out with a singing bowl and water.
- Each `.champ` carries its model keys (`model.height`, `model.body`, `model.rig`, `model.legs`, `model.extras`, `model.accent`,
  `model.clips` for the twins; the art worker added `model.rig = serpent / koi / rigid`, `model.length`, `model.hover`).
- Pictures (ComfyUI, our own fan rendition from words only: `tools/art/avatar_b6.py`):
  `python3 tools/art/hq_art.py avatar appa,naga,nyla,dragon,badgermole,la,tui,tui__yue,hei_bai,mecha_tank,wei,wing`, then
  `python3 tools/art/avl_batch3.py arms_out wei,wing,tui__yue` (the A-pose fronts), `python3 tools/art/views_art.py champions
  <id>` (back / side views) and `python3 tools/art/hq_art.py install avatar <ids>` (portrait 256, splash 640 × 936, skill icons).
  The animals (Appa, Naga, Nyla, the Badgermole, Hei Bai) have a SIDE picture as their reference (+ front / back views); Hei Bai's
  rage form an edit of it (`FORM_B6`); the Dragon, La and Tui a side picture lying level (`SIDE_B6`); the Mecha Tank, the twins and
  Tui's Yue skin a front picture. Nyla's pictures are the shirshu companion's (one animal, `FROM_B6`); Wing's front is an edit of
  Wei's (one face and build; Wei: a round necklace and a round buckle; Wing: a pointed necklace and a hexagonal buckle; the
  arm bands of the design came out as dark bracers on both arms of both). `hq_art.py edit <key>` edits a picture once more
  (`EDIT_B6`: the shirshu's eye, Nyla's eyelids, the eye of June's Nyla).
- 3D models (`EM_MODELS3D=resourcepacks/avatar_legends/models3d python3 tools/art/art_models.py <ids>`, Blender through the lock):
  Naga, Nyla (1.5 m) and the Badgermole on the four-legged rig; Hei Bai two looks in one model (the panda's clips and the
  monster's as `form_<clip>`; `src/client/world3d.cpp clip_for` falls back within the form when a model has `form_idle`); the
  Dragon on the new serpent rig (a spine chain, two wings, hovering 0.35 m: `art_model_blender.long_main`), La and Tui on the koi
  rig (they swim in the air; never shown killed: spirit_return); the Mecha Tank on the rigid-parts rig (each part on one bone, a
  stomping walk); Wei, Wing and Yue (`tui__yue.glb`, `tui__yue_lod.glb`) on the two-legged rig.
- Fixes in the same work: the default pack's sky bison (its horizontal seam: `column_depth`), the companion dragon's raised tail
  (black and white stripes from the front / back: each picture paints only what it sees), the shirshu companion and June's
  Nyla (eyeless, a star-nosed mole's soft pink feelers; the old shirshu had red eyes and June's splash a boar), the models that
  `normals_make_consistent` turned inside out (`outward`). The skins' own far models (`<id>__<skin>_lod.glb`): the classic skins'
  are their old far models; the fan-made skins' from `python3 tools/art/skin_lod.py <id__skin>`.

## How they were checked (scratch programs, not committed: work folder `avl-b6-scratch/chk/`)

- The art: `em_view3d --check` of both packs (0 problems: one picture each, the origin, the rest pose, idle and walk loop);
  lineups at the real sizes, front and side, of the twelve models (Appa the fan model) and of each new rig in its clips (the koi
  and the Dragon in idle, walk, attack, death; Hei Bai in idle and the form clips; the Mecha Tank's attacks); grey renders of the
  animals (no seam left on the sky bison) and of the companion dragon from the front and the back; the skins next to their far
  models.

- `dump_content --check-champ`: all eleven files (and Yangchen's) parse (kit rules, 6 aspects each, one ultimate aspect); skill
  names unique (the list of names used twice in the game did not grow), at most 24 letters.
- Builds: clang (the worktree's build) and GCC (`build-gcc`): no errors, no new warnings.
- A practice World with the pack's rules on, each champion at level 11 against three dummies: the autoattack and every skill cast
  once, what it did recorded (damage, crowd control and statuses on the dummies, on the champion and on an ally, effects, movement,
  riders): every skill of the eleven did something. It found the default attack scaling on the mages' fields and dash (La's whirl
  hit 2.5 times its numbers), the Cave-In that hit every tick, and the Siege Mode that rooted its own cannon: all fixed.
- The engine work, each in its own small World (40 checks, all ok): Appa's Yip Yip (the ally within 250 boards, the one at 700
  not; both fly, the rider moves with him, cannot cast, a move click in the air does not step off, everyone down after 5 s), his
  Evacuation Flight (both allies within 400 board, cast from his back, do not autoattack, are off when he falls), his warm fur
  (the allies within 250 heal out of combat, the one at 400 not; nobody within 5 s of a hit, then again); Naga's momentum (+28 %
  speed after 3 s of a straight run, the empowered bite at full speed) and her stampede's one rider (casts, off where she stops);
  the Dragon's scales (fire, combustion and blue fire half of what water deals); La's fall (the feed: "… drives La back to the
  Spirit World") and her pillar's two riders (up, cast and attack, down after 6 s); Yangchen's Air Spouts (both allies within 220
  rise with her, down after 3 s); Hei Bai's doorway (after 3.5 s beside the far ally); the Mecha Tank's plating (a physical hit
  25 % smaller) and Siege Mode (held in place, the line shot 750 away hits the foe behind it too, back to normal after 6 s).
- Bot sims, 12 minutes each, one at a time through the shared lock: a scratch pack of only the eleven twice (10 of them a match;
  Wing in the second) and the whole pack twice (`EM_PACK_FIRST` 2 and 33: Appa, the Badgermole, the Dragon; La, the Mecha Tank,
  Naga, Nyla). All four ended normally (1 278 - 1 339 ticks a second; 6 - 14 deaths a match; champions stuck 2.5 - 3.3 % of their
  walking, as before). Every batch-6 champion played (level 6 - 11) and hurt enemy champions (964 - 8 206 damage; the Mecha Tank
  2 951 - 7 319, La 4 585 - 7 072); Tui healed 198 and 759. Appa's Warm Fur does not show in the sims' `healed` column: it counts
  the heals of skills, not of passives (as before; the World check above saw it heal).

## Open: the roster is full

The network sends champion numbers as int8, so the roster holds at most 127 champions (`kMaxChampions`). 73 built-in + 71 of this
pack = 144: when every pack champion loads, the last 17 files by name (Szeto … Zuko, with Tui, Wei and Wing of this batch, and Toph,
Zuko, Yangchen) do not register. It needs a decision outside this batch: wider champion numbers on the wire (a protocol change), or
a lobby that loads only the pack champions it picked.
- La's portrait was a frontal catfish with a spike on its head (its dorsal fin seen end on): `avatar_b6.ICON_WORDS_B6` gives it words of its
  own (a koi in three-quarter profile, a round pale eye, swirl markings, whiskers) and `ICON_SEED_B6` the seed (16 of six tried).
