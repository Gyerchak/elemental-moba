# Avatar Legends pack, batch 3: the past Avatars and the Red Lotus (U-719)

Twelve fan champions of the Avatar series with their real names, in the pack `resourcepacks/avatar_legends/` (they play while the
pack is one of the lobby's packs: docs/making-a-pack.md 6b). Design: `research/avatar-legends-design.md` entries 25 – 36 (work
folder). Kits, aspects, pictures, models and sounds are our own; nothing was taken from the shows or from other games.

| Champion | Element (sub) | Role | Kit in one line |
|---|---|---|---|
| **Roku** | Fire, Avatar | Mage | His dragon Fang follows him and breathes fire (a companion that comes back 20 s after it falls); a fire wall, a breath steered with the mouse, Fang's dive along a line, a volcano ring nothing from outside reaches into, and the Last Stand: a 650-wide eruption. |
| **Kyoshi** | Earth, Avatar | Fighter | Every 3rd hit on one enemy cuts deep; a triple war-fan cut, an earth wall, stone armour, a throw into a wall (pin), and Split the Land: a chasm 1 500 long only mobility gets out of. |
| **Yangchen** | Air, Avatar | Support | A skill hit heals her (stand-in: the nearest ally once proc_heal_ally is in main); a voice that taunts, a still air that stops the next skill, air spouts, a line that silences and slows, and Moving the Sky: a current that carries enemies round and in. |
| **Kuruk** | Water, Avatar | Assassin | Senses and hunts the wounded, a hit speeds him; a Pai Sho gate his bolts grow through, a lotus tornado, an element taken from the ground, and the Hunt: a mark that repeats 40 % of his damage and executes under 15 %. |
| **Wan** | Fire, Avatar | Fighter | Copycat: a hit's element goes into his next skill; an element grab, three dancing-dragon jets, Mimic (his last skill again), a decoy, and the Fusion with Raava: every skill fires four versions, one per element, with two light spirits beside him. |
| **Szeto** | Fire (lava), Avatar | Mage | Camouflaged when unseen; a disguise as an ally (and camouflaged 4 s), lava spit, a magma pool, a dragon flight, and Four Volcanoes: four lava eruptions anywhere within 1 600. |
| **Unavaatu** | Water + dark, Dark Avatar (skin Unalaq) | Mage | Every 4th autoattack blocks the enemy's bending; spirit vines that root, two dark spirits, a spirit portal he steps through, a wave of dread, and the Dark Avatar: a bigger form with fear and dark spirits. |
| **Ghazan** | Earth (lava) | Mage | Autoattacks ignite, skills hit burning enemies harder; a returning lava disc, a lava wave, wall melting, a lava road he surfs, and the Eruption: 600 wide, melting walls. |
| **Ming-Hua** | Water | Assassin | Long water arms (bending: never disarmed), every 3rd lash drags; an arm grab, a slamming tentacle, a three-part octopus strike, a water dive, and the Drowning Net that pulls in and holds. |
| **P'Li** | Fire (combustion) | Marksman | Every 8 s her chi gathers (+30 %, +200 reach); a long combustion beam, a beam she curves with the mouse, a chain detonation, a backflip, and the Beam Salvo: five steered beams. |
| **Pakku** | Water (ice) | Tank | Ice armour that grows back; a drawn water whip, an ice wall, ice spikes along a line, a counter that sends projectiles back, and the Defence of the North: a ring of ice walls. |
| **Jeong Jeong** | Fire | Mage | Disciplined (+15 elemental defence); a wall of flame that stops projectiles, a fire orb that sends them back, a calm fireball, levitation, and the Great Wall of Fire: 1 400 long, nothing gets through. |

## Engine additions (core, everywhere)

- **E10 several elements at once** (`elem_all`, `elem_all_pct`): for the skill's time every bolt, wave, blast and fan I cast fires one
  version per element (its own first, then Fire → Air → Water → Earth), each that % of the damage, each with its element's effect
  (fire burns, water slows, earth +20 %, air pushes). The versions fan out like the copies of a condition row; they never "meet"
  each other (the same skill).
- **E10 element copy** (`copy_elem_ms`, a passive): an enemy skill with an element that hits me gives my next damaging skill its element
  and effect (the taken-element of `@element_grab`, kept for one cast).
- **E6 summon looks** Fang, Light Spirit, Darkened Spirit (at the end of the monster names: a wire change at the list's end); a pack's
  `models3d/fang.glb`, `light_spirit.glb`, `darkened_spirit.glb` give them a model, else the client borrows companion_dragon,
  wandering_spirit, dark_spirit. `summon_look` takes any name (`summon_look = Fang`) or index (it was held to 18 before).
- **E6 summon attacks** (`summon_elem`): the summons attack with the skill's element; `summon_reach` over 150 lets followers shoot.
- **E6 companions**: a passive with `summon`: its summons stay by me while I live; one that falls comes back after the passive's cd_ms.
- A `Pillar` with `dent` and `geo = Rect` digs a long chasm that follows its hitbox (it was a circle of the radius).
- Champion ids turn `-` into `_` like every other id (Ming-Hua → `ming_hua`).

## Stand-ins (until batch 2's engine items are in main)

- Yangchen's Air Spouts lifts only her (E5 lifting allies).
- Unavaatu's Dark Avatar is a 40 % bigger form (E7 giant forms).
- Yangchen's passive heals herself (wt-avl-b1's `proc_heal_ally` heals the nearest ally: one line when it is in main).

## How they were made

- Pictures: `python3 tools/art/avl_batch3.py pictures` (ComfyUI, FLUX.2 klein 9B: the front picture from the words, the icon and the
  splash as edits of it, an icon picture written for each skill), `tools/art/views_art.py champions` (back, side), `avl_batch3.py install`.
- Models: `EM_MODELS3D=resourcepacks/avatar_legends/models3d EM_GPU=1 python3 tools/art/art_models.py <ids>`, with each champion's
  `model.height` and `model.clips` (from the design's Animation notes: e.g. Roku's hands behind the back, Kyoshi utterly still,
  Wan restless; Szeto's four pointing swings; the Unalaq skin at `model.height.unalaq = 1.85`, the Dark Avatar 2.3 m).
- Four skills are named like a skill of the game (Dragon's Breath, Earth Wall, Ice Wall, Lava Wave): they keep the game's icon
  (`avl_batch3.KEEP_ICON`; the pack's would replace the default champions' icons while the pack is on).
- Sounds: `python3 tools/art/avl_batch3.py sounds` (synthesised, voice-less). Credits: `resourcepacks/avatar_legends/CREDITS-batch3.txt`.
