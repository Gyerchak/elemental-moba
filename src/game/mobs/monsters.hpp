#pragma once
// [U-308] Every jungle monster in ONE table — change a number here to balance it.
//   hp / attack / defence / elemental_defence in hundredths (100 = 1), move_speed in units/s × 100,
//   attack_speed = attacks per second × 100, ranges in game units (edge to edge),
//   gold / xp = the kill reward, patience = how far from its camp it chases (LoL "leash"),
//   give_up_ms = not hit for this long while out of patience → it walks home,
//   reset_heal_pct = % of max HP healed per second while walking home (and when the fight ends).
// Claude idea numbers (placeholders).
#include <array>
#include <cstdint>
#include <string_view>

#include "core/hitbox.hpp"
#include "core/stats.hpp"
#include "game/mobs/smite_data.hpp"  // [U-690] (sec-smite)

namespace em {

enum class UnitCategory : std::uint8_t;  // world.hpp

// [U-366] jungle buffs (Claude ideas, Avatar themed) — what the killer gets
//   Ember (Platypus Bear): autoattacks burn (1 % max HP over 2 s) and slow 15 % for 1 s
//   Wan Shi Tong's Wisdom (Knowledge Seeker): resource regen +50 %, cooldowns × 0.90
enum class JungleBuff : std::uint8_t { None, Ember, Wisdom };
inline constexpr int kWisdomCdPct = 90, kWisdomRegenPct = 150, kEmberSlowPct = 15;
inline constexpr int kLionTurtlePctPerStack = 4;  // [U-364] every Lion Turtle stack: +4 % power for the team
// [U-364] what an epic monster gives the killer's team
enum class TeamReward : std::uint8_t { None, LionTurtleStack, DragonGold, FaceSteal };

// [sec-roles] [U-687] League section (Mech::JungleRules): its size class. A GREAT monster (League's "large") gives the jungler an offering,
// heals and pays it (mechanics/lol_jungle.cpp); Spirit Strike hits every class
enum class MonsterSize : std::uint8_t { Small, Medium, Great, Epic };

struct MonsterDef {
    std::string_view name;
    // [U-629] every monster's model stands upright (made from art), so its hitbox does too: the old four-legged
    // body with a tail (kBeastBody, 2 × longer than the picture) made clicks and hits land far from what was drawn
    const BodyDef* body = &kHumanoidBody;
    bool boss = false;           // an EPIC monster (objective)
    bool aggressive = false;     // attacks on sight [X-97]
    bool spirit = false;         // [U-367] a spirit: walks through units and units walk through it
    std::int32_t hp = 140'000, attack = 3'500, defence = 2'000, elemental_defence = 2'000;
    std::int32_t move_speed = 30'000, attack_speed = 70, attack_range = 40;
    Range range = Range::Melee;
    std::int32_t model_size = 0;  // [U-129] +size (100 = 1 %) — the model follows the hitbox [U-304]
    std::int32_t sight = 600;
    std::int32_t gold = 70, xp = 140;
    std::int32_t patience = 1'100;
    std::int64_t give_up_ms = 2'500;
    std::int32_t reset_heal_pct = 5;
    // [U-365] timers and growth — every respawn makes it stronger and worth more (LoL-like scaling)
    std::int64_t respawn_ms = 120'000;   // after death
    std::int64_t first_spawn_ms = 0;     // 0 = at the start; else it appears this late
    std::int32_t hp_growth_pct = 10, attack_growth_pct = 8;  // + this % per respawn (of the base)
    std::int32_t gold_growth = 5, xp_growth = 10;            // + this much per respawn
    // [U-366][U-364] rewards
    JungleBuff buff = JungleBuff::None;
    std::int64_t buff_ms = 0;
    TeamReward team_reward = TeamReward::None;
    std::int32_t team_value = 0;  // DragonGold: gold for every champion of the team; LionTurtleStack: % power per stack
    // [U-564] what its attack does besides damage: slows (%, for hit_ms), heals it (% of the damage), dims the target's sight (%)
    std::int32_t hit_slow = 0, hit_ms = 0, hit_lifesteal = 0, hit_blind = 0;
    bool aegis = false;  // [U-614] Dota-like (Mech::Aegis): its killer gets an extra life for 5 min (a Roshan-like aegis)
    // ---- [sec-roles] [U-687][U-693] League section
    MonsterSize size = MonsterSize::Small;  // (bosses are epic whatever this says)
    // [sec-dota] [U-692] a Dota-like objective (mechanics/dota_world.cpp; its numbers: the dota.* rules): 1 the Ancient Colossus
    // (Roshan-like: day / night pits, growth per minute, drops by kill, its roar), 2 a Spirit Idol (Tormentor-like: a still barrier
    // that reflects damage and gives the Avatar Shard)
    std::uint8_t dota = 0;
    // ---- [U-690][U-693] (sec-smite) Smite section (mechanics/smite_objectives.cpp, smite_jungle.cpp; the buffs: game/mobs/smite_data.hpp).
    // A Smite monster comes only from a map's smite_spots (MapDef) while its Mech is allowed; rows of the same name are its eras.
    smite::Role role = smite::Role::None;     // what it is (which rule values time it: fury_first_s …)
    std::uint8_t era_from = 0, era_to = 0;    // [U-693] used in these eras only (smite::Era; 0 / 0 = every era)
    std::int32_t hp_per_min = 0, attack_per_min = 0, def_per_min = 0;  // + this much per match minute (Smite scales by the match time)
    std::int32_t team_gold = 0, team_gold_per_min = 0, team_gold_max = 0;  // gold for every champion of the killing team, alive or dead …
    std::int32_t team_xp = 0, team_xp_per_min = 0, team_xp_max = 0;        // … and XP (+ per minute, up to max)
    std::uint8_t smite_buff = 0;     // the buff its kill gives (smite::BuffId; a team buff or the killer's camp buff)
    smite::Burden burden = smite::Burden::None;  // its stacking curse on the champion it fights (Gold Fury kinds)
    bool charges = false;            // leaps at a champion that comes into its patience (Smite patch 11.48 bosses)
    std::uint8_t effigy_pct = 0;     // the Ash Effigy rises at this % health (the fire giant)
    bool meter = false;              // each team fills its own damage meter, the first full one takes it (no last-hit steal): the totem
    bool drops_bomb = false;         // its death leaves the Rune-Fire Charge (the flame seer)
    std::int32_t despawn_ms = 0;     // gone at this match time (0 = never): the mid harpies at 10:00, the ox-spirit king at 15:00
    // Optional level-18 endpoints replace growth per death. Sample the match level at spawn only.
    std::int32_t hp_at_18 = 0, attack_at_18 = 0;
};

inline constexpr std::array kMonsters = {
    MonsterDef{.name = "Wandering Spirit", .spirit = true},
    MonsterDef{.name = "Spirit Wolf", .spirit = true},
    MonsterDef{.name = "Cursed Spirit", .body = &kSlimBody, .aggressive = true, .spirit = true, .hp = 120'000, .attack = 5'000, .defence = 2'500,
               .elemental_defence = 2'500, .move_speed = 31'000, .attack_speed = 60, .attack_range = 380, .range = Range::Ranged,
               .sight = 700, .gold = 85, .xp = 160, .size = MonsterSize::Great},
    MonsterDef{.name = "Angry Beast", .aggressive = true, .hp = 220'000, .attack = 6'500,
               .defence = 2'500, .elemental_defence = 2'500, .move_speed = 31'000, .attack_speed = 65, .sight = 700, .gold = 110, .xp = 200, .size = MonsterSize::Great},
    MonsterDef{.name = "Bandit", .aggressive = true, .hp = 90'000, .attack = 4'000, .defence = 2'500, .elemental_defence = 2'500,
               .move_speed = 31'000, .attack_speed = 75, .sight = 700, .gold = 60, .xp = 110, .size = MonsterSize::Medium},
    MonsterDef{.name = "Bandit Archer", .aggressive = true, .hp = 80'000, .attack = 4'000, .defence = 2'500, .elemental_defence = 2'500,
               .move_speed = 31'000, .attack_speed = 75, .attack_range = 420, .range = Range::Ranged, .sight = 700, .gold = 60, .xp = 110, .size = MonsterSize::Medium},
    MonsterDef{.name = "Face Stealer", .boss = true, .hp = 600'000, .attack = 12'000,
               .defence = 6'000, .elemental_defence = 6'000, .move_speed = 32'000, .attack_speed = 60, .attack_range = 60,
               .model_size = 6'000, .sight = 700, .gold = 300, .xp = 600, .patience = 1'400, .give_up_ms = 3'000, .reset_heal_pct = 8,
               .respawn_ms = 300'000, .team_reward = TeamReward::FaceSteal, .aegis = true, .size = MonsterSize::Epic},
    // [U-366] buff camps (Claude ideas)
    MonsterDef{.name = "Platypus Bear", .aggressive = true, .hp = 260'000, .attack = 7'000, .defence = 3'000,
               .elemental_defence = 2'500, .attack_speed = 60, .model_size = 1'500, .sight = 700, .gold = 100, .xp = 220,
               .respawn_ms = 150'000, .buff = JungleBuff::Ember, .buff_ms = 90'000, .size = MonsterSize::Great},
    MonsterDef{.name = "Knowledge Seeker", .spirit = true, .hp = 220'000, .attack = 5'000, .defence = 2'500, .elemental_defence = 3'500,
               .attack_speed = 60, .attack_range = 350, .range = Range::Ranged, .sight = 700, .gold = 100, .xp = 220,
               .respawn_ms = 150'000, .buff = JungleBuff::Wisdom, .buff_ms = 90'000, .size = MonsterSize::Great},
    // [U-401] dark spirits guard the spirit portals; [U-564] new design: a towering shadow of smoke and ink with a pale mask
    // and whip-like tendrils — aggressive, pass through units; its lash curses: slows, dims the sight, feeds the spirit
    MonsterDef{.name = "Dark Spirit", .body = &kSlimBody, .aggressive = true, .spirit = true, .hp = 180'000, .attack = 5'500,
               .defence = 2'000, .elemental_defence = 4'000, .move_speed = 33'000, .attack_speed = 70, .attack_range = 300,
               .range = Range::Ranged, .model_size = 4'000, .sight = 750, .gold = 100, .xp = 200, .patience = 900, .respawn_ms = 180'000,
               .hit_slow = 25, .hit_ms = 1'200, .hit_lifesteal = 30, .hit_blind = 35, .size = MonsterSize::Great},
    // [U-421][U-455] the epic monster of the Foggy Swamp (the vine-suit creature of the swamp's waterbenders, in the pit
    // under the great banyan tree): team gold + the Wisdom buff for the killer
    MonsterDef{.name = "Swamp Monster", .boss = true, .aggressive = false, .hp = 800'000, .attack = 11'000,
               .defence = 6'000, .elemental_defence = 6'000, .move_speed = 30'000, .attack_speed = 60, .attack_range = 120,
               .model_size = 7'000, .sight = 800, .gold = 200, .xp = 500, .patience = 700, .give_up_ms = 3'000, .reset_heal_pct = 8,
               .respawn_ms = 360'000, .first_spawn_ms = 360'000, .hp_growth_pct = 15, .attack_growth_pct = 10, .buff = JungleBuff::Wisdom,
               .buff_ms = 120'000, .team_reward = TeamReward::DragonGold, .team_value = 300, .size = MonsterSize::Epic},
    // [U-364] epic monsters (Claude ideas): a stacking team buff and a gold one
    MonsterDef{.name = "Lion Turtle", .boss = true, .hp = 900'000, .attack = 10'000, .defence = 7'000,
               .elemental_defence = 7'000, .move_speed = 20'000, .attack_speed = 45, .attack_range = 120, .model_size = 9'000,
               .sight = 800, .gold = 200, .xp = 500, .patience = 900, .give_up_ms = 3'000, .reset_heal_pct = 8,
               .respawn_ms = 360'000, .first_spawn_ms = 360'000, .hp_growth_pct = 15, .attack_growth_pct = 10,
               .team_reward = TeamReward::LionTurtleStack, .team_value = 4, .size = MonsterSize::Epic},
    MonsterDef{.name = "Sun Dragons", .boss = true, .hp = 750'000, .attack = 11'000, .defence = 5'000,
               .elemental_defence = 6'000, .move_speed = 30'000, .attack_speed = 55, .attack_range = 300, .range = Range::Ranged,
               .model_size = 6'000, .sight = 800, .gold = 150, .xp = 450, .patience = 1'000, .give_up_ms = 3'000, .reset_heal_pct = 8,
               .respawn_ms = 420'000, .first_spawn_ms = 600'000, .hp_growth_pct = 12, .attack_growth_pct = 10, .gold_growth = 25,
               .team_reward = TeamReward::DragonGold, .team_value = 250, .size = MonsterSize::Epic},
    // ---- [U-689] [sec-epic] the League-like objectives (Mech::Objectives: mechanics/lol_objectives.cpp sets their level, stats and
    // rewards from the epic.<objective>.<key> numbers, mobs/objectives.hpp). These rows: the body, speed, reach and the numbers at
    // their lowest level (what they have when a map simply places one). Original names only here: research/lol-epic-monsters.md D.
    // the elemental drakes (Infernal, Ocean, Mountain, Cloud, Hextech, Chemtech): level 6, 26.1 numbers; attack range 500 (edge 380)
    MonsterDef{.name = "Ember Drake", .boss = true, .hp = 510'600, .attack = 7'000, .defence = 6'560, .elemental_defence = 4'780, .move_speed = 33'000,
               .attack_speed = 50, .attack_range = 380, .range = Range::Ranged, .model_size = 4'000, .sight = 800, .gold = 75, .xp = 160,
               .patience = 1'000, .give_up_ms = 3'000, .reset_heal_pct = 8, .respawn_ms = 300'000},
    MonsterDef{.name = "Tide Drake", .boss = true, .hp = 510'600, .attack = 7'000, .defence = 6'560, .elemental_defence = 4'780, .move_speed = 33'000,
               .attack_speed = 50, .attack_range = 380, .range = Range::Ranged, .model_size = 4'000, .sight = 800, .gold = 75, .xp = 160,
               .patience = 1'000, .give_up_ms = 3'000, .reset_heal_pct = 8, .respawn_ms = 300'000},
    MonsterDef{.name = "Stone Drake", .boss = true, .hp = 587'000, .attack = 10'500, .defence = 6'560, .elemental_defence = 4'780, .move_speed = 33'000,
               .attack_speed = 50, .attack_range = 380, .range = Range::Ranged, .model_size = 4'500, .sight = 800, .gold = 75, .xp = 160,
               .patience = 1'000, .give_up_ms = 3'000, .reset_heal_pct = 8, .respawn_ms = 300'000},
    MonsterDef{.name = "Gale Drake", .boss = true, .hp = 510'600, .attack = 3'500, .defence = 6'560, .elemental_defence = 4'780, .move_speed = 33'000,
               .attack_speed = 50, .attack_range = 380, .range = Range::Ranged, .model_size = 4'000, .sight = 800, .gold = 75, .xp = 160,
               .patience = 1'000, .give_up_ms = 3'000, .reset_heal_pct = 8, .respawn_ms = 300'000},
    MonsterDef{.name = "Storm Drake", .boss = true, .hp = 510'600, .attack = 4'700, .defence = 6'560, .elemental_defence = 4'780, .move_speed = 33'000,
               .attack_speed = 50, .attack_range = 380, .range = Range::Ranged, .model_size = 4'000, .sight = 800, .gold = 75, .xp = 160,
               .patience = 1'000, .give_up_ms = 3'000, .reset_heal_pct = 8, .respawn_ms = 300'000},
    MonsterDef{.name = "Mire Drake", .boss = true, .hp = 510'600, .attack = 7'000, .defence = 6'560, .elemental_defence = 4'780, .move_speed = 33'000,
               .attack_speed = 50, .attack_range = 380, .range = Range::Ranged, .model_size = 4'000, .sight = 800, .gold = 75, .xp = 160,
               .patience = 1'000, .give_up_ms = 3'000, .reset_heal_pct = 8, .respawn_ms = 300'000},
    // the Elder Dragon (level 13)
    MonsterDef{.name = "Elder Sun Dragon", .boss = true, .hp = 1'779'600, .attack = 10'500, .defence = 12'160, .elemental_defence = 7'580,
               .move_speed = 33'000, .attack_speed = 50, .attack_range = 380, .range = Range::Ranged, .model_size = 7'000, .sight = 900, .gold = 100,
               .xp = 650, .patience = 1'000, .give_up_ms = 3'000, .reset_heal_pct = 8, .respawn_ms = 360'000},
    // Baron Nashor (level 11): ranged reach 955 (edge ~700), never walks far
    MonsterDef{.name = "Great Gloom", .boss = true, .hp = 1'779'200, .attack = 35'100, .defence = 10'400, .elemental_defence = 6'700,
               .move_speed = 30'000, .attack_speed = 63, .attack_range = 700, .range = Range::Ranged, .model_size = 9'000, .sight = 1'000, .gold = 100,
               .xp = 650, .patience = 900, .give_up_ms = 3'000, .reset_heal_pct = 8, .respawn_ms = 360'000},
    // Voidgrubs (level 7) and their Voidmites
    MonsterDef{.name = "Gloom Grub", .hp = 226'900, .attack = 2'170, .defence = 7'200, .elemental_defence = 5'100, .move_speed = 35'000,
               .attack_speed = 50, .attack_range = 380, .range = Range::Ranged, .model_size = 500, .sight = 800, .gold = 30, .xp = 65,
               .patience = 900, .give_up_ms = 3'000, .reset_heal_pct = 8, .respawn_ms = 240'000, .size = MonsterSize::Epic},
    MonsterDef{.name = "Shade Mite", .aggressive = true, .hp = 32'500, .attack = 325, .defence = 0, .elemental_defence = 0, .move_speed = 42'000,
               .attack_speed = 200, .attack_range = 40, .model_size = -3'000, .sight = 700, .gold = 1, .xp = 0, .patience = 1'200,
               .respawn_ms = 3'600'000},
    // the Rift Herald (level 9) and her Mercenary
    MonsterDef{.name = "Spirit Herald", .boss = true, .hp = 1'171'800, .attack = 9'950, .defence = 8'800, .elemental_defence = 5'900,
               .move_speed = 32'500, .attack_speed = 40, .attack_range = 80, .model_size = 6'000, .sight = 900, .gold = 100, .xp = 240,
               .patience = 1'200, .give_up_ms = 3'000, .reset_heal_pct = 8, .respawn_ms = 360'000},
    MonsterDef{.name = "Spirit Charger", .hp = 405'900, .attack = 8'000, .defence = 6'600, .elemental_defence = 4'800,
               .move_speed = 42'500, .attack_speed = 50, .attack_range = 80, .model_size = 3'500, .sight = 900, .gold = 25, .xp = 0},
    // Atakhan (2025): its three forms — Voracious, Ruinous, Thornbound
    MonsterDef{.name = "Hungering Spirit", .boss = true, .hp = 800'000, .attack = 13'700, .defence = 9'000, .elemental_defence = 7'500,
               .move_speed = 35'000, .attack_speed = 100, .attack_range = 80, .model_size = 7'000, .sight = 900, .gold = 50, .xp = 300,
               .patience = 1'000, .give_up_ms = 3'000, .reset_heal_pct = 8, .respawn_ms = 3'600'000},
    MonsterDef{.name = "Ravaging Spirit", .boss = true, .hp = 800'000, .attack = 13'700, .defence = 9'000, .elemental_defence = 7'500,
               .move_speed = 35'000, .attack_speed = 100, .attack_range = 80, .model_size = 7'500, .sight = 900, .gold = 50, .xp = 300,
               .patience = 1'000, .give_up_ms = 3'000, .reset_heal_pct = 8, .respawn_ms = 3'600'000},
    MonsterDef{.name = "Thorned Spirit", .boss = true, .hp = 800'000, .attack = 13'700, .defence = 9'000, .elemental_defence = 7'500,
               .move_speed = 35'000, .attack_speed = 100, .attack_range = 80, .model_size = 7'000, .sight = 900, .gold = 50, .xp = 300,
               .patience = 1'000, .give_up_ms = 3'000, .reset_heal_pct = 8, .respawn_ms = 3'600'000},
    // the Rift Scuttler: passive, runs from its attackers ([merge] sec-roles made the same crab: one row, the objective system runs it;
    // its size is the roles' Medium for the jungle rules)
    MonsterDef{.name = "River Crab", .hp = 155'000, .attack = 3'500, .defence = 4'200, .elemental_defence = 4'200, .move_speed = 25'500,
               .attack_speed = 64, .attack_range = 40, .model_size = 1'000, .sight = 700, .gold = 55, .xp = 100, .patience = 3'000,
               .respawn_ms = 150'000, .size = MonsterSize::Medium},
    // Vilemaw (Twisted Treeline)
    MonsterDef{.name = "Web Mother", .boss = true, .hp = 593'100, .attack = 11'300, .defence = 7'500, .elemental_defence = 4'500,
               .move_speed = 30'000, .attack_speed = 66, .attack_range = 120, .model_size = 8'000, .sight = 900, .gold = 190, .xp = 290,
               .patience = 900, .give_up_ms = 3'000, .reset_heal_pct = 8, .respawn_ms = 360'000},
    // [sec-roles] [U-693] the old Wight (V3.14 … V4.19, before the Gromp): a lone ranged great monster (HP 1 400 … 3 641, attack 75 … 255,
    // 0.64 attacks a second, armour 15, spawn 2:05, back 0:50 later, 65 gold, 150 XP); it stands at the cursed spirit's camp in the
    // Spirit Stone era (lol_jungle_item_era 4)
    MonsterDef{.name = "Wight", .body = &kSlimBody, .aggressive = true, .hp = 140'000, .attack = 7'500, .defence = 1'500, .elemental_defence = 0,
               .move_speed = 33'000, .attack_speed = 64, .attack_range = 350, .range = Range::Ranged, .model_size = 1'000, .sight = 700, .gold = 65,
               .xp = 150, .respawn_ms = 50'000, .first_spawn_ms = 125'000, .hp_growth_pct = 20, .attack_growth_pct = 15, .size = MonsterSize::Great},
    // [sec-dota] [U-692] Dota-like objectives (Claude designs, original look): a colossus of old spirit stone with a mossy back and
    // glowing seams (Roshan-like); a carved stone idol in a ring of floating spirit shards (Tormentor-like). Health / armour come from
    // the dota.* rules when they appear; gold: 225 to the killer, 125 to each of its team, 400 XP [F data / PN 7.42]
    MonsterDef{.name = "Ancient Colossus", .boss = true, .hp = 550'000, .attack = 7'500, .defence = 20'000,
               .elemental_defence = 0, .move_speed = 27'000, .attack_speed = 100, .attack_range = 100, .model_size = 8'000, .sight = 900,
               .gold = 225, .xp = 400, .patience = 900, .give_up_ms = 3'000, .reset_heal_pct = 8, .respawn_ms = 480'000, .hp_growth_pct = 0,
               .attack_growth_pct = 0, .gold_growth = 0, .xp_growth = 0, .team_reward = TeamReward::DragonGold, .team_value = 125, .dota = 1},
    MonsterDef{.name = "Spirit Idol", .boss = true, .hp = 250'100, .attack = 0, .defence = 13'700, .elemental_defence = 0,
               .move_speed = 0, .attack_speed = 0, .attack_range = 0, .model_size = 5'000, .sight = 600, .gold = 0, .xp = 0, .patience = 0,
               .reset_heal_pct = 0, .respawn_ms = 600'000, .hp_growth_pct = 0, .attack_growth_pct = 0, .gold_growth = 0, .xp_growth = 0, .dota = 2},
    // ---- [U-690][U-693] (sec-smite) the Smite section's monsters (smite_data.hpp has their sources; numbers: Smite's, which match our
    // scale — Smite gods have about our champions' health). Rows of one name are its eras (era_from / era_to). Shown names are ours.
    // Gold Fury → Ember Sovereign: S1-S4 gold only [V STEAM]; S5-S8 its curse and the aggressive charge; Y9-Y12 [V FIRE12]; Smite 2 [S2MAP]
    MonsterDef{.name = "Ember Sovereign", .boss = true, .hp = 275'000, .attack = 15'000, .defence = 3'000, .elemental_defence = 3'000,
               .move_speed = 30'000, .attack_speed = 60, .attack_range = 80, .model_size = 5'000, .sight = 800, .gold = 0, .xp = 0, .patience = 1'000,
               .give_up_ms = 3'000, .reset_heal_pct = 8, .respawn_ms = 300'000, .first_spawn_ms = 300'000, .hp_growth_pct = 0, .attack_growth_pct = 0,
               .gold_growth = 0, .xp_growth = 0, .role = smite::Role::Fury, .era_from = smite::kS1, .era_to = smite::kS4, .hp_per_min = 25'000,
               .attack_per_min = 400, .def_per_min = 150, .team_gold = 150, .team_gold_per_min = 10, .team_gold_max = 350, .team_xp = 100,
               .team_xp_per_min = 10, .team_xp_max = 250},
    MonsterDef{.name = "Ember Sovereign", .boss = true, .hp = 275'000, .attack = 15'000, .defence = 3'000, .elemental_defence = 3'000,
               .move_speed = 30'000, .attack_speed = 60, .attack_range = 80, .model_size = 5'000, .sight = 800, .gold = 0, .xp = 0, .patience = 1'000,
               .give_up_ms = 3'000, .reset_heal_pct = 8, .respawn_ms = 300'000, .first_spawn_ms = 300'000, .hp_growth_pct = 0, .attack_growth_pct = 0,
               .gold_growth = 0, .xp_growth = 0, .role = smite::Role::Fury, .era_from = smite::kS5, .era_to = smite::kS7, .hp_per_min = 25'000,
               .attack_per_min = 400, .def_per_min = 150, .team_gold = 150, .team_gold_per_min = 10, .team_gold_max = 350, .team_xp = 100,
               .team_xp_per_min = 10, .team_xp_max = 250, .burden = smite::Burden::Riches, .charges = true},
    MonsterDef{.name = "Ember Sovereign", .boss = true, .hp = 275'000, .attack = 15'000, .defence = 3'000, .elemental_defence = 3'000,
               .move_speed = 30'000, .attack_speed = 60, .attack_range = 80, .model_size = 5'000, .sight = 800, .gold = 0, .xp = 0, .patience = 1'000,
               .give_up_ms = 3'000, .reset_heal_pct = 8, .respawn_ms = 240'000, .first_spawn_ms = 300'000, .hp_growth_pct = 0, .attack_growth_pct = 0,
               .gold_growth = 0, .xp_growth = 0, .role = smite::Role::Fury, .era_from = smite::kY9, .era_to = smite::kNow, .hp_per_min = 25'000,
               .attack_per_min = 400, .def_per_min = 150, .team_gold = 130, .team_gold_per_min = 6, .team_gold_max = 350, .team_xp = 55,
               .team_xp_per_min = 5, .team_xp_max = 250, .smite_buff = smite::kFuryStructures, .burden = smite::Burden::Riches, .charges = true},
    // [V DIG6] Season 6 variants (at random instead of the gold boss, S5-S8): the war one (minion waves) and the dread one (jungle)
    MonsterDef{.name = "Ashen Oni", .boss = true, .hp = 375'000, .attack = 12'000, .defence = 3'500, .elemental_defence = 3'500,
               .move_speed = 30'000, .attack_speed = 60, .attack_range = 80, .model_size = 5'500, .sight = 800, .gold = 0, .xp = 0, .patience = 1'000,
               .give_up_ms = 3'000, .reset_heal_pct = 8, .respawn_ms = 300'000, .first_spawn_ms = 300'000, .hp_growth_pct = 0, .attack_growth_pct = 0,
               .gold_growth = 0, .xp_growth = 0, .role = smite::Role::Fury, .era_from = smite::kS5, .era_to = smite::kS7, .hp_per_min = 25'000,
               .attack_per_min = 300, .def_per_min = 150, .team_gold = 150, .team_gold_per_min = 10, .team_gold_max = 350, .team_xp = 100,
               .team_xp_per_min = 10, .team_xp_max = 250, .burden = smite::Burden::War, .charges = true},
    MonsterDef{.name = "Primal Cinder Beast", .boss = true, .hp = 375'000, .attack = 12'000, .defence = 3'500, .elemental_defence = 3'500,
               .move_speed = 30'000, .attack_speed = 60, .attack_range = 80, .model_size = 5'500, .sight = 800, .gold = 0, .xp = 0, .patience = 1'000,
               .give_up_ms = 3'000, .reset_heal_pct = 8, .respawn_ms = 300'000, .first_spawn_ms = 300'000, .hp_growth_pct = 0, .attack_growth_pct = 0,
               .gold_growth = 0, .xp_growth = 0, .role = smite::Role::Fury, .era_from = smite::kS5, .era_to = smite::kS7, .hp_per_min = 25'000,
               .attack_per_min = 300, .def_per_min = 150, .team_gold = 150, .team_gold_per_min = 10, .team_gold_max = 350, .team_xp = 100,
               .team_xp_per_min = 10, .team_xp_max = 250, .burden = smite::Burden::Dread, .charges = true},
    // Fire Giant → Magma Colossus: S1-S4 10:00, team gold / XP + the old might [V STEAM]; S5-S8 + tier 2 at 25:00 [S]; Y9-Y12 15:00, the
    // effigy at 85 % [V FIRE12]; Smite 2: 6,750 HP, 60 protections [V CA2] (its awakened rage comes with the 4th moon phase)
    MonsterDef{.name = "Magma Colossus", .boss = true, .hp = 700'000, .attack = 13'000, .defence = 8'000, .elemental_defence = 6'000,
               .move_speed = 26'000, .attack_speed = 50, .attack_range = 120, .model_size = 8'000, .sight = 800, .gold = 0, .xp = 0, .patience = 900,
               .give_up_ms = 3'000, .reset_heal_pct = 8, .respawn_ms = 300'000, .first_spawn_ms = 600'000, .hp_growth_pct = 0, .attack_growth_pct = 0,
               .gold_growth = 0, .xp_growth = 0, .role = smite::Role::Giant, .era_from = smite::kS1, .era_to = smite::kS4, .hp_per_min = 40'000,
               .attack_per_min = 500, .team_gold = 150, .team_xp = 200, .smite_buff = smite::kGiantOld},
    MonsterDef{.name = "Magma Colossus", .boss = true, .hp = 700'000, .attack = 13'000, .defence = 8'000, .elemental_defence = 6'000,
               .move_speed = 26'000, .attack_speed = 50, .attack_range = 120, .model_size = 8'000, .sight = 800, .gold = 0, .xp = 0, .patience = 900,
               .give_up_ms = 3'000, .reset_heal_pct = 8, .respawn_ms = 300'000, .first_spawn_ms = 600'000, .hp_growth_pct = 0, .attack_growth_pct = 0,
               .gold_growth = 0, .xp_growth = 0, .role = smite::Role::Giant, .era_from = smite::kS5, .era_to = smite::kS7, .hp_per_min = 40'000,
               .attack_per_min = 500, .team_gold = 150, .team_xp = 200, .smite_buff = smite::kGiantOld, .charges = true, .effigy_pct = 85},
    MonsterDef{.name = "Magma Colossus", .boss = true, .hp = 235'000, .attack = 13'000, .defence = 12'000, .elemental_defence = 8'000,
               .move_speed = 26'000, .attack_speed = 50, .attack_range = 120, .model_size = 8'000, .sight = 800, .gold = 0, .xp = 0, .patience = 900,
               .give_up_ms = 3'000, .reset_heal_pct = 8, .respawn_ms = 300'000, .first_spawn_ms = 900'000, .hp_growth_pct = 0, .attack_growth_pct = 0,
               .gold_growth = 0, .xp_growth = 0, .role = smite::Role::Giant, .era_from = smite::kY9, .era_to = smite::kY9, .hp_per_min = 78'000,
               .attack_per_min = 500, .team_gold = 100, .team_gold_per_min = 6, .team_gold_max = 300, .team_xp = 200, .team_xp_per_min = 5,
               .team_xp_max = 400, .smite_buff = smite::kGiantMight, .charges = true, .effigy_pct = 85},
    MonsterDef{.name = "Magma Colossus", .boss = true, .hp = 675'000, .attack = 13'000, .defence = 6'000, .elemental_defence = 6'000,
               .move_speed = 26'000, .attack_speed = 50, .attack_range = 120, .model_size = 8'000, .sight = 800, .gold = 0, .xp = 0, .patience = 900,
               .give_up_ms = 3'000, .reset_heal_pct = 8, .respawn_ms = 300'000, .first_spawn_ms = 900'000, .hp_growth_pct = 0, .attack_growth_pct = 0,
               .gold_growth = 0, .xp_growth = 0, .role = smite::Role::Giant, .era_from = smite::kNow, .era_to = smite::kNow, .hp_per_min = 30'000,
               .attack_per_min = 500, .team_gold = 100, .team_gold_per_min = 6, .team_gold_max = 300, .team_xp = 200, .team_xp_per_min = 5,
               .team_xp_max = 400, .smite_buff = smite::kGiantMight2, .charges = true, .effigy_pct = 85},
    // the awakened giant (tier 2 at 25:00 S5-S8; the enhanced one at 30:00 Y12: 8,275 HP + 350 a minute, 125 / 85 [V FIRE12]; Smite 2's rage)
    MonsterDef{.name = "Awakened Colossus", .boss = true, .hp = 827'500, .attack = 16'000, .defence = 12'500, .elemental_defence = 8'500,
               .move_speed = 26'000, .attack_speed = 50, .attack_range = 130, .model_size = 10'000, .sight = 800, .gold = 0, .xp = 0, .patience = 900,
               .give_up_ms = 3'000, .reset_heal_pct = 8, .respawn_ms = 300'000, .first_spawn_ms = 0, .hp_growth_pct = 0, .attack_growth_pct = 0,
               .gold_growth = 0, .xp_growth = 0, .role = smite::Role::GiantAwake, .era_from = smite::kS5, .era_to = smite::kY9, .hp_per_min = 35'000,
               .attack_per_min = 500, .team_gold = 150, .team_xp = 300, .smite_buff = smite::kGiantAwake, .charges = true, .effigy_pct = 85},
    MonsterDef{.name = "Awakened Colossus", .boss = true, .hp = 1'075'000, .attack = 17'000, .defence = 8'000, .elemental_defence = 8'000,
               .move_speed = 26'000, .attack_speed = 50, .attack_range = 130, .model_size = 10'000, .sight = 800, .gold = 0, .xp = 0, .patience = 900,
               .give_up_ms = 3'000, .reset_heal_pct = 8, .respawn_ms = 300'000, .first_spawn_ms = 0, .hp_growth_pct = 0, .attack_growth_pct = 0,
               .gold_growth = 0, .xp_growth = 0, .role = smite::Role::GiantAwake, .era_from = smite::kNow, .era_to = smite::kNow, .hp_per_min = 30'000,
               .attack_per_min = 500, .team_gold = 150, .team_xp = 300, .smite_buff = smite::kGiantRage, .charges = true, .effigy_pct = 85},
    // the effigy the giant raises at 85 %: destroyed, the giant takes 15 % more damage for 15 s [V FIRE12]
    MonsterDef{.name = "Ash Effigy", .hp = 60'000, .attack = 0, .defence = 2'000, .elemental_defence = 2'000, .move_speed = 0, .attack_speed = 0,
               .attack_range = 0, .model_size = 2'000, .sight = 300, .gold = 20, .xp = 40, .patience = 0, .respawn_ms = 0, .hp_growth_pct = 0,
               .attack_growth_pct = 0, .gold_growth = 0, .xp_growth = 0, .role = smite::Role::Effigy},
    // Pyromancer → Flame Seer (Y12 / Smite 2: the giant-side mid camp at 10:00, respawn 4 min; its death leaves the Runic Bomb) [V FIRE12][V CA2]
    MonsterDef{.name = "Flame Seer", .boss = true, .aggressive = false, .hp = 250'000, .attack = 12'000, .defence = 2'000, .elemental_defence = 2'000,
               .move_speed = 30'000, .attack_speed = 60, .attack_range = 420, .range = Range::Ranged, .model_size = 3'500, .sight = 800, .gold = 100,
               .xp = 150, .patience = 900, .give_up_ms = 3'000, .reset_heal_pct = 8, .respawn_ms = 240'000, .first_spawn_ms = 600'000, .hp_growth_pct = 0,
               .attack_growth_pct = 0, .gold_growth = 0, .xp_growth = 0, .role = smite::Role::SoloObj, .era_from = smite::kY9, .era_to = smite::kNow,
               .hp_per_min = 25'000, .attack_per_min = 330, .def_per_min = 150, .team_gold = 40, .team_gold_per_min = 2, .team_gold_max = 120,
               .team_xp = 60, .team_xp_per_min = 4, .team_xp_max = 200, .charges = true, .drops_bomb = true},
    // Bull Demon King → Ox-Spirit King (Y12: the giant pit 2:00 → 15:00, respawn 2 min; Joust) [V FIRE12]
    MonsterDef{.name = "Ox-Spirit King", .boss = true, .hp = 300'000, .attack = 10'000, .defence = 3'800, .elemental_defence = 2'600,
               .move_speed = 28'000, .attack_speed = 55, .attack_range = 100, .model_size = 5'000, .sight = 800, .gold = 0, .xp = 0, .patience = 900,
               .give_up_ms = 3'000, .reset_heal_pct = 8, .respawn_ms = 120'000, .first_spawn_ms = 120'000, .hp_growth_pct = 0, .attack_growth_pct = 0,
               .gold_growth = 0, .xp_growth = 0, .role = smite::Role::OxKing, .era_from = smite::kY9, .era_to = smite::kNow, .hp_per_min = 10'000,
               .attack_per_min = 330, .def_per_min = 260, .team_gold = 55, .team_gold_per_min = 2, .team_gold_max = 150, .team_xp = 110,
               .team_xp_per_min = 3, .team_xp_max = 250, .smite_buff = smite::kOxSight, .despawn_ms = 900'000},
    // Totem of Ku → Totem of the Four Winds (S6 on: 1:00, back 1 min after taken, 300 HP + 200 each take, each team its own meter) [V DIG6][V FIRE12]
    MonsterDef{.name = "Totem of the Four Winds", .hp = 30'000, .attack = 0, .defence = 0, .elemental_defence = 0, .move_speed = 0, .attack_speed = 0,
               .attack_range = 0, .model_size = 2'000, .sight = 400, .gold = 0, .xp = 0, .patience = 0, .respawn_ms = 60'000, .first_spawn_ms = 60'000,
               .hp_growth_pct = 67, .attack_growth_pct = 0, .gold_growth = 0, .xp_growth = 0, .role = smite::Role::Totem, .era_from = smite::kS5,
               .era_to = smite::kNow, .team_gold = 50, .team_xp = 0, .smite_buff = smite::kTotemGust, .meter = true, .despawn_ms = 900'000},
    // buff camps [V FIRE12] (Y12: respawn 2 min after all died; [V STEAM] S1-S2: 3 / 4 min; clear 91 gold, 229 XP)
    MonsterDef{.name = "Fire-Ferret Manticore", .aggressive = false, .hp = 180'000, .attack = 6'500, .defence = 2'500, .elemental_defence = 2'500,
               .attack_speed = 60, .attack_range = 60, .model_size = 2'000, .sight = 700, .gold = 90, .xp = 220, .respawn_ms = 120'000, .hp_growth_pct = 0,
               .attack_growth_pct = 0, .gold_growth = 0, .xp_growth = 0, .role = smite::Role::BuffCamp, .hp_per_min = 8'000, .attack_per_min = 150,
               .smite_buff = smite::kDamage},
    MonsterDef{.name = "Pond Satyr-Spirit", .spirit = true, .hp = 160'000, .attack = 5'500, .defence = 2'000, .elemental_defence = 3'000,
               .attack_speed = 60, .attack_range = 380, .range = Range::Ranged, .model_size = 1'500, .sight = 700, .gold = 90, .xp = 220, .respawn_ms = 120'000,
               .hp_growth_pct = 0, .attack_growth_pct = 0, .gold_growth = 0, .xp_growth = 0, .role = smite::Role::BuffCamp, .hp_per_min = 8'000,
               .attack_per_min = 150, .smite_buff = smite::kMana},
    MonsterDef{.name = "Chimera of Three Nations", .hp = 180'000, .attack = 6'500, .defence = 2'500, .elemental_defence = 2'500,
               .attack_speed = 65, .attack_range = 60, .model_size = 2'000, .sight = 700, .gold = 90, .xp = 220, .respawn_ms = 120'000, .hp_growth_pct = 0,
               .attack_growth_pct = 0, .gold_growth = 0, .xp_growth = 0, .role = smite::Role::BuffCamp, .era_from = smite::kS1, .era_to = smite::kS1,
               .hp_per_min = 8'000, .attack_per_min = 150, .smite_buff = smite::kPurple},
    MonsterDef{.name = "Chimera of Three Nations", .hp = 180'000, .attack = 6'500, .defence = 2'500, .elemental_defence = 2'500,
               .attack_speed = 65, .attack_range = 60, .model_size = 2'000, .sight = 700, .gold = 90, .xp = 220, .respawn_ms = 120'000, .hp_growth_pct = 0,
               .attack_growth_pct = 0, .gold_growth = 0, .xp_growth = 0, .role = smite::Role::BuffCamp, .era_from = smite::kY9, .era_to = smite::kY9,
               .hp_per_min = 8'000, .attack_per_min = 150, .smite_buff = smite::kPurple},
    MonsterDef{.name = "Chimera of Three Nations", .hp = 180'000, .attack = 6'500, .defence = 2'500, .elemental_defence = 2'500,
               .attack_speed = 65, .attack_range = 60, .model_size = 2'000, .sight = 700, .gold = 90, .xp = 220, .respawn_ms = 120'000, .hp_growth_pct = 0,
               .attack_growth_pct = 0, .gold_growth = 0, .xp_growth = 0, .role = smite::Role::BuffCamp, .era_from = smite::kNow, .era_to = smite::kNow,
               .hp_per_min = 8'000, .attack_per_min = 150, .smite_buff = smite::kPurple2},
    MonsterDef{.name = "Saber-Moose Centaur", .hp = 170'000, .attack = 6'000, .defence = 2'500, .elemental_defence = 2'000,
               .move_speed = 34'000, .attack_speed = 65, .attack_range = 70, .model_size = 2'000, .sight = 700, .gold = 90, .xp = 220, .respawn_ms = 120'000,
               .hp_growth_pct = 0, .attack_growth_pct = 0, .gold_growth = 0, .xp_growth = 0, .role = smite::Role::BuffCamp, .hp_per_min = 8'000,
               .attack_per_min = 150, .smite_buff = smite::kSpeed},
    MonsterDef{.name = "Tree Dryad", .spirit = true, .hp = 150'000, .attack = 5'000, .defence = 2'000, .elemental_defence = 2'500, .attack_speed = 60,
               .attack_range = 360, .range = Range::Ranged, .model_size = 1'500, .sight = 700, .gold = 80, .xp = 200, .respawn_ms = 120'000, .hp_growth_pct = 0,
               .attack_growth_pct = 0, .gold_growth = 0, .xp_growth = 0, .role = smite::Role::BuffCamp, .era_from = smite::kY9, .era_to = smite::kY9,
               .hp_per_min = 7'000, .attack_per_min = 120, .smite_buff = smite::kSupport},
    MonsterDef{.name = "Sand Scorpion", .hp = 120'000, .attack = 5'000, .defence = 3'000, .elemental_defence = 2'000, .attack_speed = 70,
               .attack_range = 60, .model_size = 1'500, .sight = 700, .gold = 60, .xp = 150, .respawn_ms = 120'000, .hp_growth_pct = 0, .attack_growth_pct = 0,
               .gold_growth = 0, .xp_growth = 0, .role = smite::Role::BuffCamp, .era_from = smite::kY9, .era_to = smite::kNow, .hp_per_min = 6'000,
               .attack_per_min = 120, .smite_buff = smite::kShieldScorp},
    MonsterDef{.name = "Dune Scorpion", .hp = 120'000, .attack = 5'000, .defence = 3'000, .elemental_defence = 2'000, .attack_speed = 70,
               .attack_range = 60, .model_size = 1'500, .sight = 700, .gold = 60, .xp = 150, .respawn_ms = 120'000, .hp_growth_pct = 0, .attack_growth_pct = 0,
               .gold_growth = 0, .xp_growth = 0, .role = smite::Role::BuffCamp, .era_from = smite::kY9, .era_to = smite::kNow, .hp_per_min = 6'000,
               .attack_per_min = 120, .smite_buff = smite::kCdScorp},
    MonsterDef{.name = "Void Lurker", .spirit = true, .hp = 150'000, .attack = 6'000, .defence = 2'000, .elemental_defence = 3'000, .attack_speed = 60,
               .attack_range = 330, .range = Range::Ranged, .model_size = 1'500, .sight = 700, .gold = 65, .xp = 185, .respawn_ms = 120'000, .hp_growth_pct = 0,
               .attack_growth_pct = 0, .gold_growth = 0, .xp_growth = 0, .role = smite::Role::BuffCamp, .era_from = smite::kY9, .era_to = smite::kY9,
               .hp_per_min = 7'000, .attack_per_min = 120, .smite_buff = smite::kVoid},
    // harpies (XP camps): back camp 60 s [V FIRE12] (80 s, 71 gold / 170 XP [V STEAM]); the mid camps 150 s, two elders each
    MonsterDef{.name = "Wind Harpy", .spirit = true, .hp = 45'000, .attack = 3'000, .defence = 1'000, .elemental_defence = 1'000, .move_speed = 32'000,
               .attack_speed = 70, .attack_range = 260, .range = Range::Ranged, .model_size = 0, .sight = 700, .gold = 20, .xp = 50, .respawn_ms = 60'000,
               .hp_growth_pct = 0, .attack_growth_pct = 0, .gold_growth = 0, .xp_growth = 0, .role = smite::Role::Harpy, .hp_per_min = 2'000, .attack_per_min = 60},
    MonsterDef{.name = "Elder Wind Harpy", .spirit = true, .hp = 70'000, .attack = 4'000, .defence = 1'500, .elemental_defence = 1'500, .move_speed = 32'000,
               .attack_speed = 70, .attack_range = 280, .range = Range::Ranged, .model_size = 1'500, .sight = 700, .gold = 35, .xp = 80, .respawn_ms = 60'000,
               .hp_growth_pct = 0, .attack_growth_pct = 0, .gold_growth = 0, .xp_growth = 0, .role = smite::Role::Harpy, .hp_per_min = 3'000, .attack_per_min = 80},
    // the cyclops rogue → Bandit Brute (Y12, Smite 2: 25 gold, his stashes 25 each; Smite 2 alpha halves it [V CA2])
    MonsterDef{.name = "Bandit Brute", .aggressive = true, .hp = 120'000, .attack = 6'000, .defence = 2'500, .elemental_defence = 2'000,
               .attack_speed = 60, .attack_range = 70, .model_size = 2'500, .sight = 700, .gold = 25, .xp = 120, .respawn_ms = 180'000, .hp_growth_pct = 0,
               .attack_growth_pct = 0, .gold_growth = 0, .xp_growth = 0, .role = smite::Role::Rogue, .era_from = smite::kY9, .era_to = smite::kNow,
               .hp_per_min = 5'000, .attack_per_min = 100, .smite_buff = smite::kRogueAspect},
    // Smite 2 moon phases [V S2MAP]: the moon queen (phase 2, in the giant pit), the ancient fury (phase 3, in the fury pit), fire imps
    MonsterDef{.name = "Moon-Spirit Queen", .boss = true, .spirit = true, .hp = 225'000, .attack = 9'000, .defence = 2'700, .elemental_defence = 2'700,
               .attack_speed = 55, .attack_range = 380, .range = Range::Ranged, .model_size = 4'000, .sight = 800, .gold = 0, .xp = 0, .patience = 900,
               .give_up_ms = 3'000, .reset_heal_pct = 8, .respawn_ms = 0, .hp_growth_pct = 0, .attack_growth_pct = 0, .gold_growth = 0, .xp_growth = 0,
               .role = smite::Role::MoonQueen, .era_from = smite::kNow, .era_to = smite::kNow, .hp_per_min = 15'000, .attack_per_min = 300,
               .team_gold = 50, .team_xp = 100, .smite_buff = smite::kStarStrike},
    MonsterDef{.name = "Elder Cinder", .boss = true, .hp = 450'000, .attack = 14'000, .defence = 5'000, .elemental_defence = 5'000,
               .attack_speed = 50, .attack_range = 100, .model_size = 6'000, .sight = 800, .gold = 0, .xp = 0, .patience = 900, .give_up_ms = 3'000,
               .reset_heal_pct = 8, .respawn_ms = 0, .hp_growth_pct = 0, .attack_growth_pct = 0, .gold_growth = 0, .xp_growth = 0,
               .role = smite::Role::AncientFury, .era_from = smite::kNow, .era_to = smite::kNow, .hp_per_min = 20'000, .attack_per_min = 400,
               .team_gold = 100, .team_xp = 150, .charges = true},
    MonsterDef{.name = "Cinder Imp", .spirit = true, .hp = 25'000, .attack = 2'500, .defence = 500, .elemental_defence = 500, .move_speed = 34'000,
               .attack_speed = 80, .attack_range = 50, .model_size = -2'000, .sight = 600, .gold = 10, .xp = 30, .respawn_ms = 0, .hp_growth_pct = 0,
               .attack_growth_pct = 0, .gold_growth = 0, .xp_growth = 0, .role = smite::Role::Imp, .era_from = smite::kNow, .era_to = smite::kNow},
    // [U-693] Siege (removed 2022): the juggernaut at the centre; killed, it joins the killers' lane as a Siege Golem [V DIGMODE]
    MonsterDef{.name = "Siege Golem", .boss = true, .hp = 500'000, .attack = 15'000, .defence = 6'000, .elemental_defence = 6'000,
               .move_speed = 22'000, .attack_speed = 45, .attack_range = 140, .model_size = 6'000, .sight = 800, .gold = 100, .xp = 200, .patience = 800,
               .give_up_ms = 3'000, .reset_heal_pct = 8, .respawn_ms = 240'000, .hp_growth_pct = 0, .attack_growth_pct = 0, .gold_growth = 0,
               .xp_growth = 0, .role = smite::Role::Juggernaut, .hp_per_min = 20'000, .attack_per_min = 300},
    // Keep existing monster IDs stable for maps, mods and old recordings.
    MonsterDef{.name = "Korg", .boss = true, .aggressive = true, .spirit = true, .hp = 600'000, .attack = 12'000,
               .defence = 6'000, .elemental_defence = 6'000, .move_speed = 32'000, .attack_speed = 60, .attack_range = 190,
               .model_size = 6'000, .sight = 950, .gold = 300, .xp = 600, .patience = 1'400, .give_up_ms = 3'000, .reset_heal_pct = 8,
               .respawn_ms = 300'000, .team_reward = TeamReward::DragonGold, .team_value = 150, .aegis = true, .size = MonsterSize::Epic},
    // Paired camp leaders and followers. Stats and bounties from the historical Golem, Wolf and Wraith camp tables.
    MonsterDef{.name = "Cairn Golem", .hp = 134'000, .attack = 7'000, .defence = 1'200, .elemental_defence = 0,
               .attack_speed = 61, .model_size = 2'000, .gold = 81, .xp = 120, .respawn_ms = 75'000, .first_spawn_ms = 65'000,
               .gold_growth = 0, .xp_growth = 0, .size = MonsterSize::Great, .hp_at_18 = 268'000, .attack_at_18 = 24'500},
    MonsterDef{.name = "Cairn Shard", .hp = 48'000, .attack = 3'300, .defence = 1'200, .elemental_defence = 0,
               .attack_speed = 61, .model_size = -1'500, .gold = 14, .xp = 50, .respawn_ms = 75'000, .first_spawn_ms = 65'000,
               .gold_growth = 0, .xp_growth = 0, .hp_at_18 = 96'000, .attack_at_18 = 11'600},
    MonsterDef{.name = "Briar Wolf", .hp = 122'000, .attack = 4'000, .defence = 900, .elemental_defence = 0,
               .move_speed = 43'000, .attack_speed = 68, .model_size = 1'500, .gold = 68, .xp = 90, .respawn_ms = 75'000, .first_spawn_ms = 65'000,
               .gold_growth = 0, .xp_growth = 0, .size = MonsterSize::Great, .hp_at_18 = 244'000, .attack_at_18 = 14'000},
    MonsterDef{.name = "Briar Pup", .hp = 39'000, .attack = 1'500, .defence = 600, .elemental_defence = 0,
               .move_speed = 42'000, .attack_speed = 66, .model_size = -1'500, .gold = 14, .xp = 30, .respawn_ms = 75'000, .first_spawn_ms = 65'000,
               .gold_growth = 0, .xp_growth = 0, .hp_at_18 = 78'000, .attack_at_18 = 5'300},
    MonsterDef{.name = "Veil Wraith", .hp = 115'000, .attack = 5'200, .defence = 1'500, .elemental_defence = 0,
               .move_speed = 35'000, .attack_speed = 64, .attack_range = 350, .range = Range::Ranged, .model_size = 1'500,
               .gold = 70, .xp = 90, .respawn_ms = 75'000, .first_spawn_ms = 65'000, .gold_growth = 0, .xp_growth = 0,
               .size = MonsterSize::Great, .hp_at_18 = 230'000, .attack_at_18 = 18'200},
    MonsterDef{.name = "Veil Wisp", .hp = 23'000, .attack = 1'800, .defence = 500, .elemental_defence = 0,
               .move_speed = 35'000, .attack_speed = 64, .attack_range = 250, .range = Range::Ranged, .model_size = -1'500,
               .gold = 12, .xp = 30, .respawn_ms = 75'000, .first_spawn_ms = 65'000, .gold_growth = 0, .xp_growth = 0,
               .hp_at_18 = 46'000, .attack_at_18 = 6'300},
};
static_assert(kMonsters.size() <= 128);  // Unit::mob is a signed byte, -1 means no monster.

[[nodiscard]] constexpr int monster_index(std::string_view name) {
    for (std::size_t i = 0; i < kMonsters.size(); ++i)
        if (kMonsters[i].name == name) return int(i);
    return -1;
}

}  // namespace em
