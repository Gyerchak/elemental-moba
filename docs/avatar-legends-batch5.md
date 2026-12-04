# Avatar Legends pack, batch 5: the Water Tribe chiefs, the twins, the air family and Republic City (U-719)

Twelve fan champions of the Avatar series with their real names, in the pack `resourcepacks/avatar_legends/` (they play while the
pack is one of the lobby's packs: docs/making-a-pack.md 6b). Design: `research/avatar-legends-design.md` entries 49 – 60 (work
folder). Kits, aspects and sounds are our own; nothing was taken from the shows or from other games. Check one:
`./build/dump_content --check-champ resourcepacks/avatar_legends/champions_data/<id>.champ`.

| Champion | Element (sub) | Role | Kit in one line |
|---|---|---|---|
| **Hakoda** | none (a warrior) | Tank | Faster and harder by the water; a wide club arc, a harpoon that reels an enemy in, the tribe's shield wall that stops projectiles, a war chant (speed for the allies near), and the Charge of the Tribes: attack speed and speed for every ally near, 3 s he cannot fall. |
| **Piandao** | none (a sword master) | Assassin | +20 % crit, every 4th hit on one enemy makes his next autoattack a sure crit; an execute cut (under 15 %), a three-cut sword dance, a riposte (front block, then a lunging sure crit), a mark-and-dash, and the Perfect Cut through a line (60 % true damage, executes under 25 %). |
| **June** | none (a bounty hunter) | Marksman | Whoever she hurts is shown to her team for 6 s; a chain whip that drags, a tranquilizer dart (drowsy, then asleep), a bola that roots, Nyla the shirshu for 10 s (every 4th bite paralyses), and the Bounty Contract: every enemy champion shown, then she rides in up to 5 500 away. |
| **Yakone** | Water (blood) | Mage | His skills hit 3 % harder per tenth of the moon's light (+20 % at night); a blood hold with no full moon, a dark wave that slows, a line of pain steered with the cursor, a silence nobody sees coming, and the Courtroom Takeover: every enemy champion within 700 held by its blood 2.5 s (an ally Avatar's Energy Bending breaks it). |
| **Tonraq** | Water (ice) | Tank | Under 40 % health: less damage taken, faster, three harder punches; a tide slam that throws back, an ice plate shield, a wall of ice, the chief's leap into a chilling ring, and the Frozen Stand: 6 s of ice round him (enemies chilled 50 %, allies in it take 20 % less, no crowd control on him for 4 s). |
| **Eska** | Water (ice) | Mage | Nobody makes her walk (immune to fear, panic, charm, taunt), +8 % with Desna near; Betrothal (the champion hit must walk to her and attack her), an ice prison, a fan of six needles, a jealous ring of ice walls, and the twins' Dark Water Pair-Strike (+40 % with Desna near). |
| **Desna** | Water | Support | With Eska near: +8 % skill damage and 8 % less damage taken; a ward of water on an ally, Tide Arms that pull a unit to him, a pulling current, a healing splash, and the Spirit Tide: enemies slowed, allies it passes shielded. The twins' combined ability: Tide Arms + Betrothal on one champion = *Frozen Vow* (strong). |
| **Gyatso** | Air | Support | A gift of air (a small shield) for the nearest ally every 8 s; a pushing gale, the fruit pie prank (sight lost, slowed), an air cushion that speeds an ally, a soft step through anything, and Gyatso's Sacrifice: the enemy champions near turn on him while nobody of his team near him can die for 2.5 s. |
| **Ikki** | Air | Marksman | Three tiny gusts per autoattack, faster after every skill hit; quick puffs cast like attacks, an air scooter spin that throws up, a small whirl of words, spirit eyes (wind sense, sees the invisible within 900), and the Never-Ending Story: 2.5 s of gusts all round her, nothing stuns her. |
| **Bumi II** | none, air in his ultimate | Fighter | After each dash his next cut is +40 % and slows; a wide sabre slash, a combat roll, a roar that sends enemies running, a glider dive he can use only while his air is awake, and the Harmonic Awakening: 10 s an airbender (air magic, +25 % damage, +20 % speed). |
| **Equalist Chi Blocker** | none (a chi blocker) | Assassin | No bending sense finds him; a point-and-click chi jab (no bending, slowed), a shock glove whose charge jumps to two more, an Equalist motorcycle charge, smoke bombs, and the Anti-Bending Net: no bending in it for 3 s. |
| **Huan** | Earth (metal) | Support | Enemies his skills hit lose 10 % of their defences for 3 s; an abstract metal sculpture (a zig-zag wall), a shard he steers in a curve, a metal sphere raised then pushed, metal plates on an ally (a shield, +25 % defences), and the Monument: a metal tower that shoots enemies for 25 s (3 charges). |

