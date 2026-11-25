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
    bool body_blocks = false;    // [X-96] (old switch: every unit blocks now [U-367])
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
};

inline constexpr std::array kMonsters = {
    MonsterDef{.name = "Wandering Spirit", .spirit = true},
    MonsterDef{.name = "Spirit Wolf", .spirit = true},
    MonsterDef{.name = "Cursed Spirit", .body = &kSlimBody, .aggressive = true, .spirit = true, .hp = 120'000, .attack = 5'000, .defence = 2'500,
               .elemental_defence = 2'500, .move_speed = 31'000, .attack_speed = 60, .attack_range = 380, .range = Range::Ranged,
               .sight = 700, .gold = 85, .xp = 160, .size = MonsterSize::Great},
    MonsterDef{.name = "Angry Beast", .aggressive = true, .body_blocks = true, .hp = 220'000, .attack = 6'500,
               .defence = 2'500, .elemental_defence = 2'500, .move_speed = 31'000, .attack_speed = 65, .sight = 700, .gold = 110, .xp = 200, .size = MonsterSize::Great},
    MonsterDef{.name = "Bandit", .aggressive = true, .hp = 90'000, .attack = 4'000, .defence = 2'500, .elemental_defence = 2'500,
               .move_speed = 31'000, .attack_speed = 75, .sight = 700, .gold = 60, .xp = 110, .size = MonsterSize::Medium},
    MonsterDef{.name = "Bandit Archer", .aggressive = true, .hp = 80'000, .attack = 4'000, .defence = 2'500, .elemental_defence = 2'500,
               .move_speed = 31'000, .attack_speed = 75, .attack_range = 420, .range = Range::Ranged, .sight = 700, .gold = 60, .xp = 110, .size = MonsterSize::Medium},
    MonsterDef{.name = "Face Stealer", .boss = true, .body_blocks = true, .hp = 600'000, .attack = 12'000,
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
    MonsterDef{.name = "Great Gloom", .boss = true, .body_blocks = true, .hp = 1'779'200, .attack = 35'100, .defence = 10'400, .elemental_defence = 6'700,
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
    MonsterDef{.name = "Spirit Herald", .boss = true, .body_blocks = true, .hp = 1'171'800, .attack = 9'950, .defence = 8'800, .elemental_defence = 5'900,
               .move_speed = 32'500, .attack_speed = 40, .attack_range = 80, .model_size = 6'000, .sight = 900, .gold = 100, .xp = 240,
               .patience = 1'200, .give_up_ms = 3'000, .reset_heal_pct = 8, .respawn_ms = 360'000},
    MonsterDef{.name = "Spirit Charger", .body_blocks = true, .hp = 405'900, .attack = 8'000, .defence = 6'600, .elemental_defence = 4'800,
               .move_speed = 42'500, .attack_speed = 50, .attack_range = 80, .model_size = 3'500, .sight = 900, .gold = 25, .xp = 0},
    // Atakhan (2025): its three forms — Voracious, Ruinous, Thornbound
    MonsterDef{.name = "Hungering Spirit", .boss = true, .body_blocks = true, .hp = 800'000, .attack = 13'700, .defence = 9'000, .elemental_defence = 7'500,
               .move_speed = 35'000, .attack_speed = 100, .attack_range = 80, .model_size = 7'000, .sight = 900, .gold = 50, .xp = 300,
               .patience = 1'000, .give_up_ms = 3'000, .reset_heal_pct = 8, .respawn_ms = 3'600'000},
    MonsterDef{.name = "Ravaging Spirit", .boss = true, .body_blocks = true, .hp = 800'000, .attack = 13'700, .defence = 9'000, .elemental_defence = 7'500,
               .move_speed = 35'000, .attack_speed = 100, .attack_range = 80, .model_size = 7'500, .sight = 900, .gold = 50, .xp = 300,
               .patience = 1'000, .give_up_ms = 3'000, .reset_heal_pct = 8, .respawn_ms = 3'600'000},
    MonsterDef{.name = "Thorned Spirit", .boss = true, .body_blocks = true, .hp = 800'000, .attack = 13'700, .defence = 9'000, .elemental_defence = 7'500,
               .move_speed = 35'000, .attack_speed = 100, .attack_range = 80, .model_size = 7'000, .sight = 900, .gold = 50, .xp = 300,
               .patience = 1'000, .give_up_ms = 3'000, .reset_heal_pct = 8, .respawn_ms = 3'600'000},
    // the Rift Scuttler: passive, runs from its attackers ([merge] sec-roles made the same crab: one row, the objective system runs it;
    // its size is the roles' Medium for the jungle rules)
    MonsterDef{.name = "River Crab", .hp = 155'000, .attack = 3'500, .defence = 4'200, .elemental_defence = 4'200, .move_speed = 25'500,
               .attack_speed = 64, .attack_range = 40, .model_size = 1'000, .sight = 700, .gold = 55, .xp = 100, .patience = 3'000,
               .respawn_ms = 150'000, .size = MonsterSize::Medium},
    // Vilemaw (Twisted Treeline)
    MonsterDef{.name = "Web Mother", .boss = true, .body_blocks = true, .hp = 593'100, .attack = 11'300, .defence = 7'500, .elemental_defence = 4'500,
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
    MonsterDef{.name = "Ancient Colossus", .boss = true, .body_blocks = true, .hp = 550'000, .attack = 7'500, .defence = 20'000,
               .elemental_defence = 0, .move_speed = 27'000, .attack_speed = 100, .attack_range = 100, .model_size = 8'000, .sight = 900,
               .gold = 225, .xp = 400, .patience = 900, .give_up_ms = 3'000, .reset_heal_pct = 8, .respawn_ms = 480'000, .hp_growth_pct = 0,
               .attack_growth_pct = 0, .gold_growth = 0, .xp_growth = 0, .team_reward = TeamReward::DragonGold, .team_value = 125, .dota = 1},
    MonsterDef{.name = "Spirit Idol", .boss = true, .body_blocks = true, .hp = 250'100, .attack = 0, .defence = 13'700, .elemental_defence = 0,
               .move_speed = 0, .attack_speed = 0, .attack_range = 0, .model_size = 5'000, .sight = 600, .gold = 0, .xp = 0, .patience = 0,
               .reset_heal_pct = 0, .respawn_ms = 600'000, .hp_growth_pct = 0, .attack_growth_pct = 0, .gold_growth = 0, .xp_growth = 0, .dota = 2},
};

[[nodiscard]] constexpr int monster_index(std::string_view name) {
    for (std::size_t i = 0; i < kMonsters.size(); ++i)
        if (kMonsters[i].name == name) return int(i);
    return -1;
}

}  // namespace em
