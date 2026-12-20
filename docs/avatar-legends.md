# The Avatar Legends pack (U-719)

Fan champions of the Avatar series with their **real names**, carried by the resource pack `resourcepacks/avatar_legends/`
(how packs carry champions: [making-a-pack.md](making-a-pack.md) section 6b). Put `avatar_legends` in the lobby's packs (step 3):
the champions come with it and leave with it; with the pack off the game is exactly as without it. The design of all 72 (Ozai, batch 7, is the newest):
`research/avatar-legends-design.md` (work folder). The kits follow the user's method: the most iconic abilities are the skills,
the most common attacks the basic attack, the biggest feats the ultimate.

## Finding a champion

Open **Collection → Champions** and type a name, title or ability. For example, search for **Ozai**, **Fire Lord**, **Phoenix King** or **Twin Lightning**. The skin button beside Favourite cycles through the installed looks and remembers your choice. **Test in practice** opens a private lobby with that champion selected. You still choose your loadout and decide when to start.

From the game directory, run `./build/elemental_moba --practice-champion Ozai`. Use the champion's actual name in this command. Names with spaces need quotes. The client looks up the name after the server supplies the roster, so extra custom champions can change the order safely. The lobby's active packs, bans and mode restrictions still apply.

Check one: `./build/dump_content --check-champ resourcepacks/avatar_legends/champions_data/<id>.champ`.

## Batch 1

| Champion | Element | Role | In one line |
|---|---|---|---|
| **Aang** | Air (all four, an Avatar) | Mage | Elemental Cycle; rides an Air Scooter, Octopus Form rings of water, a Rising Earth Wave, Energybending (an ultimate-level T: 8 s without bending), the Avatar State. |
| **Korra** | Water (all four, an Avatar) | Fighter | Pro-bending Combo style grades; Tidal Surf, Earthen Heel knock-up, a burning Fire Roundhouse, the Four-Element Finale at full style, the Spirit Giant. |
| **Toph Beifong** | Earth (metal, sand) | Fighter | Seismic Sight; Earth Armour Gauntlets turn her autoattacks into punches, Rumble Pillars, a Metalbending Peel that pins to walls, a blinding Sand Slip, the three-ring Beifong Quake. |
| **Zuko** | Fire (dao swords) | Fighter | Scar's Resolve (grit); the Blue Spirit Dance (three cuts), a Fire Kick Stream, Redirection of lightning, Resolve Burst, the Agni Kai ring. |
| **Katara** | Water (healing, ice, blood) | Support | Hope heals the nearest ally on every 3rd skill hit; Healing Water, the Tidal Surge wave, Ice Shackles, full-moon Bloodbending, Spirit Oasis Water (allies cannot die). |
| **Azula** | Fire (blue fire, lightning) | Mage | Perfection (vitals, true damage); a Blue Flame Fan, a Jet Step over walls, Terror (panic), a charged Lightning bolt, the Comet Crown (chained autoattacks). |
| **Iroh** | Fire (lightning) | Support | Wanderer's Mercy; a healing Tea Brew zone, Breath of Fire, Heat Draw (eats a skill, shields), Lightning Generation, the Dragon of the West's wall of fire. |
| **Sokka** | Non-bender | Marksman | The Plan (every 3rd hit); a returning Boomerang, the Space Sword (part true damage, cuts walls), a War Club Slam into walls, Master's Test guard, the Day of Black Sun (no firebending around him). |
| **Suki** | Non-bender | Fighter | Warrior's Discipline (attack speed); three Fan Flurry cuts, a Judo Throw, Fan Guard reflection, an Acrobat Dash, Kyoshi Warriors Form Up (two copies). |
| **Bumi** | Earth | Mage | Mad Genius (multicast); a Mad Boulder of rolled damage, Burrow, the Stone Slide Chute, a Rock Puzzle cage, the Boulder Storm anywhere on the map. |
| **Ty Lee** | Non-bender | Assassin | Cartwheel (20 % evasion, every 4th jab blocks bending); the Chi Chain (arms, legs, torso, head: disarm, root, silence, stun), Handspring, Pirouette, Circus Dodge, Betrayal at Boiling Rock. |
| **Mai** | Non-bender | Marksman | Knife Pouch (6 knives, then stabs); a Shuriken Fan, a Sleeve Pin to walls, Sleeve Darts, Boredom, the Knife Storm. |

