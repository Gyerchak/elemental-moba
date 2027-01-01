#include "game/champions/own_slots.hpp"
// [X-13][X-59] The champion roster and the special-skill list. [U-769] No champion is built in: every one comes from a file (a pack's
// champions_data/, an own champion) and registers here.
#include "game/loadout/loadout.hpp"
#include "game/match/pipeline.hpp"
#include "game/champions/custom.hpp"
#include "game/loadout/aspects.hpp"  // [U-680] [fin-aspects]
#include "game/mobs/unit_tweaks.hpp"
#include <algorithm>
#include <array>
#include <cstdio>
#include <format>
#include <limits>
#include <string>
#include <vector>

#include "game/skills/awaken_skills.hpp"  // [U-769]
#include "game/versions.hpp"                // [U-769] version_champion_joined
#include "game/skills/q_options.hpp"
#include "game/skills/specials.hpp"
#include "game/skills/summoners.hpp"  // [fin-sections] [U-575]
#include "game/match/game_rules.hpp"
#include "game/match/modes.hpp"  // [U-699] mode_summoner_allowed

namespace em {

// [U-684] a champion's autoattack look: its own key, else its sub-element's ([U-769] the themes by name were built-in champions')
AutoLook auto_look_of(const ChampionDef& c) {
    using L = AutoLook;
    if (c.auto_look > 0 && c.auto_look < std::uint8_t(L::Count)) return L(c.auto_look);
    return auto_look_for(c.sub, c.range == Range::Ranged);
}

AutoLook auto_look_for(SubElement sub, bool ranged) {
    using L = AutoLook;
    switch (sub) {
        case SubElement::Fire: return L::Fireball;
        case SubElement::BlueFire: return L::BlueFlame;
        case SubElement::Lightning: return L::Spark;
        case SubElement::Combustion: return L::Powder;
        case SubElement::Water: return L::WaterOrb;
        case SubElement::Ice: return L::IceShard;
        case SubElement::Steam: return L::Steam;
        case SubElement::Wood: return L::Thorn;
        case SubElement::Blood: return L::Blood;
        case SubElement::Mud: return L::MudBall;
        case SubElement::Air: return L::Gust;
        case SubElement::Earth: case SubElement::EarthArmor: return L::RockShard;
        case SubElement::Lava: return L::Lava;
        case SubElement::Metal: case SubElement::MetalArmor: return L::MetalShard;
        case SubElement::Physical: break;
    }
    return ranged ? L::Arrow : L::Dagger;
}

namespace {

constexpr std::size_t kElementSpecials = std::size(data::kSpecialRows);
constexpr auto kSpecials = [] {  // [fin-sections] [U-575] the elemental specials, then the summoner spells
    std::array<SkillDef, kElementSpecials + std::size(data::kSummonerRows)> a{};
    for (std::size_t i = 0; i < kElementSpecials; ++i) a[i] = data::kSpecialRows[i].def;
    for (std::size_t i = 0; i < std::size(data::kSummonerRows); ++i) a[kElementSpecials + i] = data::kSummonerRows[i].def;
    return a;
}();

constexpr auto kQ = [] {
    std::array<SkillDef, std::size(data::kQOptions)> a{};
    for (std::size_t i = 0; i < a.size(); ++i) a[i] = data::kQOptions[i].def;
    return a;
}();
// [leftovers] the most each table can hold (the built-in rows + the own skills) must fit PickId, the number every pick travels as
static_assert(kQ.size() + kMaxOwnSkills <= std::size_t(std::numeric_limits<PickId>::max()), "Q options: the table outgrew PickId");
static_assert(kSpecials.size() + kMaxOwnSkills <= std::size_t(std::numeric_limits<PickId>::max()), "specials: the table outgrew PickId");

// [X-43] A kit with this Q: max 1 targeted skill; non-mages scale with attack [U-110].
constexpr bool kit_ok_with(const ChampionDef& c, const SkillDef& q) {
    Kit kit{to_ability(c.p, Slot::P), to_ability(q, Slot::Q), to_ability(c.w, Slot::W),
            to_ability(c.e, Slot::E), to_ability(c.r, Slot::R), to_ability(c.t, Slot::T), to_ability(c.y, Slot::Y)};
    return c.league_kit || kit_ok(kit, c.mage);
}
constexpr bool q_ok(const ChampionDef& c, std::size_t q, bool check_pool = true) {
    if (check_pool && !c.q_pool[0].empty() && std::ranges::find(c.q_pool, data::kQOptions[q].def.name) == c.q_pool.end()) return false;  // [U-270]
    return (c.avatar || data::kQOptions[q].element == c.element) && kit_ok_with(c, data::kQOptions[q].def);  // [U-279]
}
}  // namespace

// The roster in use: the champions of the files, in the order they joined [U-210][U-769]. Reserved so pointers stay valid:
// it NEVER grows past kMaxChampions ([roster16] content.hpp: champion numbers are ChampId, int16).
std::vector<ChampionDef>& roster_vec() {
    static std::vector<ChampionDef> v = [] {
        std::vector<ChampionDef> r;
        r.reserve(kMaxChampions);
        return r;
    }();
    return v;
}
namespace {
std::vector<ChampionDef> g_official;  // [U-769] each champion as it joined (restore_official_numbers: a version's lines come off again)
}

std::span<const ChampionDef> champions() { return roster_vec(); }
namespace {
std::vector<std::string_view> g_own_q, g_own_special;  // [U-520] who owns each own Q / special
}
// [U-520] own Q / F / G skills join at the end; reserved, so pointers to skills stay valid ([leftovers] kMaxOwnSkills: content.hpp)
template <class A>
std::vector<SkillDef> table_of(const A& a) {
    std::vector<SkillDef> v;
    v.reserve(a.size() + kMaxOwnSkills);
    v.assign(a.begin(), a.end());
    return v;
}
std::vector<SkillDef>& specials_store() {
    static std::vector<SkillDef> a = table_of(kSpecials);
    return a;
}
std::vector<SkillDef>& q_store() {
    static std::vector<SkillDef> a = table_of(kQ);
    return a;
}
void reset_custom_champions() {
    roster_vec().clear(), g_official.clear();  // [U-769] (no built-in champion stays)
    q_store().resize(kQ.size()), specials_store().resize(kSpecials.size());  // [U-520]
    g_own_q.clear(), g_own_special.clear();
    aspects_changed();  // [U-680] [fin-aspects]
}  // [U-277]
std::string champion_refused(std::string_view name, std::string_view reason) {  // [roster16]
    static std::vector<std::string> logged;
    std::string line = std::format("Champion {} did not join: {}", name, reason);
    if (std::ranges::find(logged, line) == logged.end()) std::fprintf(stderr, "%s\n", line.c_str()), logged.push_back(line);
    return line;
}
namespace {
// [roster16] a refused champion: the reason to the caller (who reports it, with its file), else once to stderr — never silently
int refused(const ChampionDef& c, std::string reason, std::string* why) {
    if (why) *why = std::move(reason);
    else (void)champion_refused(c.name, reason);
    return -1;
}
}  // namespace
int register_champion(const ChampionDef& c, std::string* why) {
    auto& v = roster_vec();
    if (v.size() >= kMaxChampions)  // [U-415] was 64 — with 71 built-ins no own champion could register; [roster16] 127 → kMaxChampions
        return refused(c, std::format("the roster is full ({} champions at most)", kMaxChampions), why);
    Kit kit{to_ability(c.p, Slot::P), to_ability(c.w, Slot::W), to_ability(c.e, Slot::E), to_ability(c.r, Slot::R), to_ability(c.t, Slot::T),
            to_ability(c.y, Slot::Y)};
    if (!c.league_kit && !kit_ok(kit, c.mage)) return refused(c, "its kit breaks the kit rules (targeted skills, scaling)", why);
    // [U-520] its own Q / F / G skills join the tables (same order everywhere: the same files in the same order)
    auto add_own = [](const ChampionDef& active) {
        if (active.q_own.kind != SkillKind::None && g_own_q.size() < kMaxOwnSkills) q_store().push_back(active.q_own), g_own_q.push_back(active.name);
        for (const SkillDef* s : {&active.f_own, &active.g_own})
            if (s->kind != SkillKind::None && g_own_special.size() < kMaxOwnSkills) specials_store().push_back(*s), g_own_special.push_back(active.name);
    };
    for (const ChampionDef& o : v)
        if (o.name == c.name) return refused(c, "a champion of that name is already in the roster", why);
    v.push_back(c), g_official.push_back(c);
    version_champion_joined(v.back());  // [U-769] the game version's lines for it (and its skills), as for the others
    add_own(v.back());
    aspects_changed();  // [U-680] [fin-aspects]
    return int(v.size()) - 1;
}
// [U-95] the tables in use are copies, so an own game version can change numbers (game/versions.cpp)
std::span<const SkillDef> specials() { return specials_store(); }
std::span<const SkillDef> q_options() { return q_store(); }
std::span<SkillDef> specials_mut() { return specials_store(); }
std::span<SkillDef> q_options_mut() { return q_store(); }
std::span<ChampionDef> champions_mut() { return roster_vec(); }
void sync_own_slots() {
    // Registration appends Q, then each nonempty F/G, in roster order.
    // Versions can change the numbers but cannot add or remove a slot.
    auto& qs = q_store();
    auto& extra = specials_store();
    std::size_t next_q = kQ.size(), next_extra = kSpecials.size();
    for (const ChampionDef& c : roster_vec()) {
        if (c.q_own.kind != SkillKind::None && next_q < qs.size()) qs[next_q++] = c.q_own;
        for (const auto* slot : {&c.f_own, &c.g_own})
            if (slot->kind != SkillKind::None && next_extra < extra.size()) extra[next_extra++] = *slot;
    }
}
void restore_official_numbers() {  // champions ([U-769] as they joined), Q options and specials back to their own numbers
    std::ranges::copy(g_official, roster_vec().begin());
    aspects_changed();
    std::ranges::copy(kSpecials, specials_store().begin());
    std::ranges::copy(kQ, q_store().begin());
    sync_own_slots();
    restore_setup();  // [U-483] runes / masteries / keystones / trees back to the defaults
    restore_items();  // [U-535] own items of a version are gone
    clear_unit_tweaks();  // [U-546]
}
Element q_option_element(int q) {
    if (q >= int(kQ.size()) && q < int(q_store().size())) return base_element(q_store()[std::size_t(q)].sub);  // [U-520]
    return q >= 0 && q < int(kQ.size()) ? data::kQOptions[std::size_t(q)].element : Element::None;
}
bool draft_accepts_q(const ChampionDef& draft, int q) {
    return q >= 0 && q < int(kQ.size()) && q_ok(draft, std::size_t(q), false);
}
static bool compatible_q(int champ, int q) {
    if (champ < 0 || champ >= int(roster_vec().size()) || q < 0 || q >= int(q_store().size())) return false;
    if (q >= int(kQ.size())) return g_own_q[std::size_t(q) - kQ.size()] == roster_vec()[std::size_t(champ)].name;  // [U-520] only its owner
    return q_ok(roster_vec()[std::size_t(champ)], std::size_t(q));
}
int default_q(int champ) {
    if (champ < 0 || champ >= int(roster_vec().size())) return -1;
    for (int q = int(kQ.size()); q < int(q_store().size()); ++q)  // [U-520] its own Q first
        if (compatible_q(champ, q)) return q;
    // A fixed League kit without Q keeps that slot empty. Other kits can use a shared default.
    if (roster_vec()[std::size_t(champ)].league_kit && !q_choices_enabled()) return -1;
    for (int q = 0; q < int(kQ.size()); ++q)
        if (compatible_q(champ, q)) return q;
    return -1;
}

bool q_allowed(int champ, int q) {
    return compatible_q(champ, q) && (q_choices_enabled() || q == default_q(champ));
}

bool is_summoner_special(int special) { return special >= int(kElementSpecials) && special < int(kSpecials.size()); }  // [fin-sections] [U-575]
int summoner_special(std::uint8_t summoner) {
    for (std::size_t i = kElementSpecials; i < kSpecials.size(); ++i)
        if (summoner && specials_store()[i].summoner == summoner) return int(i);
    return -1;
}
namespace {
// [sec-vision] [U-693] a summoner spell of an older League ward era is offered only in that era (Far Glimpse: ward_era 3 or 4, before V5.22)
bool summoner_offered(int special) {
    const std::uint8_t s = specials_store()[std::size_t(special)].summoner;
    return allows(Mech::SummonerSpells) && (s != std::uint8_t(Summoner::Clairvoyance) || rule_value(RuleKey::WardEra) >= 300) &&
           (s != std::uint8_t(Summoner::IceSeeker) || allows(Mech::Snowball)) &&  // [U-691] [sec-modes] the Ice Seeker: Mech::Snowball
           mode_summoner_allowed(s) && ((s != std::uint8_t(Summoner::Clarity) && s != std::uint8_t(Summoner::Garrison) && s != std::uint8_t(Summoner::Promote)) ||
                                        mode_summoner_listed(s));  // [U-699] the mode's summoner spells (pick.summoners; its own ones only where listed)
}
}  // namespace
bool special_allowed(int special, Element e) {
    if (is_summoner_special(special)) return summoner_offered(special);  // [fin-sections] [U-575] any champion, in the League section
    if (mode_summoners_only()) return false;
    if (special < 0 || special >= int(std::size(data::kSpecialRows))) return false;  // ([U-520] own ones: only their owner)
    // [U-448] no magic stance as a pick: non-benders get the stances (the whole set) only at the 60:00 alignment
    if (data::kSpecialRows[std::size_t(special)].def.kind == SkillKind::MagicStance) return false;
    return data::kSpecialRows[std::size_t(special)].element == e;
}
bool special_after_ok(int special, int first, const ChampionDef& c) {
    if (special < 0 || special >= int(std::size(data::kSpecialRows)) || !data::kSpecialRows[std::size_t(special)].after_metal) return true;
    const auto metal = [](SubElement s) { return s == SubElement::Metal || s == SubElement::MetalArmor; };
    if (metal(c.sub)) return true;
    return first >= 0 && first != special && first < int(specials_store().size()) && metal(specials()[std::size_t(first)].sub);
}
bool special_allowed(int special, const ChampionDef& c) {
    if (is_summoner_special(special)) return summoner_offered(special);  // [fin-sections] [U-575] ([sec-vision] its era)
    if (mode_summoners_only()) return false;
    if (special >= int(kSpecials.size()) && special < int(specials_store().size()))
        return g_own_special[std::size_t(special) - kSpecials.size()] == c.name;  // [U-520] ([fin-sections] after the summoner spells)
    if (special < 0 || special >= int(std::size(data::kSpecialRows))) return false;
    if (c.avatar) return data::kSpecialRows[std::size_t(special)].element != Element::None;  // [U-279] any bender special
    return special_allowed(special, c.element);
}
}  // namespace em

