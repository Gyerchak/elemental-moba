# Own champions: the twelve of U-709

Twelve **original** own champions (`custom_champions/<id>.champ`), made after U-699 / U-708 / U-709 were decided: the old 3v3
mode's line-up was used only as a spread of **roles and mechanics**. Every name, look, picture, model and sound is our own
(made by our pipeline: `tools/art/hq_art.py own`, `tools/art/views_art.py`, `tools/art/art_models.py`, `tools/art/make_sounds.py --champions`).
Every kit uses only the **core** systems (core skill kinds, conditions, templates, statuses): no League / Dota / Smite section
mechanic (no summoner spells, no attributes, no evolutions or map pickups, no Dota dispel, no League-only statuses).

Enable them in Menu → *Own champions*. Check one: `./build/dump_content --check-champ custom_champions/<id>.champ`.

| Champion | Element (sub) | Nation | Role | Kit in one line |
|---|---|---|---|---|
| **Cinder Ronin** | Fire | Fire Nation | Fighter | Revives where he fell (every 4 min); a burning fan, an ash dash, a stacking bleed that cuts deeper when he is hurt, a parry, a vow form that knocks up around him. |
| **Bedrock Abbot** | Earth (earth armour) | Earth Kingdom | Tank | A healing rock-fall autoattack every 10 s; a knock-up slam, a stunning charge, a stone shield that stops projectiles, orbiting stones, a 2 s taunt aura. |
| **Stormtusk Brawler** | Fire (lightning) | Fire Nation (storm islands) | Fighter | Attack speed stacks on hits; a stunning rush, a maul that hits harder on the third blow, a static shield, a roar that scares, a leap-slam that stuns. |
| **Squall Corsair** | Water (ice) | Northern Water Tribe | Marksman | Autoattacks are a 3-shard hail spray (3 hits root the feet); a shoving brine fan, a slide, a blinding sea fog, a rooting ice shot, a knock-back slug that splits. |
| **Frost Chanter** | Water | Northern Water Tribe | Support | Every 3rd skill hit freezes; a healing stream, a chilling lance, frost ground, an ally water shield, a big heal of all allies around. |
| **Fen Ferrier** | Water | the swamp folk | Support | A lantern shield every 12 s; a pulling boat hook, a paper lantern that lights the land, a knock-back pole sweep, a mist the enemies cannot shoot into, a ring of lanterns that pulls enemies in. |
| **Copper Coilwright** | Fire (lightning) | Fire Nation (foundry towns) | Mage | Every 3rd hit stuns; a shooting arc coil, a piercing lightning line, a slowing static net, a cable that snaps the enemy back, a beam steered with the mouse. |
| **Sulphur Runner** | none (non-bender) | Earth Kingdom (sulphur mines) | Fighter | A tonic shield at low health; a sulphur trail, a smoke pot that throws enemies out and half-blinds them, a tar spill (no dashes), a sprint, a huge blinding cloud. |
| **Elder Bamboo** | Water (wood) | the spirits of the bamboo groves | Tank | A healing sap autoattack every 12 s; a root lash, hidden bamboo saplings, a thicket to hide in, a knock-back trunk sweep, a wide rooting wave of roots. |
| **Dawnmirror Elder** | Fire | the sun warriors | Support | A blinding mirror glint every 8 s; a stunning shield bash, a blinding glare (stronger at noon), a rooting stride, an ally shield, a stunning sunfire column. |
| **Moonblade Raider** | Water (ice) | Northern Water Tribe | Assassin | Every 3rd hit slows; a crescent that marks and a dive to the mark, a tide that drags enemies in, a shield, a moon wave and a night plunge (both stronger under the moon). |
| **Tempest Exile** | Air | Air Nomads (an exile) | Fighter | Every 4th autoattack knocks up; a knock-back kick, a squall rush that carries enemies, a stance, a frenzy, a rolling tornado. |

## Design notes (the looks)

Each look comes from one of our nations or spirits, not from the champion that suggested its role. The check under each: would a
League player recognise it as a specific League champion? (Honest answer; if yes, it was redesigned before any picture was made.)