Every one has 6 aspects; an aspect of the ultimate only on the ultimate (one each).

## Engine additions made for them

- **Packs carry champions** (`champions_data/*.champ`, the server sends them; `pack_champion_files`, `Server::pack_champions`).
- **Per-stage crowd control** in a multicast: `stage1.cc / cc_ms` (Ty Lee's Chi Chain; design item E4).
- **A passive proc that heals the nearest ally**: `proc_heal_ally` (Katara's Hope).
- **An ally zone heals**: a Field with `ally = 1` heals the ally champions in it every tick and hurts nobody (Iroh's Tea Brew).
- The pack's `data/avatar_legends.txt` switches on the section mechanics the kits use (style, grit, seeking, bailout, multicast,
  random rolls, autoattack evasion) while the pack is on.
- The art pipeline: `hq_art.py avatar` / `install avatar`, `make_sounds.py --avatar` (voice-less), the `.champ` keys
  `model.height`, `model.body = child`, `model.clips` read by `art_models.py` (a child's proportions; poses and idles of
  `art_model_blender.py` POSES / `idle_pose`).

## Checking the models

- `./build/em_view3d --check --pack resourcepacks/avatar_legends` (every model: triangles, joints, clips, size, problems).
- A close look from the front, each at its real size: `em_view3d --pack <a pack with the default world models and these models>
  --lineup --only aang,azula --real --per-row 4 --anim idle,cast_y --pose 0.5 --turn 0,90 --cam 4 --eye 8192,95,8600 --pitch 0.06
  --units 0 --trees 0 --frames 40 --shot x.png` (`--eye` / `--pitch` place the free camera; a run through the test lock).
- The model pipeline keeps white hair, beards and robe hems (the cutout counts a cell as background only when all its pixels are),
  and the idle `behind_back` puts the hands behind the waist on any drawn arm angle (`hanging()` takes the drawn angle out first).
- A front picture with an arm against the body gives an arm that hardly moves: `avl_batch3.py arms_out <ids>` edits it into an
  A-pose (the old picture stays in `art/raw/champion_hands/`), then its back / side views are made again (`views_art.py` gives such a
  champion an A-pose back view). Arms drawn wider than 25 degrees move in every clip as if drawn at 15 (`narrowed()`), so an A-pose
  model walks and casts like the others. Batch 1's Korra, Katara and batch 2's Mako, Kuvira were made so; Opal's front picture
  has her wingsuit folded like a cape (spread wings were taken for arms).

## Adopting a fan model

A free fan-made model (a licence that allows it: CC-BY, CC-BY-NC, CC0; never a game rip) becomes a game model on OUR skeleton,
playing OUR clips (`model.clips`, the casting style), with `tools/art/adopt_fan_model.py` (Blender; the pack's credits:
`CREDITS.txt`, "FAN-MADE 3D MODELS IN USE"):

```
python3 tools/art/adopt_fan_model.py <model .glb / .gltf / .fbx / .obj> <id>[__<skin>] [--keep-as <skin>] [--pictures]
```

1. Put the download in `art/fan_models/<name>/` with a `credits.txt` (title, author, licence and its link, the page). Nothing in it
   is ever run: only Blender's importers read it.
2. `<id>` = the champion: the model goes to `models3d/<id>.glb` and `<id>_lod.glb`. `--keep-as classic` keeps the model there now as
   the skin "classic" (`<id>__classic.glb`, the base pictures copied to `champions/<id>/skins/classic/`). `<id>__<skin>` makes a
   skin instead (`--pictures`: its `icon.png` and `splash.png` rendered from the model; other players see a skin by its splash).
3. What it does: imports and cleans the file (helper meshes, lights, its own animations dropped), stands it up at the champion's
   `model.height` facing the front, thins it to 16k triangles (animals 9k), one texture atlas (a file with one picture keeps it; else
   each material's colour is baked), then the rig: a Mixamo, Rigify or Advanced Skeleton rig's weights are summed onto our bones;
   a file without a rig gets the skeleton found in its T- or A-pose. The arms are turned down to 13 degrees (our clips' rest), a
   robe or long skirt hangs from the hips, wide sleeves follow the arms. Animals (`model.body = quadruped`): our four-legged
   skeleton found from the feet on the ground (six legs: a middle pair). Its log (`<work>/fan/<id>/adopt.log`): the rig found, a
   robe, the arms turned, the props.
4. Per model settings: `FIT` in the script — `paint` (material name → colour: a file whose materials are all white), `turn`,
   `height`, `robe`, `arm_down` (wide sleeves rest wider), `props` (another fan model on a bone: a glider in the hand, a sword on
   the back, a crown on the head; its colours in a strip under the atlas), `rig`: `spirit` (a flat spirit like Vaatu: our bones laid
   on it, leaned back, hovering), `vehicle` (four wheels that roll), `ours` (a model of our pipeline gets props, its clips kept),
   `fly` (an animal that flies: a `flying` clip and take-off clips for those casts).
5. Check it: `./build/em_view3d --check`, then look at it: close views of idle, walk and a cast next to ours (the lineup above). The
   fan model becomes the default only when it is a full body, recognisable, its colours right and the clips look right; else it
   ships as a skin and ours stays.
6. Credit it in the pack's `CREDITS.txt` (title, author, licence and link, the page, the changes) and say a share-alike or
   non-commercial licence there.

Known gaps: the game has no `flying` animation key yet (a flying unit plays walk / idle: Appa's `flying` clip waits for it); the far
model of every skin is the champion's own `_lod.glb` (a "classic" skin far away looks like the fan model).

## Stand-ins (what the engine does not have yet)

- Aang's Energybending: an 8 s (+4 s per rank) chi block, not a match-long loss of bending (design E2).
- Katara's Bloodbending: the existing full-moon Bloodbound control (moves the target only; E3).
- Azula's Comet Crown: a form with chained autoattacks and her own comet at half strength (`y.comet = 50`, E9, like Sozin's; her screen turns red); her lightning can still be redirected.
- Zuko's Agni Kai: a ring of fire walls around him and +20 % damage for him, not a real 1-vs-1 lock (E11).
- Korra's Spirit Giant: a form 80 % bigger (model and hitbox); a real giant two or three times as big, with the camera, is E7.
- Katara's Spirit Oasis Water: a shield + "cannot die" (bailout) for the allies around her, not a 40 % heal.
- Ty Lee's Betrayal at Boiling Rock: Subdue 3 s and an 80 % slow for 1 s (a skill has one crowd control), not a stun.
- Mai's knives: the autoattack's ammo (6 throws, then 2 stabs), not charges shared with the skills.
- Sokka's passive: every 3rd hit on one enemy (the design's "out of combat" vision share is not in the engine).

## Batch 7

[avatar-legends-batch7.md](avatar-legends-batch7.md): **Ozai**, the Fire Lord (Fire, Mage), Zuko's and Azula's father. Unflinching
Flame (his fire grows with every skill hit, stronger by day and under a comet), Imperial Sweep, Scarring Palm (the Agni Kai palm: the
wound heals badly), Dominion Blast (a star of fire around him), Twin Lightning, and Phoenix King's Wrath: the final battle under a full
Sozin's Comet (`comet = 100`). Skin: the Phoenix King (flying on jets of fire).
