#pragma once
// [X-27] One status-effect system for every CC and buff [U-36][U-59].
// Durations go through cc_duration_ms() → tenacity / CC amplify [U-127][X-68].
// [U-125] The eclipse fire mute is NOT a status: the sim asks sky_boost().muted every tick.
#include <array>
#include <cstdint>
#include <utility>

#include "core/stat_rules.hpp"
#include "core/stats.hpp"

namespace em {

enum class StatusKind : std::uint8_t {
    Stun,      // no move, no cast, no attack
    Root,      // no move
    Slow,      // value = % move speed lost
    Silence,   // no abilities
    Mute,      // [U-474] CHI BLOCK (own): bending blocked — bending skills AND bending autoattacks of the elements in `value`
               // (bit 1 << Element: 1 water, 2 earth, 4 fire, 8 air; 0 = every element). Non-bending skills still work.
    Airborne,  // knock-up: like stun, ignores tenacity [X-68]
    Frozen,    // ice prison: like stun; NO HEAT → invisible to heat sense [U-143]
    Blind,     // value = % sight lost (sandbending) [U-137][X-75]
    Burn,      // value = damage per second (hundredths of HP)
    Shield,    // value = shield HP left (hundredths)
    Haste,     // value = % move speed gained
    Flying,    // above ground: no seismic waves [U-142], passes ground walls
    Bloodbound,// [U-78] moved by the bloodbender, ignores tenacity
    Channel,   // channelling (portal X-54, group bending)
    Swimming,  // [U-188] in deep water: half speed, no spells (except water mobility skills)
    WaterRide, // [U-189] riding a water column: raised above melee / ground skills, casts freely
    Redirect,  // [U-185] lightning redirection window is open
    Wet,       // [U-241] soaked: lightning +25 %; fire or waterbending dries it
    Grievous,  // [U-416] healing reduced by `value` % (classic rule sets only)
    Fear,      // [U-472] runs away from the one who scared it (slowly, by `value` % slow); cannot act. [U-606] core, almost straight
    Disarm,    // [U-474] own: no weapon autoattacks, no non-magical (weapon) skills
    Subdue,    // [U-474] own: both kinds — no bending (all elements, skills + autoattacks) AND disarmed
    Hex,       // [U-476] Dota 2: turned into a critter — no skills, no autoattacks, very slow (can still walk)
    Break,     // [U-476] Dota 2: passives off (champion passives, procs, skills' own passives)
    DebuffImmune,  // [U-476] Dota 2 (debuff immunity): no new crowd control / debuffs land
    Polymorph,     // [U-484] LoL: no autoattacks, no skills, −60 move speed (it can still walk)
    Invisible,     // [U-478] feature Invisibility: enemies do not see it, except with true sight; attacking / casting ends it
    Sleep,         // [U-524] LoL: cannot act; damage wakes it (the waking hit is `value` % stronger); no tenacity change
    Drowsy,        // [U-524] LoL: slowed by `value` %, then it falls asleep
    Charm,         // [U-524][U-605] League section only: walks to the one who charmed it, cannot act
    Taunt,         // [U-524][U-604] core: walks to the one who taunted it and attacks it, no skills
    Terrify,       // [U-524][U-606] core, PANIC: runs away in a zig-zag, cannot act (.champ: Terrify or Panic)
    RegenCut,      // [U-612] HP regeneration reduced by `value` % (Grievous cuts the other healing)
    ShieldBreak,   // [U-612] LoL: shields it GAINS while this lasts lose `value` % (100 = they are destroyed at once)
    Mark,          // [U-622] a mark of `source` (value = the mark's id, SkillDef mark): other skills of that source use it up
    SpellShield,   // [U-614] blocks the next enemy skill of the kinds in `value` (kSpell… bits, 0 = any), then it is gone
    DamageReduction, // [U-614] less damage taken: value = % (low 8 bits) | kDr… source bits << 8 (a group of bits 0 = any)
    Invulnerable,  // [U-614] takes no damage at all (every type); it can still be targeted and crowd-controlled
    Undying,       // [U-614] health cannot drop below 1 while it lasts
    Frenzy,        // [U-614] self-taunt: attacks the closest enemy (value 1: champions first, 2: the chosen one first; 4: berserk — its own allies too, League section) and nothing else
    Unsensed,      // [U-614] not sensed: value bits (kSense…, 0 = all) 1 not heard, 2 not felt by seismic sense, 4 no heat, 8 its skills not felt by wind sense
    Revealed,      // [U-614] seen by its enemies even when invisible (a detection skill hit it)
    Guard,         // [U-614] blocks all damage coming from the front: value = the arc in degrees round guard_dir (0 = from every side)
    Reflect,       // [U-614] enemy projectiles (skills and autoattacks) that reach it fly back to their owner
    Nearsight,     // [U-614] sight shrunk by value % (it can still attack, unlike Blind)
    Stasis,        // [U-589] League section: a golden statue — cannot act, cannot be targeted, takes no damage, no new effects land
    // ---- [fin-bending] [U-59] cold and the four roots of bending (rules: mechanics/bending_cc.cpp), [U-614] bleeding
    Cooling,        // [U-59] chilled: slowed by `value` % (an ice slow); puts a burn out; a fire hit or a burn warms it up (ends it); wet → Freezing
    Freezing,       // [U-59] freezing up: slowed by `value` % (an ice slow); one more cold hit freezes it solid (Frozen); fire ends it
    FreezingDamage, // [U-59] frostbite: `value` = cold damage a second (hundredths), like Burn but ice; a burn and a fire hit end it
    PlantRoot,      // [U-59] vines hold the feet (no move); fire burns them (a fire hit or a burn frees it); not on fliers / riders
    IceRoot,        // [U-59] the feet frozen to the ground (no move); fire melts it; waterbenders shake it off in half the time; wet: +50 %
    EarthRoot,      // [U-59] the feet in stone (no move); earthbenders bend it away (immune); not on fliers, riders or swimmers
    MetalRoot,      // [U-59] metal shackles (no move); metalbenders are immune; lightning on it +25 % (metal conducts)
    Bleed,          // [U-614] bleeding: `value` = physical damage a second (hundredths, through defence); hits of one source stack (max kBleedStacks)
    // ---- [sec-dota] [U-692] Dota-like section (mechanics/dota.cpp)
    Ethereal,       // no physical damage (autoattacks, physical skills), cannot autoattack, takes rule dota.ethereal_magic_pct % more magic damage
    Leash,          // held within `value` units of where it began (Unit::leash_x / leash_y); no dashes or blinks
    Count
};
inline constexpr int kBleedStacks = 5;  // [fin-bending] [U-614] a source's bleed grows up to 5 × one hit's value
// [fin-bending] [U-59] the five roots: each one holds the feet (StatusSet::rooted)
[[nodiscard]] constexpr bool is_root(StatusKind k) {
    return k == StatusKind::Root || k == StatusKind::PlantRoot || k == StatusKind::IceRoot || k == StatusKind::EarthRoot || k == StatusKind::MetalRoot;
}
// [fin-bending] [U-59] cold slows (resisted by the ice slow resistance)
[[nodiscard]] constexpr bool is_cold_slow(StatusKind k) { return k == StatusKind::Cooling || k == StatusKind::Freezing; }
// [fin-bending] damage over time that keeps one entry per source (and is ticked by the World)
[[nodiscard]] constexpr bool is_dot(StatusKind k) { return k == StatusKind::Burn || k == StatusKind::FreezingDamage || k == StatusKind::Bleed; }

[[nodiscard]] constexpr bool is_cc(StatusKind k) {
    switch (k) {
        case StatusKind::Stun: case StatusKind::Root: case StatusKind::Slow: case StatusKind::Silence:
        case StatusKind::Mute: case StatusKind::Airborne: case StatusKind::Frozen: case StatusKind::Blind:
        case StatusKind::Bloodbound: case StatusKind::Fear: case StatusKind::Disarm: case StatusKind::Subdue:
        case StatusKind::Hex: case StatusKind::Break: case StatusKind::Polymorph:
        case StatusKind::Sleep: case StatusKind::Drowsy: case StatusKind::Charm: case StatusKind::Taunt: case StatusKind::Terrify:
        case StatusKind::Cooling: case StatusKind::Freezing: case StatusKind::PlantRoot: case StatusKind::IceRoot:  // [fin-bending] [U-59]
        case StatusKind::EarthRoot: case StatusKind::MetalRoot:
        case StatusKind::Ethereal: case StatusKind::Leash:  // [sec-dota]
            return true;
        default:
            return false;
    }
}
// [U-614] crowd control groups: DebuffImmune's value is a mask of them (0 = immune to everything, like Dota's BKB)
inline constexpr std::uint16_t kCcHard = 1, kCcMove = 2, kCcAction = 4, kCcDriven = 8, kCcDebuff = 16, kCcDisplace = 32;
inline constexpr const char* kCcGroupNames[] = {"Hard", "Movement", "Actions", "Driven", "Debuffs", "Displacement"};
[[nodiscard]] constexpr std::uint16_t cc_group(StatusKind k) {
    switch (k) {
        case StatusKind::Stun: case StatusKind::Airborne: case StatusKind::Frozen: case StatusKind::Sleep: case StatusKind::Bloodbound: return kCcHard;
        case StatusKind::Root: case StatusKind::Slow: case StatusKind::Drowsy: case StatusKind::Leash: return kCcMove;  // ([sec-dota] leash)
        case StatusKind::Cooling: case StatusKind::Freezing: case StatusKind::PlantRoot: case StatusKind::IceRoot:  // [fin-bending] [U-59]
        case StatusKind::EarthRoot: case StatusKind::MetalRoot: return kCcMove;
        case StatusKind::FreezingDamage: case StatusKind::Bleed: return kCcDebuff;
        case StatusKind::Silence: case StatusKind::Mute: case StatusKind::Disarm: case StatusKind::Subdue: case StatusKind::Hex:
        case StatusKind::Polymorph: case StatusKind::Blind: case StatusKind::Break: case StatusKind::Ethereal: return kCcAction;  // ([sec-dota] ethereal)
        case StatusKind::Fear: case StatusKind::Terrify: case StatusKind::Charm: case StatusKind::Taunt: case StatusKind::Frenzy: return kCcDriven;
        case StatusKind::Burn: case StatusKind::Grievous: case StatusKind::Wet: case StatusKind::RegenCut: case StatusKind::ShieldBreak:
        case StatusKind::Mark: case StatusKind::Revealed: case StatusKind::Nearsight: return kCcDebuff;
        default: return 0;  // buffs
    }
}
// [U-614] spell shield: which enemy skills it blocks (0 = any)
inline constexpr std::uint16_t kSpellCc = 1, kSpellDamage = 2, kSpellUltimate = 4, kSpellTargeted = 8;
inline constexpr const char* kSpellGroupNames[] = {"WithCC", "Damaging", "Ultimate", "Targeted"};
// [U-614] not sensed (StatusKind::Unsensed): which enemy senses miss it (0 = all of them)
inline constexpr std::uint16_t kSenseHearing = 1, kSenseSeismic = 2, kSenseHeat = 4, kSenseWind = 8;
inline constexpr const char* kSenseGroupNames[] = {"Hearing", "Seismic", "Heat", "Wind"};
// [U-614] damage reduction: from which sources (in each group of bits, 0 = any): unit kinds, hit kinds, damage types
inline constexpr std::uint16_t kDrChampion = 1, kDrMinion = 2, kDrMonster = 4, kDrStructure = 8, kDrAuto = 16, kDrSkill = 32, kDrPhysical = 64, kDrMagic = 128;
inline constexpr const char* kDrGroupNames[] = {"Champions", "Minions", "Monsters", "Structures", "Autoattacks", "Skills", "Physical", "Magic"};
// [U-614] the value a status is stored with: DamageReduction packs % and sources; immunity and spell shields only a mask
[[nodiscard]] constexpr std::int32_t status_value(StatusKind k, std::int32_t val, std::uint16_t groups) {
    if (k == StatusKind::DamageReduction) return std::clamp(val, 0, 100) | std::int32_t(groups) << 8;
    if (k == StatusKind::DebuffImmune || k == StatusKind::SpellShield || k == StatusKind::Unsensed) return groups;
    return val;
}

[[nodiscard]] constexpr bool ignores_tenacity(StatusKind k) {
    return k == StatusKind::Airborne || k == StatusKind::Bloodbound;  // [X-68]
}

struct Status {
    StatusKind kind = StatusKind::Count;
    std::int64_t until_ms = 0;
    std::int32_t value = 0;
    std::uint32_t source = 0;  // unit id
    std::uint16_t tag = 0;     // [fin-bending] [U-242] the skill that put it (skill_tag), for "one source = one skill"
};
// [fin-bending] [U-242] a NON-crowd-control effect's own rule (SkillDef fx_*), packed into StatusSet::apply's `rule`
inline constexpr int kFxRule = 1 << 30;
[[nodiscard]] constexpr int pack_fx_rule(int stack, int reapply, bool per_skill, std::uint16_t tag) {
    return kFxRule | (stack & 15) | (reapply & 15) << 4 | (per_skill ? 256 : 0) | int(tag) << 12;
}

class StatusSet {
public:
    static constexpr int kMax = 16;