namespace em {

// ---------------------------------------------------------------- [U-296] awakening of non-benders
namespace {
// the really basic set per element (Q W E R), by skill name (Claude idea; existing skills)
constexpr std::array<std::array<std::string_view, 4>, 4> kAwakenSets = {{
    {"Water Whip", "Healing Water", "Ice Slide", "Whirlpool"},  // Water
    {"Rock Throw", "Earth Wall", "Pillar Rise", "Earthquake"},   // Earth
    {"Fire Bolt", "Fire Whip", "Jet Propulsion", "Blaze Ring"},  // Fire
    {"Air Gust", "Air Scooter", "Air Step", "Tornado"},          // Air
}};
const SkillDef* skill_by_name(std::string_view name) {
    for (const ChampionDef& c : champions())
        for (const SkillDef* s : {&c.p, &c.w, &c.e, &c.r, &c.t, &c.y})
            if (s->name == name) return s;
    for (const SkillDef& s : q_options())
        if (s.name == name) return &s;
    for (const SkillDef& s : specials())
        if (s.name == name) return &s;
    return nullptr;
}
}  // namespace

Element awaken_element_for(const ChampionDef& c, std::int64_t dmg) {
    if (c.awaken_element != Element::None) return c.awaken_element;
    static constexpr Element kByRest[4] = {Element::Air, Element::Water, Element::Earth, Element::Fire};
    return kByRest[std::size_t((dmg % 4 + 4) % 4)];
}

const SkillDef* awakened_skill(const ChampionDef& c, Element e, int slot) {
    if (slot < 1 || slot > 4 || e == Element::None) return nullptr;
    const std::string_view own = c.awaken_skills[std::size_t(slot - 1)];
    if (!own.empty())
        if (const SkillDef* s = skill_by_name(own)) return s;
    const std::string_view name = kAwakenSets[std::size_t(e)][std::size_t(slot - 1)];
    for (const SkillDef& s : data::kAwakenSkills)  // [U-769] (they were found among the champions first: still before any champion's)
        if (s.name == name) return &s;
    return skill_by_name(name);
}

}  // namespace em
