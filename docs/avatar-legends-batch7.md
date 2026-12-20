# Avatar Legends pack, batch 7: Ozai, the Fire Lord (U-770)

One more champion of the pack `resourcepacks/avatar_legends/` (it plays while the pack is one of the lobby's packs: docs/making-a-pack.md
6b). Design: `research/avatar-legends-design.md` entry 72 (work folder). Check it:
`./build/dump_content --check-champ resourcepacks/avatar_legends/champions_data/ozai.champ`.

**Who.** Fire Lord Ozai (Avatar: The Last Airbender), Sozin's grandson, Zuko's and Azula's father, Iroh's younger brother: the strongest
firebender of his time. He scarred Zuko in an Agni Kai, threw lightning from his fingers, and at Sozin's Comet named himself the Phoenix
King and flew on jets of fire until Aang beat him in the final battle. A fan rendition like the other 71: our own kit, our own pictures from
words (`tools/art/avatar_b7.py`, made like Azula's and Sozin's), our own models and voice-less sounds.

| Champion | Element (sub) | Role | Kit in one line |
|---|---|---|---|
| **Ozai** | Fire (lightning) | Mage | **Unflinching Flame**: every skill hit stokes his fire (+4 % skill damage, 6 s, 5 stacks), +12 % by day and +20 % under a comet. **Imperial Sweep**: a stream of flame 650 × 150 that turns through 120 degrees in 0.9 s. **Scarring Palm** (the Agni Kai): a point-blank fan, burns 2 s and the wound heals badly (enemies heal 40 % less for 4 s). **Dominion Blast**: a star of fire 420 across around him after 0.45 s, knocks back. **Twin Lightning**: two piercing bolts within 2.5 s. **Phoenix King's Wrath** (the final battle): a FULL Sozin's Comet for 8 s (`comet = 100`; Sozin and Azula burn at 50), +15 % size, +30 % attack, +30 % cast speed, +10 % speed, autoattacks become long fire streams. |

He has 6 aspects, one of them on the ultimate. No dash, no heal, no trap: he stands his ground (ranged 650, move speed 330, 620 health).
Skin **Phoenix King** (`phoenix_king`): his hair let down long and loose, the tall phoenix headpiece, dark red-black and gold robes, flying on
jets of fire from his feet (a look only: the kit is the same). Skill names are unique in the game and at most 24 letters. No voice
anywhere: heavy flame, lightning and a collapsing roar.

## What the engine already had (no C++ change, no wire change)

- `comet = 100` (E9, a personal comet at a % of the real comet's strength: power +100 %, sizes +50 %, cooldowns −20 %, free fuel); Sozin and Azula
  use 50. With it `sky comet` is true for him, so the passive's `sky comet : damage 20` row holds in his ultimate too.
- Passive stat stacks (`p.stat1 = skill_amp 4 6000 self x5` with `proc = 2`), sky rows (`p.if1 = sky day : damage 12`, like Tui's and Yakone's
  night rows), a self-centred `@circle_blast` with `geo = Star`, a multicast bolt (`casts = 2`), a hit stat change (`e.stat1 = heal_amp -40 4000 hit`),
  an autoattack mode that fires a line (`autos2.shape = Line`, switched on by `auto_mode = 3`).
- The pack's data (`data/avatar_legends.txt`) needs no new line.

## How he was made

- Kit: `resourcepacks/avatar_legends/champions_data/ozai.champ` (written with a `base = <built-in>` line like the others; [U-769] flattened
  since: every field is in the file and no champion is built in any more).
- Sounds: `python3 tools/art/make_sounds.py --avatar ozai` (the batch-7 row of `AVATAR_SND`, voice-less, low and heavy).
- Pictures (ComfyUI, our own rendition from words only: `tools/art/avatar_b7.py`): `python3 tools/art/hq_art.py avatar ozai,ozai__phoenix_king`
  (the front picture with the arms a little away from the body, the portrait, the splash, six skill icons; the skin's front is an edit of his own, `FROM_B7`),
  `python3 tools/art/views_art.py champions ozai,ozai__phoenix_king` (back and side views), then `python3 tools/art/hq_art.py install avatar ozai`.
- 3D models: `EM_MODELS3D=resourcepacks/avatar_legends/models3d python3 tools/art/art_models.py ozai,ozai__phoenix_king` (Blender through the
  test lock; `model.height = 1.92`, his own casting clips in `model.clips`), `models3d/ozai.glb` + `_lod`, and the skin's pair.
- The pack's index: `python3 tools/pack_index.py resourcepacks/avatar_legends` (then `--check`).

## How he was checked (scratch programs, not committed: work folder `ozai-scratch/`)

- `dump_content --check-champ ozai.champ`: parses, 6 aspects, one on the ultimate; `--check-roster avatar_legends`: 72 pack champions, 0 refused,
  talents 1336, with a problem 0; `tools/pack_index.py resourcepacks/avatar_legends` then `--check`: 0 problems; `em_view3d --check`: 173 models,
  0 problems (`ozai` 16 000 triangles and `ozai_lod` 4 000, the skin the same, 20 joints, all clips, 1.92 m).
- A practice World (`chk/ozai_kit.cpp`, level 11, three dummies): the autoattack 130 damage in 3 s; every skill hurts the dummies (Imperial Sweep 385,
  Scarring Palm 466 with a −40 % heal change on the enemies it hits, Dominion Blast 167 + a knock-back, Twin Lightning 252 in two bolts); the passive reaches
  5 stacks (+20 % skill damage) and falls after 6 s; Phoenix King's Wrath: his own comet is on (8 s), he is 15 % bigger, his autoattack
  hits all three dummies standing in a line, and Imperial Sweep deals 925 under it against 370 before.
- A 12-minute bot match with the whole pack (`EM_PACKS=avatar_legends EM_PACK_FIRST=44 sim_run 12 7`): ended normally at 1 343 ticks a second;
  Ozai reached level 11, 2 kills / 1 death, 3 327 damage to champions; champions stuck 3.4 % of their walking.
- Pictures looked at: the front, the portrait, the splash, the six skill icons, the back and side views and the skin's pictures (the first
  Phoenix King robe came out as red as the Fire Lord's own: its words were made darker and it was drawn again); a lineup of the models at
  the real size next to Sozin, Iroh, Zuko and Azula (`em_view3d --lineup`, idle and the ultimate's cast).
- The client (`./build/elemental_moba --practice-champion Ozai --autotest 4 --manual --shot ozai.bmp` with `EM_CAST` casting W, R, T, Y and
  `EM_SHOT_EVERY`): his portrait and skill icons on the HUD, the sweeping line, the star of fire, the two-cast lightning, the ultimate's
  buffs. The ultimate's first text (364 letters) ran off the screen in the skill tooltip (it does not wrap long lines): it is 262 now.
- The numbered slot from the original batch changed when the old built-in roster was retired. Use the name above. In a seven-minute match with Ozai, Clang and GCC produced identical state at all 42 checkpoints. A full client match played by hand remains unverified.
