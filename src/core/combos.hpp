#pragma once
// [U-640][U-641] Combined abilities: ONE system for every meeting of skills (ENGINE-EXTRAS [X-293]).
// (It replaces the element combos [U-134][X-72] and group bending [U-135][X-73]: they are rows of the table below.)
//
// WHEN skills MEET (game/mechanics/interactions.cpp):
//   touch        a moving skill (bolt, wave, tornado) passes through another skill's area (a field, a tornado, a blast);
//   same target  two skills hit the same enemy unit within kMixWindowMs.
//   Every pair of skills meets once. Skills already joined are ONE combination (counted up to kMixMax abilities).
// WHO meets decides the rules:
//   own    the same caster — only Avatars and Dark Avatars (ChampionDef::avatar). Without own rules of their own they
//          work like ally + ally;
//   ally   two casters of the same team: each champion's own rules first (ChampionDef::combos with `meet`), then kMixRules;
//   enemy  skills of two teams: the clash table kClashRules.
// OWN / ALLY: every skill still deals its own damage, nothing disappears. The level of the combination:
//   minimal  only the pair's generic effect (kMixFx) spreads: the fire's burn into the air, a steam cloud …
//   weak     + the effect + 5 % damage per ability in the combination (2 abilities: +10 %, 3: +15 %)
//   medium   + 10 % per ability;  strong  + 20 % per ability.
//   The combination keeps its highest level; the joined skills' later hits get the bonus (mix_pct).
// UNIQUE OUTCOMES: a champion's own rule may name a skill (ChampionDef::Combo::skill): it appears where they meet, cast
//   by that champion (the met skills go on), or it replaces them.
// ENEMY: each side's strength = its damage × its edge % (kClashRules); the stronger goes on with (1 − weaker / stronger)
//   of its damage and size, the weaker is gone; equal strength: both gone. Pairs not in the table pass each other.
#include <algorithm>
#include <array>
#include <cstdint>
#include <string_view>

#include "core/elements.hpp"
#include "core/status.hpp"

