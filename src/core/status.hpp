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

// [U-739] what a stacking rule (core/stat_rules.hpp) is for: every status, then the stat changes for a time, the areas of one skill
// that overlap, and the auras
inline constexpr int kStackStat = int(StatusKind::Count), kStackArea = kStackStat + 1, kStackAura = kStackStat + 2, kStackKinds = kStackStat + 3;
inline constexpr const char* kStackKindExtra[] = {"stat", "area", "aura"};  // their names after the statuses' (version lines stack.<effect>)
// [U-508][U-739] magnitudes of which only the strongest counts (StatusSet::value): under "strongest wins" a strong short one and a weak
// long one live side by side, each ends at its own time
[[nodiscard]] constexpr bool graded(StatusKind k) {
    return k == StatusKind::Slow || k == StatusKind::Haste || k == StatusKind::Blind || k == StatusKind::Fear || k == StatusKind::Drowsy ||
           k == StatusKind::Cooling || k == StatusKind::Freezing || k == StatusKind::Nearsight || k == StatusKind::ShieldBreak;
}
// [U-739] effects where every entry counts by itself (damage over time, marks, damage reductions that multiply, spell shields that each
// block one skill): under "add" another source keeps its own entry (its own time and its own credit); other effects merge into one
[[nodiscard]] constexpr bool apart(StatusKind k) {
    return is_dot(k) || k == StatusKind::Mark || k == StatusKind::DamageReduction || k == StatusKind::SpellShield;
}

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
    std::uint16_t tag = 0;     // [fin-bending] [U-242] the skill / item that put it (StackRule tag), for "one source = one skill"
    std::uint16_t fade_peak = 0;
    std::uint32_t fade_ms = 0;
    std::int32_t mark_damage = 0;  // stored on the mark itself, including when a copy supplied its damage
    std::uint16_t slow_interval = 0, slow_initial = 0;
    std::int16_t slow_delta = 0;
};

// [U-739] THE GAME'S TABLE: how each effect stacks when nothing else says (today's behaviour). Everything not listed: one effect,
// the strongest wins, from the same source and from others (a stun again keeps the longer time; slows: graded above)
[[nodiscard]] constexpr StackRule usual_stack(int kind) {
    StackRule r{.same = Stack::Strongest, .other = Stack::Strongest, .max = 0, .by = kStackByUnit, .combine = Combine::Add};
    switch (kind) {
        case int(StatusKind::Bleed): r.same = Stack::Add, r.other = Stack::Add, r.max = kBleedStacks; break;  // a source's hits up to 5 ×, every source its own
        case int(StatusKind::Shield): r.same = Stack::Add, r.other = Stack::Add; break;                       // every shield adds to one
        case int(StatusKind::Burn): case int(StatusKind::FreezingDamage):                                     // every source its own burn
        case int(StatusKind::Mark): case int(StatusKind::DamageReduction): case int(StatusKind::SpellShield):  // every source its own
            r.other = Stack::Add;
            break;
        case kStackStat: case kStackArea: case kStackAura: r.same = Stack::Add, r.other = Stack::Add; break;  // (a stat change: up to its
                                                                                                             // own stacks; areas: each hits)
        default: break;
    }
    return r;
}
// the table in use: the game's, with the game version's stack.<effect> lines over it (versions.cpp; the official version: the game's)
[[nodiscard]] inline std::array<StackRule, kStackKinds>& stack_table() {
    static std::array<StackRule, kStackKinds> t = [] {
        std::array<StackRule, kStackKinds> a{};
        for (int k = 0; k < kStackKinds; ++k) a[std::size_t(k)] = usual_stack(k);
        return a;
    }();
    return t;
}
[[nodiscard]] constexpr StackRule stack_of(int kind) {
    if consteval {
        return usual_stack(kind);
    } else {
        return stack_table()[std::size_t(kind)];
    }
}

class StatusSet {
public:
    static constexpr int kMax = 16;

