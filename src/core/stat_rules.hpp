#pragma once
// ======================================================================================
//  STACKING RULES [U-219][U-242][U-248] — how every number combines. The game code follows these;
//  the shop / stat panels show the same text. Change a rule here and in the function that applies it.
//
//  Defence / elemental defence (like LoL):  damage × 100 / (100 + effective defence)
//      effective defence = ((defence − flat reduction) × (1 − % reduction)) × (1 − % penetration) − flat penetration,
//      never below 0 from penetration (reduction may go below 0 = more damage: × (2 − 100 / (100 − def))). Order = LoL [U-248].
//  Haste (elemental / non-elemental):        cooldown × 100 / (100 + haste)        — additive, never reaches 0
//  Cast speed:                               cast time × 100 / (100 + cast speed)  — additive
//  Attack speed:                             base AS × (1 + growth % × (level − 1) + bonus %)  — % additive
//  Move speed:                               (base + flat bonuses) × (1 + bonus %)  then × slows / hastes
//                                            (the strongest slow and the strongest haste [U-739]; swimming halves)
//  Health / attack / elemental power:        base + base growth × (level − 1) + flat bonuses — additive
//  Tenacity:                                 additive, cap 80 %
//  Element resist / slow resist:             additive, cap 60 % / 80 %
//  Model size:                               additive %, never below 50 %
//  "+x %" of ANY stat (items, loadout, learned skills, talents) [U-624]: of the value after EVERY flat bonus;
//                                            they add up with each other (two +10 % = +20 %), applied once
//  Haste / cast speed below 0 (debuffs):     time × (100 − haste) / 100 — longer [U-624]
//  Sky events (comet, full moon, eclipse):   applied FIRST — environment modifiers [U-237]
// ======================================================================================
#include <cstdint>
#include <iterator>
#include <span>
#include <string_view>