1. **Cinder Ronin.** A lean, grey-templed Fire Nation deserter with short cropped hair and a scorched red scarf, in patched black and
   crimson lamellar armour, carrying one heavy single-edged dao with a notched blade. Thin cracks of ember light glow along the scars on
   his forearms and neck. *Check:* the blade bruiser of that line-up is a giant winged demon with a living greatsword; the wind
   swordsmen have long hair or a mask. This is an ordinary-sized human soldier with a short sword, no wings, no mask, fire not wind: not
   recognisable.
2. **Bedrock Abbot.** A huge, gentle, bald monk with a long braided grey beard, in moss-green and tan monastery robes, whose shoulders,
   forearms and shins are covered with slabs of bent rock held by bronze rings. He carries no weapon; a loose ring of fist-sized stones
   floats round his waist. *Check:* the stone taunter there is a winged gargoyle statue, the other stone tank a living rock elemental.
   This is a bearded human in robes wearing rock armour: not recognisable.
3. **Stormtusk Brawler.** A hulking bare-armed pit-fighter from the Fire Nation's storm islands, in a red and black sash and a studded
   leather kilt, wearing the bleached tusked skull of a storm boar as a mask over his whole head. Blue-white
   lightning crawls between the iron knuckle-claws on both fists. *Check:* the storm brawler there is a giant thunder bear; the spirit
   brawler wears animal pelts with long wild hair. A human with a boar-skull mask, Fire Nation colours and claws: not recognisable.
4. **Squall Corsair.** A broad-shouldered Water Tribe deck-raider woman with dark braids under a knitted cap, in a dark blue sealskin coat
   with white fur trim and a rope sash. A gourd of seawater hangs on her hip, and her whalebone bracers frost over as she blasts hail
   from her open palms. *Check:* the scatter-shot marksman there is a cigar-smoking man with a shotgun; the ice archer has a bow. A
   waterbending sailor with no gun and no bow: not recognisable.
5. **Frost Chanter.** A tall, serene young man with long black hair tied back by whalebone clasps, in layered white and pale blue robes
   with a high fur collar. Water circles him in slow rings that turn to snowflakes while he sings. *Check:* the healers there are a
   horned celestial with a staff and a mermaid. A human man singing in northern robes: not recognisable.
6. **Fen Ferrier.** A tall, weathered swamp ferrywoman in a wide woven reed hat and layered moss-green waxed cloth, with mud-stained
   wraps on her legs. She carries a long bamboo pole with a bronze boat-hook at its top, and a round paper lantern of warm golden spirit
   light hangs at her belt. *Check:* the hook-and-lantern warden there is a skeletal green ghost with a chain sickle and a green soul
   lantern. A living woman with a reed hat, a wooden pole and a warm paper lantern, no chains, no skull: not recognisable.
7. **Copper Coilwright.** A short, stocky Fire Nation foundry engineer woman with soot on her cheeks, tinted round goggles pushed up on
   her forehead and a crimson work apron over brass-buckled leathers. She carries a backpack of wound copper coils and a long insulated
   copper rod that crackles with her own lightning. *Check:* the lightning engineer there is a hooded cyborg with a mechanical arm. A
   human woman in an apron with goggles and a copper rod: not recognisable.
8. **Sulphur Runner.** A long-legged, wiry Earth Kingdom courier in a sweat-stained ochre tunic and wrapped trousers, with a
   soot-blackened cloth over his nose and mouth and yellow-stained goggles. Across his shoulders he carries a bamboo yoke with two
   smouldering clay pots that trail yellow-green sulphur smoke. *Check:* the chemical runner there is a bald mad chemist with a chemical
   tank on his back. A courier with a yoke of clay pots and a face cloth: not recognisable.
9. **Elder Bamboo.** A towering forest spirit woven from living green bamboo stalks and pale bark, with branching stag antlers and a calm
   carved wooden deer mask for a face with glowing amber eyes. Leaves sprout from its shoulders and fireflies drift in the hollow of its
   chest. *Check:* the tree tank there is a dark twisted treant with one glowing eye; the friendly tree-man has a beard. Bamboo, antlers
   and a wooden deer mask (not a fawn girl, not a tree with a face): not recognisable.