Every one has 6 aspects, one of them on the ultimate. Skill names are unique in the game (a skill is found by its name on the wire):
Tonraq's armour is *Southern Ice Plate* (Pakku has *Ice Armour*), Desna's whirl is *Pulling Current* (*Whirlpool* is built in),
Gyatso's shield is *Monk's Cushion* (*Wind Guard* is built in), the Equalist's smoke is *Equalist Smoke Bomb*. Piandao's Riposte
was a copy of Sokka's *Master's Test* (a front guard): it is now a counter whose next autoattack lunges as a sure crit. June's bola
is a root and the Equalist's ultimate is his only net; his kit stays apart from Noatak's (a line stun + chi block) and Ty Lee's (a
chain of jabs): a point-and-click jab, a bouncing shock, a motorcycle dash.

The melee autoattack ranges are on the U-762 scale: Hakoda 110, Piandao 120, Tonraq 90, Bumi II 100, the Equalist 85. The batch-4
melee champions had come in after the conversion with the old numbers; they are converted too (Agam 105, Geet 85, Nisha 110, Ruhi
85, Zi 90, Karthik 200).

## Engine additions (core, everywhere; keys in [champion-file.md](champion-file.md) 3b2)

- **A passive on a dash** (`proc = 9`): each dash or blink of mine procs it; any proc also empowers my next autoattacks by the
  passive's `empower_*` (Bumi II). The `.champ` parser stopped `proc` at 8, so a file could not write 9: fixed.
- **A passive that needs something near** (`needs`) procs only near it (Hakoda by the water); **a passive's `refuse` rows** stop its
  procs while they hold (Desna's damage reduction only with Eska near).
- **A passive's `reveal_ms`**: an enemy champion I hurt is shown to my team and revealed (June). **`proc_shield_ally`**: each proc
  shields the nearest ally champion (Gyatso).
- **A passive's scaling** (`scale`) counts for every skill hit, as its `damage` rows do (Yakone's moon). **A passive's *hit* stat
  changes** land on the enemy the proc hit (Huan).
