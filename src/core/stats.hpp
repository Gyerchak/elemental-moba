#pragma once
// [U-39, U-40, U-53..U-58, U-60..U-64, U-127] Stats, resources, damage.
// All values are integers in hundredths (100 = 1.00) — deterministic [X-04].
#include <algorithm>
#include <array>
#include <cstdint>
#include <utility>

namespace em {

struct Stat {
    std::int32_t base = 0;
    std::int32_t bonus = 0;
    [[nodiscard]] constexpr std::int32_t total() const { return base + bonus; }
};

enum class Range : std::uint8_t { Melee, Ranged };  // [U-39]

// [U-60..U-64]
enum class ResourceKind : std::uint8_t {
    Water,   // env-based regen + collection range [U-60]
    Fuel,    // [U-268] fire "calm flame": breath (regenerates) + life (when empty, the rest is paid with HP ×2)
    None,    // earth: slow casts, long CDs [U-62]; air: free, low CD [U-63]
    Ammo,    // non-benders [U-64]
    Energy,  // non-benders [U-64]
    Rage,    // [U-268][?-10] fire: chaotic flame — filled by dealing / taking damage, drains out of combat
    Mana,    // [U-476] Dota 2 / LoL mana: regenerates; Intelligence adds max mana and regen (dota.cpp)
};
// [U-268] fire fuel numbers (Claude idea placeholders)
inline constexpr std::int32_t kLifePerFuel = 2;        // calm flame: 1 missing fuel = 2 HP
inline constexpr std::int32_t kRageBoostPct = 20;      // a skill paid fully with rage deals +20 %
inline constexpr std::int32_t kRageDealtPct = 10;      // rage gained = 10 % of damage dealt …
inline constexpr std::int32_t kRageTakenPct = 5;       // … and 5 % of damage taken
inline constexpr std::int64_t kRageCombatMs = 5'000;   // drains after 5 s without fighting

struct Stats {
    Stat health, defence, elemental_defence;
    Stat attack;               // base + bonus [U-39]
    Stat elemental_power;      // base + bonus, replaces AP [U-39]
    Stat attack_speed;         // [U-39]
    Stat move_speed;           // [U-39]
    Stat turn_rate;            // [U-74]
    std::int32_t elemental_lethality = 0;    // flat elemental pen [U-40]
    std::int32_t elemental_penetration = 0;  // % elemental pen, 100 = 1 % [U-40]
    std::int32_t elemental_haste = 0;        // [U-57]
    std::int32_t non_elemental_haste = 0;    // [U-57]
    // Items [U-113] and timed effects [U-114] add to the fields below.
    std::int32_t cast_speed = 0;             // shortens cast time [U-53][U-114]
    std::int32_t skill_speed = 0;            // projectile speed [U-54]
    std::int32_t skill_width = 0;            // [U-54]
    std::int32_t skill_length = 0;           // [U-54]
    std::int32_t skill_range = 0;            // [U-113]
    std::int32_t skill_radius = 0;           // [U-113] on top of radius_bonus()
    std::int32_t water_collect_range = 0;    // [U-60]
    std::int32_t tenacity = 0;               // [U-127] shorter CC on me, 100 = 1 %
    std::int32_t cc_amplify = 0;             // [U-127] longer CC I apply, 100 = 1 %
    std::int32_t model_size = 0;             // [U-129] bonus model + hitbox size, 100 = 1 % (can be < 0)
    // [U-136] Less damage taken from one element, 100 = 1 %. [X-74] capped at 60 %.
    std::int32_t resist_water = 0, resist_earth = 0, resist_fire = 0, resist_air = 0;
    std::int32_t slow_resist = 0, slow_resist_ice = 0;  // [U-218] 100 = 1 %, non-ice / ice slows, cap 80 %
    std::int32_t move_speed_pct = 0;                    // [U-219] bonus % move speed, 100 = 1 %
    // [U-288] extra damage against player-made walls, 100 = 1 %: all walls / only one kind (they add up)
    std::int32_t wall_damage = 0, wall_damage_stone = 0, wall_damage_ice = 0, wall_damage_metal = 0;
    // [U-416] classic rule sets only (LoL- / Dota-like; the elemental rules ignore them [U-316]), 100 = 1 %
    std::int32_t lifesteal = 0;       // heal by this % of autoattack damage dealt
    std::int32_t omnivamp = 0;        // heal by this % of ALL damage dealt
    std::int32_t grievous_on_hit = 0; // hits put "grievous wounds" on the target: its healing −this % for 3 s
    std::int32_t champion_vamp = 0;   // [U-468] heal by this % of damage dealt to CHAMPIONS (e.g. a dash skill's passive)
    std::int32_t spellvamp = 0;       // [U-473] heal by this % of SKILL damage dealt
    std::int32_t on_hit_dmg = 0;      // [U-473] on-hit: + flat damage on every autoattack hit (hundredths)
    std::int32_t on_hit_max_hp = 0;   // [U-473] on-hit: + this % of the target's max HP (100 = 1 %)
    // [U-475] League of Legends: ability power (skills scale with SkillDef::ap), magic penetration flat / % — the
    // magic damage of this game is the non-physical damage (vs elemental defence), so they add to the elemental pens
    std::int32_t ability_power = 0, magic_pen = 0, magic_pen_pct = 0;
    // [U-482] LoL-MODIFIED (this game's own LoL-style stats): ability power that only one kind of champion uses —
    //   skill power = ability power for NON-mages only, magic power = ability power for MAGES only (hundredths)
    std::int32_t skill_power = 0, magic_power = 0;
    // [U-484] LoL: self-healing % (heals I give MYSELF), heal & shield power % (heals / shields I give anyone);
    //         LoL-modified: buff power % (EVERY buff I give: heals, shields, hastes, form bonuses, item active buffs,
    //         and the effects of the jungle buffs I carry). 100 = 1 %
    std::int32_t self_heal = 0, heal_shield_power = 0, buff_power = 0;
    std::int32_t quiet = 0;  // [U-345] others hear me less: 100 = 1 %
    // [U-476] Dota 2 (dota.cpp): attributes (hundredths of a point), regen per second (hundredths), magic resistance
    // and evasion (100 = 1 %; [U-588] evasion = every hit, Dota's autoattack evasion is auto_evasion), bash (chance / stun ms / damage), damage block (flat hundredths, chance), true strike,
    // mana break (mana burned per hit, hundredths), heal amplification
    std::int32_t strength = 0, agility = 0, intelligence = 0;
    std::int32_t hp_regen = 0, mana_regen = 0, magic_resist = 0, evasion = 0;
    std::int32_t bash_chance = 0, bash_ms = 0, bash_dmg = 0, damage_block = 0, block_chance = 0, true_strike = 0, mana_break = 0;
    std::int32_t heal_amp = 0;
    std::int32_t mana_regen_base_pct = 0;  // 100 = 1% of the champion’s base mana regeneration
    std::int32_t hp_regen_base_pct = 0;  // [U-613] + this % of the BASE HP regen (hp_regen holds base + every bonus), 100 = 1 %
    // [U-612] LoL: my hits cut the target's HP regeneration by this % for 3 s (grievous_on_hit cuts the other healing);
    // destroy this % of its shields at once; shields it gains in the next 3 s lose this % (the strongest of each counts)
    std::int32_t regen_cut_on_hit = 0, shield_break = 0, shield_break_on_hit = 0;
    std::int32_t true_sight = 0;  // [U-478] sees invisible enemies within this radius (units)
    // [U-463] critical strikes (autoattacks of champions that can crit: ChampionDef::crits), 100 = 1 %
    std::int32_t crit_chance = 0, crit_damage = 17'500;  // 0 % / 175 % of the hit
    // [U-464] skill power by kind of skill, % more skill damage (100 = 1 %), on top of elemental power:
    //   arcane = non-elemental magic skills, martial = non-magic (physical) skills, skill = every skill
    std::int32_t arcane_power = 0, martial_power = 0, skill_amp = 0;
    // [U-588] Margonem-like (game/mechanics/chances.cpp), 100 = 1 %. The evasions that fit a hit add up (evasion = every
    // hit, the others only their kind of hit; "attack" = autoattack), capped by the rule evasion_cap; cc_evasion dodges
    // only the crowd control. untouchable dodges even an unavoidable hit (as if gone from the map). effect_chance: + this
    // many % points on every "X % chance" of my skills' effects.
    std::int32_t skill_evasion = 0, elemental_evasion = 0, nonelem_skill_evasion = 0, cc_evasion = 0, auto_evasion = 0,
                 elemental_auto_evasion = 0, ranged_evasion = 0, ranged_elemental_evasion = 0, melee_evasion = 0, untouchable = 0;
    std::int32_t effect_chance = 0;
    // [U-588] criticals (chances 100 = 1 %; damages are multipliers, 15'000 = × 1.5): any hit may crit (autoattacks and
    // skills: "critical damage"), a crit crits once more ("critical critical strike"), "very" (× very_damage: all damage,
    // the CC's duration and strength), critical CC (duration and strength / only the duration / only the strength)
    std::int32_t any_crit_chance = 0, double_crit_chance = 0, very_chance = 0, very_damage = 20'000;
    std::int32_t cc_crit_chance = 0, cc_dur_crit_chance = 0, cc_eff_crit_chance = 0, cc_crit_damage = 15'000;
    // [U-590] Smite-like critical SKILL damage: chance and multiplier (champions: the base comes from the rule values)
    std::int32_t skill_crit_chance = 0, skill_crit_damage = 15'000;
    // [U-614] League section (mechanics/lol.cpp), 100 = 1 %: damage dealt (minus = an Exhaust-like weakness); vamp of physical / magic
    // (non-physical) / true damage; skills apply this % of my on-hit effects; charged autoattacks (every 4th) throw lightning of
    // chain_dmg (hundredths) to up to 5 enemies; every 3rd autoattack hits again for double_hit % of it (its on-hits too)
    std::int32_t damage_dealt = 0, physical_vamp = 0, magic_vamp = 0, true_vamp = 0, on_hit_skills = 0, chain_dmg = 0, double_hit = 0;
    std::int32_t mana = 0;  // [U-656] Dota-like: + max mana (hundredths; champions whose resource is mana)
    // ---- [fin-sections] [U-317] adaptive stats (apply_adaptive turns them into real stats at the end of step 2 of [X-287]),
    // hastes of one kind of skill, physical penetration. adaptive_resource / _speed / _pen and physical_pen: 100 = 1 %;
    // adaptive_damage / _lethality, physical_lethality: hundredths of points; ultimate / basic haste: like the hastes
    std::int32_t adaptive_resource = 0, adaptive_damage = 0, adaptive_speed = 0, adaptive_pen = 0, adaptive_lethality = 0;
    std::int32_t ultimate_haste = 0, basic_haste = 0, physical_pen = 0, physical_lethality = 0;
    // ---- [fin-bending] [U-314] ELEMENTAL STRENGTH, 100 = 1.00 = the standard: how heavy a wall the bender bends (World::bend_power) and
    // a little more damage (+0.5 % per 0.01 above 1.00) — for the skills it covers: earth skills of earthbenders, ice skills of
    // waterbenders, every bending skill of an Avatar (World::strength_covers). Items, runes, buffs: flat (+0.10) or % (+10 %)
    std::int32_t elemental_strength = 0;
    // ---- [looks2] [U-764] post-mitigation damage (core, every rule set: World::post_mitigation): what is left of a hit after the defences,
    // the damage block and the damage-reduction statuses changes once more. post_mit_dealt: + % of the damage I deal (minus = less);
    // post_mit_taken: + % of the damage I take (minus = less, at most −90 % in all); 100 = 1 %. post_mit_block: hundredths of points off
    // every hit I take after that (not true / absolute damage, not damage over time)
    std::int32_t post_mit_dealt = 0, post_mit_taken = 0, post_mit_block = 0;
    Range range = Range::Melee;
    ResourceKind resource = ResourceKind::None;
};

// [U-462][U-468] One name per adjustable number: skills' "while learned" bonuses (SkillDef::learned), .champ keys,
// tooltips. Values in the stat's own unit (hundredths for health / attack / power / %, units for ranges).
enum class StatKey : std::uint8_t {
    Health, Attack, ElementalPower, Defence, ElementalDefence, AttackSpeed, MoveSpeed, MoveSpeedPct, ElementalHaste,
    NonElementalHaste, CastSpeed, Tenacity, Lifesteal, Omnivamp, ChampionVamp, CritChance, CritDamage, ArcanePower,
    MartialPower, SkillAmp, SkillRange, SkillRadius, Spellvamp, OnHitDamage, OnHitMaxHp,
    AbilityPower, MagicPen, MagicPenPct,                                                   // [U-475] LoL
    Strength, Agility, Intelligence, HpRegen, ManaRegen, MagicResist, Evasion, BashChance,  // [U-476] Dota 2
    BashMs, BashDamage, DamageBlock, BlockChance, TrueStrike, ManaBreak, HealAmp,
    SkillPower, MagicPower,                                                                 // [U-482] LoL-modified
    ModelSize, ElementalPenetration,                                                        // [U-483] (setup tables)
    SelfHeal, HealShieldPower, BuffPower,                                                   // [U-484]
    Quiet,                                                                                  // [U-345] others hear me less: 100 = 1 %
    Lethality, CcAmplify, SkillSpeed, SkillWidth, SkillLength, SlowResist,                  // [U-624] the item-only stats get names too
    HpRegenBasePct,                                                                         // [U-613] % of the base HP regen
    GrievousOnHit, RegenCutOnHit, ShieldBreak, ShieldBreakOnHit,                            // [U-612] LoL: healing / regen cut, shield breaking
    Haste,                                                                                  // [U-614] both hastes at once (cooldown buffs / debuffs)
    SkillEvasion, ElementalEvasion, NonElemSkillEvasion, CcEvasion, AutoEvasion,            // [U-588] Margonem-like evasions …
    ElementalAutoEvasion, RangedEvasion, RangedElementalEvasion, MeleeEvasion, Untouchable,
    EffectChance,                                                                           // … the chance of skill effects …
    AnyCritChance, DoubleCritChance, VeryChance, VeryDamage,                                // … and the criticals
    CcCritChance, CcDurCritChance, CcEffCritChance, CcCritDamage,
    SkillCritChance, SkillCritDamage,                                                       // [U-590] Smite-like
    DamageDealt, PhysicalVamp, MagicVamp, TrueVamp, OnHitSkills, ChainDamage, DoubleHit,   // [U-614] League section
    Mana,                                                                                   // [U-656] Dota-like items: + max mana
    AdaptiveResource, AdaptiveDamage, AdaptiveSpeed, AdaptivePen, AdaptiveLethality,       // [fin-sections] [U-317]
    UltimateHaste, BasicHaste, PhysicalPen, PhysicalLethality,
    ElementalStrength,                                                                      // [fin-bending] [U-314]
    ResistWater, ResistEarth, ResistFire, ResistAir,                                        // [avl-b6] [U-719] less damage of one element (100 = 1 %, max 60 %)
    PostMitigationPct, PostMitigationTakenPct, PostMitigationBlock,                         // [U-764] core
    Count
};
inline constexpr const char* kStatKeyNames[] = {
    "health", "attack", "elemental_power", "defence", "elemental_defence", "attack_speed", "move_speed", "move_speed_pct",
    "elemental_haste", "non_elemental_haste", "cast_speed", "tenacity", "lifesteal", "omnivamp", "champion_vamp", "crit_chance",
    "crit_damage", "arcane_power", "martial_power", "skill_amp", "skill_range", "skill_radius", "spellvamp", "on_hit_damage",
    "on_hit_max_hp", "ability_power", "magic_pen", "magic_pen_pct", "strength", "agility", "intelligence", "hp_regen",
    "mana_regen", "magic_resist", "evasion", "bash_chance", "bash_ms", "bash_damage", "damage_block", "block_chance",
    "true_strike", "mana_break", "heal_amp", "skill_power", "magic_power", "model_size", "elemental_penetration", "self_heal", "heal_shield_power", "buff_power", "quiet",
    "lethality", "cc_amplify", "skill_speed", "skill_width", "skill_length", "slow_resist",
    "hp_regen_base_pct", "grievous_on_hit", "regen_cut_on_hit", "shield_break", "shield_break_on_hit", "haste",
    "skill_evasion", "elemental_evasion", "non_elemental_skill_evasion", "cc_evasion", "auto_evasion", "elemental_auto_evasion",
    "ranged_evasion", "ranged_elemental_evasion", "melee_evasion", "untouchable", "effect_chance", "any_crit_chance",
    "double_crit_chance", "very_chance", "very_damage", "cc_crit_chance", "cc_duration_crit_chance", "cc_effect_crit_chance",
    "cc_crit_damage", "skill_crit_chance", "skill_crit_damage", "damage_dealt", "physical_vamp", "magic_vamp", "true_vamp",
    "on_hit_skills", "chain_damage", "double_hit", "mana",
    "adaptive_resource", "adaptive_damage", "adaptive_speed", "adaptive_penetration", "adaptive_lethality",  // [fin-sections] [U-317]
    "ultimate_haste", "basic_haste", "physical_pen", "physical_lethality",  // (physical_pen: the name physical_penetration is the Smite mechanic's)
    "elemental_strength",  // ([fin-bending] [U-314])
    "resist_water", "resist_earth", "resist_fire", "resist_air",  // ([avl-b6] [U-719] as the items' resists)
    "post_mitigation_pct", "post_mitigation_taken_pct", "post_mitigation_block"};  // [U-764]
static_assert(std::size(kStatKeyNames) == std::size_t(StatKey::Count));
constexpr void add_stat(Stats& s, StatKey k, std::int32_t v) {
    switch (k) {
        case StatKey::Health: s.health.bonus += v; break;
        case StatKey::Attack: s.attack.bonus += v; break;
        case StatKey::ElementalPower: s.elemental_power.bonus += v; break;
        case StatKey::Defence: s.defence.bonus += v; break;
        case StatKey::ElementalDefence: s.elemental_defence.bonus += v; break;
        case StatKey::AttackSpeed: s.attack_speed.bonus += v; break;
        case StatKey::MoveSpeed: s.move_speed.bonus += v; break;
        case StatKey::MoveSpeedPct: s.move_speed_pct += v; break;
        case StatKey::ElementalHaste: s.elemental_haste += v; break;
        case StatKey::NonElementalHaste: s.non_elemental_haste += v; break;
        case StatKey::CastSpeed: s.cast_speed += v; break;
        case StatKey::Tenacity: s.tenacity += v; break;
        case StatKey::Lifesteal: s.lifesteal += v; break;
        case StatKey::Omnivamp: s.omnivamp += v; break;
        case StatKey::ChampionVamp: s.champion_vamp += v; break;
        case StatKey::CritChance: s.crit_chance += v; break;
        case StatKey::CritDamage: s.crit_damage += v; break;
        case StatKey::ArcanePower: s.arcane_power += v; break;
        case StatKey::MartialPower: s.martial_power += v; break;
        case StatKey::SkillAmp: s.skill_amp += v; break;
        case StatKey::SkillRange: s.skill_range += v; break;
        case StatKey::SkillRadius: s.skill_radius += v; break;
        case StatKey::Spellvamp: s.spellvamp += v; break;
        case StatKey::OnHitDamage: s.on_hit_dmg += v; break;
        case StatKey::OnHitMaxHp: s.on_hit_max_hp += v; break;
        case StatKey::AbilityPower: s.ability_power += v; break;
        case StatKey::MagicPen: s.magic_pen += v; break;
        case StatKey::MagicPenPct: s.magic_pen_pct += v; break;
        case StatKey::Strength: s.strength += v; break;
        case StatKey::Agility: s.agility += v; break;
        case StatKey::Intelligence: s.intelligence += v; break;
        case StatKey::HpRegen: s.hp_regen += v; break;
        case StatKey::ManaRegen: s.mana_regen += v; break;
        case StatKey::MagicResist: s.magic_resist += v; break;
        case StatKey::Evasion: s.evasion += v; break;
        case StatKey::BashChance: s.bash_chance += v; break;
        case StatKey::BashMs: s.bash_ms += v; break;
        case StatKey::BashDamage: s.bash_dmg += v; break;
        case StatKey::DamageBlock: s.damage_block += v; break;
        case StatKey::BlockChance: s.block_chance += v; break;
        case StatKey::TrueStrike: s.true_strike += v; break;
        case StatKey::ManaBreak: s.mana_break += v; break;
        case StatKey::HealAmp: s.heal_amp += v; break;
        case StatKey::SkillPower: s.skill_power += v; break;
        case StatKey::MagicPower: s.magic_power += v; break;
        case StatKey::ModelSize: s.model_size += v; break;
        case StatKey::ElementalPenetration: s.elemental_penetration += v; break;
        case StatKey::SelfHeal: s.self_heal += v; break;
        case StatKey::HealShieldPower: s.heal_shield_power += v; break;
        case StatKey::Quiet: s.quiet += v; break;
        case StatKey::BuffPower: s.buff_power += v; break;
        case StatKey::Lethality: s.elemental_lethality += v; break;  // [U-624]
        case StatKey::CcAmplify: s.cc_amplify += v; break;
        case StatKey::SkillSpeed: s.skill_speed += v; break;
        case StatKey::SkillWidth: s.skill_width += v; break;
        case StatKey::SkillLength: s.skill_length += v; break;
        case StatKey::SlowResist: s.slow_resist += v; break;
        case StatKey::HpRegenBasePct: s.hp_regen_base_pct += v; break;  // [U-613]
        case StatKey::GrievousOnHit: s.grievous_on_hit = std::max(s.grievous_on_hit, v); break;  // [U-612] the strongest counts
        case StatKey::RegenCutOnHit: s.regen_cut_on_hit = std::max(s.regen_cut_on_hit, v); break;
        case StatKey::ShieldBreak: s.shield_break += v; break;  // (adds up, max 100 % when used)
        case StatKey::ShieldBreakOnHit: s.shield_break_on_hit = std::max(s.shield_break_on_hit, v); break;
        case StatKey::Haste: s.elemental_haste += v, s.non_elemental_haste += v; break;  // [U-614]
        case StatKey::SkillEvasion: s.skill_evasion += v; break;  // [U-588]
        case StatKey::ElementalEvasion: s.elemental_evasion += v; break;
        case StatKey::NonElemSkillEvasion: s.nonelem_skill_evasion += v; break;
        case StatKey::CcEvasion: s.cc_evasion += v; break;
        case StatKey::AutoEvasion: s.auto_evasion += v; break;
        case StatKey::ElementalAutoEvasion: s.elemental_auto_evasion += v; break;
        case StatKey::RangedEvasion: s.ranged_evasion += v; break;
        case StatKey::RangedElementalEvasion: s.ranged_elemental_evasion += v; break;
        case StatKey::MeleeEvasion: s.melee_evasion += v; break;
        case StatKey::Untouchable: s.untouchable += v; break;
        case StatKey::EffectChance: s.effect_chance += v; break;
        case StatKey::AnyCritChance: s.any_crit_chance += v; break;
        case StatKey::DoubleCritChance: s.double_crit_chance += v; break;
        case StatKey::VeryChance: s.very_chance += v; break;
        case StatKey::VeryDamage: s.very_damage += v; break;
        case StatKey::CcCritChance: s.cc_crit_chance += v; break;
        case StatKey::CcDurCritChance: s.cc_dur_crit_chance += v; break;
        case StatKey::CcEffCritChance: s.cc_eff_crit_chance += v; break;
        case StatKey::CcCritDamage: s.cc_crit_damage += v; break;
        case StatKey::SkillCritChance: s.skill_crit_chance += v; break;  // [U-590]
        case StatKey::SkillCritDamage: s.skill_crit_damage += v; break;
        case StatKey::DamageDealt: s.damage_dealt += v; break;  // [U-614]
        case StatKey::PhysicalVamp: s.physical_vamp += v; break;
        case StatKey::MagicVamp: s.magic_vamp += v; break;
        case StatKey::TrueVamp: s.true_vamp += v; break;
        case StatKey::OnHitSkills: s.on_hit_skills += v; break;
        case StatKey::ChainDamage: s.chain_dmg += v; break;
        case StatKey::DoubleHit: s.double_hit += v; break;
        case StatKey::Mana: s.mana += v; break;  // [U-656]
        case StatKey::AdaptiveResource: s.adaptive_resource += v; break;  // [fin-sections] [U-317]
        case StatKey::AdaptiveDamage: s.adaptive_damage += v; break;
        case StatKey::AdaptiveSpeed: s.adaptive_speed += v; break;
        case StatKey::AdaptivePen: s.adaptive_pen += v; break;
        case StatKey::AdaptiveLethality: s.adaptive_lethality += v; break;
        case StatKey::UltimateHaste: s.ultimate_haste += v; break;
        case StatKey::BasicHaste: s.basic_haste += v; break;
        case StatKey::PhysicalPen: s.physical_pen += v; break;
        case StatKey::PhysicalLethality: s.physical_lethality += v; break;
        case StatKey::ElementalStrength: s.elemental_strength += v; break;  // [fin-bending] [U-314]
        case StatKey::ResistWater: s.resist_water += v; break;  // [avl-b6] [U-719] (capped where it counts: after_element_resist)
        case StatKey::ResistEarth: s.resist_earth += v; break;
        case StatKey::ResistFire: s.resist_fire += v; break;
        case StatKey::ResistAir: s.resist_air += v; break;
        case StatKey::PostMitigationPct: s.post_mit_dealt += v; break;  // [U-764]
        case StatKey::PostMitigationTakenPct: s.post_mit_taken += v; break;
        case StatKey::PostMitigationBlock: s.post_mit_block += v; break;
        case StatKey::Count: break;
    }
}

// [U-482] the current value of a stat (total for base + bonus stats) — the base of "+30 %" modifiers
constexpr std::int64_t stat_value(const Stats& s, StatKey k) {
    switch (k) {
        case StatKey::Health: return s.health.total();
        case StatKey::Attack: return s.attack.total();
        case StatKey::ElementalPower: return s.elemental_power.total();
        case StatKey::Defence: return s.defence.total();
        case StatKey::ElementalDefence: return s.elemental_defence.total();
        // [U-624] the attack speed multiplier (100 % + bonus %): base holds attacks / s, bonus holds % — their sum meant nothing,
        // so "+10 % attack speed" gave about +0.1 % of the bonus instead of +10 %
        case StatKey::AttackSpeed: return 10'000 + s.attack_speed.bonus;
        case StatKey::MoveSpeed: return s.move_speed.total();
        case StatKey::MoveSpeedPct: return s.move_speed_pct;
        case StatKey::ElementalHaste: return s.elemental_haste;
        case StatKey::NonElementalHaste: return s.non_elemental_haste;
        case StatKey::CastSpeed: return s.cast_speed;
        case StatKey::Tenacity: return s.tenacity;
        case StatKey::Lifesteal: return s.lifesteal;
        case StatKey::Omnivamp: return s.omnivamp;
        case StatKey::ChampionVamp: return s.champion_vamp;
        case StatKey::CritChance: return s.crit_chance;
        case StatKey::CritDamage: return s.crit_damage;
        case StatKey::ArcanePower: return s.arcane_power;
        case StatKey::MartialPower: return s.martial_power;
        case StatKey::SkillAmp: return s.skill_amp;
        case StatKey::SkillRange: return s.skill_range;
        case StatKey::SkillRadius: return s.skill_radius;
        case StatKey::Spellvamp: return s.spellvamp;
        case StatKey::OnHitDamage: return s.on_hit_dmg;
        case StatKey::OnHitMaxHp: return s.on_hit_max_hp;
        case StatKey::AbilityPower: return s.ability_power;
        case StatKey::MagicPen: return s.magic_pen;
        case StatKey::MagicPenPct: return s.magic_pen_pct;
        case StatKey::Strength: return s.strength;
        case StatKey::Agility: return s.agility;
        case StatKey::Intelligence: return s.intelligence;
        case StatKey::HpRegen: return s.hp_regen;
        case StatKey::ManaRegen: return s.mana_regen;
        case StatKey::MagicResist: return s.magic_resist;
        case StatKey::Evasion: return s.evasion;
        case StatKey::BashChance: return s.bash_chance;
        case StatKey::BashMs: return s.bash_ms;
        case StatKey::BashDamage: return s.bash_dmg;
        case StatKey::DamageBlock: return s.damage_block;
        case StatKey::BlockChance: return s.block_chance;
        case StatKey::TrueStrike: return s.true_strike;
        case StatKey::ManaBreak: return s.mana_break;
        case StatKey::HealAmp: return s.heal_amp;
        case StatKey::SkillPower: return s.skill_power;
        case StatKey::MagicPower: return s.magic_power;
        case StatKey::ModelSize: return s.model_size;
        case StatKey::ElementalPenetration: return s.elemental_penetration;
        case StatKey::SelfHeal: return s.self_heal;
        case StatKey::HealShieldPower: return s.heal_shield_power;
        case StatKey::Quiet: return s.quiet;
        case StatKey::BuffPower: return s.buff_power;
        case StatKey::Lethality: return s.elemental_lethality;  // [U-624]
        case StatKey::CcAmplify: return s.cc_amplify;
        case StatKey::SkillSpeed: return s.skill_speed;
        case StatKey::SkillWidth: return s.skill_width;
        case StatKey::SkillLength: return s.skill_length;
        case StatKey::SlowResist: return s.slow_resist;
        case StatKey::HpRegenBasePct: return s.hp_regen_base_pct;
        case StatKey::GrievousOnHit: return s.grievous_on_hit;
        case StatKey::RegenCutOnHit: return s.regen_cut_on_hit;
        case StatKey::ShieldBreak: return s.shield_break;
        case StatKey::ShieldBreakOnHit: return s.shield_break_on_hit;
        case StatKey::Haste: return std::max(s.elemental_haste, s.non_elemental_haste);
        case StatKey::SkillEvasion: return s.skill_evasion;  // [U-588]
        case StatKey::ElementalEvasion: return s.elemental_evasion;
        case StatKey::NonElemSkillEvasion: return s.nonelem_skill_evasion;
        case StatKey::CcEvasion: return s.cc_evasion;
        case StatKey::AutoEvasion: return s.auto_evasion;
        case StatKey::ElementalAutoEvasion: return s.elemental_auto_evasion;
        case StatKey::RangedEvasion: return s.ranged_evasion;
        case StatKey::RangedElementalEvasion: return s.ranged_elemental_evasion;
        case StatKey::MeleeEvasion: return s.melee_evasion;
        case StatKey::Untouchable: return s.untouchable;
        case StatKey::EffectChance: return s.effect_chance;
        case StatKey::AnyCritChance: return s.any_crit_chance;
        case StatKey::DoubleCritChance: return s.double_crit_chance;
        case StatKey::VeryChance: return s.very_chance;
        case StatKey::VeryDamage: return s.very_damage;
        case StatKey::CcCritChance: return s.cc_crit_chance;
        case StatKey::CcDurCritChance: return s.cc_dur_crit_chance;
        case StatKey::CcEffCritChance: return s.cc_eff_crit_chance;
        case StatKey::CcCritDamage: return s.cc_crit_damage;
        case StatKey::SkillCritChance: return s.skill_crit_chance;  // [U-590]
        case StatKey::SkillCritDamage: return s.skill_crit_damage;
        case StatKey::DamageDealt: return s.damage_dealt;  // [U-614]
        case StatKey::PhysicalVamp: return s.physical_vamp;
        case StatKey::MagicVamp: return s.magic_vamp;
        case StatKey::TrueVamp: return s.true_vamp;
        case StatKey::OnHitSkills: return s.on_hit_skills;
        case StatKey::ChainDamage: return s.chain_dmg;
        case StatKey::DoubleHit: return s.double_hit;
        case StatKey::Mana: return s.mana;  // [U-656]
        case StatKey::AdaptiveResource: return s.adaptive_resource;  // [fin-sections] [U-317]
        case StatKey::AdaptiveDamage: return s.adaptive_damage;
        case StatKey::AdaptiveSpeed: return s.adaptive_speed;
        case StatKey::AdaptivePen: return s.adaptive_pen;
        case StatKey::AdaptiveLethality: return s.adaptive_lethality;
        case StatKey::UltimateHaste: return s.ultimate_haste;
        case StatKey::BasicHaste: return s.basic_haste;
        case StatKey::PhysicalPen: return s.physical_pen;
        case StatKey::PhysicalLethality: return s.physical_lethality;
        case StatKey::ElementalStrength: return s.elemental_strength;  // [fin-bending] [U-314]
        case StatKey::ResistWater: return s.resist_water;  // [avl-b6] [U-719]
        case StatKey::ResistEarth: return s.resist_earth;
        case StatKey::ResistFire: return s.resist_fire;
        case StatKey::ResistAir: return s.resist_air;
        case StatKey::PostMitigationPct: return s.post_mit_dealt;  // [U-764]
        case StatKey::PostMitigationTakenPct: return s.post_mit_taken;
        case StatKey::PostMitigationBlock: return s.post_mit_block;
        case StatKey::Count: return 0;
    }
    return 0;
}
// [U-483] stats whose value is a percentage (100 = 1 %) — for showing "+10%" instead of "+10"
[[nodiscard]] constexpr bool stat_is_pct(StatKey k) {
    switch (k) {
        case StatKey::AttackSpeed: case StatKey::MoveSpeedPct: case StatKey::Tenacity: case StatKey::Lifesteal: case StatKey::Omnivamp:
        case StatKey::ChampionVamp: case StatKey::CritChance: case StatKey::CritDamage: case StatKey::ArcanePower: case StatKey::MartialPower:
        case StatKey::SkillAmp: case StatKey::Spellvamp: case StatKey::OnHitMaxHp: case StatKey::MagicPenPct: case StatKey::MagicResist:
        case StatKey::Evasion: case StatKey::BashChance: case StatKey::BlockChance: case StatKey::HealAmp: case StatKey::ModelSize:
        case StatKey::ElementalPenetration: case StatKey::SelfHeal: case StatKey::HealShieldPower: case StatKey::BuffPower:
        case StatKey::CcAmplify: case StatKey::SlowResist: case StatKey::HpRegenBasePct:
        case StatKey::GrievousOnHit: case StatKey::RegenCutOnHit: case StatKey::ShieldBreak: case StatKey::ShieldBreakOnHit: return true;
        case StatKey::ChainDamage: return false;  // [U-614] flat damage
        case StatKey::Mana: case StatKey::AdaptiveDamage: case StatKey::AdaptiveLethality: case StatKey::UltimateHaste:  // [fin-sections] flat points
        case StatKey::BasicHaste: case StatKey::PhysicalLethality: return false;  // ([U-656] max mana was shown as a %)
        case StatKey::ElementalStrength: return false;  // [fin-bending] [U-314] points (1.00 = 100)
        case StatKey::PostMitigationBlock: return false;  // [U-764] points (hundredths); post_mitigation_pct / _taken_pct: %
        default: return k >= StatKey::SkillEvasion && k < StatKey::Count;  // [U-588][U-590][U-614] every one of them is a %
    }
}
// [U-591] a stat back to its value in `base` (a stat that is not allowed: nothing adds to it; base stats keep their base)
constexpr void reset_stat(Stats& s, const Stats& base, StatKey k) {
    switch (k) {
        case StatKey::GrievousOnHit: s.grievous_on_hit = base.grievous_on_hit; return;  // (they keep the strongest: add_stat cannot lower them)
        case StatKey::RegenCutOnHit: s.regen_cut_on_hit = base.regen_cut_on_hit; return;
        case StatKey::ShieldBreakOnHit: s.shield_break_on_hit = base.shield_break_on_hit; return;
        case StatKey::Haste: s.elemental_haste = base.elemental_haste, s.non_elemental_haste = base.non_elemental_haste; return;
        default: add_stat(s, k, std::int32_t(std::clamp<std::int64_t>(stat_value(base, k) - stat_value(s, k), -2'000'000'000, 2'000'000'000)));
    }
}
// "+30 %" of a stat (pct: 100 = 1 %), of its value now
constexpr void add_stat_pct(Stats& s, StatKey k, std::int32_t pct) {
    add_stat(s, k, std::int32_t(std::clamp<std::int64_t>(stat_value(s, k) * pct / 10'000, -1'000'000'000, 1'000'000'000)));
}
// [U-624] every "+x %" of one stat calculation, summed per stat: they ADD UP (two +10 % = +20 %, not +21 %) and are
// applied ONCE, on the value after every flat bonus (ENGINE-EXTRAS [X-287]). Before, each one was taken of the value the
// earlier ones had already raised, so they multiplied, and the loadout's ones came before half of the flat bonuses.
using StatPcts = std::array<std::int32_t, std::size_t(StatKey::Count)>;
constexpr void apply_pcts(Stats& s, const StatPcts& p) {
    for (std::size_t k = 0; k < p.size(); ++k)
        if (p[k]) add_stat_pct(s, StatKey(k), p[k]);
}
static_assert([] {
    Stats s;
    s.attack.base = 10'000;
    StatPcts p{};
    p[std::size_t(StatKey::Attack)] += 1'000, p[std::size_t(StatKey::Attack)] += 1'000;  // two +10 % items
    apply_pcts(s, p);
    Stats a;
    a.attack_speed.base = 65, a.attack_speed.bonus = 2'000;  // +20 %, then +10 % of the whole 120 % = +12 %
    add_stat_pct(a, StatKey::AttackSpeed, 1'000);
    return s.attack.total() == 12'000 && a.attack_speed.bonus == 3'200;
}());

// [U-54] Radius-only skills get width/length stats at 1/3 value.
[[nodiscard]] constexpr std::int32_t radius_bonus(const Stats& s) {
    return (s.skill_width + s.skill_length) / 2 / 3;
}

// [U-55] Elemental autoattack speed = mainly AS + a little elemental haste (World::attack_period_ms).
// [U-56] Elemental autoattack damage = mainly attack + a little elemental power.
// [X-34] The ratios below are placeholders.
inline constexpr int kEAutoHastePct = 10, kEAutoPowerPct = 15;
[[nodiscard]] constexpr std::int32_t elemental_auto_damage(const Stats& s) {
    return s.attack.total() + s.elemental_power.total() * kEAutoPowerPct / 100;
}

// [U-58] Melee have more effective defence. [X-33] +15 % placeholder.
inline constexpr int kMeleeDefenceBonusPct = 15;

// [U-127] CC duration = base × (100 % + attacker CC amplify) × (100 % − target tenacity).
// [X-68] Tenacity capped at 80 %; airborne / bloodbending-type CC can ignore tenacity.
inline constexpr std::int32_t kMaxTenacity = 8'000;
[[nodiscard]] constexpr std::int64_t cc_duration_ms(std::int64_t base_ms, const Stats& attacker, const Stats& target,
                                                    bool ignores_tenacity = false) {
    std::int64_t ms = base_ms * (10'000 + std::max(attacker.cc_amplify, 0)) / 10'000;
    if (!ignores_tenacity) ms = ms * (10'000 - std::clamp(target.tenacity, 0, kMaxTenacity)) / 10'000;
    return ms;
}

static_assert([] {
    Stats a, t;
    a.cc_amplify = 2'500;  // +25 %
    t.tenacity = 4'000;    // 40 %
    return cc_duration_ms(2'000, a, t) == 1'500 && cc_duration_ms(2'000, a, t, true) == 2'500 &&
           cc_duration_ms(1'000, Stats{}, Stats{.tenacity = 9'900}) == 200;
}());

// [U-129] Model size in % (100 = normal). [X-82] never below 50 %.
[[nodiscard]] constexpr std::int32_t model_size_pct(const Stats& s) { return std::max(50, 100 + s.model_size / 100); }

// [U-624] damage left after a defence value (hundredths): × 100 / (100 + def). A defence shredded below 0 means MORE
// damage, like LoL: × (2 − 100 / (100 − def)) (stat_rules.hpp promised it; the code used to stop at 0).
[[nodiscard]] constexpr std::int64_t mitigate(std::int64_t dmg, std::int64_t def) {
    return def >= 0 ? dmg * 10'000 / (10'000 + def) : dmg * 2 - dmg * 10'000 / (10'000 - def);
}
static_assert(mitigate(1'000, 10'000) == 500 && mitigate(1'000, 0) == 1'000 && mitigate(1'000, -10'000) == 1'500);

// [X-15] Elemental damage after defence. Order: melee bonus, % pen, then flat lethality — only on a defence above 0
// ([U-624] penetration never turns a defence negative and does nothing to a shredded one, like LoL).
[[nodiscard]] constexpr std::int32_t elemental_damage(std::int32_t raw, const Stats& attacker, const Stats& target) {
    std::int64_t def = target.elemental_defence.total();
    if (def > 0) {
        if (target.range == Range::Melee) def = def * (100 + kMeleeDefenceBonusPct) / 100;
        def = def * std::max<std::int64_t>(0, 10'000 - attacker.elemental_penetration - attacker.magic_pen_pct) / 10'000;  // [U-475] + LoL % magic pen
        def = std::max<std::int64_t>(0, def - attacker.elemental_lethality - attacker.magic_pen);                         // [U-475] + LoL flat magic pen
    }
    return std::int32_t(mitigate(raw, def));  // def in hundredths
}

// ---- [fin-sections] [U-317] adaptive stats: they become what the champion uses, at the end of step 2 of [X-287] (after every flat
// bonus, before the "+x %": a % of elemental power also raises its adaptive part). Their own "+x %" count first (taken out of pcts).
// Elemental = more bonus power (elemental + ability power) than bonus attack; a tie: a bender is elemental, a non-bender physical.
//   adaptive damage → elemental power, or 60 % of it as attack (League's adaptive force: 0.6 AD or 1 AP)
//   adaptive speed  → haste (caster: elemental haste for benders, non-elemental for non-benders) or attack speed % (everybody else)
//   adaptive penetration / lethality → elemental, or physical penetration / lethality
// (adaptive resource: + % of the max resource and its regeneration, World::recompute_stats, where those are known)
constexpr void apply_adaptive(Stats& s, StatPcts* pcts, bool bender, bool caster) {
    for (StatKey k : {StatKey::AdaptiveDamage, StatKey::AdaptiveSpeed, StatKey::AdaptivePen, StatKey::AdaptiveLethality})
        if (pcts && (*pcts)[std::size_t(k)]) add_stat_pct(s, k, std::exchange((*pcts)[std::size_t(k)], 0));
    const std::int64_t power = std::int64_t(s.elemental_power.bonus) + s.ability_power, atk = s.attack.bonus;
    const bool elemental = power != atk ? power > atk : bender;
    if (elemental) s.elemental_power.bonus += s.adaptive_damage;
    else s.attack.bonus += s.adaptive_damage * 60 / 100;
    if (caster) (bender ? s.elemental_haste : s.non_elemental_haste) += s.adaptive_speed;
    else s.attack_speed.bonus += s.adaptive_speed;
    (elemental ? s.elemental_penetration : s.physical_pen) += s.adaptive_pen;
    (elemental ? s.elemental_lethality : s.physical_lethality) += s.adaptive_lethality;
}
static_assert([] {
    Stats a;  // a fighter with bonus attack: 60 % of the adaptive damage as attack, attack speed, physical pens
    a.attack.bonus = 2'000, a.adaptive_damage = 1'000, a.adaptive_speed = 1'500, a.adaptive_pen = 800, a.adaptive_lethality = 500;
    apply_adaptive(a, nullptr, true, false);
    Stats m;  // a mage with nothing yet: a bender → elemental power, elemental haste, elemental pens (+10 % of the adaptive damage first)
    m.adaptive_damage = 1'000, m.adaptive_speed = 1'500, m.adaptive_pen = 800;
    StatPcts p{};
    p[std::size_t(StatKey::AdaptiveDamage)] = 1'000;
    apply_adaptive(m, &p, true, true);
    return a.attack.bonus == 2'600 && a.attack_speed.bonus == 1'500 && a.physical_pen == 800 && a.physical_lethality == 500 &&
           m.elemental_power.bonus == 1'100 && m.elemental_haste == 1'500 && m.elemental_penetration == 800 && p[std::size_t(StatKey::AdaptiveDamage)] == 0;
}());

}  // namespace em
