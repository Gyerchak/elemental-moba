// [U-210][U-277] Own champions from `.champ` text. Shared by the client (files on disk) and the server
// (which sends its files to every player who joins). See client/custom_champions.hpp for the file format.
#include "game/champions/custom.hpp"

#include <algorithm>
#include <cctype>
#include <type_traits>
#include <charconv>
#include <optional>
#include <span>
#include "core/numbers.hpp"
#include <cmath>
#include <deque>
#include <filesystem>
#include <format>
#include <fstream>
#include <sstream>

#include "game/content.hpp"
#include "game/loadout/aspects.hpp"  // [U-680] [fin-aspects]
#include "game/champions/talents.hpp"  // [U-732]
#include "game/world.hpp"  // [avl-b3] [U-719] (kMobNameList: the summon looks)

namespace em {

namespace {
std::deque<std::string> g_strings;  // keeps names alive (ChampionDef stores string_view)
std::deque<BodyDef> g_bodies;       // [U-510] own hitboxes (ChampionDef stores a pointer)
std::deque<std::string> g_late_allies;  // [avl-b5] [U-719] the names of `ally <name>` rows that are found in the match (late_ally_name)

std::string trim(std::string s) {
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.pop_back();
    std::size_t i = 0;
    while (i < s.size() && (s[i] == ' ' || s[i] == '\t')) ++i;
    return s.substr(i);
}

// [U-415] full own champions: any skill field by name. Enum values by their names (the order of the enums).
constexpr const auto& kKinds = kSkillKindNames;  // ([U-640] shared with the combined abilities' text)
constexpr std::string_view kGeos[] = {"Auto", "Circle", "Ring", "Line", "Rect", "Cone", "Arc", "Square", "Triangle", "Ellipse", "Diamond", "Hexagon", "Star", "Custom"};  // [U-462][U-510]
constexpr std::string_view kZones[] = {"Auto", "Centre", "Edge", "Tip", "Band"};               // [U-461][U-510]
constexpr std::string_view kSubs[] = {"Water", "Ice", "Wood", "Blood", "Mud", "Steam", "Air", "Earth", "Lava", "Metal", "EarthArmor",
                                      "MetalArmor", "Fire", "BlueFire", "Lightning", "Combustion", "Physical"};
constexpr std::string_view kStatuses[] = {"Stun", "Root", "Slow", "Silence", "Mute", "Airborne", "Frozen", "Blind", "Burn", "Shield",
                                          "Haste", "Flying", "Bloodbound", "Channel", "Swimming", "WaterRide", "Redirect", "Wet", "Grievous", "Fear", "Disarm", "Subdue", "Hex", "Break", "DebuffImmune", "Polymorph", "Invisible", "Sleep", "Drowsy", "Charm", "Taunt", "Terrify",
                                          "RegenCut", "ShieldBreak", "Mark", "SpellShield", "DamageReduction", "Invulnerable", "Undying", "Frenzy", "Unsensed", "Revealed", "Guard", "Reflect", "Nearsight", "Stasis",
                                          "Cooling", "Freezing", "FreezingDamage", "PlantRoot", "IceRoot", "EarthRoot", "MetalRoot", "Bleed", "Ethereal", "Leash", "None"};  // ([fin-bending] [U-59][U-614]; [sec-dota] Ethereal, Leash)
static_assert(std::size(kStatuses) == std::size_t(StatusKind::Count) + 1);  // every status by name, then "None"
// [U-474] "ChiBlock" = the chi block status (its wire / enum name is Mute)
int status_index(std::string_view v);
constexpr std::string_view kPassives[] = {"None", "InnerFlame", "Static", "Rooted", "MetalSkin", "Molten", "Tide", "Frostbite", "LightFeet", "MistForm",
                                          "ChiFlow", "SeismicSense", "HeatSense", "FireInHand", "Lantern", "WindSense", "ElementalCycle", "KeenHearing"};
constexpr std::string_view kElements[] = {"Water", "Earth", "Fire", "Air", "None"};
constexpr std::string_view kResources[] = {"Water", "Fuel", "None", "Ammo", "Energy", "Rage", "Mana"};
constexpr std::string_view kRoles[] = {"Mage", "Marksman", "Fighter", "Tank", "Assassin", "Support"};
constexpr std::string_view kShapes[] = {"Single", "Splash", "Line", "Chain"};
constexpr std::string_view kUnitCats[] = {"Champion", "Minion", "SiegeMinion", "SuperMinion", "Monster", "EpicMonster", "Turret", "Inhibitor", "Shrine"};  // UnitCategory
constexpr std::string_view kKeyLetters = "PQWERTYFG";  // Slot numbers (P 0, Q 1 … G 8)
template <std::size_t N>
int enum_of(const std::string_view (&names)[N], std::string_view v) {
    for (std::size_t i = 0; i < N; ++i)
        if (names[i] == v) return int(i);
    return -1;
}
int status_index(std::string_view v) {  // [U-474] ChiBlock = Mute; [U-606] Panic = Terrify
    return v == "ChiBlock" ? int(StatusKind::Mute) : v == "Panic" ? int(StatusKind::Terrify) : enum_of(kStatuses, v);
}
std::string_view keep(const std::string& s) {  // string_view fields need a stable copy
    auto it = std::ranges::find(g_strings, s);
    if (it == g_strings.end()) g_strings.push_back(s.substr(0, 400)), it = std::prev(g_strings.end());
    return *it;
}
// [U-415] names: letters, digits, space, ' _ - only (used in file names / settings lines), 1 … 24 characters
bool good_name(std::string_view n) {
    return !n.empty() && n.size() <= 24 && std::ranges::all_of(n, [](char c) {
        return std::isalnum(static_cast<unsigned char>(c)) || c == ' ' || c == '\'' || c == '_' || c == '-';
    });
}

// [U-602] one condition row as the .champ writes it: "[not] <condition> [value] : <effect> [amount]"
std::string parse_cond(std::string_view text, SkillDef::Cond& c) {
    const auto colon = text.find(':');
    if (colon == std::string_view::npos) return "write [not] <condition> [value] : <effect> [amount]";
    std::istringstream left{std::string(text.substr(0, colon))}, right{std::string(text.substr(colon + 1))};
    std::string word;
    c = {};
    if (!(left >> word)) return "no condition before ':'";
    if (word == "not") {
        c.negate = true;
        if (!(left >> word)) return "no condition after 'not'";
    }
    const int what = enum_of(kCondNames, word);
    if (what <= 0) return std::format("unknown condition '{}'", word);
    c.what = std::uint8_t(what);
    std::string val;
    std::getline(left, val);
    val = trim(val);
    auto number = [](const std::string& t, std::int32_t& out) {
        if (t.empty()) return true;
        const auto [p, ec] = std::from_chars(t.data(), t.data() + t.size(), out);
        return ec == std::errc{} && p == t.data() + t.size();
    };
    auto named = [&](int e, const char* list) -> std::string {
        if (e < 0) return std::format("'{}' is not one of: {}", val, list);
        c.value = e;
        return {};
    };
    switch (CondIf(what)) {
        case CondIf::Status: {
            const int e = status_index(val);
            if (val == "None") return "status None";
            if (std::string r = named(e, "a status name (Stun, Slow, Mark …)"); !r.empty()) return r;
            break;
        }
        case CondIf::HitBy:
            if (val.empty() || val == "any") c.value = 0;
            else if (val == "auto") c.value = 9;
            else if (const auto k = kKeyLetters.find(char(std::toupper(static_cast<unsigned char>(val[0])))); val.size() == 1 && k != std::string_view::npos && k > 0)
                c.value = std::int32_t(k);
            else return "hit_by needs a key (Q W E R T Y F G), auto or any";
            break;
        case CondIf::Element: case CondIf::AllyElement:
            if (std::string r = named(enum_of(kElements, val), "Water Earth Fire Air None"); !r.empty()) return r;
            break;
        case CondIf::Role: case CondIf::AllyRole:
            if (std::string r = named(enum_of(kRoles, val), "Mage Marksman Fighter Tank Assassin Support"); !r.empty()) return r;
            break;
        case CondIf::Group:
            if (std::string r = named(enum_of(kChampGroupNames, val), "Monk Noble Soldier Spirit Pirate Bandit Sage Hunter Healer Warrior Rebel Scholar Beast Machine Avatar Dark"); !r.empty())
                return r;
            break;
        case CondIf::Sky:
            if (std::string r = named(enum_of(kSkyNames, val), "day night full_moon new_moon eclipse comet alignment"); !r.empty()) return r;
            break;
        case CondIf::UnitIs: case CondIf::AllyUnit: {  // ([U-614] ally_unit: empty = champions)
            std::istringstream ws(val);
            while (ws >> word) {
                const int e = enum_of(kUnitCats, word);
                if (e < 0) return std::format("unknown unit kind '{}' (Champion Minion SiegeMinion SuperMinion Monster EpicMonster Turret Inhibitor Shrine)", word);
                c.value |= 1 << e;
            }
            break;
        }
        case CondIf::Ally: {
            const auto it = std::ranges::find_if(champions(), [&](const ChampionDef& cd) { return cd.name == val; });
            if (it != champions().end() && it - champions().begin() < builtin_champion_count()) {
                c.value = std::int32_t(it - champions().begin());
                break;
            }
            // [avl-b5] [U-719] an own or a pack's champion (a twin in another file of the pack, read later or not at all): kept by its
            // name, found among the match's champions (its index would change with the roster)
            if (!good_name(val)) return std::format("ally: '{}' is not a champion name", val);
            auto at = std::ranges::find(g_late_allies, val);
            if (at == g_late_allies.end()) g_late_allies.push_back(val), at = std::prev(g_late_allies.end());
            c.value = -1 - std::int32_t(at - g_late_allies.begin());
            break;
        }
        case CondIf::Facing: case CondIf::Ranged: case CondIf::InField: case CondIf::Alone: case CondIf::MySummon:  // ([fin-kits] my_summon)
        case CondIf::MyForm:                                                                                         // ([avl-b5] my_form)
            if (!val.empty()) return std::format("{} takes no value", word);
            break;
        case CondIf::Fighting:  // [avl-b6] [U-719] fighting [ms] (none: 5 s)
            if (!val.empty() && !number(val, c.value)) return std::format("'{}' is not a number", val);
            break;
        case CondIf::NotBeen: case CondIf::MeNotBeen: {  // [U-740] not_been <event> [ms] (none: 5 s)
            std::istringstream ws(val);
            std::string ev, ms_text;
            ws >> ev >> ms_text;
            const int e = enum_of(kQuietNames, ev);
            if (e < 0) return std::format("{}: '{}' is not one of: combat damaged attacking autoattacking cc casting moving using_item healed "
                                          "hit_by_water hit_by_earth hit_by_fire hit_by_air", word, ev);
            std::int32_t ms = 0;
            if (!number(ms_text, ms) || ms < 0 || ms > 600'000) return std::format("{}: '{}' is not a time in ms (0 … 600 000)", word, ms_text);
            if (ws >> ms_text) return std::format("{}: write <event> [ms]", word);
            c.value = quiet_value(Quiet(e), ms);
            break;
        }
        default:
            if (!number(val, c.value)) return std::format("'{}' is not a number", val);
            break;
    }
    if (!(right >> word)) return "no effect after ':'";
    const int then = enum_of(kCondDoNames, word);
    if (then <= 0) return std::format("unknown effect '{}'", word);
    c.then = std::uint8_t(then);
    std::string amt;
    std::getline(right, amt);
    amt = trim(amt);
    switch (CondDo(then)) {
        case CondDo::Cc: {
            std::istringstream ws(amt);
            std::string st;
            std::int32_t strength = 0;
            ws >> st >> strength;
            const int e = status_index(st);
            if (e < 0) return std::format("cc: unknown status '{}'", st);
            c.amount = (st == "None" ? int(StatusKind::Count) : e) | std::clamp(strength, 0, 100'000) << 8;
            break;
        }
        case CondDo::Kind: {
            const int e = enum_of(kKinds, amt);
            if (e <= 0) return std::format("kind: unknown skill kind '{}'", amt);
            c.amount = e;
            break;
        }
        case CondDo::Skill: {
            const auto k = amt.size() == 1 ? kKeyLetters.find(char(std::toupper(static_cast<unsigned char>(amt[0])))) : std::string_view::npos;
            if (k == std::string_view::npos || k == 0) return "skill needs a key (Q W E R T Y F G)";
            c.amount = std::int32_t(k);
            break;
        }
        case CondDo::CdReset: case CondDo::DashTo: case CondDo::Recast: case CondDo::Refuse:
            if (!amt.empty()) return std::format("{} takes no amount", word);
            break;
        default:
            if (!number(amt, c.amount) || amt.empty()) return std::format("{} needs a number", word);
            c.amount = std::clamp(c.amount, -1'000, 10'000);
            break;
    }
    return {};
}

// [U-607] the scaling as the .champ writes it: "<by> <% per step> [max %]"
std::string parse_scale(std::string_view text, SkillDef& sk) {
    std::istringstream ws{std::string(text)};
    std::string by, per;
    std::int32_t mx = 100;
    if (!(ws >> by)) return "write <moon|sun|hits|level|marks|missing_hp|my_missing_hp|waited|pickups> <% per step> [max %]";
    const int e = enum_of(kScaleNames, by);
    if (e < 0) return std::format("unknown scaling '{}'", by);
    sk.scale_by = std::uint8_t(e);
    if (e == 0) return {};
    const std::optional<NumExpr> x = ws >> per ? parse_num_expr(per) : std::nullopt;
    if (!x) return "the % per step is missing";
    sk.scale_pm = std::int16_t(std::clamp<long long>(std::llround(x->v * 10), -1'000, 10'000));
    if (ws >> mx) sk.scale_max = std::int16_t(std::clamp(mx, 0, 1'000));
    return {};
}

// [U-462] STANDARD SKILLS for building champions: `w = @circle_blast`, then change only the numbers (w.dmg = …).
// Every one is just values of the core mechanics (SkillKind = what it does, Geo = its shape, SweetZone …).
const std::vector<SkillDef>& skill_templates() {
    static const std::vector<SkillDef> t = [] {
        std::vector<SkillDef> v;
        auto add = [&](std::string_view name, std::string_view desc, auto&& set) {
            SkillDef s;
            s.name = name, s.desc = desc, s.sub = SubElement::Physical, s.dmg = 80, s.dmg_rank = 40, s.ad = 60, s.cast_ms = 250,
            s.cd_ms = 8'000, s.cost = 30;
            set(s);
            // [U-592] a template that scales only with elemental power also scales with ability power: else a non-mage
            // champion could not use it at all (the kit rule: a non-mage's damaging skill scales with attack or ability power)
            if ((s.dmg || s.dmg_rank || s.ep) && !s.ad && !s.bonus_ad && !s.ap) s.ap = std::int16_t(std::max<int>(s.ep, 30));
            v.push_back(s);
        };
        add("@bolt", "A projectile that stops on the first enemy; the end of its flight hits harder",
            [](SkillDef& s) { s.kind = SkillKind::Bolt, s.range = 1'000, s.width = 70, s.speed = 1'600, s.sweet_pct = 25; });
        add("@line", "An instant straight cut from you", [](SkillDef& s) { s.kind = SkillKind::Cone, s.geo = Geo::Line, s.range = 600, s.width = 120, s.melee = true; });
        add("@cone", "An instant fan in front of you; the tip hits harder",
            [](SkillDef& s) { s.kind = SkillKind::Cone, s.range = 450, s.width = 350, s.sweet_pct = 30; });
        add("@arc", "A fan that misses what is right next to you",
            [](SkillDef& s) { s.kind = SkillKind::Cone, s.geo = Geo::Arc, s.range = 500, s.width = 400, s.inner = 150; });
        add("@circle_blast", "A delayed blast at a point; the centre hits harder",
            [](SkillDef& s) { s.kind = SkillKind::Burst, s.range = 800, s.radius = 200, s.delay_ms = 600, s.sweet_pct = 30; });
        add("@ring_blast", "A delayed ring: the middle is safe, the outer edge hits harder", [](SkillDef& s) {
            s.kind = SkillKind::Burst, s.geo = Geo::Ring, s.range = 800, s.radius = 320, s.inner = 160, s.delay_ms = 700, s.sweet_pct = 30,
            s.sweet_zone = SweetZone::Edge;
        });
        add("@rect_slam", "A long slam at a point, along your aim", [](SkillDef& s) {
            s.kind = SkillKind::Burst, s.geo = Geo::Rect, s.range = 400, s.radius = 260, s.width = 120, s.delay_ms = 300;
        });
        add("@field", "A zone that hurts every half second",
            [](SkillDef& s) { s.kind = SkillKind::Field, s.range = 800, s.radius = 230, s.dmg = 20, s.dmg_rank = 10, s.dur_ms = 3'000, s.tick_ms = 500; });
        add("@dash", "Rush to a point, hitting on the way", [](SkillDef& s) { s.kind = SkillKind::Dash, s.range = 400, s.width = 100, s.speed = 1'400, s.cast_ms = 0; });
        add("@ghost_dash", "A dash through units and over walls", [](SkillDef& s) {
            s.kind = SkillKind::Dash, s.dmg = 0, s.dmg_rank = 0, s.range = 350, s.width = 100, s.speed = 1'200, s.cast_ms = 0, s.pass_units = true,
            s.through_walls = true, s.free_cast = true;
        });
        add("@blink", "Teleport a short distance", [](SkillDef& s) { s.kind = SkillKind::Blink, s.dmg = 0, s.dmg_rank = 0, s.range = 400, s.cast_ms = 0; });
        add("@chain", "A projectile that chains its target: still close after 1.5 s = pulled back and hit again", [](SkillDef& s) {
            s.kind = SkillKind::Bolt, s.range = 825, s.width = 120, s.speed = 1'800, s.tether_ms = 1'500, s.tether_radius = 400, s.pull = 400;
        });
        add("@shield", "A shield on yourself", [](SkillDef& s) { s.kind = SkillKind::Shield, s.dmg = 100, s.cast_ms = 0, s.dur_ms = 3'000, s.cd_ms = 14'000; });
        add("@heal", "Heal yourself", [](SkillDef& s) { s.kind = SkillKind::Heal, s.dmg = 90, s.ad = 0, s.ep = 40, s.cd_ms = 14'000; });
        add("@haste", "Run faster for a while", [](SkillDef& s) { s.kind = SkillKind::Haste, s.dmg = 0, s.cast_ms = 0, s.dur_ms = 3'000, s.cc_val = 35; });
        add("@transform", "A stronger form: attack, healing, speed, size", [](SkillDef& s) {
            s.kind = SkillKind::Transform, s.dmg = 0, s.dmg_rank = 0, s.cd_ms = 100'000, s.dur_ms = 10'000, s.cc_val = 40, s.size_bonus = 1'500,
            s.buff_attack_pct = 20, s.buff_heal_pct = 30, s.ultimate = true;
        });
        add("@three_strikes", "Three casts in 4 s: a line, a fan, a slam (each its own shape)", [](SkillDef& s) {
            s.kind = SkillKind::Cone, s.range = 600, s.width = 180, s.cast_ms = 500, s.casts = 3, s.recast_ms = 4'000, s.sweet_pct = 50, s.melee = true;
            s.stages[0] = {.kind = SkillKind::Cone, .range = 600, .width = 160, .dmg_pct = 100, .geo = Geo::Line};
            s.stages[1] = {.kind = SkillKind::Cone, .range = 450, .width = 340, .dmg_pct = 125, .geo = Geo::Cone};
            s.stages[2] = {.kind = SkillKind::Burst, .range = 220, .radius = 200, .dmg_pct = 150, .geo = Geo::Circle, .sweet_zone = SweetZone::Centre};
        });
        // [U-510][U-513] more shapes and mud
        add("@square_slam", "A square slam at a point", [](SkillDef& s) { s.kind = SkillKind::Burst, s.geo = Geo::Square, s.range = 700, s.radius = 180, s.delay_ms = 400; });
        add("@triangle_fan", "A straight-edged fan from you, the far side widest", [](SkillDef& s) { s.kind = SkillKind::Cone, s.geo = Geo::Triangle, s.range = 500, s.width = 380; });
        add("@star_field", "A star on the ground that hurts every half second", [](SkillDef& s) {
            s.kind = SkillKind::Field, s.geo = Geo::Star, s.range = 800, s.radius = 260, s.dmg = 20, s.dmg_rank = 10, s.dur_ms = 3'000, s.tick_ms = 500;
        });
        add("@ellipse_blast", "A long oval blast along your aim", [](SkillDef& s) { s.kind = SkillKind::Burst, s.geo = Geo::Ellipse, s.range = 700, s.radius = 280, s.width = 200, s.delay_ms = 500; });
        add("@growing_bolt", "A projectile that grows as it flies", [](SkillDef& s) {
            s.kind = SkillKind::Bolt, s.range = 1'000, s.width = 90, s.speed = 1'300, s.pierce = true, s.nkeys = 2;
            s.keys[0] = {.at = 0, .size = 40, .len = 40};
            s.keys[1] = {.at = 100, .size = 200, .len = 200};
        });
        add("@sweeping_line", "A line from you that turns while it lasts", [](SkillDef& s) {
            s.kind = SkillKind::Cone, s.geo = Geo::Line, s.range = 550, s.width = 90, s.dur_ms = 800, s.nkeys = 2;
            s.keys[0] = {.at = 0, .rot = -60};
            s.keys[1] = {.at = 100, .rot = 60};
        });
        // [U-524] grapples, pins, LoL crowd control
        add("@ice_grapple", "A line of ice: it catches a wall or a unit and pulls you there", [](SkillDef& s) {
            s.kind = SkillKind::Bolt, s.sub = SubElement::Ice, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.range = 800, s.width = 50, s.speed = 2'200, s.cast_ms = 100, s.grapple = 1;
        });
        add("@water_grab", "Arms of water: they catch a unit and pull it to you", [](SkillDef& s) {
            s.kind = SkillKind::Bolt, s.sub = SubElement::Water, s.range = 750, s.width = 90, s.speed = 1'800, s.grapple = 2;
        });
        add("@metal_cable", "A metal cable: it catches a wall or a unit and pulls you there", [](SkillDef& s) {
            s.kind = SkillKind::Bolt, s.sub = SubElement::Metal, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.range = 900, s.width = 40, s.speed = 2'400, s.cast_ms = 100, s.grapple = 1;
        });
        add("@wall_pin", "Throws the target into a wall close by and holds it there (no wall, no pin)", [](SkillDef& s) {
            s.kind = SkillKind::Bolt, s.sub = SubElement::Earth, s.range = 800, s.width = 110, s.speed = 1'500, s.pin_range = 300, s.wall_cc_ms = 1'400, s.cc = StatusKind::Stun;
        });
        add("@sleep_bolt", "Drowsy first, then asleep; a hit wakes it, stronger", [](SkillDef& s) {
            s.kind = SkillKind::Bolt, s.range = 900, s.width = 90, s.speed = 1'300, s.cc = StatusKind::Sleep, s.cc_ms = 1'800, s.cc_val = 25, s.sleep_delay_ms = 1'200, s.arcane = true;
        });
        add("@charm", "The target walks to you", [](SkillDef& s) { s.kind = SkillKind::Bolt, s.range = 850, s.width = 80, s.speed = 1'500, s.cc = StatusKind::Charm, s.cc_ms = 1'400, s.arcane = true; });
        add("@taunt", "The enemies around you walk to you and attack you", [](SkillDef& s) { s.kind = SkillKind::Burst, s.range = 0, s.radius = 280, s.cc = StatusKind::Taunt, s.cc_ms = 1'500; });
        add("@terrify", "Panic: the target runs away in a zig-zag", [](SkillDef& s) { s.kind = SkillKind::Bolt, s.range = 800, s.width = 90, s.speed = 1'400, s.cc = StatusKind::Terrify, s.cc_ms = 1'300, s.arcane = true; });
        add("@pull_in", "A blast that draws the enemies in it to its middle", [](SkillDef& s) {  // [U-600]
            s.kind = SkillKind::Burst, s.range = 700, s.radius = 280, s.delay_ms = 500, s.pull_to = 2, s.pull = 240, s.grapple_speed = 1'400;
        });
        add("@hook", "A projectile that pulls the first enemy it hits toward you", [](SkillDef& s) {  // [U-600]
            s.kind = SkillKind::Bolt, s.range = 900, s.width = 80, s.speed = 1'800, s.pull_to = 1, s.pull = 900, s.grapple_speed = 1'800;
        });
        add("@axe", "Thrown to a point, it stays on the ground; walk over it to get most of the cooldown back", [](SkillDef& s) {  // [U-599]
            s.kind = SkillKind::Bolt, s.range = 900, s.width = 90, s.speed = 1'600, s.pierce = true, s.cd_ms = 9'000, s.drop_ms = 7'000,
            s.drop_refund_ms = 6'000, s.drop_radius = 45;
        });
        add("@stone_drop", "A rock that lands at a point and blocks the way for 4 s", [](SkillDef& s) {  // [U-599]
            s.kind = SkillKind::Bolt, s.sub = SubElement::Earth, s.range = 800, s.width = 90, s.speed = 1'400, s.pierce = true, s.drop_ms = 4'000,
            s.drop_radius = 60, s.drop_solid = true, s.drop_pick = 0;
        });
        add("@mark_and_dash", "Cast 1 marks the enemy it hits; only then cast 2 dashes to the marked enemy for +50 % damage", [](SkillDef& s) {  // [U-622]
            s.kind = SkillKind::Bolt, s.range = 1'100, s.width = 70, s.speed = 1'800, s.casts = 2, s.recast_ms = 3'000, s.mark = 1, s.mark_use = 1,
            s.mark_ms = 3'000, s.mark_dmg_pct = 50;
            s.stages[0] = {.kind = SkillKind::Bolt};
            s.stages[1] = {.kind = SkillKind::Dash, .range = 1'300, .width = 100};
            s.conds[0] = {.what = std::uint8_t(CondIf::Mark), .value = 1, .then = std::uint8_t(CondDo::DashTo)};  // [U-602]
            s.conds[1] = {.what = std::uint8_t(CondIf::Mark), .value = 1, .then = std::uint8_t(CondDo::Recast)};  // only after a hit
        });
        add("@shred", "A strike that lowers the target's defence by 8 % for 4 s, up to 4 times", [](SkillDef& s) {  // [U-614]
            s.kind = SkillKind::Cone, s.geo = Geo::Line, s.range = 350, s.width = 120, s.melee = true;
            s.stat_changes[0] = {.key = StatKey::Defence, .value = -800, .pct = true, .stacks = 4, .ms = 4'000};
        });
        add("@siphon", "Steals 15 attack from the target for 5 s", [](SkillDef& s) {  // [U-614]
            s.kind = SkillKind::Bolt, s.range = 700, s.width = 80, s.speed = 1'700;
            s.stat_changes[0] = {.key = StatKey::Attack, .value = 1'500, .how = 2, .ms = 5'000};
        });
        add("@item_guardian", "Smite-like: + 3 defence for every item you carry", [](SkillDef& s) {  // [fin-sections] [U-614]
            s.kind = SkillKind::Passive, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.item_stat = StatKey::Defence, s.item_stat_value = 300;
        });
        add("@exhaust_bolt", "The target attacks 30 % slower and its cooldowns run 20 % slower for 3 s", [](SkillDef& s) {  // [U-614]
            s.kind = SkillKind::Bolt, s.range = 800, s.width = 80, s.speed = 1'600, s.arcane = true;
            s.stat_changes[0] = {.key = StatKey::AttackSpeed, .value = -3'000, .pct = true, .ms = 3'000};
            s.stat_changes[1] = {.key = StatKey::Haste, .value = -2'000, .ms = 3'000};
        });
        add("@trap", "A hidden trap: the first enemy that steps on it is rooted and hurt (it waits 60 s)", [](SkillDef& s) {  // [U-614]
            s.kind = SkillKind::Burst, s.range = 500, s.radius = 90, s.delay_ms = 0, s.cc = StatusKind::Root, s.cc_ms = 1'500, s.trap_ms = 60'000,
            s.trap_hidden = true, s.cd_ms = 12'000;
        });
        add("@shelter", "A mist on the ground: your team inside cannot be hit from outside for 4 s", [](SkillDef& s) {  // [U-614]
            s.kind = SkillKind::Field, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.range = 0, s.radius = 380, s.dur_ms = 4'000, s.zone = 1, s.cd_ms = 22'000;
        });
        add("@grove", "Grows brush where you aim for 12 s", [](SkillDef& s) {  // [U-614]
            s.kind = SkillKind::Burst, s.sub = SubElement::Wood, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.range = 700, s.radius = 200, s.delay_ms = 250, s.bush_ms = 12'000;
        });
        add("@fear", "The enemies around you run straight away from you", [](SkillDef& s) {  // [U-606]
            s.kind = SkillKind::Burst, s.range = 0, s.radius = 300, s.cc = StatusKind::Fear, s.cc_ms = 1'200, s.cc_val = 20, s.arcane = true;
        });
        // [U-602][U-603][U-607] conditions, marked ground, chains and interactions
        using If = CondIf;
        using Do = CondDo;
        auto row = [](If w, std::int32_t value, Do then, std::int32_t amount = 0, bool negate = false) {
            return SkillDef::Cond{std::uint8_t(w), value, std::uint8_t(then), amount, negate};
        };
        add("@worked_ground", "Five stones in a fan; the ground under you is worked for 8 s: there only one stone, half as strong", [&](SkillDef& s) {
            s.kind = SkillKind::Bolt, s.sub = SubElement::Earth, s.range = 900, s.width = 60, s.speed = 1'500, s.dmg = 45, s.dmg_rank = 20, s.ad = 30;
            s.ground_mark = 1, s.ground_ms = 8'000, s.ground_radius = 320;
            s.conds[0] = row(If::MeOnGround, 1, Do::Copies, 4, true), s.conds[1] = row(If::MeOnGround, 1, Do::Damage, -50);
        });
        add("@flag", "Plants a flag where you aim (8 s); your flag skills react to it", [&](SkillDef& s) {
            s.kind = SkillKind::Burst, s.range = 750, s.radius = 90, s.dmg = 40, s.dmg_rank = 20, s.delay_ms = 150;
            s.ground_mark = 7, s.ground_ms = 8'000, s.ground_radius = 90;
        });
        add("@flag_dash", "A spear thrust; aimed over your flag it becomes a dash to the flag that knocks up everyone on the way", [&](SkillDef& s) {
            s.kind = SkillKind::Bolt, s.range = 850, s.width = 90, s.speed = 1'900, s.pierce = true, s.cc_ms = 750, s.pass_units = true;
            s.conds[0] = row(If::OverGround, 7, Do::Kind, int(SkillKind::Dash)), s.conds[1] = row(If::OverGround, 7, Do::DashTo);
            s.conds[2] = row(If::OverGround, 7, Do::Cc, int(StatusKind::Airborne));
        });
        add("@gate", "Opens a gate on the ground for 6 s: your projectiles that fly through it speed up and grow", [&](SkillDef& s) {
            s.kind = SkillKind::Burst, s.range = 500, s.radius = 140, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.delay_ms = 0, s.cd_ms = 14'000;
            s.ground_mark = 8, s.ground_ms = 6'000, s.ground_radius = 140;
        });
        add("@gate_bolt", "A bolt; through your gate it flies 60 % faster, 50 % bigger, +40 % damage", [&](SkillDef& s) {
            s.kind = SkillKind::Bolt, s.range = 1'000, s.width = 70, s.speed = 1'300;
            s.conds[0] = row(If::OverGround, 8, Do::Speed, 60), s.conds[1] = row(If::OverGround, 8, Do::Size, 50), s.conds[2] = row(If::OverGround, 8, Do::Damage, 40);
        });
        add("@execute", "+100 % damage to a target under 30 % health", [&](SkillDef& s) {
            s.kind = SkillKind::Bolt, s.range = 800, s.width = 80, s.speed = 1'800;
            s.conds[0] = row(If::HpBelow, 30, Do::Damage, 100);
        });
        add("@petrify", "A wide gaze: those facing you are stunned, the others slowed", [&](SkillDef& s) {
            s.kind = SkillKind::Cone, s.range = 600, s.width = 600, s.cc_ms = 1'500, s.arcane = true, s.cd_ms = 60'000, s.ultimate = true;
            s.conds[0] = row(If::Facing, 0, Do::Cc, int(StatusKind::Stun)), s.conds[1] = row(If::Facing, 0, Do::Cc, int(StatusKind::Slow) | 40 << 8, true);
        });
        add("@isolation", "A strike: +60 % damage to a target with no unit of its team close by", [&](SkillDef& s) {
            s.kind = SkillKind::Cone, s.geo = Geo::Line, s.range = 325, s.width = 120, s.melee = true;
            s.conds[0] = row(If::Isolated, 400, Do::Damage, 60);
        });
        add("@third_hit", "A strike: +60 % damage when the target took 2 of your hits in the last 4 s", [&](SkillDef& s) {
            s.kind = SkillKind::Cone, s.geo = Geo::Line, s.range = 300, s.width = 120, s.melee = true;
            s.conds[0] = row(If::Hits, 2, Do::Damage, 60);
        });
        add("@moon_wave", "A wave: +3 % damage per 10 % of the moon (at most +30 %), +20 % at night", [&](SkillDef& s) {
            s.kind = SkillKind::Wave, s.sub = SubElement::Water, s.range = 900, s.width = 260, s.speed = 1'100, s.ep = 60, s.ad = 0;
            s.scale_by = std::uint8_t(ScaleBy::Moon), s.scale_pm = 30, s.scale_max = 30;
            s.conds[0] = row(If::Sky, int(SkyIs::Night), Do::Damage, 20);
        });
        add("@invulnerable", "Takes no damage at all for 2.5 s (it can still be crowd-controlled)", [](SkillDef& s) {  // [U-614] coreB
            s.kind = SkillKind::Shield, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cast_ms = 0, s.cd_ms = 90'000, s.dur_ms = 2'500, s.ultimate = true,
            s.self_cc = StatusKind::Invulnerable, s.self_cc_ms = 2'500;
        });
        add("@undying", "For 5 s your health cannot drop below 1", [](SkillDef& s) {  // [U-614] coreB
            s.kind = SkillKind::Shield, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cast_ms = 0, s.cd_ms = 110'000, s.dur_ms = 5'000, s.ultimate = true,
            s.self_cc = StatusKind::Undying, s.self_cc_ms = 5'000;
        });
        add("@frenzy", "4 s of frenzy: +50 % attack speed, you attack the closest enemy (champions first) and nothing else", [](SkillDef& s) {  // [U-614] coreB
            s.kind = SkillKind::Haste, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cast_ms = 0, s.cd_ms = 14'000, s.dur_ms = 4'000, s.cc_val = 15,
            s.self_cc = StatusKind::Frenzy, s.self_cc_ms = 4'000, s.self_cc_val = 1;
            s.stat_changes[0].key = StatKey::AttackSpeed, s.stat_changes[0].value = 5'000, s.stat_changes[0].pct = true, s.stat_changes[0].how = 1, s.stat_changes[0].ms = 4'000;
        });
        add("@invisible", "Invisible and silent for 3 s (attacking or casting ends the invisibility)", [](SkillDef& s) {  // [U-614] coreB
            s.kind = SkillKind::Haste, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cast_ms = 0, s.cd_ms = 20'000, s.dur_ms = 3'000, s.cc_val = 10,
            s.self_cc = StatusKind::Invisible, s.self_cc_ms = 3'000;
            s.stat_changes[0].key = StatKey::Quiet, s.stat_changes[0].value = 10'000, s.stat_changes[0].how = 1, s.stat_changes[0].ms = 3'000;
        });
        add("@detect", "You see invisible enemies within 900 for 6 s", [](SkillDef& s) {  // [U-614] coreB
            s.kind = SkillKind::Haste, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cast_ms = 0, s.cd_ms = 30'000, s.dur_ms = 1, s.true_sight = 900, s.true_sight_ms = 6'000;
        });
        add("@death_mark", "Marks the target: 3 s later 40 % of all your damage to it in that time hits it again", [](SkillDef& s) {  // [U-614] coreB
            s.kind = SkillKind::Bolt, s.range = 700, s.width = 90, s.speed = 2'200, s.ultimate = true, s.cd_ms = 80'000, s.echo_pct = 40, s.echo_ms = 3'000;
        });
        add("@guard", "1.5 s: you block all damage from the front (120°) and stand still", [](SkillDef& s) {  // [U-614] coreB
            s.kind = SkillKind::Shield, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cast_ms = 0, s.cd_ms = 14'000, s.dur_ms = 1'500, s.range = 300,
            s.self_cc = StatusKind::Guard, s.self_cc_ms = 1'500, s.self_cc_val = 120, s.self_root_ms = 1'500;
        });
        add("@reflect", "1 s: enemy projectiles that reach you fly back at their owner", [](SkillDef& s) {  // [U-614] coreB
            s.kind = SkillKind::Shield, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cast_ms = 0, s.cd_ms = 20'000, s.dur_ms = 1'000,
            s.self_cc = StatusKind::Reflect, s.self_cc_ms = 1'000;
        });
        add("@nearsight", "The target sees 70 % less far for 2 s", [](SkillDef& s) {  // [U-614] coreB
            s.kind = SkillKind::Bolt, s.range = 900, s.width = 80, s.speed = 1'600, s.cc = StatusKind::Nearsight, s.cc_ms = 2'000, s.cc_val = 70;
        });
        add("@path_wall", "Cast 1: run faster; cast 2 within 4 s: a stone wall rises along the way you ran", [](SkillDef& s) {  // [U-614]
            s.kind = SkillKind::Haste, s.sub = SubElement::Earth, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cast_ms = 0, s.dur_ms = 4'000, s.cc_val = 25,
            s.casts = 2, s.recast_ms = 4'000, s.cd_ms = 16'000, s.width = 800, s.path_use = 1, s.path_ms = 4'000;
            s.stages[0] = {.kind = SkillKind::Haste};
            s.stages[1] = {.kind = SkillKind::Wall};
        });
        add("@rewind", "You go back to where you were 4 s ago and hit everything around you there", [](SkillDef& s) {  // [U-614]
            s.kind = SkillKind::Burst, s.range = 0, s.radius = 300, s.cast_ms = 0, s.cd_ms = 90'000, s.dmg = 150, s.dmg_rank = 100, s.path_use = 2,
            s.path_ms = 4'000, s.ultimate = true, s.arcane = true;
        });
        add("@poison_trail", "For 6 s you leave a trail of poison behind you; each piece stays 3 s", [](SkillDef& s) {  // [U-614]
            s.kind = SkillKind::Field, s.sub = SubElement::Physical, s.range = 0, s.radius = 70, s.dmg = 12, s.dmg_rank = 6, s.ad = 0, s.ep = 10,
            s.dur_ms = 6'000, s.tick_ms = 500, s.trail_ms = 3'000, s.cast_ms = 0, s.cd_ms = 12'000, s.arcane = true, s.vis.colour = 0x7ac040;
        });
        add("@flip", "Grabs the enemy in front of you and throws it over you: it lands 350 behind you", [](SkillDef& s) {  // [U-614]
            s.kind = SkillKind::Cone, s.geo = Geo::Line, s.range = 200, s.width = 140, s.melee = true, s.cd_ms = 10'000, s.pull_to = 3, s.pull = 350,
            s.grapple_speed = 1'300, s.dmg = 50, s.dmg_rank = 30;
        });
        add("@sticky_ground", "A sticky field for 4 s: enemies inside cannot dash, blink or fly, and are slowed", [](SkillDef& s) {  // [U-614]
            s.kind = SkillKind::Field, s.sub = SubElement::Mud, s.range = 750, s.radius = 260, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.dur_ms = 4'000,
            s.tick_ms = 250, s.cc = StatusKind::Slow, s.cc_ms = 500, s.cc_val = 30, s.cd_ms = 16'000, s.no_dash = kMoveDash | kMoveBlink | kMoveFlight | kMoveGrapple;
        });
        add("@spinning_axe", "Hold a spinning axe for 6 s (2 at most): autoattacks +45 %, each throws it up; catch it where it lands to hold it again", [](SkillDef& s) {  // [U-614]
            s.kind = SkillKind::Haste, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cast_ms = 0, s.dur_ms = 0, s.cc_val = 0, s.cd_ms = 12'000, s.empower_hits = 1, s.empower_ms = 6'000,
            s.empower_pct = 45, s.empower_max = 2, s.drop_ms = 1'500, s.drop_fly_ms = 1'100, s.drop_ahead = 140, s.drop_radius = 55, s.drop_buff = StatusKind::Haste,
            s.drop_buff_ms = 1'000, s.drop_buff_val = 15;
        });
        add("@barrel_blast", "A blast at a point that throws everyone in it outward, away from its middle", [](SkillDef& s) {  // [U-614]
            s.kind = SkillKind::Burst, s.range = 1'000, s.radius = 300, s.delay_ms = 300, s.knock = 380, s.knock_from = 1, s.cd_ms = 80'000, s.dmg = 200,
            s.dmg_rank = 100, s.ultimate = true;
        });
        add("@grab_and_carry", "Grabs the enemy in front of you and carries it along beside you for 1.5 s", [](SkillDef& s) {  // [U-614]
            s.kind = SkillKind::Cone, s.geo = Geo::Line, s.range = 260, s.width = 150, s.melee = true, s.cd_ms = 90'000, s.dmg = 120, s.dmg_rank = 80,
            s.carry_ms = 1'500, s.ultimate = true;
        });
        add("@dragon_kick", "Kicks the enemy far away; enemies it flies through are hit and knocked up (its body flies on if it dies)", [](SkillDef& s) {  // [U-614]
            s.kind = SkillKind::Cone, s.geo = Geo::Line, s.range = 220, s.width = 140, s.melee = true, s.cd_ms = 85'000, s.dmg = 175, s.dmg_rank = 125,
            s.kick = 700, s.grapple_speed = 1'400, s.kick_pct = 100, s.kick_up_ms = 1'000, s.kick_bodies = 1, s.ultimate = true;
        });
        add("@wall_slam", "A bolt that pushes the enemy back 420; if a wall stops it, it is stunned 1.5 s and takes half the hit again", [](SkillDef& s) {  // [U-614]
            s.kind = SkillKind::Bolt, s.range = 650, s.width = 80, s.speed = 2'000, s.knock = 420, s.wall_cc = StatusKind::Stun, s.wall_cc_ms = 1'500,
            s.wall_dmg_pct = 50, s.cd_ms = 14'000;
        });
        add("@sides_hammer", "A hammer blow toward the nearest map side (4 directions): enemies hit are knocked 900 that way", [](SkillDef& s) {  // [U-614]
            s.kind = SkillKind::Cone, s.geo = Geo::Line, s.range = 350, s.width = 180, s.melee = true, s.cast_ms = 400, s.cd_ms = 100'000, s.dmg = 180,
            s.dmg_rank = 100, s.knock = 900, s.base_dirs = 4, s.ultimate = true;
        });
        add("@shield_wall", "Hold up a stone shield in front of you for 4 s: it stops enemy projectiles and autoattacks (you walk with it)", [](SkillDef& s) {  // [U-614]
            s.kind = SkillKind::Shield, s.sub = SubElement::Earth, s.dmg = 60, s.dmg_rank = 30, s.ad = 0, s.cast_ms = 0, s.dur_ms = 4'000, s.width = 220,
            s.cd_ms = 16'000, s.barrier = 1, s.barrier_blocks = 1 | 2;
        });
        add("@wind_barrier", "Wind Barrier: a wall of wind across your aim for 4 s; enemy projectiles and autoattacks die in it, everyone walks through", [](SkillDef& s) {  // [U-614]
            s.kind = SkillKind::Wall, s.sub = SubElement::Air, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.range = 400, s.width = 600, s.dur_ms = 4'000,
            s.cd_ms = 24'000, s.barrier = 2, s.barrier_blocks = 1 | 2, s.self_root_ms = 0;
        });
        add("@phase_walk", "For 3 s you walk through walls and trees, a little faster", [](SkillDef& s) {  // [U-614]
            s.kind = SkillKind::Haste, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cast_ms = 0, s.dur_ms = 3'000, s.cc_val = 15, s.cd_ms = 20'000, s.phase_ms = 3'000;
        });
        add("@wall_breaker", "A slam that hits walls four times as hard and breaks every wall piece it covers", [](SkillDef& s) {  // [U-614]
            s.kind = SkillKind::Burst, s.sub = SubElement::Earth, s.range = 600, s.radius = 160, s.delay_ms = 300, s.wall_hit_pct = 400, s.cd_ms = 10'000;
        });
        add("@spirit_wolves", "Calls two spirit wolves beside you for 12 s: they follow you and bite what you attack", [](SkillDef& s) {  // [U-614]
            s.kind = SkillKind::Haste, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cast_ms = 250, s.dur_ms = 0, s.cc_val = 0, s.cd_ms = 30'000, s.summon = 2,
            s.summon_ms = 12'000, s.summon_look = 1, s.summon_pct = 30, s.arcane = true;
        });
        add("@decoy", "You vanish for 1 s and leave a copy of yourself that fights for 6 s (enemies see a champion)", [](SkillDef& s) {  // [U-614]
            s.kind = SkillKind::Haste, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cast_ms = 0, s.dur_ms = 1'000, s.cc_val = 20, s.cd_ms = 20'000, s.summon = 1,
            s.summon_ms = 6'000, s.clone = true, s.summon_pct = 50, s.self_cc = StatusKind::Invisible, s.self_cc_ms = 1'000, s.arcane = true;
        });
        add("@ball_throw", "Your ball flies from where it is to the point and stays there, hitting on the way (the first cast makes it)", [](SkillDef& s) {  // [U-614]
            s.kind = SkillKind::Bolt, s.range = 820, s.width = 100, s.speed = 1'400, s.pierce = true, s.cd_ms = 4'000, s.ball = 1 | 2, s.arcane = true;
        });
        add("@ball_shock", "A blast around your ball", [](SkillDef& s) {  // [U-614]
            s.kind = SkillKind::Burst, s.range = 0, s.radius = 230, s.delay_ms = 100, s.cd_ms = 7'000, s.ball = 2, s.cc = StatusKind::Slow, s.cc_ms = 1'500,
            s.cc_val = 30, s.arcane = true;
        });
        add("@ball_guard", "Sends your ball to the ally nearest the point: it follows them, and they get a shield", [](SkillDef& s) {  // [U-614]
            s.kind = SkillKind::Shield, s.ally = true, s.range = 1'100, s.dmg = 80, s.dmg_rank = 40, s.ad = 0, s.dur_ms = 3'000, s.cast_ms = 0, s.speed = 1'800,
            s.cd_ms = 9'000, s.ball = 4, s.arcane = true;
        });
        add("@vanish", "You vanish for 1.5 s (nobody can hit or see you); you come out where you click (or recast), up to 450 away", [](SkillDef& s) {  // [U-614]
            s.kind = SkillKind::Haste, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cast_ms = 0, s.dur_ms = 0, s.cc_val = 0, s.cd_ms = 18'000, s.vanish_ms = 1'500,
            s.vanish_range = 450;
        });
        add("@possess", "You go into the enemy nearest the point for up to 2.5 s and burst out of it (recast or move click: where), hitting it", [](SkillDef& s) {  // [U-614]
            s.kind = SkillKind::Haste, s.range = 550, s.dmg = 150, s.dmg_rank = 100, s.cast_ms = 0, s.dur_ms = 0, s.cc_val = 0, s.cd_ms = 80'000,
            s.vanish_ms = 2'500, s.vanish_range = 400, s.enter = 1, s.ultimate = true, s.arcane = true;
        });
        add("@rebirth", "Passive: when you die you come back where you fell after 3 s with 40 % HP (once every 4 minutes)", [](SkillDef& s) {  // [U-614]
            s.kind = SkillKind::Passive, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cd_ms = 240'000, s.revive = 2, s.revive_ms = 3'000, s.revive_hp_pct = 40;
        });
        add("@element_grab", "Take the element of the ground where you aim (water, ice, rock, lava, fire, a tree, mud, metal) and throw it: it has that element's effect; you keep it 8 s", [](SkillDef& s) {  // [U-614]
            s.kind = SkillKind::Bolt, s.range = 750, s.width = 90, s.speed = 1'500, s.cd_ms = 7'000, s.ground_elem = true, s.ground_elem_ms = 8'000, s.needs_range = 200;
        });
        add("@through_walls_shot", "A long shot whose range goes through walls, rocks and trees", [](SkillDef& s) {  // [U-614]
            s.kind = SkillKind::Bolt, s.range = 1'200, s.width = 70, s.speed = 2'000, s.cd_ms = 9'000, s.pass_walls = 1 | 2 | 4 | 8;
        });
        // ---- [U-589 … U-614] League section: one standard skill per mechanic; each works only where the League section allows it.
        // (Ideas from League champions are named in these comments only; the game shows generic names.)
        auto none = [](SkillDef& s) { s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cast_ms = 0, s.cc_val = 0; };  // a buff-like cast: no damage, no haste
        add("@execute_strike", "A wide strike; an enemy champion it leaves under 25 % health is executed", [](SkillDef& s) {  // (Urgot R / Pyke R-like)
            s.kind = SkillKind::Cone, s.range = 450, s.width = 400, s.cd_ms = 60'000, s.ultimate = true, s.execute_pct = 25;
        });
        add("@execute_middle", "A blast: in its middle it executes enemy champions under 15 % health", [](SkillDef& s) {  // (Aurelion Sol E-like)
            s.kind = SkillKind::Burst, s.range = 800, s.radius = 320, s.delay_ms = 400, s.sweet_pct = 20, s.sweet_zone = SweetZone::Centre, s.sweet_size = 35,
            s.execute_pct = 15, s.execute_sweet = true, s.arcane = true;
        });
        add("@devour", "Takes the unit nearest the point inside you for 3 s: an ally rides safe, an enemy is swallowed (you are slowed); recast spits it out", [&](SkillDef& s) {  // (Tahm Kench R-like)
            none(s);
            s.kind = SkillKind::Haste, s.range = 250, s.cd_ms = 100'000, s.ultimate = true, s.devour = 3, s.devour_ms = 3'000, s.vanish_range = 500, s.dmg = 100, s.dmg_rank = 75;
            s.self_cc = StatusKind::Slow, s.self_cc_ms = 3'000, s.self_cc_val = 30;
        });
        add("@takedown_rush", "Passive: a champion takedown resets Q W E and gives +30 move speed for 4 s", [](SkillDef& s) {  // (Katarina / Darius-like)
            s.kind = SkillKind::Passive, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.proc = 5, s.cd_reset_slots = 2 | 4 | 8, s.cd_reset_pct = 100;
            s.stat_changes[0] = {StatKey::MoveSpeed, 3'000, false, 1, 1, 4'000};
        });
        add("@bloodlust", "A strike: +40 % damage within 10 s of a champion takedown of yours", [&](SkillDef& s) {  // (Rengar / Kha'Zix-like)
            s.kind = SkillKind::Cone, s.geo = Geo::Line, s.range = 350, s.width = 130, s.melee = true;
            s.conds[0] = row(If::Takedown, 10'000, Do::Damage, 40);
        });
        add("@stasis", "You become a golden statue for 2.5 s: nothing can target or hurt you, you cannot act", [&](SkillDef& s) {  // (Zhonya-like)
            none(s);
            s.kind = SkillKind::Haste, s.cd_ms = 120'000, s.self_cc = StatusKind::Stasis, s.self_cc_ms = 2'500;
        });
        add("@frozen_tomb", "You freeze yourself into a statue for 2.5 s while the ground around you slows enemies", [](SkillDef& s) {  // (Lissandra R-like)
            s.kind = SkillKind::Field, s.sub = SubElement::Ice, s.range = 0, s.radius = 400, s.dmg = 30, s.dmg_rank = 20, s.dur_ms = 2'500, s.tick_ms = 500,
            s.cc = StatusKind::Slow, s.cc_ms = 600, s.cc_val = 40, s.cd_ms = 100'000, s.ultimate = true, s.self_cc = StatusKind::Stasis, s.self_cc_ms = 2'500;
        });
        add("@weaken", "The target deals 40 % less damage and is slowed 30 % for 3 s", [](SkillDef& s) {  // (Exhaust-like)
            s.kind = SkillKind::Bolt, s.targeted = true, s.range = 650, s.width = 60, s.speed = 2'500, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cd_ms = 120'000,
            s.cc = StatusKind::Slow, s.cc_ms = 3'000, s.cc_val = 30;
            s.stat_changes[0] = {StatKey::DamageDealt, -4'000, false, 0, 1, 3'000};
        });
        add("@take_form", "Aimed at a fallen enemy champion: you enter its body and take its form and Q W E for 10 s", [&](SkillDef& s) {  // (Viego passive-like)
            none(s);
            s.kind = SkillKind::Haste, s.range = 600, s.cd_ms = 5'000, s.borrow = 2, s.borrow_ms = 10'000;
        });
        add("@mimic", "Casts the last skill you cast again (not an ultimate)", [](SkillDef& s) {  // (LeBlanc R-like)
            s.kind = SkillKind::Bolt, s.range = 900, s.width = 80, s.speed = 1'600, s.cd_ms = 40'000, s.ultimate = true, s.borrow = 3;
        });
        add("@disguise", "Enemies see you as the ally champion nearest the point for 8 s (a champion's hit ends it)", [&](SkillDef& s) {  // (Neeko-like)
            none(s);
            s.kind = SkillKind::Haste, s.range = 1'500, s.cd_ms = 20'000, s.disguise_ms = 8'000;
        });
        add("@spell_shard", "Throws a shard that lies on the ground; picking it up gives you a random special skill (on T or Y) for 12 s", [](SkillDef& s) {  // (Zoe-like)
            s.kind = SkillKind::Bolt, s.range = 700, s.width = 70, s.speed = 1'400, s.cd_ms = 14'000, s.drop_ms = 8'000, s.drop_pick = 1, s.grant_ms = 12'000;
        });
        add("@ally_dash", "A dash to the ally nearest the point (champions)", [&](SkillDef& s) {  // (Lee Sin W-like)
            s.kind = SkillKind::Dash, s.range = 700, s.width = 80, s.speed = 1'600, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cd_ms = 12'000, s.pass_units = true;
            s.conds[0] = row(If::AllyUnit, 0, Do::DashTo);
        });
        add("@bind_and_throw", "Cast 1 binds the first enemy hit (rooted 1 s); cast 2 within 3 s throws it up to 600 toward the point: the enemies it flies through are hit and knocked up", [&](SkillDef& s) {  // (Renata Q-like; [fin-kits] the throw)
            s.kind = SkillKind::Bolt, s.range = 900, s.width = 70, s.speed = 1'500, s.casts = 2, s.recast_ms = 3'000, s.cd_ms = 14'000, s.cc = StatusKind::Root,
            s.cc_ms = 1'000, s.mark = 61, s.mark_ms = 3'000, s.kick_pct = 100, s.kick_up_ms = 1'000, s.grapple_speed = 1'300;
            s.stages[1] = {.kind = SkillKind::Haste, .range = 900, .dmg_pct = 100};  // (the recast only throws)
            s.conds[0] = row(If::Mark, 61, Do::Throw, 600), s.conds[1] = row(If::Mark, 61, Do::Recast);
        });
        add("@bailout", "An ally shield for 4 s: the ally does not die then, but rises with full health that drains away over 3 s (a takedown saves it)", [](SkillDef& s) {  // (Renata W-like)
            s.kind = SkillKind::Shield, s.ally = true, s.range = 800, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cast_ms = 0, s.dur_ms = 4'000, s.cd_ms = 28'000, s.bailout_ms = 3'000,
            s.stat_changes[0] = {StatKey::AttackSpeed, 3'000, true, 1, 1, 4'000};
        });
        add("@berserk_wave", "A wave: enemies it hits go berserk for 2 s and attack the closest unit, their own allies too", [](SkillDef& s) {  // (Renata R-like)
            s.kind = SkillKind::Wave, s.range = 1'400, s.width = 400, s.speed = 650, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cd_ms = 120'000, s.ultimate = true,
            s.cc = StatusKind::Frenzy, s.cc_ms = 2'000, s.cc_val = 4, s.arcane = true;
        });
        add("@frost_stacks", "Passive: every 4th autoattack on the same enemy within 6 s freezes it for 1 s and makes it brittle (your next hit: +10 % of its max health)", [](SkillDef& s) {  // (Sejuani-like)
            s.kind = SkillKind::Passive, s.sub = SubElement::Ice, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.proc = 1, s.proc_every = 4, s.proc_same_target = true,
            s.proc_window_ms = 6'000, s.proc_cc = StatusKind::Frozen, s.proc_cc_ms = 1'000, s.brittle_pct = 10;
        });
        add("@style", "Passive: every hit with another key than the last raises your style (up to 6 grades, 4 s each): +2 % move speed per grade", [](SkillDef& s) {  // (Samira-like)
            s.kind = SkillKind::Passive, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.style_max = 6, s.style_ms = 4'000, s.style_pct = 2;
        });
        add("@style_finale", "Only at the full style: 2 s of slashes all around you", [](SkillDef& s) {  // (Samira R-like)
            s.kind = SkillKind::Field, s.range = 0, s.radius = 600, s.dmg = 30, s.dmg_rank = 20, s.ad = 50, s.dur_ms = 2'000, s.tick_ms = 250, s.follow = true,
            s.cd_ms = 5'000, s.ultimate = true, s.style_need = true;
        });
        add("@team_teleport", "After 2 s you and your allies around you appear at the point (up to 3 000 away)", [&](SkillDef& s) {  // (Ryze R-like)
            none(s);
            s.kind = SkillKind::Blink, s.teleport = true, s.range = 3'000, s.cast_ms = 2'000, s.cd_ms = 150'000, s.ultimate = true, s.team_radius = 450;
        });
        add("@global_gate", "Reveals every enemy champion for 6 s; after 1.5 s you appear at the point (anywhere close to 5 500)", [&](SkillDef& s) {  // (Twisted Fate R-like)
            none(s);
            s.kind = SkillKind::Blink, s.teleport = true, s.range = 5'500, s.cast_ms = 1'500, s.cd_ms = 150'000, s.ultimate = true, s.reveal_all_ms = 6'000;
        });
        add("@cards", "The cards turn; recast to pick one; your next autoattack plays it: 1 cost back, 2 hits all around and slows, 3 stuns", [&](SkillDef& s) {  // (Twisted Fate W-like)
            none(s);
            s.kind = SkillKind::Haste, s.dmg = 60, s.dmg_rank = 30, s.ep = 60, s.cd_ms = 8'000, s.cost = 40, s.cycle_ms = 500, s.radius = 200, s.cc = StatusKind::Stun, s.cc_ms = 1'200,
            s.cc2 = StatusKind::Slow, s.cc2_ms = 1'500, s.arcane = true;
            s.stages[0].dmg_pct = 100, s.stages[1].dmg_pct = 80, s.stages[2].dmg_pct = 70;
        });
        add("@forge", "Forges one item of yours and of each ally within 1 000 into its masterwork", [&](SkillDef& s) {  // (Ornn passive-like)
            none(s);
            s.kind = SkillKind::Haste, s.radius = 1'000, s.cd_ms = 240'000, s.ultimate = true, s.forge = true;
        });
        add("@forge_anywhere", "Passive: you buy items anywhere after 3 s without taking damage", [](SkillDef& s) {  // (Ornn passive-like)
            s.kind = SkillKind::Passive, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.forge_anywhere = true;
        });
        add("@portal", "A portal for 10 s from where you stand to the point: champions walking into it come out at its end", [&](SkillDef& s) {  // (Bard E-like)
            none(s);
            s.kind = SkillKind::Haste, s.range = 900, s.radius = 90, s.dur_ms = 10'000, s.cd_ms = 22'000, s.portal = true;
        });
        add("@shroud", "A cloud for 5 s: your team inside is invisible", [](SkillDef& s) {  // (Akali W-like)
            s.kind = SkillKind::Field, s.range = 0, s.radius = 350, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.dur_ms = 5'000, s.tick_ms = 5'000, s.cd_ms = 20'000, s.shroud = true;
        });
        add("@blood_pool", "For 2 s nobody can target you; a pool around you hurts enemies and heals you 30 % of it", [](SkillDef& s) {  // (Vladimir W-like)
            s.kind = SkillKind::Field, s.sub = SubElement::Blood, s.range = 0, s.radius = 300, s.dmg = 20, s.dmg_rank = 10, s.ad = 0, s.ep = 15, s.dur_ms = 2'000,
            s.tick_ms = 500, s.follow = true, s.cd_ms = 22'000, s.untargetable_ms = 2'000, s.drain_pct = 30, s.cc = StatusKind::Slow, s.cc_ms = 600, s.cc_val = 40;
        });
        add("@transfusion", "Drains the target: you heal 60 % of the damage", [](SkillDef& s) {  // (Vladimir Q-like)
            s.kind = SkillKind::Bolt, s.sub = SubElement::Blood, s.targeted = true, s.range = 600, s.width = 50, s.speed = 2'000, s.cd_ms = 8'000, s.drain_pct = 60;
        });
        add("@demon_form", "8 s: you drain the enemies around you every half second and heal 50 % of it", [](SkillDef& s) {  // (Swain R-like)
            s.kind = SkillKind::Field, s.range = 0, s.radius = 650, s.dmg = 20, s.dmg_rank = 15, s.ad = 0, s.ep = 15, s.dur_ms = 8'000, s.tick_ms = 500, s.follow = true,
            s.cd_ms = 120'000, s.ultimate = true, s.drain_pct = 50, s.arcane = true;
        });
        add("@rewind_heal", "You go back to where you were 4 s ago, hit everything there and heal 40 % of the damage you took since", [](SkillDef& s) {  // (Ekko R-like)
            s.kind = SkillKind::Burst, s.range = 0, s.radius = 380, s.delay_ms = 100, s.dmg = 150, s.dmg_rank = 100, s.cd_ms = 110'000, s.ultimate = true,
            s.path_use = 2, s.path_ms = 4'000, s.heal_taken_pct = 40, s.arcane = true;
        });
        add("@tactical_sweep", "A sweep: its outer edge hits 40 % harder, slows and heals you 40 % of its damage", [](SkillDef& s) {  // (Camille W-like)
            s.kind = SkillKind::Cone, s.range = 600, s.width = 450, s.cd_ms = 14'000, s.sweet_pct = 40, s.sweet_zone = SweetZone::Edge, s.cc = StatusKind::Slow,
            s.cc_ms = 2'000, s.cc_val = 50, s.cc_sweet_only = true, s.drain_pct = 40;
        });
        add("@feast", "Bites the target for true damage; a kill by it gives +80 health and +3 % size for good", [](SkillDef& s) {  // (Cho'Gath R-like)
            s.kind = SkillKind::Bolt, s.targeted = true, s.range = 200, s.width = 60, s.speed = 3'000, s.dmg = 300, s.dmg_rank = 175, s.dmg_type = 1, s.cd_ms = 80'000,
            s.ultimate = true, s.stack_key = StatKey::Health, s.stack_value = 8'000, s.stack_size = 300;
        });
        add("@takedown_stacks", "Passive: every champion takedown gives +3 % attack speed for good", [](SkillDef& s) {  // (Bel'Veth-like)
            s.kind = SkillKind::Passive, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.proc = 5, s.stack_key = StatKey::AttackSpeed, s.stack_value = 300;
        });
        add("@soul_harvest", "Passive: every kill of yours gives +1 attack for good", [](SkillDef& s) {  // (Senna / Nasus-like)
            s.kind = SkillKind::Passive, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.stack_key = StatKey::Attack, s.stack_value = 100;
        });
        add("@grit", "Passive: half of the damage you take is stored as grit (up to a quarter of your max health, lost 4 s after the last hit)", [](SkillDef& s) {  // (Sett-like)
            s.kind = SkillKind::Passive, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.grit_pct = 50;
        });
        add("@grit_blast", "Turns your grit into a shield and blasts a cone in front of you", [](SkillDef& s) {  // (Sett W-like)
            s.kind = SkillKind::Cone, s.range = 700, s.width = 450, s.delay_ms = 0, s.dmg_type = 1, s.cd_ms = 16'000, s.grit_use = 100;
        });
        add("@risen_again", "Passive: when you die you rise at once with full health that drains away over 8 s (a takedown keeps you up; once every 4 minutes)", [](SkillDef& s) {  // (Sion-like)
            s.kind = SkillKind::Passive, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cd_ms = 240'000, s.bailout_ms = 8'000;
        });
        add("@avenge", "Passive: killing the champion that killed an ally (in the last 60 s) brings that ally back at once", [](SkillDef& s) {  // (Akshan-like)
            s.kind = SkillKind::Passive, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.avenge = true;
        });
        add("@hunt", "Passive: enemy champions under 50 % health are sensed by you, and you run 25 % faster toward them", [](SkillDef& s) {  // (Warwick-like)
            s.kind = SkillKind::Passive, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.seek_pct = 50, s.seek_who = 1, s.seek_haste = 25;
        });
        add("@mercy", "Passive: you run 30 % faster toward ally champions under 40 % health", [](SkillDef& s) {  // (Soraka-like)
            s.kind = SkillKind::Passive, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.seek_pct = 40, s.seek_who = 2, s.seek_haste = 30;
        });
        add("@blob_strike", "A punch that drops a blob where it ends: picking it up heals you 4 % of your max health", [](SkillDef& s) {  // (Zac-like)
            s.kind = SkillKind::Bolt, s.range = 800, s.width = 90, s.speed = 1'600, s.cd_ms = 9'000, s.drop_ms = 6'000, s.drop_pick = 1, s.drop_heal_pct = 4;
        });
        add("@fourth_spell", "Passive: every 4th skill hit stuns the enemy it hits for 1.2 s", [](SkillDef& s) {  // (Annie-like)
            s.kind = SkillKind::Passive, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.proc = 2, s.proc_every = 4, s.proc_counts = 2, s.proc_cc = StatusKind::Stun, s.proc_cc_ms = 1'200;
        });
        add("@guardian_leap", "After 3 s you appear beside the ally champion nearest the point, anywhere on the map", [&](SkillDef& s) {  // (Shen R / Galio R-like)
            none(s);
            s.kind = SkillKind::Blink, s.teleport = true, s.range = 9'000, s.cast_ms = 3'000, s.cd_ms = 160'000, s.ultimate = true;
            s.conds[0] = row(If::AllyUnit, 0, Do::DashTo);
        });
        add("@cage", "A ring of stone walls at the point for 2.5 s: nobody walks in or out", [](SkillDef& s) {  // (Veigar E-like)
            s.kind = SkillKind::Wall, s.sub = SubElement::Earth, s.range = 900, s.radius = 330, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.dur_ms = 2'500, s.cd_ms = 18'000;
        });
        add("@sand_soldier", "Raises a soldier at the point for 10 s: it holds its spot and strikes enemies within 320 (what you attack first)", [](SkillDef& s) {  // (Azir W-like; [fin-kits] it guards its spot)
            s.kind = SkillKind::Haste, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cast_ms = 0, s.cc_val = 0, s.range = 700, s.cd_ms = 10'000, s.summon = 1, s.summon_ms = 10'000,
            s.summon_pct = 50, s.summon_ai = 1, s.summon_reach = 320, s.summon_look = 16, s.charges = 2, s.charge_ms = 10'000;
        });
        // ([sec-vision] [U-688] Twitch's Ambush is camouflage, not invisibility: enemy champions within 500 see him [S])
        add("@ambush", "Camouflaged for 4 s and faster (enemy champions within 500 see you); your next autoattack after it hits 50 % harder", [](SkillDef& s) {  // (Twitch Q-like)
            s.kind = SkillKind::Haste, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cast_ms = 0, s.dur_ms = 4'000, s.cc_val = 20, s.cd_ms = 16'000,
            s.stealth = 2, s.camo_r = 500, s.stealth_ms = 4'000, s.empower_hits = 1, s.empower_pct = 50, s.empower_ms = 6'000;
        });
        // ---- [sec-vision] [U-688] stealth, ambush, ally camouflage, traps, true sight of wards and traps (research/lol-vision-stealth.md A6, A7, A5)
        add("@camouflage", "Passive: camouflaged after 4 s without attacking, casting or damage from champions (enemy champions within 700 see you)", [](SkillDef& s) {  // (Evelynn passive-like)
            s.kind = SkillKind::Passive, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.stealth = 2, s.camo_r = 700, s.stealth_wait_ms = 4'000, s.stealth_rules = kStealthHurt;
        });
        add("@spirit_walk", "Passive: invisible after 1.5 s standing still (walking ends it outside a bush, not inside one)", [](SkillDef& s) {  // (Teemo passive-like)
            s.kind = SkillKind::Passive, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.stealth = 1, s.stealth_wait_ms = 1'500, s.stealth_rules = kStealthStill;
        });
        add("@lurk", "Camouflaged for 12 s (enemy champions within 710 see you): your autoattack leaps at a target up to 400 farther and hits 100 % harder", [](SkillDef& s) {  // (Rengar R-like)
            s.kind = SkillKind::Haste, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cast_ms = 0, s.dur_ms = 12'000, s.cc_val = 15, s.cd_ms = 100'000, s.ultimate = true,
            s.stealth = 2, s.camo_r = 710, s.stealth_ms = 12'000, s.stealth_leap = 400, s.empower_hits = 1, s.empower_pct = 100, s.empower_ms = 12'000;
        });
        add("@mist_cloak", "A mist around you for 6 s: you and the allies who enter it are camouflaged (within 400 enemy champions see you) and 20 % faster; outside it enemies see their silhouettes", [](SkillDef& s) {  // (Senna E-like)
            s.kind = SkillKind::Field, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cc_val = 0, s.range = 0, s.radius = 400, s.dur_ms = 6'000, s.follow = true, s.cast_ms = 1'000,
            s.move = CastMove::Free, s.cd_ms = 26'000, s.veil = true, s.camo_r = 400, s.veil_haste = 20, s.stealth = 2, s.stealth_ms = 6'000, s.stealth_wait_ms = 1'750;
        });
        add("@spirit_snare", "A hidden snare for 5 min (3 at most): seen 1 s, then hidden; 3 champion autoattacks break it; an enemy within 150 sets it off: it bursts, slows and shows them 4 s", [&](SkillDef& s) {  // (Teemo R-like)
            none(s);
            s.kind = SkillKind::Haste, s.range = 400, s.radius = 200, s.dmg = 100, s.dmg_rank = 60, s.ap = 50, s.cd_ms = 1'000, s.summon = 1, s.summon_ms = 300'000,
            s.summon_hp = 100, s.summon_ai = 2, s.summon_reach = 150, s.summon_look = 18, s.cc = StatusKind::Slow, s.cc_ms = 2'000, s.cc_val = 40, s.reveal_ms = 4'000,
            s.trap_arm_ms = 1'000, s.trap_hits = 3, s.trap_limit = 3, s.charges = 3, s.charge_ms = 30'000, s.sub = SubElement::Wood;
        });
        add("@ward_sight", "You see hidden wards and traps within 750 for 8 s", [](SkillDef& s) {  // (Oracle-like detection as a skill)
            s.kind = SkillKind::Haste, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cast_ms = 0, s.cd_ms = 60'000, s.dur_ms = 1, s.true_sight = 750, s.true_sight_ms = 8'000,
            s.true_sight_sees = kSeeWards | kSeeTraps;
        });
        add("@mud_shot", "Throws mud that slows: needs mud or shallow water close by", [](SkillDef& s) {
            s.kind = SkillKind::Bolt, s.sub = SubElement::Mud, s.range = 800, s.width = 90, s.speed = 1'200, s.cc = StatusKind::Slow, s.cc_ms = 1'500,
            s.cc_val = 30, s.needs = kNeedMud;
        });
        // [U-614] Dota-like / Smite-like sections (worker dota); each works only where its section is allowed
        add("@steal_last", "Dota-like: a bolt; the enemy champion it hits loses nothing, but you get its last cast skill on T (or Y) for 60 s", [](SkillDef& s) {
            s.kind = SkillKind::Bolt, s.range = 800, s.width = 70, s.speed = 2'000, s.dmg = 40, s.dmg_rank = 20, s.cd_ms = 20'000, s.ultimate = true,
            s.arcane = true, s.steal = 1, s.steal_ms = 60'000;
        });
        add("@steal_pick", "Dota-like: a bolt; then press the key of the hit champion's skill you want (not its ultimate) within 3 s: it is yours for 45 s", [](SkillDef& s) {
            s.kind = SkillKind::Bolt, s.range = 800, s.width = 70, s.speed = 2'000, s.dmg = 40, s.dmg_rank = 20, s.cd_ms = 24'000, s.arcane = true,
            s.steal = 2, s.steal_ms = 45'000;
        });
        add("@steal_any", "Dota-like: a bolt; then press the key of ANY skill of the hit champion, its ultimate too, within 3 s: it is yours for 45 s", [](SkillDef& s) {
            s.kind = SkillKind::Bolt, s.range = 800, s.width = 70, s.speed = 2'000, s.dmg = 40, s.dmg_rank = 20, s.cd_ms = 60'000, s.ultimate = true,
            s.arcane = true, s.steal = 3, s.steal_ms = 45'000;
        });
        // [U-614] one skill for both sections (League's @ultimate_thief is a second name of it, see find_skill)
        add("@steal_ultimate", "Chains an enemy champion: you get its ultimate on this key for 60 s (one cast)", [](SkillDef& s) {  // (Sylas R-like)
            s.kind = SkillKind::Bolt, s.targeted = true, s.range = 950, s.width = 60, s.speed = 2'000, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cd_ms = 80'000,
            s.ultimate = true, s.arcane = true, s.steal = 4, s.steal_to = 9, s.steal_once = true, s.steal_ms = 60'000;
        });
        add("@chaos_bolt", "Dota-like: a bolt whose damage rolls 50 … 200 %; a weak roll stuns longer (1 … 4 s)", [](SkillDef& s) {
            s.kind = SkillKind::Bolt, s.range = 750, s.width = 80, s.speed = 1'400, s.dmg = 100, s.dmg_rank = 50, s.cc = StatusKind::Stun, s.cc_ms = 2'000,
            s.cd_ms = 12'000, s.arcane = true, s.roll_lo = 50, s.roll_hi = 200, s.roll_cc = 2;
        });
        add("@wild_magic", "Dota-like: a blast with one random effect each cast: a stun, a slow, a push or double damage", [&](SkillDef& s) {
            s.kind = SkillKind::Burst, s.range = 700, s.radius = 220, s.delay_ms = 300, s.cc_ms = 1'500, s.cd_ms = 10'000, s.arcane = true;
            s.conds[0] = row(If::Random, 1, Do::Cc, int(StatusKind::Stun)), s.conds[1] = row(If::Random, 1, Do::Cc, int(StatusKind::Slow) | 50 << 8);
            s.conds[2] = row(If::Random, 1, Do::Knock, 300), s.conds[3] = row(If::Random, 1, Do::Damage, 100);
        });
        add("@multicast", "Dota-like passive: each of your skills has a 30 % chance to be cast again (rolled again, up to 3 more)", [](SkillDef& s) {
            s.kind = SkillKind::Passive, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.multicast_pct = 30, s.multicast_max = 3;
        });
        add("@spell_immunity", "Dota-like: 8 s immune to magic damage, enemy debuffs and enemy targeted skills; each cast lasts 1 s less (at least 4 s)", [](SkillDef& s) {
            s.kind = SkillKind::Haste, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cast_ms = 0, s.dur_ms = 1, s.cc_val = 0, s.cd_ms = 70'000, s.immune_ms = 8'000,
            s.immune_less_ms = 1'000, s.immune_min_ms = 4'000;
        });
        add("@skill_ward", "For 4 s you take 40 % less damage from skills", [](SkillDef& s) {
            s.kind = SkillKind::Shield, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cast_ms = 0, s.dur_ms = 4'000, s.cd_ms = 20'000, s.self_cc = StatusKind::DamageReduction,
            s.self_cc_ms = 4'000, s.self_cc_val = 40, s.cc_groups = kDrSkill;
        });
        add("@break_strike", "A strike that switches off the target's passives for 4 s", [](SkillDef& s) {
            s.kind = SkillKind::Cone, s.geo = Geo::Line, s.range = 300, s.width = 120, s.melee = true, s.cc = StatusKind::Break, s.cc_ms = 4'000, s.cd_ms = 14'000;
        });
        add("@ride_ally", "League- and Dota-like: you ride inside the ally nearest the point (nobody can hit you, you move with them, you can cast) and heal them; cast again to jump off", [](SkillDef& s) {
            s.kind = SkillKind::Heal, s.ally = true, s.range = 600, s.radius = 120, s.dmg = 40, s.dmg_rank = 20, s.ep = 20, s.ad = 0, s.cast_ms = 0,
            s.cd_ms = 10'000, s.attach = 1, s.attach_share = 0, s.arcane = true;
        });
        add("@tether", "League- and Dota-like: a tether to the ally nearest the point for 12 s: you follow them, half of your healing goes to them too", [](SkillDef& s) {
            s.kind = SkillKind::Haste, s.ally = true, s.range = 700, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cast_ms = 0, s.dur_ms = 12'000, s.cc_val = 15,
            s.cd_ms = 14'000, s.attach = 2, s.attach_range = 500, s.attach_share = 50, s.arcane = true;
        });
        add("@war_aura", "Dota-like passive: you and your allies within 900 get +10 attack and +10 % attack speed", [](SkillDef& s) {
            s.kind = SkillKind::Passive, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.aura = 900;
            s.learned[0] = {StatKey::Attack, 1'000, 500}, s.learned[1] = {StatKey::AttackSpeed, 1'000, 500};
        });
        add("@mana_burn", "Dota-like: burns 80 mana of the target and deals the burned mana as damage", [](SkillDef& s) {
            s.kind = SkillKind::Bolt, s.targeted = true, s.range = 650, s.width = 60, s.speed = 1'800, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cd_ms = 14'000,
            s.arcane = true, s.mana_burn = 80, s.mana_burn_pct = 100;
        });
        add("@mirror_images", "Two copies of you for 18 s with 30 % of your attack, health and defence (illusions)", [](SkillDef& s) {
            s.kind = SkillKind::Haste, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cast_ms = 0, s.dur_ms = 500, s.cc_val = 10, s.cd_ms = 30'000, s.summon = 2,
            s.summon_ms = 18'000, s.clone = true, s.summon_pct = 30, s.arcane = true;
        });
        add("@watcher", "Dota- and Smite-like: places a hidden watcher at the point for 90 s: it sees 1 000 around (true sight shows it)", [](SkillDef& s) {
            s.kind = SkillKind::Haste, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.range = 500, s.radius = 1'000, s.cast_ms = 0, s.dur_ms = 1, s.cd_ms = 45'000,
            s.summon = 1, s.summon_ms = 90'000, s.ward = true;
        });
        add("@leap", "Smite-like: a leap to a point over walls and units; it lands with a blast", [](SkillDef& s) {
            s.kind = SkillKind::Dash, s.range = 650, s.width = 200, s.speed = 1'600, s.cast_ms = 0, s.cd_ms = 14'000, s.pass_units = true, s.dash_terrain = 1 | 2 | 4,
            s.cc = StatusKind::Slow, s.cc_ms = 1'000, s.cc_val = 30;
        });
        add("@global_strike", "Smite-like: a strike that falls anywhere on the map after 1.5 s", [](SkillDef& s) {
            s.kind = SkillKind::Burst, s.range = 30'000, s.radius = 260, s.delay_ms = 1'500, s.dmg = 200, s.dmg_rank = 100, s.cd_ms = 100'000, s.ultimate = true;
        });
        // ---- [fin-kits] [U-614] the last League-list and core-list kits: one standard skill per mechanic (League names only in these comments)
        add("@waited_strike", "Cast 1 strikes; cast 2 within 4 s strikes again: +6.7 % damage per 0.1 s you waited (double after 1.5 s)", [&](SkillDef& s) {  // (Camille Q-like)
            s.kind = SkillKind::Cone, s.geo = Geo::Line, s.range = 325, s.width = 140, s.melee = true, s.casts = 2, s.recast_ms = 4'000, s.cd_ms = 9'000, s.cast_ms = 0,
            s.aa_reset = true, s.scale_by = std::uint8_t(ScaleBy::Waited), s.scale_pm = 67, s.scale_max = 100;
        });
        add("@ripening_blast", "Thrown to a point, it waits up to 2 s and grows +2.5 % per 0.1 s (+50 % at most); cast again to set it off sooner", [&](SkillDef& s) {  // (Gragas Q-like)
            s.kind = SkillKind::Burst, s.range = 850, s.radius = 250, s.delay_ms = 2'000, s.casts = 2, s.recast_ms = 2'000, s.pop_recast = true, s.cd_ms = 10'000,
            s.cc = StatusKind::Slow, s.cc_ms = 2'000, s.cc_val = 40, s.scale_by = std::uint8_t(ScaleBy::Waited), s.scale_pm = 25, s.scale_max = 50;
        });
        add("@ally_mark", "A bash that marks the enemy 1.5 s: the next hit of an ally champion sets the mark off for 20 + 8 per level damage", [&](SkillDef& s) {  // (Leona passive-like)
            s.kind = SkillKind::Cone, s.geo = Geo::Line, s.range = 250, s.width = 150, s.melee = true, s.cd_ms = 8'000, s.cc = StatusKind::Stun, s.cc_ms = 500, s.mark = 40,
            s.mark_ms = 1'500, s.mark_trigger = 1 | 2, s.mark_pop = 20, s.mark_pop_lvl = 8, s.arcane = true;
        });
        add("@vital_passive", "Passive: every 12 s a vital appears on one side of the nearest enemy champion; your hit from that side sets it off: 3 % of its max health as true damage, you heal half of it", [](SkillDef& s) {  // (Fiora passive-like)
            s.kind = SkillKind::Passive, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.proc = 3, s.proc_cd_ms = 12'000, s.mark = 70, s.mark_ms = 12'000, s.mark_sides = 1,
            s.mark_pop_hp = 300, s.mark_pop_heal = 50, s.dmg_type = 1;
        });
        add("@grand_vitals", "Puts vitals on all four sides of the enemy champion you click (8 s): each one set off from its side deals 3 % of its max health as true damage", [](SkillDef& s) {  // (Fiora R-like)
            s.kind = SkillKind::Bolt, s.targeted = true, s.range = 500, s.width = 60, s.speed = 3'000, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cd_ms = 100'000, s.ultimate = true,
            s.mark = 71, s.mark_ms = 8'000, s.mark_sides = 4, s.mark_pop_hp = 300, s.mark_pop_heal = 30, s.dmg_type = 1, s.hits = 1;
        });
        add("@soldier_march", "Sends your standing soldiers to the point: each flies there, hitting the enemies on its way", [&](SkillDef& s) {  // (Azir Q-like)
            none(s);
            s.kind = SkillKind::Haste, s.range = 800, s.width = 120, s.speed = 1'600, s.dmg = 60, s.dmg_rank = 30, s.ap = 35, s.cd_ms = 9'000, s.summon_move = true,
            s.cc = StatusKind::Slow, s.cc_ms = 1'000, s.cc_val = 25;
        });
        add("@soldier_dash", "A dash to your summon nearest the point (none in range: to the point)", [&](SkillDef& s) {  // (Azir E-like)
            s.kind = SkillKind::Dash, s.range = 1'100, s.width = 100, s.speed = 1'700, s.dmg = 40, s.dmg_rank = 20, s.ap = 30, s.cd_ms = 16'000, s.pass_units = true, s.cast_ms = 0;
            s.conds[0] = row(If::MySummon, 0, Do::DashTo);
        });
        add("@tentacles", "Raises a tentacle at the point for 20 s: every 3 s it slams a line 650 long toward the nearest enemy (a 0.6 s warning)", [&](SkillDef& s) {  // (Illaoi passive-like)
            none(s);
            s.kind = SkillKind::Haste, s.range = 600, s.width = 180, s.dmg = 80, s.dmg_rank = 40, s.ad = 60, s.cd_ms = 12'000, s.summon = 1, s.summon_ms = 20'000,
            s.summon_hp = 300, s.summon_ai = 3, s.summon_reach = 650, s.summon_every_ms = 3'000, s.summon_look = 17, s.sub = SubElement::Water;
        });
        add("@saplings", "Throws a hidden sapling to the point (30 s): the first enemy within 400 makes it rush there and burst, slowing", [&](SkillDef& s) {  // (Maokai E-like)
            none(s);
            s.kind = SkillKind::Haste, s.range = 900, s.radius = 220, s.dmg = 70, s.dmg_rank = 35, s.ap = 40, s.cd_ms = 14'000, s.summon = 1, s.summon_ms = 30'000,
            s.summon_hp = 200, s.summon_ai = 2, s.summon_reach = 400, s.summon_look = 18, s.cc = StatusKind::Slow, s.cc_ms = 1'500, s.cc_val = 35, s.sub = SubElement::Wood;
        });
        add("@turret_summon", "Builds a turret beside you for 25 s: it holds its spot and shoots enemies within 500 (3 charges)", [&](SkillDef& s) {  // (Heimerdinger Q-like)
            none(s);
            s.kind = SkillKind::Haste, s.range = 0, s.cd_ms = 1'000, s.summon = 1, s.summon_ms = 25'000, s.summon_pct = 30, s.summon_ai = 1, s.summon_reach = 500,
            s.charges = 3, s.charge_ms = 20'000;
        });
        add("@missile_swarm", "Six missiles fanned out toward the point (an evolved copy can fire more: champion key evolved.q)", [&](SkillDef& s) {  // (Kai'Sa Q-like)
            s.kind = SkillKind::Bolt, s.range = 650, s.width = 50, s.speed = 1'800, s.dmg = 40, s.dmg_rank = 15, s.ad = 30, s.ap = 20, s.cd_ms = 9'000;
            s.conds[0] = row(If::Level, 1, Do::Copies, 5);
        });
        add("@stance", "A stance: +30 % attack speed for 4 s and your next 2 autoattacks hit 40 % harder; your other skills wait 1 s", [](SkillDef& s) {  // (Udyr-like)
            s.kind = SkillKind::Haste, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cast_ms = 0, s.dur_ms = 4'000, s.cc_val = 15, s.cd_ms = 6'000, s.empower_hits = 2,
            s.empower_pct = 40, s.empower_ms = 4'000, s.lock_ms = 1'000;
            s.stat_changes[0] = {StatKey::AttackSpeed, 3'000, true, 1, 1, 4'000};
        });
        add("@augment_ray", "A piercing ray; in the shop it can be upgraded 3 times with your own coins (+25 % damage each)", [](SkillDef& s) {  // (Viktor-like)
            s.kind = SkillKind::Bolt, s.range = 1'000, s.width = 80, s.speed = 2'400, s.pierce = true, s.dmg = 70, s.dmg_rank = 35, s.ad = 0, s.ap = 60, s.cd_ms = 10'000,
            s.arcane = true, s.upgrade_max = 3, s.upgrade_cost = 100, s.upgrade_pct = 25, s.coins_on_kill = 5;
        });
        add("@storm_stacks", "Passive: each autoattack hit gives +6 % attack speed for 6 s, up to 5 times", [](SkillDef& s) {  // (Volibear passive-like)
            s.kind = SkillKind::Passive, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.proc = 1;
            s.stat_changes[0] = {StatKey::AttackSpeed, 600, true, 1, 5, 6'000};
        });
        add("@burst_fire", "A quick shot at the first enemy on the line (cast like an autoattack)", [](SkillDef& s) {  // (Zeri Q-like)
            s.kind = SkillKind::Bolt, s.range = 825, s.width = 40, s.speed = 2'600, s.dmg = 15, s.dmg_rank = 5, s.ad = 110, s.cd_ms = 900, s.cast_ms = 0, s.cost = 0;
        });
        add("@chain_overdrive", "8 s faster, and your autoattacks switch to your champion's second mode (e.g. chain lightning)", [](SkillDef& s) {  // (Zeri R-like)
            s.kind = SkillKind::Haste, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cast_ms = 0, s.dur_ms = 8'000, s.cc_val = 20, s.cd_ms = 90'000, s.ultimate = true, s.auto_mode = 3,
            s.auto_mode_ms = 8'000;
        });
        add("@whip_stance", "A whip line; for 4 s your autoattacks switch to your champion's second mode (e.g. a sweep)", [](SkillDef& s) {  // (Nilah Q-like)
            s.kind = SkillKind::Cone, s.geo = Geo::Line, s.range = 600, s.width = 150, s.cd_ms = 4'000, s.auto_mode = 3, s.auto_mode_ms = 4'000;
        });
        add("@returning_bolt", "A bolt that flies through enemies and comes back to you, hitting them again", [](SkillDef& s) {  // (Aurora Q-like)
            s.kind = SkillKind::Bolt, s.range = 900, s.width = 80, s.speed = 1'500, s.pierce = true, s.returns = true, s.dmg = 50, s.dmg_rank = 25, s.ad = 0, s.ap = 40,
            s.cd_ms = 8'000, s.arcane = true;
        });
        add("@feather_throw", "Two daggers that fly through enemies and leave feathers where they end (6 s)", [&](SkillDef& s) {  // (Xayah Q-like)
            s.kind = SkillKind::Bolt, s.range = 1'000, s.width = 60, s.speed = 2'000, s.pierce = true, s.cd_ms = 9'000, s.drop_ms = 6'000, s.drop_pick = 0, s.drop_radius = 30;
            s.conds[0] = row(If::Level, 1, Do::Copies, 1);
        });
        add("@feather_recall", "Calls your feathers back: each flies to you, hitting the enemies on its way; the third one on an enemy roots it", [&](SkillDef& s) {  // (Xayah E-like)
            none(s);
            s.kind = SkillKind::Haste, s.width = 60, s.speed = 2'200, s.dmg = 50, s.dmg_rank = 10, s.ad = 60, s.cd_ms = 12'000, s.recall_drops = true, s.cc_ms = 1'200;
            s.conds[0] = row(If::Hits, 2, Do::Cc, int(StatusKind::Root));
        });
        add("@locus", "You plant yourself for 6 s: +400 skill range and +20 % magic penetration", [&](SkillDef& s) {  // (Xerath old W-like)
            none(s);
            s.kind = SkillKind::Haste, s.cd_ms = 20'000, s.self_cc = StatusKind::Root, s.self_cc_ms = 6'000;
            s.stat_changes[0] = {StatKey::SkillRange, 40'000, false, 1, 1, 6'000}, s.stat_changes[1] = {StatKey::MagicPenPct, 2'000, false, 1, 1, 6'000};
        });
        add("@charged_lance", "Hold to charge up to 1.5 s: the line grows from 750 to 1 450 long", [](SkillDef& s) {  // (Xerath Q-like)
            s.kind = SkillKind::Cone, s.geo = Geo::Line, s.range = 750, s.width = 140, s.dmg = 80, s.dmg_rank = 40, s.ad = 0, s.ap = 75, s.cd_ms = 9'000, s.charge_up_ms = 1'500,
            s.charge_range_pct = 195, s.move = CastMove::Slowed, s.arcane = true;
        });
        add("@barrage", "Three casts within 10 s: each a blast anywhere up to 5 000 away, 0.6 s after the cast", [](SkillDef& s) {  // (Xerath R-like)
            s.kind = SkillKind::Burst, s.range = 5'000, s.radius = 200, s.delay_ms = 600, s.dmg = 150, s.dmg_rank = 50, s.ad = 0, s.ap = 45, s.casts = 3, s.recast_ms = 10'000,
            s.cd_ms = 120'000, s.ultimate = true, s.arcane = true;
        });
        add("@sweeping_rush", "A dash through enemies: the ones on its way are knocked up and pulled along to its end", [](SkillDef& s) {  // (Yone R-like)
            s.kind = SkillKind::Dash, s.range = 1'000, s.width = 225, s.speed = 2'000, s.cast_ms = 750, s.dmg = 200, s.dmg_rank = 200, s.ad = 80, s.cd_ms = 120'000,
            s.ultimate = true, s.pass_units = true, s.cc = StatusKind::Airborne, s.cc_ms = 750, s.knock = 350;  // (the push goes the dash's way: to its end)
        });
        add("@bouncing_bomb", "A bomb at a point that bounces on twice along the way, each bounce half as far", [](SkillDef& s) {  // (Ziggs Q-like)
            s.kind = SkillKind::Burst, s.range = 850, s.radius = 180, s.delay_ms = 500, s.bounce = 2, s.dmg = 85, s.dmg_rank = 45, s.ad = 0, s.ap = 65, s.cd_ms = 5'000;
        });
        add("@cleansing_glow", "Heals your allies around you and cleans their crowd control", [](SkillDef& s) {  // (Milio R-like)
            s.kind = SkillKind::Heal, s.range = 0, s.radius = 700, s.dmg = 100, s.dmg_rank = 50, s.ad = 0, s.ep = 30, s.dispel = 2, s.cd_ms = 120'000, s.ultimate = true;
        });
        add("@illuminate", "A light bolt: the first enemy is rooted 1.5 s and lit up 6 s; your next autoattack on it sets the light off for 20 + 10 per level damage", [](SkillDef& s) {  // (Lux Q + passive-like)
            s.kind = SkillKind::Bolt, s.range = 1'200, s.width = 70, s.speed = 1'200, s.dmg = 80, s.dmg_rank = 40, s.ad = 0, s.ap = 60, s.cd_ms = 11'000, s.cc = StatusKind::Root,
            s.cc_ms = 1'500, s.mark = 80, s.mark_ms = 6'000, s.mark_trigger = 4, s.mark_pop = 20, s.mark_pop_lvl = 10, s.arcane = true;
        });
        add("@storm_marks", "Passive: every 3rd hit of yours on the same enemy within 6 s stuns it 1.25 s", [](SkillDef& s) {  // (Kennen passive-like)
            s.kind = SkillKind::Passive, s.sub = SubElement::Lightning, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.proc = 2, s.proc_every = 3, s.proc_counts = 1 | 2,
            s.proc_same_target = true, s.proc_window_ms = 6'000, s.proc_dmg = 30, s.proc_cc = StatusKind::Stun, s.proc_cc_ms = 1'250;
        });
        add("@null_orb", "An orb at the enemy you click; you take 60 % less magic damage for 1.5 s", [](SkillDef& s) {  // (Kassadin Q-like; R: @blink)
            s.kind = SkillKind::Bolt, s.targeted = true, s.range = 650, s.width = 60, s.speed = 1'600, s.dmg = 65, s.dmg_rank = 30, s.ad = 0, s.ap = 70, s.cd_ms = 9'000,
            s.arcane = true, s.self_cc = StatusKind::DamageReduction, s.self_cc_ms = 1'500, s.self_cc_val = 60, s.cc_groups = kDrMagic;
        });
        add("@mystic_shot", "A shot: a hit takes 1.5 s off all your cooldowns and sets off your on-attack effects", [](SkillDef& s) {  // (Ezreal Q-like)
            s.kind = SkillKind::Bolt, s.range = 1'150, s.width = 60, s.speed = 2'000, s.dmg = 20, s.dmg_rank = 25, s.ad = 130, s.cd_ms = 5'500, s.cast_ms = 250,
            s.cd_reset_if = 1, s.cd_reset_pct = 0, s.cd_reset_ms = 1'500, s.cd_reset_slots = 2 | 4 | 8 | 16, s.applies_on_attack = true;  // ([U-694])
        });
        add("@lotus_storm", "2.5 s of daggers all around you (550): each hit sets off your on-attack effects at 30 %", [](SkillDef& s) {  // [U-694] (Katarina R-like)
            s.kind = SkillKind::Field, s.range = 0, s.radius = 550, s.dmg = 25, s.dmg_rank = 12, s.ad = 18, s.ap = 9, s.dur_ms = 2'500, s.tick_ms = 250, s.follow = true,
            s.cd_ms = 90'000, s.ultimate = true, s.applies_on_attack = true, s.on_attack_pct = 30;
        });
        add("@fae_bolts", "Passive: a spirit companion fires 3 bolts at what you autoattack the moment the attack leaves (a miss too): 6 + 5 % of your ability power each", [](SkillDef& s) {  // [U-694] (Lulu Pix-like)
            s.kind = SkillKind::Passive, s.sub = SubElement::Air, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.proc = 7, s.attack_bolts = 3, s.proc_dmg = 6, s.ap = 5;
        });
        add("@essence_mark", "A bolt that marks the enemy 4 s; your next autoattack or skill on it sets the mark off for 80 + 20 per level damage", [](SkillDef& s) {  // (Ezreal W-like)
            s.kind = SkillKind::Bolt, s.range = 1'150, s.width = 80, s.speed = 1'700, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cd_ms = 12'000, s.mark = 81, s.mark_ms = 4'000,
            s.mark_trigger = 4 | 8, s.mark_pop = 80, s.mark_pop_lvl = 20, s.arcane = true;
        });
        add("@resonance", "Passive: every 3rd hit of yours on the same enemy within 4 s deals 50 more damage and slows it 40 % for 1.5 s", [](SkillDef& s) {  // (Ekko passive-like)
            s.kind = SkillKind::Passive, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.proc = 1, s.proc_every = 3, s.proc_counts = 1 | 2, s.proc_same_target = true,
            s.proc_window_ms = 4'000, s.proc_dmg = 50, s.proc_cc = StatusKind::Slow, s.proc_cc_ms = 1'500, s.cc_val = 40;
        });
        add("@ablaze_spread", "A fireball that bounces 4 times between enemies (champions first) and sets them on fire; a burning enemy takes 30 % more", [&](SkillDef& s) {  // (Brand R-like)
            s.kind = SkillKind::Bolt, s.sub = SubElement::Fire, s.range = 750, s.width = 70, s.speed = 1'000, s.dmg = 100, s.dmg_rank = 75, s.ad = 0, s.ep = 25, s.ap = 25,
            s.cd_ms = 100'000, s.ultimate = true, s.bounce = 4, s.bounce_range = 600, s.cc = StatusKind::Burn, s.cc_ms = 4'000, s.cc_val = 1'500;
            s.conds[0] = row(If::Status, int(StatusKind::Burn), Do::Damage, 30);
        });
        add("@rebound_ward", "1.5 s: enemy projectiles that reach you fly back at their owner, and you run 30 % faster", [](SkillDef& s) {  // (Mel W-like, the older one; the newer one: @reflect)
            s.kind = SkillKind::Shield, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cast_ms = 0, s.cd_ms = 22'000, s.dur_ms = 1'500, s.self_cc = StatusKind::Reflect, s.self_cc_ms = 1'500;
            s.stat_changes[0] = {StatKey::MoveSpeedPct, 3'000, false, 1, 1, 1'500};
        });
        add("@aura_taunt", "Ultimate: 2 s you stand still, taunting the enemies around you every half second and taking 50 % less damage", [](SkillDef& s) {  // (old Galio R-like)
            s.kind = SkillKind::Field, s.range = 0, s.radius = 550, s.dmg = 30, s.dmg_rank = 20, s.ad = 0, s.ap = 20, s.dur_ms = 2'000, s.tick_ms = 500, s.follow = true,
            s.cc = StatusKind::Taunt, s.cc_ms = 600, s.cd_ms = 120'000, s.ultimate = true, s.self_cc = StatusKind::DamageReduction, s.self_cc_ms = 2'000, s.self_cc_val = 50,
            s.self_root_ms = 2'000, s.arcane = true;
        });
        add("@package_drop", "Passive: every 4 minutes a package appears by your fountain; picking it up makes your next W twice as strong and twice as big (within 60 s)", [](SkillDef& s) {  // (old Corki package-like)
            s.kind = SkillKind::Passive, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.pickup_ms = 240'000, s.pickup_at = 1, s.pickup_max = 1, s.empower_skills = 1,
            s.empower_skill_pct = 100, s.empower_skill_size = 100, s.empower_skill_ms = 60'000, s.empower_slots = 4;
        });
        add("@chimes", "Passive: a chime appears somewhere on the map every 30 s (4 at most, seen by your team); taking one gives 30 XP, 5 % health and a short burst of speed, and your chime skills grow", [](SkillDef& s) {  // (Bard passive-like)
            s.kind = SkillKind::Passive, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.pickup_ms = 30'000, s.pickup_max = 4, s.xp_on_hit = 30, s.drop_heal_pct = 5,
            s.drop_buff = StatusKind::Haste, s.drop_buff_ms = 2'000, s.drop_buff_val = 25;
        });
        add("@chime_bolt", "A bolt that slows; +4 % damage for each chime you took (at most +200 %)", [](SkillDef& s) {  // (Bard meep-like)
            s.kind = SkillKind::Bolt, s.range = 900, s.width = 70, s.speed = 1'500, s.dmg = 60, s.dmg_rank = 30, s.ad = 0, s.ap = 50, s.cd_ms = 6'000, s.arcane = true,
            s.cc = StatusKind::Slow, s.cc_ms = 1'000, s.cc_val = 30, s.scale_by = std::uint8_t(ScaleBy::Pickups), s.scale_pm = 40, s.scale_max = 200;
        });
        add("@split_bolt", "A bolt that splits in two at right angles where it ends (or when cast again); each piece flies 1 100", [](SkillDef& s) {  // (Vel'Koz Q-like)
            s.kind = SkillKind::Bolt, s.range = 1'050, s.width = 60, s.speed = 1'300, s.dmg = 80, s.dmg_rank = 40, s.ad = 0, s.ap = 60, s.cd_ms = 7'000, s.casts = 2,
            s.recast_ms = 1'150, s.pop_recast = true, s.split = true, s.split_range = 1'100, s.cc = StatusKind::Slow, s.cc_ms = 1'000, s.cc_val = 50, s.arcane = true;
        });
        add("@third_stack_true", "Passive: every 3rd skill hit on the same enemy within 4 s deals 33 + 2 % of its max health as true damage", [](SkillDef& s) {  // (Vel'Koz passive-like)
            s.kind = SkillKind::Passive, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.proc = 2, s.proc_every = 3, s.proc_counts = 2, s.proc_same_target = true,
            s.proc_window_ms = 4'000, s.proc_dmg = 33, s.proc_pct_max_hp = 200, s.dmg_type = 1;
        });
        add("@steered_beam", "Ultimate: a beam from you for 2.6 s; while you hold the key it turns after your cursor", [](SkillDef& s) {  // (Vel'Koz R-like)
            s.kind = SkillKind::Field, s.geo = Geo::Line, s.range = 1'550, s.width = 150, s.dmg = 30, s.dmg_rank = 15, s.ad = 0, s.ap = 12, s.dur_ms = 2'600, s.tick_ms = 250,
            s.follow = true, s.control = 1, s.steer_turn = 500, s.self_root_ms = 2'600, s.cd_ms = 100'000, s.ultimate = true, s.arcane = true, s.cc = StatusKind::Slow,
            s.cc_ms = 500, s.cc_val = 20;
        });
        // [fin-bending] [U-614] bleeding; [U-59] the roots of bending and the cold
        add("@bleeding_cut", "A close cut: the enemies hit bleed for 4 s (physical damage every second); more cuts, more bleeding (up to 5)", [](SkillDef& s) {
            s.kind = SkillKind::Cone, s.range = 280, s.width = 220, s.melee = true, s.cc = StatusKind::Bleed, s.cc_ms = 4'000, s.cc_val = 800;
        });
        add("@vine_snare", "A vine that holds the first enemy's feet (a plant root: fire frees it)", [](SkillDef& s) {
            s.kind = SkillKind::Bolt, s.sub = SubElement::Wood, s.range = 850, s.width = 60, s.speed = 1'600, s.cc = StatusKind::PlantRoot, s.cc_ms = 1'200;
        });
        add("@frost_field", "Cold ground for 3 s: enemies on it are cooled (slowed); wet ones start freezing", [](SkillDef& s) {
            s.kind = SkillKind::Field, s.sub = SubElement::Ice, s.range = 600, s.radius = 200, s.dur_ms = 3'000, s.dmg = 15, s.dmg_rank = 7, s.ad = 0, s.ep = 10,
            s.cc = StatusKind::Cooling, s.cc_ms = 600, s.cc_val = 35;
        });
        // [fin-world] [U-686] water drawn with the mouse while the key is held
        add("@drawn_whip", "A water whip: hold the key and its head follows the line you draw with the mouse, always at its own speed", [](SkillDef& s) {
            s.kind = SkillKind::Bolt, s.sub = SubElement::Water, s.range = 1'300, s.width = 80, s.speed = 1'300, s.ad = 0, s.ep = 50, s.control = 1, s.draw_speed = 1;
        });
        add("@drawn_stream", "A stream of water: hold the key and it follows the mouse as fast as you move it (at most 1 200 a second) and waits where the mouse rests (3 s)",
            [](SkillDef& s) {
                s.kind = SkillKind::Bolt, s.sub = SubElement::Water, s.range = 1'800, s.width = 90, s.speed = 1'000, s.ad = 0, s.ep = 50, s.pierce = true,
                s.control = 1, s.draw_speed = 2, s.draw_cap = 1'200, s.draw_ms = 3'000;
            });
        add("@drawn_ice_wall", "Hold the key and draw a line with the mouse: an ice wall rises along it when you let go", [](SkillDef& s) {
            s.kind = SkillKind::Wall, s.sub = SubElement::Ice, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.range = 700, s.width = 400, s.cast_ms = 0, s.dur_ms = 3'000,
            s.cd_ms = 16'000, s.control = 2;
        });
        // [sec-roles] [U-614] a Zaahen-like kit (the League champion's name only here): champion stacks with an alive revive, a split
        // empowered double hit, a boomerang glaive, a leap with an area, a leap-slam that heals per champion
        add("@war_cultivation", "Passive: every enemy champion your autoattacks or skills damage gives a stack (12 at most, 5 s): +1.5 % ... 2.95 % attack each by level, twice that at 12. At 12 stacks a killing blow lets you rise again: 4 s untouchable, unable to act, healing 30 ... 75 % of your health (cooldown 300 ... 120 s by level)", [](SkillDef& s) {
            s.kind = SkillKind::Passive, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cd_ms = 300'000, s.revive = 3, s.revive_ms = 4'000, s.revive_hp_pct = 30;
            s.champ_stacks = 12, s.champ_stack_ms = 5'000, s.champ_stack_key = StatKey::Attack, s.champ_stack_lo = 150, s.champ_stack_hi = 295, s.champ_stack_double = true;
            s.lvl_at = {6, 11, 16}, s.lvl_cd_ms = {300'000, 240'000, 180'000, 120'000}, s.lvl_revive_hp = {30, 45, 60, 75}, s.revive_stacks = true;
        });
        add("@twin_strike", "Your next autoattack (within 4 s) reaches 25 further and strikes twice, half each (with an autoattack mode 2 of two hits: autos2.hits = 2, autos2.hit_pct = 50, autos2.ammo = 1): +20 % damage, +50 % critical chance, double to monsters; it heals you 5 % of your health (half on others)", [](SkillDef& s) {
            s.kind = SkillKind::Haste, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cast_ms = 0, s.dur_ms = 0, s.cc_val = 0, s.cd_ms = 8'000, s.cost = 25, s.aa_reset = true;
            s.empower_hits = 1, s.empower_pct = 20, s.empower_dmg = 30, s.empower_ms = 4'000, s.empower_range = 25, s.auto_mode = 3, s.auto_mode_ms = 4'000;
            s.empower_crit = 50, s.empower_heal = 500, s.monster_pct = 200;
        });
        add("@boomerang_glaive", "A glaive flies out through enemies and comes back to you, hitting again for 75 %; where it turns the enemies are stunned for 0.25 s and pulled 225 toward you", [](SkillDef& s) {
            s.kind = SkillKind::Bolt, s.range = 850, s.width = 140, s.speed = 2'900, s.cast_ms = 500, s.pierce = true, s.returns = true, s.dmg = 40, s.dmg_rank = 20, s.ad = 0,
            s.bonus_ad = 50, s.cd_ms = 14'000, s.cost = 50, s.return_pct = 75, s.turn_cc = StatusKind::Stun, s.turn_cc_ms = 250, s.turn_pull = 225;
        });
        add("@gilded_rush", "You leap up to 350 and land with a blow all around (375); the outer ring hits 50 % harder", [](SkillDef& s) {
            s.kind = SkillKind::Burst, s.range = 350, s.radius = 375, s.delay_ms = 390, s.leap_ms = 390, s.dmg = 40, s.dmg_rank = 20, s.ad = 0, s.bonus_ad = 50, s.cd_ms = 10'000,
            s.cost = 40, s.sweet_pct = 50, s.sweet_zone = SweetZone::Edge, s.sweet_size = 46;
        });
        add("@grim_leap", "Ultimate: you leap to a point within 600 (no crowd control on you, 50 % less damage) and slam after 0.6 s around you (550); you heal 82 + 66 % of your bonus attack for every enemy champion hit. Learned: +10 % physical penetration per rank", [](SkillDef& s) {
            s.kind = SkillKind::Burst, s.range = 600, s.radius = 550, s.delay_ms = 600, s.leap_ms = 600, s.leap_dr = 50, s.dmg = 250, s.dmg_rank = 150, s.ad = 0, s.bonus_ad = 200,
            s.cd_ms = 110'000, s.cd_rank = -15'000, s.cost = 100, s.ultimate = true, s.heal_champ = 82, s.heal_champ_ad = 66;
            s.learned[0] = {StatKey::PhysicalPen, 1'000, 1'000, false};
        });
        return v;
    }();
    return t;
}

const SkillDef* find_skill(std::string_view name) {
    if (name.starts_with("@")) {  // [U-462] a standard skill
        if (name == "@ultimate_thief") name = "@steal_ultimate";  // [U-614] the League name of the same skill
        for (const SkillDef& s : skill_templates())
            if (s.name == name) return &s;
        return nullptr;
    }
    for (const ChampionDef& c : champions())
        for (const SkillDef* s : {&c.p, &c.w, &c.e, &c.r, &c.t, &c.y})
            if (s->name == name) return s;
    for (const SkillDef& s : q_options())
        if (s.name == name) return &s;
    for (const SkillDef& s : specials())
        if (s.name == name) return &s;
    return nullptr;
}

// [U-415][U-579] the skill a "w.dmg = …" / "combo1.dmg = …" line sets (nullptr: not a skill line)
SkillDef* skill_line_of(const std::string& k, ChampionDef& out) {
    if (k.size() > 2 && k[1] == '.' && std::string_view("pwertyqfg").find(k[0]) != std::string_view::npos)
        return k[0] == 'p' ? &out.p : k[0] == 'w' ? &out.w : k[0] == 'e' ? &out.e : k[0] == 'r' ? &out.r : k[0] == 't' ? &out.t : k[0] == 'y' ? &out.y
             : k[0] == 'q' ? &out.q_own : k[0] == 'f' ? &out.f_own : &out.g_own;  // [U-520]
    if (k.size() > 7 && k.starts_with("combo") && k[5] >= '1' && k[5] <= '6' && k[6] == '.') return &out.combos[std::size_t(k[5] - '1')].skill;  // ([U-641] 6)
    if (k.size() > 7 && k.starts_with("form.") && k[6] == '.' && std::string_view("qwer").find(k[5]) != std::string_view::npos)  // [U-614] form.w.dmg = …
        return &out.form[std::string_view("qwer").find(k[5])];
    if (k.size() > 10 && k.starts_with("evolved.") && k[9] == '.' && std::string_view("qwer").find(k[8]) != std::string_view::npos)  // [fin-kits] evolved.q.dmg = …
        return &out.evolved[std::string_view("qwer").find(k[8])];
    if (k.size() > 11 && (k.starts_with("evolved2.") || k.starts_with("evolved3.")) && k[10] == '.' && std::string_view("qwer").find(k[9]) != std::string_view::npos)
        return &out.evolved_more[std::string_view("qwer").find(k[9]) * 2 + std::size_t(k[7] - '2')];  // [U-734] evolved2.q.dmg = …
    if (k.size() > 6 && k.starts_with("part") && k[4] >= '1' && k[4] <= '4' && k[5] == '.') return &out.parts[std::size_t(k[4] - '1')];  // [U-734] part1.dmg = …
    return nullptr;
}

// Parses one file into `out`; returns "" when everything is fine, else the reason.
// [U-680] [fin-aspects] patch: only lines ON `out` as it is (no base, no name): an aspect's skill lines (apply_skill_lines)
std::string parse_text(const std::string& text, ChampionDef& out, bool patch = false) {
    if (text.size() > 64'000) return "the file is too big (max 64 000 bytes)";
    std::istringstream in(text.starts_with("\xEF\xBB\xBF") ? text.substr(3) : text);  // a UTF-8 BOM from an editor
    std::string line, name = patch ? std::string(out.name) : std::string();
    bool has_base = patch, custom_body_active = false;
    std::array<bool, kAspectOptions> aspect_own{};  // [U-680] [fin-aspects] aspect places this file sets (the others came with the base)
    std::array<bool, 2 * kTalentTiers> talent_own{};  // [U-732] talents this file sets (likewise)
    std::string replaced;                           // … and the keys whose skill it replaces (w = …)
    // [U-602] older keys that are condition rows now (mark_dash, cd_reset_mark): turned into rows after the last line
    struct OldRow { SkillDef* sk; bool dash; StatusKind status; };
    std::vector<OldRow> old_rows;
    // [U-614] isolated, isolated_pct, isolated_range, isolated_cc (older keys): the rows {Isolated / Alone → Damage} and
    // {not Isolated / Alone → Cc None}
    struct OldIso { SkillDef* sk; std::int32_t mode = 0, pct = 0, range = 0, cc = 0; };
    std::vector<OldIso> old_iso;
    std::vector<SkillDef*> old_borrow;  // [U-614] borrow = 1 (an enemy's ultimate for one cast) is steal 4 now
    int n = 0;
    while (std::getline(in, line)) {
        ++n;
        if (const auto h = line.find(" #"); h != std::string::npos) line.resize(h);  // " # comment" (a '#' inside a name stays)
        if (!line.empty() && line[0] == '#') continue;
        line = trim(line);
        if (line.empty()) continue;
        const auto eq = line.find('=');
        if (eq == std::string::npos) return std::format("line {}: no '='", n);
        const std::string k = trim(line.substr(0, eq)), v = trim(line.substr(eq + 1));
        // [U-482] every number: 570 / 2.8 / +40 / -20% / +30% / 150% / *1.5 — relative to the value BEFORE this line
        // (the base champion's, the copied skill's)
        auto number = [&](std::int32_t& dst, std::int32_t scale) -> bool {
            const std::optional<NumExpr> e = parse_num_expr(v);
            if (!e) return false;
            dst = std::int32_t(std::clamp<std::int64_t>(apply_num_expr(*e, dst, scale), -1'000'000'000LL, 1'000'000'000LL));
            return true;
        };
        auto decimal = [&](std::int32_t& dst) -> bool { return number(dst, 100); };  // [U-476] 2.8 → 280 (hundredths)
        bool ok = true;
        if (k == "base") {
            const auto it = std::ranges::find_if(champions(), [&](const ChampionDef& c) { return c.name == v; });
            if (it == champions().end()) return std::format("line {}: unknown base champion '{}'", n, v);
            out = *it;
            out.unique_group = 0, out.avatar = false, out.dark = false;  // an own champion is never "the same one" as its base
            out.based_on = it->name;  // [U-707]
            has_base = true;
        } else if (!has_base) {
            return std::format("line {}: 'base = …' must come first", n);
        } else if (k == "name") {
            name = v;
        } else if (k == "replaces") {  // [U-519] replaces = 1: this file replaces the built-in champion of the same name
            out.replaces = v == "1" || v == "yes";
        } else if (k == "hp") ok = number(out.hp, 100);
        else if (k == "attack") ok = number(out.attack, 100);
        else if (k == "ep_per_level") ok = number(out.ep_lvl, 100);
        else if (k == "defence") ok = number(out.def, 100);
        else if (k == "elemental_defence") ok = number(out.edef, 100);
        else if (k == "move_speed") ok = number(out.ms, 100);
        else if (k == "attack_range") ok = number(out.attack_range, 1);
        else if (k == "attack_speed") ok = number(out.as, 1);
        else if (k == "colour") {
            unsigned x = 0;
            const auto [p, ec] = std::from_chars(v.data(), v.data() + v.size(), x, 16);
            ok = ec == std::errc{} && p == v.data() + v.size();
            out.colour = x;
        } else if (k == "element") {  // [U-415] the champion itself
            const int e = enum_of(kElements, v);
            if (e < 0) return std::format("line {}: element must be Water / Earth / Fire / Air / None", n);
            out.element = Element(e);
        } else if (k == "sub") {
            const int e = enum_of(kSubs, v);
            if (e < 0) return std::format("line {}: unknown sub-element '{}'", n, v);
            out.sub = SubElement(e);
        } else if (k == "hitbox_size") {  // [U-536] the hitbox alone: 120 = 120 %, +20 = 20 % more
            const std::string t(v);
            const int x = std::atoi(t.c_str());
            out.hitbox_pct = std::int16_t(std::clamp(t.starts_with('+') || t.starts_with('-') ? out.hitbox_pct + x : x, 20, 500));
        } else if (k == "collision_size") {  // [U-761] the collision box, % of the hitbox (what blocks and is blocked)
            out.collision_pct = std::int16_t(std::clamp(std::atoi(std::string(v).c_str()), 10, 100));
        } else if (k == "model_scale") {  // [U-536] the picture alone
            out.model_scale = std::int16_t(std::clamp(std::atoi(std::string(v).c_str()), 20, 500));
        } else if (k == "auto_heat") {  // [U-534]
            out.auto_heat = std::uint8_t(std::clamp(std::atoi(std::string(v).c_str()), 0, 9));
        } else if (k == "auto_look") {  // [U-684] the look of its autoattack: Fireball WaterOrb RockShard WindBlade Arrow Bullet ChiDart … (Auto = by its theme)
            const int e = enum_of(kAutoLookNames, v);
            if (e < 0) return std::format("line {}: unknown auto_look '{}'", n, v);
            out.auto_look = std::uint8_t(e);
        } else if (k == "groups") {  // [U-607] groups = Monk Noble (kChampGroupNames): conditions can ask for them
            out.groups = 0;
            std::istringstream ws(v);
            std::string word;
            while (ws >> word) {
                const int e = enum_of(kChampGroupNames, word);
                if (e < 0) return std::format("line {}: unknown group '{}'", n, word);
                out.groups = std::uint16_t(out.groups | (1u << e));
            }
        } else if (k == "role") {
            const int e = enum_of(kRoles, v);
            if (e < 0) return std::format("line {}: unknown role '{}'", n, v);
            out.role = Role(e);
        } else if (k == "resource") {
            const int e = enum_of(kResources, v);
            if (e < 0) return std::format("line {}: unknown resource '{}'", n, v);
            out.resource = ResourceKind(e);
        } else if (k == "range") {
            out.range = v == "Ranged" ? Range::Ranged : Range::Melee;
        } else if (k == "mage") {
            out.mage = v == "1" || v == "yes";
        } else if (k == "avatar" || k == "dark") {  // [U-640] an Avatar (one per team) — own skills combine; dark = a Dark Avatar (avatar too)
            const bool on = v == "1" || v == "yes";
            (k == "avatar" ? out.avatar : out.dark) = on;
            if (k == "dark" && on) out.avatar = true;
        } else if (k.starts_with("talent") && k.size() > 8) {  // [U-478] talent1.left.attack = 2000 (tiers 1-4 = levels 10/15/20/25)
            // [U-732] … .change = w.dmg = +20%; w.cd_ms = -1000 (skill lines like an aspect's), .name = …; talent1.left = default: the made one
            const int tier = k[6] - '1';
            const std::string rest = k.substr(8);
            const bool left = rest.starts_with("left"), right = rest.starts_with("right");
            const std::size_t at = left ? 4 : 5;
            if (tier < 0 || tier >= kTalentTiers || k[7] != '.' || (!left && !right) || (rest.size() > at && rest[at] != '.'))
                return std::format("line {}: write talent<1-4>.<left|right>.<stat|change|name> = value", n);
            TalentDef& t = out.talents[std::size_t(tier)][left ? 0 : 1];
            talent_own[std::size_t(tier * 2 + (left ? 0 : 1))] = true;
            if (rest.size() == at) {
                if (v != "default") return std::format("line {}: talent{}.{} = default (the made one), or talent{}.{}.<stat|change|name> = …", n, tier + 1, rest, tier + 1, rest);
                t = {};
            } else if (const std::string e = set_talent_key(t, rest.substr(at + 1), v); !e.empty()) {
                return std::format("line {}: {}", n, e);
            }
        } else if (k == "attr") {  // [U-476] Dota 2 primary attribute
            constexpr std::string_view kAttrs[] = {"None", "Strength", "Agility", "Intelligence", "Universal"};
            const int e = enum_of(kAttrs, v);
            if (e < 0) return std::format("line {}: attr = None / Strength / Agility / Intelligence / Universal", n);
            out.attr = std::uint8_t(e);
        } else if (k == "innate") {  // [sec-dota] [U-692] the Birthright skill's key: P (the passive) W E R T Y
            constexpr std::string_view kKeys[] = {"P", "Q", "W", "E", "R", "T", "Y"};
            const int e = enum_of(kKeys, v);
            if (e < 0 || e == 1) return std::format("line {}: innate = P / W / E / R / T / Y", n);
            out.innate = std::uint8_t(e);
        } else if (std::string perr; set_profile_line(out.sys_stats, k, v, &perr)) {  // [U-698] league.hp / dota.strength / smite.defence …
            if (!perr.empty()) return std::format("line {}: {}", n, perr);
        } else if (k == "strength") ok = decimal(out.str);  // [U-476] points (2.8 per level → strength_per_level = 2.8)
        else if (k == "agility") ok = decimal(out.agi);
        else if (k == "intelligence") ok = decimal(out.intel);
        else if (k == "strength_per_level") ok = decimal(out.str_lvl);
        else if (k == "agility_per_level") ok = decimal(out.agi_lvl);
        else if (k == "intelligence_per_level") ok = decimal(out.int_lvl);
        else if (k.starts_with("rule.")) {  // [U-590] its own rule values: rule.skill_crit_damage = 200 (%)
            if (!set_rule_value(out.rules, k.substr(5), v)) return std::format("line {}: bad rule '{}' = '{}'", n, k, v);
        }
        else if (k.size() >= 7 && k.starts_with("aspect") && k[6] >= '1' && k[6] <= '0' + kAspectOptions && (k.size() == 7 || k[7] == '.')) {
            // [U-680] [fin-aspects] aspect1.name / .desc / .change / .group / .ultimate / .id = …; aspect1 = none clears the place
            const std::size_t i = std::size_t(k[6] - '1');
            aspect_own[i] = true;
            if (k.size() == 7) {
                if (v != "none") return std::format("line {}: write aspect{}.<name|desc|change|group|ultimate|id> = …, or aspect{} = none", n, i + 1, i + 1);
                out.aspects[i] = {};
            } else if (const std::string e = set_aspect_key(out.aspects[i], k.substr(8), v); !e.empty()) {
                return std::format("line {}: {}", n, e);
            }
        }
        else if (k == "crits") {  // [U-463] its autoattacks can crit (crit stats shown)
            out.crits = v == "1" || v == "yes";
        } else if (k == "spirit_return") {  // [avl-b6] [U-719] never shown killed: it returns to the Spirit World
            out.spirit_return = v == "1" || v == "yes";
        } else if (k == "model_size") {  // [U-510][U-517] +% model and hitbox size
            std::int32_t x = out.model_size / 100;
            ok = number(x, 1);
            out.model_size = std::clamp(x, -50, 300) * 100;
        } else if (k == "body") {  // [U-510] the base hitbox
            constexpr std::string_view kNames[] = {"Humanoid", "Slim", "Broad", "Beast"};
            const int e = enum_of(kNames, v);
            if (e < 0) return std::format("line {}: body = Humanoid / Slim / Broad / Beast", n);
            out.body = e == 0 ? &kHumanoidBody : e == 1 ? &kSlimBody : e == 2 ? &kBroadBody : &kBeastBody;
        } else if (k.starts_with("body.part") && k.size() == 10 && k[9] >= '1' && k[9] <= '6') {  // body.part1 = fwd side radius swing
            std::istringstream ws{std::string(v)};
            int fw = 0, sd = 0, rd = 0, sw = 0;
            if (!(ws >> fw >> sd >> rd)) return std::format("line {}: write forward side radius [swing]", n);
            ws >> sw;
            const std::size_t part = std::size_t(k[9] - '1');
            BodyDef b = custom_body_active ? g_bodies.back() : BodyDef{};
            b.parts[part] = {std::int16_t(std::clamp(fw, -300, 300)), std::int16_t(std::clamp(sd, -300, 300)), std::int16_t(std::clamp(rd, 2, 300)), std::int16_t(std::clamp(sw, -40, 40))};
            b.n = std::uint8_t(std::max<int>(b.n, int(part) + 1));
            if (!custom_body_active) g_bodies.push_back(b), custom_body_active = true;
            else g_bodies.back() = b;
            out.body = &g_bodies.back();
        } else if (k.size() == 6 && k.starts_with("form.") && std::string_view("qwer").find(k[5]) != std::string_view::npos) {  // [U-614] form.q = <a skill>
            const SkillDef* s = find_skill(v);
            if (!s) return std::format("line {}: unknown skill '{}'", n, v);
            out.form[std::string_view("qwer").find(k[5])] = *s;
        } else if (k.size() == 9 && k.starts_with("evolved.") && std::string_view("qwer").find(k[8]) != std::string_view::npos) {  // [fin-kits] evolved.q = <a skill>
            const SkillDef* s = find_skill(v);
            if (!s) return std::format("line {}: unknown skill '{}'", n, v);
            out.evolved[std::string_view("qwer").find(k[8])] = *s;
        } else if (k.size() == 10 && (k.starts_with("evolved2.") || k.starts_with("evolved3.")) && std::string_view("qwer").find(k[9]) != std::string_view::npos) {
            // [U-734] evolved2.q = <a skill>, or the evolution before it in this file (evolved.q, evolved2.q): a copy of it as written so far
            const std::size_t key = std::string_view("qwer").find(k[9]), step = std::size_t(k[7] - '0');
            const SkillDef* s = v == std::format("evolved.{}", k[9]) ? &out.evolved[key] : step == 3 && v == std::format("evolved2.{}", k[9]) ? &out.evolved_more[key * 2] : find_skill(v);
            if (!s) return std::format("line {}: unknown skill '{}'", n, v);
            if (s->kind == SkillKind::None) return std::format("line {}: write {} above this line", n, v);
            out.evolved_more[key * 2 + step - 2] = *s;
        } else if (k == "form.size") {  // [U-614] + % model size in the form
            std::int32_t x = out.form_size / 100;
            ok = number(x, 1);
            out.form_size = std::clamp(x, -50, 300) * 100;
        } else if (k == "form.look") {  // [U-614] another champion's model in the form (empty = its own form_ animations)
            out.form_look = v.empty() ? std::string_view{} : keep(v);
        } else if (k == "form.stats") {  // [U-614] form.stats = attack +20% defence 15 (up to 3)
            out.form_stats = {};
            std::istringstream ws{std::string(v)};
            std::string stat, val;
            for (std::size_t i = 0; ws >> stat >> val; ++i) {
                if (i >= out.form_stats.size()) return std::format("line {}: max 3 form stats", n);
                SkillDef::Learned& l = out.form_stats[i];
                for (int s = 0; s < int(StatKey::Count); ++s)
                    if (stat == kStatKeyNames[s]) l.key = StatKey(s);
                if (l.key == StatKey::Count) return std::format("line {}: unknown stat '{}'", n, stat);
                l.pct = !val.empty() && val.back() == '%';
                const std::optional<NumExpr> e = parse_num_expr(l.pct ? val.substr(0, val.size() - 1) : val);
                if (!e) return std::format("line {}: '{}' is not a number", n, val);
                l.base = std::int32_t(std::llround(std::clamp(e->v, -100'000.0, 100'000.0) * 100));  // (100 = 1 point / 1 %)
            }
        } else if (k == "coin_last_hit" || k == "coin_takedown" || k == "xp_pct" || k == "xp_keep_pct") {  // [U-614]
            std::int32_t x = k == "coin_last_hit" ? out.coin_last_hit : k == "coin_takedown" ? out.coin_takedown : k == "xp_pct" ? out.xp_pct : out.xp_keep_pct;
            ok = number(x, 1);
            (k == "coin_last_hit" ? out.coin_last_hit : k == "coin_takedown" ? out.coin_takedown : k == "xp_pct" ? out.xp_pct : out.xp_keep_pct) =
                std::int16_t(std::clamp(x, k == "xp_pct" ? -90 : 0, k == "xp_keep_pct" ? 100 : 1'000));
        } else if (k == "coin_name") {  // [U-614] what its own currency is called
            out.coin_name = keep(v.substr(0, 24));
        } else if (k.starts_with("own.")) {  // [U-614] its own resource rules: own.per_cast = 10, own.at_full = 1 …
            const std::string f = k.substr(4);
            ChampionDef::OwnResource& o = out.own;
            std::int32_t x = 0;
            if (f == "per_cast") ok = decimal(o.per_cast);
            else if (f == "per_auto") ok = decimal(o.per_auto);
            else if (f == "per_skill_hit") ok = decimal(o.per_skill_hit);
            else if (f == "per_takedown") ok = decimal(o.per_takedown);
            else if (f == "decay") ok = decimal(o.decay);
            else if (!number(x, 1)) return std::format("line {}: '{}' is not a valid number", n, v);
            else if (f == "decay_ms") o.decay_ms = std::clamp(x, 0, 60'000);
            else if (f == "at_full") o.at_full = std::uint8_t(std::clamp(x, 0, 3));
            else if (f == "full_pct") o.full_pct = std::int16_t(std::clamp(x, 0, 1'000));
            else if (f == "full_ms") o.full_ms = std::clamp(x, 0, 60'000);
            else if (f == "high_from") o.high_from = std::int16_t(std::clamp(x, 0, 100));
            else if (f == "high_pct") o.high_pct = std::int16_t(std::clamp(x, 0, 1'000));
            else return std::format("line {}: unknown key '{}'", n, k);
        } else if (k == "resource_max") ok = number(out.res_max, 100);
        else if (k == "resource_regen") ok = number(out.res_regen, 100);
        else if (k == "hp_per_level") ok = number(out.hp_lvl, 100);
        else if (k == "attack_per_level") ok = number(out.attack_lvl, 100);
        else if (k.size() == 2 && k[0] == 'q' && k[1] >= '1' && k[1] <= '6') {  // the Q options q1 … q6 (names of existing Q skills)
            const bool known = std::ranges::any_of(q_options(), [&](const SkillDef& q) { return q.name == v; });
            if (!known) return std::format("line {}: '{}' is not a Q option", n, v);
            out.q_pool[std::size_t(k[1] - '1')] = keep(v);
        } else if (k.starts_with("model.")) {  // [U-460] read by tools/art/make_models.py: it builds models3d/<id>.glb (the 3D body); the game reads nothing of it
        } else if (k.starts_with("autos.") || (k.size() > 7 && k.starts_with("autos") && k[5] >= '2' && k[5] <= '4' && k[6] == '.')) {
            // [U-217][U-393] autoattack shape; [U-614] autos2. … autos4. = the other autoattack modes (a skill or empty ammo switches)
            const int mode = k[5] == '.' ? 1 : k[5] - '0';
            AutoAttackDef& ad = mode == 1 ? out.autos : out.auto_modes[std::size_t(mode - 2)];
            if (mode > 1 && out.modes < mode) {  // a new mode starts as a copy of the first one
                for (int m = out.modes; m < mode; ++m) out.auto_modes[std::size_t(m - 1)] = out.autos;
                out.modes = std::uint8_t(mode);
            }
            const std::string f = k.substr(mode == 1 ? 6 : 7);
            std::int32_t x = 0;
            if (f == "shape") {
                const int e = enum_of(kShapes, v);
                if (e < 0) return std::format("line {}: shape must be Single / Splash / Line / Chain", n);
                ad.shape = AutoShape(e);
            } else if (f == "sub" || f == "sub2") {  // [U-614] the element of the autoattack (Usual / None = the champion's own)
                const int e = enum_of(kSubs, v);
                if (e < 0 && v != "Usual" && v != "None") return std::format("line {}: unknown sub-element '{}'", n, v);
                (f == "sub" ? ad.sub : ad.sub2) = std::uint8_t(e < 0 ? 255 : e);
            } else if (!number(x, 1)) return std::format("line {}: '{}' is not a valid number", n, v);
            else if (f == "move_while_attacking") ad.move_while_attacking = x != 0;
            else if (f == "hits_walls") ad.hits_walls = x != 0;
            else if (f == "hits_bushes") ad.hits_bushes = x != 0;  // [U-614]
            else if (f == "from_water") ad.from_water = std::uint8_t(std::clamp(x, 0, 2));  // [U-650]
            else if (f == "wall_pct") ad.wall_pct = std::int16_t(std::clamp(x, 0, 1000));
            else if (f == "splash_radius") ad.splash_radius = std::int16_t(std::clamp(x, 0, 1000));
            else if (f == "splash_pct") ad.splash_pct = std::int16_t(std::clamp(x, 0, 100));
            else if (f == "line_length") ad.line_length = std::int16_t(std::clamp(x, 0, 2000));
            else if (f == "chain_count") ad.chain_count = std::int8_t(std::clamp(x, 0, 10));
            else if (f == "chain_range") ad.chain_range = std::int16_t(std::clamp(x, 0, 2000));
            else if (f == "chain_pct") ad.chain_pct = std::int16_t(std::clamp(x, 0, 100));
            else if (f == "hits") ad.hits = std::uint8_t(std::clamp(x, 1, 10));  // [U-614]
            else if (f == "hit_pct") ad.hit_pct = std::int16_t(std::clamp(x, 0, 1000));
            else if (f == "hit_gap_ms") ad.hit_gap_ms = std::int16_t(std::clamp(x, 0, 2000));
            else if (f == "period_pct") ad.period_pct = std::int16_t(std::clamp(x, 10, 1000));
            else if (f == "sub2_pct") ad.sub2_pct = std::int16_t(std::clamp(x, 0, 100));
            else if (f == "pellets") ad.pellets = std::uint8_t(std::clamp(x, 0, 12));
            else if (f == "spread") ad.spread = std::int16_t(std::clamp(x, 0, 180));
            else if (f == "land_ms") ad.land_ms = std::int16_t(std::clamp(x, 0, 5000));
            else if (f == "land_radius") ad.land_radius = std::int16_t(std::clamp(x, 0, 1000));
            else if (f == "range_add") ad.range_add = std::int16_t(std::clamp(x, -1000, 2000));
            else if (f == "range_pct") ad.range_pct = std::int16_t(std::clamp(x, -90, 500));
            else if (f == "ammo") ad.ammo = std::uint8_t(std::clamp(x, 0, 200));
            else if (f.size() == 5 && f.starts_with("prog") && f[4] >= '1' && f[4] <= '4') ad.prog[std::size_t(f[4] - '1')] = std::int16_t(std::clamp(x, 0, 1000));  // [U-614] Smite-like
            else if (f == "prog_reset_ms") ad.prog_reset_ms = std::int16_t(std::clamp(x, 0, 10'000));
            else if (f == "windup_pct") ad.windup_pct = std::uint8_t(std::clamp(x, 0, 90));  // [U-765] (0 = the rule's default)
            else return std::format("line {}: unknown key '{}'", n, k);
        } else if (k.size() >= 6 && k.starts_with("combo") && k[5] >= '1' && k[5] <= '6' &&
                   (k.size() == 6 || k.substr(6) == ".keys" || k.substr(6) == ".window_ms" || k.substr(6) == ".any_order" || k.substr(6) == ".meet" ||
                    k.substr(6) == ".who" || k.substr(6) == ".level" || k.substr(6) == ".outcome" || k.substr(6) == ".label" || k.substr(6) == ".effect")) {
            // [U-579] a skill combination: combo1 = <a skill to start from>, combo1.keys = R W (in order), combo1.window_ms = 1500,
            // combo1.any_order = 1, then any skill field: combo1.kind = Burst, combo1.control = 1 …
            // [U-640][U-641] a combined ability (skills that MEET): combo4.meet = key W + skill Gale Push (2 or 3 parts: element Fire,
            // sub Lightning, kind Tornado, skill <name>, key W), combo4.who = own / ally / both, combo4.level = minimal / weak /
            // medium / strong, combo4.label = <its name>, combo4.effect = firestorm (kMixFxNames; default: the pair's), and with a
            // skill (combo4 = …, combo4.kind = …) its unique outcome: combo4.outcome = appears / replaces
            ChampionDef::Combo& cb = out.combos[std::size_t(k[5] - '1')];
            const std::string f = k.size() == 6 ? std::string() : k.substr(7);
            if (f == "meet") {
                cb.meet.parts = {};
                std::size_t at = 0, from = 0;
                const std::string all(v);
                while (from <= all.size()) {
                    const std::size_t plus = std::min(all.find('+', from), all.size());
                    const std::string piece = trim(all.substr(from, plus - from));
                    from = plus + 1;
                    if (piece.empty()) continue;
                    const std::size_t sp = piece.find(' ');
                    const std::string by = piece.substr(0, sp), val = sp == std::string::npos ? std::string() : trim(piece.substr(sp + 1));
                    const int b = enum_of(kMixByNames, by);
                    if (b <= 0 || at >= cb.meet.parts.size()) return std::format("line {}: meet = 2 or 3 parts: element X / sub X / kind X / skill <name> / key Q … G, joined by +", n);
                    MixPart& p = cb.meet.parts[at++];
                    p.by = MixBy(b);
                    const int e = p.by == MixBy::Element ? enum_of(kElements, val) : p.by == MixBy::Sub ? enum_of(kSubs, val) : p.by == MixBy::Kind ? enum_of(kKinds, val)
                                : p.by == MixBy::Key && val.size() == 1 ? int(std::string_view("pqwertyfg").find(char(std::tolower(static_cast<unsigned char>(val[0])))))
                                                                         : p.by == MixBy::Skill && good_name(val) ? 0 : -1;
                    if (e < 0 || (p.by == MixBy::Element && e == int(Element::None)) || (p.by == MixBy::Key && e == 0) || (p.by == MixBy::Kind && e == 0))
                        return std::format("line {}: unknown part '{}'", n, piece);
                    p.value = std::uint8_t(e);
                    if (p.by == MixBy::Skill) p.skill = keep(val);
                }
                if (at < 2) return std::format("line {}: a combined ability needs 2 or 3 parts", n);
            } else if (f == "who") {
                constexpr std::string_view kWho[] = {"", "ally", "own", "both"};
                const int e = enum_of(kWho, v);
                if (e <= 0) return std::format("line {}: who = ally / own / both", n);
                cb.meet.who = std::uint8_t(e);
            } else if (f == "level") {
                const int e = enum_of(kMixLevelNames, v);
                if (e < 0) return std::format("line {}: level = minimal / weak / medium / strong", n);
                cb.meet.level = MixLevel(e);
            } else if (f == "outcome") {
                if (v != "appears" && v != "replaces") return std::format("line {}: outcome = appears / replaces", n);
                cb.meet.outcome = v == "replaces" ? 1 : 0;
            } else if (f == "label") {
                if (!v.empty() && !good_name(v)) return std::format("line {}: names: letters, digits, space ' _ - (max 24)", n);
                cb.meet.name = v.empty() ? std::string_view{} : keep(v);
            } else if (f == "effect") {
                const int e = enum_of(kMixFxNames, v);
                if (e < 0) return std::format("line {}: unknown effect '{}'", n, v);
                cb.meet.fx = MixFx(e);
            } else if (f.empty()) {
                const SkillDef* s = find_skill(v);
                if (!s) return std::format("line {}: unknown skill '{}'", n, v);
                cb.skill = *s;
            } else if (f == "keys") {
                cb.keys = {};
                std::size_t at = 0;
                for (char ch : v) {
                    if (ch == ' ' || ch == ',' || ch == '+') continue;
                    const auto pos = std::string_view("pqwertyfg").find(char(std::tolower(static_cast<unsigned char>(ch))));
                    if (pos == std::string_view::npos || pos == 0 || at >= cb.keys.size())
                        return std::format("line {}: keys = 2 or 3 of Q W E R T Y F G (the order they are pressed in)", n);
                    cb.keys[at++] = std::uint8_t(pos);  // (the Slot number: Q 1 … G 8)
                }
                if (at < 2) return std::format("line {}: a combination needs 2 or 3 keys", n);
            } else if (f == "window_ms") {
                std::int32_t x = cb.window_ms;
                ok = number(x, 1);
                cb.window_ms = std::clamp(x, 50, 10'000);
            } else {
                std::int32_t x = 0;
                ok = number(x, 1);
                cb.any_order = x != 0;
            }
        } else if (k.size() == 5 && k.starts_with("part") && k[4] >= '1' && k[4] <= '4') {  // [U-734] part1 = <a skill> (its key and time stay)
            const SkillDef* s = find_skill(v);
            if (!s) return std::format("line {}: unknown skill '{}'", n, v);
            SkillDef& pt = out.parts[std::size_t(k[4] - '1')];
            const SkillDef was = pt;
            pt = *s;
            pt.part_key = was.part_key, pt.part_at_ms = was.part_at_ms, pt.part_from = was.part_from;
        } else if (k.size() > 6 && k.starts_with("part") && k[4] >= '1' && k[4] <= '4' && k[5] == '.' &&
                   (k.substr(6) == "key" || k.substr(6) == "at_ms" || k.substr(6) == "from")) {
            // [U-734] a part's phase: part1.key = W (the key whose cast sets it off), part1.at_ms = 400 (after that cast), part1.from = caster / aim
            SkillDef& pt = out.parts[std::size_t(k[4] - '1')];
            const std::string f = k.substr(6);
            std::int32_t x = 0;
            if (f == "key") {
                const std::size_t at = v.size() == 1 ? kKeyLetters.find(char(std::toupper(static_cast<unsigned char>(v[0])))) : std::string_view::npos;
                if (at == std::string_view::npos) return std::format("line {}: {} = one of P Q W E R T Y F G", n, k);
                pt.part_key = std::uint8_t(at + 1);
            } else if (f == "from") {
                if (v != "caster" && v != "aim") return std::format("line {}: {} = caster / aim", n, k);
                pt.part_from = v == "aim" ? 1 : 0;
            } else if (!number(x, 1)) {
                return std::format("line {}: '{}' is not a valid number", n, v);
            } else {
                pt.part_at_ms = std::clamp(x, 0, 30'000);
            }
        } else if (SkillDef* skp = skill_line_of(k, out)) {
            // [U-415] ANY field of a skill: w.dmg = 80, w.kind = Cone, w.cc = Stun, w.desc = …, w.casts = 3 …
            SkillDef& sk = *skp;
            const std::string f = k.substr(k.starts_with("form.") ? 7 : k.starts_with("evolved.") ? 10  // ([fin-kits] evolved.q.<field>)
                                           : k.starts_with("evolved2.") || k.starts_with("evolved3.") ? 11 : k.find('.') + 1);  // ([U-734] evolved2.q.<field>)
            std::int32_t x = 0;
            auto num = [&](auto& field, long long lo, long long hi) {  // [U-482] relative to the field's current value
                const std::optional<NumExpr> e = parse_num_expr(v);
                if (!e) return false;
                field = static_cast<std::remove_reference_t<decltype(field)>>(std::clamp<long long>(apply_num_expr(*e, std::int64_t(field), 1), lo, hi));
                return true;
            };
            // [U-459][U-763] one look key (vis.<key>) on a look — the skill's own or a cast stage's: its bit (kLook…), 0 = no look key;
            // a bad number: ok = false, a bad colour: bad_colour
            bool bad_colour = false;
            const auto look_key = [&](SkillDef::Visual& vs, std::string_view g) -> std::uint16_t {
                if (g == "colour") {  // vis.colour = ff3020
                    std::uint32_t c = 0;
                    const auto res = std::from_chars(v.data(), v.data() + v.size(), c, 16);
                    if (res.ec != std::errc{} || c > 0xffffff) bad_colour = true;
                    else vs.colour = c;
                    return kLookColour;
                }
                if (g == "sheet") {  // [U-510] a picture on the hitbox: skills/<file>
                    vs.sheet = keep(v);
                    return kLookSheet;
                }
                const auto n_of = [&](auto& field, long long lo, long long hi, std::uint16_t bit) -> std::uint16_t {
                    ok = num(field, lo, hi);
                    return bit;
                };
                if (g == "fill") return n_of(vs.fill, 0, 255, kLookFill);
                if (g == "glow") return n_of(vs.glow, 0, 255, kLookGlow);
                if (g == "trail") return n_of(vs.trail, 0, 11, kLookTrail);
                if (g == "flash") return n_of(vs.flash, 0, 1, kLookFlash);
                if (g == "particles") return n_of(vs.particles, 0, 40, kLookParticles);
                if (g == "mark_ms") return n_of(vs.mark_ms, 0, 30'000, kLookMarkMs);
                if (g == "size") return n_of(vs.size_pct, 10, 400, kLookSize);  // [U-538] how big it looks, %
                if (g == "frames") return n_of(vs.frames, 1, 64, kLookFrames);
                if (g == "fps") return n_of(vs.fps, 1, 60, kLookFps);
                if (g == "mode") return n_of(vs.mode, 0, 2, kLookMode);
                return 0;
            };
            if (f == "name") {
                if (!good_name(v)) return std::format("line {}: skill names: letters, digits, space ' _ - (max 24)", n);
                sk.name = keep(v);
            } else if (f == "desc") sk.desc = keep(v);
            else if (f == "passive_desc") sk.passive_desc = keep(v);
            else if (f == "kind") {
                const int e = enum_of(kKinds, v);
                if (e < 0) return std::format("line {}: unknown skill kind '{}'", n, v);
                sk.kind = SkillKind(e);
            } else if (f == "sub") {
                const int e = enum_of(kSubs, v);
                if (e < 0) return std::format("line {}: unknown sub-element '{}'", n, v);
                sk.sub = SubElement(e);
            } else if (f == "popup") {  // [U-734] the look of its damage numbers
                const int e = enum_of(kPopupNames, v);
                if (e < 0) return std::format("line {}: popup = Usual / Small / Big / Quiet / None", n);
                sk.popup = std::uint8_t(e);
            } else if (f == "cc" || f == "cc2" || f == "self_cc" || f == "proc_cc" || f == "ally_cc" || f == "turn_cc") {  // ([U-456] cc2, [U-614] self_cc, [U-416] proc_cc, [sec-vision] ally_cc, [sec-roles] turn_cc)
                const int e = status_index(v);
                if (e < 0) return std::format("line {}: unknown status '{}'", n, v);
                (f == "cc" ? sk.cc : f == "cc2" ? sk.cc2 : f == "self_cc" ? sk.self_cc : f == "ally_cc" ? sk.ally_cc : f == "turn_cc" ? sk.turn_cc : sk.proc_cc) = v == "None" ? StatusKind::Count : StatusKind(e);
            } else if (f == "move") sk.move = v == "Free" ? CastMove::Free : v == "Slowed" ? CastMove::Slowed : CastMove::Rooted;
            else if (f == "aim") sk.aim = v == "Facing" ? Aim::Facing : Aim::Cursor;
            else if (f == "dmg") ok = num(sk.dmg, 0, 100'000);
            else if (f == "dmg_rank") ok = num(sk.dmg_rank, 0, 100'000);
            else if (f == "ep") ok = num(sk.ep, 0, 1'000);
            else if (f == "ad") ok = num(sk.ad, 0, 1'000);
            else if (f == "bonus_ad") ok = num(sk.bonus_ad, 0, 1'000);
            else if (f == "range") ok = num(sk.range, 0, 5'000);
            else if (f == "width") ok = num(sk.width, 0, 3'000);
            else if (f == "speed") ok = num(sk.speed, 0, 10'000);
            else if (f == "radius") ok = num(sk.radius, 0, 2'000);
            else if (f == "cast_ms") ok = num(sk.cast_ms, 0, 10'000);
            else if (f == "cd_ms") ok = num(sk.cd_ms, 0, 600'000);
            else if (f == "cd_rank") ok = num(sk.cd_rank, -100'000, 100'000);
            else if (f == "cost") ok = num(sk.cost, 0, 10'000);
            else if (f == "dur_ms") ok = num(sk.dur_ms, 0, 120'000);
            else if (f == "delay_ms") ok = num(sk.delay_ms, 0, 10'000);
            else if (f == "tick_ms") ok = num(sk.tick_ms, 50, 10'000);
            else if (f == "cc_ms") ok = num(sk.cc_ms, 0, 20'000);
            else if (f == "cc_val") ok = num(sk.cc_val, 0, 100'000);
            else if (f == "knock") ok = num(sk.knock, 0, 2'000);
            else if (f == "casts") ok = num(sk.casts, 1, 10);
            else if (f == "recast_ms") ok = num(sk.recast_ms, 0, 60'000);
            else if (f == "light") ok = num(sk.light, 0, 2'000);
            else if (f == "size_bonus") ok = num(sk.size_bonus, 0, 20'000);
            else if (f == "sweet_pct") ok = num(sk.sweet_pct, 0, 300);
            else if (f == "pct_current_hp") ok = num(sk.pct_current_hp, 0, 10'000);
            else if (f == "pct_max_hp") ok = num(sk.pct_max_hp, 0, 10'000);
            else if (f == "pct_missing_hp") ok = num(sk.pct_missing_hp, 0, 10'000);
            else if (f == "wall_thick") ok = num(sk.wall_thick, 0, 3);
            else if (f == "wall_level") ok = num(sk.wall_level, 0, 2);
            else if (f == "wall_hp") ok = num(sk.wall_hp, 0, 30'000);
            else if (f == "wall_hp_rank") ok = num(sk.wall_hp_rank, 0, 30'000);
            else if (f == "wall_segs") ok = num(sk.wall_segs, 0, 20);
            else if (f == "control") ok = num(sk.control, 0, 2);
            else if (f == "sensed_target") ok = num(sk.sensed_target, -1, 1);  // [U-431]
            // [U-456] cast stages of a multicast: stage1.kind = Cone, stage2.width = 120, stage3.sweet_pct = 70 …
            else if (f.size() > 7 && f.starts_with("stage") && f[5] >= '1' && f[5] <= '3' && f[6] == '.') {
                SkillDef::CastStage& st = sk.stages[std::size_t(f[5] - '1')];
                const std::string g = f.substr(7);
                if (g == "kind") {
                    const int e = enum_of(kKinds, v);
                    if (e < 0) return std::format("line {}: unknown skill kind '{}'", n, v);
                    st.kind = SkillKind(e);
                } else if (g == "range") ok = num(st.range, 0, 5'000);
                else if (g == "width") ok = num(st.width, 0, 3'000);
                else if (g == "radius") ok = num(st.radius, 0, 2'000);
                else if (g == "dmg_pct") ok = num(st.dmg_pct, 0, 1'000);
                else if (g == "sweet_pct") ok = num(st.sweet_pct, -1, 300);
                else if (g == "geo" || g == "sweet_zone") {  // [U-461][U-462]
                    const std::string_view* names = g == "geo" ? kGeos : kZones;
                    const int cnt = g == "geo" ? int(std::size(kGeos)) : int(std::size(kZones));
                    int e = -1;
                    for (int i = 0; i < cnt; ++i)
                        if (names[i] == v) e = i;
                    if (e < 0) return std::format("line {}: unknown {} '{}'", n, g, v);
                    if (g == "geo") st.geo = Geo(e);
                    else st.sweet_zone = SweetZone(e);
                }
                else if (g == "inner") ok = num(st.inner, -1, 2'000);
                else if (g == "sweet_size") ok = num(st.sweet_size, 0, 100);
                else if (g == "cc") {  // [U-719] E4: this cast's own crowd control (stage1.cc = Disarm, stage1.cc_ms = 1000)
                    const int e = status_index(v);
                    if (e < 0 || v == "None") return std::format("line {}: unknown status '{}'", n, v);
                    st.cc = StatusKind(e);
                } else if (g == "cc_ms") ok = num(st.cc_ms, 0, 10'000);
                else if (g == "sheet" || g.starts_with("vis.")) {  // [U-763] this cast's own look: stage2.vis.glow = 200 ([U-639] stageN.sheet = stageN.vis.sheet)
                    const std::size_t si = std::size_t(f[5] - '1');
                    SkillDef::Visual now = look_over(sk.vis, sk.stage_vis[si], sk.stage_vis_set[si]);  // (a relative number: of the look it has now)
                    const std::uint16_t bit = look_key(now, g == "sheet" ? std::string_view(g) : std::string_view(g).substr(4));
                    if (!bit) return std::format("line {}: unknown key '{}'", n, k);
                    if (bad_colour) return std::format("line {}: a colour is 6 hex digits (ff3020)", n);
                    sk.stage_vis[si] = now, sk.stage_vis_set[si] |= bit;
                } else return std::format("line {}: unknown key '{}'", n, k);
            }
            // [U-470] growth per rank of any number
            else if (f == "cc_ms_rank") ok = num(sk.cc_ms_rank, -20'000, 20'000);
            else if (f == "cc_val_rank") ok = num(sk.cc_val_rank, -100'000, 100'000);
            else if (f == "dur_ms_rank") ok = num(sk.dur_ms_rank, -120'000, 120'000);
            else if (f == "range_rank") ok = num(sk.range_rank, -5'000, 5'000);
            else if (f == "width_rank") ok = num(sk.width_rank, -3'000, 3'000);
            else if (f == "radius_rank") ok = num(sk.radius_rank, -2'000, 2'000);
            else if (f == "knock_rank") ok = num(sk.knock_rank, -2'000, 2'000);
            else if (f == "cost_rank") ok = num(sk.cost_rank, -10'000, 10'000);
            // [U-468] while learned: e.learned.omnivamp = 1600, e.learned_rank.omnivamp = 200 (names: kStatKeyNames)
            else if (f.starts_with("learned.") || f.starts_with("learned_rank.")) {
                const bool per = f.starts_with("learned_rank.");
                const std::string stat = f.substr(per ? 13 : 8);
                int key = -1;
                for (int i = 0; i < int(StatKey::Count); ++i)
                    if (stat == kStatKeyNames[i]) key = i;
                if (key < 0) return std::format("line {}: unknown stat '{}'", n, stat);
                SkillDef::Learned* slot = nullptr;
                for (auto& l : sk.learned)
                    if (l.key == StatKey(key) || (!slot && l.key == StatKey::Count)) slot = l.key == StatKey(key) ? &l : slot ? slot : &l;
                for (auto& l : sk.learned)
                    if (l.key == StatKey(key)) slot = &l;
                if (!slot) return std::format("line {}: max 3 learned stats per skill", n);
                slot->key = StatKey(key);
                if (!v.empty() && v.back() == '%') {  // [U-482] "+30%" = 30 % more of that stat (not of this line's old value)
                    const std::optional<NumExpr> e = parse_num_expr(v.substr(0, v.size() - 1));
                    if (!e) return std::format("line {}: '{}' is not a percentage", n, v);
                    slot->pct = true;
                    (per ? slot->per_rank : slot->base) = std::int32_t(std::llround(std::clamp(e->v, -1000.0, 1000.0) * 100));
                } else {
                    ok = per ? num(slot->per_rank, -100'000, 100'000) : num(slot->base, -100'000, 100'000);
                }
            }
            else if (f == "geo" || f == "sweet_zone") {  // [U-461][U-462] shape rule / where the sweet spot is
                const std::string_view* names = f == "geo" ? kGeos : kZones;
                const int cnt = f == "geo" ? int(std::size(kGeos)) : int(std::size(kZones));
                int e = -1;
                for (int i = 0; i < cnt; ++i)
                    if (names[i] == v) e = i;
                if (e < 0) return std::format("line {}: unknown {} '{}'", n, f, v);
                if (f == "geo") sk.geo = Geo(e);
                else sk.sweet_zone = SweetZone(e);
            }
            else if (f == "hits" || f == "dash_units" || f == "dash_terrain") {
                // [U-311][U-472] which units it can hit: hits = Minion SiegeMinion SuperMinion (empty = all)
                // [U-618] which units a dash goes through: dash_units = Minion Champion (empty = none); what it goes over: dash_terrain = Walls Trees Cliffs
                constexpr std::string_view kLayers[] = {"Cliffs", "Trees", "Walls"};  // kCollTerrain, kCollTree, kCollWall
                const bool terrain = f == "dash_terrain";
                int bits = 0;
                std::string word;
                std::istringstream ws(std::string{v});
                while (ws >> word) {
                    if (!word.empty() && word.back() == ',') word.pop_back();
                    const int e = terrain ? enum_of(kLayers, word) : enum_of(kUnitCats, word);
                    if (e < 0)
                        return terrain ? std::format("line {}: unknown terrain '{}' (Cliffs Trees Walls)", n, word)
                                       : std::format("line {}: unknown unit kind '{}' (Champion Minion SiegeMinion SuperMinion Monster EpicMonster Turret Inhibitor Shrine)", n, word);
                    bits |= 1 << e;
                }
                if (f == "hits") sk.hits = std::uint16_t(bits);
                else if (terrain) sk.dash_terrain = std::int8_t(bits);
                else sk.dash_units = std::int16_t(bits);
            }
            else if (f == "inner") ok = num(sk.inner, 0, 2'000);
            else if (f == "ap") ok = num(sk.ap, 0, 1'000);        // [U-475] % of ability power
            else if (f == "dmg_type") {  // [U-492] Normal / True / Absolute
                if (v == "Normal") sk.dmg_type = 0;
                else if (v == "True") sk.dmg_type = 1;
                else if (v == "Absolute") sk.dmg_type = 2;
                else return std::format("line {}: dmg_type = Normal / True / Absolute", n);
            }
            else if (f == "true_pct") ok = num(sk.true_pct, 0, 100);
            else if (f == "scepter_dmg_pct") ok = num(sk.scepter_dmg_pct, 0, 500);  // [U-478]
            else if (f == "scepter_cd_pct") ok = num(sk.scepter_cd_pct, 0, 90);
            else if (f == "dispel") ok = num(sk.dispel, 0, 2);   // [U-476] 1 basic, 2 strong
            else if (f == "sweet_size") ok = num(sk.sweet_size, 0, 100);
            else if (f == "tether_ms") ok = num(sk.tether_ms, 0, 10'000);  // [U-456] chains
            else if (f == "tether_radius") ok = num(sk.tether_radius, 0, 3'000);
            else if (f == "pull") ok = num(sk.pull, 0, 3'000);
            else if (f == "cc2_ms") ok = num(sk.cc2_ms, 0, 20'000);
            else if (f == "buff_attack_pct") ok = num(sk.buff_attack_pct, 0, 500);  // [U-456] Transform
            else if (f == "buff_heal_pct") ok = num(sk.buff_heal_pct, 0, 500);
            // [U-459] the look on the exact hitbox: vis.colour = ff3020, vis.glow / fill / particles 0..255, trail 0..11 … ([U-763] look_key)
            else if (f.starts_with("vis.") && look_key(sk.vis, std::string_view(f).substr(4))) {
                if (bad_colour) return std::format("line {}: a colour is 6 hex digits (ff3020)", n);
            }
            else if (f == "sweet_from") ok = num(sk.sweet_from, 0, 100);       // [U-510]
            else if (f == "key_loop_ms") ok = num(sk.key_loop_ms, 0, 60'000);
            else if (f == "key_count") ok = num(sk.nkeys, 0, 6);  // [U-707] fewer keys than the copied skill had (the maker's "Remove the last key")
            else if (f == "look.key_count") ok = num(sk.look_nkeys, 0, 6);  // [U-726] the look script's
            else if ((f.size() == 4 && f.starts_with("key") && f[3] >= '1' && f[3] <= '6') ||
                     (f.size() == 9 && f.starts_with("look.key") && f[8] >= '1' && f[8] <= '6')) {  // w.key1 = at size length turn forward
                const bool look = f.starts_with("look.");  // [U-726] look.key1: the look script's keys (on top of the hitbox)
                std::istringstream ws{std::string(v)};
                int at = 0, size = 100, len = 100, rot = 0, fwd = 0;
                if (!(ws >> at >> size)) return std::format("line {}: write at% size% [length%] [turn] [forward]", n);
                len = size;
                ws >> len >> rot >> fwd;
                const std::size_t ki = std::size_t(std::clamp(f.back() - '1', 0, 5));  // (1 … 6, checked above)
                (look ? sk.look_keys : sk.keys)[ki] = {std::uint8_t(std::clamp(at, 0, 100)), std::int16_t(std::clamp(size, 0, 1000)), std::int16_t(std::clamp(len, 0, 1000)),
                                                       std::int16_t(std::clamp(rot, -3600, 3600)), std::int16_t(std::clamp(fwd, -3000, 3000))};
                std::uint8_t& nk = look ? sk.look_nkeys : sk.nkeys;
                nk = std::uint8_t(std::max<int>(nk, int(ki) + 1));
            }
            else if (f == "script" || f == "look.script") {  // [U-726] a named script for the hitbox / the look: script = grows
                const NamedScript* ns = named_script(v);
                if (!ns) return std::format("line {}: {} = grows / shrinks / sweeps / pulses / appears", n, f);
                const bool look = f == "look.script";
                std::ranges::copy(ns->keys, (look ? sk.look_keys : sk.keys).begin());
                (look ? sk.look_nkeys : sk.nkeys) = ns->n;
                if (ns->loop_ms > 0) sk.key_loop_ms = ns->loop_ms;  // (one clock for the look and the hitbox)
            }
            else if (f == "poly") {  // w.poly = 100,0 40,60 -80,60 … (forward,side in % of the radius, at most 12 corners)
                std::istringstream ws{std::string(v)};
                std::string pt;
                sk.npoly = 0;
                while (ws >> pt && sk.npoly + 1 < sk.poly.size()) {
                    const auto cm = pt.find(',');
                    if (cm == std::string::npos) return std::format("line {}: corners are forward,side", n);
                    sk.poly[sk.npoly++] = std::int8_t(std::clamp(std::atoi(pt.c_str()), -127, 127));
                    sk.poly[sk.npoly++] = std::int8_t(std::clamp(std::atoi(pt.c_str() + cm + 1), -127, 127));
                }
            }
            else if (f == "needs") {  // [U-510] what it relies on: needs = Mud Earth … (kNeedNames)
                sk.needs = 0;
                std::string word;
                std::istringstream ws{std::string(v)};
                while (ws >> word) {
                    const int e = enum_of(kNeedNames, word);
                    if (e < 0) return std::format("line {}: unknown need '{}' (Earth Water Mud Rock Ice Lava Tree Night Day Metal Fire)", n, word);
                    sk.needs |= std::uint16_t(1u << e);
                }
            }
            else if (f == "needs_range") ok = num(sk.needs_range, 32, 3'000);
            else if (f == "light_ms") ok = num(sk.light_ms, 0, 60'000);
            else if (const int st = read_stack_key(sk.stack, f, v)) {  // [U-739] same_source other_source max_stacks source_is values
                if (st == 2)
                    return std::format("line {}: {} = {}", n, k, f == "max_stacks" ? "0 … 99" : f == "source_is" ? "Usual / Unit / Skill"
                                                                : f == "values" ? "Usual / Add / Multiply / MultiplyPct / Diminishing"
                                                                                : "Usual / Refresh / Extend / Add / Strongest / Newest / First / Never");
            }
            else if (f == "cc_rule") {  // [U-524] (the older key: 1 adds the times = Extend, 2 starts the time again = Refresh)
                std::uint8_t c = 0;
                ok = num(c, 0, 2);
                if (ok && c) sk.stack.same = sk.stack.other = c == 1 ? Stack::Extend : Stack::Refresh;
            }
            else if (f == "sleep_delay_ms") ok = num(sk.sleep_delay_ms, 0, 8'000);
            else if (f == "drowsy_slow") ok = num(sk.drowsy_slow, 0, 95);
            else if (f == "grapple") ok = num(sk.grapple, 0, 3);
            else if (f == "grapple_speed") ok = num(sk.grapple_speed, 100, 6'000);
            else if (f == "pin_range") ok = num(sk.pin_range, 0, 2'000);
            else if (f == "dent") ok = num(sk.dent, 0, 2);  // [U-352]
            else if (f == "surf") ok = num(sk.surf, 0, 1);  // [U-556]
            else if (f == "follow") ok = num(sk.follow, 0, 1);
            else if (f == "twist") ok = num(sk.twist, -360, 360);  // [U-561]
            else if (f == "twist_in") ok = num(sk.twist_in, 0, 400);
            else if (f == "pin_ms") ok = num(sk.wall_cc_ms, 0, 10'000);  // ([U-614] the pin ends in the wall slam)
            else if (f == "cc_sweet_only") ok = num(sk.cc_sweet_only, 0, 1);  // [U-539]
            else if (f == "shield_break") ok = num(sk.shield_break, 0, 100);    // [U-612]
            else if (f == "pull_to") ok = num(sk.pull_to, 0, 3);                // [U-600] ([U-614] 3 = a flip over me)
            else if (f == "drop_ms") ok = num(sk.drop_ms, 0, 120'000);          // [U-599] things left on the ground
            else if (f == "drop_refund_ms") ok = num(sk.drop_refund_ms, -1, 600'000);
            else if (f == "drop_radius") ok = num(sk.drop_radius, 8, 400);
            else if (f == "drop_pick") ok = num(sk.drop_pick, 0, 15);
            else if (f == "mark") ok = num(sk.mark, 0, 255);                    // [U-622]
            else if (f == "mark_use") ok = num(sk.mark_use, 0, 255);
            else if (f == "mark_ms") ok = num(sk.mark_ms, 0, 60'000);
            else if (f == "mark_dmg_pct") ok = num(sk.mark_dmg_pct, 0, 1'000);
            else if (f == "mark_dash") {  // [U-602] older key: the row {mark <its mark> : dash_to} (added after the last line)
                std::int32_t b = 0;
                ok = num(b, 0, 1);
                std::erase_if(old_rows, [&](const OldRow& r) { return r.sk == &sk && r.dash; });
                if (b) old_rows.push_back({&sk, true, StatusKind::Count});
            }
            else if (f.size() == 3 && f.starts_with("if") && f[2] >= '1' && f[2] <= '4') {  // [U-602] w.if1 = [not] <condition> [value] : <effect> [amount]
                if (v.empty() || v == "none") sk.conds[std::size_t(f[2] - '1')] = {};
                else if (const std::string err = parse_cond(v, sk.conds[std::size_t(f[2] - '1')]); !err.empty()) return std::format("line {}: {}", n, err);
            }
            else if (f == "scale") {  // [U-607] w.scale = moon 2.5 50
                if (const std::string err = parse_scale(v, sk); !err.empty()) return std::format("line {}: {}", n, err);
            }
            else if (f == "ground_mark") ok = num(sk.ground_mark, 0, 255);  // [U-603]
            else if (f == "ground_ms") ok = num(sk.ground_ms, 0, 600'000);
            else if (f == "ground_ms_rank") ok = num(sk.ground_ms_rank, -60'000, 60'000);
            else if (f == "ground_radius") ok = num(sk.ground_radius, 0, 2'000);
            else if (f == "stat1" || f == "stat2") {  // [U-614] w.stat1 = defence -20% 4000 [hit|self|steal] [x3]
                SkillDef::StatChange& c = sk.stat_changes[std::size_t(f[4] - '1')];
                std::istringstream ws{std::string(v)};
                std::string stat, val, word;
                std::int32_t ms = 0;
                if (!(ws >> stat >> val >> ms)) return std::format("line {}: write stat value[%] ms [hit|self|steal] [xN]", n);
                c = {};
                for (int i = 0; i < int(StatKey::Count); ++i)
                    if (stat == kStatKeyNames[i]) c.key = StatKey(i);
                if (c.key == StatKey::Count) return std::format("line {}: unknown stat '{}'", n, stat);
                c.pct = !val.empty() && val.back() == '%';
                const std::optional<NumExpr> e = parse_num_expr(c.pct ? val.substr(0, val.size() - 1) : val);
                if (!e) return std::format("line {}: '{}' is not a number", n, val);
                c.value = std::int32_t(std::llround(std::clamp(e->v, -100'000.0, 100'000.0) * 100));
                c.ms = std::clamp(ms, 0, 120'000);
                while (ws >> word)
                    if (word == "hit") c.how = 0;
                    else if (word == "self") c.how = 1;
                    else if (word == "steal") c.how = 2;
                    else if (word.size() > 1 && word[0] == 'x') c.stacks = std::uint8_t(std::clamp(std::atoi(word.c_str() + 1), 1, 50));
                    else return std::format("line {}: unknown word '{}' (hit, self, steal, xN)", n, word);
            }
            else if (f == "self_cc_ms") ok = num(sk.self_cc_ms, 0, 60'000);
            else if (f == "refund_ms") {  // [U-614] older key: the same as the cooldown reset of [U-621] (−1 = all of it)
                std::int32_t ms = 0;
                ok = num(ms, -1, 600'000);
                if (ok) sk.cd_reset_pct = std::int16_t(ms < 0 ? 100 : 0), sk.cd_reset_ms = std::max(0, ms), sk.cd_reset_if = sk.cd_reset_if ? sk.cd_reset_if : 1;
            } else if (f == "refund_on") {  // … 0 an enemy hit, 1 a champion hit, 2 a kill
                int on = 0;
                ok = num(on, 0, 2);
                if (ok) sk.cd_reset_if = std::uint8_t(on + 1);
            }
            else if (f == "auto_mode") ok = num(sk.auto_mode, 0, 5);            // [U-614] attacks / states / resources (coreB)
            else if (f == "auto_mode_ms") ok = num(sk.auto_mode_ms, 0, 120'000);
            else if (f == "proc_every") ok = num(sk.proc_every, 0, 20);
            else if (f == "proc_counts") ok = num(sk.proc_counts, 0, 3);
            else if (f == "proc_window_ms") ok = num(sk.proc_window_ms, 0, 60'000);
            else if (f == "proc_same_target") { std::int32_t b = 0; ok = num(b, 0, 1); sk.proc_same_target = b != 0; }
            else if (f == "empower_hits") ok = num(sk.empower_hits, 0, 20);
            else if (f == "empower_pct") ok = num(sk.empower_pct, 0, 1'000);
            else if (f == "empower_dmg") ok = num(sk.empower_dmg, 0, 10'000);
            else if (f == "empower_ms") ok = num(sk.empower_ms, 0, 60'000);
            else if (f == "empower_range") ok = num(sk.empower_range, 0, 1'000);
            else if (f == "empower_cc") { std::int32_t b = 0; ok = num(b, 0, 1); sk.empower_cc = b != 0; }
            else if (f == "empower_max") ok = num(sk.empower_max, 0, 9);
            else if (f == "charge_on") ok = num(sk.charge_on, 0, 31);
            else if (f == "charge_up_ms") ok = num(sk.charge_up_ms, 0, 10'000);
            else if (f == "charge_range_pct") ok = num(sk.charge_range_pct, 10, 1'000);
            else if (f == "charge_dmg_pct") ok = num(sk.charge_dmg_pct, 0, 1'000);
            else if (f == "charge_cc_full") { std::int32_t b = 0; ok = num(b, 0, 1); sk.charge_cc_full = b != 0; }
            else if (f == "empower_skills") ok = num(sk.empower_skills, 0, 10);
            else if (f == "empower_skill_pct") ok = num(sk.empower_skill_pct, 0, 1'000);
            else if (f == "empower_skill_size") ok = num(sk.empower_skill_size, 0, 500);
            else if (f == "empower_skill_ms") ok = num(sk.empower_skill_ms, 0, 60'000);
            else if (f == "empower_slots") ok = num(sk.empower_slots, 0, 511);
            else if (f.starts_with("isolated")) {  // [U-614] older keys: condition rows (after the last line)
                auto it = std::ranges::find(old_iso, &sk, &OldIso::sk);
                if (it == old_iso.end()) it = old_iso.insert(old_iso.end(), OldIso{&sk});
                if (f == "isolated") ok = num(it->mode, 0, 2);
                else if (f == "isolated_pct") ok = num(it->pct, 0, 1'000);
                else if (f == "isolated_range") ok = num(it->range, 0, 3'000);
                else if (f == "isolated_cc") ok = num(it->cc, 0, 1);
                else return std::format("line {}: unknown key '{}'", n, k);
            }
            else if (f == "true_sight") ok = num(sk.true_sight, 0, 3'000);
            else if (f == "true_sight_ms") ok = num(sk.true_sight_ms, 0, 120'000);
            else if (f == "reveal_ms") ok = num(sk.reveal_ms, 0, 60'000);
            // [sec-vision] [U-688] stealth, camouflage, ally camouflage, true sight shows, traps, the side of a point-and-click skill
            else if (f == "stealth") {  // 0 / none, 1 / invisible, 2 / camouflage
                sk.stealth = v == "invisible" ? 1 : v == "camouflage" ? 2 : v == "none" ? 0 : 255;
                if (sk.stealth == 255) ok = num(sk.stealth, 0, 2);
            }
            else if (f == "stealth_ms") ok = num(sk.stealth_ms, 0, 600'000);
            else if (f == "stealth_wait_ms") ok = num(sk.stealth_wait_ms, 0, 60'000);
            else if (f == "stealth_rules") ok = num(sk.stealth_rules, 0, 15);
            else if (f == "camo_r") ok = num(sk.camo_r, 0, 3'000);
            else if (f == "stealth_leap") ok = num(sk.stealth_leap, 0, 1'500);
            else if (f == "veil") ok = num(sk.veil, 0, 1);
            else if (f == "veil_haste") ok = num(sk.veil_haste, 0, 200);
            else if (f == "true_sight_sees") ok = num(sk.true_sight_sees, 0, 15);
            else if (f == "trap_arm_ms") ok = num(sk.trap_arm_ms, 0, 30'000);
            else if (f == "trap_hits") ok = num(sk.trap_hits, 0, 50);
            else if (f == "trap_limit") ok = num(sk.trap_limit, 0, 50);
            else if (f == "target_side") {  // -1 / auto, 0 / enemy, 1 / ally, 2 / both, 3 / self
                sk.target_side = v == "auto" ? -1 : v == "enemy" ? 0 : v == "ally" ? 1 : v == "both" ? 2 : v == "self" ? 3 : -2;
                if (sk.target_side == -2) ok = num(sk.target_side, -1, 3);
            }
            else if (f == "ally_cc_ms") ok = num(sk.ally_cc_ms, 0, 60'000);
            else if (f == "ally_cc_val") ok = num(sk.ally_cc_val, 0, 100'000);
            else if (f == "coins_on_kill") ok = num(sk.coins_on_kill, 0, 1'000);
            else if (f == "upgrade_cost") ok = num(sk.upgrade_cost, 0, 10'000);
            else if (f == "upgrade_max") ok = num(sk.upgrade_max, 0, 10);
            else if (f == "upgrade_pct") ok = num(sk.upgrade_pct, 0, 500);
            else if (f == "upgrade_cd_pct") ok = num(sk.upgrade_cd_pct, 0, 50);
            else if (f == "gold_give") ok = num(sk.gold_give, 0, 5'000);
            else if (f == "gold_own") { std::int32_t b = 0; ok = num(b, 0, 1); sk.gold_own = b != 0; }
            else if (f == "xp_on_hit") ok = num(sk.xp_on_hit, 0, 5'000);
            else if (f == "echo_pct") ok = num(sk.echo_pct, 0, 1'000);
            else if (f == "echo_ms") ok = num(sk.echo_ms, 0, 30'000);
            else if (f == "echo_pop") { std::int32_t b = 0; ok = num(b, 0, 1); sk.echo_pop = b != 0; }
            else if (f == "cuts_bushes") { std::int32_t b = 0; ok = num(b, 0, 1); sk.cuts_bushes = b != 0; }
            else if (f == "zone") ok = num(sk.zone, 0, 2);
            else if (f == "bush_ms") ok = num(sk.bush_ms, 0, 120'000);
            else if (f == "trap_ms") ok = num(sk.trap_ms, 0, 600'000);
            else if (f == "chance1" || f == "chance2") ok = num(sk.chances[std::size_t(f[6] - '1')].pct, 0, 100);  // [U-588] % chance …
            else if (f == "chance1_on" || f == "chance2_on") ok = num(sk.chances[std::size_t(f[6] - '1')].on, 0, kFxAll);  // … of these effects (kFx… bits)
            else if (f == "chance_off") ok = num(sk.chance_off, 0, 1);  // [U-591] chances not allowed: 0 never, 1 always
            else if (f == "unavoidable") ok = num(sk.unavoidable, 0, 100);  // [U-588] % of the damage that cannot be evaded
            else if (f == "crit") ok = num(sk.crit, 0, 2);            // [U-590] 0 can crit, 1 never, 2 only the sweet spot
            else if (f == "crit_pct") ok = num(sk.crit_pct, 0, 1'000);  // [U-590] its own crit damage % (0 = the caster's)
            // [U-614] coreA: movement / terrain / objects
            else if (f == "path_ms") ok = num(sk.path_ms, 0, 10'000);  // (the walked path is kept 10 s)
            else if (f == "path_use") ok = num(sk.path_use, 0, 2);
            else if (f == "trail_ms") ok = num(sk.trail_ms, 0, 60'000);
            else if (f == "no_dash") ok = num(sk.no_dash, 0, 31);
            else if (f == "drop_fly_ms") ok = num(sk.drop_fly_ms, 0, 10'000);
            else if (f == "drop_ahead") ok = num(sk.drop_ahead, -2'000, 2'000);
            else if (f == "drop_buff") {
                const int e2 = status_index(v);
                if (e2 < 0) return std::format("line {}: unknown status '{}'", n, v);
                sk.drop_buff = v == "None" ? StatusKind::Count : StatusKind(e2);
            }
            else if (f == "drop_buff_ms") ok = num(sk.drop_buff_ms, 0, 60'000);
            else if (f == "drop_buff_val") ok = num(sk.drop_buff_val, 0, 100'000);
            else if (f == "hold_ms" || f == "hold_pct" || f == "hold_max") {  // [U-614] older keys: holding = empowered autoattacks
                ok = f == "hold_ms" ? num(sk.empower_ms, 0, 120'000) : f == "hold_pct" ? num(sk.empower_pct, 0, 1'000) : num(sk.empower_max, 1, 9);
                if (sk.empower_hits == 0) sk.empower_hits = 1;
            }
            else if (f == "knock_from") ok = num(sk.knock_from, 0, 2);
            else if (f == "carry_ms") ok = num(sk.carry_ms, 0, 10'000);
            else if (f == "kick") ok = num(sk.kick, 0, 3'000);
            else if (f == "kick_pct") ok = num(sk.kick_pct, 0, 1'000);
            else if (f == "kick_up_ms") ok = num(sk.kick_up_ms, 0, 5'000);
            else if (f == "kick_bodies") ok = num(sk.kick_bodies, 0, 3);
            else if (f == "wall_cc") {
                const int e2 = status_index(v);
                if (e2 < 0) return std::format("line {}: unknown crowd control '{}'", n, v);
                sk.wall_cc = v == "None" ? StatusKind::Count : StatusKind(e2);
            }
            else if (f == "wall_cc_ms") ok = num(sk.wall_cc_ms, 0, 10'000);
            else if (f == "wall_dmg_pct") ok = num(sk.wall_dmg_pct, 0, 1'000);
            else if (f == "barrier") ok = num(sk.barrier, 0, 2);
            else if (f == "barrier_blocks") ok = num(sk.barrier_blocks, 0, 15);
            else if (f == "barrier_elems") ok = num(sk.barrier_elems, 0, 31);
            else if (f == "pass_walls") ok = num(sk.pass_walls, 0, 31);
            else if (f == "phase_ms") ok = num(sk.phase_ms, 0, 30'000);
            else if (f == "wall_hit_pct") ok = num(sk.wall_hit_pct, 0, 2'000);
            else if (f == "summon") ok = num(sk.summon, 0, 8);
            else if (f == "summon_look") {  // ([fin-kits] 16 … 18: soldier, tentacle, sapling) [avl-b3] [U-719] any index of World kMobNameList (it
                // was held to 18 before: a higher number became a sapling), or its name (summon_look = Fang)
                const auto it = std::ranges::find(kMobNameList, v);
                if (it != std::end(kMobNameList) && it != std::begin(kMobNameList)) sk.summon_look = std::uint8_t(it - std::begin(kMobNameList));
                else ok = num(sk.summon_look, 0, int(std::size(kMobNameList)) - 1);
            }
            else if (f == "summon_ms") ok = num(sk.summon_ms, 0, 120'000);
            else if (f == "summon_hp") ok = num(sk.summon_hp, 0, 100'000);
            else if (f == "summon_atk") ok = num(sk.summon_atk, 0, 10'000);
            else if (f == "summon_pct") ok = num(sk.summon_pct, 1, 200);
            else if (f == "clone") ok = num(sk.clone, 0, 1);
            else if (f == "ball") ok = num(sk.ball, 0, 7);
            else if (f == "ground_elem") ok = num(sk.ground_elem, 0, 1);
            else if (f == "ground_elem_ms") ok = num(sk.ground_elem_ms, 0, 60'000);
            else if (f == "vanish_ms") ok = num(sk.vanish_ms, 0, 10'000);
            else if (f == "vanish_range") ok = num(sk.vanish_range, 0, 3'000);
            else if (f == "enter") ok = num(sk.enter, 0, 3);
            else if (f == "revive") ok = num(sk.revive, 0, 3);  // ([sec-roles] 3: alive, rising)
            else if (f == "revive_ms") ok = num(sk.revive_ms, 0, 30'000);
            else if (f == "revive_hp_pct") ok = num(sk.revive_hp_pct, 1, 100);
            // [U-614] Dota-like / Smite-like sections (worker dota)
            else if (f == "steal") ok = num(sk.steal, 0, 4);
            else if (f == "steal_to") ok = num(sk.steal_to, 0, 9);
            else if (f == "steal_ms") ok = num(sk.steal_ms, 0, 600'000);
            else if (f == "steal_once") ok = num(sk.steal_once, 0, 1);  // [U-614]
            else if (f == "roll_lo") ok = num(sk.roll_lo, 0, 1'000);
            else if (f == "roll_hi") ok = num(sk.roll_hi, 0, 1'000);
            else if (f == "roll_cc") ok = num(sk.roll_cc, 0, 2);
            else if (f == "multicast_pct") ok = num(sk.multicast_pct, 0, 100);
            else if (f == "multicast_max") ok = num(sk.multicast_max, 0, 5);
            else if (f == "immune_ms") ok = num(sk.immune_ms, 0, 30'000);
            else if (f == "immune_less_ms") ok = num(sk.immune_less_ms, 0, 30'000);
            else if (f == "immune_min_ms") ok = num(sk.immune_min_ms, 0, 30'000);
            else if (f == "attach") ok = num(sk.attach, 0, 2);
            else if (f == "attach_range") ok = num(sk.attach_range, 100, 3'000);
            else if (f == "attach_share") ok = num(sk.attach_share, 0, 100);
            else if (f == "aura") ok = num(sk.aura, 0, 3'000);
            else if (f == "mana_burn") ok = num(sk.mana_burn, 0, 5'000);
            else if (f == "mana_burn_pct") ok = num(sk.mana_burn_pct, 0, 1'000);
            else if (f == "ward") { std::int32_t b = 0; ok = num(b, 0, 1); sk.ward = b != 0; }
            // [U-589 … U-614] League section worker
            else if (f == "execute_pct") ok = num(sk.execute_pct, 0, 100);
            else if (f == "execute_sweet") ok = num(sk.execute_sweet, 0, 1);
            else if (f == "devour") ok = num(sk.devour, 0, 3);
            else if (f == "devour_ms") ok = num(sk.devour_ms, 0, 15'000);
            else if (f == "brittle_pct") ok = num(sk.brittle_pct, 0, 100);
            else if (f == "borrow") ok = num(sk.borrow, 0, 4), old_borrow.push_back(&sk);  // ([U-614] 1 = skill stealing: after the last line; [avl-b4] 4 = what I saw)
            else if (f == "borrow_ms") ok = num(sk.borrow_ms, 0, 180'000);
            else if (f == "disguise_ms") ok = num(sk.disguise_ms, 0, 120'000);
            else if (f == "grant_ms") ok = num(sk.grant_ms, 0, 180'000);
            else if (f == "bailout_ms") ok = num(sk.bailout_ms, 0, 15'000);
            else if (f == "team_radius") ok = num(sk.team_radius, 0, 3'000);
            else if (f == "reveal_all_ms") ok = num(sk.reveal_all_ms, 0, 30'000);
            else if (f == "cycle_ms") ok = num(sk.cycle_ms, 0, 5'000);
            else if (f == "style_max") ok = num(sk.style_max, 0, 10);
            else if (f == "style_ms") ok = num(sk.style_ms, 0, 30'000);
            else if (f == "style_pct") ok = num(sk.style_pct, 0, 100);
            else if (f == "style_need") ok = num(sk.style_need, 0, 1);
            else if (f == "forge") ok = num(sk.forge, 0, 1);
            else if (f == "forge_anywhere") ok = num(sk.forge_anywhere, 0, 1);
            else if (f == "portal") ok = num(sk.portal, 0, 1);
            else if (f == "shroud") ok = num(sk.shroud, 0, 1);
            else if (f == "stack") {  // w.stack = health 50 (a permanent + of a stat for each kill)
                std::istringstream ws{std::string(v)};
                std::string stat, val;
                if (!(ws >> stat >> val)) return std::format("line {}: write stat value", n);
                sk.stack_key = StatKey::Count;
                for (int i = 0; i < int(StatKey::Count); ++i)
                    if (stat == kStatKeyNames[i]) sk.stack_key = StatKey(i);
                if (sk.stack_key == StatKey::Count && stat != "none") return std::format("line {}: unknown stat '{}'", n, stat);
                const std::optional<NumExpr> e = parse_num_expr(val);
                if (!e) return std::format("line {}: '{}' is not a number", n, val);
                sk.stack_value = std::int32_t(std::llround(std::clamp(e->v, -100'000.0, 100'000.0) * 100));
            }
            else if (f == "stack_size") ok = num(sk.stack_size, 0, 2'000);
            else if (f == "scepter_skill") sk.scepter_skill = v.empty() ? std::string_view{} : keep(v);  // [fin-sections] [U-657] a skill's name
            else if (f == "scepter_add") ok = num(sk.scepter_add, 0, 1);
            else if (f == "shard") ok = num(sk.shard, 0, 1);  // [sec-dota] [U-692] the Avatar Shard upgrades this skill
            else if (f == "shard_dmg_pct") ok = num(sk.shard_dmg_pct, 0, 500);
            else if (f == "shard_cd_pct") ok = num(sk.shard_cd_pct, 0, 90);
            else if (f == "item_stat") {  // [fin-sections] [U-614] e.g. w.item_stat = defence 3 (Smite-like: + per item carried)
                std::istringstream ws{std::string(v)};
                std::string stat, val;
                if (!(ws >> stat >> val)) return std::format("line {}: write stat value", n);
                sk.item_stat = StatKey::Count;
                for (int i = 0; i < int(StatKey::Count); ++i)
                    if (stat == kStatKeyNames[i]) sk.item_stat = StatKey(i);
                if (sk.item_stat == StatKey::Count && stat != "none") return std::format("line {}: unknown stat '{}'", n, stat);
                const std::optional<NumExpr> e = parse_num_expr(val);
                if (!e) return std::format("line {}: '{}' is not a number", n, val);
                sk.item_stat_value = std::int32_t(std::llround(std::clamp(e->v, -100'000.0, 100'000.0) * 100));
            }
            else if (f == "drain_pct") ok = num(sk.drain_pct, 0, 500);
            else if (f == "heal_taken_pct") ok = num(sk.heal_taken_pct, 0, 500);
            else if (f == "untargetable_ms") ok = num(sk.untargetable_ms, 0, 10'000);
            else if (f == "seek_pct") ok = num(sk.seek_pct, 0, 100);
            else if (f == "seek_haste") ok = num(sk.seek_haste, 0, 300);
            else if (f == "seek_who") ok = num(sk.seek_who, 0, 2);
            else if (f == "grit_pct") ok = num(sk.grit_pct, 0, 100);
            else if (f == "grit_use") ok = num(sk.grit_use, 0, 500);
            else if (f == "avenge") ok = num(sk.avenge, 0, 1);
            else if (f == "drop_heal_pct") ok = num(sk.drop_heal_pct, 0, 100);
            // [fin-kits] [U-614] marks set off by others or from a side, recasts, split / bouncing / returning projectiles, summons, evolution, map pickups
            else if (f == "mark_trigger") ok = num(sk.mark_trigger, 0, 15);
            else if (f == "mark_pop") ok = num(sk.mark_pop, 0, 30'000);
            else if (f == "mark_pop_lvl") ok = num(sk.mark_pop_lvl, 0, 3'000);
            else if (f == "mark_pop_hp") ok = num(sk.mark_pop_hp, 0, 10'000);
            else if (f == "mark_pop_heal") ok = num(sk.mark_pop_heal, 0, 500);
            else if (f == "mark_sides") {
                ok = num(sk.mark_sides, 0, 4);
                if (ok && sk.mark_sides != 0 && sk.mark_sides != 1 && sk.mark_sides != 4) return std::format("line {}: mark_sides = 0, 1 or 4", n);
            }
            else if (f == "pop_recast") ok = num(sk.pop_recast, 0, 1);
            else if (f == "split") ok = num(sk.split, 0, 1);
            else if (f == "split_deg") ok = num(sk.split_deg, 0, 180);
            else if (f == "split_pct") ok = num(sk.split_pct, 0, 500);
            else if (f == "split_range") ok = num(sk.split_range, 0, 5'000);
            else if (f == "bounce") ok = num(sk.bounce, 0, 10);
            else if (f == "bounce_range") ok = num(sk.bounce_range, 100, 3'000);
            else if (f == "returns") ok = num(sk.returns, 0, 1);
            else if (f == "recall_drops") ok = num(sk.recall_drops, 0, 1);
            else if (f == "summon_ai") ok = num(sk.summon_ai, 0, 3);
            else if (f == "summon_reach") ok = num(sk.summon_reach, 0, 3'000);
            else if (f == "summon_every_ms") ok = num(sk.summon_every_ms, 0, 60'000);
            else if (f == "summon_move") ok = num(sk.summon_move, 0, 1);
            else if (f == "summon_elem") ok = num(sk.summon_elem, 0, 1);         // [avl-b3] [U-719] E6 the summons attack with its element
            else if (f == "elem_all") ok = num(sk.elem_all, 0, 4);               // [avl-b3] [U-719] E10 one version per element …
            else if (f == "elem_all_pct") ok = num(sk.elem_all_pct, 0, 200);     // … each this % of the damage
            else if (f == "copy_elem_ms") ok = num(sk.copy_elem_ms, 0, 60'000);  // [avl-b3] [U-719] E10 a hit's element for my next skill
            else if (f == "evolve") {  // evolve = <stat> <value> (attack 180, ability_power 100, attack_speed 100%) or level <n>
                std::istringstream ws{std::string(v)};  // ([avl-b4] [U-719] E8 or chakra <n>: a level that counts in every rule set)
                std::string stat, val;
                if (!(ws >> stat >> val)) return std::format("line {}: write evolve = <stat> <value>, level <n> or chakra <n>", n);
                const std::optional<NumExpr> e = parse_num_expr(val.ends_with('%') ? val.substr(0, val.size() - 1) : val);
                if (!e) return std::format("line {}: '{}' is not a number", n, val);
                sk.evolve_stat = StatKey::Count, sk.evolve_at = 0, sk.evolve_level = 0;
                sk.chakra = stat == "chakra";
                if (stat == "level" || sk.chakra) {
                    sk.evolve_level = std::uint8_t(std::clamp(e->v, 1.0, 60.0));
                } else {
                    for (int i = 0; i < int(StatKey::Count); ++i)
                        if (stat == kStatKeyNames[i]) sk.evolve_stat = StatKey(i);
                    if (sk.evolve_stat == StatKey::Count) return std::format("line {}: unknown stat '{}'", n, stat);
                    // (stat_value units: 100 = 1 point / 1 %; attack speed is 100 % + the bonus, so "attack_speed 100%" = +100 %)
                    sk.evolve_at = std::int32_t(std::llround(std::clamp(e->v, -1'000'000.0, 1'000'000.0) * 100)) + (sk.evolve_stat == StatKey::AttackSpeed ? 10'000 : 0);
                }
            }
            else if (f == "pickup_ms") ok = num(sk.pickup_ms, 0, 600'000);
            else if (f == "pickup_at") ok = num(sk.pickup_at, 0, 1);
            else if (f == "pickup_max") ok = num(sk.pickup_max, 0, 20);
            else if (f == "bend_strength") ok = num(sk.bend_strength, 0, 2'000);  // [fin-bending] [U-314]
            else if (f == "snow_bend") ok = num(sk.snow_bend, 0, 1);            // [fin-bending] [U-247]
            else if (f == "fx_stack" || f == "fx_reapply" || f == "fx_source") {  // [fin-bending] [U-242] the older keys, as [U-739]'s rule
                std::uint8_t o = 0;
                ok = num(o, 0, f == "fx_source" ? 1 : f == "fx_stack" ? 6 : 5);
                StackRule& r = sk.stack;
                const auto both = [&](Stack h) { r.same = r.other = h; };
                if (!ok || o == 0) {
                } else if (f == "fx_source") {
                    r.by = kStackByThing;
                } else if (f == "fx_stack") {  // 1 add up, 2 multiply, 3 multiply %, 4 diminishing, 5 the strongest, 6 no stacking
                    if (o <= 4) both(Stack::Add), r.combine = Combine(o);
                    else both(o == 5 ? Stack::Strongest : Stack::First);
                } else if (o == 4) {  // per source: the same source refreshes, every other source its own
                    if (r.same != Stack::Add) r.same = Stack::Refresh;
                    r.other = Stack::Add;
                } else if (o != 1 || r.same != Stack::Add) {  // 1 refresh, 2 the first stays, 3 the newest replaces, 5 always a new stack
                    constexpr Stack kAs[] = {Stack::Usual, Stack::Refresh, Stack::First, Stack::Newest, Stack::Add, Stack::Add};
                    both(kAs[o]);
                }
            }
            else if (f == "base_dirs") {
                ok = num(sk.base_dirs, 0, 8);
                if (ok && sk.base_dirs != 0 && sk.base_dirs != 4 && sk.base_dirs != 8) return std::format("line {}: base_dirs = 0, 4 or 8", n);
            }
            else if (f == "self_cc_val") ok = num(sk.self_cc_val, 0, 100'000);
            else if (f == "cc_groups") {  // [U-614] a number, or names: Hard Movement … / WithCC Damaging … / Champions Skills …
                std::istringstream ws{std::string(v)};
                std::string word;
                sk.cc_groups = 0;
                while (ws >> word) {
                    int bit = -1;
                    for (const auto& list : {std::span<const char* const>(kCcGroupNames), std::span<const char* const>(kSpellGroupNames),
                                             std::span<const char* const>(kDrGroupNames), std::span<const char* const>(kSenseGroupNames)})  // ([U-614] senses)
                        for (std::size_t i = 0; i < list.size(); ++i)
                            if (word == list[i]) bit = int(i);
                    if (bit >= 0) sk.cc_groups |= std::uint16_t(1u << bit);
                    else if (std::all_of(word.begin(), word.end(), [](char c) { return c >= '0' && c <= '9'; }) && word.size() < 6)
                        sk.cc_groups |= std::uint16_t(std::stoi(word));
                    else return std::format("line {}: unknown group '{}'", n, word);
                }
            }
            else if (f == "heat") ok = num(sk.heat, 0, 9);                // [U-523]
            else if (f == "sweet_heat") ok = num(sk.sweet_heat, 0, 9);
            else if (f == "lock_ms") ok = num(sk.lock_ms, 0, 60'000);    // [U-347]
            else if (f == "lock_slots") ok = num(sk.lock_slots, 0, 511);
            else if (f == "cd_reset_if") ok = num(sk.cd_reset_if, 0, 6);        // [U-621]
            else if (f == "cd_reset_pct") ok = num(sk.cd_reset_pct, 0, 100);
            else if (f == "cd_reset_ms") ok = num(sk.cd_reset_ms, 0, 600'000);
            else if (f == "cd_reset_slots") ok = num(sk.cd_reset_slots, 0, 511);
            else if (f == "cd_reset_window_ms") ok = num(sk.cd_reset_window_ms, 0, 60'000);
            else if (f == "cd_reset_mark") {  // [U-602] older key: with cd_reset_if = 5, the row {status <it> : cd_reset}
                const int e = status_index(v);
                if (e < 0) return std::format("line {}: unknown status '{}'", n, v);
                std::erase_if(old_rows, [&](const OldRow& r) { return r.sk == &sk && !r.dash; });
                if (v != "None") old_rows.push_back({&sk, false, StatusKind(e)});
            }
            else if (f == "reach_height") ok = num(sk.reach_height, -1, 2'000);
            else if (f == "destroys_trees") ok = num(sk.destroys_trees, -1, 1);
            else if (f == "burns_ground") ok = num(sk.burns_ground, -1, 1);
            else if (f == "air_use") ok = num(sk.air_use, 0, 255);
            else if (f == "interrupt") ok = num(sk.interrupt, 0, 65'535);
            else if (f == "stop_on") ok = num(sk.stop_on, 0, 65'535);
            else if (f == "pass_on_kill") ok = num(sk.pass_on_kill, 0, 65'535);
            else if (f == "passive") {  // [U-510] an always-on passive of this skill
                const int e = enum_of(kPassives, v);
                if (e < 0) return std::format("line {}: unknown passive '{}'", n, v);
                sk.passive = PassiveId(e);
            }
            else if (f == "self_root_ms") ok = num(sk.self_root_ms, -1, 5'000);  // [U-434]
            else if (f == "charges") ok = num(sk.charges, 0, 9);               // [U-433]
            else if (f == "charge_ms") ok = num(sk.charge_ms, 0, 600'000);
            else if (f == "charge_gap_ms") ok = num(sk.charge_gap_ms, 0, 10'000);
            else if (f == "cost_first") ok = num(sk.cost_first, 0, 1);  // [U-746]
            // [U-416] passive procs with their own cooldown
            else if (f == "proc") ok = num(sk.proc, 0, 10);  // ([U-594] 5 / 6: takedowns, kills; [U-694] 7: on-attack; [avl-b4] [U-719] 8: an ally's cc; [avl-b5] 9: my dash; [avl-b6] 10: momentum)
            else if (f == "attack_bolts") ok = num(sk.attack_bolts, 0, 6);  // [U-694]
            else if (f == "on_attack_pct") ok = num(sk.on_attack_pct, 0, 100);
            else if (f == "proc_cd_ms") ok = num(sk.proc_cd_ms, 0, 600'000);
            else if (f == "proc_dmg") ok = num(sk.proc_dmg, 0, 100'000);
            else if (f == "proc_pct_max_hp") ok = num(sk.proc_pct_max_hp, 0, 10'000);
            else if (f == "proc_heal_pct") ok = num(sk.proc_heal_pct, 0, 1'000);
            else if (f == "proc_heal_max_hp") ok = num(sk.proc_heal_max_hp, 0, 10'000);
            else if (f == "proc_heal_ally") ok = num(sk.proc_heal_ally, 0, 10'000);  // [U-719]
            else if (f == "proc_hp_pct") ok = num(sk.proc_hp_pct, 1, 100);
            else if (f == "proc_shield") ok = num(sk.proc_shield, 0, 100'000);
            else if (f == "proc_cc_ms") ok = num(sk.proc_cc_ms, 0, 20'000);
            else if (f == "proc_ready_range") ok = num(sk.proc_ready_range, 0, 1'000);  // [U-763] + autoattack range while the proc is ready
            else if (f == "steer_turn") ok = num(sk.steer_turn, 0, 16'000);
            else if (f == "draw_speed") ok = num(sk.draw_speed, 0, 2);   // [fin-world] [U-686] drawn moving skills
            else if (f == "draw_cap") ok = num(sk.draw_cap, 0, 8'000);
            else if (f == "draw_ms") ok = num(sk.draw_ms, 0, 30'000);
            // [sec-roles] [U-614] Zaahen-like: champion stacks, values by level, the alive revive, a returning bolt's turn, a leap, empowered hits
            else if (f == "champ_stacks") ok = num(sk.champ_stacks, 0, 100);
            else if (f == "champ_stack_ms") ok = num(sk.champ_stack_ms, 0, 60'000);
            else if (f == "champ_stack_lo") ok = num(sk.champ_stack_lo, 0, 10'000);
            else if (f == "champ_stack_hi") ok = num(sk.champ_stack_hi, 0, 10'000);
            else if (f == "champ_stack_double") ok = num(sk.champ_stack_double, 0, 1);
            else if (f == "champ_stack_key") {
                sk.champ_stack_key = StatKey::Count;
                for (int i = 0; i < int(StatKey::Count); ++i)
                    if (v == kStatKeyNames[i]) sk.champ_stack_key = StatKey(i);
                if (sk.champ_stack_key == StatKey::Count && v != "none") return std::format("line {}: unknown stat '{}'", n, v);
            } else if (f == "lvl_at" || f == "lvl_cd_ms" || f == "lvl_revive_hp") {  // up to 3 / 4 numbers: lvl_at = 6 11 16
                std::istringstream ws{std::string(v)};
                long long x2 = 0;
                for (std::size_t i = 0; ws >> x2; ++i) {
                    if (f == "lvl_at" && i < 3) sk.lvl_at[i] = std::uint8_t(std::clamp<long long>(x2, 0, 255));
                    else if (f == "lvl_cd_ms" && i < 4) sk.lvl_cd_ms[i] = std::int32_t(std::clamp<long long>(x2, 0, 3'600'000));
                    else if (f == "lvl_revive_hp" && i < 4) sk.lvl_revive_hp[i] = std::int16_t(std::clamp<long long>(x2, 0, 100));
                    else return std::format("line {}: too many numbers for {}", n, f);
                }
            }
            else if (f == "revive_stacks") ok = num(sk.revive_stacks, 0, 1);
            else if (f == "return_pct") ok = num(sk.return_pct, 0, 1'000);
            else if (f == "turn_pull") ok = num(sk.turn_pull, 0, 2'000);
            else if (f == "turn_cc_ms") ok = num(sk.turn_cc_ms, 0, 20'000);
            else if (f == "leap_ms") ok = num(sk.leap_ms, 0, 5'000);
            else if (f == "leap_dr") ok = num(sk.leap_dr, 0, 100);
            else if (f == "heal_champ") ok = num(sk.heal_champ, 0, 100'000);
            else if (f == "heal_champ_ad") ok = num(sk.heal_champ_ad, 0, 1'000);
            else if (f == "empower_heal") ok = num(sk.empower_heal, 0, 10'000);
            else if (f == "empower_crit") ok = num(sk.empower_crit, 0, 100);
            else if (f == "monster_pct") ok = num(sk.monster_pct, 0, 1'000);
            else if (f == "source_first") ok = num(sk.source_first, -1, 1);
            // [avl-b2] [U-719] Avatar Legends: E1 spirit projection, E2 bending loss, E3 puppets, E7 giant forms (legends.cpp)
            else if (f == "project_ms") ok = num(sk.project_ms, 0, 30'000);
            else if (f == "project_sight") ok = num(sk.project_sight, 0, 9'000);
            else if (f == "bend_loss_ms") ok = num(sk.bend_loss_ms, -1, 3'600'000);
            else if (f == "puppet") ok = num(sk.puppet, 0, 8);
            // [avl-b4] [U-719] Avatar Legends batch 4: E9 a personal comet, a mimic's strength, absorb, guard (legends.cpp)
            else if (f == "comet") ok = num(sk.comet, 0, 100);
            else if (f == "borrow_pct") ok = num(sk.borrow_pct, 0, 300);
            else if (f == "absorb_pct") ok = num(sk.absorb_pct, 0, 500);
            else if (f == "guard_pct") ok = num(sk.guard_pct, 0, 100);
            else if (f == "guard_range") ok = num(sk.guard_range, 0, 3'000);
            else if (f == "proc_shield_ally") ok = num(sk.proc_shield_ally, 0, 100'000);  // [avl-b5] [U-719]
            // [avl-b6] [U-719] Avatar Legends batch 6: E5 passengers (legends.cpp)
            else if (f == "passengers") ok = num(sk.passengers, 0, 8);
            else if (f == "passenger_cast") ok = num(sk.passenger_cast, 0, 2);
            else if (f == "passenger_range") ok = num(sk.passenger_range, 0, 2'000);
            else if (f == "momentum_ms") ok = num(sk.momentum_ms, 0, 20'000);
            else if (f == "momentum_pct") ok = num(sk.momentum_pct, 0, 200);
            else if (f == "pierce" || f == "targeted" || f == "ally" || f == "group" || f == "melee" || f == "ground" || f == "through_walls" ||
                     f == "turns_caster" || f == "teleport" || f == "env_bend" || f == "full_moon_only" || f == "lift_beside" ||
                     f == "arcane" || f == "aa_reset" || f == "pass_units" || f == "free_cast" || f == "trap_hidden" || f == "unavoidable_cc" || f == "drop_solid" ||
                     f == "collects" || f == "burrow" || f == "applies_on_attack" || f == "restore_bending" || f == "giant" || f == "quench") {
                if (!number(x, 1)) return std::format("line {}: '{}' must be 0 or 1", n, v);
                bool& b = f == "arcane" ? sk.arcane : f == "aa_reset" ? sk.aa_reset : f == "pass_units" ? sk.pass_units  // [U-464][U-465][U-471]
                        : f == "free_cast" ? sk.free_cast : f == "trap_hidden" ? sk.trap_hidden : f == "unavoidable_cc" ? sk.unavoidable_cc : f == "drop_solid" ? sk.drop_solid  // [U-456][U-614][U-599]
                        : f == "collects" ? sk.collects : f == "burrow" ? sk.burrow  // [U-599][U-50]
                        : f == "applies_on_attack" ? sk.applies_on_attack  // [U-694]
                        : f == "restore_bending" ? sk.restore_bending : f == "giant" ? sk.giant  // [avl-b2] [U-719] E2, E7
                        : f == "quench" ? sk.quench  // [avl-b4] [U-719]
                        : f == "pierce" ? sk.pierce : f == "targeted" ? sk.targeted : f == "ally" ? sk.ally : f == "group" ? sk.group
                        : f == "melee" ? sk.melee : f == "ground" ? sk.ground : f == "through_walls" ? sk.through_walls
                        : f == "turns_caster" ? sk.turns_caster : f == "teleport" ? sk.teleport : f == "env_bend" ? sk.env_bend
                        : f == "full_moon_only" ? sk.full_moon_only : sk.lift_beside;
                b = x != 0;
            } else return std::format("line {}: unknown skill field '{}'", n, f);
        } else if (k.size() > 2 && k[1] == '_' && std::string("pwerty").find(k[0]) != std::string::npos) {
            // [U-291] rank rule of one skill: t_ultimate = 1, y_unlock_level = 6, w_rank_step = 6, w_rank_cap = 2
            SkillDef& sk = k[0] == 'p' ? out.p : k[0] == 'w' ? out.w : k[0] == 'e' ? out.e : k[0] == 'r' ? out.r : k[0] == 't' ? out.t : out.y;
            std::int32_t x = 0;
            if (!number(x, 1)) return std::format("line {}: '{}' is not a valid number", n, v);
            const std::string what = k.substr(2);
            if (what == "ultimate") sk.ultimate = x != 0;
            else if (what == "unlock_level") sk.unlock_level = std::uint8_t(std::clamp(x, 0, 255));
            else if (what == "rank_step") sk.rank_step = std::uint8_t(std::clamp(x, 0, 255));
            else if (what == "rank_cap") sk.rank_cap = std::uint8_t(std::clamp(x, 0, 255));
            else return std::format("line {}: unknown key '{}'", n, k);
        } else if (k == "p" || k == "w" || k == "e" || k == "r" || k == "t" || k == "y" || k == "q" || k == "f" || k == "g") {
            const SkillDef* s = find_skill(v);
            if (!s) return std::format("line {}: unknown skill '{}'", n, v);
            (k == "p" ? out.p : k == "w" ? out.w : k == "e" ? out.e : k == "r" ? out.r : k == "y" ? out.y : k == "q" ? out.q_own : k == "f" ? out.f_own : k == "g" ? out.g_own : out.t) = *s;
            replaced += k[0];  // [U-680] [fin-aspects]
        } else {
            return std::format("line {}: unknown key '{}'", n, k);
        }
        if (!ok) return std::format("line {}: '{}' is not a valid number", n, v);
    }
    if (!has_base) return "no 'base = …'";
    for (const OldRow& r : old_rows) {  // [U-602]
        SkillDef& sk = *r.sk;
        if (!r.dash && sk.cd_reset_if != 5) continue;  // (the status only counted with cd_reset_if = 5)
        const SkillDef::Cond row = r.dash ? SkillDef::Cond{std::uint8_t(CondIf::Mark), sk.mark_use ? sk.mark_use : sk.mark, std::uint8_t(CondDo::DashTo), 0, false}
                                          : SkillDef::Cond{std::uint8_t(CondIf::Status), int(r.status), std::uint8_t(CondDo::CdReset), 0, false};
        const auto free = std::ranges::find_if(sk.conds, [](const SkillDef::Cond& c) { return c.what == 0; });
        if (free == sk.conds.end()) return std::format("{}: no free condition row for mark_dash / cd_reset_mark (4 at most)", sk.name);
        *free = row;
    }
    for (SkillDef* sk : old_borrow)  // [U-614] borrow 1 → its ultimate, on this key, one cast, borrow_ms (0: 60 s)
        if (sk->borrow == 1)
            sk->steal = 4, sk->steal_to = 9, sk->steal_once = true, sk->steal_ms = sk->borrow_ms > 0 ? sk->borrow_ms : 60'000, sk->borrow = 0, sk->borrow_ms = 0;
    for (const OldIso& o : old_iso) {  // [U-614] isolated 1: no unit of its team within the range (0 = 450); 2: the skill hits only it
        if (o.mode == 0) continue;
        const std::uint8_t what = std::uint8_t(o.mode == 1 ? CondIf::Isolated : CondIf::Alone);
        const std::int32_t value = o.mode == 1 ? (o.range > 0 ? o.range : 450) : 0;
        for (const SkillDef::Cond& row : {SkillDef::Cond{what, value, std::uint8_t(o.pct ? CondDo::Damage : CondDo::None), o.pct, false},
                                          SkillDef::Cond{what, value, std::uint8_t(o.cc ? CondDo::Cc : CondDo::None), int(StatusKind::Count), true}}) {
            if (!row.then) continue;
            const auto free = std::ranges::find_if(o.sk->conds, [](const SkillDef::Cond& c) { return c.what == 0; });
            if (free == o.sk->conds.end()) return std::format("{}: no free condition row for isolated (4 at most)", o.sk->name);
            *free = row;
        }
    }
    for (SkillDef* sk : {&out.p, &out.w, &out.e, &out.r, &out.t, &out.y, &out.q_own, &out.f_own, &out.g_own,
                         &out.form[0], &out.form[1], &out.form[2], &out.form[3],  // ([U-614] the second form's skills)
                         &out.evolved[0], &out.evolved[1], &out.evolved[2], &out.evolved[3]})  // ([fin-kits] evolved skills)
        if (sk->cd_reset_if == 5) sk->cd_reset_if = 0;  // (now a row)
    for (ChampionDef::Combo& cb : out.combos)  // ([U-641] every combination's skill)
        if (cb.skill.cd_reset_if == 5) cb.skill.cd_reset_if = 0;
    for (auto [letter, sk] : {std::pair{"Q", &out.q_own}, {"F", &out.f_own}, {"G", &out.g_own}})
        if (sk->kind != SkillKind::None && sk->name.empty()) sk->name = keep(std::format("{} {}", name, letter));  // [U-520]
    for (std::size_t i = 0; i < out.form.size(); ++i)  // [U-614]
        if (out.form[i].kind != SkillKind::None && out.form[i].name.empty()) out.form[i].name = keep(std::format("{} form {}", name, "QWER"[i]));
    for (std::size_t i = 0; i < out.evolved.size(); ++i)  // [fin-kits]
        if (out.evolved[i].kind != SkillKind::None && out.evolved[i].name.empty()) out.evolved[i].name = keep(std::format("{} evolved {}", name, "QWER"[i]));
    for (std::size_t i = 0; i < out.evolved_more.size(); ++i) {  // [U-734] a later evolution comes after the one before; a copy gets its own name
        SkillDef& ev = out.evolved_more[i];
        const std::size_t key = i / 2, step = i % 2 + 2;
        const SkillDef& before = step == 2 ? out.evolved[key] : out.evolved_more[i - 1];
        if (ev.kind == SkillKind::None) continue;
        if (before.kind == SkillKind::None)
            return std::format("evolved{}.{}: write {}.{} first (each evolution comes after the one before)", step, "qwer"[key], step == 2 ? "evolved" : "evolved2", "qwer"[key]);
        if (ev.name.empty() || ev.name == out.evolved[key].name || (step == 3 && ev.name == out.evolved_more[i - 1].name))
            ev.name = keep(std::format("{} evolved {} {}", name, "QWER"[key], step));
        if (ev.cd_reset_if == 5) ev.cd_reset_if = 0;  // (now a row)
    }
    for (std::size_t i = 0; i < out.combos.size(); ++i)  // [U-579]
        if (out.combos[i].skill.kind != SkillKind::None && out.combos[i].skill.name.empty()) out.combos[i].skill.name = keep(std::format("{} combination {}", name, i + 1));
    for (std::size_t i = 0; i < out.parts.size(); ++i) {  // [U-734] a part needs its key; a part copied from a skill gets its own name
        SkillDef& pt = out.parts[i];
        if (pt.kind == SkillKind::None) continue;
        if (pt.part_key == 0) return std::format("part{}: write the key whose cast sets it off (part{}.key = W)", i + 1, i + 1);
        if (const SkillDef* same = find_skill(pt.name); pt.name.empty() || same) pt.name = keep(std::format("{} part {}", name, i + 1));
        if (pt.cd_reset_if == 5) pt.cd_reset_if = 0;  // (now a row)
    }
    if (name.empty() && !patch) return "no 'name = …'";
    if (!patch && !good_name(name)) return "names: letters, digits, space ' _ - only, at most 24 characters";
    // sane numbers (a file can't break the game) [U-415]
    out.hp = std::clamp(out.hp, 10'000, 1'000'000), out.attack = std::clamp(out.attack, 0, 100'000);
    out.ms = std::clamp(out.ms, 10'000, 100'000), out.as = std::clamp(out.as, 1, 500), out.attack_range = std::clamp(out.attack_range, 0, 2'000);
    out.def = std::clamp(out.def, 0, 100'000), out.edef = std::clamp(out.edef, 0, 100'000);
    // [U-480] the same kit rules as register_champion(), with the reason (a refused kit used to vanish silently)
    {
        int targeted = 0;
        for (auto [slot, sk] : {std::pair{"p", &out.p}, {"w", &out.w}, {"e", &out.e}, {"r", &out.r}, {"t", &out.t}, {"y", &out.y}, {"q", &out.q_own}, {"f", &out.f_own}, {"g", &out.g_own},
                                {"form.q", &out.form[0]}, {"form.w", &out.form[1]}, {"form.e", &out.form[2]}, {"form.r", &out.form[3]},
                                {"evolved.q", &out.evolved[0]}, {"evolved.w", &out.evolved[1]}, {"evolved.e", &out.evolved[2]}, {"evolved.r", &out.evolved[3]},
                                {"part1", &out.parts[0]}, {"part2", &out.parts[1]}, {"part3", &out.parts[2]}, {"part4", &out.parts[3]},  // ([U-734])
                                {"evolved2.q", &out.evolved_more[0]}, {"evolved3.q", &out.evolved_more[1]}, {"evolved2.w", &out.evolved_more[2]},
                                {"evolved3.w", &out.evolved_more[3]}, {"evolved2.e", &out.evolved_more[4]}, {"evolved3.e", &out.evolved_more[5]},
                                {"evolved2.r", &out.evolved_more[6]}, {"evolved3.r", &out.evolved_more[7]}}) {
            // ([U-614] a form skill replaces one; [fin-kits] an evolved one too; [U-734] a part goes with its key's skill)
            targeted += std::string_view(slot).starts_with("form") || std::string_view(slot).starts_with("evolved") || std::string_view(slot).starts_with("part") ? 0 : sk->targeted;
            const bool deals = sk->dmg || sk->dmg_rank || sk->ep || sk->ad || sk->bonus_ad || sk->ap;
            if (!out.mage && deals && !sk->ad && !sk->bonus_ad && !sk->ap)
                return std::format("{} = {}: a non-mage's damaging skill must scale with attack or ability power (add {}.ad / {}.bonus_ad / {}.ap = …, or mage = 1)",
                                   slot, sk->name, slot, slot, slot);
        }
        if (targeted > kMaxTargetedPerKit) return std::format("at most {} click-targeted skills per kit", kMaxTargetedPerKit);
    }
    if (patch) return {};  // [U-680] [fin-aspects] (an aspect's lines: the rest is about the file)
    // [U-680] [fin-aspects] aspects: one that came with the base is dropped when this file replaced its skill (w = …) or it no
    // longer fits; one this file wrote must fit (the reason)
    for (std::size_t i = 0; i < out.aspects.size(); ++i) {
        if (out.aspects[i].name.empty()) continue;
        const int sl = aspect_slot(out.aspects[i]);
        if (!aspect_own[i] && sl >= 0 && replaced.find("pqwertyfg"[sl]) != std::string::npos) out.aspects[i] = {};
        else if (const std::string e = aspect_problem(out, int(i)); !e.empty()) {
            if (aspect_own[i]) return std::format("aspect{} ({}): {}", i + 1, out.aspects[i].name, e);
            out.aspects[i] = {};
        }
    }
    if (const std::string e = aspects_problem(out); !e.empty()) return e;
    for (int t = 0; t < kTalentTiers; ++t)  // [U-732] its own talents' skill changes must fit; one that came with the base and no longer
        for (int sd = 0; sd < 2; ++sd)       // fits is dropped (the made one takes its place)
            if (TalentDef& tl = out.talents[std::size_t(t)][std::size_t(sd)]; !talent_problem(out, tl).empty()) {
                if (talent_own[std::size_t(t * 2 + sd)]) return std::format("talent{}.{}: {}", t + 1, sd == 0 ? "left" : "right", talent_problem(out, tl));
                tl = {};
            }
    // only BUILT-IN names count here: an own champion that is already loaded must still read as valid
    // (two own files with the same name: register_champion() refuses the second) [U-353]
    for (int i = 0; i < builtin_champion_count(); ++i)
        if (champions()[std::size_t(i)].name == name) {
            if (!out.replaces) return std::format("the name '{}' is already used", name);
            out.avatar = champions()[std::size_t(i)].avatar, out.dark = champions()[std::size_t(i)].dark;  // [U-519] still that champion
            out.unique_group = champions()[std::size_t(i)].unique_group;
        }
    auto kept = std::ranges::find(g_strings, name);  // one stored copy per name (files are re-read often)
    if (kept == g_strings.end()) g_strings.push_back(name), kept = std::prev(g_strings.end());
    out.name = *kept;
    return {};
}
}  // namespace

std::string parse_champion_text(const std::string& text, ChampionDef& out) { return parse_text(expand_saved_skills(text), out); }  // ([U-734])
std::string apply_skill_lines(const std::string& lines, ChampionDef& c) { return parse_text(lines, c, true); }  // [U-680] [fin-aspects]

// ---------------------------------------------------------------- [U-734] own champion files in two folders; saved skills
namespace fs = std::filesystem;

std::string champion_file_path(std::string_view file) {
    std::error_code ec;
    for (const std::string_view dir : kChampionDirs)
        if (const fs::path p = fs::path(dir) / fs::path(file); fs::is_regular_file(p, ec)) return p.generic_string();
    return {};
}

namespace {
struct SavedSkill {
    std::string name, from;                                  // its name; what it starts from (skill = …)
    std::vector<std::pair<std::string, std::string>> lines;  // its own <field> = value lines
};
std::string trimmed(std::string_view s) {
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.remove_suffix(1);
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
    return std::string(s);
}
SavedSkill read_skill_file(const fs::path& p) {
    SavedSkill s;
    std::ifstream in(p, std::ios::binary);
    for (std::string line; std::getline(in, line);) {
        if (const auto h = line.find(" #"); h != std::string::npos) line.resize(h);
        const auto eq = line.find('=');
        if (line.empty() || line[0] == '#' || eq == std::string::npos) continue;
        const std::string k = trimmed(std::string_view(line).substr(0, eq)), v = trimmed(std::string_view(line).substr(eq + 1));
        if (k == "skill") s.from = v;
        else s.lines.push_back({k, v});
        if (k == "name") s.name = v;
    }
    if (s.name.empty()) s.name = p.stem().string(), s.lines.insert(s.lines.begin(), {"name", s.name});
    return s;
}
// custom_makers/skills/*.skill, then every pack's skills_data/*.skill (packs and files by name)
std::vector<SavedSkill> read_saved_skills() {
    std::vector<SavedSkill> out;
    std::error_code ec;
    const auto add_dir = [&](const fs::path& dir) {
        std::vector<fs::path> here;
        for (const auto& e : fs::directory_iterator(dir, ec))
            if (e.is_regular_file() && e.path().extension() == ".skill") here.push_back(e.path());
        std::ranges::sort(here);
        for (const fs::path& f : here) out.push_back(read_skill_file(f));
    };
    add_dir("custom_makers/skills");
    std::vector<fs::path> packs;
    for (const auto& e : fs::directory_iterator("resourcepacks", ec))
        if (e.is_directory()) packs.push_back(e.path());
    std::ranges::sort(packs);
    for (const fs::path& p : packs) add_dir(p / "skills_data");
    return out;
}
std::vector<SavedSkill>& saved_skills() {
    static std::vector<SavedSkill> v = read_saved_skills();
    return v;
}
// a key that starts a skill: p w e r t y q f g, form.q, evolved.q, evolved2.q, evolved3.q, part1 … part4, combo1 … combo6
bool starts_skill(std::string_view k) {
    const auto qwer = [&](std::size_t at) { return k.size() == at + 1 && std::string_view("qwer").find(k[at]) != std::string_view::npos; };
    return (k.size() == 1 && std::string_view("pwertyqfg").find(k[0]) != std::string_view::npos) || (k.starts_with("form.") && qwer(5)) ||
           (k.starts_with("evolved.") && qwer(8)) || ((k.starts_with("evolved2.") || k.starts_with("evolved3.")) && qwer(9)) ||
           (k.size() == 5 && k.starts_with("part") && k[4] >= '1' && k[4] <= '4') || (k.size() == 6 && k.starts_with("combo") && k[5] >= '1' && k[5] <= '6');
}
const SavedSkill* saved_skill(std::string_view name) {
    if (name.empty() || find_skill(name)) return nullptr;  // (a skill of the game with that name comes first)
    for (const SavedSkill& s : saved_skills())
        if (s.name == name) return &s;
    return nullptr;
}
void put_saved(const std::string& k, const SavedSkill& s, std::string& out, int depth) {
    if (const SavedSkill* inner = depth < 4 ? saved_skill(s.from) : nullptr) put_saved(k, *inner, out, depth + 1);  // (one saved skill on another)
    else if (!s.from.empty()) out += std::format("{} = {}\n", k, s.from);
    for (const auto& [f, v] : s.lines) out += std::format("{}.{} = {}\n", k, f, v);
}
}  // namespace

std::string expand_saved_skills(const std::string& text) {
    if (saved_skills().empty()) return text;
    std::string out;
    bool any = false;
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);) {
        std::string body = line;
        if (const auto h = body.find(" #"); h != std::string::npos) body.resize(h);
        const auto eq = body.find('=');
        const std::string k = eq != std::string::npos && !body.starts_with("#") ? trimmed(std::string_view(body).substr(0, eq)) : std::string();
        if (const SavedSkill* s = starts_skill(k) ? saved_skill(trimmed(std::string_view(body).substr(eq + 1))) : nullptr) {
            put_saved(k, *s, out, 0), any = true;
            continue;
        }
        out += line, out += '\n';
    }
    return any ? out : text;
}

void reload_saved_skills() { saved_skills() = read_saved_skills(); }

std::string cond_row_text(const SkillDef::Cond& c) {  // [U-602] the inverse of parse_cond
    if (!c.what || c.what >= std::size(kCondNames) || c.then >= std::size(kCondDoNames)) return "";
    std::string val;
    switch (CondIf(c.what)) {
        case CondIf::Status: val = c.value >= 0 && c.value < int(StatusKind::Count) ? std::string(kStatuses[std::size_t(c.value)]) : ""; break;
        case CondIf::HitBy: val = c.value == 0 ? "any" : c.value == 9 ? "auto" : std::string(1, kKeyLetters[std::size_t(std::clamp(c.value, 1, 8))]); break;
        case CondIf::Element: case CondIf::AllyElement: val = std::string(kElements[std::size_t(std::clamp(c.value, 0, 4))]); break;
        case CondIf::Role: case CondIf::AllyRole: val = std::string(kRoles[std::size_t(std::clamp(c.value, 0, 5))]); break;
        case CondIf::Group: val = std::string(kChampGroupNames[std::size_t(std::clamp(c.value, 0, 15))]); break;
        case CondIf::Sky: val = std::string(kSkyNames[std::size_t(std::clamp(c.value, 0, int(SkyIs::Count) - 1))]); break;
        case CondIf::UnitIs: case CondIf::AllyUnit:
            for (std::size_t i = 0; i < std::size(kUnitCats); ++i)
                if ((c.value >> i) & 1) val += (val.empty() ? "" : " ") + std::string(kUnitCats[i]);
            break;
        case CondIf::Ally: val = c.value < 0 ? std::string(late_ally_name(c.value))  // ([avl-b5] by its name)
                                 : std::size_t(c.value) < champions().size() ? std::string(champions()[std::size_t(c.value)].name) : ""; break;
        case CondIf::Facing: case CondIf::Ranged: case CondIf::InField: case CondIf::Alone: break;
        case CondIf::NotBeen: case CondIf::MeNotBeen:  // [U-740] <event> [ms]
            val = std::string(kQuietNames[std::size_t(quiet_event(c.value))]) + (c.value >> 6 ? " " + std::to_string(c.value >> 6) : "");
            break;
        default: val = c.value ? std::to_string(c.value) : ""; break;
    }
    std::string amt;
    switch (CondDo(c.then)) {
        case CondDo::Cc: {
            const int k = c.amount & 255;
            amt = k < int(StatusKind::Count) ? std::string(kStatuses[std::size_t(k)]) : "None";
            if (c.amount >> 8) amt += " " + std::to_string(c.amount >> 8);
            break;
        }
        case CondDo::Kind: amt = std::string(kKinds[std::size_t(std::clamp(c.amount, 0, int(std::size(kKinds)) - 1))]); break;
        case CondDo::Skill: amt = std::string(1, kKeyLetters[std::size_t(std::clamp(c.amount, 1, 8))]); break;
        case CondDo::CdReset: case CondDo::DashTo: case CondDo::Recast: case CondDo::Refuse: case CondDo::None: break;
        default: amt = std::to_string(c.amount); break;
    }
    return std::format("{}{}{}{} : {}{}{}", c.negate ? "not " : "", kCondNames[c.what], val.empty() ? "" : " ", val, kCondDoNames[c.then], amt.empty() ? "" : " ", amt);
}

int status_by_name(std::string_view name) {  // [U-739]
    const int i = status_index(name);
    return i >= 0 && i < int(StatusKind::Count) ? i : -1;
}
int stack_kind_by_name(std::string_view name) {
    for (int i = 0; i < int(std::size(kStackKindExtra)); ++i)
        if (name == kStackKindExtra[i]) return kStackStat + i;
    return status_by_name(name);
}
std::string_view stack_kind_name(int kind) {
    if (kind >= kStackStat && kind < kStackKinds) return kStackKindExtra[kind - kStackStat];
    return kind >= 0 && kind < int(StatusKind::Count) ? kStatuses[std::size_t(kind)] : std::string_view{};
}

std::string_view late_ally_name(std::int32_t value) {  // [avl-b5] [U-719]
    const std::int64_t i = -1 - std::int64_t(value);
    return i >= 0 && i < std::int64_t(g_late_allies.size()) ? std::string_view(g_late_allies[std::size_t(i)]) : std::string_view{};
}

std::string scale_text(const SkillDef& d) {  // [U-607] the inverse of parse_scale
    if (!d.scale_by || d.scale_by >= std::size(kScaleNames)) return "";
    return std::format("{} {:g} {}", kScaleNames[d.scale_by], d.scale_pm / 10.0, d.scale_max);
}

std::vector<std::pair<std::string_view, std::string_view>> skill_template_list() {
    std::vector<std::pair<std::string_view, std::string_view>> out;
    for (const SkillDef& s : skill_templates()) out.push_back({s.name, s.desc});
    return out;
}

}  // namespace em
