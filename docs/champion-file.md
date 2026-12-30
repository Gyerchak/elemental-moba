# Own champions — the `.champ` file

A champion is **only values**. Every mechanic lives in the engine (the unified LoL + Dota + own rules).
Put the file in `custom_champions/<name>.champ` or `custom_makers/champions/<name>.champ` in the active game folder. Open **Collection → Own champions** and use **Enable and test**. For an enabled file, use **Test in practice**. Both actions open champion select with your character picked. Choose **Start** to play. For a terminal launch, run `./build/elemental_moba --practice-with my_hero.champ` with the filename alone.

To keep a champion on this PC, list its filename in `dev_share_private.txt`, one filename per line. **Local practice only** marks these files. Private champions work in practice and local replay playback. The host of a shared match supplies the enabled, shareable champions. A dedicated server loads shareable files from both folders if `allow_custom_champions` is enabled. Joining someone else's lobby uses their roster.

Check a file without starting the game:

    ./build/dump_content --check-champ custom_champions/<name>.champ

With ANY problem (unknown key, bad number) the game ignores the file — the checker prints the reason.

## Where to edit a skill [U-754]

| Change | Open |
| --- | --- |
| One champion’s stats, attacks, abilities or modifiers | Its single file under [champions_data](../resourcepacks/avatar_legends/champions_data/) |
| A shared Q choice, special, summoner spell, item active or awakening | The [shared skill registry](../src/game/skills/README.md) and its individual `.inc` entries |
| A template used by several champions | The [template index](../src/game/skills/templates/INDEX.md) |
| The rules for an entire pack | The pack’s `data/` folder |

The shipped champion files follow the same reading order. Identity and base stats come first, followed by resources, basic
attacks and model settings. Find the ability by its key in a bracketed comment such as `# [W]`. Each section begins with
the template or shared ability when one is used. Keep its overrides underneath. The sections for combinations, evolutions
and individual aspects follow the abilities. A file can omit sections it does not use.

The headers are comments. They do not change the file format. An override such as `w.cd_ms = 6000` affects only this
champion. Changes to a shared template reach everyone using it unless they override the field.

After changing a shipped pack, refresh its manifest and check the loaded roster. Run these commands from the game folder.

    python3 tools/pack_index.py resourcepacks/avatar_legends
    python3 tools/pack_index.py resourcepacks/avatar_legends --check
    ./build/dump_content --check-roster avatar_legends
    ./build/dump_content --resolved avatar_legends

The last command prints the effective values after the loader applies defaults and overrides. Use it to compare results
before and after moving fields. Edits to the C++ shared skills and templates require rebuilding the game and checker.

## 0b. The champion maker's folders [U-734]

    custom_makers/
      champions/<name>.champ   whole champions saved by the champion maker (Save)
      skills/<name>.skill      single skills (Skills tab: "Save this skill")
      types/<name>.type        own skill types (the Type list: "Save as a type", "Copy a type")

- **Champions**: the game reads `custom_champions/` and `custom_makers/champions/` as one list (Menu → *Own champions*, the
  server, the practice tool). A file name in both folders: the one in `custom_champions/` counts. The maker saves a champion it
  opened from `custom_champions/` back there, a new one into `custom_makers/champions/`.