    // [U-127] CC durations scaled by attacker CC amplify and target tenacity, then [U-739] the stacking rule (add).
    // false: it did not land (a "never" rule)
    constexpr bool apply(StatusKind k, std::int64_t now_ms, std::int64_t base_ms, std::int32_t value,
                         std::uint32_t source, const Stats& attacker, const Stats& target, StackRule rule = {}) {
        const std::int64_t ms = is_cc(k) ? cc_duration_ms(base_ms, attacker, target, ignores_tenacity(k)) : base_ms;
        now_ = now_ms;
        return add(k, now_ms + ms, value, source, rule);
    }
    // [U-739] ONE place where an effect meets the same effect on this unit: `rule` (the skill's / item's own; its Usual parts come from
    // the unit's own rule, then the table in use). The same source's entry meets rule.same, else another's meets rule.other.
    // "The same effect": the same kind; a mask that is a key (immunities, spell shields, damage reductions, unsensed) or a mark or a tether reveal: the
    // same value too. false: it did not land (never)
    constexpr bool add(StatusKind k, std::int64_t until_ms, std::int32_t value, std::uint32_t source, StackRule rule = {}) {
        if (k == StatusKind::Shield && value > 0)  // [U-612] shield breaking: a new shield loses that part at once
            if (const std::int32_t b = this->value(StatusKind::ShieldBreak); b > 0) {
                const std::int32_t lost = std::int32_t(std::int64_t(value) * std::min(b, 100) / 100);
                value -= lost, broken_ += lost;
                if (value <= 0) return true;
            }
        const StackRule r = stack_over(rule, stack_over(own_, stack_of(int(k))));
        const auto match = [&](const Status& s) { return s.kind == k && !s.fade_ms && ((!keyed(k) && k != StatusKind::Mark && k != StatusKind::Revealed) || s.value == value); };
        const auto mine = [&](const Status& s) { return r.by == kStackByThing ? s.tag == r.tag : s.source == source; };
        const auto how_to = [&](const Status& s) { return mine(s) ? r.same : r.other; };
        const Status fresh{k, until_ms, value, source, r.tag};
        int at = -1;  // the first of mine, else the first of another's
        for (int i = 0; i < n_ && !(at >= 0 && mine(s_[at])); ++i)
            if (match(s_[i]) && (at < 0 || mine(s_[i]))) at = i;
        if (at < 0) return push(fresh);
        const bool own = mine(s_[at]);
        Status& s = s_[at];
        const std::int64_t ms = std::max<std::int64_t>(0, until_ms - now_);
        switch (how_to(s)) {
            case Stack::Never: return false;
            case Stack::First: return true;
            case Stack::Newest: {  // every entry it meets goes (all of mine, or all of the others')
                int w = 0;
                for (int i = 0; i < n_; ++i)
                    if (!match(s_[i]) || mine(s_[i]) != own) s_[w++] = s_[i];
                n_ = std::uint8_t(w);
                return push(fresh);
            }
            case Stack::Refresh:
            case Stack::Extend:
                s.until_ms = how_to(s) == Stack::Refresh ? until_ms : std::max(s.until_ms, now_) + ms;
                s.value = stronger(k, s.value, value), s.source = source, s.tag = r.tag;
                return true;
            case Stack::Add: {
                if (!own && apart(k)) return push(fresh);  // another source: its own entry
                const std::int64_t most = r.max;           // (0: no limit)
                if (s.value == 0 && value == 0) {          // no value: the times add up (at most `most` times this one)
                    s.until_ms = std::max(s.until_ms, now_) + ms;
                    if (most) s.until_ms = std::min(s.until_ms, now_ + ms * most);
                    return true;
                }
                const std::int64_t sum = k == StatusKind::Mute ? stronger(k, s.value, value) : combine_values(r.combine, s.value, value, 100);
                s.value = std::int32_t(std::clamp<std::int64_t>(most ? std::max<std::int64_t>(s.value, std::min(sum, std::int64_t(value) * most)) : sum,
                                                                -2'000'000'000, 2'000'000'000));
                s.until_ms = std::max(s.until_ms, until_ms);
                return true;
            }
            default: {  // Strongest
                if (graded(k)) {  // [U-508] each one it meets by "strongest": a strong short one and a weak long one live side by side
                    for (int i = 0; i < n_; ++i) {
                        Status& c = s_[i];
                        if (!match(c) || how_to(c) != Stack::Strongest) continue;
                        if (c.value != value && (c.value > value) != (c.until_ms > until_ms) && c.until_ms != until_ms) continue;
                        c.until_ms = std::max(c.until_ms, until_ms), c.value = std::max(c.value, value);
                        return true;
                    }
                    return push(fresh);
                }
                s.until_ms = std::max(s.until_ms, until_ms), s.value = stronger(k, s.value, value);
                return true;
            }
        }
    }
    // Only configure a slow that landed. Its normal expiry still handles
    // debuff resistance and a cleanse immediately removes its progression.
    constexpr int progress_slow(std::uint32_t source, std::int64_t now, int interval, int delta, int initial) {
        if (initial <= 0 || !interval) return 0;
        for (int i = n_; i-- > 0;) {
            auto& s = s_[i];
            if (s.source != source || s.kind != StatusKind::Slow || s.until_ms <= now || s.slow_interval) continue;
            s.fade_peak = std::uint16_t(std::clamp(s.value, 0, 100));
            s.fade_ms = std::uint32_t(s.until_ms - now);
            s.slow_interval = std::uint16_t(interval);
            s.slow_delta = std::int16_t(delta);
            s.slow_initial = std::uint16_t(std::min(initial, 100));
            return s.fade_ms;
        }
        return 0;
    }
    constexpr void expire(std::int64_t now_ms) {
        now_ = now_ms;  // [U-739] (add's "now" for extend / add)
        int w = 0;
        for (int i = 0; i < n_; ++i) {
            Status& s = s_[i];
            if (s.until_ms <= now_ms || (s.kind == StatusKind::Shield && s.value <= 0)) continue;
            if (s.slow_interval && s.slow_initial) {
                const auto ticks = std::max<std::int64_t>(0, now_ms - (s.until_ms - s.fade_ms)) / s.slow_interval;
                const auto power = std::clamp<std::int64_t>(s.slow_initial + s.slow_delta * ticks, 0, 100);
                s.value = std::int32_t(power * s.fade_peak / s.slow_initial);
            } else if (s.fade_ms) {
                const auto left = std::min<std::int64_t>(s.until_ms - now_ms, s.fade_ms);
                s.value = std::int32_t((s.fade_peak * left + s.fade_ms - 1) / s.fade_ms);
            }
            s_[w++] = s;
        }
        n_ = std::uint8_t(w);
    }
    // Keep an independent curve per runner and pickup. A normal haste can
    // overtake a decaying one even if its initial value and duration are lower.
    constexpr bool fading_haste(std::uint32_t source, std::int64_t now_ms, int duration, int peak) {
        if (duration <= 0 || peak <= 0 || peak > 65535) return false;
        const Status fresh{StatusKind::Haste, now_ms + duration, peak, source, 0, std::uint16_t(peak), std::uint32_t(duration)};
        for (int i = 0; i < n_; ++i) {
            auto& s = s_[i];
            if (s.kind == StatusKind::Haste && s.source == source && s.fade_ms) {
                s = fresh;
                return true;
            }
        }
        return push(fresh);
    }
    constexpr void damage_mark(std::int64_t until, int id, std::uint32_t source, int damage) {
        consume(StatusKind::Mark, source, id);
        push({StatusKind::Mark, until, id, source, 0, 0, 0, damage});
    }
    // A chain ends independently of other chains, wards or timed reveals.
    constexpr void tether_sight(std::int64_t until, std::uint32_t source, std::int32_t link) {
        push({StatusKind::Revealed, until, link, source});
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
    // [U-739] the unit's own stacking rule for every effect that lands on it (unit keys same_source …; Usual parts: the table)
    constexpr void set_own(StackRule r) { own_ = r; }
    [[nodiscard]] constexpr const StackRule& own() const { return own_; }

private:
    // [U-739] the stronger of two values of one effect (chi block: the elements of both, 0 = all of them)
    [[nodiscard]] static constexpr std::int32_t stronger(StatusKind k, std::int32_t a, std::int32_t b) {
        if (k == StatusKind::Mute) return a == 0 || b == 0 ? 0 : a | b;
        return std::max(a, b);
    }
    constexpr bool push(const Status& s) {
        if (n_ < kMax) s_[n_++] = s;
        else if (is_cc(s.kind)) {  // [U-508] full: crowd control must not get lost, the status ending first gives way
            int first = 0;
            for (int i = 1; i < n_; ++i)
                if (s_[i].until_ms < s_[first].until_ms) first = i;
            s_[first] = s;
        }
        return true;
    }
    std::array<Status, kMax> s_{};
    std::uint8_t n_ = 0;
    std::int32_t broken_ = 0;  // [U-612]
    std::int64_t now_ = 0;     // [U-739] the last apply / expire
    StackRule own_{};          // [U-739]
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
static_assert([] {  // [fin-bending] [U-242] own rules: values add up; the first stays; per source; diminishing ([U-739] as StackRule)
    StatusSet s;
    Stats a;
    s.apply(StatusKind::Haste, 0, 1'000, 20, 1, a, a, {.same = Stack::Add, .other = Stack::Add});
    s.apply(StatusKind::Haste, 500, 1'000, 20, 2, a, a, {.same = Stack::Add, .other = Stack::Add});
    if (s.value(StatusKind::Haste) != 40 || s.size() != 1 || s[0].until_ms != 1'500) return false;
    s.apply(StatusKind::Grievous, 0, 1'000, 30, 1, a, a, {.same = Stack::First, .other = Stack::First});
    s.apply(StatusKind::Grievous, 0, 3'000, 60, 2, a, a, {.same = Stack::First, .other = Stack::First});
    if (s.value(StatusKind::Grievous) != 30) return false;
    s.apply(StatusKind::Burn, 0, 1'000, 100, 1, a, a, {.same = Stack::Add});
    s.apply(StatusKind::Burn, 0, 1'000, 100, 2, a, a, {.same = Stack::Add});
    s.apply(StatusKind::Burn, 0, 1'000, 100, 1, a, a, {.same = Stack::Add});
    if (s.size() != 4 || s.value(StatusKind::Burn) != 200) return false;
    s.apply(StatusKind::DamageReduction, 0, 1'000, 50, 1, a, a, {.same = Stack::Add, .combine = Combine::Diminishing});
    s.apply(StatusKind::DamageReduction, 0, 1'000, 50, 1, a, a, {.same = Stack::Add, .combine = Combine::Diminishing});
    return s.value(StatusKind::DamageReduction) == 75;
}());
static_assert([] {  // [final-sim] a bleed under its own rules: still one per source, still at most 5 × one hit ([U-739] or its max_stacks)
    StatusSet s;
    Stats a;
    for (int i = 0; i < 8; ++i) s.apply(StatusKind::Bleed, 0, 1'000, 100, 1, a, a, {.same = Stack::Add, .other = Stack::Add});
    s.apply(StatusKind::Bleed, 0, 1'000, 100, 2, a, a);
    s.apply(StatusKind::Bleed, 0, 1'000, 100, 2, a, a);
    if (s.size() != 2 || s.value(StatusKind::Bleed) != 500 || s[1].value != 200) return false;
    for (int i = 0; i < 12; ++i) s.apply(StatusKind::Bleed, i, 1'000, 100, 3, a, a, {.max = 3});
    return s.size() == 3 && s[2].value == 300;
}());
static_assert([] {  // [U-739] same source / other sources: refresh, extend, newest, never, add without a value, one source = the skill
    StatusSet s;
    Stats a;
    s.apply(StatusKind::Stun, 0, 2'000, 0, 1, a, a);
    s.apply(StatusKind::Stun, 100, 500, 0, 1, a, a, {.same = Stack::Refresh});  // the time starts again, even shorter
    if (s[0].until_ms != 600) return false;
    s.apply(StatusKind::Stun, 200, 1'000, 0, 2, a, a, {.other = Stack::Extend});  // another source: + its time
    if (s[0].until_ms != 1'600 || s[0].source != 2 || s.size() != 1) return false;
    s.apply(StatusKind::Slow, 0, 1'000, 50, 1, a, a);
    s.apply(StatusKind::Slow, 0, 3'000, 20, 2, a, a, {.other = Stack::Newest});  // the newest replaces the 50 %
    if (s.value(StatusKind::Slow) != 20) return false;
    if (!s.apply(StatusKind::Root, 0, 1'000, 0, 1, a, a) || s.apply(StatusKind::Root, 0, 1'000, 0, 2, a, a, {.other = Stack::Never})) return false;
    for (int i = 0; i < 3; ++i) s.apply(StatusKind::Silence, 0, 1'000, 0, 1, a, a, {.same = Stack::Add, .max = 2});  // times add, at most 2 ×
    for (int i = 0; i < s.size(); ++i)
        if (s[i].kind == StatusKind::Silence && s[i].until_ms != 2'000) return false;
    s.apply(StatusKind::Haste, 0, 1'000, 30, 7, a, a, {.same = Stack::Add, .by = kStackByThing, .tag = 9});
    s.apply(StatusKind::Haste, 0, 1'000, 30, 8, a, a, {.same = Stack::Add, .by = kStackByThing, .tag = 9});  // another unit's cast of the same skill
    return s.value(StatusKind::Haste) == 60 && usual_stack(int(StatusKind::Bleed)).max == kBleedStacks;
}());
static_assert([] {  // [U-739] a unit's own rule (unit keys) under the skill's; two sources' equal damage reductions both count now
    StatusSet s;
    Stats a;
    s.set_own({.other = Stack::Never});
    s.apply(StatusKind::Stun, 0, 1'000, 0, 1, a, a);
    if (s.apply(StatusKind::Stun, 0, 1'000, 0, 2, a, a) || !s.apply(StatusKind::Stun, 0, 1'000, 0, 2, a, a, {.other = Stack::Refresh})) return false;
    s.apply(StatusKind::DamageReduction, 0, 1'000, 20, 3, a, a);
    s.set_own({});
    s.apply(StatusKind::DamageReduction, 0, 1'000, 20, 4, a, a);
    return s.size() == 3;
}());
static_assert([] {
    StatusSet s;
    s.add(StatusKind::Mute, 1'000, 0, 0);  // [U-474] chi block is not hard CC: the World decides per skill / autoattack
    return s.can_cast() && s.can_attack() && s.can_move();
}());

}  // namespace em
