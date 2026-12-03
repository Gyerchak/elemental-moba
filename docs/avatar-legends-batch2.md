# Avatar Legends, batch 2: The Legend of Korra (U-719)

Twelve champions of the **Avatar Legends** pack (`resourcepacks/avatar_legends/`), built from the design (the work folder's
`research/avatar-legends-design.md`, entries 13 … 24) by the user's kit method: the most iconic abilities are the skills, the most
common attacks the basic attack, the biggest feats the ultimate. They play while the pack is one of the lobby's packs
([making-a-pack.md](making-a-pack.md) section 6b). Check one: `./build/dump_content --check-champ resourcepacks/avatar_legends/champions_data/<id>.champ`.

| Champion | Element (sub) | Role | Kit in one line |
|---|---|---|---|
| **Asami Sato** | none (gadgets) | Marksman | The Equalist electro-glove (every 3rd hit stuns), a sparking cable, the Satomobile rush, a grappling hook, an electro-net (no dashes inside), the Hummingbird mecha suit: fly, then a fan of missiles. |
| **Mako** | Fire | Assassin | Two-pellet Pro-bending jabs that speed up with every hit, a triple fire jab, a blinding flare, a piercing lightning arc, a roll that resets the autoattack, a net of lightning that stuns every 1.2 s. |
| **Bolin** | Earth (lava) | Fighter | Stone discs that bounce on, speed after every skill hit, a triple disc volley, the pebble snipe (only its tip stuns), a lifted boulder, a lava pool whose heat rolls, the lava surge. |
| **Lin Beifong** | Earth (metal) | Tank | Double cable lashes that plate her up, a cable that reels the target in, bind and throw, a seismic ring stomp, iron armour, the roundup: everyone pulled together and shackled. |
| **Suyin Beifong** | Earth (metal) | Support | Buys items anywhere (the Zaofu workshops), a strong metal wall, an iron cloak on an ally, a cable lasso that meets in the middle, masterworks forged for the team, the Zaofu dome (no damage inside). |
| **Kuvira** | Earth (metal) | Fighter | Wide metal-strip sweeps, takedowns that add attack speed for good, a blindfold-and-bind fan, a spiral of blades, a cable climb, a colossus stomp, the spirit energy cannon steered with the mouse (aspect: fired as the giant Colossus). |
| **Tenzin** | Air | Tank | Palm gales, a master's calm (defences; allies too where auras work), spiral kicks, a wind barrier, a holding whirlwind, a meditation that heals, the guardian gale (allies inside cannot be hit from outside). |
| **Jinora** | Air | Support | Air blades that pass through, stillness that hides her, a glider lift, a gust spiral, **spirit projection** (the body stays, the spirit walks), a guiding lantern, the spirit guide that brings her team across the map. |
| **Opal** | Air | Fighter | Kicks that throw crescents, speed after every hit, a wingsuit glide, cyclone kicks, a volley of air blades, a run over walls, the wingsuit dive. |
| **Zaheer** | Air | Assassin | Hard air fists, takedowns that reset Q W E, a three-strike combo, suffocation steered with the mouse (silence), a cyclone throw, an air stride through units, true flight. |
| **Noatak** (skin **Amon**) | Water (blood) | Assassin | Chi-blocking jabs, the camouflage mask, a water spout rush, a psychic bloodbend (the victim is his **puppet**), a water whip, an electro-glove arrest, **taking bending** for the rest of the match. |
| **Tarrlok** | Water (blood, ice) | Mage | Quick ice darts, cold needles that freeze, a water dome that guards the front, a dart barrage, a puppet hold, a task-force raid, the council of puppets (three champions moved, made to strike and to cast at their own team). |

## The engine work for them (core, everywhere: `src/game/mechanics/legends.cpp`, `.champ` keys in [champion-file.md](champion-file.md) 3b2)

- **E1 spirit projection** (`project_ms`, `project_sight`): Jinora's R.
- **E2 bending loss** (`bend_loss_ms`, `restore_bending`): Noatak's Y; Energy Bending cast by an Avatar gives it back.
- **E3 puppet control** (`puppet`): Noatak's E, Tarrlok's R and Y.
- **E7 giant forms** (`giant` with `size_bonus`): Kuvira's aspect Colossus.
- A second crowd control on every hit (`cc2`, so far only chains had it): Kuvira's blindfold and bind, Noatak's stun and chi block.

## The pack's rules for them (data/avatar_legends.txt)

Takedown effects and permanent stacks (Kuvira, Zaheer), team teleports (Jinora), forging (Suyin), brittle (Tarrlok): section
mechanics of the base game, switched on while the pack is one of the lobby's packs. Tenzin's ally aura works only where auras do
(Dota-like setups): the pack does not switch auras on (that would also put an aura item into every shop).

## How they were made

- **Pictures:** `python3 tools/art/hq_art.py avatar <ids>` from the words in `tools/art/avatar_b2.py` (the front picture with the
  arms apart from the body, then the icon and the splash as edits of it, each skill icon from its picture words `ICON_B2`: a
  description's numbers would be painted as text), `views_art.py champions <ids>` (back, side), `hq_art.py install avatar <ids>`
  (a skin `noatak__amon` goes to `champions/noatak/skins/amon/`).
- **Models:** `EM_MODELS3D=resourcepacks/avatar_legends/models3d EM_GPU=1 python3 tools/art/art_models.py <ids>`, with each
  champion's `model.height` and `model.clips` (the casting style or pose of each skill, mimicked from the reference study, never a
  copied motion); a skin (`noatak__amon`) bakes with its champion's body and clips (`model.height.<skin>` gives it its own height).
- **Sounds:** `make_sounds.py --avatar`: synthesised layers after the design's sound notes, voice-less (CREDITS.txt lists the
  recordings that need a login: not used).