namespace em {

// what one part of a combination is
enum class MixBy : std::uint8_t {
    None,
    Element,  // any skill of this element (value = Element)
    Sub,      // any skill of this sub-element (value = SubElement)
    Kind,     // any skill of this kind (value = SkillKind: Bolt, Field, Tornado …)
    Skill,    // exactly this skill, by name (any champion's, a Q option, a special)
    Key,      // the rule owner's own skill on this key (value = Slot number: 1 Q … 8 G)
};
inline constexpr std::string_view kMixByNames[] = {"none", "element", "sub", "kind", "skill", "key"};
struct MixPart {
    MixBy by = MixBy::None;
    std::uint8_t value = 0;
    std::string_view skill{};  // MixBy::Skill
};
[[nodiscard]] constexpr MixPart mix_el(Element e) { return {MixBy::Element, std::uint8_t(e), {}}; }
[[nodiscard]] constexpr MixPart mix_sub(SubElement s) { return {MixBy::Sub, std::uint8_t(s), {}}; }
[[nodiscard]] constexpr MixPart mix_key(int slot) { return {MixBy::Key, std::uint8_t(slot), {}}; }

enum class MixLevel : std::uint8_t { Minimal, Weak, Medium, Strong };
inline constexpr std::string_view kMixLevelNames[] = {"minimal", "weak", "medium", "strong"};
inline constexpr int kMixLevelPct[] = {0, 5, 10, 20};  // + % damage per ability in the combination
inline constexpr int kMixMax = 5;                      // abilities counted at most
inline constexpr std::int64_t kMixWindowMs = 1'000;    // "same target": the second hit within this time
[[nodiscard]] constexpr int mix_pct(MixLevel l, int abilities) {
    return abilities < 2 ? 0 : kMixLevelPct[std::size_t(l)] * std::min(abilities, kMixMax);
}
inline constexpr std::uint8_t kMixAlly = 1, kMixOwn = 2;  // MixRule::who bits (own: Avatars / Dark Avatars only)

// ---- the generic effect of a pair: what spreads when they meet (data; interactions.cpp applies it)
enum class MixFx : std::uint8_t { None, Firestorm, Steam, Lava, IceShards, Mud, Sandstorm, Group, Thunder, Blizzard, Count };
inline constexpr std::string_view kMixFxNames[] = {"none", "firestorm", "steam", "lava", "ice_shards", "mud", "sandstorm", "group", "thunder", "blizzard"};
enum class MixGround : std::uint8_t { None, Steam, Lava, Sand, Snow, Smoke };  // left where they meet (a cloud / a lava pool)
struct MixFxDef {
    std::string_view says;                 // what it does, in words (help page, tooltip)
    std::uint32_t colour = 0xffffff;       // the label
    MixGround ground = MixGround::None;    // the zone's size (a lava pool: 2 / 3 of it)
    std::int32_t ground_ms = 0;
    StatusKind cc = StatusKind::Count;     // every later hit of the joined skills also puts this
    std::int32_t cc_ms = 0, cc_val = 0;
    Element turn_from = Element::None;     // the joined skills of this element become turn_to …
    SubElement turn_to = SubElement::Physical;
    Element grow = Element::None;          // … the joined skills of this element grow grow_pct (size)
    std::int16_t grow_pct = 0;
    bool feeds = false;                    // group bending: a zone that can be fed (SkillDef::group) grows +25 %, lasts +1 s
};
inline constexpr MixFxDef kMixFx[] = {
    {"nothing more", 0xffffff},
    {"the air catches fire, the fire grows +25 %, hits burn", 0xff7a20, MixGround::None, 0, StatusKind::Burn, 2'000, 1'500, Element::Air,
     SubElement::Fire, Element::Fire, 25},
    {"a steam cloud (blocks sight) for 3 s", 0xd8e4ea, MixGround::Steam, 3'000},
    {"a lava pool for 8 s", 0xff5014, MixGround::Lava, 8'000},
    {"the water freezes into ice, hits slow 40 %", 0x9ee6ff, MixGround::None, 0, StatusKind::Slow, 1'500, 40, Element::Water, SubElement::Ice},
    {"hits slow 50 %", 0x8a6a3a, MixGround::None, 0, StatusKind::Slow, 700, 50},
    {"a sand cloud for 2 s, hits blind 70 %", 0xd8b878, MixGround::Sand, 2'000, StatusKind::Blind, 700, 70},
    {"a zone that can be fed grows +25 % and lasts +1 s", 0xfff0a0, MixGround::None, 0, StatusKind::Count, 0, 0, Element::None,
     SubElement::Physical, Element::None, 0, true},
    {"the water carries the lightning: hits stun 0.3 s", 0x9ab8ff, MixGround::None, 0, StatusKind::Stun, 300, 0},
    {"a snow cloud for 3 s, hits slow 40 %", 0xeaf6ff, MixGround::Snow, 3'000, StatusKind::Slow, 1'200, 40},
};
static_assert(std::size(kMixFx) == std::size_t(MixFx::Count) && std::size(kMixFxNames) == std::size_t(MixFx::Count));

// ---- one combination rule. The built-in table below and every champion's own (ChampionDef::Combo::meet) use it.
struct MixRule {
    std::string_view name{};             // the label and the help ("" = the outcome skill's name)
    std::array<MixPart, 3> parts{};      // 2 or 3 parts (unused: MixBy::None)
    std::uint8_t who = kMixAlly | kMixOwn;
    MixLevel level = MixLevel::Minimal;
    MixFx fx = MixFx::None;              // the generic effect (None: the element pair's, from kMixRules)
    std::uint8_t outcome = 0;            // with an outcome skill: 0 it appears where they meet (they go on), 1 it replaces them
    [[nodiscard]] constexpr int nparts() const {
        return int(std::ranges::count_if(parts, [](const MixPart& p) { return p.by != MixBy::None; }));
    }
};

// [U-640] the built-in pairs: the first row that fits wins (sub-elements before elements). The level says how well the
// two match: air feeds fire (strong), opposites only make steam (minimal).
inline constexpr MixRule kMixRules[] = {
    {"Thunderstorm", {mix_sub(SubElement::Lightning), mix_el(Element::Water)}, kMixAlly | kMixOwn, MixLevel::Strong, MixFx::Thunder},
    {"Cooling lava", {mix_sub(SubElement::Lava), mix_el(Element::Water)}, kMixAlly | kMixOwn, MixLevel::Minimal, MixFx::Steam},
    {"Blizzard", {mix_sub(SubElement::Ice), mix_el(Element::Air)}, kMixAlly | kMixOwn, MixLevel::Medium, MixFx::Blizzard},
    {"Firestorm", {mix_el(Element::Fire), mix_el(Element::Air)}, kMixAlly | kMixOwn, MixLevel::Strong, MixFx::Firestorm},
    {"Lava", {mix_el(Element::Fire), mix_el(Element::Earth)}, kMixAlly | kMixOwn, MixLevel::Medium, MixFx::Lava},
    {"Mud", {mix_el(Element::Water), mix_el(Element::Earth)}, kMixAlly | kMixOwn, MixLevel::Medium, MixFx::Mud},
    {"Ice shards", {mix_el(Element::Water), mix_el(Element::Air)}, kMixAlly | kMixOwn, MixLevel::Weak, MixFx::IceShards},
    {"Sandstorm", {mix_el(Element::Air), mix_el(Element::Earth)}, kMixAlly | kMixOwn, MixLevel::Weak, MixFx::Sandstorm},
    {"Steam", {mix_el(Element::Fire), mix_el(Element::Water)}, kMixAlly | kMixOwn, MixLevel::Minimal, MixFx::Steam},
    {"Group bending", {mix_el(Element::Fire), mix_el(Element::Fire)}, kMixAlly | kMixOwn, MixLevel::Strong, MixFx::Group},
    {"Group bending", {mix_el(Element::Water), mix_el(Element::Water)}, kMixAlly | kMixOwn, MixLevel::Strong, MixFx::Group},
    {"Group bending", {mix_el(Element::Earth), mix_el(Element::Earth)}, kMixAlly | kMixOwn, MixLevel::Strong, MixFx::Group},
    {"Group bending", {mix_el(Element::Air), mix_el(Element::Air)}, kMixAlly | kMixOwn, MixLevel::Strong, MixFx::Group},
};

// ---- [U-640] enemy skills that meet: the clash table (a = the side with edge_a, either order)
struct ClashRule {
    std::string_view says;
    MixPart a, b;
    std::int16_t edge_a = 100, edge_b = 100;  // % of the damage that counts as strength
    MixGround puff = MixGround::None;         // a small cloud where they meet
};
inline constexpr ClashRule kClashRules[] = {
    {"Water puts out fire", mix_el(Element::Water), mix_el(Element::Fire), 150, 100, MixGround::Steam},
    {"Earth blocks fire", mix_el(Element::Earth), mix_el(Element::Fire), 200, 100, MixGround::Smoke},
    {"Earth blocks air", mix_el(Element::Earth), mix_el(Element::Air), 200, 100, MixGround::Sand},
    {"Earth and water stop each other", mix_el(Element::Earth), mix_el(Element::Water), 100, 100},
    {"Fire against fire", mix_el(Element::Fire), mix_el(Element::Fire), 100, 100, MixGround::Smoke},
    {"Stone against stone", mix_el(Element::Earth), mix_el(Element::Earth), 100, 100, MixGround::Smoke},
    {"Water against water", mix_el(Element::Water), mix_el(Element::Water), 100, 100},
    {"Air against air", mix_el(Element::Air), mix_el(Element::Air), 100, 100},
};
inline constexpr std::int32_t kClashPuffRadius = 60;
inline constexpr std::int64_t kClashPuffMs = 1'500;
// how much of the stronger skill is left, in % (equal strength → 0 = both gone)
[[nodiscard]] constexpr std::int32_t clash_left_pct(std::int64_t strong, std::int64_t weak) {
    if (strong <= 0) return 0;
    return std::int32_t(100 - weak * 100 / strong);
}

// does an element / sub-element part fit a skill made of `sub`? (Kind / Skill / Key parts need the skill: game side)
[[nodiscard]] constexpr bool part_fits_sub(const MixPart& p, SubElement sub) {
    if (p.by == MixBy::Element) return base_element(sub) == Element(p.value) && sub != SubElement::Physical;
    if (p.by == MixBy::Sub) return sub == SubElement(p.value);
    return false;
}
// the first built-in row that fits two skills of these sub-elements (nullptr: none)
[[nodiscard]] constexpr const MixRule* table_rule(SubElement a, SubElement b) {
    for (const MixRule& r : kMixRules)
        if ((part_fits_sub(r.parts[0], a) && part_fits_sub(r.parts[1], b)) || (part_fits_sub(r.parts[0], b) && part_fits_sub(r.parts[1], a))) return &r;
    return nullptr;
}
// the clash of two enemy skills (nullptr: they pass each other); swapped = a's edge belongs to the second skill
[[nodiscard]] constexpr const ClashRule* clash_rule(SubElement a, SubElement b, bool* swapped = nullptr) {
    for (const ClashRule& r : kClashRules) {
        if (part_fits_sub(r.a, a) && part_fits_sub(r.b, b)) return swapped ? (*swapped = false, &r) : &r;
        if (part_fits_sub(r.a, b) && part_fits_sub(r.b, a)) return swapped ? (*swapped = true, &r) : &r;
    }
    return nullptr;
}

static_assert(mix_pct(MixLevel::Weak, 2) == 10 && mix_pct(MixLevel::Medium, 3) == 30 && mix_pct(MixLevel::Strong, 9) == 100 &&
              mix_pct(MixLevel::Minimal, 4) == 0 && mix_pct(MixLevel::Strong, 1) == 0);
static_assert(table_rule(SubElement::Air, SubElement::BlueFire)->fx == MixFx::Firestorm && table_rule(SubElement::Lightning, SubElement::Ice)->fx == MixFx::Thunder);
static_assert(table_rule(SubElement::Lava, SubElement::Mud)->fx == MixFx::Steam && table_rule(SubElement::Earth, SubElement::Mud)->fx == MixFx::Mud);
static_assert(table_rule(SubElement::Water, SubElement::Water)->fx == MixFx::Group && table_rule(SubElement::Physical, SubElement::Fire) == nullptr);
static_assert(clash_rule(SubElement::Fire, SubElement::Ice)->edge_a == 150 && clash_rule(SubElement::Air, SubElement::Water) == nullptr);
static_assert(clash_left_pct(100, 100) == 0 && clash_left_pct(200, 100) == 50 && clash_left_pct(100, 0) == 100);

}  // namespace em
