# Avatar Legends pack, batch 4: Seven Havens and the new faces (U-719)

Twelve fan champions of the Avatar series with their real names, in the pack `resourcepacks/avatar_legends/` (they play while the
pack is one of the lobby's packs: docs/making-a-pack.md 6b). Design: `research/avatar-legends-design.md` entries 37 – 48 (work
folder). Kits, aspects and sounds are our own; nothing was taken from the shows or from other games. Check one:
`./build/dump_content --check-champ resourcepacks/avatar_legends/champions_data/<id>.champ`.

| Champion | Element (sub) | Role | Kit in one line |
|---|---|---|---|
| **Pavi** | Earth, Avatar (a child) | Support | Feels the ground near her; shelter walls (at level 11 the Root Chakra closes them into a ring), a kalimba lullaby (drowsy, then asleep), a burrow that pops out under the enemies, the copy of the last skill she saw another champion cast (60 %), and Absorb the Dome: 4 s of storing every hit, then a blast of it all. |
| **Nisha** | Fire + Earth, Avatar (a child) | Fighter | Emotion-fed: under 40 % health her skills hit 25 % harder and wider; a fire stream kick, a stone wall raise (at level 11 the Root Chakra makes it bigger and faster), a wave that freezes their feet, a whirlwind round a person, and Overflow: a red burst that throws everyone out, then she is slowed. |
| **Karthik** | Air | Tank | A spell shield every 10 s; a deflection that sends projectiles back, a guard sweep, a vacuum that silences and slows, a gust that shields and speeds his allies, and the Human Hurricane: a walking storm that throws enemies out and keeps outside attacks off his team. |
| **Jae** | Air | Support | A leader's pace (speed, tenacity; allies too where auras work); an air skimmer he can ride during a cast, a redirect that turns projectiles and slips away, a gust blast, a quiet mind for himself and those near, and Unite the Havens: shields and speed for every ally within 1 400. |
| **Agam** | Earth (sand) | Fighter | Hospitality: every skill drops a kachori that heals her or an ally; a kachori punch, a sand slide that leaves slowing sand, a hidden quicksand trap, a dust veil (blinds enemies, camouflages allies), and the Wall of the Dunes: 1 500 long. |
| **Daemin** | Water (ice) | Support | Squad Mate: an enemy's crowd control on an ally near him is washed off at once (every 10 s); a water lash steered with the mouse, ice handcuffs (root + disarm), a healing ice bridge, a redirected stream that chills, and Mass Restraint: everyone in 420 cuffed for 2 s. |
| **Zi** | Fire (lightning) | Assassin | Her skills hit lone enemies 30 % harder; fire daggers that stay on the ground and are called back (the third roots), a spinning fire kick ring, a blade at the throat (silence), and the Faceless Raid: 6 s invisible, faster, daggers back at once, bleeding hits. |
| **Geet** | Animal (a cat monkey) | Assassin | Runs on all four; rooftop leaps over walls, a claw combo, a tunnel dash through walls and trees, a grip that carries an enemy, and Outrun the Anomaly: 60 % faster through walls, unsensed. |
| **Ruhi** | Animal (a cat monkey) | Tank | Takes 10 % of the damage of the allies near her; ties herself to an ally, rides inside one, pounces with a stun, shakes it off (less damage, slows and roots gone), and Hold Fast (the design's Hold the Line): a 2 s taunt. |
| **Tagah** | Air | Assassin | His skills hit 30 % harder on an enemy his dash went through; a compressed bolt like a bullet, a current seismic sense cannot feel, volatile air (burning enemies: double and blown away), an air sphere that destroys attacks in front, and Quench the Storm: every enemy projectile, blast and zone within 700 gone. |
| **Iroh II** | Fire (lightning) | Fighter | +8 attack (allies too where auras work); jet flight that leaves fire, a lightning shot through a line, a rapid barrage of six pellets, a pilot's dash that resets the autoattack, and the Air Strike anywhere on the map. |
| **Sozin** | Fire | Mage | Every kill gives him elemental power for good; a strike on his blue dragon, the heat of a volcano drawn in (no damage reaches him for 1.2 s) and let out, a great wave of fire, a vanishing betrayal, and Sozin's Comet: his own comet for 10 s (half the comet's strength, his screen turns red). |