- **Skills and types**: the lines of one skill without the key in front, after the line saying what it starts from:

      skill = @bolt            # a template, a game skill, or another saved skill / type
      name = Spark Bolt
      dmg = 80
      vis.colour = 40a0ff

  A `.type` may also have `desc = …` (shown in the maker's Type list). In the maker, picking a saved skill or a type copies its
  lines into the champion, so a saved champion never needs the skill file.
- **In champion files** a key may name a saved skill: `w = Spark Bolt` (a skill of the game with that name comes first). The
  game reads `custom_makers/skills/*.skill`, then every pack's `resourcepacks/<pack>/skills_data/*.skill`, and turns the line
  into that skill's own lines (`w = @bolt`, `w.name = Spark Bolt`, `w.dmg = 80` …) before anything else; the server sends the
  champion with those lines, so the players do not need the skill file. Works on `form.q`, `evolved.q`, `evolved2.q`,
  `part1`, `combo1` the same way.
- **Packs**: a pack brings champions in `champions_data/<id>.champ` (`docs/making-a-pack.md` §6b) and saved skills in
  `skills_data/<name>.skill`. To put a maker champion into a pack, copy its file from `custom_makers/champions/` to the pack's
  `champions_data/`.

## 0. Writing numbers (everywhere: champion files, game versions)

| Written | Means |
|---|---|
| `570` / `2.8` / `=570` | set it (decimals are scaled to the key's unit) |
| `+40` / `-40` | add / subtract |
| `+30%` / `-20%` | 30 % more / 20 % less than the value before this line (the neutral one, the base champion's, the copied skill's, the official one) |
| `150%` | 150 % of the value before |
| `*1.5` | multiply |

Stat BONUSES (`learned.*`, `talentN.<side>.<stat>`, item `more`) are different: `learned.attack = +30%` = **+30 % of that stat**
(added after every flat bonus); without `%` it is flat and written in hundredths: `learned.attack = 3000` = +30 flat
([U-732] the old example here said `30` = +30; it is +0.3).

## 1. The champion

    base = Aang              # optional: copy everything from a champion first (only as the first line)
    name = Air Novice        # new, unique
    hp = 560                 # also: attack, defence, elemental_defence, move_speed, hp_per_level, attack_per_level
    attack_range = 180       # edge to edge          attack_speed = 65   (× 100)   ([U-766] melee 140 … 500, ranged 300 … 975; the default 140; `range = Melee / Ranged` alone decides melee)
    hitbox_size = 100        # [U-536] the hitbox alone, %      collision_size = 50   ([U-761] the collision box: % of the hitbox that blocks)
    colour = ff9933
    crits = 1                # [U-463] its autoattacks can crit (crit chance 0 %, crit damage 175 % — items add chance)
    autos.windup_pct = 20    # [U-765] the windup, % of the attack time: the hit leaves then, the attack clip's strike lands then (0 / none = melee 20, ranged 15:
                             #   rule values attack.windup_melee_pct / attack.windup_ranged_pct); the recovery is the rest

[U-769] **Without `base`** the champion starts from the neutral values: no element (`element = None`, `sub = Physical`), a
mage (`mage = 1`), melee (`range = Melee`, `attack_range = 140`), `resource = None`, `hp = 580`, `hp_per_level = 95`, `attack = 60`,
`attack_per_level = 3.5`, `defence = 30`, `defence_per_level = 4.2`, `elemental_defence = 30`, `elemental_defence_per_level = 1.3`,
`attack_speed = 65`, `attack_speed_per_level = 2`, `move_speed = 335`, `body = Humanoid`, `colour = ffffff`, no skills, talents,
aspects or combinations. `base = <any champion in the roster>` (a pack's or an own one) still copies that champion first.
Every field has its key: also `stance = 1` (fists and knives on Space), `auto_projectile = 0` (the autoattack hits at once),
`unique_group = <n>` (champions with the same number: one of them per game), `awaken_element = Water` and `awaken.q … awaken.r =
<skill>` (a non-bender's element and skills at the planetary alignment), `autos.line_width`, and the rank rules on every skill
(`w_ultimate = 1` or `form.q.ultimate = 1`, `unlock_level`, `rank_step`, `rank_cap`, `rank_limit`).

A champion file that needs no other champion (every value written out; comments, `model.*`, `@template` lines and the order stay):

    ./build/dump_content --flatten custom_champions/<name>.champ <out>.champ [packs]   # [packs]: when its base is a pack champion
    ./build/dump_content --export <champion | all> <folder> [packs]                    # whole files of champions in the roster

Model (3D body, `EM_ONLY=<id> python3 tools/art/make_models.py` → `models3d/<id>.glb`, `<id>` = the name in lower case with `_`): `model.body = humanoid / slim / broad`, `model.height = 2.1`,
`model.weapon = sword / staff / greatsword`, `model.extras = wings horns pauldrons glow_eyes`, `model.accent = ff2020`.

## 2. Skills: start from a standard skill, change the numbers

    w = @circle_blast        # a standard skill …
    w.name = Cinder Rain     # … then only what differs
    w.dmg = 120

| Template | What it is |
|---|---|
| `@bolt` | projectile, stops on the first enemy, the end of its flight hits harder |
| `@line` | instant straight cut from the caster |
| `@cone` | instant fan, the tip hits harder |
| `@arc` | a fan with a hole next to the caster |
| `@circle_blast` | delayed blast at a point, the centre hits harder |
| `@ring_blast` | delayed ring: the middle is safe, the outer edge hits harder |
| `@rect_slam` | long slam at a point along the aim |
| `@field` | zone that hits every 0.5 s |
| `@dash` / `@ghost_dash` | rush (ghost: through units, over walls, usable during another cast) |
| `@blink` `@shield` `@heal` `@haste` | the basics |
| `@chain` | projectile that chains: still close after 1.5 s = pulled back + hit again |
| `@transform` | a stronger form (attack %, healing %, speed, size) |
| `@three_strikes` | 3 casts in 4 s, each its own shape (line → cone → circle) |

Any existing skill works too: `w = Fire Whip`.

## 3. Every skill field: `<slot>.<field> = value` (slots p w e r t y)

- **What it does** — `kind` (Bolt Wave Burst Field Cone Dash Wall Pillar Tornado Shield Heal Haste Blink … Transform),
  `sub` (element), `dmg dmg_rank ep ad bonus_ad`, `range width radius speed`, `cast_ms cd_ms cd_rank cost`,
  `dur_ms delay_ms tick_ms`, `cc cc_ms cc_val` (Stun Root Slow Silence ChiBlock Disarm Subdue Fear Hex Break
  DebuffImmune …), `knock`, `ap` (% of ability power), `dispel` (1 basic, 2 strong),
  `dmg_type = Normal / True / Absolute` + `true_pct` (that % of the damage is true / absolute, the rest normal) [U-492],
  `hits = Minion SiegeMinion`. ChiBlock: `cc_val` = the elements (1 water, 2 earth, 4 fire, 8 air, add them; 0 = all).
- **Shape** [U-462] — in the skill editor open **Shape** and choose an outline. **Auto** keeps the delivery's default,
  including fluid motion. Use **Circle** for a steady disc or **Ring** for a band with an `inner` hole.
  **Line** extends from the caster for `range` with flat ends. **Cone** has a curved front. **Arc** leaves
  the first `inner` units along its centre clear. **Triangle** on a Cone skill makes a straight fan.
  **Rect** spans twice `radius` along the aim and `width` across it. Square, Diamond, Hexagon, Star, Ellipse
  and Triangle are centred shapes for blasts. Each name is a valid `geo` value.
  Cross, Chevron, Arrow and Crescent are editable **Custom** presets. Draw a new outline or use **Edit corners**.
  Left click to add a corner and right click to remove the last. For a chevron use `w.geo = Custom` and
  `w.poly = -85,-100 100,0 -85,100 -85,50 5,0 -85,-50`. Give 3–24 ordered forward,side pairs in percent
  of `radius`. A Bolt uses half its `width`, with a minimum radius of 12.
- **Sweet spot** [U-461] — `sweet_pct` (+% damage), `sweet_zone = Centre / Edge / Tip`, `sweet_size` (% of the shape).
  Shown in magenta: in the preview before the cast and on the skill after it.
- **Growth per rank** [U-470] — `dmg_rank cd_rank cc_ms_rank cc_val_rank dur_ms_rank range_rank width_rank radius_rank
  knock_rank cost_rank`. The tooltip (hold Alt) shows each as base + growth × (rank − 1).
- **Exact ranks** [U-824] — `q.dmg_rank3 = 165` sets the base at rank 3 before stat multipliers.
  `cost_rank1` through `cost_rank6`, `dmg_rank1` through `dmg_rank6` and `cd_rank1` through `cd_rank6` override individual values.
  A zero is explicit. Omitted entries and −1 use the linear curve. Cooldowns use milliseconds.
- **Payments** — `stage2.cost` overrides the usual resource price for that cast, even with `cost_first = 1`.
  Health costs use `hp_cost` in HP, `hp_cost_rank` in HP per rank and `hp_cost_current_pct`, `hp_cost_max_pct` and
  `hp_cost_ad` in whole percentages. The terms add together and cannot kill the caster.
  `hp_min_pct` requires at least that percentage of maximum health before casting.
- **Stock** — `charges_rank` increases capacity up to nine. `charge_ms_rank` changes the time to refill a charge at each rank.
  A zero base recharge still uses the configured event. A positive `fixed_recast_gap_ms` keeps the recast window tied to
  the first cast and controls the gap between casts.
- **Follow-up targets** — `part1.part_targets = 3` chooses up to three distinct visible enemies by distance from the caster
  after the parent dash. Use a targeted enemy Bolt with positive range and the caster as the origin.
- **Multicast** — `casts recast_ms`, each cast its own shape: `stage1.kind / range / width / radius / dmg_pct /
  sweet_pct / geo / inner / sweet_zone / sweet_size` (stage1 … stage3; a 4th cast and later ones are the skill itself), and
  [U-719] its own crowd control `stage1.cc / cc_ms` (empty = the skill's).
  [U-763] Each cast its own **look**: `stage1.vis.<key>` with every key of `vis.*` below (`stage2.vis.colour = 9a0c22`,
  `stage3.vis.glow = 240`, `stage3.vis.sheet = q3.png` …; `stage1.sheet` is the same as `stage1.vis.sheet`). A key a cast does not set
  is the skill's `vis.*`; a 4th cast and later ones look like the skill. The server sends each effect's cast with it, so the client
  draws exactly that cast's look (colour, glow, fill, trail, flash, sparks, mark, picture, frames / fps / mode, size). Champion
  maker: page Look, "The look of: The skill / Cast 1 / Cast 2 / Cast 3". A cast's animation: the model's clip `cast_<key><cast>`
  (`cast_w2`, `cast_q1` …), falling back to `cast_<key>`, then `cast` (§10).
- **Charges** — `charges charge_ms charge_gap_ms`; [U-746] `cost_first = 1`: only the first cast pays its cost (a charge taken from a
  full stock, a multicast's first cast); the later charges / recasts are free (0, the default: every cast pays).
- **Chains** — `tether_ms tether_radius pull`, then `cc2 cc2_ms`. [U-719] On any other skill `cc2 cc2_ms` is a second crowd control on every hit (e.g. a blindfold and a bind at once).
- `keep_windup = 1` preserves an attack in progress against the same target. Use `move = Free` for casts that allow the attack to land during the cast. With `turns_caster = 0` the caster can place an effect off to one side while facing the attack target. The usual range and attack checks still apply.
- `field_silence = 1` with an enemy Field and `cc = Silence` blocks hostile champions' spells during contact, from arming up to expiry. Leaving clears the field effect. Reentry restores it while the field lasts. Damage still follows `tick_ms`.
- **Switches (0 / 1)** — `free_cast` (usable during another cast), `pass_units`, `through_walls`, `aa_reset`,
  `arcane` (non-elemental magic), `melee pierce targeted ally ground`.
- **Transform** — `buff_attack_pct buff_heal_pct`, speed = `cc_val`, size = `size_bonus`; `cc` + `radius` + `hits`
  = crowd control around the caster when the form starts.
- **While learned** [U-468] — `learned.<stat> = value`, `learned_rank.<stat> = growth` (max 3 per skill).
- **Passive procs** — `proc proc_cd_ms proc_dmg proc_pct_max_hp proc_heal_pct …` (its cooldown shows on the P icon);
  [U-719] `proc_heal_ally` heals the ally champion nearest to me (within 700) that much of its max health (100 = 1 %).
  [U-763] `proc_ready_range = 60`: + that much autoattack range while the proc is ready (its `proc_cd_ms` has passed and the
  passive is not broken): a charged autoattack that reaches farther; gone the moment it procs, back when it is ready again
  (champion maker: "+ autoattack range while ready").
- **Look** [U-459] — `vis.colour vis.fill vis.glow vis.trail vis.flash vis.particles vis.mark_ms`, the picture `vis.sheet vis.frames
  vis.fps vis.mode`, `vis.size` (how big it looks, %); [U-763] per cast of a multicast: `stageN.vis.<key>` (Multicast above).
  [U-734] Champion maker, page Look (for the skill or one cast): *Copy the look of a game skill* writes that skill's `vis.*` keys
  (every skill of the roster), *The usual look* takes every `vis.*` key away, *A sound of the game* picks a sound of the packs (the
  elements' `sounds/cast_<Element>.wav`, every champion's `sounds/champions/<id>/cast_<key>.wav`; Save copies it with the champion).
  No own look: the usual look of its type and element in the loaded game version (its packs); the developer view always shows the
  real hitbox. Parts and evolutions have their own `vis.*` too (`part1.vis.colour`, `evolved2.w.vis.glow`).
  [U-755] **Sounds of parts and evolutions:** a cast's sound is the file `sounds/champions/<id>/cast_<letter>.wav` (the maker's page Look,
  "Sound when it is cast", writes it on Save). Letters: skills `p w e r t y q f g`; parts `L M N O` (part1 … part4); evolutions
  `H I J K` (the 1st of Q W E R), `S T U V` (the 2nd), `W X Y Z` (the 3rd). When a part or an evolution fires, the client plays its own file;
  with none, the sound of its skill (a part: the key it is set off by, `partN.key`; an evolution: the key it evolved), and with that none too,
  the usual sound of its shape and element. Test: `EM_SOUND_LOG=1` prints, for every new skill effect, the file it plays.
- **Shape scripts: the hitbox and its look** [U-726] — one script per effect: the look is drawn from the same resolved numbers
  (every rank, item, aspect, stat, rule and version change of size / range / speed / time) by the same code as the hitbox, so the two
  always match (`docs/RENDER3D.md` §14). The **hitbox script**: `key1` … `key6 = at% size% [length%] [turn°] [forward]` (size: % of
  radius and width; length: % of length, = size when left out; turn in degrees; forward in units along the aim), `key_count` (fewer
  keys), `key_loop_ms` (> 0: the keys repeat over this time, else over the flight of a projectile, else over its life). A skill may
  have its own **look script**: `look.key1` … `look.key6` (same format) and `look.key_count` change only how it looks, on top of the
  hitbox at that moment and at the same phase (one clock: `key_loop_ms` is shared), so the look follows every change of the hitbox.
  Ready-made scripts: `script = grows / shrinks / sweeps / pulses / appears` (the hitbox's keys) and `look.script = …` (the look's):
  `grows` 40 → 150 %, `shrinks` 150 → 40 %, `sweeps` turns −60° → +60°, `pulses` 70 → 130 → 70 % every 800 ms, `appears` 0 → 100 %
  (what a picture with `vis.mode = 2` does). Champion maker: page "Change with time", "Hitbox script" / "Look script" and the quick buttons.
- **Rank rules** — `ultimate`, `unlock_level`, `rank_step`, `rank_cap` and `rank_limit`. A positive `rank_limit` starts with one rank available at unlock and adds a rank every `rank_step` levels up to that limit. With `q.unlock_level = 1`, `q.rank_step = 2` and `q.rank_limit = 5`, the five ranks become available at levels 1, 3, 5, 7 and 9. A zero limit keeps the original unbounded progression, where `rank_cap` sets the starting allowance for basic abilities.
- **Damage numbers** [U-734] — `popup = Usual / Small / Big / Quiet / None`: how the numbers of this skill's hits show
  (a part's own: `part1.popup`). Champion maker: page "What it is", section "Damage numbers".

### 3a. Parts (phases) [U-734] (champion maker: tab Skills, row "Part 1 … Part 4")

A skill can be made of parts: up to 4 more skills (`part1` … `part4`), each with its own kind, element, numbers, shape,
crowd control, look (`partN.vis.*`, `partN.stageN.vis.*`) and damage numbers. A part is cast by itself when the cast of its
key's skill ends, at its own time after it: these are the phases of the skill. The parts are cast on the server, in a fixed
order (deterministic).

    w = @bolt
    part1 = @circle_blast    # a part starts from a skill too …
    part1.key = W            # … the key whose cast sets it off (P Q W E R T Y F G)
    part1.at_ms = 600        # its time after that cast (0 … 30 000)
    part1.from = aim         # where it starts: caster (default) or aim (the aimed point)
    part1.sub = Fire
    part1.dmg = 90

| Key | What it does |
|---|---|
| `partN = <skill>` | the part starts as that skill (a template `@…` or a skill name); its key, time and start stay |
| `partN.key` | the key whose skill sets it off: a part with a kind and no key is an error |
| `partN.at_ms` | its time after the key's cast ends, in ms; two parts at 0 and 400 = two phases |
| `partN.from = caster / aim` | cast from the caster toward the aim, or from the aimed point: a placed part (Burst, Field, Wall, Pillar) lands on the aimed point, a travelling one (Bolt, Wave, Cone …) starts there and goes on in the same direction |
| `partN.from = volley` | Schedule the key's conditional extra copies as bolts or waves. The first shot uses the parent skill. Each following shot starts at the moving caster and preserves its initial aim. Set `partN.at_ms` and `partN.tick_ms` for the first offset and the spacing. A later volley part on this key takes over at its own offset. Zero copies give a single shot. |
| `partN.<field>` | every skill field of §3 (`part2.dmg`, `part2.cc`, `part2.vis.colour` …) |

A multicast (`casts`) sets its parts off on its first cast only; a combo skill does not set them off. The parts keep the
key's rank. The check `dump_content --check-champ file.champ` prints each part (`part1 Name: kind … on key W at 600 ms …`).

### 3b. More kit mechanics [U-614] (champion maker page "Marks, summons, evolution"; examples: `custom_champions/kit_*.champ`)

| Key | What it does |
|---|---|
| `scale = waited 6.7 100` | + % damage per 0.1 s waited: a later cast of a multicast since the cast before, a held charge-up, a blast waiting on the ground |
| `pop_recast = 1` | the recast (casts 2+) sets off this skill's waiting blasts and splits its flying projectiles |
| `mark_trigger` | who sets the skill's mark off by hitting the marked unit (bits): 1 ally autoattacks, 2 ally skills, 4 my autoattacks, 8 my skills |
| `mark_pop mark_pop_lvl mark_pop_hp mark_pop_heal` | what a mark set off deals (+ per level, + % of max HP: 100 = 1 %) and how much of it heals me (%) |
| `mark_sides = 1 / 4` | the mark sits on one random side / all four sides of the unit (vitals): only a hit from that side sets it off; a passive with `proc = 3` puts one on the nearest enemy champion every `proc_cd_ms` |
| `if1 = vital 70 : damage 50` / `if1 = my_summon : dash_to` / `if1 = mark 61 : throw 600` | conditions *vital* (I stand on the side of my vital on it) and *my_summon*; the effect *throw N* throws the unit the row passes for toward the point |
| `split split_deg split_pct split_range` | a projectile splits in two where it ends (0 = right angles) |
| `bounce bounce_range` | a Bolt jumps to the next enemy after each hit (champions first); a Burst lands again further along its way |
| `returns = 1` / `recall_drops = 1` | a projectile comes back to me / my skills' things on the ground fly back to me, hitting |
| `summon_ai = 1 / 2 / 3`, `summon_reach`, `summon_every_ms`, `summon_move = 1` | summons that guard their spot, hide as a trap, or slam a line now and then; a skill that sends the guards to the point. Looks: `summon_look = 16` Sand Soldier, 17 Water Tentacle, 18 Plant Sapling; [U-719] any monster / summon name or its number (`summon_look = Fang`, a red dragon; `Light Spirit`, `Darkened Spirit`) |
| `summon_elem = 1`, `summon_reach` (followers too) | [U-719] the summons attack with the skill's element (a dragon breathes fire); a reach over 150 makes them attack from that far |
| `p.summon = 1` (on a passive) | [U-719] a companion: the passive's summons stay by you while you live (`summon_ms = 0`: until they fall); one that falls comes back after the passive's `cd_ms` |
| `elem_all = 4`, `elem_all_pct = 40` | [U-719] several elements at once: for the skill's `dur_ms` every bolt, wave, blast and fan you cast fires that many versions, each of another element (its own, then Fire → Air → Water → Earth), each that % of the damage, with its element's effect (fire burns, water slows, earth +20 %, air pushes) |
| `geo = Rect` on a `Pillar` with `dent` | [U-719] the dent (a chasm) follows the long hitbox: 2 × `radius` along the aim × `width` |
| `copy_elem_ms = 4000` (a passive) | [U-719] element copy: an enemy skill with an element that hits you gives your next damaging skill its element and its effect, if you cast it that soon |
| `evolved.q = <skill>`, `evolved.q.evolve = attack 160` (or `attack_speed 100%`, `level 11`) | the key becomes the evolved skill for good when the stat (or level) is reached (League section) |
| `evolved2.q = evolved.q`, `evolved2.q.evolve = level 11`, `evolved3.q = evolved2.q` | [U-734] **more evolutions**: up to 3 per key of Q W E R (`evolved.q`, `evolved2.q`, `evolved3.q`). Each comes after the one before, when its own `evolve` is reached. `evolved2.q = evolved.q` starts as a copy of this file's evolved Q as written above it (then only what differs: `evolved2.q.dmg = 200`); any skill works too (`evolved2.q = @cone`). An unnamed copy is called `<champion> evolved Q 2`. Aspects change the 1st evolution only. Champion maker: tab Skills, *Evolved Q* → "Evolutions of Q: N" with − / + (+ adds a copy of the one before, coming 5 levels later) |
| `pickup_ms pickup_at pickup_max` (a passive) | own pickups on the map (0 anywhere, 1 by the fountain), seen by the team; taking one gives the passive's `drop_buff`, `drop_heal_pct`, `gold_give`, `xp_on_hit`, `empower_skills`; `scale = pickups 4 200` grows with them (League section) |

A Field with `geo = Line`, `follow = 1` and `control = 1` is a beam from you that turns after the cursor while the key is held.

### 3b2. Avatar Legends mechanics [U-719] (champion maker page "Bending", engine: `src/game/mechanics/legends.cpp`)

| Key | What it does |
|---|---|
| `project_ms`, `project_sight` | **Spirit projection**: your spirit leaves your body that long. The body sits where you stood (any hit or crowd control on it wakes you there, stunned 0.5 s, and lands on you); the spirit cannot be targeted, walks through walls, trees and units, sees `project_sight` (0 = 2 400) and cannot attack or cast; the recast (or the end) wakes you in the body |
| `bend_loss_ms`, `restore_bending = 1` | **Bending loss**: an enemy champion hit loses the bending of its last cast bending skill of W E R T that long (`-1` = the rest of the match; the key shows LOST). Only an ally **Avatar**'s skill with `restore_bending` gives it back (the allies within its radius, at least 400): the special *Energy Bending* has it |
| `puppet = N` | **Puppets** (bloodbending): the Bloodbound this skill gives (kind `Bloodbend`, or `cc = Bloodbound`) holds at most N puppets at once. Your move clicks walk them, your attack clicks make them strike that unit (their own allies too: a kill counts for you); you stand while you bend. With `casts = 2` the recast makes each puppet cast its first ready skill of W E R T at the point, against its own team |
| `giant = 1` (with `size_bonus`) | **Giant form**: the size bonus is a giant body for the skill's time (a Transform's, else its `dur_ms`): it counts in every hitbox system (League-, Dota-, Smite-like circles too), walks over units and through trees, and the player's camera pulls back with it (`size_bonus` up to 20 000 = +200 %) |
| `evolved.w.evolve = chakra 11` | [batch 4] **Chakras** (E8): the key becomes its evolved skill at that level in **every** rule set (`level 11` evolves only where skills evolve: the League section) |
| `comet = 50` | [batch 4] **A personal comet** (E9): for the skill's time (a Transform's, else its `dur_ms`) your firebending is as under Sozin's Comet at that % of its strength (power, sizes, cooldowns, free fuel), the condition `sky comet` passes for you, and your own screen turns red |
| `borrow = 4`, `borrow_pct = 60` | [batch 4] **A mimic of what you saw**: it casts the last skill another champion cast within its `radius` (0 = 1 000) of you in the last 6 s (an enemy's too, never an ultimate) as yours, on this key's rank; `borrow_pct`: a mimicked skill (borrow 3 / 4) deals that % (0 = 100) |
| `absorb_pct = 100` | [batch 4] **Absorb**: for the skill's `dur_ms` no damage reaches you (burns too), it is stored; each hit of this skill (e.g. a blast with `delay_ms` = `dur_ms`, `range = 0`) deals + that % of it, at most 40 % of the unit's max health |
| `quench = 1` | [batch 4] **Quench**: casting it destroys the enemy projectiles, blasts still to land, zones and barriers within its radius of the point |
| `guard_pct = 10`, `guard_range = 600` | [batch 4] **Guard** (a passive): that % of the damage ally champions within `guard_range` (0 = 600) take from enemies is taken by you instead |
| `proc = 8` (a passive), `range` | [batch 4] an enemy's crowd control that lands on an ally champion within `range` (0 = 600) is **cleansed** at once; `proc_heal_ally` heals that ally. Any proc also puts the passive's `self_cc` on you (e.g. `proc = 3` + `self_cc = SpellShield`: a spell shield every `proc_cd_ms`) |
| `p.if1 = isolated 400 : damage 30` | [batch 4] a passive's condition rows with `damage` count for **every skill hit** of yours |
| `p.drop_ms`, `p.drop_pick = 3`, `p.drop_heal_pct` | [batch 4] a passive with a ground drop drops its thing at your feet (`drop_ahead`, `drop_fly_ms`) at every cast; `drop_heal_pct` heals whoever of your team takes it (`drop_pick` 2 lets allies; heals: League section *drain*) |
| `proc = 9` (a passive), `empower_hits`, `empower_pct`, `empower_cc` | [batch 5] the passive procs on each **dash or blink** of yours; any proc also empowers your next autoattacks by the passive's `empower_*` (Bumi II: +40 % and a slow after his roll) |
| `p.needs = Water`, `p.needs_range` | [batch 5] a passive with `needs` procs only while what it needs is near (Hakoda by the water) |
| `p.reveal_ms = 6000` | [batch 5] an enemy champion you hurt (autoattacks and skills) is shown to your whole team wherever it goes, and revealed, that long (June's Scent Trail) |
| `p.proc_shield_ally = 4000` | [batch 5] each proc also shields the ally champion nearest to you (within 700) for 3 s, hundredths of HP (Gyatso: 40) |
| `p.if1 = not ally Eska : refuse` | [batch 5] a passive's `refuse` rows stop its procs while they hold (Desna's damage reduction only with Eska near) |
| `p.stat1 = defence -10% 3000 hit` | [batch 5] a passive's *hit* stat changes land on the enemy its proc hit (Huan, proc 2: every enemy his skills hit) |
| `p.scale = moon 3 30` | [batch 5] a passive's scaling counts for **every skill hit** of yours, as its `damage` rows do (Yakone's moon) |
| `if1 = my_form : …` / `if1 = not my_form : refuse` | [batch 5] the condition *my_form*: your own form is on (a transformation, a magic stance, the Avatar State) — Bumi II's glider only after his awakening |
| `ally_cc`, `ally_cc_ms`, `ally_cc_val` on an area skill | [batch 5] a skill that is not targeted (and not an ally skill) gives its ally effect to the **allied champions it touches** (you too): a Field at every tick (it lasts `ally_cc_ms` after they leave), a wave or a blast once per pass. Tonraq's stand (less damage taken), Desna's tide (a shield), Gyatso's sacrifice (Undying), Sokka's eclipse (haste). DebuffImmune / DamageReduction groups: `cc_groups` |
| `summon = 1`, `proc_every = 4`, `cc` | [batch 5] a summon skill with `proc_every` N puts its crowd control on what every N-th hit of each summon hits (Nyla's bite stuns) |
| `ally = 1` Shield with `stat1 = … hit` | [batch 5] an ally shield gives its *hit* stat changes to the allies it shields (Gyatso's cushion: speed; Huan's plates: defences) |
| `geo = Custom`, `poly` on a Wall | [batch 5] a **sculpted wall**: its poly corners (forward,side in % of `radius`, else of half the `width`) joined in order at the point, turned to the aim (repeat the first corner to close it): Huan's Abstract Sculpture |
| `summon_look = Shirshu` / `Metal Monument` | [batch 5] two more summon looks (E6): June's shirshu, Huan's monument (models3d/shirshu.glb, metal_monument.glb) |
| `ally Eska` (a condition) | [batch 5] the champion of an `ally <name>` row may be a file champion (a pack's): it is found by its name |
| Energy Bending | [batch 5] an Avatar's *Energy Bending* (`restore_bending`) also breaks the bloodbending hold (Bloodbound) on the allies near it |
| `passengers = 2`, `passenger_range = 250`, `passenger_cast = 1` | [batch 6] **Passengers** (E5): casting it, up to N ally champions within `passenger_range` (0 = 250) of you ride along for the skill's time (a Flight's, an Updraft's, a ride's `dur_ms`) or a dash's way. They move with you, fly while you fly (ground skills miss them), take no room on the ground; `passenger_cast` 0 = they only ride, 1 = they cast, 2 = they cast and autoattack. On the ground a move click steps a rider off; they are off when the time ends, when you fall, or teleport (Appa's flights, Naga's stampede, La's pillar) |
| `if1 = fighting : …` / `p.if1 = fighting : refuse` | [batch 6] the condition *fighting* (`fighting 3000`: another time in ms): you hurt something or were hurt in the last 5 s. A passive with `fighting : refuse` works only out of combat (Appa's warm fur, Hei Bai's calm) |
| `p.radius` with `proc_heal_ally` / `proc_shield_ally` | [batch 6] a passive with a `radius` heals / shields **every** ally champion within it at each proc, not only the nearest one (Appa, Tui) |
| `p.momentum_ms = 3000`, `p.momentum_pct = 30` | [batch 6] **Momentum** (a passive): running on in one direction builds your speed up to `momentum_pct` % in `momentum_ms`; a sharp turn halves it, stopping (or Break) loses it. Reaching full speed is its `proc = 10`: e.g. its `empower_*` on your next autoattacks (Naga) |
| `learned.resist_fire = 5000` (also `resist_water`, `resist_earth`, `resist_air`) | [batch 6] **Element resists** as stats (100 = 1 %, at most 60 % with items): less damage of that element and its sub-elements: fire with blue fire, lightning and combustion; water with ice, blood, mud, steam and wood; earth with lava and metal (the Dragon's scales) |
| `spirit_return = 1` (champion key) | [batch 6] **A spirit is never shown killed**: the feed, the banners and the death recap say it returns to the Spirit World (it was driven back), and its body sinks away in a glow of water instead of a death pose (La, Tui) |

## 4. Stat names (`learned.*`, items)

`health attack elemental_power defence elemental_defence attack_speed move_speed move_speed_pct elemental_haste
non_elemental_haste cast_speed tenacity lifesteal omnivamp champion_vamp spellvamp crit_chance crit_damage arcane_power
martial_power skill_amp skill_range skill_radius on_hit_damage on_hit_max_hp ability_power magic_pen magic_pen_pct
strength agility intelligence hp_regen mana_regen magic_resist evasion bash_chance bash_ms bash_damage damage_block
block_chance true_strike mana_break heal_amp post_mitigation_pct post_mitigation_taken_pct post_mitigation_block` — 100 = 1 %
for percentages. Items can carry any of them (`ItemDef::more`). The post-mitigation ones: §5c.

## 5. League of Legends mechanics (engine: `src/game/mechanics/lol.cpp`)

| Mechanic | Rule |
|---|---|
| Lifesteal | heal % of autoattack damage |
| Spellvamp | heal % of skill damage |
| Omnivamp | heal % of all damage |
| Champion vamp | heal % of damage to champions |
| Grievous wounds | hits cut the target's healing for 3 s |
| Critical strike | champions with `crits = 1`: crit chance → × crit damage (175 % default) |
| On-hit | every autoattack that lands: + flat damage + % of the target's max HP |
| Fear | cannot act, runs straight away from the one who scared it |
| Silence | no abilities at all (bending or not); autoattacks still work |
| Ability power | skills deal + `ap` % of it |
| True damage | ignores every defensive stat (defence, elemental defence, magic resistance, element resistances) |
| Absolute damage | true damage that also ignores damage-reduction effects (damage block, the wet-vs-fire cut) |
| Damage record | every hit keeps pre-mitigation, pre-penetration and post-mitigation damage (death recap) |
| Silence-free kit rule | non-mages: every damaging skill scales with attack, bonus attack or ability power (`ad` / `bonus_ad` / `ap`) |
| Self-healing (`self_heal`) | heals I give MYSELF (skills, passives, vamp, items) are stronger |
| Heal & shield power (`heal_shield_power`) | heals and shields I give (to anyone) are stronger |
| Polymorph | no autoattacks, no skills, −60 move speed (can still walk) |
| Healing received | EVERY heal (skills, passives, vamp, items, HP regen, fountain) × (1 + `heal_amp`); a Transform's `buff_heal_pct` adds to it; then grievous wounds |
| Magic penetration | flat / % — lower the target's elemental defence against non-physical damage (with the elemental pens) |

## 5b. LoL-modified (this game's own LoL-style stats, `lol.cpp`)

| Stat | Rule |
|---|---|
| Skill power (`skill_power`) | ability power that only NON-mages use |
| Magic power (`magic_power`) | ability power that only MAGES use |
| Skill amp (`skill_amp`) | % more damage for every skill (was called "skill power" before) |
| Buff power (`buff_power`) | EVERY buff I give is stronger: heals, shields, hastes, form bonuses (attack / healing), item active buffs, the effects of the jungle buffs I carry |

## 5c. Post-mitigation damage [U-764] (core stats: every rule set; engine `World::post_mitigation`, `src/game/mechanics/combat.cpp`)

What is left of a hit after every defence can still change: **post-mitigation damage modifiers**, like League of Legends'
"takes X % more / less damage" and its flat reductions after armour (Warden's Mail, Bone Plating). Here they are three stats that
anything can carry: an item (`more`), a champion (`p.learned.post_mitigation_taken_pct = -800` = always 8 % less), a skill while learned
(`learned.*`), a buff or a debuff (`stat1 = post_mitigation_taken_pct 15 3000 hit`: the enemy hit takes 15 % more for 3 s), an aspect
(its skill lines), a unit of the map / version (`unit.<name>.post_mitigation_taken_pct = -20`, the unit maker).

| Stat | What it does (100 = 1 %) |
|---|---|
| `post_mitigation_pct` | the damage **I deal**, after mitigation, + that % (minus = less) |
| `post_mitigation_taken_pct` | the damage **I take**, after mitigation, + that % (minus = less; at most −90 % in all) |
| `post_mitigation_block` | hundredths of points off **every hit I take**, after the % above (never below 0); not on true / absolute damage, not on damage over time (burns, bleeding, frostbite) |

Each stat adds up from all its sources (two items with −10 % = −20 %); the dealt % and the taken % multiply. True damage takes both
% (and no block); absolute damage takes only what raises it.

**The damage pipeline, in order** (`World::deal_damage`, then `World::apply_hit`):

1. the raw damage (pre-mitigation; the death recap keeps it); a mode's aura (League modes)
2. League section: `damage_dealt` (an Exhaust-like weakness) — with **League's rules** (below) also `post_mitigation_pct`, added to it
3. League section: jungle monsters vs junglers (`lol_monster_damage`); protecting zones, guards, spell immunity
4. mitigation: physical hits — defence (+ the melee champion bonus) after penetration, the Dota-like damage block (autoattacks);
   other hits — elemental defence after the magic / elemental pens, magic resistance (Dota-like), the element resists.
   True / absolute damage skips this step
5. damage-reduction statuses (`DamageReduction`: each its %, they multiply; not on absolute damage), then the Smite section's curses,
   buffs, backdoor and titan rules
6. **post-mitigation modifiers** (this section): × (1 + attacker's `post_mitigation_pct`) × (1 + target's `post_mitigation_taken_pct`),
   then − target's `post_mitigation_block`. Burns, bleeding and frostbite take the two % here too (no block)
7. `apply_hit`: stored by an absorb, immunity, a guardian's share, the Smite totem; a sleeping unit's waking hit; wet vs fire (−25 %);
   the League objectives' scaling (Drake's Grudge, the Mire soul …)
8. shields soak it, the Dota-like item passives (returns, barriers), then health

Numbers (steps 4 and 5 keep whole points, step 6 hundredths): a 100-damage hit on 50 defence → 100 × 100 / 150 = 66; a 20 %
damage-reduction status → 52; the attacker's `post_mitigation_pct` +20 % and the target's `post_mitigation_taken_pct` −10 % →
52 × 1.2 × 0.9 = 56.16; a block of 5 → **51.16**. With League's rules the +20 % goes on the raw 100 instead (120 → 80 → 64 → × 0.9 =
57.60) and the block takes min(5, 20 % of 57.60) = 5 → 52.60.

**League's rules** (League-like section, mechanic `lol_damage_modifiers`, `src/game/mechanics/lol.cpp`; on with the League section) follow
the League of Legends wiki, page *Damage modifier* (wiki.leagueoflegends.com/en-us/Damage_modifier, read 2026-12-04): "Damage dealt
modifiers … stack additively" (since patch V26.09) and increase or decrease the raw value before it is applied; "Damage received
modifiers … stack multiplicatively", including armour / magic resistance; "Flat damage reduction does not work against true damage";
a post-mitigation flat reduction is capped (Warden's Mail: "Every first incoming instance of post-mitigation basic damage … is reduced
by 15 … with a maximum of 20% reduction each"). So with League's rules on: `post_mitigation_pct` joins `damage_dealt` in step 2 (one
sum: −40 % and +20 % = × 0.80, where the core rules give × 0.60 × 1.20 = × 0.72), and the block of step 6 takes at most 20 % of a hit.
The page *Damage* (wiki.leagueoflegends.com/en-us/Damage) adds: "Percent damage modifiers stack multiplicatively with the damage
reduction achieved through resistances", and the amount the target receives "is called post-mitigation damage".

## 6. This game's own mechanics (engine: `src/game/mechanics/bending_cc.cpp`)

A skill is **bending** when its sub-element belongs to an element (water, earth, fire, air families); a **weapon**
skill has no element and is not `arcane` (arcane = non-elemental magic, never blocked by these).

| Mechanic | Rule |
|---|---|
| Chi Block | bending of the chosen elements is gone: those bending skills AND bending autoattacks; other skills work |
| Disarm | no weapon autoattacks, no weapon skills; bending still works |
| Subdue | both kinds: no bending at all and disarmed (only arcane magic is left) |

### Combined abilities (engine: `src/game/mechanics/interactions.cpp`, data: `src/core/combos.hpp`) [U-640][U-641]

Skills **meet** when a moving skill passes through another skill's area, or when two skills hit the same champion / monster
within 1 s. Own skills combine only for Avatars (`avatar = 1`, `dark = 1`); ally skills follow the champions' own rules,
then the built-in pair table; enemy skills clash (strength = damage × edge). The whole table: Menu → Interactions
(`docs/INTERACTIONS.md`). A champion's own rule (the champion maker: tab "Combined abilities"):

    combo2.meet = key W + skill Gust Push    # 2 or 3 parts: key Q … G / element Fire / sub Lightning / kind Tornado / skill <name>
    combo2.who = ally                        # ally / own (Avatars only) / both (default)
    combo2.level = strong                    # minimal (only the effect) / weak +5 % / medium +10 % / strong +20 % damage per ability
    combo2.effect = firestorm                # what spreads (default: the element pair's)
    combo2.label = Fire Whirl                # its name (default: its skill's)
    combo2 = Tornado                         # optional: its own unique skill (any skill fields: combo2.kind = …) …
    combo2.outcome = appears                 # … that appears where they meet (cast by this champion), or `replaces` them

## 6b. Stats in every game system [U-698]

Every champion has its base stats in each stat system — ours, League-like, Dota-like, Smite-like — so it can play by another
game's rules at once ([stat-systems.md](stat-systems.md): the table, the conversion, every champion's numbers). What nobody wrote
comes from the conversion; write your own with `<system>.<key>` (plain numbers, the same units as the base keys):

    league.hp = 600                          # systems: core league dota smite
    smite.attack_speed = 90                  # keys: hp hp_per_level attack attack_per_level ep_per_level defence defence_per_level
    dota.primary = Agility                   #   elemental_defence elemental_defence_per_level attack_speed attack_speed_per_level
    dota.agility = 24                        #   move_speed attack_range primary strength agility intelligence
    dota.agility_per_level = 3.1             #   strength_per_level agility_per_level intelligence_per_level

Which system is used: the game key `stats.system` ([game-setup.md](game-setup.md); `auto` = the lobby's systems). Mixed
systems keep the original numbers (each stat type takes the most alike system among those on; ours is always the most alike).

## 7. Dota 2 mechanics (engine: `src/game/mechanics/dota.cpp`)

Champion keys: `attr = Strength / Agility / Intelligence / Universal`, `strength agility intelligence` (points at
level 1) and `strength_per_level agility_per_level intelligence_per_level` (decimals allowed: `2.8`), `resource = Mana`.

| Mechanic | Rule |
|---|---|
| Strength | +22 HP and +0.1 HP regen per point |
| Agility | +1/6 defence and +1 % attack speed per point |
| Intelligence | +12 mana, +0.05 mana regen, +0.1 % magic resistance per point |
| Primary attribute | +1 attack per point (Universal: +0.7 per point of all three) |
| Mana | a resource: regenerates; Intelligence + `mana_regen` add to it |
| HP regen | `hp_regen` per second on top of the base regen |
| Magic resistance | non-physical damage × (1 − resistance), max 90 % |
| Evasion / true strike | autoattacks miss by chance; true strike never misses |
| Damage block | physical autoattacks taken − a flat amount (`block_chance`, 0 = always) |
| Bash | on-hit chance: stun + damage |
| Mana break | on-hit: burns the target's mana, half of it as damage |
| Hex | no skills, no autoattacks, crawls slowly |
| Break | passives off (champion passives, procs, skills' own passives) |
| Debuff immunity | no new crowd control / debuffs land |
| Dispel | `dispel = 1` basic / `2` strong: cleans the caster; strips buffs from enemies hit |
| Heal amplification | `heal_amp`: more healing received |

Already in the engine before (shared by both games): denies, lifesteal / spellvamp (Dota "spell lifesteal"),
tenacity (Dota "status resistance"), skill power (Dota "spell amplification"), skill range (cast range), haste
(cooldown reduction), splash autoattacks (cleave), crits, turn rate, day / night vision.
### Switchable features (all OFF by default — a map's `features`, or the lobby owner: Lobby → Features)

| Feature | Rule |
|---|---|
| Buyback | dead: pay 200 + 40 × level gold to come back at once; 5 min cooldown |
| Courier | buy anywhere: the item arrives after the courier's trip from the fountain (600 units / s) |
| Neutral items | jungle monsters may drop one (25 %), tier = 1 + minutes / 10 (max 4); one neutral slot |
| Scepter upgrades | item Sage Scepter upgrades the ultimate: +30 % damage, −20 % cooldown, +15 % size (`scepter_dmg_pct`, `scepter_cd_pct`) |
| Talents | ON by default in the Dota-like rule set only (game key `talents`): the talent tree of §7a |
| Invisibility | item Shade Blade: invisible 10 s (attacking / casting ends it); true sight: turrets (700), Sentry Lantern (900) |
| Glyph | the team's structures cannot be damaged for 5 s; 5 min cooldown |

### 7a. The talent tree [U-732] (champion maker tab "Talents"; engine: `src/game/champions/talents.cpp`, `src/game/mechanics/dota.cpp`)

Like Dota 2 (7.00 and later): four tiers of two talents. At level 10, 15, 20 and 25 the player learns ONE of the two
(it costs one skill point, like a Dota ability point); the pick stays for the whole match. From level 27 the other talent
of a tier can be learned too, one more each level (level 30 = all eight; like Dota 7.23+). Each talent gives a stat
bonus, a change of one skill, or both. In the match: the tree icon above the P skill (it glows when a talent can be
learned), hover = the whole tree, click it or press F (Options → Keys "Talent tree") = open, click a lit talent = learn it.
Bots learn theirs at once, the side that fits their role. The levels, the cost and the late level are rules
(`talent.level`, `talent.step`, `talent.points`, `talent.late_level`, see game-setup.md); where the tree is on: the game key
`talents` and Lobby → Features → Talents.

**Made talents.** A champion without own talents (every built-in and pack champion) gets a made tree, from its role and
its skills: tier 1 two role stats (e.g. Mage: elemental power / haste); tier 2 a stat or +20 % damage of its strongest basic
skill; tier 3 −20 % cooldown of a skill or more crowd control (+40 % length) / a bigger area; tier 4 +25 % damage or −25 %
cooldown of the ultimate, or a switch: the skill pierces, gets 2 charges or stuns for 0.5 s. A made talent always fits (it is
checked like an aspect). The own keys below replace one place; the other places stay made.

    talent1.left.health = 25000                          # a stat (names: §4): flat in hundredths (+250 HP) …
    talent1.right.attack_speed = +12%                    # … or "%" = 12 % more of that stat; one stat per talent
    talent2.right.change = w.dmg = +20%; w.cd_ms = -10%  # skill lines of §3 for ONE skill (P W E R T Y), ";" between them
    talent2.right.name = Burning Heart                   # the name the tree shows (no name = made from what it does)
    talent4.left = default                               # back to the made talent (a place the base champion had)

Order: `talent1` … `talent4` = level 10 … 25; `left` / `right`. A talent may have both a stat and a change. The skill lines
follow the aspect rules (one skill, never Q F G, it must change something); two learned talents of one skill both apply,
in tier order, after the picked aspects. A talent of this file with a problem refuses the file (`talent2.right: …`); one
copied from the base champion that no longer fits (its skill was replaced) becomes the made one. Check:
`./build/dump_content --check-champ <file>` (prints the eight, own or made) and `./build/dump_content --check-roster <pack>`
(every champion's tree: "talents N (M change a skill), with a problem 0").

### 3c. Aspects [U-680] (champion maker tab "Aspects"; engine: `src/game/loadout/aspects.cpp`)

The loadout's sixth part: every champion offers up to 6 aspects, the player picks 2 (saved per champion). An aspect changes
ONE skill the champion already has with the skill lines of §3 — never Q, F or G (they come from the loadout).

    aspect1.name = Wildfire Ring
    aspect1.desc = Blaze Ring is 30 % wider and lasts 1 s longer
    aspect1.change = w.radius = +30%; w.dur_ms = +1000      # ";" between the lines; numbers relative to the skill as it is
    aspect1.group = 1        # the same number (1-9): only one of them (variants of a skill); 0 = it stacks with all
    aspect2.change = w.if+ = hp_below 40 : damage 30        # if+ / stat+ = the skill's next free condition row / stat change
    aspect6.ultimate = 1     # needed (and allowed) only on an aspect of an ultimate: at most one per champion
    aspect3 = none           # empty a place the base champion had

Rules: at most 3 aspects per skill; every line changes the same skill; it must change something. The places the base
champion had come along; one whose skill this file replaces (`w = …`) is dropped. Two picked aspects of one skill apply in
their order (they stack). Check: `./build/dump_content --check-champ <file>` (prints the aspects) and
`./build/dump_content --check-aspects [-v] [<version>]` (every champion: 6 each for the built-in ones).

### 3d. Stacking: the same effect again [U-739] (champion maker page "Crowd control", section "Stacking"; engine: `src/core/status.hpp`)

ONE rule says what happens when an effect lands on a unit that already has the same effect: a stun, a slow, a burn, a shield, a
stat change, an area, an aura. It has two parts: the **same source** puts it again, **another source** puts it.

| Rule | What happens |
|---|---|
| `Usual` | the next level decides (below) |
| `Refresh` | one effect: its time starts again (even if shorter); the stronger value stays |
| `Extend` | one effect: the new time is added to what is left; the stronger value stays |
| `Add` | the values add up, at most `max_stacks` times one value (a stun, a root …: the times add up); the longer time stays. Damage over time, marks, damage reductions and spell shields of another source: each keeps its own entry |
| `Strongest` | only the strongest counts (no value: the longer time). Slows, hastes, blinds, fears, nearsight, shield break …: a strong short one and a weak long one stay side by side; the weak one takes over when the strong one ends |
| `Newest` | the newest replaces the older one(s) |
| `First` | the first stays; the new one is ignored (it still lands: it breaks a cast and shows in the recap) |
| `Never` | the new one does not land at all while one is on (as if immune) |

Keys (a skill's, `w.same_source = Refresh`; a part's, `part1.same_source`; an item's, `item.<name>.same_source`; a unit's,
`unit.<name>.same_source`):

| Key | Value |
|---|---|
| `same_source` | a rule above: the same source puts it again |
| `other_source` | a rule above: another source puts it |
| `max_stacks` | `Add`: at most this many stacks (0 = the usual: a bleed 5, a stat change its own `max`) |
| `source_is` | `Unit` (the unit that put it) or `Skill` (`Item` in an item file): the same skill / item of ANY unit counts as one source |
| `values` | how `Add` combines values: `Add` (the usual), `Multiply`, `MultiplyPct` (two +10 % = +21 %), `Diminishing` (two −50 % = −75 %) |

A skill's rule is for everything it puts (its crowd control, its second one, its self effect, its stat changes, its ally
effect, its areas, its aura). Each part left `Usual` comes from the next level, part by part:

    the skill's / item's own keys  →  the unit's keys (unit maker)  →  the game version's stack.<effect> lines  →  the game's table

The game's table (today's behaviour):

| Effect | Same source | Other sources | Notes |
|---|---|---|---|
| everything not below (Stun, Root, Silence, Slow, Haste, Fear …) | Strongest | Strongest | a stun again: the longer time stays |
| `Bleed` | Add (5 stacks) | Add | each source its own bleed |
| `Shield` | Add | Add | every shield adds to one |
| `Burn`, `FreezingDamage`, `Mark`, `DamageReduction`, `SpellShield` | Strongest | Add | each source its own entry |
| `stat` (stat changes for a time) | Add (up to its own max) | Add | each source its own change |
| `area` (two Fields of one skill overlap) | Add | Add | both hit |
| `aura` (Dota auras) | Add | Add | auras of two units add up |

Examples: two stuns of two units → the longer stays (Strongest); the same slow twice → the stronger value with the longer time;
two overlapping Fields of one skill with `same_source = First` → only the older one hits; a burn put again → Strongest (the
stronger, the longer time); two shields of one item with `same_source = Never` → the second does not land. The tooltip (hold
Alt) shows one line, e.g. *Stacking: same source refresh, other sources strongest wins*. The old keys still load: `cc_rule`
1 = `Extend`, 2 = `Refresh`; `fx_stack`, `fx_reapply`, `fx_source` → the keys above.

### 3e. "Not been … for a time" [U-740] (conditions; engine: `src/game/mechanics/conditions.cpp`)

Two conditions for every condition row (`if1` … `if4` of a skill, a part, a passive's `refuse` rows, an aspect's `if+`):

| Condition | Passes when |
|---|---|
| `me_not_been <event> [ms]` | I have not been / done `<event>` for more than `ms` (none: 5 000; never at all passes too) |
| `not_been <event> [ms]` | the same for the target |

| Event | What it is |
|---|---|
| `combat` | hurt something or was hurt (as `fighting`): `me_not_been combat 5000` = out of combat for 5 s |
| `damaged` | took damage (any source; a hit a shield ate too) |
| `attacking` | damaged an enemy (skills and autoattacks) |
| `autoattacking` | made an autoattack |
| `cc` | carried crowd control from another unit (the time counts from when the last one ended) |
| `casting` | cast a skill |
| `moving` | walked |
| `using_item` | used an item's active |
| `healed` | was healed (health went up; not regeneration) |
| `hit_by_water`, `hit_by_earth`, `hit_by_fire`, `hit_by_air` | took damage of that element (its sub-elements too: ice, lava, lightning …) |

    p.if1 = not me_not_been damaged 4000 : refuse    # a passive that works only after 4 s without damage
    w.if1 = not_been damaged 3000 : damage 30         # +30 % on a target nobody hurt for 3 s
    q.if1 = me_not_been cc 6000 : cc_time 50          # +50 % crowd-control time when I was free of it for 6 s

Items: `item.<name>.quiet = <event> [ms]` (item maker: "Its stats count only while not been"): the item's stats count only
while its carrier has not been `<event>` for that long (out-of-combat boots: `quiet = combat 5000`); `none` = always.

## 8. Game versions with mods (`versions/<name>/version.txt`)

`mods = lol` switches on content that exists only in that version (items with `.mod = "lol"`: Arcane Codex,
Hollow Wand, Void Lens → version `lol-mod`). The version's own assets live in `versions/<name>/pack/` (a resource
pack used only while the version is active); `resource_pack = <name>` links a pack from `resourcepacks/` too.

Aspects [U-680]: `aspect.<champion>.<aspect name>.<key> = value` with the keys of §3c (`name desc change group ultimate`,
`removed = 1`); `aspect.<champion>.<new name>.place = new` adds one in a free place (6 at most). All of them are checked when
the version loads. `allow.aspects = 0` (or a map's `allow.aspects 0`) switches aspects off: nobody's picks do anything.

Stacking [U-739]: `stack.<effect> = <same source> <other sources> [max stacks] [Unit / Skill] [values]` changes the game's table
of §3d for one effect (a status name `Stun`, `Slow`, `Burn` …, or `stat`, `area`, `aura`), e.g. `stack.Stun = Refresh Never`,
`stack.Slow = Strongest Add 3 Skill Diminishing`. Not inside a patch.

## 9. Resource packs in order (Options → Graphics)

Switch packs on and order them (^ / v). Like Minecraft: for the same file, the pack HIGHER in the list wins. After
your packs come the game version's pack, the map's pack and `default`.

## 10. Models, skins and animations (`.glb`)

[U-667] A champion's model is one 3D file, `resourcepacks/<pack>/models3d/<champion>.glb` (glTF binary: Y up, metres, the origin at the
middle of the feet, the front looking along +Z, one base-colour texture, one skin with its animations by the names below; the rules:
docs/RENDER3D.md section 5). Far away the game draws `<champion>_lod.glb` (the same skeleton, fewer triangles). A skin's model is
`models3d/<champion>__<skin>.glb` (two underscores; `<skin>` = the skin's folder, `resourcepacks/<pack>/champions/<champion>/skins/<skin>/`
with its `splash.png`, `icon.png`). Made by `tools/art/art_models.py` (from the champion's art), `tools/art/skin_models.py` (a recoloured
skin) or the champion maker (a .glb, or Blender builds one from a
picture or another 3D file).

Animation keys the game asks for (a model needs only `idle`; a missing key falls back step by step):

| Key | When | Falls back to |
|---|---|---|
| `idle`, `idle2` | standing | — / `idle` |
| `walk`, `run` | moving / moving with a speed buff | `idle` / `walk` |
| `dash` | dragged by its own dash | `run` |
| `attack`, `attack2`, `attack3`, `crit` | autoattacks (alternating), a critical hit | `attack` → `idle` |
| `cast`, `cast_<p q w e r t y>`, `cast_w1` … `cast_w3` | casting; per skill; per multicast stage ([U-763] any key's multicast skill: `cast_q1`, `cast_y2` …; the server marks a multicast cast in `NetUnit::cast_stage`) | `cast_w` → `cast` → `idle` |
| `death`, `recall`, `channel` | dead / recalling / channelling | `idle` / `channel` → `idle` |
| `emote_laugh` `emote_taunt` `emote_dance` `emote_joke` `emote_wave` `emote_cheer` | emotes | `emote` → `idle` |
| `stunned` `frozen` `airborne` `flying` `swim` `silenced` `blinded` `bloodbent` `burning` `slowed` | effects on it | `idle` |
| `form_<any key>` | the same while transformed (e.g. World Ender) | the key without `form_` |

Place the contact pose at 42% of an attack clip. The renderer times the approach to the server's windup and advances into recovery when the server releases the attack. Keep the feet at the origin across clips. A single-image GLB can use a sibling `<model>.detail.png` with the same UV layout. Its embedded image remains the fallback. A matching `<model>.takes` library adds source clips to the lobby preview. The loader is in `src/render3d/motion_library.hpp`.

### Grounding and movement

The renderer measures foot travel in the model and advances the pose by the distance the unit actually moves. To override a measured value, place a text file called `<model>.gait.txt` next to the GLB. A slot line gives the metres covered by one complete loop before scaling. Include every step in a long recording. A zero distance plays by time without footfalls, which suits hovering. The optional third field selects another embedded clip or a named entry in the local motion library. A missing take leaves the original slot in place.

```text
ground -0.02
walk 2.40
run 3.80 Source / Run_Fwd
form_walk 0
form_run 0 form_walk
```

`ground` is the vertical correction in metres. It moves only the rendered mesh. Existing collision, aim and pickup rules remain in force. A skin can have its own file beside its model.

### Fitting the visible body

If a rig's idle body is too small or large in the world, put a single optional line within the first 16 lines of its `<model>.gait.txt`.

```text
rig_fit 1.25 0.38 1.51 1.33
```

The four values are a uniform scale (0.25–4), a picking radius (over 0 to 5 m), the top of the body (over 0 to 8 m) and the idle head joint’s Y coordinate (0–8 m). Measure these coordinates on the first posed idle frame in unscaled model metres, before applying `ground`. Use the body without held weapons or wings. A head coordinate of zero keeps the top fixed for rigs without a useful head joint. In this example the head marker follows the joint with 0.18 m of clearance before scaling. Missing or invalid settings keep the legacy dimensions.

The fit follows the selected champion rig. It multiplies the model scale and growth applied by the game. Keep the existing stride distances and ground correction in the model's original units. The match renderer scales them together with the rig. The picking radius is a visual aid for cursor selection and has the gameplay reach as its lower bound before the usual picking multiplier. It does not change hit detection, walking collision, attack ranges or server stats.

### Animation overrides

A sibling `<model>.clips.txt` assigns a named take to an action, one pair per line. For example, `cast_w Source / Spell2_Throw` plays the throw instead of the pickup. Slots include `cast_q`, `cast_q2`, `attack`, `attack2`, `attack_empowered`, `crit`, `dash` and `recall`. Prefix the slot with `form_` for a transformation. The loader checks the joint list against that model's `.takes` library. A missing clip or incompatible skeleton keeps the embedded action. Keep the GLB, its detail map, takes, gait and overrides together when switching to another body.

## 11. Cast triggers and duelist profiles

- `p.proc = 11` fires on cast. `proc_every` can count casts. `cd_reset_if = 7` applies the configured cooldown reset on cast.
- `q.cc_sweet_only = 1` restricts control to the sweet zone. A `q.sweet_pct` of zero lets the whole shape deal the same damage.
- `p.duelist_era` defaults to 0. Profiles 308, 511, 705 and 812 use a shared third-hit counter and a 500 ms W toggle that preserves a pending attack. The remaining profiles are 813, 903, 909, 914, 1102, 1317, 1412 and 2601. They select different charge, healing, transformation and revival rules. For example, 909 requires a takedown during the transformation to enable revival. From 914 onward the transformation grants no revival. Pair each profile with its own skill definitions and leave `p.revive = 0` to avoid stacking revival effects. See `src/game/mechanics/duelist.cpp`.