10. **Dawnmirror Elder.** A barrel-chested old sun-warrior priest with a white beard and sun-darkened skin, in white and saffron wraps
    with gold armbands and a tall headdress of golden feather rays. He carries a round bronze mirror-shield polished to throw sunlight,
    and a short bronze mace. *Check:* the sun-shield support there is a young red-haired woman in golden plate with a sword. An old
    bearded priest in wraps with a mirror and a mace: not recognisable.
11. **Moonblade Raider.** A lithe, dark-skinned young Water Tribe man with short cropped hair beaded with silver, in a midnight blue
    quilted coat embroidered with silver crescents and a white fur collar. He fights with two short crescent blades of moon-silvered ice
    that glow faintly white. *Check:* the moon-blade diver there is a pale white-haired woman with one big crescent blade. A man with
    two short ice crescents in Water Tribe clothes: not recognisable.
12. **Tempest Exile.** A tall, raw-boned Air Nomad exile woman with long wild grey-streaked hair she let grow after leaving the temple
    and a faded blue arrow tattoo on her forehead, in torn saffron and maroon robes bound with rope, barefoot and bare-fisted. A long
    saffron scarf and a constant whirl of dust and wind lash around her. *Check:* the gale fighters there are a blindfolded bald monk
    and a wild man in spirit pelts. A woman monk with long hair and a scarf: not recognisable.

## How they were made and checked

- **Pictures:** `python3 tools/art/hq_art.py own` (ComfyUI, FLUX.2 klein 9B): the front picture from the look above, then the icon and
  the splash as edits of that front picture (the same face and costume as the model); `hq_art.py install` puts them into
  `resourcepacks/default/champions/<id>/base/`. Three front pictures were edited once more without their effects (water rings, dust,
  smoke), which would have become parts of the 3D body. The raw pictures (`art/raw/`) are not kept by git.
- **Back and side pictures:** `python3 tools/art/views_art.py champions <ids>` (edits of the front picture).
- **Models:** `EM_GPU=1 python3 tools/art/art_models.py <ids>` → `models3d/<id>.glb` + `<id>_lod.glb` (a skeleton and the clips idle,
  walk, attack, cast, death; the casting style of the champion's element); checked with `./build/em_view3d --check`.
- **Sounds:** `python3 tools/art/make_sounds.py --champions` → `sounds/champions/<id>/cast_<p w e r t y>.wav` and `death.wav`.
- **Skill icons:** `hq_art.py own` makes them too (`art/raw/skill/` → `tools/art/install_art.py` → `icons/skills/<skill>.png`).
- **Kits:** `./build/dump_content --check-champ custom_champions/<id>.champ`; a short practice match per champion (`--autotest
  --manual --champ <n>` with `EM_CAST` casting W E R T Y one after another and `EM_SHOT_EVERY` taking a picture after each).
- **Effect looks added for them** (`src/render3d/effects_looks.cpp`, both the drawn and the soft look of "Look of skills: best"):
  plants (Wood: Root Lash, Trunk Sweep, Grove Awakening, and every built-in Wood skill) as vines, shoots and leaves instead of blue
  water; physical fields and blasts with their own colour (Sulphur Trail, Smoke Pot, Choking Cloud) as rolling clouds of that colour
  instead of a star; lightning along a line (Live Current, Thunderhead Lance, and every lightning line skill) as forks along the whole
  line instead of a knot at its start.

## What to look at

- The pictures and models: icons and splashes in champion select, the models in a match (Bedrock Abbot and Elder Bamboo are 15 %
  bigger; Elder Bamboo is a slim spirit with a deer-mask face, not a bulky tree).
- Copper Coilwright's Arc Coil uses the existing still "deployable" model (no own coil model).
- Squall Corsair's autoattack is three pellets: up close all three hit (strong at point blank, by design).
- Bedrock Abbot and Tempest Exile have no resource (like their bases): their skills cost nothing.
- The balance numbers are first guesses (one test match each, no bot games).