Every one has 6 aspects; an aspect of the ultimate only on the ultimate (one each). Three skill names were already taken by other
skills (a skill is found by its name on the wire): Daemin's water whip is *Lashing Whip*, Ruhi's ultimate *Hold Fast*, Iroh II's
flight *Fire Jet Flight*.

## Engine additions (core, everywhere: `src/game/mechanics/legends.cpp`; keys in [champion-file.md](champion-file.md) 3b2)

- **E8 chakras**: `evolved.<w|e|r>.evolve = chakra 11`: a key becomes its evolved skill at that level in every rule set (the
  evolution of skills was a League-section mechanic only). Pavi's W and Nisha's E open their Root Chakra at level 11.
- **E9 a personal comet**: `comet = 50` on a skill: for its time the caster's firebending is as under Sozin's Comet at that % of
  its strength (power, sizes, cooldowns, free fuel; `sky_boost` reads `SkyState::own_comet_pct` from `World::sky_for`), the
  condition `sky comet` passes for him, and his own screen turns red (`NetMe::own_comet`, a pad byte: a wire change, same size).
- **A mimic of what I saw** (`borrow = 4`, `borrow_pct`): the last skill another champion cast near me, at a % of its strength.
- **Absorb** (`absorb_pct`): damage stored instead of taken, let out by the skill's hits (at most 40 % of a unit's max health).
- **Quench** (`quench`): enemy projectiles, blasts still to land, zones and barriers near the point are destroyed.
- **Guard** (`guard_pct`, `guard_range`, a passive): a part of near allies' damage is taken by the guardian.
- **A passive that cleanses** (`proc = 8`): an enemy's crowd control on a near ally is washed off at once (+ `proc_heal_ally`).
- Any passive proc also puts the passive's `self_cc` on the champion (Karthik's spell shield every 10 s).
- A passive's `damage` condition rows count for every skill hit (Zi's edge on lone enemies, Tagah's after his dash).
- A passive with a ground drop drops it at every cast; a thing an ally may take (`drop_pick` 2) gives the ally its heal too.

## The pack's rules for them (data/avatar_legends.txt)

`allow.sleep` (Pavi's lullaby), `allow.attaching` (Ruhi's Tether and Rider's Seat), `allow.dispel` (Ruhi's Shake It Off, Tagah's
Quench the Storm stripping buffs), `allow.drain` (Agam's kachoris heal): section mechanics of the base game, switched on while the
pack is one of the lobby's packs. Auras stay off (like Tenzin's): Jae's and Iroh II's passives give their stats to themselves
everywhere and to the allies near them only where auras work (Dota-like setups).

## Stand-ins (what the design asks and the engine does not do)

- Pavi's walls do not let allies through (no wall that one team passes); her passive does not show enemy skills' ground shock.
- Pavi's Absorb the Dome does not cleanse the allies around her; Jae's Unite the Havens does not cleanse either.
- Nisha's Twin Link (more power when Pavi is on her team): one Avatar per team, so the two twins never play together: the aspect
  counts an ally earthbender near her instead.
