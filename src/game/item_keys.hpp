#pragma once
// [U-718] Every plain key of an item (versions/<name>/version.txt: item.<name>.<key> = value) in one table: the parser
// (item_line, versions.cpp) and the item maker (apps/item_maker.cpp) both read it, so a key is written once. What is not here is
// written by hand in item_line: name, from, active, passive, group, limit, for_range, mech, aura, removed, quiet, use_stat1..3,
// stack_key, the stacking rule (same_source …) and every stat by its name (health … and pct_<stat>).
#include <array>
#include <cstdint>
#include <span>
#include <string_view>

#include "core/items.hpp"
#include "core/ward_rules.hpp"
#include "game/mechanics/lol_roles.hpp"
#include "game/world.hpp"

namespace em {

// Num: a number (scale = stored units per written unit; stat-like rows are written in points: 25 = +25); Flag: 0 / 1;
// Name: one of `names` (or its number); Bits: names joined by commas (or the number); Text: a text; Item: the name of an item; Skill:
// the name of an item skill
enum class IKind : std::uint8_t { Num, Flag, Name, Bits, Text, Item, Skill };

struct ItemKey {
    const char* key;
    const char* label;
    const char* sec;  // the block of the maker it is drawn in (nullptr: the maker draws it by hand)
    IKind kind;
    std::int32_t ItemDef::*i32 = nullptr;
    std::uint8_t ItemDef::*u8 = nullptr;
    std::int16_t ItemDef::*i16 = nullptr;
    std::uint16_t ItemDef::*u16 = nullptr;
    bool ItemDef::*flag = nullptr;
    std::string_view ItemDef::*text = nullptr;
    int scale = 1, lo = 0, hi = 100;  // the bar of the maker (a number may be typed beyond it)
    std::span<const char* const> names{};
};

// the blocks of the maker, in the order they are drawn
inline constexpr const char* kIkGives = "What it gives";
inline constexpr const char* kIkSold = "Where it is sold";
inline constexpr const char* kIkUse = "Its use (key)";
inline constexpr const char* kIkPassive = "Dota-like passive";
inline constexpr const char* kIkStacks = "Stacks";
inline constexpr const char* kIkHits = "On hit, skills, low health";
inline constexpr const char* kIkRevive = "Revive";
inline constexpr const char* kIkMinions = "Minions, monsters, gold";
inline constexpr const char* kIkVision = "Wards and sweeping";
inline constexpr const char* kIkJungle = "Jungle, roles, quests";
inline constexpr const char* kIkCharges = "Charges and drops";
inline constexpr const char* kIkForge = "Forging, evolving, texts";
inline constexpr const char* kItemSections[] = {kIkGives, kIkSold, kIkUse, kIkPassive, kIkStacks, kIkHits, kIkRevive, kIkMinions, kIkVision, kIkJungle, kIkCharges, kIkForge};

// the names the Name / Bits keys use (the order of their numbers)
inline constexpr const char* kIkSectionBits[] = {"Core", "League", "Dota", "Smite"};  // kItemSec* bits
inline constexpr const char* kIkStackOn[] = {"None", "AutoHit", "Kill", "Time", "Takedown", "AutoLeaves"};
inline constexpr const char* kIkDrop[] = {"CanDrop", "NeverLeaves", "FallsOnDeath"};
inline constexpr const char* kIkPet[] = {"None", "Gale", "Mossback", "Cinderclaw"};
inline constexpr const char* kIkSmiteVariant[] = {"None", "Challenging", "Chilling", "Blasting", "Scavenging"};
inline constexpr const char* kIkEnchant[] = {"None", "Warrior", "RunicEchoes", "Cinderhulk", "Bloodrazor"};
inline constexpr const char* kIkEraKind[] = {"None", "Support", "JungleItems", "Positions"};
static_assert(std::size(kIkSmiteVariant) == std::size_t(lol::SmiteVariant::Count) && std::size(kIkEnchant) == std::size_t(lol::Enchant::Count));
inline constexpr auto kIkWards = [] {  // 0 none, then 1 + WardId
    std::array<const char*, std::size_t(WardId::Count) + 1> a{"None"};
    for (std::size_t i = 0; i < std::size_t(WardId::Count); ++i) a[i + 1] = kWards[i].name.data();
    return a;
}();
inline constexpr auto kIkRoles = [] {  // 0 anyone, then 1 + Position (not Fill)
    std::array<const char*, 6> a{"Anyone"};
    for (std::size_t i = 0; i < 5; ++i) a[i + 1] = lol::kPositionNames[i];
    return a;
}();

namespace ik {
using Names = std::span<const char* const>;
constexpr ItemKey num(const char* sec, const char* key, const char* label, std::int32_t ItemDef::*f, int scale, int lo, int hi) {
    ItemKey k{key, label, sec, IKind::Num};
    k.i32 = f, k.scale = scale, k.lo = lo, k.hi = hi;
    return k;
}
constexpr ItemKey num(const char* sec, const char* key, const char* label, std::uint8_t ItemDef::*f, int lo, int hi) {
    ItemKey k{key, label, sec, IKind::Num};
    k.u8 = f, k.lo = lo, k.hi = hi;
    return k;
}
constexpr ItemKey num(const char* sec, const char* key, const char* label, std::int16_t ItemDef::*f, int lo, int hi) {
    ItemKey k{key, label, sec, IKind::Num};
    k.i16 = f, k.lo = lo, k.hi = hi;
    return k;
}
constexpr ItemKey flag(const char* sec, const char* key, const char* label, bool ItemDef::*f) {
    ItemKey k{key, label, sec, IKind::Flag};
    k.flag = f;
    return k;
}
constexpr ItemKey text(const char* sec, const char* key, const char* label, std::string_view ItemDef::*f, IKind kind = IKind::Text) {
    ItemKey k{key, label, sec, kind};
    k.text = f;
    return k;
}
constexpr ItemKey name(const char* sec, const char* key, const char* label, std::uint8_t ItemDef::*f, Names names) {
    ItemKey k{key, label, sec, IKind::Name};
    k.u8 = f, k.names = names;
    return k;
}
constexpr ItemKey bits(const char* sec, const char* key, const char* label, std::uint8_t ItemDef::*f, Names names) {
    ItemKey k{key, label, sec, IKind::Bits};
    k.u8 = f, k.names = names;
    return k;
}
constexpr ItemKey bits(const char* sec, const char* key, const char* label, std::uint16_t ItemDef::*f, Names names) {
    ItemKey k{key, label, sec, IKind::Bits};
    k.u16 = f, k.names = names;
    return k;
}
}  // namespace ik

inline constexpr ItemKey kItemKeys[] = {
    // ---- numbers by hand in the maker (its price, its use cooldown)
    ik::num(nullptr, "cost", "Price", &ItemDef::cost, 1, 0, 6'000),
    ik::num(nullptr, "active_cd_ms", "Use: cooldown (ms)", &ItemDef::active_cd_ms, 1, 0, 300'000),
    ik::flag(nullptr, "unique", "Unique", &ItemDef::unique),
    ik::flag(nullptr, "ghost", "Walks through units", &ItemDef::ghost),
    ik::flag(nullptr, "mythic", "Mythic (one per champion)", &ItemDef::mythic),
    ik::flag(nullptr, "consumed", "Used up when used", &ItemDef::consumed),
    // ---- what it gives (points as in the shop: 25 = +25; % rows: 25 = 25 %)
    ik::num(kIkGives, "health", "Health", &ItemDef::health, 100, 0, 2'000),
    ik::num(kIkGives, "attack", "Attack", &ItemDef::attack, 100, 0, 300),
    ik::num(kIkGives, "elemental_power", "Elemental power", &ItemDef::elemental_power, 100, 0, 400),
    ik::num(kIkGives, "defence", "Defence", &ItemDef::defence, 100, 0, 200),
    ik::num(kIkGives, "elemental_defence", "Elemental defence", &ItemDef::elemental_defence, 100, 0, 200),
    ik::num(kIkGives, "attack_speed", "Attack speed %", &ItemDef::attack_speed, 100, 0, 150),
    ik::num(kIkGives, "move_speed", "Move speed", &ItemDef::move_speed, 100, 0, 150),
    ik::num(kIkGives, "mana_regen_base_pct", "Base mana regeneration %", &ItemDef::mana_regen_base_pct, 100, 0, 500),
    ik::num(kIkGives, "move_speed_pct", "Move speed %", &ItemDef::move_speed_pct, 100, 0, 50),
    ik::num(kIkGives, "elemental_haste", "Elemental haste", &ItemDef::elemental_haste, 100, 0, 100),
    ik::num(kIkGives, "non_elemental_haste", "Non-elemental haste", &ItemDef::non_elemental_haste, 100, 0, 100),
    ik::num(kIkGives, "cast_speed", "Cast speed", &ItemDef::cast_speed, 100, 0, 100),
    ik::num(kIkGives, "skill_speed", "Skill speed", &ItemDef::skill_speed, 100, 0, 100),
    ik::num(kIkGives, "skill_width", "Skill width", &ItemDef::skill_width, 100, 0, 200),
    ik::num(kIkGives, "skill_length", "Skill length", &ItemDef::skill_length, 100, 0, 500),
    ik::num(kIkGives, "skill_range", "Skill range", &ItemDef::skill_range, 100, 0, 500),
    ik::num(kIkGives, "skill_radius", "Skill radius", &ItemDef::skill_radius, 100, 0, 200),
    ik::num(kIkGives, "elemental_lethality", "Elemental lethality", &ItemDef::elemental_lethality, 100, 0, 100),
    ik::num(kIkGives, "elemental_penetration", "Elemental penetration %", &ItemDef::elemental_penetration, 100, 0, 60),
    ik::num(kIkGives, "tenacity", "Tenacity %", &ItemDef::tenacity, 100, 0, 60),
    ik::num(kIkGives, "cc_amplify", "Stronger crowd control %", &ItemDef::cc_amplify, 100, 0, 50),
    ik::num(kIkGives, "lifesteal", "Life steal %", &ItemDef::lifesteal, 100, 0, 40),
    ik::num(kIkGives, "omnivamp", "Omnivamp %", &ItemDef::omnivamp, 100, 0, 40),
    ik::num(kIkGives, "spellvamp", "Spell vamp %", &ItemDef::spellvamp, 100, 0, 40),
    ik::num(kIkGives, "grievous_on_hit", "Healing cut on hit %", &ItemDef::grievous_on_hit, 100, 0, 100),
    ik::num(kIkGives, "crit_chance", "Critical chance %", &ItemDef::crit_chance, 100, 0, 100),
    ik::num(kIkGives, "crit_damage", "Critical damage %", &ItemDef::crit_damage, 100, 0, 150),
    ik::num(kIkGives, "arcane_power", "Arcane skill damage %", &ItemDef::arcane_power, 100, 0, 100),
    ik::num(kIkGives, "martial_power", "Martial skill damage %", &ItemDef::martial_power, 100, 0, 100),
    ik::num(kIkGives, "skill_amp", "Skill damage %", &ItemDef::skill_amp, 100, 0, 100),
    ik::num(kIkGives, "on_hit_dmg", "Damage on hit", &ItemDef::on_hit_dmg, 100, 0, 200),
    ik::num(kIkGives, "on_hit_max_hp", "On hit, % of max health", &ItemDef::on_hit_max_hp, 100, 0, 20),
    ik::num(kIkGives, "resist_water", "Resist water %", &ItemDef::resist_water, 100, 0, 60),
    ik::num(kIkGives, "resist_earth", "Resist earth %", &ItemDef::resist_earth, 100, 0, 60),
    ik::num(kIkGives, "resist_fire", "Resist fire %", &ItemDef::resist_fire, 100, 0, 60),
    ik::num(kIkGives, "resist_air", "Resist air %", &ItemDef::resist_air, 100, 0, 60),
    ik::num(kIkGives, "slow_resist", "Resist slows %", &ItemDef::slow_resist, 100, 0, 80),
    ik::num(kIkGives, "slow_resist_ice", "Resist slows of ice %", &ItemDef::slow_resist_ice, 100, 0, 80),
    ik::num(kIkGives, "wall_damage", "Damage to walls", &ItemDef::wall_damage, 100, 0, 300),
    ik::num(kIkGives, "wall_damage_stone", "Damage to stone walls", &ItemDef::wall_damage_stone, 100, 0, 300),
    ik::num(kIkGives, "wall_damage_ice", "Damage to ice walls", &ItemDef::wall_damage_ice, 100, 0, 300),
    ik::num(kIkGives, "wall_damage_metal", "Damage to metal walls", &ItemDef::wall_damage_metal, 100, 0, 300),
    ik::num(kIkGives, "model_size", "Model and hitbox size %", &ItemDef::model_size, 100, -40, 60),
    ik::num(kIkGives, "true_sight", "Sees invisible enemies within", &ItemDef::true_sight, 1, 0, 2'000),
    ik::flag(kIkGives, "unit_collision", "Body-blocks units", &ItemDef::unit_collision),
    ik::flag(kIkGives, "attack_while_moving", "Attacks while moving", &ItemDef::attack_while_moving),
    ik::flag(kIkGives, "scepter", "Upgrades the ultimate (scepter)", &ItemDef::scepter),
    // ---- where it is sold
    ik::bits(kIkSold, "section", "Sold only in sections", &ItemDef::section, kIkSectionBits),
    ik::bits(kIkSold, "replaced_in", "Not sold in sections", &ItemDef::replaced_in, kIkSectionBits),
    ik::bits(kIkSold, "feature", "Needs the Dota features", &ItemDef::feature, kFeatureNames),
    ik::text(kIkSold, "mod", "Only in the game-version mod", &ItemDef::mod),
    ik::flag(kIkSold, "classic_only", "Only in the classic rule sets", &ItemDef::classic_only),
    ik::flag(kIkSold, "mode_only", "Only where a mode lists it", &ItemDef::mode_only),
    ik::flag(kIkSold, "secret", "Only at a secret shop", &ItemDef::secret),
    ik::flag(kIkSold, "unsellable", "Never sold back", &ItemDef::unsellable),
    ik::num(kIkSold, "level_req", "Sold from champion level", &ItemDef::level_req, 0, 18),
    ik::num(kIkSold, "carry_max", "Carried at most (0 = no limit)", &ItemDef::carry_max, 0, 9),
    ik::name(kIkSold, "role", "Sold only to this position", &ItemDef::role, kIkRoles),
    ik::name(kIkSold, "era_kind", "Era rule", &ItemDef::era_kind, kIkEraKind),
    ik::num(kIkSold, "era_min", "Sold from era", &ItemDef::era_min, 0, 10),
    ik::num(kIkSold, "era_max", "Sold until era (255 = always)", &ItemDef::era_max, 0, 10),
    ik::bits(kIkSold, "eras", "Sold only in ward eras", &ItemDef::eras, kWardEraNames),
    ik::bits(kIkSold, "start_with", "Every champion starts with it in", &ItemDef::start_with, kWardEraNames),
    // ---- its use (the key)
    ik::text(kIkUse, "skill", "The item skill it casts", &ItemDef::skill, IKind::Skill),
    ik::num(kIkUse, "use_ms", "Use: lasts (ms)", &ItemDef::use_ms, 1, 0, 60'000),
    ik::num(kIkUse, "use_heal", "Use: heal", &ItemDef::use_heal, 100, 0, 500),
    ik::num(kIkUse, "use_shield", "Use: shield", &ItemDef::use_shield, 100, 0, 500),
    ik::num(kIkUse, "use_mana", "Use: resource back", &ItemDef::use_mana, 100, 0, 500),
    ik::num(kIkUse, "use_haste", "Use: move speed %", &ItemDef::use_haste, 1, 0, 100),
    ik::num(kIkUse, "use_slow", "Use: slows enemies %", &ItemDef::use_slow, 1, 0, 100),
    ik::num(kIkUse, "use_damage", "Use: damage to enemies", &ItemDef::use_damage, 100, 0, 500),
    ik::num(kIkUse, "use_dmg_atk", "Use: damage, % of my attack", &ItemDef::use_dmg_atk, 100, 0, 300),
    ik::num(kIkUse, "use_radius", "Use: reaches allies and enemies within", &ItemDef::use_radius, 1, 0, 1'500),
    ik::num(kIkUse, "use_enemy_range", "Use: target one enemy champion within range", &ItemDef::use_enemy_range, 1, 0, 1'500),
    ik::num(kIkUse, "use_drain_pct", "Targeted: drain % of max health, damage as minimum", &ItemDef::use_drain_pct, 1, 0, 100),
    ik::flag(kIkUse, "use_magic", "Targeted: magic damage", &ItemDef::use_magic),
    ik::num(kIkUse, "use_blink", "Use: blinks toward the cursor", &ItemDef::use_blink, 1, 0, 1'500),
    ik::flag(kIkUse, "use_cleanse", "Use: cleanses", &ItemDef::use_cleanse),
    // ---- the Dota-like passive: pv, pv2, pms, prange mean what the passive says
    ik::num(kIkPassive, "pv", "Passive: number 1", &ItemDef::pv, 1, 0, 500),
    ik::num(kIkPassive, "pv2", "Passive: number 2", &ItemDef::pv2, 1, 0, 500),
    ik::num(kIkPassive, "pms", "Passive: time (ms)", &ItemDef::pms, 1, 0, 60'000),
    ik::num(kIkPassive, "prange", "Passive: range", &ItemDef::prange, 1, 0, 3'000),
    // ---- stacks (stack_key is by hand)
    ik::num(kIkStacks, "stack_value", "Per stack (hundredths of its stat)", &ItemDef::stack_value, 1, 0, 2'000),
    ik::num(kIkStacks, "stack_max", "Most stacks", &ItemDef::stack_max, 1, 0, 100),
    ik::name(kIkStacks, "stack_on", "A stack comes with", &ItemDef::stack_on, kIkStackOn),
    ik::num(kIkStacks, "stack_ms", "Stack time (ms)", &ItemDef::stack_ms, 1, 0, 300'000),
    ik::flag(kIkStacks, "stack_reset", "All stacks lost on death", &ItemDef::stack_reset),
    // ---- on hit, skills, low health (League)
    ik::num(kIkHits, "on_hit_slow", "On hit: slows %", &ItemDef::on_hit_slow, 1, 0, 100),
    ik::num(kIkHits, "on_hit_cur_hp", "On hit: % of the target's current health", &ItemDef::on_hit_cur_hp, 100, 0, 20),
    ik::num(kIkHits, "on_hit_shred", "On hit: its defence cut % (6 stacks)", &ItemDef::on_hit_shred, 100, 0, 20),
    ik::num(kIkHits, "skill_slow", "Skills slow %", &ItemDef::skill_slow, 1, 0, 100),
    ik::num(kIkHits, "blade_dmg", "Blade: damage", &ItemDef::blade_dmg, 100, 0, 500),
    ik::num(kIkHits, "blade_atk", "Blade: % of my attack", &ItemDef::blade_atk, 100, 0, 300),
    ik::num(kIkHits, "blade_ap", "Blade: % of my elemental power", &ItemDef::blade_ap, 100, 0, 300),
    ik::num(kIkHits, "blade_cd_ms", "Blade: cooldown (ms)", &ItemDef::blade_cd_ms, 1, 0, 60'000),
    ik::num(kIkHits, "blade_slow", "Blade: slows %", &ItemDef::blade_slow, 1, 0, 100),
    ik::flag(kIkHits, "blade_magic", "Blade: magic damage", &ItemDef::blade_magic),
    ik::num(kIkHits, "low_hp_pct", "Shield when health is under %", &ItemDef::low_hp_pct, 1, 0, 100),
    ik::num(kIkHits, "low_hp_shield", "Shield: flat", &ItemDef::low_hp_shield, 100, 0, 1'000),
    ik::num(kIkHits, "low_hp_shield_pct", "Shield: % of max health", &ItemDef::low_hp_shield_pct, 100, 0, 100),
    ik::num(kIkHits, "low_hp_cd_ms", "Shield: cooldown (ms)", &ItemDef::low_hp_cd_ms, 1, 0, 300'000),
    ik::num(kIkHits, "reflect_pct", "Returns damage to attackers %", &ItemDef::reflect_pct, 100, 0, 100),
    ik::num(kIkHits, "reflect_grievous", "... and cuts their healing %", &ItemDef::reflect_grievous, 100, 0, 100),
    ik::num(kIkHits, "aura_dps", "Burns enemies around, per second", &ItemDef::aura_dps, 100, 0, 200),
    ik::num(kIkHits, "bolts", "Ranged attacks shoot extra bolts", &ItemDef::bolts, 0, 10),
    ik::num(kIkHits, "bolt_pct", "Bolt damage %", &ItemDef::bolt_pct, 0, 300),
    ik::num(kIkHits, "bolt_range", "Bolt range", &ItemDef::bolt_range, 0, 2'000),
    ik::num(kIkHits, "phantom_every", "Every n-th attack hits twice (0 = off)", &ItemDef::phantom_every, 0, 10),
    ik::num(kIkHits, "crack", "Skills: true damage to champions", &ItemDef::crack, 1, 0, 500),
    ik::num(kIkHits, "crack_leth", "... plus % of lethality", &ItemDef::crack_leth, 1, 0, 500),
    ik::num(kIkHits, "crack_cd_ms", "... every (ms)", &ItemDef::crack_cd_ms, 1, 0, 120'000),
    // ---- revive (a revive on death)
    ik::num(kIkRevive, "revive", "Revive (1 at the base, 2 where it died)", &ItemDef::revive, 1, 0, 2),
    ik::num(kIkRevive, "revive_ms", "Revive after (ms)", &ItemDef::revive_ms, 1, 0, 60'000),
    ik::num(kIkRevive, "revive_hp_pct", "Revive with health %", &ItemDef::revive_hp_pct, 1, 1, 100),
    ik::num(kIkRevive, "revive_cd_ms", "Revive again after (ms)", &ItemDef::revive_cd_ms, 1, 0, 600'000),
    // ---- minions, monsters, gold
    ik::num(kIkMinions, "vs_minion", "Damage to minions on hit", &ItemDef::vs_minion, 100, 0, 100),
    ik::num(kIkMinions, "vs_monster", "Damage to monsters on hit", &ItemDef::vs_monster, 100, 0, 100),
    ik::num(kIkMinions, "vs_monster_pct", "Damage to monsters %", &ItemDef::vs_monster_pct, 100, 0, 100),
    ik::num(kIkMinions, "monster_vamp", "Life steal on monsters %", &ItemDef::monster_vamp, 100, 0, 40),
    ik::num(kIkMinions, "monster_burn", "Burn on monsters (over 5 s)", &ItemDef::monster_burn, 1, 0, 500),
    ik::num(kIkMinions, "income", "Gold per 10 s", &ItemDef::income, 1, 0, 50),
    ik::num(kIkMinions, "glean_gold", "Gold per minion kill", &ItemDef::glean_gold, 1, 0, 10),
    ik::num(kIkMinions, "glean_kills", "... up to this many kills", &ItemDef::glean_kills, 1, 0, 300),
    ik::num(kIkMinions, "glean_bonus", "... then this gold once", &ItemDef::glean_bonus, 1, 0, 1'000),
    // ---- wards and sweeping
    ik::name(kIkVision, "ward", "The ward its use places", &ItemDef::ward, kIkWards),
    ik::num(kIkVision, "recharge_ms", "A charge comes back every (ms), level 1", &ItemDef::recharge_ms, 1, 0, 300'000),
    ik::num(kIkVision, "recharge_lv18_ms", "... at level 18 (ms)", &ItemDef::recharge_lv18_ms, 1, 0, 300'000),
    ik::flag(kIkVision, "refill", "Charges come back in the shop", &ItemDef::refill),
    ik::num(kIkVision, "sweep_ms", "Sweep: true sight lasts (ms)", &ItemDef::sweep_ms, 1, 0, 300'000),
    ik::num(kIkVision, "sweep_r", "Sweep: radius at level 1", &ItemDef::sweep_r, 0, 2'000),
    ik::num(kIkVision, "sweep_r18", "Sweep: radius at level 18", &ItemDef::sweep_r18, 0, 2'000),
    ik::bits(kIkVision, "sweep_sees", "Sweep: shows (none ticked = all)", &ItemDef::sweep_sees, kSeeNames),
    ik::flag(kIkVision, "sweep_point", "Sweep: at the aimed point", &ItemDef::sweep_point),
    ik::flag(kIkVision, "sweep_disables", "Sweep: disables the wards it shows", &ItemDef::sweep_disables),
    // ---- jungle, roles, quests
    ik::flag(kIkJungle, "jungle", "A jungle item", &ItemDef::jungle),
    ik::name(kIkJungle, "pet", "Jungle hatchling", &ItemDef::pet, kIkPet),
    ik::name(kIkJungle, "smite_variant", "Changes Spirit Strike", &ItemDef::smite_variant, kIkSmiteVariant),
    ik::name(kIkJungle, "enchant", "Enchantment", &ItemDef::enchant, kIkEnchant),
    ik::num(kIkJungle, "quest_gold", "Quest: gold to earn", &ItemDef::quest_gold, 1, 0, 3'000),
    ik::text(kIkJungle, "quest_to", "Quest: turns into", &ItemDef::quest_to, IKind::Item),
    ik::num(kIkJungle, "riches", "Shared Bounty (1 = 20 s, 2 = 35 s)", &ItemDef::riches, 0, 2),
    ik::num(kIkJungle, "smite_uses", "Spirit Strikes that turn it", &ItemDef::smite_uses, 0, 20),
    ik::text(kIkJungle, "quest_up", "Heart Bender trial turns it into", &ItemDef::quest_up, IKind::Item),
    // ---- charges and drops
    ik::num(kIkCharges, "charges", "Charges (0 = not a charged item)", &ItemDef::charges, 0, 20),
    ik::name(kIkCharges, "drop", "Dropping", &ItemDef::drop, kIkDrop),
    ik::flag(kIkCharges, "dropped", "Only dropped, never sold", &ItemDef::dropped),
    ik::flag(kIkCharges, "aegis", "An extra life when picked up", &ItemDef::aegis),
    ik::flag(kIkCharges, "shard", "Used up for a permanent shard", &ItemDef::shard),
    ik::flag(kIkCharges, "courier", "Bought: the team's courier", &ItemDef::courier),
    // ---- forging, evolving, texts
    ik::text(kIkForge, "upgrade", "Forged into (masterwork)", &ItemDef::upgrade, IKind::Item),
    ik::flag(kIkForge, "masterwork", "A masterwork (only forged)", &ItemDef::masterwork),
    ik::text(kIkForge, "evolve_to", "Evolves into", &ItemDef::evolve_to, IKind::Item),
    ik::num(kIkForge, "evolve_level", "Evolves at champion level", &ItemDef::evolve_level, 1, 0, 18),
    ik::num(kIkForge, "evolve_stacks", "Evolves after stacks", &ItemDef::evolve_stacks, 1, 0, 100),
    ik::flag(kIkForge, "evolution", "The result of an evolution (never sold)", &ItemDef::evolution),
    ik::text(kIkForge, "icon", "Picture of this item", &ItemDef::icon, IKind::Item),
    ik::text(kIkForge, "info", "One line of effect text", &ItemDef::info),
};

[[nodiscard]] constexpr const ItemKey* find_item_key(std::string_view key) {
    for (const ItemKey& k : kItemKeys)
        if (key == k.key) return &k;
    return nullptr;
}
// what a key may hold, for a typed number (the stored field's range, in the written unit)
[[nodiscard]] constexpr std::int64_t item_key_min(const ItemKey& k) { return k.i32 ? -100'000'000 / k.scale : k.i16 ? -32'768 : 0; }
[[nodiscard]] constexpr std::int64_t item_key_max(const ItemKey& k) { return k.i32 ? 100'000'000 / k.scale : k.i16 ? 32'767 : 255; }

}  // namespace em