    // [U-127] CC durations scaled by attacker CC amplify and target tenacity.
    // Same kind again: keep the longer time and the stronger value.
    // [U-524] rule: 0 the usual: keeps the longer time; 1 STACK: the new time is added to what is left;
    //               2 REFRESH: the time starts again, even if that makes it shorter
    constexpr void apply(StatusKind k, std::int64_t now_ms, std::int64_t base_ms, std::int32_t value,
                         std::uint32_t source, const Stats& attacker, const Stats& target, int rule = 0) {
        const std::int64_t ms = is_cc(k) ? cc_duration_ms(base_ms, attacker, target, ignores_tenacity(k)) : base_ms;
        if (rule & kFxRule) return apply_rule(k, now_ms + ms, value, source, rule);  // [fin-bending] [U-242]
        if (rule != 0)
            for (int i = 0; i < n_; ++i)
                if (s_[i].kind == k) {
                    s_[i].until_ms = rule == 1 ? std::max(s_[i].until_ms, now_ms) + ms : now_ms + ms;
                    s_[i].value = std::max(s_[i].value, value), s_[i].source = source;
                    return;
                }
        add(k, now_ms + ms, value, source);
    }
    constexpr void add(StatusKind k, std::int64_t until_ms, std::int32_t value, std::uint32_t source) {
        if (k == StatusKind::Shield && value > 0)  // [U-612] shield breaking: a new shield loses that part at once
            if (const std::int32_t b = this->value(StatusKind::ShieldBreak); b > 0) {
                const std::int32_t lost = std::int32_t(std::int64_t(value) * std::min(b, 100) / 100);
                value -= lost, broken_ += lost;
                if (value <= 0) return;
            }
        // [U-508] graded statuses: a strong short one and a weak long one live side by side (the strongest counts, each
        // ends at its own time). Before, they merged, so 99 % for 0.2 s + 10 % for 5 s made 99 % for 5 s.
        const bool graded = k == StatusKind::Slow || k == StatusKind::Haste || k == StatusKind::Blind || k == StatusKind::Fear || k == StatusKind::Drowsy ||
                            is_cold_slow(k);  // ([fin-bending] [U-59])
        for (int i = 0; i < n_; ++i)
            if (s_[i].kind == k && (!is_dot(k) || s_[i].source == source) &&  // ([fin-bending] every damage over time: one per source)
                (k != StatusKind::Mark || (s_[i].source == source && s_[i].value == value)) &&  // [U-622] each source's own marks
                (!keyed(k) || s_[i].value == value)) {  // [U-614] masks do not merge into the biggest number
                if (graded && s_[i].value != value && (s_[i].value > value) != (s_[i].until_ms > until_ms) && s_[i].until_ms != until_ms)
                    continue;
                s_[i].until_ms = std::max(s_[i].until_ms, until_ms);
                // [U-508] chi block: value = a mask of elements (0 = all): two blocks add their elements, "all" stays all
                if (k == StatusKind::Mute) s_[i].value = s_[i].value == 0 || value == 0 ? 0 : s_[i].value | value;
                // [fin-bending] [U-614] bleeding stacks: a new hit of the same source adds its value (max kBleedStacks of it)
                else if (k == StatusKind::Bleed) s_[i].value = std::max(s_[i].value, std::min(s_[i].value + value, value * kBleedStacks));
                else s_[i].value = k == StatusKind::Shield ? s_[i].value + value : std::max(s_[i].value, value);
                return;
            }
        if (n_ < kMax) s_[n_++] = {k, until_ms, value, source};
        else if (is_cc(k)) {  // [U-508] full: crowd control must not get lost, the status ending first gives way
            int first = 0;
            for (int i = 1; i < n_; ++i)
                if (s_[i].until_ms < s_[first].until_ms) first = i;
            s_[first] = {k, until_ms, value, source};
        }
    }
    // [fin-bending] [U-242] an effect with its own rule (pack_fx_rule): `stack` how the values meet (1 + StackRule, 0 = the bigger;
    // shields add up), `reapply` what the time and the sources do (1 + ReapplyRule, 0 = keeps the longer time); one source = the
    // unit, or (per_skill) the skill that put it
    constexpr void apply_rule(StatusKind k, std::int64_t until_ms, std::int32_t value, std::uint32_t source, int rule) {
        const int stack = rule & 15, re = rule >> 4 & 15;
        const bool per_skill = (rule & 256) != 0;
        const auto tag = std::uint16_t(rule >> 12);
        // [final-sim] the usual of a damage over time stays: one per source (another source's bleed merged into it and took its credit),
        // and a bleed never grows past kBleedStacks × one hit (with "add up" it grew without end; "always a new stack" filled the
        // whole set with bleeds, pushing shields and slows out)
        int at = -1, mine = 0, oldest = -1;
        for (int i = 0; i < n_; ++i) {
            if (s_[i].kind != k) continue;
            if (at < 0 && (re == 4 ? (per_skill ? s_[i].tag == tag : s_[i].source == source) : !is_dot(k) || s_[i].source == source)) at = i;
            if (k == StatusKind::Bleed && s_[i].source == source) {
                ++mine;
                if (oldest < 0 || s_[i].until_ms < s_[oldest].until_ms) oldest = i;
            }
        }
        if (re == 5 && mine >= kBleedStacks) {  // (a bleed's stacks are full: the oldest starts again)
            s_[oldest] = {k, until_ms, value, source, tag};
            return;
        }
        if (at < 0 || re == 5) {  // the first one, or every application its own stack
            if (n_ < kMax) s_[n_++] = {k, until_ms, value, source, tag};
            return;
        }
        Status& s = s_[at];
        if (re == 2) return;  // the first stays
        if (re == 3) {        // the newest replaces it
            s = {k, until_ms, value, source, tag};
            return;
        }
        s.until_ms = re == 0 ? std::max(s.until_ms, until_ms) : until_ms;
        const std::int32_t was = s.value;
        s.value = std::int32_t(stack == 0 && k == StatusKind::Shield ? std::int64_t(s.value) + value : combine_values(stack, s.value, value, 100));
        if (k == StatusKind::Bleed)  // [final-sim] (the usual: hits add up; any rule: at most kBleedStacks × one hit, like add)
            s.value = std::max(was, std::min(stack == 0 ? was + value : s.value, value * kBleedStacks));
        s.source = source, s.tag = tag;
    }
    constexpr void expire(std::int64_t now_ms) {
        int w = 0;
        for (int i = 0; i < n_; ++i)
            if (s_[i].until_ms > now_ms && !(s_[i].kind == StatusKind::Shield && s_[i].value <= 0)) s_[w++] = s_[i];
        n_ = std::uint8_t(w);
    }
    constexpr void remove(StatusKind k) {
        int w = 0;
        for (int i = 0; i < n_; ++i)
            if (s_[i].kind != k) s_[w++] = s_[i];
        n_ = std::uint8_t(w);
    }
    constexpr void clear() { n_ = 0; }
    [[nodiscard]] static constexpr bool keyed(StatusKind k) {
        return k == StatusKind::DebuffImmune || k == StatusKind::SpellShield || k == StatusKind::DamageReduction || k == StatusKind::Unsensed;
    }
    // [U-614] this enemy sense (kSense… bit) misses it
    [[nodiscard]] constexpr bool unsensed(std::uint16_t sense) const {
        for (int i = 0; i < n_; ++i)
            if (s_[i].kind == StatusKind::Unsensed && (s_[i].value == 0 || (s_[i].value & sense))) return true;
        return false;
    }
    // [U-614] immune to a crowd control group (a DebuffImmune with that bit, or with 0 = everything)
    [[nodiscard]] constexpr bool immune_to(std::uint16_t group) const {
        if (group == 0) return false;
        for (int i = 0; i < n_; ++i)
            if (s_[i].kind == StatusKind::DebuffImmune && (s_[i].value == 0 || (s_[i].value & group))) return true;
        return false;
    }
    // [U-614] a spell shield that blocks a skill of these kinds (kSpell… bits): used up, true
    constexpr bool block_spell(std::uint16_t kinds) {
        for (int i = 0; i < n_; ++i)
            if (s_[i].kind == StatusKind::SpellShield && (s_[i].value == 0 || (s_[i].value & kinds))) {
                s_[i] = s_[--n_];
                return true;
            }
        return false;
    }
    // [U-622] this source's status with this value (a mark): has it / takes it away (true when there was one)
    [[nodiscard]] constexpr bool has_from(StatusKind k, std::uint32_t source, std::int32_t value) const {
        for (int i = 0; i < n_; ++i)
            if (s_[i].kind == k && s_[i].source == source && s_[i].value == value) return true;
        return false;
    }
    constexpr bool consume(StatusKind k, std::uint32_t source, std::int32_t value) {
        for (int i = 0; i < n_; ++i)
            if (s_[i].kind == k && s_[i].source == source && s_[i].value == value) {
                s_[i] = s_[--n_];
                return true;
            }
        return false;
    }