- Karthik's Safe Gust shields and speeds the allies instead of pushing them 400 away (allies cannot be pushed).
- Jae's skimmer carries no passenger (E5); Geet's run drags no allies along (E5); her sprint is a flat +10 % (no speed-up after 2 s).
- Daemin's ice bridge heals the allies on it; it does not speed them.
- Sozin's comet does not double his passive's stacks.
- Iroh II's command presence is not doubled for wounded allies; Zi's Faceless Raid ends on a skill cast (the design's first 2 s).

## How they were made

- Sounds: `python3 tools/art/make_sounds.py --avatar pavi,nisha,…` (the batch-4 rows of `AVATAR_SND`: synthesised layers after the
  design's sound notes, voice-less; a new `kalimba` layer for Pavi's lullaby).
- Pictures: `python3 tools/art/hq_art.py avatar <ids>` (ComfyUI, FLUX.2 klein 9B: the front picture from the words of
  `tools/art/avatar_b4.py`, the portrait and the splash as edits of it, an icon picture written for each skill), then
  `tools/art/avl_batch3.py arms_out <ids>` (an A-pose edit of the front: Karthik, Jae, Agam, Zi, Tagah, Iroh II, Sozin; with the
  arms against wide sleeves, a tunic or a cape the model took cloth for arms) and `tools/art/views_art.py champions <ids>` (A-pose back, side);
  `hq_art.py install avatar <ids>`. Sozin's front first had a real fire on his head: it stretched his proportions (the top of his
  head was taken for his neck, his shoulder joints sat inside it): a gold crown, then (batch 5's art round) the Fire Lord's small
  gold hairpiece shaped like one flame in his topknot (a western crown with points was wrong), as an edit of each of his pictures.
- Geet and Ruhi (`model.body = quadruped`): their side picture is the reference (`art/raw/companion_side`, its front and back views
  edits of it); their portrait and splash say "an animal and not a person" (the usual "face, hair, clothes" made Geet a cat-eared
  person in a coat).
- Models: `EM_MODELS3D=resourcepacks/avatar_legends/models3d EM_GPU=1 python3 tools/art/art_models.py <ids>`: each `.champ`'s
  `model.height`, `model.body = child` (Pavi 1.30 m, Nisha 1.32 m) and `model.clips`; Geet and Ruhi (0.95 m) on the four-legged rig
  (`art_model_blender.quad_main`: idle, walk, run, attack, cast (it rears up), death). Its legs are cut where drawn legs part (under
  0.45 × the belly) and grown up into the body, two legs of a group on their own sides, a tail curled to the ground kept with the
  body (the old cut joined all legs and the tail into one slab, set left and right: eight legs).
- Fixed in batch 5's art round (`art_model_blender.py`): a light grey shadow drawn on the ground under an animal is background (it
  joined the paws and shut the gap under the belly in); a gap shut in low down of the background's own white (between two legs, a
  leg and its tail) is a hole (white fur, a shade off that white, stays); two legs drawn touching or crossing are split row by row;
  an animal's legs are painted from the side picture alone, read inside its outline where a leg faces forward or back, and the
  edge of the leg zone is grown back from inside (the white gap between legs and the black ink were stripes on the legs). Ruhi's
  thick front-right leg (her two front legs as one) and the grey-white patches on her legs are gone; Geet, Ruhi and the default
  pack's nine companions were baked again (the running lizard with new pictures: its first ran with the front legs in the air).
- Also redone then: Zi's outfit (a plain black bodysuit: now the design's charcoal tunic, quilted shoulder guards, chest wrap, dark
  red sash, dagger sheaths, hood and grey cloth mask), Ruhi's four skill icons that stood her on two legs (on all four paws now),
  Iroh II's Lightning Shot icon (it was fire: blue-white lightning now, `FX_B4["iroh_ii/lightning_shot"]`) and Sozin's Betrayal
  icon (his hairpiece).
- The front / back flip clips keep the turning body over the ground (the turn is about the feet: upside down the body went under
  the ground); Zi, Ty Lee, Suki, Mako, Opal, Ming-Hua, P'Li and Wan were baked again for it.

## How they were checked (scratch programs, not committed: work folder `avl-b4-scratch/chk/`)

- `dump_content --check-champ`: all twelve files parse (kit rules, 6 aspects each, one ultimate aspect).
- A practice World with the pack's rules on, each champion at level 11 against three dummies: the autoattack and every skill cast
  once, what it did recorded (damage, crowd control and statuses on the dummies, on the champion and on an ally, effects, movement,
  summons): every skill of the twelve did something; the chakra keys had opened at level 11.
- The engine work, each in its own small World: a chakra opens at level 11 with skill evolution off; Sozin's comet (+50 % damage,
  +25 % width, free fuel, the enemy's sky unchanged, gone after 10 s); Pavi's copy of an ally's skill flies as that skill; Pavi's
  dome stores every hit (her health unchanged) and its blast is bigger by what it stored; Tagah's quench removes the enemy zone near
  him and keeps the far one and his own; Ruhi takes 10 % of a near ally's hit and nothing from a far one; Daemin washes a stun off an
  ally and heals it, the second stun within 10 s lands; Karthik holds a spell shield after 10 s; Zi's passive row adds 30 % on a
  lone enemy only; Agam's kachori lies behind her after a cast and heals the ally who takes it; no built-in champion has a passive
  with damage rows (the new rule changes nothing for them).
- Bot sims with the pack on (`EM_PACKS=avatar_legends EM_PACK_FIRST=1 / 6 / 24 / 37 sim_run 12`): no crash, every batch-4
  champion played; damage to champions in 12 minutes 600 – 7 100 (the same span as the other pack champions); the chakras were
  used ("evolved casts 3"). Ruhi's ride had no end and a bot stayed on its ally: it lasts at most 6 s now.