namespace em {

// ======================================================================================
//  [U-739] ONE STACKING RULE for every effect — crowd control, damage over time, shields, buffs, stat changes, areas, auras:
//  what happens when an effect meets the same effect already on a unit, once for the SAME source and once for OTHER sources.
//  Each part may be "Usual" (0): the next level decides, part by part:
//      the skill's / item's own rule  →  the unit's (unit keys)  →  the game version's table (stack.<effect> lines)  →  the game's table
//  (usual_stack in core/status.hpp: today's behaviour). It replaces [U-242]'s fx_stack / fx_reapply / fx_source and [U-524]'s cc_rule.
//  In code:   StackRule{.same = Stack::Refresh, .other = Stack::Strongest}
//  In files:  same_source = Refresh / other_source = Strongest / max_stacks = 3 / source_is = Skill / values = Diminishing
// ======================================================================================
enum class Stack : std::uint8_t {
    Usual,      // the next level decides
    Refresh,    // one effect: its time starts again (even if that is shorter); the stronger value stays
    Extend,     // one effect: the new time is added to what is left; the stronger value stays
    Add,        // the values add up (each application one more stack, at most max_stacks per source); the time is renewed.
                // An effect without a value (a stun, a root …): the times add up
    Strongest,  // only the strongest counts (a weaker, longer one takes over when it ends); no value: the longer time
    Newest,     // the newest replaces the older one(s)
    First,      // the first stays, the new one is ignored (it still lands: it breaks a cast, shows in the recap)
    Never,      // the new one does not land at all while one is on (as if immune to it)
    Count
};
// how Add combines two values [U-242] (`one` = what 100 % is in these values)
enum class Combine : std::uint8_t { Usual, Add, Multiply, MultiplyPct, Diminishing, Count };
struct StackRule {
    Stack same = Stack::Usual;          // the same source applies it again while it is on
    Stack other = Stack::Usual;         // another source applies it while one is on
    std::uint8_t max = 0;               // Add: at most this many stacks per source (0 = the usual: a bleed 5, a stat change its own)
    std::uint8_t by = 0;                // what one source is: 0 the usual (the unit), 1 the unit that put it, 2 the skill / item that put
                                        // it (the same skill or item of anyone counts as one source)
    Combine combine = Combine::Usual;   // how Add combines the values (Usual = they add up)
    std::uint16_t tag = 0;              // (set by the code, not the makers: the number of the skill / item that put it, for by 2)
    constexpr bool operator==(const StackRule&) const = default;
};
inline constexpr std::uint8_t kStackByUnit = 1, kStackByThing = 2;
// the number of a skill / item by its name (StackRule tag: "one source = the skill / item": the same one of anyone) [U-242]
[[nodiscard]] constexpr std::uint16_t stack_tag(std::string_view name) {
    std::uint32_t h = 2166136261u;
    for (const char c : name) h = (h ^ std::uint8_t(c)) * 16777619u;
    return std::uint16_t(h ^ h >> 16);
}
// a's parts over b's: every part a leaves Usual comes from b
[[nodiscard]] constexpr StackRule stack_over(StackRule a, const StackRule& b) {
    if (a.same == Stack::Usual) a.same = b.same;
    if (a.other == Stack::Usual) a.other = b.other;
    if (a.max == 0) a.max = b.max;
    if (a.by == 0) a.by = b.by;
    if (a.combine == Combine::Usual) a.combine = b.combine;
    if (a.tag == 0) a.tag = b.tag;
    return a;
}
// the names in files and makers (index = the value), and the words of the one-line tooltip
inline constexpr const char* kStackNames[] = {"Usual", "Refresh", "Extend", "Add", "Strongest", "Newest", "First", "Never"};
inline constexpr const char* kStackWords[] = {"as usual", "refresh", "extend", "add up", "strongest wins", "newest wins", "first wins", "never"};
inline constexpr const char* kStackByNames[] = {"Usual", "Unit", "Skill"};  // (an item file may write Item: the same as Skill)
inline constexpr const char* kCombineNames[] = {"Usual", "Add", "Multiply", "MultiplyPct", "Diminishing"};
static_assert(std::size(kStackNames) == std::size_t(Stack::Count) && std::size(kCombineNames) == std::size_t(Combine::Count));
[[nodiscard]] constexpr std::int64_t combine_values(Combine c, std::int64_t a, std::int64_t b, std::int64_t one) {
    switch (c) {
        case Combine::Multiply: return a * b / one;
        case Combine::MultiplyPct: return (one + a) * (one + b) / one - one;
        case Combine::Diminishing: return one - (one - a) * (one - b) / one;
        default: return a + b;
    }
}
static_assert(combine_values(Combine::Diminishing, 50, 50, 100) == 75 && combine_values(Combine::MultiplyPct, 10, 10, 100) == 21 &&
              combine_values(Combine::Usual, 3, 4, 100) == 7);
// [U-739] one name of a list, any case (−1: none)
[[nodiscard]] constexpr int stack_name_index(std::span<const char* const> names, std::string_view v) {
    for (std::size_t i = 0; i < names.size(); ++i) {
        const std::string_view n = names[i];
        bool eq = n.size() == v.size();
        for (std::size_t c = 0; eq && c < n.size(); ++c) eq = (n[c] | 32) == (v[c] | 32);
        if (eq) return int(i);
    }
    return -1;
}
// [U-739] one key of a stacking rule in a file (.champ skill keys, item keys, unit keys): same_source / other_source = a kStackNames
// name, max_stacks = 0 … 99, source_is = Usual / Unit / Skill (or Item), values = a kCombineNames name.
// 0: not a stacking key, 1: set, 2: a bad value
[[nodiscard]] constexpr int read_stack_key(StackRule& r, std::string_view key, std::string_view v) {
    if (key == "same_source" || key == "other_source") {
        const int i = stack_name_index(kStackNames, v);
        if (i < 0) return 2;
        (key == "same_source" ? r.same : r.other) = Stack(i);
        return 1;
    }
    if (key == "source_is") {
        const int i = stack_name_index(kStackByNames, v == "Item" || v == "item" ? std::string_view("Skill") : v);
        if (i < 0) return 2;
        r.by = std::uint8_t(i);
        return 1;
    }
    if (key == "values") {
        const int i = stack_name_index(kCombineNames, v);
        if (i < 0) return 2;
        r.combine = Combine(i);
        return 1;
    }
    if (key == "max_stacks") {
        int n = 0;
        for (const char c : v) {
            if (c < '0' || c > '9' || n > 99) return 2;
            n = n * 10 + (c - '0');
        }
        if (v.empty() || n > 99) return 2;
        r.max = std::uint8_t(n);
        return 1;
    }
    return 0;
}
static_assert([] {
    StackRule r;
    return read_stack_key(r, "same_source", "refresh") == 1 && r.same == Stack::Refresh && read_stack_key(r, "max_stacks", "3") == 1 && r.max == 3 &&
           read_stack_key(r, "source_is", "Item") == 1 && r.by == kStackByThing && read_stack_key(r, "other_source", "sometimes") == 2 &&
           read_stack_key(r, "cc_ms", "1") == 0;
}());

// [U-248] LoL order: flat reduction, % reduction, % penetration, flat penetration (lethality).
[[nodiscard]] constexpr double effective_defence(double def, double flat_red, double pct_red, double pct_pen, double flat_pen) {
    double d = def - flat_red;
    if (d > 0) d *= 1 - pct_red;
    if (d > 0) d *= 1 - pct_pen;
    if (d > 0) {
        d -= flat_pen;
        if (d < 0) d = 0;
    }
    return d;
}
static_assert(effective_defence(100, 10, 0.3, 0.4, 20) > 17.7 && effective_defence(100, 10, 0.3, 0.4, 20) < 17.9);

// One line per stat for the shop / stat panels.
[[nodiscard]] constexpr std::string_view stacking_text(std::string_view stat) {
    if (stat == "defence" || stat == "elemental defence") return "adds up; damage × 100 / (100 + defence)";
    if (stat == "haste") return "adds up; cooldown × 100 / (100 + haste) — never 0";
    if (stat == "cast speed") return "adds up; cast time × 100 / (100 + cast speed)";
    if (stat == "attack speed") return "% adds up on top of the base attack speed";
    if (stat == "move speed") return "flat adds up, then × (1 + bonus %)";
    if (stat == "move speed %") return "% adds up, applied after flat move speed";
    if (stat == "tenacity") return "adds up, max 80 %";
    if (stat == "element resist") return "adds up per element, max 60 %";
    if (stat == "slow resist") return "adds up, max 80 % (ice and other slows apart)";
    if (stat == "model size") return "adds up, never below 50 %";
    if (stat == "penetration") return "% first, then flat";
    return "adds up";
}

}  // namespace em