    [[nodiscard]] constexpr bool has(StatusKind k) const {
        for (int i = 0; i < n_; ++i)
            if (s_[i].kind == k) return true;
        return false;
    }
    [[nodiscard]] constexpr std::int32_t value(StatusKind k) const {
        std::int32_t v = 0;
        for (int i = 0; i < n_; ++i)
            if (s_[i].kind == k) v = std::max(v, s_[i].value);
        return v;
    }
    [[nodiscard]] constexpr bool hard_cc() const {
        return locked() || has(StatusKind::Taunt) || has(StatusKind::Frenzy);  // ([U-614] frenzy: only attacking)
    }
    [[nodiscard]] constexpr bool locked() const {  // everything except the taunted (they still attack)
        return has(StatusKind::Stun) || has(StatusKind::Airborne) || has(StatusKind::Frozen) || has(StatusKind::Bloodbound) || has(StatusKind::Fear) ||
               has(StatusKind::Sleep) || has(StatusKind::Charm) || has(StatusKind::Terrify) || has(StatusKind::Stasis);  // ([U-589])
    }
    // [avl-b2] [U-719] E3 a puppet (Bloodbound with a value: World::puppet_step) held by nothing else: it walks and strikes for its bloodbender
    [[nodiscard]] constexpr bool puppet_free() const {
        bool pup = false;
        for (int i = 0; i < n_; ++i) pup |= s_[i].kind == StatusKind::Bloodbound && s_[i].value > 0;
        return pup && !has(StatusKind::Stun) && !has(StatusKind::Airborne) && !has(StatusKind::Frozen) && !has(StatusKind::Fear) && !has(StatusKind::Sleep) &&
               !has(StatusKind::Charm) && !has(StatusKind::Terrify) && !has(StatusKind::Stasis) && !has(StatusKind::Hex) && !has(StatusKind::Polymorph);
    }
    [[nodiscard]] constexpr bool driven() const {  // [U-524] its feet are not its own (lol.cpp)
        return has(StatusKind::Fear) || has(StatusKind::Charm) || has(StatusKind::Taunt) || has(StatusKind::Terrify) || has(StatusKind::Frenzy);
    }
    [[nodiscard]] constexpr bool rooted() const {  // [fin-bending] [U-59] any of the five roots
        for (int i = 0; i < n_; ++i)
            if (is_root(s_[i].kind)) return true;
        return false;
    }
    [[nodiscard]] constexpr bool can_move() const { return !hard_cc() && !rooted(); }
    // [U-474] only the HARD crowd control here. Which skills / autoattacks are blocked by silence (LoL: lol.cpp) or by
    // chi block / disarm / subdue (own: bending_cc.cpp) depends on the skill → World::skill_block_reason / auto_allowed.
    // [U-476] hex (Dota) / [U-484] polymorph (LoL): no skills AND no autoattacks
    [[nodiscard]] constexpr bool can_cast() const { return !hard_cc() && !has(StatusKind::Hex) && !has(StatusKind::Polymorph); }
    [[nodiscard]] constexpr bool can_attack() const { return !locked() && !has(StatusKind::Hex) && !has(StatusKind::Polymorph) && !has(StatusKind::Ethereal); }  // ([sec-dota] ethereal)
    // Move speed % after slows / hastes. Slows don't stack: strongest wins.
    [[nodiscard]] constexpr std::int32_t move_speed_pct() const {
        const std::int32_t pct = std::max(10, 100 - std::max({value(StatusKind::Slow), value(StatusKind::Fear), value(StatusKind::Drowsy),
                                                              value(StatusKind::Cooling), value(StatusKind::Freezing)}) + value(StatusKind::Haste));  // [U-508] fear's own slow ([U-59] the cold ones)
        return has(StatusKind::Swimming) ? pct / 2 : pct;  // [U-188] swimming is slow
    }
    // [U-612] destroys `pct` % of every shield now; returns the shield HP destroyed (hundredths)
    constexpr std::int32_t break_shields(std::int32_t pct) {
        std::int32_t gone = 0;
        for (int i = 0; i < n_; ++i)
            if (s_[i].kind == StatusKind::Shield) {
                const std::int32_t lost = std::int32_t(std::int64_t(s_[i].value) * std::clamp(pct, 0, 100) / 100);
                s_[i].value -= lost, gone += lost;
            }
        return gone;
    }
    // [U-612] shield HP that ShieldBreak took from new shields since the last call (the World credits its source)
    constexpr std::int32_t take_broken() { return std::exchange(broken_, 0); }
    // Shield soaks damage first. Returns damage left after the shield.
    constexpr std::int32_t soak(std::int32_t dmg) {
        for (int i = 0; i < n_ && dmg > 0; ++i)
            if (s_[i].kind == StatusKind::Shield) {
                const std::int32_t used = std::min(dmg, s_[i].value);
                s_[i].value -= used;
                dmg -= used;
            }
        return dmg;
    }
    [[nodiscard]] constexpr std::uint32_t source_of(StatusKind k) const {  // [U-472] who applied it (the latest)
        for (int i = 0; i < n_; ++i)
            if (s_[i].kind == k) return s_[i].source;
        return 0;
    }
    [[nodiscard]] constexpr int size() const { return n_; }
    [[nodiscard]] constexpr const Status& operator[](int i) const { return s_[i]; }

private:
    std::array<Status, kMax> s_{};
    std::uint8_t n_ = 0;
    std::int32_t broken_ = 0;  // [U-612]
};

static_assert([] {
    StatusSet s;
    Stats a, t;
    t.tenacity = 5'000;  // 50 %
    s.apply(StatusKind::Stun, 0, 2'000, 0, 1, a, t);
    s.apply(StatusKind::Airborne, 0, 1'000, 0, 1, a, t);  // ignores tenacity
    s.apply(StatusKind::Slow, 0, 3'000, 30, 1, a, t);
    s.apply(StatusKind::Slow, 0, 1'000, 50, 2, a, t);
    if (s.can_move() || s.can_cast() || s.move_speed_pct() != 50) return false;
    s.expire(999);
    if (!s.has(StatusKind::Airborne) || !s.has(StatusKind::Stun)) return false;
    s.expire(1'000);  // stun 2 000 × 50 % = 1 000 ms, airborne full 1 000 ms
    return s.can_move() && s.has(StatusKind::Slow) && !s.has(StatusKind::Airborne);
}());
static_assert([] {  // [U-508] each slow ends at its own time: the strong short one does not last as long as the weak one
    StatusSet s;
    s.add(StatusKind::Slow, 3'000, 30, 1);
    s.add(StatusKind::Slow, 1'000, 50, 2);
    if (s.move_speed_pct() != 50) return false;
    s.expire(1'000);
    return s.move_speed_pct() == 70;
}());
static_assert([] {
    StatusSet s;
    s.add(StatusKind::Shield, 5'000, 100, 1);
    const std::int32_t left = s.soak(150);
    s.expire(0);
    return left == 50 && !s.has(StatusKind::Shield);
}());
static_assert([] {  // [U-612] a shield gained under a 40 % shield break keeps 60 %; breaking half of what is left
    StatusSet s;
    s.add(StatusKind::ShieldBreak, 1'000, 40, 1);
    s.add(StatusKind::Shield, 1'000, 1'000, 2);
    if (s.value(StatusKind::Shield) != 600 || s.take_broken() != 400) return false;
    return s.break_shields(50) == 300 && s.value(StatusKind::Shield) == 300;
}());
static_assert([] {  // [U-614] two immunities keep both groups; a spell shield is used up once
    StatusSet s;
    s.add(StatusKind::DebuffImmune, 1'000, kCcHard, 1);
    s.add(StatusKind::DebuffImmune, 1'000, kCcMove, 1);
    s.add(StatusKind::SpellShield, 1'000, kSpellCc, 1);
    return s.immune_to(kCcHard) && s.immune_to(kCcMove) && !s.immune_to(kCcAction) && !s.block_spell(kSpellDamage) &&
           s.block_spell(kSpellCc | kSpellDamage) && !s.has(StatusKind::SpellShield);
}());
static_assert([] {  // [fin-bending] [U-59] every root holds the feet; [U-614] a source's bleed stacks up to 5 ×, another source has its own
    StatusSet s;
    s.add(StatusKind::IceRoot, 1'000, 0, 1);
    if (s.can_move() || !s.can_cast()) return false;
    for (int i = 0; i < 7; ++i) s.add(StatusKind::Bleed, 2'000, 100, 1);
    s.add(StatusKind::Bleed, 2'000, 100, 2);
    s.add(StatusKind::Cooling, 2'000, 30, 3);
    return s.value(StatusKind::Bleed) == 500 && s.size() == 4 && s.move_speed_pct() == 70;
}());
static_assert([] {  // [fin-bending] [U-242] own rules: values add up + refresh; the first stays; per source; diminishing
    StatusSet s;
    Stats a;
    const int add = pack_fx_rule(1, 1, false, 7), first = pack_fx_rule(0, 2, false, 7), per = pack_fx_rule(1, 4, false, 7), dim = pack_fx_rule(4, 1, false, 7);
    s.apply(StatusKind::Haste, 0, 1'000, 20, 1, a, a, add);
    s.apply(StatusKind::Haste, 500, 1'000, 20, 2, a, a, add);
    if (s.value(StatusKind::Haste) != 40 || s.size() != 1 || s[0].until_ms != 1'500) return false;
    s.apply(StatusKind::Grievous, 0, 1'000, 30, 1, a, a, first);
    s.apply(StatusKind::Grievous, 0, 3'000, 60, 2, a, a, first);
    if (s.value(StatusKind::Grievous) != 30) return false;
    s.apply(StatusKind::Burn, 0, 1'000, 100, 1, a, a, per);
    s.apply(StatusKind::Burn, 0, 1'000, 100, 2, a, a, per);
    s.apply(StatusKind::Burn, 0, 1'000, 100, 1, a, a, per);
    if (s.size() != 4 || s.value(StatusKind::Burn) != 200) return false;
    s.apply(StatusKind::DamageReduction, 0, 1'000, 50, 1, a, a, dim);
    s.apply(StatusKind::DamageReduction, 0, 1'000, 50, 2, a, a, dim);
    return s.value(StatusKind::DamageReduction) == 75;
}());
static_assert([] {  // [final-sim] a bleed under its own rules: still one per source, still at most 5 × one hit
    StatusSet s;
    Stats a;
    const int add = pack_fx_rule(1, 1, false, 7), usual = pack_fx_rule(0, 1, false, 7), always = pack_fx_rule(0, 5, false, 7);
    for (int i = 0; i < 8; ++i) s.apply(StatusKind::Bleed, 0, 1'000, 100, 1, a, a, add);
    s.apply(StatusKind::Bleed, 0, 1'000, 100, 2, a, a, usual);
    s.apply(StatusKind::Bleed, 0, 1'000, 100, 2, a, a, usual);
    if (s.size() != 2 || s.value(StatusKind::Bleed) != 500 || s[1].value != 200) return false;
    for (int i = 0; i < 12; ++i) s.apply(StatusKind::Bleed, i, 1'000, 100, 3, a, a, always);
    return s.size() == 2 + kBleedStacks;
}());
static_assert([] {
    StatusSet s;
    s.add(StatusKind::Mute, 1'000, 0, 0);  // [U-474] chi block is not hard CC: the World decides per skill / autoattack
    return s.can_cast() && s.can_attack() && s.can_move();
}());

}  // namespace em