- **The condition `my_form`**: a transformation, a magic stance or the Avatar State of mine is on (Bumi II's glider).
- **An area skill's ally effect**: `ally_cc` (so far only for a skill cast on an ally) now works on every skill that is not
  targeted: the allied champions it touches get it, a Field at every tick (it lasts `ally_cc_ms` after they leave), a wave or a
  blast once per pass (`World::give_ally_cc`). Tonraq's stand, Desna's tide, Gyatso's sacrifice. **Sokka's *Day of Black Sun* had
  `ally_cc = Haste` on its blast, which did nothing; his allies now run 15 % faster as its text says.**
- **A summon's every N-th hit** puts the summon skill's crowd control (`proc_every`; Nyla's bite). **An ally shield** gives its hit
  stat changes to the allies it shields (Gyatso's speed, Huan's defences).
- **A sculpted wall**: a Wall with `geo = Custom` raises its `poly` corners joined in order at the point, turned to the aim (Huan).
- **Energy Bending** of an ally Avatar also breaks a bloodbending hold (Yakone's ultimate). `ally <name>` condition rows find a pack
  champion by its name (Eska / Desna).
- E6 summon looks *Shirshu* (June's Nyla) and *Metal Monument* (Huan's Monument), at the end of the mob name list.
- A fix found on the way: a cast aimed exactly at the caster's own feet never turned to face its aim and so never went off (the
  cast hung); it is faced at once now.

## The pack's rules for them (data/avatar_legends.txt)

`allow.debuff_immunity` (Tonraq's Frozen Stand, Eska's Cold Resolve): the Dota-like section's debuff immunity, switched on while the
pack is one of the lobby's packs. Undying (Gyatso), taunt (Eska), true sight and wind sense (Ikki), unsensed (the Equalist) are core.

## Stand-ins (what the design asks and the engine does not do)

- Eska's Betrothal is a taunt (the champion walks to her and attacks her), not a charm: charm works only in League rules.
- Desna's Spirit Tide shields the allies it passes (150) instead of healing them 8 % (an area skill gives a status, not a heal).
  His autoattack does not heal an ally; the twins' damage reduction is Desna's alone (Eska has the +8 % damage only).
- Bumi II's Commander's Charge slows (30 %, 1 s) instead of knocking back 80 (an autoattack carries crowd control, not a push).
- Huan's Artist's Eye cuts the defences of what his skills hit instead of making his structures tougher (his sculpture simply has
  500 per piece); Gyatso's Sacrifice is a taunt and Undying for his team rather than a single-ally bailout (Katara's ultimate is
  already that).
- Ikki's Spirit Vision senses skills for 10 s (the wind sense time is fixed), the true sight for 6 s.
- E5 (lifting or carrying allies) was not needed by any of the twelve.

## How they were made

- Sounds: `python3 tools/art/make_sounds.py --avatar hakoda,piandao,…` (the batch-5 rows of `AVATAR_SND`: synthesised layers after
  the design's sound notes, voice-less).
- Pictures: `python3 tools/art/hq_art.py avatar <ids>` (ComfyUI, FLUX.2 klein 9B: the front picture from the words of
  `tools/art/avatar_b5.py`, the portrait and the splash as edits of it, an icon picture written for each skill; `FX_B5` gives a
  champion's skill icons one look: Hakoda's bone and sea spray, Piandao's thin sword cut, June's chain, Bumi II's sabre, the
  Equalist's blue-white sparks; `ICON_NOTE_B5` keeps the Equalist's face behind his mask in the portrait), then
  `tools/art/avl_batch3.py arms_out <ids>` (an A-pose edit of every front: the twelve were all drawn with the arms down) and
  `tools/art/views_art.py champions <ids>` (A-pose back, side); `hq_art.py install avatar <ids>`. Made again with other words:
  Gyatso's whole set (his tattoo came out a cross: the words now draw the arrow), June's splash (Nyla was a wolf: an eyeless
  mole-like beast with pink feelers now), Eska's splash and Cold Resolve icon (a face without features: calm, half-lidded eyes now),
  the Equalist's portrait (a bare face: the mask note) and Moto Charge (a modern bike: a 1920s one now), his side and back views
  (a tan suit: a colour note and another seed).
- Models: `EM_MODELS3D=resourcepacks/avatar_legends/models3d EM_GPU=1 python3 tools/art/art_models.py <ids>`: each `.champ`'s
  `model.height` (Ikki 1.30 m with `model.body = child`), `model.clips` and `model.weapon` (Piandao, Bumi II: a sword; the Equalist:
  a stick).
- Summon looks: `shirshu` (June's Nyla, 1.4 m) is the four-legged rig baked from the default pack's shirshu companion pictures
  (`art_models.PACK_LOOKS`, into the pack's models3d); `metal_monument` (Huan's Monument, about 3.4 m: three twisted steel ribbons
  on a stone plinth, a green band, a spire, floating shards) is built in Blender by `tools/art/mode_models.py metal_monument`
  (`PACK_OF`: into the pack's models3d). Without them the game borrowed a two-legged beast and the arena's earth pillar.

## How they were checked (scratch programs, not committed: work folder `avl-b5-scratch/chk/`)

- `dump_content --check-champ`: all sixty files of the pack parse (kit rules, 6 aspects each, one ultimate aspect).
- Builds: clang (the worktree's build) and GCC (`avl-b5-scratch/build-gcc`): no errors, no new warnings.
- A practice World with the pack's rules on, each champion at level 11 against three dummies: the autoattack and every skill cast
  once, what it did recorded (damage, crowd control and statuses on the dummies, on the champion and on an ally, effects, movement,
  summons): every skill of the twelve did something.
- The engine work, each in its own small World: Yakone's moon (+0 / +15 / +30 % by day at no / half / full moon, +20 % more at
  night), his ultimate holds every enemy champion near (an ally too, by an enemy Yakone) and Aang's Energy Bending frees the ally;
  Tonraq's stand (20 % less damage for him and an ally in it, gone 1.5 s after the ally left; no crowd control on him for 4 s) and
  his low-health passive (less damage, speed, 3 empowered punches); Eska is not feared or taunted but stunned, her ring of ice
  stands 3 s; Desna's passive only with Eska near, his tide shields an ally once, Eska's ultimate +48 % with him near, the twins'
  rule *Frozen Vow* meets on one champion; Sokka's eclipse hastes his ally; Gyatso's gift shield and his cushion's speed; Ikki's
  wind sense and true sight, her passive, no stun in her ultimate; Bumi II's glider refused before his awakening and flying after,
  the empowered slowing cut after his roll; Huan's zig-zag wall cells, the defence cut, the sphere's two casts, the monument look;
  June's ride (1 500 after 1.5 s) and Nyla's every-4th-bite stun.
- Bot sims with the pack on (`EM_PACKS=avatar_legends EM_PACK_FIRST=6 / 16 / 38 / 50 sim_run 12`, and a scratch pack of only the
  twelve, `EM_PACK_FIRST=0 / 2`, for Yakone, see below): no crash, every batch-5 champion played; damage to champions in 12 minutes
  750 – 7 900 (the other pack champions in the same games: 260 – 7 850).
- Art (work folder `avl-art-scratch/`): `em_view3d --check` on the pack (127 models, 0 problems; Ikki 1.30 m, the shirshu
  1.39 × 2.08 m, the monument 3.40 m) and on the default pack (409 models, 0 problems); lineups of batches 4 and 5 at their real
  sizes (front and side), close looks of every four-legged model (idle and walk, front and side): four legs each, no white or
  black streaks on them; `pack_index.py --check`: 1 081 files listed, 0 problems.

## Solved: the roster was full

The network sent champion numbers as int8, so the roster held at most 127 champions. 73 built-in + 60 of this pack = 133: when
every pack champion loaded, the last six files by name (Wan, Yakone, Yangchen, Zaheer, Zi, Zuko) did not register. Since protocol 38
(wt-roster16) champion numbers are int16 (`ChampId`, game/content.hpp) in the sim, on the wire, in replays and match history files,
and the roster holds `kMaxChampions` = 1 000. A champion that still cannot join says why: stderr (once), the lobby chat, the own
champion list, `dump_content --check-champ <file>` and `dump_content --check-roster <packs>` (the whole roster with its counts).
