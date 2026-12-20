# Maker coverage: can everything be set? [U-718]

What the game READS (every key of a champion file, an item, a unit line, a map file / version line and a loadout line) against what the five makers
(champion, map, item, loadout, unit) can SET with a widget: a slider, a toggle, a dropdown, a list of picks or a typed field of its own. A key counts as set
when it has its own widget, or when the maker lists it from the game's own table (so the table and the maker cannot drift apart).

Method: the key lists come from the game's parsers and tables (`src/game/champions/custom.cpp`, `src/game/item_keys.hpp`, `src/game/versions.cpp`,
`src/game/match/map_file.cpp`, `modes.cpp`, `pipeline.hpp`, `mobs/objectives.hpp`, `mobs/unit_tweaks.hpp`, `game_rules.hpp`). "Before" is the same count on the base commit
`07da1e7f`. A champion key is counted by its name appearing as a widget key in `champion_maker.cpp` (a name check, not a click-through of every page: the pages that
share a name, such as `colour` and `vis.colour`, are checked by prefix as well). Numbers in the widgets can also be TYPED beyond the bar (the game's parser clamps them).

## Summary

| Maker | Keys the game reads | Settable before | Settable now | Still not settable |
|---|---|---|---|---|
| Champion maker (skill keys and champion keys) | 536 (+ 16 families of prefixed keys) | 486 | 520 | 0 of the current keys; 16 older spellings are read by the game and kept by the maker, the newer key's widget overrides them |
| Item maker (`item.<name>.<key>`) | 180 (+ every stat name and `pct_<stat>`) | 54 | 180 | 0; the text `info` cannot hold a `#` (the file's comment mark) |
| Unit maker (`unit.<name>.<key>`) | 28 | 21 | 28 | 0 |
| Map maker (map file and version lines, 3 levels) | 1226 | 696 | 1226 | five more placement groups now editable (see below) |
| Loadout maker (`setup.<kind>.<name>.<key>`) | 45 | 43 | 45 | `aspect.*` lines (no maker owns them) |
| Game loadouts (lobby, "Save the current as mine") | 9 fields | 8 | 9 | 0 |

## Still not settable, and why

1. Champion: the older spellings of keys `cc_rule`, `cd_reset_mark`, `fx_reapply`, `fx_source`, `fx_stack`, `hold_max`, `hold_ms`, `hold_pct`, `isolated`, `isolated_cc`, `isolated_pct`, `isolated_range`, `mark_dash`, `pin_ms`, `refund_ms`, `refund_on`. The game still reads them (they became condition rows, the empower keys, the cooldown reset,
   the stacking rule or the wall slam), the maker keeps them in the file as they are, and the widget of the newer key writes the newer key, which wins (later line).
2. Champion: `model.*` lines are not read by the game (only by `tools/art/make_models.py`); the maker keeps them untouched and has its own model rows.
3. Map copies now keep buildings, Smite camps, breakable props, ritual sites and teleporters. Rotation and layout scaling move these groups with the terrain.
   Open **Objects → Temple and Smite** to edit these groups separately from the main jungle. The 3D preview shows neutral buildings. The game uses Smite placements when their mechanics are enabled.
   Optional EMAP1 lines use `place.decor x y air_temple`, `place.smite_spot x y mirrored camp name`, `place.prop x y kind`,
   `place.smite_site x y` and `place.teleporter x y`. Each group accepts up to 64 entries. Mirroring is 0 or 1. Prop kinds 0–3 are pot, vase, crate and stash.
   Older readers ignore these lines. Maps previously saved without the objects stay as saved. Unknown lines and `balance.<champion>` rows survive editing,
   including repeated keys. Only mode presets apply balance rows.
4. Mode numbers on maps and both version levels now distinguish explicit values from inheritance. **Set** writes the displayed game default, even when
   a lower level sets a different value. Editing a number also sets it. **Unset** removes the line and restores inheritance. For example, a map can grant
   900 starting gold and a version can override that with the game default of 500. Unsetting the version override brings back 900.
   Conditional `[patch …]` blocks stay separate from the version controls.
5. Loadout: `aspect.<champion>.<aspect id>.<key>`, `champion.*` and `skill.*` version lines are patches of the champions in the roster ([U-769] none is built in): they belong to no one of the five makers.
6. Item: the `info` text cannot contain `#`; numbers beyond a key's own limit are clamped by the game as before (the widgets show the limit).

## How it was checked (numbers)

- Builds: clang `build/` and GCC `build-gcc/` (341 steps) of the whole project, 0 errors. The only warnings in the files this work touched are on older lines (by `git blame`: `map_maker.cpp` range-for copies, `versions.cpp` and `draw.cpp` missing initializers); the base commit was not built with GCC to compare.
- Champion text model: 93 `.champ` files (22 own + the Avatar Legends pack) through `draft_from_text` then `draft_text`: 10 065 lines, 0 lost or changed.
- Champion keys: 42 key/value rows written the way the maker writes them (34 new skill and champion keys, edge values) parsed by `parse_champion_text` and read back: 42 / 42.
- `dump_content --check-roster avatar_legends`: 166 champions (73 built-in, 22 own, 71 pack), 0 refused; `--check-champ` on every `custom_champions/*.champ`: 22 / 22.
- Items: every one of the 159 table keys set, read back, negative values, a bad value refused, beyond-range value clamped: 159 / 159; all 171 `ItemDef` fields have a key.
- Maps: 613 checks (every built-in map through the map blob and back, 258 mode numbers, 15 lists, shop / boss / object lines, unit lines, variants, epic lines, the 14 game keys, extra lines kept): 0 failed.
- Version files: the 9 `versions/*/version.txt` (89 lines) through `VersionDoc` load and save for every prefix the makers use (item. setup. unit. map. rule. allow. epic. variant.): 0 lines lost.
- Screenshots (960 px) of the item, map (objects, settings), champion (champion tab, three skill pages), unit and loadout makers: the new rows draw and fit. NOT photographed: the lobby's new description field (it needs the full game client and a lobby).
- Not checked: clicking each of the 1 200+ map rows by hand; only the file round trips and the tables prove them.

## Champion maker

Keys read by `parse_champion_text`: 536 by name. Settable now: 520. Older spellings (kept, see above): 16.

Prefixed families (each has its own section, page or tab in the maker): `part1-4.*`; `form.*`; `evolved.* / evolved2.* / evolved3.*`; `combo1-6.*`; `learned.* / learned_rank.*`; `talent1-4.left|right.*`; `rule.*`; `own.*`; `model.* (not read by the game)`; `autos.* / autos2-4.*`; `aspect1-N.*`; `vis.*`; `stage*`; `prog*`; `key*`; `if1-4`.

Added by U-718 (34 keys; before they could only be written in a text editor):

```
champ_stack_double champ_stack_hi champ_stack_key champ_stack_lo champ_stack_ms champ_stacks coin_name colour dark
dent empower_crit empower_heal follow heal_champ heal_champ_ad innate interrupt leap_dr leap_ms lvl_at lvl_cd_ms
lvl_revive_hp monster_pct return_pct revive_stacks shard shard_cd_pct shard_dmg_pct surf turn_cc turn_cc_ms turn_pull
twist twist_in
```

Where they are: skill pages `Numbers > Timing` (lvl_at, lvl_cd_ms), `What it is > Aiming and casting` (interrupt), `Crowd control > Zones, brush and traps` (follow, twist, twist_in),
`Terrain & resources > Walls` (dent), `Movement & objects` (surf), `Movement & objects > Vanish, enter, revive` (revive_stacks, lvl_revive_hp),
`Attacks & states > Empowered autoattacks` (empower_heal, empower_crit, monster_pct), `Marks, summons, evolution > Recast, splits, bounces, returns` (return_pct, turn_cc, turn_cc_ms, turn_pull),
`Projectile > Dashes` (leap_ms, leap_dr, heal_champ, heal_champ_ad), `Dota & Smite > Avatar Shard` (shard, shard_dmg_pct, shard_cd_pct),
`Ranks & passive > Champion stacks` (champ_stacks, champ_stack_ms, champ_stack_key, champ_stack_lo, champ_stack_hi, champ_stack_double); tab `Champion > What it is` (dark, innate, colour, coin_name; avatar).
Every slider takes a typed number far beyond its bar (the parser clamps it to the key's own limit). A mask row with many names (`interrupt`: 16) gets as many button rows as it needs.

All keys settable now:

```
aa_reset absorb_pct ad agility agility_per_level aim air_use ally ally_cc ally_cc_ms ally_cc_val ammo ap
applies_on_attack arcane at_full attach attach_range attach_share attack attack_bolts attack_per_level attack_range
attack_speed attr aura auto_heat auto_look auto_mode auto_mode_ms avatar avenge bailout_ms ball barrier barrier_blocks
barrier_elems base base_dirs bend_loss_ms bend_strength body bonus_ad borrow borrow_ms borrow_pct bounce bounce_range
brittle_pct buff_attack_pct buff_heal_pct burns_ground burrow bush_ms camo_r carry_ms cast_ms casts cc cc2 cc2_ms
cc_groups cc_ms cc_ms_rank cc_sweet_only cc_val cc_val_rank cd_ms cd_rank cd_reset_if cd_reset_ms cd_reset_pct
cd_reset_slots cd_reset_window_ms chain_count chain_pct chain_range chakra champ_stack_double champ_stack_hi
champ_stack_key champ_stack_lo champ_stack_ms champ_stacks chance1 chance1_on chance2 chance2_on chance_off
charge_cc_full charge_dmg_pct charge_gap_ms charge_ms charge_on charge_range_pct charge_up_ms charges clone
coin_last_hit coin_name coin_takedown coins_on_kill collects collision_size colour comet control copy_elem_ms cost
cost_first cost_rank crit crit_pct crits cuts_bushes cycle_ms dark dash_terrain dash_units decay decay_ms defence
delay_ms dent desc destroys_trees devour devour_ms disguise_ms dispel dmg dmg_pct dmg_rank dmg_type drain_pct draw_cap
draw_ms draw_speed drop_ahead drop_buff drop_buff_ms drop_buff_val drop_fly_ms drop_heal_pct drop_ms drop_pick
drop_radius drop_refund_ms drop_solid drowsy_slow dur_ms dur_ms_rank echo_ms echo_pct echo_pop effect elem_all
elem_all_pct element elemental_defence empower_cc empower_crit empower_dmg empower_heal empower_hits empower_max
empower_ms empower_pct empower_range empower_skill_ms empower_skill_pct empower_skill_size empower_skills
empower_slots enter env_bend ep ep_per_level evolve execute_pct execute_sweet f fill flash follow forge forge_anywhere
form.look form.size form.stats fps frames free_cast from from_water full_moon_only full_ms full_pct g geo giant glow
gold_give gold_own grant_ms grapple grapple_speed grit_pct grit_use ground ground_elem ground_elem_ms ground_mark
ground_ms ground_ms_rank ground_radius group groups guard_pct guard_range heal_champ heal_champ_ad heal_taken_pct heat
high_from high_pct hit hit_gap_ms hit_pct hitbox_size hits hits_bushes hits_walls hp hp_per_level immune_less_ms
immune_min_ms immune_ms innate inner intelligence intelligence_per_level interrupt item_stat key key_count key_loop_ms
keys kick kick_bodies kick_pct kick_up_ms kind knock knock_from knock_rank label land_ms land_radius leap_dr leap_ms
level lift_beside light light_ms line_length lock_ms lock_slots lvl_at lvl_cd_ms lvl_revive_hp mage mana_burn
mana_burn_pct mark mark_dmg_pct mark_ms mark_pop mark_pop_heal mark_pop_hp mark_pop_lvl mark_sides mark_trigger
mark_use max_stacks meet melee mode model_scale model_size momentum_ms momentum_pct monster_pct move move_speed
move_while_attacking multicast_max multicast_pct name needs needs_range no_dash on_attack_pct outcome particles
pass_on_kill pass_units pass_walls passenger_cast passenger_range passengers passive passive_desc path_ms path_use
pct_current_hp pct_max_hp pct_missing_hp pellets per_auto per_cast per_skill_hit per_takedown period_pct phase_ms
pickup_at pickup_max pickup_ms pierce pin_range poly pop_recast popup portal proc proc_cc proc_cc_ms proc_cd_ms
proc_counts proc_dmg proc_every proc_heal_ally proc_heal_max_hp proc_heal_pct proc_hp_pct proc_pct_max_hp
proc_ready_range proc_same_target proc_shield proc_shield_ally proc_window_ms prog_reset_ms project_ms project_sight
pull pull_to puppet quench r radius radius_rank range range_add range_pct range_rank reach_height recall_drops
recast_ms replaces resource resource_max resource_regen restore_bending return_pct returns reveal_all_ms reveal_ms
revive revive_hp_pct revive_ms revive_stacks role roll_cc roll_hi roll_lo scale scepter_add scepter_cd_pct
scepter_dmg_pct scepter_skill seek_haste seek_pct seek_who self self_cc self_cc_ms self_cc_val self_root_ms
sensed_target shape shard shard_cd_pct shard_dmg_pct sheet shield_break shroud size size_bonus skill sleep_delay_ms
snow_bend source_first source_is speed spirit_return splash_pct splash_radius split split_deg split_pct split_range
spread stack stack_size stat1 stat2 steal steal_ms steal_once steal_to stealth stealth_leap stealth_ms stealth_rules
stealth_wait_ms steer_turn stop_on strength strength_per_level style_max style_ms style_need style_pct sub sub2
sub2_pct summon summon_ai summon_atk summon_elem summon_every_ms summon_hp summon_look summon_move summon_ms
summon_pct summon_reach surf sweet_from sweet_heat sweet_pct sweet_size sweet_zone target_side targeted team_radius
teleport tether_ms tether_radius through_walls tick_ms trail trail_ms trap_arm_ms trap_hidden trap_hits trap_limit
trap_ms true_pct true_sight true_sight_ms true_sight_sees turn_cc turn_cc_ms turn_pull turns_caster twist twist_in
unavoidable unavoidable_cc untargetable_ms upgrade_cd_pct upgrade_cost upgrade_max upgrade_pct values vanish_ms
vanish_range veil veil_haste w wall_cc wall_cc_ms wall_dmg_pct wall_hit_pct wall_hp wall_hp_rank wall_level wall_pct
wall_segs wall_thick ward who width width_rank window_ms xp_keep_pct xp_on_hit xp_pct zone
```

## Item maker

One table (`src/game/item_keys.hpp`, 159 rows) is read by the parser (`versions.cpp item_line`) and drawn by the maker, in 12 folds, so a key cannot exist in one and not the other.
Hand keys with their own rows: name, removed, for_range, group, limit, active, passive, stack_key, use_stat1, use_stat2, use_stat3, quiet, aura, mech, not_with, from; stacking rule: same_source, other_source, max_stacks, source_is, values. Any other stat by its name and `pct_<stat>`: the "Any other stat" row.

| Where in the maker | Keys | Kind |
|---|---|---|
| (by hand) | 6: cost active_cd_ms unique ghost mythic consumed | table |
| What it gives | 46: health attack elemental_power defence elemental_defence attack_speed move_speed move_speed_pct elemental_haste non_elemental_haste cast_speed skill_speed skill_width skill_length skill_range skill_radius elemental_lethality elemental_penetration tenacity cc_amplify lifesteal omnivamp spellvamp grievous_on_hit crit_chance crit_damage arcane_power martial_power skill_amp on_hit_dmg on_hit_max_hp resist_water resist_earth resist_fire resist_air slow_resist slow_resist_ice wall_damage wall_damage_stone wall_damage_ice wall_damage_metal model_size true_sight unit_collision attack_while_moving scepter | table |
| Where it is sold | 16: section replaced_in feature mod classic_only mode_only secret unsellable level_req carry_max role era_kind era_min era_max eras start_with | table |
| Its use (key) | 12: skill use_ms use_heal use_shield use_mana use_haste use_slow use_damage use_dmg_atk use_radius use_blink use_cleanse | table |
| Dota-like passive | 4: pv pv2 pms prange | table |
| Stacks | 5: stack_value stack_max stack_on stack_ms stack_reset | table |
| On hit, skills, low health | 24: on_hit_slow on_hit_cur_hp on_hit_shred skill_slow blade_dmg blade_atk blade_ap blade_cd_ms blade_slow blade_magic low_hp_pct low_hp_shield low_hp_shield_pct low_hp_cd_ms reflect_pct reflect_grievous aura_dps bolts bolt_pct bolt_range phantom_every crack crack_leth crack_cd_ms | table |
| Revive | 4: revive revive_ms revive_hp_pct revive_cd_ms | table |
| Minions, monsters, gold | 9: vs_minion vs_monster vs_monster_pct monster_vamp monster_burn income glean_gold glean_kills glean_bonus | table |
| Wards and sweeping | 10: ward recharge_ms recharge_lv18_ms refill sweep_ms sweep_r sweep_r18 sweep_sees sweep_point sweep_disables | table |
| Jungle, roles, quests | 9: jungle pet smite_variant enchant quest_gold quest_to riches smite_uses quest_up | table |
| Charges and drops | 6: charges drop dropped aegis shard courier | table |
| Forging, evolving, texts | 8: upgrade masterwork evolve_to evolve_level evolve_stacks evolution icon info | table |
| basics / by hand | 21: name removed for_range group limit active passive stack_key use_stat1 use_stat2 use_stat3 quiet aura mech not_with from same_source other_source max_stacks source_is values | hand |

## Unit maker

28 keys per unit: hp attack defence elemental_defence move_speed attack_speed attack_range size body skill1 skill2 skill3 respawn gold xp sight leash give_up aggressive collision post_mitigation_pct post_mitigation_taken_pct post_mitigation_block same_source other_source max_stacks source_is values.
Before: 21 (the 8 stat numbers, body, collision, three post-mitigation numbers, the stacking rule, three skills). Added: respawn, gold, xp, sight, leash, give_up, aggressive.

## Loadout maker

- `keystone`: name desc removed stat pct value effect impact place
- `tree`: name desc theme removed place
- `node`: name removed stat pct value place
- `shard`: name removed stat pct value place
- `rune`: name removed stat pct value place
- `quint`: name removed stat pct value place
- `mastery`: name removed stat pct value max_rank place
- Added by U-718: keystone `effect` (which of the game's effects) and `impact` (what the post-game screen counts); `value` also below zero and any typed number (written with `=`).
- Game loadouts (lobby): name, version, map, packs, mode, systems, features, description, parts; the description is new (a text field under the name).

## Map maker

The rules widgets exist at three levels with the same rows: this map (the map file), a game version for every map (`map.*.<key>` and the version's own lines) and a game version for this map (`map.<id>.<key>`).

| Group | Keys | Before | Now | Widgets |
|---|---|---|---|---|
| Map file lines (`.emap`) | 48 | 39 | 48 | the map editor, objects, lanes, the Dota-like places, objective places, pack folder, unknown lines kept |
| Map scalars (sky, vision, swamps, volcanoes, runes, elevation ...) | 19 | 19 | 19 | sliders, toggles, dropdowns |
| `rule.<key>` rule values | 380 | 380 | 380 | sliders from `kRules` |
| `allow.<name>` | 258 | 258 | 258 | on / off / unset list |
| Mode numbers (`kModeKeys`, 23 blocks) | 258 | 0 | 258 | one slider per number, in blocks |
| Mode lists (`kModeListKeys`) | 15 | 0 | 15 | a number list per key |
| Shop / boss / object lines | 6 | 0 | 6 | token lists and an object list |
| Game keys (loadout.parts, champions, hud.stats, tooltip.stats, stats.system, hitbox.system, turn.system, hitbox.collision, turret, fountain, nexus, homeguard, spawns, minions) | 14 | 0 | 14 | dropdowns, token lists, setup-part choices |
| Unit lines in a map (`unit.<name>.<key>`) | 28 | 0 | 28 | a unit picker, a key picker and a value |
| Variants (`variant.<asset id>`) | 1 | 0 | 1 | a list of variant orders |
| Epic objective numbers (`epic.<objective>.<key>`) and `rule.epic_era` | 199 | 0 | 199 | a slider per number, an era dropdown |
| **Total** | **1226** | **696** | **1226** | |

Key names by group:

```
map file lines: id name desc pack team_size base fountain nexus pole portal spirit_island lane structs nexus_turret camp aggro_camp buff_camp dark_spirit storm secret_shop shrine rune_power rune_bounty rune_wisdom storm_radius storm_every_ms swamp volcano objective epic spot epic_islands exact_terrain turn_for_team melee ranged siege_every first_ms period_ms ground_picture features cells roshan_pit tormentor watcher outpost lotus_pool side_shop
new in the map file: pack shrine objective roshan_pit tormentor watcher outpost lotus_pool side_shop
scalars: classic_recall sky_events day_night day_seconds vision_pct vision_shape skills_hit_structures swamps swamp_size volcanoes volcano_size eruptions eruption_every_s rain_water rune_power_s rune_bounty_s rune_wisdom_s elevation elevation_era
shop / boss / object: shop.deny shop.allow shop.extra shop.start boss.monster object
game keys: loadout.parts champions hud.stats tooltip.stats stats.system hitbox.system turn.system hitbox.collision turret fountain nexus homeguard spawns minions
mode lists: economy.respawn_s capture.speed round.level round.gold round.damage augment.rounds augment.rarity anvil.rounds anvil.kind augment.at_min brawlers.upgrade brawlers.attack brawlers.health pick.summoners match.structure_hp_pct
```

Mode numbers (block by block, in the order of the map maker):

```
block  0: economy.start_gold economy.start_level economy.passive_gold economy.passive_gold_ms
block  0: economy.passive_gold_from_ms economy.passive_xp economy.passive_xp_ms economy.xp_pct economy.minion_gold_pct
block  0: economy.kill_gold_pct economy.near_minion_gold economy.near_minion_radius economy.respawn_pct
block  0: economy.level_cap economy.team_share_pct economy.kill_bounty shop.recall shop.recall_ms shop.buy
block  0: shop.fountain_regen shop.base_gates_ms shop.no_wards economy.respawn_base_ms economy.respawn_level_ms
block  1: match.structures match.minions match.jungle match.win match.time_limit_ms match.survive_team match.teams
block  1: match.team_size showdown.kills showdown.cs showdown.turret match.camps_first_ms match.group_ms
block  1: match.lane_push match.unstick
block  2: pick.mode pick.offers pick.third_pct pick.rerolls pick.loadout
block  3: capture.ms capture.style capture.radius capture.revert_ms capture.interrupt_ms capture.two_step
block  3: capture.minions_capture capture.shoot capture.shoot_damage capture.shoot_range capture.shoot_ms
block  3: capture.unlock_ms capture.seal_ms capture.reward_gold capture.vision capture.minions capture.minion_ms
block  3: capture.minion_melee capture.minion_super capture.buff_style capture.buff_speed_pct capture.buff_heal_pct
block  3: capture.buff_gold capture.buff_damage_pct capture.score capture.team_play capture.fog_seen
block  4: score.start score.drain score.kill score.kill_floor score.race score.target score.race_kill
block  4: score.race_kill_buffed score.race_boss
block  5: quest.first_ms quest.repeat_ms quest.damage quest.mark_pct quest.mark_ms
block  6: pad.heal_missing_pct pad.heal_max_pct pad.heal_flat pad.heal_flat_level pad.heal_beam_ms
block  6: pad.heal_beam_radius pad.heal_beam_pct pad.heal_respawn_ms pad.heal_first_ms pad.heal_first2_ms
block  6: pad.speed_pct pad.speed_ms pad.wisp_missing_pct pad.wisp_speed_pct pad.wisp_speed_ms pad.wisp_respawn_ms
block  6: pad.wisp_first_ms pad.wisp_flat pad.wisp_flat_level pad.wisp_mana pad.wisp_mana_level pad.wisp_speed_fade
block  6: pad.core_shield pad.core_shield_level pad.core_ms pad.core_proc pad.core_proc_ms pad.core_respawn_ms
block  6: pad.core_channel_ms
block  7: aura.haste aura.summoner_haste aura.tenacity aura.move_speed aura.ooc_move_speed aura.mana_regen
block  7: aura.cost_pct aura.health_cost_pct aura.heal_others_pct aura.shield_pct aura.far_damage_pct aura.far_range
block  7: aura.structure_pct aura.attack_speed aura.cd_pct aura.heal_embargo aura.minion_aoe_pct aura.melee_defence
block  7: aura.balance aura.health_pct
block  8: boss.first_ms boss.respawn_ms boss.buff_ms boss.ghost_ms boss.minion_pct boss.minion_radius boss.fear_ms
block  9: snowball.force snowball.range snowball.cd_ms snowball.width snowball.damage snowball.damage_level
block  9: snowball.reveal_ms snowball.recast_ms snowball.dash_speed snowball.refund_pct
block 10: pups.treats pups.treats_max pups.turret_treats pups.split_at
block 11: round.shop_ms round.shop_short_ms round.combat_ms round.end_ms round.health round.reset round.dummy
block 11: round.winners
block 12: ring.start_ms ring.close_ms ring.pause_ms ring.radius ring.min_radius ring.steps ring.damage_pct
block 12: ring.damage_grow ring.grievous ring.char ring.whole_map_ms
block 13: lotus.hp lotus.first_ms lotus.respawn_ms lotus.heal_pct lotus.shield lotus.shield_ms lotus.mana_pct
block 13: lotus.refund_pct cone.first_ms cone.respawn_ms cone.knock pillar.form_ms pillar.damage_pct pillar.knock_ms
block 13: gate.travel_ms gate.cd_ms cannon.vanish_ms cannon.range cannon.range_late cannon.shield cannon.shield_level
block 13: cannon.damage cannon.damage_level cannon.knock_ms cannon.cd_ms
block 14: augment.choices augment.max augment.rerolls augment.offers_max anvil.choices
block 15: events.every_ms events.jitter_ms events.warn_ms events.first_ms events.length_ms events.mask events.gold
block 16: onfire.kills onfire.burn onfire.cd_pct onfire.taken_melee onfire.taken_ranged onfire.bounty
block 16: onfire.bounty_team
block 17: sudden.at_ms sudden.end_ms sudden.golem_hp sudden.golem_attack sudden.respawn_ms
block 18: brawlers.shell_ms brawlers.kill brawlers.assist brawlers.epic brawlers.cost
block 19: ascend.claim_ms ascend.health ascend.health_level ascend.power ascend.power_level ascend.pen_pct
block 19: ascend.haste ascend.heal_cut ascend.return_ms ascend.knock
block 20: star.pull star.pull_missing star.radius star.no_death star.points
block 21: waves.every_ms waves.count waves.grow waves.boss_at waves.team doom.damage_pct doom.xp_pct doom.player_haste
block 22: book.offers book.pick_ms book.cd_ms book.swap_first_ms book.swap_every_ms book.swap_gold book.swap_bonus
```

Epic objective numbers:

```
drake.on drake.first_ms drake.respawn_ms drake.pool drake.second_differs drake.rift_at drake.soul_at
drake.cap_per_kind drake.slayer drake.slayer_set drake.soul_set drake.team_gold drake.team_gold_level drake.gold
drake.xp drake.xp_level drake.comeback_pct drake.grudge_pct drake.breath_pct drake.knock drake.level_min
drake.level_max drake.hp drake.hp_level drake.ad drake.ad_level drake.armor drake.armor_level drake.mr drake.mr_level
drake.stone_hp_pct drake.bounty elder.on elder.after_ms elder.at_ms elder.respawn_ms elder.mode elder.buff_ms
elder.burn_min elder.burn_max elder.burn_ms elder.execute_pct elder.execute_ms elder.level_min elder.hp elder.hp_level
elder.ad elder.gold elder.team_gold elder.team_xp elder.bounty baron.on baron.first_ms baron.respawn_ms
baron.telegraph_ms baron.forms baron.level_min baron.hp baron.hp_level baron.ad baron.ad_level baron.every_nth
baron.corrosion baron.corrosion_cap baron.buff baron.buff_ms baron.ad_min baron.ad_max baron.ap_min baron.ap_max
baron.regen_hp_pct baron.regen_mana baron.recall_pct baron.aura baron.gold baron.team_gold baron.team_xp baron.bounty
grubs.on grubs.first_ms grubs.respawn_ms grubs.despawn_ms grubs.count grubs.hunger_at grubs.stacks_max grubs.level_min
grubs.hp grubs.hp_level grubs.ad grubs.ad_level grubs.mites grubs.mite_ms grubs.mite_hp grubs.mite_hp_level grubs.gold
grubs.xp grubs.touch_min grubs.touch_max grubs.touch_ms grubs.hunger_cd_ms grubs.mite_turret_pct grubs.bounty
herald.on herald.first_ms herald.despawn_ms herald.respawn_ms herald.spawns herald.mode herald.level_min herald.hp
herald.hp_level herald.ad herald.ad_level herald.hit_pct herald.eye_pct herald.eye_closed_ms herald.eye_gap_ms
herald.eye_min_hp herald.gold herald.xp herald.pickup_ms herald.hold_ms herald.channel_ms herald.merc_hp
herald.merc_hp_level herald.merc_ad herald.charge herald.charge_cur_pct herald.charge_decay_pct herald.charge_self_pct
herald.rodeo herald.bounty atakhan.on atakhan.first_ms atakhan.decide_ms atakhan.mode atakhan.ruinous_score
atakhan.roses atakhan.large_roses atakhan.rose_grow_ms atakhan.gloom_rose_pct atakhan.petal_xp atakhan.hp_min
atakhan.hp_max atakhan.ad_min atakhan.ad_max atakhan.crown_pct atakhan.false_life_ms atakhan.takedown_gold
atakhan.purify_pct atakhan.spirit_min atakhan.spirit_max atakhan.bless_pct atakhan.gold atakhan.xp scuttler.on
scuttler.first_ms scuttler.respawn_ms scuttler.mode scuttler.shrine_ms scuttler.speed_pct scuttler.vision
scuttler.voidborn_ms scuttler.hp_min scuttler.hp_max scuttler.gold_min scuttler.gold_max scuttler.xp_min
scuttler.xp_max vilemaw.on vilemaw.first_ms vilemaw.respawn_ms vilemaw.hp vilemaw.hp_minute vilemaw.ad
vilemaw.ad_minute vilemaw.buff_ms vilemaw.gold vilemaw.xp vilemaw.aura bounty.mode bounty.delay_ms bounty.gap
bounty.max_pct bounty.outer_turret bounty.inner_turret rift.on rift.cinder_ms rift.cinder_life_ms rift.honey_heal_pct
rift.bloom_ms rift.bloom_radius rift.cone_dist rift.gate_cd_ms rift.gate_channel_ms rift.gale_pct rift.gale_ooc_pct
rift.regrow_ms
```

Rule values (`rule.<key>`):

```
crit_damage skill_crit_damage very_damage cc_crit_damage evasion_cap cc_immunity_ms size_champion size_minion
size_structure size_monster lava_friendly_pct combustion_backfire_pct tree_burn_ms tree_leaves_ms tree_regrow_ms
shimmer_ms turret_true_sight ward_era level_cap lol_position_era lol_smite_era lol_support_era lol_jungle_item_era
dota.era dota.roshan_pits dota.roshan_hp dota.roshan_hp_min dota.roshan_armour dota.roshan_armour_min10
dota.roshan_slam dota.roshan_slam_min dota.roshan_slam_cd_ms dota.roshan_respawn_min_s dota.roshan_respawn_max_s
dota.aegis_s dota.aegis_revive_ms dota.roshan_drops dota.roar dota.roar_dmg dota.roar_dmg_min dota.roar_radius
dota.roar_amp_pct dota.roar_ms dota.roar_cd_ms dota.roar_hp_pct dota.banner_s dota.banner_radius dota.banner_hp_pct
dota.banner_dmg_pct dota.banner_invuln dota.banner_hits dota.banner_bounty dota.tormentor_first_s
dota.tormentor_respawn_s dota.tormentor_barrier dota.tormentor_regen dota.tormentor_regen_grow
dota.tormentor_reflect_pct dota.tormentor_reflect_grow dota.tormentor_range dota.tormentor_armour dota.tormentor_mres
dota.tormentor_shining dota.tormentor_gold dota.tormentor_xp dota.lotus_every_s dota.lotus_max dota.lotus_channel_ms
dota.watcher_channel_ms dota.watcher_sight dota.watcher_s dota.watcher_respawn_s dota.gate_channel_ms dota.gate_mana
dota.gate_cd_s dota.outposts dota.outpost_channel_ms dota.outpost_inactive_s dota.outpost_xp_min
dota.outpost_xp_every_s dota.outpost_truesight dota.outpost_tp_ms dota.shrine_heal dota.shrine_heal_pct10
dota.shrine_mana dota.shrine_grow dota.shrine_cd_s dota.shrine_ms dota.shrine_first_s dota.shrine_bounty
dota.shrine_vulnerable dota.scan_radius dota.scan_ms dota.scan_cd_s dota.scan_pit dota.glyph_ms dota.glyph_cd_s
dota.glyph_refresh dota.glyph_shots dota.backdoor_pct dota.backdoor_regen dota.backdoor_range dota.camp_every_s
dota.camp_first_s dota.camp_box dota.stack_gold_pct dota.neutral_grow_s dota.neutral_grow_max dota.neutral_grow_pct
dota.neutral_sleep dota.pull_xp_pct dota.deny_enemy_xp_pct dota.deny_own_xp_pct dota.deny_gold_pct
dota.hero_deny_hp_pct dota.tower_deny_hp_pct dota.kill_gold_base dota.kill_gold_lvl10 dota.streak_gold_a
dota.streak_gold_b dota.streak_xp dota.kill_xp_base dota.kill_xp_pct dota.assist_gold_base dota.assist_nw_base
dota.assist_nw_permille dota.assist_range dota.gpm dota.buyback_base dota.buyback_nw_div dota.buyback_lvl_sq10
dota.buyback_per_min dota.buyback_cd_s dota.death_gold_base dota.death_gold_lvl dota.death_gold_nw_div
dota.respawn_set dota.creep_gold dota.illusion_bounty dota.courier_mode dota.courier_speed dota.courier_fly_speed
dota.courier_fly_level dota.courier_fly_s dota.courier_burst_level dota.courier_burst_ms dota.courier_burst_cd_s
dota.courier_shield_level dota.courier_shield_ms dota.courier_shield_cd_s dota.courier_hits dota.courier_respawn_s
dota.courier_respawn_lvl dota.courier_bounty dota.courier_bounty_lvl dota.courier_cost dota.backpack_slots
dota.backpack_swap_ms dota.backpack_cd_pct dota.tp_slot dota.observer_stock dota.observer_start
dota.observer_restock_s dota.sentry_stock dota.sentry_start dota.sentry_restock_s dota.observer_cost dota.sentry_cost
dota.observer_s dota.sentry_s dota.observer_sight dota.sentry_truesight dota.ward_limit dota.ethereal_magic_pct
dota.armour_formula dota.uam dota.lifesteal_add dota.purge dota.tower_hero_armour dota.hp_per_str dota.int_mana
dota.agi_armour_div dota.int_mres1000 dota.attr_perks dota.attribute_bonus dota.night_ms dota.night_hero_ms
dota.night_break_ms dota.rune_bag dota.rune_dd_pct dota.rune_dd_amp dota.rune_haste_s dota.rune_haste_cycle_s
dota.rune_invis_dr dota.rune_regen_pct dota.rune_regen_break dota.rune_arcane_pct dota.rune_shield_pct
dota.rune_bounty_gold dota.rune_bounty_min dota.rune_wisdom_xp dota.rune_power_spots dota.bounty_river
dota.water_runes dota.wisdom_runes dota.neutral_items dota.neutral_mode dota.neutral_era dota.madstone_cost
dota.side_shops dota.facet_picks dota.shard dota.rune_water_hp dota.rune_water_mana dota.tormentors dota.lotus_pools
dota.watchers dota.twin_gates dota.innates dota.scan_charges dota.glyph_charges dota.first_blood_gold
dota.respawn_guard dota.caster_vision_r dota.caster_vision_ms dota.caster_vision_range legacy_era fury_first_s
fury_respawn_s fury_variant giant_first_s giant_respawn_s giant_enhanced_s solo_obj_first_s solo_obj_respawn_s
totem_first_s totem_respawn_s totem_until_s buff_camp_respawn_s buff_ms buff_drop_ms pot_first_s pot_respawn_s
pot_gold moon_every_s ward_max ward_ms phoenix_respawn_s backdoor_pct titan_hp_per_tower titan_hp_per_phoenix
titan_mitigation_pct teleporter_first_s tickets ticket_per_minion ticket_per_god siege_minion_every siege_points
capture_sites start_gold start_level fountain_shop random_god god_rerolls aim_cone_deg aim_reach_pct aspect_picks
guardian_area guardian_wake_ms guardian_sleep_ms guardian_speed guardian_speed_ramp guardian_attacks guardian_range
guardian_true_pct guardian_elem_pct guardian_splash_pct guardian_hit_width lol_fountain_damage lol_fountain_every_ms
lol_fountain_range lol_fountain_hp_pct lol_fountain_mana_pct dota.fountain_damage dota.fountain_bat_ms
dota.fountain_range dota.fountain_splash_pct dota.fountain_splash_r dota.fountain_stack dota.fountain_hp_pct
dota.fountain_mana_pct dota.fountain_aura_r smite_fountain_pct smite_fountain_every_ms smite_fountain_hp_pct
smite_fountain_mana_pct sell_pct sell_starter_pct dota.sell_pct dota.sell_full_s smite_sell_pct turret.target
turret.help turret.help_range turret.help_ms turret.help_busy turret.ramp_pct turret.ramp_max_pct turret.ramp_keep
turret.ramp_ms turret.minion_melee_pct turret.minion_ranged_pct turret.minion_siege_pct turret.minion_super_pct
turret.plates turret.plate_gold turret.plates_until_s turret.plate_tiers turret.plate_range turret.fortify_pct
turret.fortify_s turret.fortify_tiers turret.backdoor_pct turret.backdoor_range turret.backdoor_regen
turret.backdoor_tier turret.backdoor_buildings fountain.kind nexus.shoots nexus.hp nexus.regen nexus.regen_ms
nexus.guard nexus.titan nexus.range nexus.ramp_pct nexus.ramp_max_pct nexus.cleave_pct nexus.cleave_r homeguard.pct
homeguard.late_pct homeguard.max_pct homeguard.late_s homeguard.max_s homeguard.end_pct homeguard.late_end_pct
homeguard.from_s homeguard.ms homeguard.lock_ms homeguard.restore_pct homeguard.respawn_pct homeguard.respawn_ms
spawns.first_wave_s spawns.wave_every_s spawns.wave2_s spawns.wave2_every_s spawns.wave3_s spawns.wave3_every_s
spawns.buff_first_s spawns.buff_respawn_s spawns.small_first_s spawns.small_respawn_s spawns.big_first_s
spawns.big_respawn_s spawns.minute_camps minion.priority minion.acquire minion.help_range minion.help_ms
minion.champ_pct minion.melee minion.ranged minion.siege_every minion.first_siege minion.siege2_s minion.siege2_every
minion.siege_all_s minion.super minion.super_all minion.super_replaces
```

Unit line keys:

```
hp attack defence elemental_defence move_speed attack_speed attack_range size body skill1 skill2 skill3 respawn gold
xp sight leash give_up aggressive collision post_mitigation_pct post_mitigation_taken_pct post_mitigation_block
same_source other_source max_stacks source_is values
```

