// [U-510] em_champion_maker: make a champion without touching a text file.
//   Left: what you edit (tabs). Right: a live preview: the model, its base hitbox and the chosen skill's exact hitbox over time.
//   The result is a normal custom_champions/<name>.champ (+ its model, sounds, pictures in resourcepacks/default/), so it works
//   in the game, on servers and in the Own champions menu like every other own champion.
//   All the rules live in the engine: the text the tool writes goes through the game's own parser after every change.
#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <format>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <print>
#include <sstream>
#include <string>
#include <vector>

#include "client/anim.hpp"
#include "net/dev_private.hpp"
#include "client/audio.hpp"
#include "client/custom_champions.hpp"
#include "client/locale.hpp"
#include "client/orbit_view.hpp"  // [U-733]
#include "client/resources.hpp"
#include "client/skill_text.hpp"
#include "apps/makers.hpp"
#include "apps/maker_ui.hpp"
#include "client/tool_shell.hpp"
#include "game/champions/custom.hpp"
#include "game/packs.hpp"  // [U-769] join_pack_champions
#include "game/loadout/aspects.hpp"  // [U-680] [fin-aspects]
#include "game/champions/talents.hpp"  // [U-732]
#include "game/content.hpp"
#include "game/world.hpp"
#include "game/mobs/hitbox_systems.hpp"  // [U-712]
#include "game/match/dota_rules.hpp"     // [U-730] kDotaEras, era_default
#include "game/match/pipeline.hpp"
#include "render3d/renderer.hpp"

using namespace em;
using namespace em::gfx;
namespace fs = std::filesystem;

namespace {

// ================================================================ the draft: exactly what the .champ file will say
using Pairs = std::vector<std::pair<std::string, std::string>>;

struct Draft {
    std::string name = "New Champion", base;  // [U-769] base "": it starts from the neutral values
    Pairs champ;                     // hp = 600 …
    std::map<char, std::string> copy;  // w = @bolt
    std::map<char, Pairs> skill;     // kind = Bolt …   ("_ultimate" = the rank rules: w_ultimate = 1)
    Pairs other;                     // lines the tool does not edit (model. …): kept as they are
    [[nodiscard]] bool operator==(const Draft&) const = default;
};

void set_kv(Pairs& p, const std::string& k, const std::string& v) {
    std::erase_if(p, [&](const auto& kv) { return kv.first == k; });
    if (!v.empty()) p.push_back({k, v});
}
[[nodiscard]] const std::string* get_kv(const Pairs& p, const std::string& k) {
    for (auto it = p.rbegin(); it != p.rend(); ++it)
        if (it->first == k) return &it->second;
    return nullptr;
}

constexpr std::string_view kSlots = "pwertyqfg";
constexpr std::string_view kCombos = "123456";  // [U-579][U-641] key combinations and combined abilities: "combo1" … in the file
constexpr std::string_view kForms = "ABCD";  // [U-614] the second form's Q W E R: "form.q" … in the file
constexpr std::string_view kEvolved = "HIJK";  // [fin-kits] the evolved Q W E R: "evolved.q" … in the file
constexpr std::string_view kParts = "LMNO";    // [U-734] the parts of skills (phases): "part1" … in the file
constexpr std::string_view kEvolved2 = "STUV";  // [U-734] the 2nd evolution of Q W E R: "evolved2.q" … in the file
constexpr std::string_view kEvolved3 = "WXYZ";  // [U-734] the 3rd: "evolved3.q" …
// [U-734] the slot of key k's evolution (1 … 3; k: 0 Q … 3 R), and the key whose evolution a slot is (-1: none)
[[nodiscard]] char evo_slot(std::size_t k, int step) { return (step == 1 ? kEvolved : step == 2 ? kEvolved2 : kEvolved3)[k]; }
[[nodiscard]] int evolution_key(char s) {
    for (const std::string_view set : {kEvolved, kEvolved2, kEvolved3})
        if (const std::size_t at = set.find(s); at != std::string_view::npos) return int(at);
    return -1;
}
// [U-734] the settings of a part itself (partN.<key>: its key, time, start); every other partN.<key> is a field of its skill
[[nodiscard]] bool part_setting(std::string_view k) { return k == "key" || k == "at_ms" || k == "from"; }
// [U-641] the settings of a combination itself (comboN.<key>); every other comboN.<key> is a field of its skill
[[nodiscard]] bool combo_setting(std::string_view k) {
    for (std::string_view s : {"keys", "window_ms", "any_order", "meet", "who", "level", "outcome", "label", "effect"})
        if (k == s) return true;
    return false;
}

std::string draft_text(const Draft& d) {
    std::string t = std::format("# made with the champion maker\n{}name = {}\n", d.base.empty() ? std::string() : std::format("base = {}\n", d.base), d.name);
    for (const auto& [k, v] : d.champ) t += std::format("{} = {}\n", k, v);
    for (char s : kSlots) {
        if (auto c = d.copy.find(s); c != d.copy.end()) t += std::format("{} = {}\n", s, c->second);
        if (auto sk = d.skill.find(s); sk != d.skill.end())
            for (const auto& [k, v] : sk->second) t += k.starts_with("_") ? std::format("{}{} = {}\n", s, k, v) : std::format("{}.{} = {}\n", s, k, v);
    }
    for (char s : kCombos) {  // [U-579] (rank rules belong to the key it is cast on: none here)
        if (auto c = d.copy.find(s); c != d.copy.end()) t += std::format("combo{} = {}\n", s, c->second);
        if (auto sk = d.skill.find(s); sk != d.skill.end())
            for (const auto& [k, v] : sk->second)
                if (!k.starts_with("_")) t += std::format("combo{}.{} = {}\n", s, k, v);
    }
    for (std::size_t i = 0; i < kForms.size(); ++i) {  // [U-614]
        const char s = kForms[i], key = "qwer"[i];
        if (auto c = d.copy.find(s); c != d.copy.end()) t += std::format("form.{} = {}\n", key, c->second);
        if (auto sk = d.skill.find(s); sk != d.skill.end())
            for (const auto& [k, v] : sk->second)
                if (!k.starts_with("_")) t += std::format("form.{}.{} = {}\n", key, k, v);
    }
    for (std::size_t i = 0; i < kEvolved.size(); ++i) {  // [fin-kits]
        const char s = kEvolved[i], key = "qwer"[i];
        if (auto c = d.copy.find(s); c != d.copy.end()) t += std::format("evolved.{} = {}\n", key, c->second);
        if (auto sk = d.skill.find(s); sk != d.skill.end())
            for (const auto& [k, v] : sk->second)
                if (!k.starts_with("_")) t += std::format("evolved.{}.{} = {}\n", key, k, v);
    }
    for (std::size_t i = 0; i < kEvolved2.size() * 2; ++i) {  // [U-734] (after evolved: a copy of the one before refers to it)
        const char s = (i < 4 ? kEvolved2 : kEvolved3)[i % 4], key = "qwer"[i % 4];
        if (auto c = d.copy.find(s); c != d.copy.end()) t += std::format("evolved{}.{} = {}\n", i / 4 + 2, key, c->second);
        if (auto sk = d.skill.find(s); sk != d.skill.end())
            for (const auto& [k, v] : sk->second)
                if (!k.starts_with("_")) t += std::format("evolved{}.{}.{} = {}\n", i / 4 + 2, key, k, v);
    }
    for (std::size_t i = 0; i < kParts.size(); ++i) {  // [U-734]
        const char s = kParts[i];
        if (auto c = d.copy.find(s); c != d.copy.end()) t += std::format("part{} = {}\n", i + 1, c->second);
        if (auto sk = d.skill.find(s); sk != d.skill.end())
            for (const auto& [k, v] : sk->second)
                if (!k.starts_with("_")) t += std::format("part{}.{} = {}\n", i + 1, k, v);
    }
    for (const auto& [k, v] : d.other) t += std::format("{} = {}\n", k, v);
    return t;
}

Draft draft_from_text(const std::string& text) {
    Draft d;
    d.base.clear(), d.name.clear();
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        if (const auto h = line.find(" #"); h != std::string::npos) line.resize(h);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        const auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        auto trim = [](std::string s) {
            while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.pop_back();
            std::size_t i = 0;
            while (i < s.size() && (s[i] == ' ' || s[i] == '\t')) ++i;
            return s.substr(i);
        };
        const std::string k = trim(line.substr(0, eq)), v = trim(line.substr(eq + 1));
        if (k == "base") d.base = v;
        else if (k == "name") d.name = v;
        else if (k.size() == 1 && kSlots.find(k[0]) != std::string_view::npos) d.copy[k[0]] = v;
        else if (k.size() > 2 && k[1] == '.' && kSlots.find(k[0]) != std::string_view::npos) d.skill[k[0]].push_back({k.substr(2), v});
        else if (k.size() > 2 && k[1] == '_' && kSlots.find(k[0]) != std::string_view::npos) d.skill[k[0]].push_back({k.substr(1), v});
        else if (k.size() == 6 && k.starts_with("combo") && kCombos.find(k[5]) != std::string_view::npos) d.copy[k[5]] = v;  // [U-579]
        else if (k.size() > 7 && k.starts_with("combo") && kCombos.find(k[5]) != std::string_view::npos && k[6] == '.') d.skill[k[5]].push_back({k.substr(7), v});
        else if (k.size() == 6 && k.starts_with("form.") && std::string_view("qwer").find(k[5]) != std::string_view::npos) d.copy[kForms[std::string_view("qwer").find(k[5])]] = v;  // [U-614]
        else if (k.size() > 7 && k.starts_with("form.") && k[6] == '.' && std::string_view("qwer").find(k[5]) != std::string_view::npos)
            d.skill[kForms[std::string_view("qwer").find(k[5])]].push_back({k.substr(7), v});
        else if (k.size() == 9 && k.starts_with("evolved.") && std::string_view("qwer").find(k[8]) != std::string_view::npos) d.copy[kEvolved[std::string_view("qwer").find(k[8])]] = v;  // [fin-kits]
        else if (k.size() > 10 && k.starts_with("evolved.") && k[9] == '.' && std::string_view("qwer").find(k[8]) != std::string_view::npos)
            d.skill[kEvolved[std::string_view("qwer").find(k[8])]].push_back({k.substr(10), v});
        else if (k.size() >= 10 && (k.starts_with("evolved2.") || k.starts_with("evolved3.")) && std::string_view("qwer").find(k[9]) != std::string_view::npos &&
                 (k.size() == 10 || k[10] == '.')) {  // [U-734] evolved2.q = …, evolved2.q.<field> = …
            const char s = (k[7] == '2' ? kEvolved2 : kEvolved3)[std::string_view("qwer").find(k[9])];
            if (k.size() == 10) d.copy[s] = v;
            else d.skill[s].push_back({k.substr(11), v});
        }
        else if (k.size() == 5 && k.starts_with("part") && k[4] >= '1' && k[4] <= '4') d.copy[kParts[std::size_t(k[4] - '1')]] = v;  // [U-734]
        else if (k.size() > 6 && k.starts_with("part") && k[4] >= '1' && k[4] <= '4' && k[5] == '.') d.skill[kParts[std::size_t(k[4] - '1')]].push_back({k.substr(6), v});
        else if (k.starts_with("model.")) d.other.push_back({k, v});
        else d.champ.push_back({k, v});
    }
    return d;
}

[[nodiscard]] std::string id_of(std::string_view name) {
    std::string id(name);
    for (char& c : id) c = c == ' ' || c == '-' ? '_' : char(std::tolower(static_cast<unsigned char>(c)));  // ([avl-b3] [U-719] Ming-Hua: ming_hua, like slug)
    std::erase(id, '\'');
    return id;
}

// ================================================================ the fields: one row of a table per setting
enum class FT : std::uint8_t { Int, Bool, Enum, Text, Mask, Head };  // ([U-731] Head: a section title; the fields after it open and close with it)
struct Field {
    const char* key;
    const char* label;
    FT type;
    int lo, hi, step;
    const char* tip;
    std::function<int(const SkillDef&)> get;
    std::vector<std::string_view> names{};  // Enum / Mask: values in order
    std::function<std::string(const SkillDef&)> get_text{};
    bool names_in_file = true;              // Mask: names in the file (else a number)
};
#define SI(key, label, m, lo, hi, step, tip) Field{key, label, FT::Int, lo, hi, step, tip, [](const SkillDef& s) { return int(s.m); }}
#define SB(key, label, m, tip) Field{key, label, FT::Bool, 0, 1, 1, tip, [](const SkillDef& s) { return int(s.m); }}
#define SH(label) Field{"", label, FT::Head, 0, 0, 0, "", {}}  // [U-731] a section of a page (closed at first)

// [U-718] a typed number may be any the file takes (the parser clamps it to the key's own limits): the bar drags the usual range only
constexpr int kTyped = 999'999'999;

const std::vector<std::string_view> kKindNames = {"None", "Bolt", "Wave", "Burst", "Field", "Cone", "Dash", "Wall", "Pillar", "Tornado", "Shield", "Heal", "Haste", "Blink", "Lantern", "WindSense",
                                                  "Flight", "SelfFreeze", "Bloodbend", "Boulder", "Passive", "WaterSpout", "IcePath", "Redirect", "AvatarState", "MagicStance", "StonePush", "Transform", "MoveWater"};
const std::vector<std::string_view> kSubNames = {"Water", "Ice", "Wood", "Blood", "Mud", "Steam", "Air", "Earth", "Lava", "Metal", "EarthArmor", "MetalArmor", "Fire", "BlueFire", "Lightning", "Combustion", "Physical"};
const std::vector<std::string_view> kGeoNames = {"Auto", "Circle", "Ring", "Line", "Rect", "Cone", "Arc", "Square", "Triangle", "Ellipse", "Diamond", "Hexagon", "Star", "Custom"};
const std::vector<std::string_view> kZoneNames = {"Auto", "Centre", "Edge", "Tip", "Band"};
const std::vector<std::string_view> kCcNames = {"Stun", "Root", "Slow", "Silence", "ChiBlock", "Airborne", "Frozen", "Blind", "Burn", "Shield", "Haste", "Flying", "Bloodbound", "Channel", "Swimming", "WaterRide",
                                                "Redirect", "Wet", "Grievous", "Fear", "Disarm", "Subdue", "Hex", "Break", "DebuffImmune", "Polymorph", "Invisible", "Sleep", "Drowsy", "Charm", "Taunt", "Terrify", "RegenCut", "ShieldBreak", "Mark", "SpellShield", "DamageReduction", "Invulnerable", "Undying", "Frenzy", "Unsensed", "Revealed", "Guard", "Reflect", "Nearsight", "Stasis",
                                                "Cooling", "Freezing", "FreezingDamage", "PlantRoot", "IceRoot", "EarthRoot", "MetalRoot", "Bleed", "Ethereal", "Leash", "None"};  // ([fin-bending] [U-59][U-614]; [sec-dota])
// [avl-b3] [U-719] the summon looks: a minion of the team, then every monster / summon name (the value is the index in World kMobNameList)
const std::vector<std::string_view> kSummonLooks = [] {
    std::vector<std::string_view> v{"Minion"};
    for (std::size_t i = 1; i < std::size(kMobNameList); ++i) v.push_back(kMobNameList[i]);
    return v;
}();
const std::vector<std::string_view> kPassiveNames = {"None", "InnerFlame", "Static", "Rooted", "MetalSkin", "Molten", "Tide", "Frostbite", "LightFeet", "MistForm", "ChiFlow", "SeismicSense", "HeatSense", "FireInHand", "Lantern", "WindSense", "ElementalCycle", "KeenHearing"};
const std::vector<std::string_view> kHeatNames = {"Usual", "Red 600", "Red 800", "Orange 1000", "Yellow 1400", "White 1600", "Blue 2000", "Blue 2500", "Blue 3000", "Blue 3333"};
const std::vector<std::string_view> kCatNames = {"Champion", "Minion", "SiegeMinion", "SuperMinion", "Monster", "EpicMonster", "Turret", "Inhibitor", "Shrine"};
// [U-534] what the element lists show: every colour of fire by name; the element stays fire
struct ElementChoice { const char* name; const char* sub; int heat; };
constexpr ElementChoice kFireChoices[] = {
    {"Fire - Red 600", "Fire", 1}, {"Fire - Red 800", "Fire", 2}, {"Fire - Orange 1000", "Fire", 0}, {"Fire - Yellow 1400", "Fire", 4}, {"Fire - White 1600", "Fire", 5},
    {"Fire - Blue 2000", "BlueFire", 6}, {"Fire - Blue 2500", "BlueFire", 7}, {"Fire - Blue 3000", "BlueFire", 8}, {"Fire - Blue 3333", "BlueFire", 9}};
[[nodiscard]] std::string element_shown(SubElement sub, int heat) {
    if (sub == SubElement::Fire || sub == SubElement::BlueFire) {
        if (heat == 0) return sub == SubElement::Fire ? "Fire - Orange 1000" : "Fire - Blue 2000";
        for (const ElementChoice& c : kFireChoices)
            if (c.heat == heat) return c.name;
        if (heat == 3) return "Fire - Orange 1000";
    }
    return std::string(kSubNames[std::size_t(sub)]);
}
[[nodiscard]] std::vector<ElementChoice> element_choices() {
    std::vector<ElementChoice> out;
    for (std::string_view n : kSubNames)
        if (n == "Fire") out.insert(out.end(), std::begin(kFireChoices), std::end(kFireChoices));
        else if (n != "BlueFire") out.push_back({n.data(), n.data(), 0});
    return out;
}
const std::vector<std::string_view> kNeeds(std::begin(kNeedNames), std::end(kNeedNames));
// [U-718] what breaks a cast (InterruptBit, core/channel_rules.hpp), in bit order
const std::vector<std::string_view> kInterruptNames = {"Stun", "Airborne", "Frozen", "Bloodbound", "Silence", "Mute (bending)", "Root", "Slow", "Blind", "Health damage",
                                                       "Shielded damage", "Pushed or pulled", "Lifted: me", "Lifted: ally", "Lifted: enemy", "My own move"};
// [U-718] every stat the file names, then "none" (StatKey::Count)
const std::vector<std::string_view> kStatOrNone = [] {
    std::vector<std::string_view> v(std::begin(kStatKeyNames), std::end(kStatKeyNames));
    v.push_back("none");
    return v;
}();
// [U-718] a per-level list of a skill as the file writes it ("6 11 16"): the numbers up to the last one that is set
template <typename A>
[[nodiscard]] std::string levels_text(const A& a) {
    std::size_t n = a.size();
    while (n > 0 && a[n - 1] == 0) --n;
    std::string out;
    for (std::size_t i = 0; i < n; ++i) out += (i ? " " : "") + std::to_string(int(a[i]));
    return out;
}
const std::vector<std::string_view> kFxList(std::begin(kFxNames), std::end(kFxNames));  // [U-588]

struct Page {
    const char* title;
    std::vector<Field> fields;
};

// [U-614] a timed stat change as the .champ writes it: "defence -8% 4000 hit x4"
std::string stat_change_text(const SkillDef::StatChange& c) {
    if (c.key == StatKey::Count) return "";
    return std::format("{} {:g}{} {} {}{}", kStatKeyNames[int(c.key)], c.value / 100.0, c.pct ? "%" : "", c.ms, c.how == 1 ? "self" : c.how == 2 ? "steal" : "hit",
                       c.stacks > 1 ? std::format(" x{}", c.stacks) : "");
}

const std::vector<Page>& skill_pages() {
    static const std::vector<Page> pages = {
        {"What it is", {
            Field{"name", "Name", FT::Text, 0, 0, 0, "The skill's name in the game", {}, {}, [](const SkillDef& s) { return std::string(s.name); }},
            Field{"desc", "Description", FT::Text, 0, 0, 0, "What the tooltip says", {}, {}, [](const SkillDef& s) { return std::string(s.desc); }},
            Field{"kind", "Type", FT::Enum, 0, 0, 0, "What it does: Bolt flies and stops, Wave flies through, Burst hits at a point after a delay, Field stays, Cone is instant in front, Dash moves you …", [](const SkillDef& s) { return int(s.kind); }, kKindNames},
            Field{"sub", "Element / modifier", FT::Enum, 0, 0, 0, "Decides colour, sounds, resist, every element rule (Physical = no element)", [](const SkillDef& s) { return int(s.sub); }, kSubNames},
            SB("arcane", "Non-elemental magic", arcane, "Magic without an element: chi block and disarm do not stop it"),
            Field{"heat", "Heat of fire", FT::Enum, 0, 0, 0, "Hotter: stronger, faster, brighter, burns longer, melts more. Its colour shows it", [](const SkillDef& s) { return int(s.heat); }, kHeatNames, {}, false},
            Field{"sweet_heat", "Heat in the sweet spot", FT::Enum, 0, 0, 0, "The sweet part of the shape can burn hotter than the rest", [](const SkillDef& s) { return int(s.sweet_heat); }, {"Same", "Red 600", "Red 800", "Orange 1000", "Yellow 1400", "White 1600", "Blue 2000", "Blue 2500", "Blue 3000", "Blue 3333"}, {}, false},  // ([U-707] the file holds the number: the name broke the champion)
            Field{"dmg_type", "Damage type", FT::Enum, 0, 0, 0, "Normal, True (ignores defence), Absolute (also ignores reductions)", [](const SkillDef& s) { return int(s.dmg_type); }, {"Normal", "True", "Absolute"}},
            SI("true_pct", "% as that type", true_pct, 0, 100, 5, "This % of the damage is the type above, the rest normal"),
            SH("Aiming and casting"),
            SB("targeted", "Click on an enemy", targeted, "Point and click instead of aiming (one per kit)"),
            SB("ally", "Hits allies instead", ally, "Heals, shields, buffs: it works on your team"),
            Field{"aim", "Aim", FT::Enum, 0, 0, 0, "At the cursor, or where the champion faces", [](const SkillDef& s) { return int(s.aim); }, {"Cursor", "Facing"}},
            SB("turns_caster", "Turns the caster", turns_caster, "Off: casts without turning"),
            Field{"move", "While casting", FT::Enum, 0, 0, 0, "Rooted, slowed or free to walk during the cast", [](const SkillDef& s) { return int(s.move); }, {"Free", "Rooted", "Slowed"}},
            SB("free_cast", "Inside another cast", free_cast, "Can be used during another cast without stopping it"),
            Field{"interrupt", "Breaks the cast", FT::Mask, 0, 0, 0, "What breaks its cast or channel. Empty = the usual (the hard crowd control). Mute breaks only bending casts; Shielded damage = damage a shield fully eats", [](const SkillDef& s) { return int(s.interrupt); },  // [U-718]
                  kInterruptNames, {}, false},
            SH("What it can reach"),
            SB("melee", "Melee skill", melee, "Cannot reach flying or water-raised units"),
            SB("ground", "Ground skill", ground, "Quakes, spikes: cannot hit flying units"),
            SI("reach_height", "Reach height", reach_height, -1, 500, 10, "How high the hitbox reaches (-1 = the usual for its type)"),
            SI("sensed_target", "Sensed targets", sensed_target, -1, 1, 1, "-1 with a sense passive, 0 only visible enemies, 1 also sensed ones"),
            SB("aa_reset", "Resets the autoattack", aa_reset, "The next autoattack is ready at once"),
        }},
        {"Numbers", {
            SI("dmg", "Damage", dmg, 0, 2000, 5, "Base damage (or heal / shield amount)"),
            SI("dmg_rank", "Damage per rank", dmg_rank, 0, 500, 5, "Added for each rank above 1"),
            SI("ep", "% elemental power", ep, 0, 300, 5, "Scaling with elemental power"),
            SI("ad", "% attack", ad, 0, 300, 5, "Scaling with attack"),
            SI("bonus_ad", "% bonus attack", bonus_ad, 0, 300, 5, "Scaling with attack from items"),
            SI("ap", "% ability power", ap, 0, 300, 5, "Scaling with ability power"),
            SH("Health-based damage"),
            SI("pct_current_hp", "% current HP", pct_current_hp, 0, 3000, 50, "100 = 1 % of the target's current health"),
            SI("pct_max_hp", "% max HP", pct_max_hp, 0, 3000, 50, "100 = 1 % of the target's maximum health"),
            SI("pct_missing_hp", "% missing HP", pct_missing_hp, 0, 3000, 50, "100 = 1 % of the target's missing health"),
            SH("Critical hits"),
            // [U-590] Smite-like critical skill damage
            Field{"crit", "Critical hits", FT::Enum, 0, 0, 0, "Smite rules: a hit may crit (skill crit chance, skill crit damage)", [](const SkillDef& s) { return int(s.crit); },
                  {"Can crit", "Never", "Only the sweet spot"}, {}, false},
            SI("crit_pct", "Own crit damage %", crit_pct, 0, 1000, 5, "0 = the caster's skill crit damage"),
            SH("Size and reach"),
            SI("range", "Range / length", range, 0, 3000, 10, "How far it reaches or flies"),
            SI("range_rank", "Range per rank", range_rank, -500, 500, 10, ""),
            SI("width", "Width", width, 0, 1500, 5, "Width of the projectile, line, cone's far side"),
            SI("width_rank", "Width per rank", width_rank, -300, 300, 5, ""),
            SI("radius", "Radius / size", radius, 0, 1200, 5, "Size of blasts, fields and the polygon shapes"),
            SI("radius_rank", "Radius per rank", radius_rank, -300, 300, 5, ""),
            SI("speed", "Speed", speed, 0, 5000, 50, "Units per second of a projectile or dash"),
            SH("Timing"),
            SI("cast_ms", "Cast time (ms)", cast_ms, 0, 4000, 25, "Time before it goes off"),
            SI("cd_ms", "Cooldown (ms)", cd_ms, 0, 200000, 500, ""),
            SI("cd_rank", "Cooldown per rank (ms)", cd_rank, -10000, 10000, 100, "Usually negative"),
            Field{"lvl_at", "Levels where it changes", FT::Text, 0, 0, 0, "Up to 3 levels, e.g. 6 11 16: from each one the next cooldown below (and Revive HP) applies",  // [U-718]
                  {}, {}, [](const SkillDef& s) { return levels_text(s.lvl_at); }},
            Field{"lvl_cd_ms", "Cooldown by level bracket (ms)", FT::Text, 0, 0, 0, "Up to 4 numbers: level 1, then each level above (0 = the usual cooldown), e.g. 300000 240000 180000 120000",  // [U-718]
                  {}, {}, [](const SkillDef& s) { return levels_text(s.lvl_cd_ms); }},
            SH("Cost"),
            SI("cost", "Cost", cost, 0, 1000, 5, "Resource cost"),
            SI("cost_rank", "Cost per rank", cost_rank, -200, 200, 5, ""),
            SI("dur_ms", "Duration (ms)", dur_ms, 0, 30000, 100, "How long it lasts (fields, buffs, walls, a cone with keys)"),
            SI("dur_ms_rank", "Duration per rank (ms)", dur_ms_rank, -5000, 5000, 100, ""),
            SI("delay_ms", "Delay (ms)", delay_ms, 0, 5000, 25, "Burst: the time from the mark on the ground to the hit"),
            SI("tick_ms", "Tick (ms)", tick_ms, 50, 3000, 50, "Field: how often it hits"),
            SH("Recasts and charges"),
            SI("casts", "Casts", casts, 1, 10, 1, "More than 1: recast it in the window"),
            SI("recast_ms", "Recast window (ms)", recast_ms, 0, 20000, 100, ""),
            SI("charges", "Charges", charges, 0, 9, 1, "Stored casts"),
            SI("charge_ms", "Charge comes back (ms)", charge_ms, 0, 120000, 500, ""),
            SI("charge_gap_ms", "Between charges (ms)", charge_gap_ms, 0, 5000, 50, ""),
            SI("cost_first", "Cost: first cast only", cost_first, 0, 1, 1, "1 = only the first charge / cast pays; the later charges and recasts are free"),
            SH("Roots and locks"),
            SI("self_root_ms", "Roots you after (ms)", self_root_ms, -1, 3000, 50, "-1 = the usual: 300 ms for skills that shape the ground"),
            SI("lock_ms", "Locks other skills (ms)", lock_ms, 0, 20000, 100, "Casting it puts your other skills on cooldown this long"),
            Field{"lock_slots", "Which ones it locks", FT::Mask, 0, 0, 0, "Empty = all the others", [](const SkillDef& s) { return int(s.lock_slots); }, {"P", "Q", "W", "E", "R", "T", "Y", "F", "G"}, {}, false},
            SH("Cooldown reset"),
            // [U-621] a cooldown reset when a condition passes
            Field{"cd_reset_if", "Cooldown reset when", FT::Enum, 0, 0, 0, "The event that refunds cooldown", [](const SkillDef& s) { return int(s.cd_reset_if); },
                  {"Never", "It hits an enemy", "It hits a champion", "It kills", "It kills a champion", "(a condition row: status : cd_reset)", "A champion it hit dies soon", "The cast completes"}, {}, false},
            SI("cd_reset_pct", "Reset: % of what is left", cd_reset_pct, 0, 100, 5, "100 = ready at once"),
            SI("cd_reset_ms", "Reset: and this many ms", cd_reset_ms, 0, 60000, 250, "A flat refund"),
            SI("cd_reset_floor_ms", "Reset: keep at least (ms)", cd_reset_floor_ms, 0, 60000, 250, "The refund stops at this much remaining cooldown"),
            Field{"cd_reset_slots", "Reset: which skills", FT::Mask, 0, 0, 0, "Empty = this one", [](const SkillDef& s) { return int(s.cd_reset_slots); }, {"P", "Q", "W", "E", "R", "T", "Y", "F", "G"}, {}, false},
            SI("cd_reset_window_ms", "Reset: dies within (ms)", cd_reset_window_ms, 0, 20000, 250, "A champion it hit dies this soon (anyone's kill)"),
        }},
        {"Shape", {}},  // own page: the shape buttons
        {"Change with time", {}},  // own page: the keys
        {"Crowd control", {
            Field{"cc", "Effect", FT::Enum, 0, 0, 0, "What a hit does to the target", [](const SkillDef& s) { return int(s.cc); }, kCcNames},
            SI("cc_ms", "Lasts (ms)", cc_ms, 0, 8000, 50, ""),
            SI("cc_ms_rank", "Lasts per rank (ms)", cc_ms_rank, -2000, 2000, 50, ""),
            SI("cc_val", "Strength", cc_val, 0, 2000, 5, "Slow %, burn hundredths of HP per second, blind %, chi block mask (1 water 2 earth 4 fire 8 air, 0 all)"),
            SI("cc_val_rank", "Strength per rank", cc_val_rank, -200, 200, 5, ""),
            SB("cc_sweet_only", "Only on the sweet spot", cc_sweet_only, "The effect and the knock happen only when the sweet spot hits"),
            // [U-739] one stacking rule for everything it puts on a unit (CC, other statuses, stat changes, its areas, its aura)
            SH("Stacking (the same effect again)"),
            Field{"same_source", "Same source again", FT::Enum, 0, 0, 0, "Its effect meets the same effect it put before: Refresh, Extend (add the time), Add (stack), Strongest, Newest, First, Never (Usual: the game's table)",
                  [](const SkillDef& s) { return int(s.stack.same); }, {std::begin(kStackNames), std::end(kStackNames)}},
            Field{"other_source", "Other sources", FT::Enum, 0, 0, 0, "Its effect meets the same effect of another source (Usual: the game's table, e.g. stuns: the longer, burns: each its own)",
                  [](const SkillDef& s) { return int(s.stack.other); }, {std::begin(kStackNames), std::end(kStackNames)}},
            SI("max_stacks", "Add: most stacks", stack.max, 0, 20, 1, "Add: at most this many stacks per source (0 = the usual: bleeding 5, a stat change its own)"),
            Field{"source_is", "One source is", FT::Enum, 0, 0, 0, "The unit that put it, or the skill (the same skill of anyone counts as one source)",
                  [](const SkillDef& s) { return int(s.stack.by); }, {std::begin(kStackByNames), std::end(kStackByNames)}},
            Field{"values", "Add: values", FT::Enum, 0, 0, 0, "How Add combines the values: add up, multiply, multiply % ((1 + a) × (1 + b) − 1), diminishing (each takes part of what is left)",
                  [](const SkillDef& s) { return int(s.stack.combine); }, {std::begin(kCombineNames), std::end(kCombineNames)}},
            SH("Sleep"),
            SI("sleep_delay_ms", "Sleep: drowsy first (ms)", sleep_delay_ms, 0, 5000, 50, "Effect Sleep: slowed this long, then asleep; a hit wakes it"),
            SI("drowsy_slow", "Sleep: drowsy slow %", drowsy_slow, 0, 95, 5, ""),
            SH("Push, pull, grapple, chain"),
            SI("pin_range", "Pin: reach to a wall", pin_range, 0, 1000, 10, "A wall this close: the target is thrown into it, airborne on the way, then gets the 'Into a wall' effect (none set: the effect above). No wall: no effect"),
            Field{"grapple", "Grapple", FT::Enum, 0, 0, 0, "A projectile that catches the first wall or unit: arms of water, a line of ice, a cable", [](const SkillDef& s) { return int(s.grapple); }, {"No", "Pulls me there", "Pulls the unit to me", "We meet halfway"}, {}, false},
            SI("grapple_speed", "Grapple speed", grapple_speed, 100, 5000, 50, ""),
            SI("knock", "Push distance", knock, 0, 1200, 10, "Pushes what it hits"),
            SI("knock_rank", "Push per rank", knock_rank, -300, 300, 10, ""),
            SI("dispel", "Dispel", dispel, 0, 2, 1, "1 basic, 2 strong: cleans the caster, strips buffs from enemies hit"),
            SI("tether_ms", "Chain time (ms)", tether_ms, 0, 8000, 50, "A chain holds what it hit; still close when it ends = pulled"),
            SI("tether_radius", "Chain radius", tether_radius, 0, 1500, 10, ""),
            SI("pull", "Pull distance", pull, 0, 1500, 10, "A chain pulls this far when it ends; with 'Pull toward': at once on the hit"),
            Field{"pull_to", "Pull toward", FT::Enum, 0, 0, 0, "A hit pulls the unit (Pull distance, at the grapple speed)", [](const SkillDef& s) { return int(s.pull_to); }, {"Only a chain", "Me", "The skill's middle", "Over me (flip)"}, {}, false},
            SH("Second effect"),
            Field{"cc2", "Second effect", FT::Enum, 0, 0, 0, "A chain: when it pulls; any other skill: a second crowd control on every hit (with the first)", [](const SkillDef& s) { return int(s.cc2); }, kCcNames},  // ([avl-b2] [U-719])
            SI("cc2_ms", "Second effect lasts (ms)", cc2_ms, 0, 8000, 50, ""),
            SH("Groups and dispel"),
            SI("cc_groups", "Groups (immunity / spell shield / less damage)", cc_groups, 0, 255, 1,
               "Bits. Immunity: 1 hard, 2 movement, 4 actions, 8 driven, 16 debuffs, 32 displacement. Spell shield: 1 with CC, 2 damaging, 4 ultimates, 8 targeted. Not sensed: 1 hearing, 2 seismic, 4 heat, 8 wind. Less damage: 1 champions, 2 minions, 4 monsters, 8 structures, 16 autos, 32 skills, 64 physical, 128 magic. 0 = all"),
            SH("On me when cast"),
            Field{"self_cc", "On me when cast", FT::Enum, 0, 0, 0, "A status the caster gets (immunity, spell shield, less damage, haste …)", [](const SkillDef& s) { return int(s.self_cc); }, kCcNames},
            SI("self_cc_ms", "On me lasts (ms)", self_cc_ms, 0, 20000, 100, ""),
            SI("self_cc_val", "On me strength", self_cc_val, 0, 100, 1, "Haste / less damage %; Frenzy: 1 champions first, 2 the chosen target first, 3 both"),  // ([U-614])
            SH("Stat changes"),
            Field{"stat1", "Stat change 1", FT::Text, 0, 0, 0, "stat value[%] ms [hit|self|steal] [xN], e.g. defence -8% 4000 hit x4", {}, {}, [](const SkillDef& s) { return stat_change_text(s.stat_changes[0]); }},
            Field{"stat2", "Stat change 2", FT::Text, 0, 0, 0, "e.g. attack_speed -30% 3000 / attack 15 5000 steal / haste 20 4000 self", {}, {}, [](const SkillDef& s) { return stat_change_text(s.stat_changes[1]); }},
            SH("Zones, brush and traps"),
            Field{"zone", "Zone (Field)", FT::Enum, 0, 0, 0, "Your team inside the field", [](const SkillDef& s) { return int(s.zone); }, {"No", "Cannot be hit from outside", "Takes no damage"}, {}, false},
            SI("bush_ms", "Grows brush (ms)", bush_ms, 0, 60000, 500, "Burst / Field: brush grows on the free ground under it for this long"),
            SI("trap_ms", "Trap waits (ms)", trap_ms, 0, 300000, 1000, "Burst: a trap that goes off when an enemy touches it (after its delay)"),
            SB("trap_hidden", "Hidden trap", trap_hidden, "Enemies do not see it (true sight in reach does)"),
            SB("follow", "Field goes with the caster", follow, "The Field moves with you"),  // [U-718]
            SI("twist", "Field turns (degrees a second)", twist, -360, 360, 5, "The ground turns; enemies on it are carried round (minus: the other way)"),  // [U-718]
            SI("twist_in", "Field draws in (units a second)", twist_in, 0, 400, 5, "Enemies on the turning ground are drawn toward the middle"),  // [U-718]
            SH("Marks and shields"),
            SI("mark", "Puts mark", mark, 0, 255, 1, "A hit puts your mark with this number (0 = none); your other skills can use it up"),
            SI("mark_ms", "Mark lasts (ms)", mark_ms, 0, 20000, 250, ""),
            SI("mark_use", "Uses mark", mark_use, 0, 255, 1, "A hit on a unit with your mark of this number takes it away for more damage"),
            SI("mark_dmg_pct", "Marked: + damage %", mark_dmg_pct, 0, 500, 5, ""),
            SI("shield_break", "Breaks shields %", shield_break, 0, 100, 5, "League rules: a hit destroys this % of the target's shields at once (the effect ShieldBreak lowers new ones)"),
            SH("Chances and unavoidable hits"),
            // [U-588] Margonem-like: chances for effects, unavoidable hits
            SI("chance1", "Chance 1 %", chances[0].pct, 0, 100, 5, "Margonem rules: the effects marked below happen only with this % chance (+ the caster's effect chance). 0 = always"),
            Field{"chance1_on", "Chance 1: effects", FT::Mask, 0, 0, 0, "Which effects of a hit need the roll", [](const SkillDef& s) { return int(s.chances[0].on); }, kFxList, {}, false},
            SI("chance2", "Chance 2 %", chances[1].pct, 0, 100, 5, "A second roll of its own for other effects"),
            Field{"chance2_on", "Chance 2: effects", FT::Mask, 0, 0, 0, "Which effects of a hit need the second roll", [](const SkillDef& s) { return int(s.chances[1].on); }, kFxList, {}, false},
            Field{"chance_off", "Where chances are not allowed", FT::Enum, 0, 0, 0, "A map or game version without Margonem-like chances: the effects with a chance …", [](const SkillDef& s) { return int(s.chance_off); },
                  {"Never happen", "Always happen"}, {}, false},  // [U-591]
            SI("unavoidable", "Unavoidable damage %", unavoidable, 0, 100, 5, "This % of the damage lands even when the target evades (100 = it cannot be evaded at all)"),
            SB("unavoidable_cc", "Unavoidable effect", unavoidable_cc, "Its crowd control lands even when the target evades"),
        }},
        // [U-602][U-607][U-603] "if … then …" rows, scaling, marked ground
        {"Conditions", {
            Field{"if1", "If 1", FT::Text, 0, 0, 0, "[not] condition [value] : effect [amount], e.g. mark 1 : dash_to / hp_below 30 : damage 100 / not facing : cc Slow 40", {}, {}, [](const SkillDef& s) { return cond_row_text(s.conds[0]); }},
            Field{"if2", "If 2", FT::Text, 0, 0, 0, "Conditions: status mark hit_by hits facing element role group unit ranged ally ally_element ally_role sky level target_level hp_below hp_above my_hp_below isolated grouped farther on_ground me_on_ground over_ground in_field alone random takedown kill ally_unit vital my_summon my_form fighting not_been me_not_been (<event> [ms]: combat damaged attacking autoattacking cc casting moving using_item healed hit_by_water hit_by_earth hit_by_fire hit_by_air)", {}, {}, [](const SkillDef& s) { return cond_row_text(s.conds[1]); }},
            Field{"if3", "If 3", FT::Text, 0, 0, 0, "Effects: damage % / cc Status [strength] / cc_time % / knock / cd_reset / kind Dash / skill Q / dash_to / recast / refuse / copies N / speed % / size % / throw N", {}, {}, [](const SkillDef& s) { return cond_row_text(s.conds[2]); }},
            Field{"if4", "If 4", FT::Text, 0, 0, 0, "Two rows with the same condition, one with 'not', give if … else …", {}, {}, [](const SkillDef& s) { return cond_row_text(s.conds[3]); }},
            Field{"scale", "Damage scales with", FT::Text, 0, 0, 0, "moon / sun / hits / level / marks / missing_hp / my_missing_hp / waited (per 0.1 s) / pickups, then % per step and the most %, e.g. moon 2.5 30", {}, {}, [](const SkillDef& s) { return scale_text(s); }},
            SH("Marked ground"),
            SI("ground_mark", "Marks the ground", ground_mark, 0, 255, 1, "Leaves a faint mark with this number on the ground (0 = none); your skills' conditions react to it"),
            SI("ground_ms", "Ground mark lasts (ms)", ground_ms, 0, 120000, 500, ""),
            SI("ground_ms_rank", "Ground mark per rank (ms)", ground_ms_rank, -20000, 20000, 250, ""),
            SI("ground_radius", "Ground mark radius", ground_radius, 0, 1500, 10, "0 = the skill's radius (150 if none)"),
        }},
        {"Projectile", {
            SB("pierce", "Flies through", pierce, "Goes on after a hit"),
            Field{"stop_on", "Stopped by", FT::Mask, 0, 0, 0, "Empty = every unit stops it", [](const SkillDef& s) { return int(s.stop_on); }, kCatNames, {}, false},
            Field{"pass_on_kill", "Flies on after killing", FT::Mask, 0, 0, 0, "These units let it fly on when the hit kills them", [](const SkillDef& s) { return int(s.pass_on_kill); }, kCatNames, {}, false},
            Field{"hits", "Can hit", FT::Mask, 0, 0, 0, "Empty = everything", [](const SkillDef& s) { return int(s.hits); }, kCatNames},
            SB("through_walls", "Through walls", through_walls, "Passes walls, objects and trees"),
            SH("Dashes"),
            SB("pass_units", "Dash through units", pass_units, "A dash does not stop at units"),
            SB("burrow", "Dash under the ground", burrow, "Cannot be seen or hit on the way, passes walls and units"),
            Field{"dash_units", "Dash goes through", FT::Mask, 0, 0, 0, "Unit kinds the dash passes (usual: minions)", [](const SkillDef& s) { return int(dash_passes_units(s)); }, kCatNames},  // [U-618]
            Field{"dash_terrain", "Dash goes over", FT::Mask, 0, 0, 0, "The dasher lands behind it (usual: none; through walls: all)", [](const SkillDef& s) { return int(dash_passes_terrain(s)); }, {"Cliffs", "Trees", "Walls"}},
            SB("teleport", "Real teleport", teleport, "Blink: a teleport instead of a very fast dash"),
            SI("leap_ms", "Leap (ms)", leap_ms, 0, 5000, 50, "A Burst with a leap: you fly to the aimed point over walls in this time (the Burst's delay should match); no other skill, no displacement or crowd control meanwhile"),  // [U-718]
            SI("leap_dr", "Leap: less damage taken %", leap_dr, 0, 100, 5, "Until the slam + 250 ms"),  // [U-718]
            SI("heal_champ", "Heal per champion hit", heal_champ, 0, 100000, 10, "You heal this much for every enemy champion the skill hits"),  // [U-718]
            SI("heal_champ_ad", "Heal per champion hit: + bonus attack %", heal_champ_ad, 0, 1000, 5, ""),  // [U-718]
            SH("Mouse control"),
            SI("control", "Mouse control", control, 0, 2, 1, "While the key is held: 1 steer or draw the projectile, 2 draw a wall"),
            SI("steer_turn", "Steering speed", steer_turn, 0, 8000, 100, ""),
            SI("draw_speed", "Drawn with the mouse", draw_speed, 0, 2, 1, "With mouse control 1: 0 it turns toward the cursor, 1 its head follows the drawn line at its own speed, 2 it follows the mouse as fast as it moves (up to the cap) and waits where it rests"),  // [fin-world] [U-686]
            SI("draw_cap", "Drawn: top speed", draw_cap, 0, 8000, 50, "Units a second when it follows the mouse's speed (0 = the skill's speed)"),
            SI("draw_ms", "Drawn: how long (ms)", draw_ms, 0, 30000, 250, "How long it can be drawn (0 = 3 s); then it flies on by itself"),
            SH("Things left on the ground"),
            SI("drop_ms", "Stays on the ground (ms)", drop_ms, 0, 60000, 250, "It leaves a thing where it ends (like an axe) for this long"),
            SI("drop_radius", "Thing's size", drop_radius, 8, 300, 2, "The radius of the thing on the ground"),
            SB("drop_solid", "Thing blocks the way", drop_solid, "Nobody walks through it (else it is a small stone everybody passes)"),
            Field{"drop_pick", "Who picks it up", FT::Mask, 0, 0, 0, "By walking over it (enemies only remove it); my collecting skills", [](const SkillDef& s) { return int(s.drop_pick); }, {"Me", "Allies", "Enemies", "Skills"}, {}, false},
            SI("drop_refund_ms", "Picked up: cooldown back (ms)", drop_refund_ms, -1, 60000, 250, "When I take it: this much of the cooldown back (-1 = all)"),
            SB("collects", "Collects my things", collects, "This skill's hitbox picks up the things my skills left on the ground"),
            SI("drop_fly_ms", "Thing flies first (ms)", drop_fly_ms, 0, 5000, 50, "It lands after this long (where and when is shown); it can be caught only after landing"),  // [U-614]
            SI("drop_ahead", "Thing lands further", drop_ahead, -1000, 1000, 10, "This far along the skill's way from where it ended (minus: back toward you)"),
            Field{"drop_buff", "Caught: I get", FT::Enum, 0, 0, 0, "A status for me when I catch it (haste, shield …)", [](const SkillDef& s) { return int(s.drop_buff); }, kCcNames},
            SI("drop_buff_ms", "Caught: lasts (ms)", drop_buff_ms, 0, 10000, 100, ""),
            SI("drop_buff_val", "Caught: strength", drop_buff_val, 0, 1000, 5, "Haste %, shield HP …"),
        }},
        {"Terrain & resources", {
            Field{"needs", "Relies on", FT::Mask, 0, 0, 0, "All marked things must be near the caster, or it cannot be cast", [](const SkillDef& s) { return int(s.needs); }, kNeeds},
            SI("needs_range", "How near", needs_range, 32, 1500, 10, "Distance for the things above"),
            SI("source_first", "Pick the source first", source_first, -1, 1, 1, "First click picks the water or rock, second the target. -1 = usual for its type"),
            SB("group", "Allies can feed it", group, "Same-element allies make it grow"),
            SB("env_bend", "Bends the environment", env_bend, "Air: moves steam, smoke, sand clouds away"),
            SH("Trees and ground"),
            SI("destroys_trees", "Trees", destroys_trees, -1, 1, 1, "-1 by element (fire burns), 0 no, 1 destroys them"),
            SI("burns_ground", "Burns the ground", burns_ground, -1, 1, 1, "-1 by element, 0 no, 1 yes"),
            SH("Walls"),
            SI("wall_thick", "Wall thickness", wall_thick, 0, 3, 1, "33 / 66 / 99 units (0 = usual)"),
            SI("wall_level", "Wall height", wall_level, 0, 2, 1, "1 or 2 levels (0 = usual)"),
            SI("wall_hp", "Wall HP per segment", wall_hp, 0, 3000, 25, "0 = usual"),
            SI("wall_hp_rank", "Wall HP per rank", wall_hp_rank, 0, 1000, 25, ""),
            SI("wall_segs", "Wall segments", wall_segs, 0, 20, 1, "100 units each (0 = from the width)"),
            SI("dent", "Pillar: ground goes down (levels)", dent, 0, 2, 1, "A Pillar sinks the ground this many levels instead of raising it (2: only mobility gets out of the middle)"),  // [U-718]
            SH("Boulder, moon, lifted"),
            SB("lift_beside", "Lift the stone beside you", lift_beside, "Boulder: right next to the caster"),
            SB("full_moon_only", "Only at full moon", full_moon_only, ""),
            SI("air_use", "Usable while lifted", air_use, 0, 255, 1, "Bits: 1 by yourself, 2 by an ally, 4 by an enemy (255 = usual)"),
            SH("Light"),
            SI("light", "Light radius", light, 0, 1500, 10, "Gives light while it lasts; fire leaves embers"),
            SI("light_ms", "Embers last (ms)", light_ms, 0, 20000, 100, "How long the light stays after it ends (0 = usual)"),
        }},
        {"Movement & objects", {  // [U-614] coreA
            SB("surf", "Ice Path rides", surf, "An Ice Path you ride: faster, sliding, leaves a road of ice under you"),  // [U-718]
            SI("path_ms", "Walked path: time (ms)", path_ms, 0, 10000, 250, "How far back the walked path counts (the last 10 s are kept)"),
            Field{"path_use", "Walked path is used for", FT::Enum, 0, 0, 0, "Wall: its segments rise along the way you walked (up to its width long). Going back: you return to where you were, then it acts there", [](const SkillDef& s) { return int(s.path_use); }, {"Nothing", "A wall along it", "Going back in time"}, {}, false},
            Field{"no_dash", "No-dash area (Field)", FT::Mask, 0, 0, 0, "Inside this field enemies cannot use these, and their dashes stop at its edge (Also allies: everybody)", [](const SkillDef& s) { return int(s.no_dash); }, {"Dashes", "Blinks", "Flights", "Grapples", "Also allies"}, {}, false},
            SH("Pushes, kicks and wall slams"),
            Field{"knock_from", "Push direction", FT::Enum, 0, 0, 0, "Where the push (Push distance) throws units", [](const SkillDef& s) { return int(s.knock_from); }, {"The skill's way", "Out from its middle", "Away from me"}, {}, false},
            SI("carry_ms", "Carry the enemy (ms)", carry_ms, 0, 5000, 50, "A hit enemy is carried along beside you this long and cannot act"),
            SI("kick", "Kick distance", kick, 0, 1500, 10, "The unit hit flies this far (at the grapple speed); enemies it passes are hit and knocked up"),
            SI("kick_pct", "Kick: damage to those passed %", kick_pct, 0, 300, 5, "Of this skill's hit"),
            SI("kick_up_ms", "Kick: knocked up (ms)", kick_up_ms, 0, 3000, 50, ""),
            Field{"kick_bodies", "Kick: bodies", FT::Mask, 0, 0, 0, "Killed by the hit: its body flies on. Dead bodies: the skill also kicks the dead bodies it touches", [](const SkillDef& s) { return int(s.kick_bodies); }, {"Killed by the hit", "Dead bodies"}, {}, false},
            Field{"wall_cc", "Into a wall: effect", FT::Enum, 0, 0, 0, "A unit this skill pushes, pulls or kicks that a wall stops gets this (a wall slam)", [](const SkillDef& s) { return int(s.wall_cc); }, kCcNames},
            SI("wall_cc_ms", "Into a wall: lasts (ms)", wall_cc_ms, 0, 5000, 50, ""),
            SI("wall_dmg_pct", "Into a wall: + damage %", wall_dmg_pct, 0, 300, 5, "Of this skill's hit"),
            Field{"base_dirs", "Base directions", FT::Enum, 0, 0, 0, "The skill's way snaps to the nearest base direction (the map's sides), its push goes straight that way", [](const SkillDef& s) { return s.base_dirs == 8 ? 2 : s.base_dirs == 4 ? 1 : 0; }, {"0", "4", "8"}},
            SH("Barriers and passing walls"),
            Field{"barrier", "Barrier", FT::Enum, 0, 0, 0, "A walkable wall of the skill's element, Width long, for its time: held in front of you, or standing where cast. A Wall skill with it raises only the barrier", [](const SkillDef& s) { return int(s.barrier); }, {"No", "Held in front of me", "Standing where cast"}, {}, false},
            Field{"barrier_blocks", "Barrier stops", FT::Mask, 0, 0, 0, "What dies in it (enemy things; My team's too: everybody's)", [](const SkillDef& s) { return int(s.barrier_blocks); }, {"Projectiles", "Autoattacks", "Dashes", "My team's too"}, {}, false},
            Field{"barrier_elems", "Barrier: only elements", FT::Mask, 0, 0, 0, "Only things of these elements (none marked = all)", [](const SkillDef& s) { return int(s.barrier_elems); }, {"Water", "Earth", "Fire", "Air", "No element"}, {}, false},
            Field{"pass_walls", "Passes through", FT::Mask, 0, 0, 0, "This projectile or dash is not stopped by these (its range goes through them)", [](const SkillDef& s) { return int(s.pass_walls); }, {"Stone walls", "Ice walls", "Metal walls", "Trees", "Barriers"}, {}, false},
            SI("phase_ms", "Walk through walls (ms)", phase_ms, 0, 10000, 100, "After the cast you walk through walls and trees (those in 'Dash goes over', else all) this long"),
            SI("wall_hit_pct", "Damage to walls %", wall_hit_pct, 0, 1000, 10, "Of the usual (0 = usual); area skills with it hit every wall piece they cover"),
            SH("Summons and balls"),
            SI("summon", "Summons", summon, 0, 8, 1, "Own minions at the aimed point (range 0: beside you): they follow you and attack what you attack"),
            SI("summon_ms", "Summons live (ms)", summon_ms, 0, 60000, 500, ""),
            SI("summon_hp", "Summon HP", summon_hp, 0, 5000, 10, "0 = Summon % of your HP"),
            SI("summon_atk", "Summon attack", summon_atk, 0, 500, 1, "0 = Summon % of your attack"),
            SI("summon_pct", "Summon %", summon_pct, 1, 200, 5, "Of your HP / attack / defence"),
            Field{"summon_look", "Summon look", FT::Enum, 0, 0, 0, "A minion of your team, or a spirit / animal", [](const SkillDef& s) { return int(s.summon_look); }, kSummonLooks, {}, false},  // ([avl-b3] [U-719] every name of World kMobNameList)
            SB("summon_elem", "Summons attack with its element", summon_elem, "The summons' attacks are of this skill's element (a dragon breathes fire); with Summon reach over 150 followers attack from that far"),  // [avl-b3] [U-719] E6
            SB("clone", "Clones of me", clone, "The summons are copies of you (your picture and name; enemies see a champion): a decoy"),
            Field{"ball", "Controlled ball", FT::Mask, 0, 0, 0, "Your own ball that lasts: this skill moves it to the point, is cast from it, or sends it onto an ally (it follows them)", [](const SkillDef& s) { return int(s.ball); }, {"Moves it", "Cast from it", "Onto an ally"}, {}, false},
            SH("Vanish, enter, revive"),
            SI("vanish_ms", "Vanish (ms)", vanish_ms, 0, 5000, 100, "You are gone this long (nobody hits or sees you); you come out where you click to move, or where you recast it"),
            SI("vanish_range", "Come out within", vanish_range, 0, 1500, 10, "Of where you vanished (or of the unit you are in)"),
            Field{"enter", "Go into a unit", FT::Enum, 0, 0, 0, "Vanish INTO the unit nearest the point: you move with it; out of an enemy you hit it again", [](const SkillDef& s) { return int(s.enter); }, {"No", "An enemy", "An ally", "Either"}, {}, false},
            Field{"revive", "Revive", FT::Enum, 0, 0, 0, "Dying with this learned and ready: you come back (then its cooldown runs)", [](const SkillDef& s) { return int(s.revive); }, {"No", "At your base", "Where you died"}, {}, false},
            SI("revive_ms", "Revive after (ms)", revive_ms, 0, 10000, 100, ""),
            SI("revive_hp_pct", "Revive with HP %", revive_hp_pct, 1, 100, 1, ""),
            SB("revive_stacks", "Revive: only with most champion stacks", revive_stacks, "The revive works only at the most champion stacks (they are full again when you rise)"),  // [U-718]
            Field{"lvl_revive_hp", "Revive HP % by level bracket", FT::Text, 0, 0, 0, "Up to 4 numbers, one for each level bracket (0 = Revive with HP %)",  // [U-718]
                  {}, {}, [](const SkillDef& s) { return levels_text(s.lvl_revive_hp); }},
            SH("Elements from the world, trails"),
            SB("ground_elem", "Element from the ground", ground_elem, "The skill takes the element of the ground where you aim (within 'How near'): water, ice, rock, lava, fire, a tree, mud, metal, and its effect"),
            SI("ground_elem_ms", "Keep that element (ms)", ground_elem_ms, 0, 30000, 250, "Your skills that take an element keep the last one this long (when the ground has none)"),
            SI("copy_elem_ms", "Copy a hit's element (ms)", copy_elem_ms, 0, 30000, 250, "A passive: an enemy skill with an element that hits you gives your next damaging skill its element and effect, if you cast it this soon"),  // [avl-b3] [U-719] E10
            SI("elem_all", "All elements at once", elem_all, 0, 4, 1, "For its time every bolt, wave, blast and fan you cast fires this many versions at once, each of another element (Fire, Air, Water, Earth) with its effect"),
            SI("elem_all_pct", "Each version's damage %", elem_all_pct, 0, 200, 5, "Of the skill's damage (0 = 40)"),
            SI("trail_ms", "Trail piece stays (ms)", trail_ms, 0, 30000, 250, "While it lasts you leave a trail of this skill's field behind you (a Field skill is only the trail); each piece stays this long"),
            SH("Damage numbers"),  // [U-734]
            Field{"popup", "Damage numbers", FT::Enum, 0, 0, 0, "How the numbers of its damage float up: Usual, Small, Big, Quiet (see-through, short) or None", [](const SkillDef& s) { return int(s.popup); }, {kPopupNames, kPopupNames + std::size(kPopupNames)}},
        }},
        {"Look & sound", {}},  // own page: colour, picture, sound
        {"Ranks & passive", {
            Field{"_ultimate", "Ultimate", FT::Bool, 0, 1, 1, "Rank 1 at level 6, then every 6 levels", [](const SkillDef& s) { return int(s.ultimate); }},
            SI("_unlock_level", "First level", unlock_level, 0, 30, 1, "0 = usual"),
            SI("_rank_step", "Levels per rank", rank_step, 0, 12, 1, "0 = usual (6)"),
            SI("_rank_cap", "Ranks before the first step", rank_cap, 0, 9, 1, "0 = usual (2)"),
            SI("_rank_limit", "Maximum skill rank", rank_limit, 0, 255, 1, "0 = unlimited. A limit starts with one rank at unlock."),
            Field{"passive", "Always-on passive", FT::Enum, 0, 0, 0, "Works while the skill is learned", [](const SkillDef& s) { return int(s.passive); }, kPassiveNames},
            Field{"passive_desc", "Passive text", FT::Text, 0, 0, 0, "", {}, {}, [](const SkillDef& s) { return std::string(s.passive_desc); }},
            SH("Passive trigger and its effect"),
            SI("proc", "Passive trigger", proc, 0, kProcOnCast, 1, "1 next autoattack hit, 2 a skill hit, 3 by itself on a timer, 4 HP falls low, 5 a takedown of mine, 6 a kill of mine, 7 an autoattack leaves (on-attack, a miss too) (5 to 7: League section), 8 an enemy's crowd control lands on an ally champion within Range (0 = 600): cleansed at once, 9 a dash or blink of yours, 10 full speed of its Momentum, 11 a completed Q, W, E or R cast. Every proc also puts Self effect on you and empowers your next autoattacks (Empowers the next autoattacks); with Relies on it procs only while that is near"),  // ([avl-b4] [U-719] 8, [avl-b5] 9, [avl-b6] 10)
            SI("attack_bolts", "On-attack: companion bolts", attack_bolts, 0, 6, 1, "Trigger 7: a companion fires this many bolts at what you attack (passive damage + its ability power % each)"),  // [U-694]
            SB("applies_on_attack", "Sets off on-attack effects", applies_on_attack, "A hit of this skill sets off your on-attack effects (League section), at the strength below"),
            SI("on_attack_pct", "On-attack strength %", on_attack_pct, 0, 100, 5, "Of your on-attack effects' damage (100 = full)"),
            SI("proc_cd_ms", "Passive cooldown (ms)", proc_cd_ms, 0, 120000, 500, ""),
            SI("proc_dmg", "Passive damage", proc_dmg, 0, 2000, 5, ""),
            SI("proc_pct_max_hp", "Passive % max HP", proc_pct_max_hp, 0, 3000, 50, "100 = 1 %"),
            SI("proc_heal_pct", "Heal % of that damage", proc_heal_pct, 0, 300, 5, ""),
            SI("proc_heal_max_hp", "Heal % my max HP", proc_heal_max_hp, 0, 3000, 50, "100 = 1 %"),
            SI("proc_heal_ally", "Heal the nearest ally % of its max HP", proc_heal_ally, 0, 3000, 50, "100 = 1 %. With a radius (the skill's): every ally champion within it"),  // [U-719] ([avl-b6] radius)
            SI("proc_shield_ally", "Shield the nearest ally", proc_shield_ally, 0, 30000, 100, "Hundredths of HP: a shield for 3 s on the ally champion nearest to you (within 700)"),  // [avl-b5] [U-719]
            SI("proc_hp_pct", "Low HP means under %", proc_hp_pct, 1, 100, 1, ""),
            SI("proc_shield", "Passive shield", proc_shield, 0, 30000, 100, "Hundredths of HP"),
            SI("proc_ready_range", "+ autoattack range while ready", proc_ready_range, 0, 800, 10, "More autoattack reach while the passive is ready (its cooldown passed): a charged autoattack that reaches farther"),  // [U-763]
            Field{"proc_cc", "Passive effect", FT::Enum, 0, 0, 0, "", [](const SkillDef& s) { return int(s.proc_cc); }, kCcNames},
            SI("proc_cc_ms", "Passive effect lasts (ms)", proc_cc_ms, 0, 8000, 50, ""),
            SI("cc_val", "Passive effect strength", cc_val, 0, 2000, 5, "Slow %, blind % … of the passive effect (the same number as Strength on the Crowd control page; 0: a slow does nothing)"),  // [U-707]
            SH("Size and forms"),
            SI("size_bonus", "Model size bonus", size_bonus, 0, 20000, 50, "Shield, Transform (any skill with Giant form): 100 = +1 %"),
            SB("giant", "Giant form", giant, "The size bonus is a giant body for the skill's time: it counts in every hitbox system, walks over units and trees, your camera pulls back"),  // [avl-b2] [U-719] E7
            SI("buff_attack_pct", "Form: attack %", buff_attack_pct, 0, 300, 5, "Transform"),
            SI("buff_heal_pct", "Form: healing %", buff_heal_pct, 0, 300, 5, "Transform"),
            SH("Scepter and items carried"),
            SI("scepter_dmg_pct", "Scepter: damage %", scepter_dmg_pct, 0, 300, 5, "0 = usual"),
            SI("scepter_cd_pct", "Scepter: cooldown %", scepter_cd_pct, 0, 90, 5, "0 = usual"),
            Field{"scepter_skill", "Scepter: another skill", FT::Text, 0, 0, 0, "A skill's name: with a scepter the ultimate becomes it (or it is added, below)",  // [fin-sections] [U-657]
                  {}, {}, [](const SkillDef& s) { return std::string(s.scepter_skill); }},
            SB("scepter_add", "Scepter: add it on a free key", scepter_add, "On: the skill is added on Y (or T) when free; off: it replaces the ultimate"),
            Field{"item_stat", "Per item carried", FT::Text, 0, 0, 0, "stat value, e.g. defence 3: + that for every item carried (Smite-like god passive)",  // [fin-sections] [U-614]
                  {}, {}, [](const SkillDef& s) { return s.item_stat == StatKey::Count ? std::string() : std::format("{} {:g}", kStatKeyNames[int(s.item_stat)], s.item_stat_value / 100.0); }},
        }},
        {"Attacks & states", {  // [U-614] attacks / states / resources (coreB)
            Field{"auto_mode", "Switch the autoattack mode", FT::Enum, 0, 0, 0, "Casting it changes the autoattack mode (the champion's Autoattack modes)", [](const SkillDef& s) { return int(s.auto_mode); },
                  {"No", "The next mode", "Mode 1", "Mode 2", "Mode 3", "Mode 4"}, {}, false},
            SI("auto_mode_ms", "Mode lasts (ms)", auto_mode_ms, 0, 60000, 250, "Then the mode before comes back (0 = it stays)"),
            SH("Counting hits"),
            SI("proc_every", "Passive on every N-th event", proc_every, 0, 20, 1, "The passive (trigger 1 or 2) works only on every N-th counted hit, e.g. 3 = a three-hit passive (a summon skill: every N-th hit of each summon puts its crowd control on what it hits)"),  // ([avl-b5] [U-719] a summon's)
            Field{"proc_counts", "Hits that count", FT::Mask, 0, 0, 0, "Empty = the trigger's own kind", [](const SkillDef& s) { return int(s.proc_counts); }, {"Autoattacks", "Skills"}, {}, false},
            SI("proc_window_ms", "Count resets after (ms)", proc_window_ms, 0, 20000, 250, "Without a counted hit this long the count starts again (0 = never)"),
            SB("proc_same_target", "Same target only", proc_same_target, "Hits on another unit start the count again"),
            SH("Champion stacks"),  // [U-718]
            SI("champ_stacks", "Champion stacks: at most", champ_stacks, 0, 100, 1, "A passive: every enemy champion my autoattack or skill damages gives a stack (a skill: one per champion it hits)"),
            SI("champ_stack_ms", "Stacks: refreshed for (ms)", champ_stack_ms, 0, 60000, 250, "Each new stack refreshes this; after it they fall 1, 2, 3 … every 0.5 s"),
            Field{"champ_stack_key", "Each stack adds to", FT::Enum, 0, 0, 0, "The stat each stack raises", [](const SkillDef& s) { return int(s.champ_stack_key); }, kStatOrNone},
            SI("champ_stack_lo", "Each stack: at level 1 (100 = 1 %)", champ_stack_lo, 0, 10000, 25, "% of that stat"),
            SI("champ_stack_hi", "Each stack: at level 18 (100 = 1 %)", champ_stack_hi, 0, 10000, 25, ""),
            SB("champ_stack_double", "Twice that at the most stacks", champ_stack_double, ""),
            SH("Empowered autoattacks"),
            SI("empower_hits", "Empowers the next autoattacks", empower_hits, 0, 10, 1, "How many (1 = the next one). With 'Resets the autoattack' it comes at once"),
            SI("empower_pct", "Empowered: + damage %", empower_pct, 0, 500, 5, ""),
            SI("empower_dmg", "Empowered: + damage", empower_dmg, 0, 2000, 5, ""),
            SI("empower_ms", "Empowered: wait (ms)", empower_ms, 0, 30000, 250, "They are lost after this long (0 = 6 s)"),
            SI("empower_range", "Empowered: + range", empower_range, 0, 800, 10, "More autoattack reach while they wait (a leap)"),
            SB("empower_cc", "Empowered: put the effect", empower_cc, "The empowered autoattacks put this skill's crowd control"),
            SI("empower_max", "Empowered: at most", empower_max, 0, 9, 1, "Above 0: casting again (or catching its thing) adds to those left, up to this many. When it leaves a thing on the ground, each empowered hit throws it up again"),
            SI("empower_heal", "Empowered: heal (100 = 1 % max HP)", empower_heal, 0, 10000, 25, "Each empowered autoattack heals you this much of your max health (half on units that are not champions)"),  // [U-718]
            SI("empower_crit", "Empowered: + crit chance %", empower_crit, 0, 100, 5, ""),  // [U-718]
            SI("monster_pct", "Empowered: damage to monsters %", monster_pct, 0, 1000, 5, "0 = 100"),  // [U-718]
            SH("Charges back, charge up"),
            Field{"charge_on", "A charge comes back when", FT::Mask, 0, 0, 0, "Charges (Numbers page) also come back this way; with no charge time only this way",
                  [](const SkillDef& s) { return int(s.charge_on); }, {"My autoattack hits", "This skill hits", "Any skill hits", "A takedown", "A last hit"}, {}, false},
            SI("charge_up_ms", "Charge up: hold up to (ms)", charge_up_ms, 0, 6000, 50, "Hold the key: it grows, letting go casts it (0 = a normal cast)"),
            SI("charge_range_pct", "Charge up: full range %", charge_range_pct, 10, 500, 5, "Range when fully charged, % of the normal"),
            SI("charge_dmg_pct", "Charge up: full damage %", charge_dmg_pct, 0, 500, 5, "Damage when fully charged, % of the normal"),
            SB("charge_cc_full", "Charge up: effect only when full", charge_cc_full, "Its crowd control only when fully charged"),
            SH("Empowered skills"),
            SI("empower_skills", "Empowers my next skills", empower_skills, 0, 10, 1, "How many next casts get stronger (an empowering ultimate)"),
            SI("empower_skill_pct", "Empowered skills: + damage %", empower_skill_pct, 0, 500, 5, ""),
            SI("empower_skill_size", "Empowered skills: + size %", empower_skill_size, 0, 300, 5, "Range, width and radius"),
            SI("empower_skill_ms", "Empowered skills: wait (ms)", empower_skill_ms, 0, 30000, 250, "Lost after this long (0 = 8 s)"),
            Field{"empower_slots", "Empowered skills: which keys", FT::Mask, 0, 0, 0, "Empty = all the others", [](const SkillDef& s) { return int(s.empower_slots); }, {"P", "Q", "W", "E", "R", "T", "Y", "F", "G"}, {}, false},
            SH("Detection and reveal"),
            SI("true_sight", "Detection: true sight radius", true_sight, 0, 2000, 10, "When cast you see invisible enemies this close"),
            SI("true_sight_ms", "Detection: lasts (ms)", true_sight_ms, 0, 60000, 250, ""),
            SI("reveal_ms", "Reveals what it hits (ms)", reveal_ms, 0, 20000, 250, "A hit unit is seen even when invisible for this long (a passive: every enemy champion you hurt is also shown to your team wherever it is)"),  // ([avl-b5] [U-719] a passive)
            SH("Shop upgrades, gold, XP"),
            SI("upgrade_max", "Shop upgrades", upgrade_max, 0, 10, 1, "Bought with the champion's own currency in the shop"),
            SI("upgrade_cost", "Upgrade costs (coins)", upgrade_cost, 0, 2000, 5, ""),
            SI("upgrade_pct", "Each upgrade: + damage %", upgrade_pct, 0, 200, 5, ""),
            SI("upgrade_cd_pct", "Each upgrade: - cooldown %", upgrade_cd_pct, 0, 50, 1, ""),
            SI("coins_on_kill", "Kill by it: + coins", coins_on_kill, 0, 100, 1, "A kill by this skill gives this many more coins"),
            SI("gold_give", "Gives gold", gold_give, 0, 2000, 5, "To every ally champion it reaches (on enemies: to you)"),
            SB("gold_own", "Gold from my purse", gold_own, "The gold it gives comes out of your own gold"),
            SI("xp_on_hit", "XP per champion hit", xp_on_hit, 0, 1000, 5, ""),
            SH("Repeated damage, bushes"),
            SI("echo_pct", "Repeats my damage %", echo_pct, 0, 300, 5, "A hit marks the unit: this % of all your damage to it while marked hits it again at the end"),
            SI("echo_ms", "Repeat mark lasts (ms)", echo_ms, 0, 10000, 250, ""),
            SB("echo_pop", "Cast again: the mark goes off", echo_pop, "Casting this skill again sets the marks off at once"),
            SB("cuts_bushes", "Cuts bushes", cuts_bushes, "Its hitbox cuts the bushes it touches (they grow back)"),
        }},
        {"Dota & Smite", {  // [U-614] Dota-like / Smite-like sections (worker dota): each works only where its section is allowed
            Field{"steal", "Skill stealing", FT::Enum, 0, 0, 0, "A hit on an enemy champion takes one of its skills onto one of your keys (the rank of this skill)",
                  [](const SkillDef& s) { return int(s.steal); }, {"No", "Its last cast skill", "Press a key: not its ultimate", "Press a key: its ultimate too", "Its ultimate at once"}, {}, false},
            Field{"steal_to", "Stolen skill goes to", FT::Enum, 0, 0, 0, "Auto: T, else Y when it has no skill of its own, else this key",
                  [](const SkillDef& s) { return int(s.steal_to); }, {"Auto", "Q", "W", "E", "R", "T", "Y", "F", "G", "This key"}, {}, false},
            SI("steal_ms", "Stolen skill lasts (ms)", steal_ms, 0, 300000, 1000, "0 = until your next steal"),
            SB("steal_once", "Stolen skill: one cast", steal_once, "It goes back after one cast (also League-like)"),  // [U-614]
            SH("Random rolls"),
            SI("roll_lo", "Random damage: from %", roll_lo, 0, 500, 5, "Each cast rolls its damage between these two (both 0 = no roll)"),
            SI("roll_hi", "Random damage: to %", roll_hi, 0, 500, 5, ""),
            Field{"roll_cc", "Random: crowd-control time", FT::Enum, 0, 0, 0, "Random effects: condition rows 'random' (Conditions page), one is rolled each cast",
                  [](const SkillDef& s) { return int(s.roll_cc); }, {"Not rolled", "Rolls with the damage", "The other way (weak = longer)"}, {}, false},
            SH("Multicast"),
            SI("multicast_pct", "Multicast chance %", multicast_pct, 0, 100, 1, "The cast comes once more (rolled again for each). On a passive: for every skill"),
            SI("multicast_max", "Multicast: at most more", multicast_max, 0, 5, 1, "0 = 3"),
            SH("Spell immunity"),
            SI("immune_ms", "Spell immunity (ms)", immune_ms, 0, 15000, 250, "Immune to magic damage, enemy debuffs and enemy targeted skills"),
            SI("immune_less_ms", "Spell immunity: shorter each cast (ms)", immune_less_ms, 0, 5000, 250, ""),
            SI("immune_min_ms", "Spell immunity: at least (ms)", immune_min_ms, 0, 15000, 250, ""),
            SH("Attaching, auras, mana burn, wards"),
            Field{"attach", "Attach to an ally", FT::Enum, 0, 0, 0, "The ally nearest the point; cast again to end it (also League-like)",
                  [](const SkillDef& s) { return int(s.attach); }, {"No", "Ride inside them", "A tether"}, {}, false},
            SI("attach_range", "Tether length", attach_range, 100, 2000, 10, "Farther: you are pulled after them; twice as far: it breaks"),
            SI("attach_share", "Attached: healing shared %", attach_share, 0, 100, 5, "Of all the healing you get, they get this % too"),
            SI("aura", "Aura range", aura, 0, 2000, 10, "Its stats while learned (Ranks & passive) also go to allied champions this close"),
            SI("mana_burn", "Mana burn", mana_burn, 0, 1000, 5, "A hit burns this much of the target's mana"),
            SI("mana_burn_pct", "Mana burn: damage %", mana_burn_pct, 0, 300, 5, "Of the burned mana, dealt as damage"),
            SB("ward", "Summons are watchers", ward, "Its summons stand still, never attack, are hidden from enemies and see Radius around (Detection: true sight radius > 0: they see invisible enemies too)"),
            SH("Avatar Shard"),  // [U-718]
            SB("shard", "The Shard upgrades it", shard, "The Avatar Shard upgrades this skill (none marked: the champion's E)"),
            SI("shard_dmg_pct", "Shard: + damage %", shard_dmg_pct, 0, 500, 5, "0 = 20"),
            SI("shard_cd_pct", "Shard: - cooldown %", shard_cd_pct, 0, 90, 5, "0 = 15"),
        }},
        {"League section", {  // [U-589 … U-614] (each works only where the League section allows it)
            SI("execute_pct", "Execute under HP %", execute_pct, 0, 100, 1, "A hit that leaves an enemy champion under this % of health kills it"),
            SB("execute_sweet", "Execute only in the sweet spot", execute_sweet, "Only a hit in the sweet part of the shape (e.g. the middle) executes"),
            SH("Devour"),
            Field{"devour", "Devour", FT::Enum, 0, 0, 0, "The unit nearest the point goes inside you: an ally rides safe, an enemy is swallowed; recast spits it out toward the point",
                  [](const SkillDef& s) { return int(s.devour); }, {"No", "An enemy", "An ally", "Either"}, {}, false},
            SI("devour_ms", "Inside for (ms)", devour_ms, 0, 15000, 250, "Then it comes out by itself (Movement page: Come out within = how far the spit reaches)"),
            SH("Brittle, borrowed skills, disguise"),
            SI("brittle_pct", "Brittle: % max HP", brittle_pct, 0, 100, 1, "Units this skill's effect holds become brittle: your next hit on one deals this % of its max HP"),
            Field{"borrow", "Borrow a skill", FT::Enum, 0, 0, 0, "Take the form of a fallen enemy champion (its look, Q W E), cast your last skill again, or the last skill another champion cast within its radius (0 = 1 000) in the last 6 s (an enemy's ultimate: Skill stealing on the Dota & Smite page)",
                  [](const SkillDef& s) { return int(s.borrow); }, {"No", "(Skill stealing)", "Form of the fallen", "Mimic my last skill", "Mimic what I saw"}, {}, false},  // ([avl-b4] [U-719] 4)
            SI("borrow_ms", "Borrowed for (ms)", borrow_ms, 0, 180000, 500, "0 = 10 s"),
            SI("borrow_pct", "Mimicked skill's damage %", borrow_pct, 0, 300, 5, "A mimic (your last skill, or what you saw) deals this % of the skill's damage (0 = 100)"),  // [avl-b4] [U-719]
            SI("disguise_ms", "Disguise (ms)", disguise_ms, 0, 120000, 500, "Enemies see you as the ally champion nearest the point; a champion's hit ends it"),
            SH("Picked-up things, bailout, team"),
            SI("grant_ms", "Picked-up skill lasts (ms)", grant_ms, 0, 180000, 500, "Picking up this skill's thing on the ground gives you a random special skill on a free key (T or Y)"),
            SI("drop_heal_pct", "Picked-up thing heals % max HP", drop_heal_pct, 0, 100, 1, ""),
            SI("bailout_ms", "Saved from death (ms)", bailout_ms, 0, 15000, 250, "A Shield on an ally: it does not die while the shield lasts (then its health drains away over 3 s; a takedown saves it). A passive: you come back to full health that drains over this long"),
            SI("team_radius", "Teleport brings allies within", team_radius, 0, 3000, 25, "A Blink: allies this close come along"),
            SI("reveal_all_ms", "Reveal every enemy champion (ms)", reveal_all_ms, 0, 30000, 250, ""),
            SH("Cards and style"),
            SI("cycle_ms", "Cards: each one shows (ms)", cycle_ms, 0, 5000, 50, "The cast turns the cards (its cast stages 1 to 3); the recast picks the one shown; your next autoattack plays it"),
            SI("style_max", "Style grades", style_max, 0, 10, 1, "A passive: every hit with another key than the last adds a grade"),
            SI("style_ms", "Style lasts (ms)", style_ms, 0, 30000, 250, "Lost after this long without a hit"),
            SI("style_pct", "Each grade: + move speed %", style_pct, 0, 100, 1, ""),
            SB("style_need", "Needs the full style", style_need, "Castable only at the highest grade"),
            SH("Forge, portal, shroud, stacks"),
            SB("forge", "Forges items", forge, "One item of yours and of every ally around becomes its masterwork"),
            SB("forge_anywhere", "Buys anywhere", forge_anywhere, "A passive: you buy items anywhere after 3 s without taking damage"),
            SB("portal", "Portal", portal, "From where you stand to the point, while it lasts: champions walking into its start come out at its end"),
            SB("shroud", "Shroud", shroud, "A Field that hides your team inside it"),
            Field{"stack", "Permanent stack per kill", FT::Text, 0, 0, 0, "stat value, e.g. health 50: a kill by this skill (a passive: by you) adds it for good",
                  {}, {}, [](const SkillDef& s) { return s.stack_key == StatKey::Count ? std::string() : std::format("{} {:g}", kStatKeyNames[int(s.stack_key)], s.stack_value / 100.0); }},
            SI("stack_size", "Each stack: + model size", stack_size, 0, 2000, 10, "100 = 1 %"),
            SH("Drain, seeking, grit, avenge"),
            SI("drain_pct", "Drain: heal % of its damage", drain_pct, 0, 500, 5, ""),
            SI("heal_taken_pct", "Heal % of damage taken lately", heal_taken_pct, 0, 500, 5, "Of the damage you took in the last path time (Movement page), or 4 s"),
            SI("untargetable_ms", "Untargetable (ms)", untargetable_ms, 0, 10000, 100, "After the cast nobody can target or hit you (you still walk)"),
            SI("seek_pct", "Seek champions under HP %", seek_pct, 0, 100, 1, "A passive: champions this low are found by you"),
            Field{"seek_who", "Seek whom", FT::Enum, 0, 0, 0, "Enemies are also sensed by you", [](const SkillDef& s) { return int(s.seek_who); }, {"Nobody", "Enemies", "Allies"}, {}, false},
            SI("seek_haste", "Seeking: + move speed %", seek_haste, 0, 300, 5, "While you walk toward them"),
            SI("grit_pct", "Grit: % of damage taken stored", grit_pct, 0, 100, 1, "A passive (up to 25 % of your max HP, lost 4 s after the last hit)"),
            SI("grit_use", "Grit into a shield %", grit_use, 0, 500, 5, "This skill turns your grit into a shield"),
            SB("avenge", "Avenge allies", avenge, "A passive: killing the champion that killed an ally in the last 60 s brings that ally back"),
        }},
        {"Marks, summons, evolution", {  // [fin-kits] [U-614]
            Field{"mark_trigger", "Mark set off by", FT::Mask, 0, 0, 0, "Who sets this skill's mark (Puts mark) off by hitting the marked unit (none = only your skills that use it)",
                  [](const SkillDef& s) { return int(s.mark_trigger); }, {"Ally autoattacks", "Ally skills", "My autoattacks", "My skills"}, {}, false},
            SI("mark_pop", "Mark set off: damage", mark_pop, 0, 5000, 5, "Dealt by you, with this skill's damage type and element"),
            SI("mark_pop_lvl", "Mark set off: + damage per level", mark_pop_lvl, 0, 500, 1, ""),
            SI("mark_pop_hp", "Mark set off: % max HP", mark_pop_hp, 0, 3000, 25, "100 = 1 % of the unit's max health"),
            SI("mark_pop_heal", "Mark set off: heal %", mark_pop_heal, 0, 300, 5, "You heal this % of its damage"),
            Field{"mark_sides", "Marks on a side (vitals)", FT::Enum, 0, 0, 0, "On one random side of the unit, or on all four: only a hit from that side sets it off. A passive with trigger 3 puts one on the nearest enemy champion every passive cooldown",
                  [](const SkillDef& s) { return s.mark_sides == 4 ? 2 : s.mark_sides == 1 ? 1 : 0; }, {"0", "1", "4"}},
            SH("Recast, splits, bounces, returns"),
            SB("pop_recast", "Recast sets it off", pop_recast, "Casting it again (Casts 2+) sets off its waiting blasts and splits its flying projectiles"),
            SB("split", "Splits", split, "A projectile that splits into 2 pieces where it ends"),
            SI("split_deg", "Split: angle", split_deg, 0, 180, 5, "Of each piece from the way (0 = 90, right angles)"),
            SI("split_pct", "Split: damage %", split_pct, 0, 300, 5, "Of each piece"),
            SI("split_range", "Split: piece range", split_range, 0, 3000, 25, "0 = the skill's range"),
            SI("bounce", "Bounces", bounce, 0, 10, 1, "A projectile jumps on to the nearest other enemy after each hit; a blast lands again further along its way"),
            SI("bounce_range", "Bounce reach", bounce_range, 100, 2000, 25, ""),
            SB("returns", "Comes back", returns, "A projectile flies back to you at the end of its way, hitting again"),
            SI("return_pct", "Way back: damage %", return_pct, 0, 1000, 5, "The way back deals this % of the damage (0 = the same)"),  // [U-718]
            Field{"turn_cc", "Where it turns: effect", FT::Enum, 0, 0, 0, "The enemies it touches where it turns get this", [](const SkillDef& s) { return int(s.turn_cc); }, kCcNames},  // [U-718]
            SI("turn_cc_ms", "Where it turns: effect time (ms)", turn_cc_ms, 0, 20000, 100, ""),  // [U-718]
            SI("turn_pull", "Where it turns: pull toward me", turn_pull, 0, 2000, 25, "Units"),  // [U-718]
            SB("recall_drops", "Calls my things back", recall_drops, "Your skills' things on the ground fly back to you as this skill, hitting on the way"),
            SH("Summons act"),
            Field{"summon_ai", "Summons act", FT::Enum, 0, 0, 0, "Follow you; guard their spot (Summon reach: they shoot from over 150); a hidden trap that rushes the first enemy in reach and bursts; a striker that slams a line now and then",
                  [](const SkillDef& s) { return int(s.summon_ai); }, {"Follow me", "Guard its spot", "Hidden trap", "Striker"}, {}, false},
            SI("summon_reach", "Summon reach", summon_reach, 0, 2000, 10, "Follow or guard: its attack reach (over 150: they shoot); trap: how near an enemy sets it off; striker: the slam's length (Width: how wide)"),
            SI("summon_every_ms", "Striker: every (ms)", summon_every_ms, 0, 30000, 250, "0 = 3 s"),
            SB("summon_move", "Moves my summons", summon_move, "Your guarding summons fly to the point, hitting on the way"),
            SH("Evolution and map pickups"),
            Field{"evolve", "Evolves at", FT::Text, 0, 0, 0, "On an evolved skill (the Evolved Q W E R buttons): stat value (attack 160, ability_power 100, attack_speed 100%), level 11, or chakra 11 (a level that counts in every rule set, not only where skills evolve)",
                  {}, {}, [](const SkillDef& s) {
                      return s.evolve_level ? std::format("{} {}", s.chakra ? "chakra" : "level", s.evolve_level)  // ([avl-b4] [U-719] E8)
                           : s.evolve_stat == StatKey::Count ? std::string()
                           : s.evolve_stat == StatKey::AttackSpeed ? std::format("attack_speed {:g}%", (s.evolve_at - 10'000) / 100.0)
                                                                    : std::format("{} {:g}", kStatKeyNames[int(s.evolve_stat)], s.evolve_at / 100.0);
                  }},
            SI("pickup_ms", "Map pickups: every (ms)", pickup_ms, 0, 600000, 1000, "A passive: one of your own pickups appears this often (only your team sees them); walking over one takes it"),
            Field{"pickup_at", "Map pickups: where", FT::Enum, 0, 0, 0, "", [](const SkillDef& s) { return int(s.pickup_at); }, {"Anywhere on the map", "By my fountain"}, {}, false},
            SI("pickup_max", "Map pickups: at most", pickup_max, 0, 20, 1, "0 = 1. Taking one gives this passive's Caught: I get, heal, gold, XP and Empowers my next skills"),
        }},
        {"Bending", {  // [fin-bending] [U-314][U-247] ([U-242] stacking: page Crowd control, [U-739])
            SI("bend_strength", "Bend strength (100 = weight 1.00)", bend_strength, 0, 2000, 10,
               "The heaviest wall it can push: 100 = a standard wall (3 pieces 66 thick); × your elemental strength for earth (ice for waterbenders); 0 = 100"),
            SB("snow_bend", "Bends snow", snow_bend, "Air: takes snow near you (a snow cloud, glacier, ice) and leaves a snow cloud where it lands (Range in 'needs range')"),
            SH("Spirit projection, bending loss, puppets"),
            // [avl-b2] [U-719] Avatar Legends: spirit projection, bending loss, puppets (game/mechanics/legends.cpp)
            SI("project_ms", "Spirit projection (ms)", project_ms, 0, 30000, 250,
               "Your spirit leaves your body this long: the body sits where you stood (a hit on it wakes you, stunned a moment), the spirit cannot be targeted, walks through walls and cannot fight; the recast wakes you"),
            SI("project_sight", "Spirit sees (units)", project_sight, 0, 9000, 50, "How far the projected spirit sees (0 = 2 400)"),
            SI("bend_loss_ms", "Bending loss (ms)", bend_loss_ms, -1, 600000, 1000,
               "An enemy champion hit loses the bending of its last cast bending skill this long (-1: the rest of the match); only an ally Avatar's energybending gives it back"),
            SB("restore_bending", "Gives bending back", restore_bending, "Cast by an Avatar: the allies near you (or its radius) get the bending they lost back"),
            SI("puppet", "Puppets (bloodbending)", puppet, 0, 8, 1,
               "Its Bloodbound makes puppets, at most this many: your move clicks walk them, your attack clicks make them strike (their allies too); with 2 casts the recast makes them cast their first ready skill at the point"),
            SH("Own comet, absorb, quench, guard"),
            // [avl-b4] [U-719] Avatar Legends batch 4 (legends.cpp)
            SI("comet", "Own comet (% of its strength)", comet, 0, 100, 5,
               "For the skill's time you are under your own comet: your firebending's power, sizes, cooldowns and fuel as the comet makes them at this %, 'sky comet' passes for you, your screen turns red"),
            SI("absorb_pct", "Absorb: stored damage % into its hits", absorb_pct, 0, 500, 5,
               "For the skill's duration no damage reaches you, it is stored; each hit of this skill (e.g. its blast when the time ends) deals + this % of it (at most 40 % of the unit's max health)"),
            SB("quench", "Quenches enemy skills", quench, "Casting it destroys the enemy projectiles, blasts still to land and zones within its radius of the point"),
            SI("guard_pct", "Guard: allies' damage taken %", guard_pct, 0, 100, 1, "A passive: this % of the damage ally champions near you take from enemies is taken by you instead"),
            SI("guard_range", "Guard range", guard_range, 0, 3000, 25, "0 = 600"),
            SH("Passengers and momentum"),
            // [avl-b6] [U-719] Avatar Legends batch 6: E5 passengers (legends.cpp)
            SI("passengers", "Passengers (allies who ride)", passengers, 0, 8, 1,
               "Casting it takes this many ally champions near you along for its time (a dash: its way): they move with you and fly when you fly or ride water (ground skills miss them)"),
            SI("passenger_cast", "Passengers may", passenger_cast, 0, 2, 1, "0 = only ride, 1 = cast skills, 2 = cast and autoattack. On the ground a move click steps off"),
            SI("passenger_range", "Passengers: how near", passenger_range, 0, 2000, 25, "How near you an ally must stand to get on (0 = 250)"),
            SI("momentum_ms", "Momentum: full speed after (ms)", momentum_ms, 0, 20000, 250,
               "A passive: running on in one direction builds speed over this time (a sharp turn halves it, standing loses it); full speed is its trigger 10"),
            SI("momentum_pct", "Momentum: speed at full %", momentum_pct, 0, 200, 5, "The haste at full momentum"),
        }},
        {"Vision & stealth", {  // [sec-vision] [U-688]
            Field{"stealth", "Stealth", FT::Enum, 0, 0, 0, "Casting it hides you (a passive: by itself): invisible = only true sight shows you; camouflaged = enemy champions within the radius see you",
                  [](const SkillDef& s) { return int(s.stealth); }, {"none", "invisible", "camouflage"}},
            SI("stealth_ms", "Stealth lasts (ms)", stealth_ms, 0, 600000, 250, "0 = its duration (a passive: it stays)"),
            SI("stealth_wait_ms", "Stealth again after (ms)", stealth_wait_ms, 0, 60000, 250, "It hides you again this long after an attack, a cast or what broke it (a passive: idle time)"),
            Field{"stealth_rules", "Stealth rules", FT::Mask, 0, 0, 0, "What keeps it and what ends it", [](const SkillDef& s) { return int(s.stealth_rules); },
                  {std::begin(kStealthRuleNames), std::end(kStealthRuleNames)}, {}, false},
            SI("camo_r", "Camouflage: detection radius", camo_r, 0, 3000, 10, "Enemy champions this close see you (0 = 400)"),
            SI("stealth_leap", "Ambush: leap reach", stealth_leap, 0, 1500, 10, "From your stealth (a passive: from a bush) your autoattack reaches this much farther: you leap at the target"),
            SH("Ally camouflage and true sight"),
            SB("veil", "Ally camouflage field", veil, "A Field: allies who enter it are camouflaged until it ends; outside it enemies see their silhouettes"),
            SI("veil_haste", "Ally camouflage: + speed %", veil_haste, 0, 200, 1, ""),
            Field{"true_sight_sees", "True sight shows", FT::Mask, 0, 0, 0, "What its true sight shows (none marked = all)", [](const SkillDef& s) { return int(s.true_sight_sees); },
                  {std::begin(kSeeNames), std::end(kSeeNames)}, {}, false},
            SH("Traps"),
            SI("trap_arm_ms", "Trap: arms in (ms)", trap_arm_ms, 0, 30000, 100, "Everybody sees it this long, then it hides"),
            SI("trap_hits", "Trap: hits to break", trap_hits, 0, 50, 1, "Champion autoattacks that break it (0 = its HP)"),
            SI("trap_limit", "Trap: at most", trap_limit, 0, 50, 1, "More: the oldest goes (0 = no limit)"),
            SH("Point-and-click and allies"),
            Field{"target_side", "Point-and-click on", FT::Enum, 0, 0, 0, "Who it may be cast on (auto: ally skills allies, dashes either side, the rest enemies)",
                  [](const SkillDef& s) { return int(s.target_side) + 1; }, {"auto", "enemy", "ally", "both", "self"}},
            Field{"ally_cc", "On an ally: gives", FT::Enum, 0, 0, 0, "Cast on an ally it gives this instead of hurting; an area skill gives it to the allied champions it touches (a Field at every tick)", [](const SkillDef& s) { return int(s.ally_cc); }, kCcNames},
            SI("ally_cc_ms", "On an ally: lasts (ms)", ally_cc_ms, 0, 60000, 100, ""),
            SI("ally_cc_val", "On an ally: strength", ally_cc_val, 0, 100000, 5, "% speed, shield HP …"),
        }},
    };
    return pages;
}
#undef SI
#undef SB
#undef SH

struct ChampField {
    const char* key;
    const char* label;
    int lo, hi, step;
    bool dec;
    const char* tip;
    std::function<int(const ChampionDef&)> get;  // in the unit the file uses (× 100 when dec)
};
const std::vector<ChampField>& champ_fields() {
    static const std::vector<ChampField> f = {
        {"hp", "Health", 100, 3000, 10, false, "", [](const ChampionDef& c) { return c.hp / 100; }},
        {"hp_per_level", "Health per level", 0, 300, 5, false, "", [](const ChampionDef& c) { return c.hp_lvl / 100; }},
        {"attack", "Attack", 0, 300, 1, false, "", [](const ChampionDef& c) { return c.attack / 100; }},
        {"attack_per_level", "Attack per level", 0, 30, 1, false, "", [](const ChampionDef& c) { return c.attack_lvl / 100; }},
        {"ep_per_level", "Elemental power per level", 0, 30, 1, false, "", [](const ChampionDef& c) { return c.ep_lvl / 100; }},
        {"defence", "Defence", 0, 200, 1, false, "", [](const ChampionDef& c) { return c.def / 100; }},
        {"elemental_defence", "Elemental defence", 0, 200, 1, false, "", [](const ChampionDef& c) { return c.edef / 100; }},
        {"move_speed", "Move speed", 100, 800, 5, false, "Units per second", [](const ChampionDef& c) { return c.ms / 100; }},
        {"attack_range", "Attack range", 0, 1200, 5, false, "Edge to edge", [](const ChampionDef& c) { return c.attack_range; }},
        {"attack_speed", "Attack speed", 1, 300, 1, false, "Attacks per second × 100", [](const ChampionDef& c) { return c.as; }},
        {"resource_max", "Resource maximum", 0, 2000, 10, false, "", [](const ChampionDef& c) { return c.res_max / 100; }},
        {"resource_regen", "Resource per second", 0, 100, 1, false, "", [](const ChampionDef& c) { return c.res_regen / 100; }},
        {"model_size", "Model and hitbox size +%", -50, 200, 1, false, "Makes the model and its hitbox bigger together", [](const ChampionDef& c) { return c.model_size / 100; }},
        {"strength", "Strength", 0, 10000, 10, true, "Dota attributes", [](const ChampionDef& c) { return c.str; }},
        {"strength_per_level", "Strength per level", 0, 1000, 5, true, "", [](const ChampionDef& c) { return c.str_lvl; }},
        {"agility", "Agility", 0, 10000, 10, true, "", [](const ChampionDef& c) { return c.agi; }},
        {"agility_per_level", "Agility per level", 0, 1000, 5, true, "", [](const ChampionDef& c) { return c.agi_lvl; }},
        {"intelligence", "Intelligence", 0, 10000, 10, true, "", [](const ChampionDef& c) { return c.intel; }},
        {"intelligence_per_level", "Intelligence per level", 0, 1000, 5, true, "", [](const ChampionDef& c) { return c.int_lvl; }},
        {"coin_last_hit", "Own currency per last hit", 0, 50, 1, false, "Coins that upgrade its skills in the shop", [](const ChampionDef& c) { return int(c.coin_last_hit); }},  // [U-614]
        {"coin_takedown", "Own currency per takedown", 0, 200, 1, false, "", [](const ChampionDef& c) { return int(c.coin_takedown); }},
        {"xp_pct", "XP +%", -90, 200, 5, false, "More (or less) XP from everything", [](const ChampionDef& c) { return int(c.xp_pct); }},
        {"xp_keep_pct", "XP kept when shared %", 0, 100, 5, false, "Of what sharing a kill's XP takes away (100 = always the full XP)", [](const ChampionDef& c) { return int(c.xp_keep_pct); }},
        // [U-614] its own resource bar rules (any of them on: no regeneration, the bar starts empty)
        {"own.per_cast", "Own bar: + per skill cast", 0, 10000, 100, true, "Heat rises with skills, ferocity grows …", [](const ChampionDef& c) { return c.own.per_cast; }},
        {"own.per_auto", "Own bar: + per autoattack hit", 0, 10000, 100, true, "", [](const ChampionDef& c) { return c.own.per_auto; }},
        {"own.per_skill_hit", "Own bar: + per skill hit", 0, 10000, 100, true, "", [](const ChampionDef& c) { return c.own.per_skill_hit; }},
        {"own.per_takedown", "Own bar: + per takedown", 0, 10000, 100, true, "", [](const ChampionDef& c) { return c.own.per_takedown; }},
        {"own.decay", "Own bar: - per second", 0, 10000, 100, true, "It drains after the wait below", [](const ChampionDef& c) { return c.own.decay; }},
        {"own.decay_ms", "Own bar: drains after (ms)", 0, 20000, 250, false, "Without gaining this long", [](const ChampionDef& c) { return c.own.decay_ms; }},
        {"own.at_full", "Own bar: when full", 0, 3, 1, false, "0 nothing, 1 the next skill is empowered (the bar is spent), 2 overheat: silenced, then empty, 3 the second form", [](const ChampionDef& c) { return int(c.own.at_full); }},
        {"own.full_pct", "Own bar full: + damage %", 0, 500, 5, false, "1: the empowered skill; 2: autoattacks while overheated", [](const ChampionDef& c) { return int(c.own.full_pct); }},
        {"own.full_ms", "Own bar full: lasts (ms)", 0, 20000, 250, false, "Overheat: silenced this long", [](const ChampionDef& c) { return c.own.full_ms; }},
        {"own.high_from", "Own bar: danger zone from %", 0, 100, 5, false, "From this much of the bar skills are stronger", [](const ChampionDef& c) { return int(c.own.high_from); }},
        {"own.high_pct", "Own bar: danger zone + damage %", 0, 300, 5, false, "", [](const ChampionDef& c) { return int(c.own.high_pct); }},
    };
    return f;
}

[[nodiscard]] const SkillDef& slot_skill(const ChampionDef& c, char s) {
    if (s >= '1' && s <= '6') return c.combos[std::size_t(s - '1')].skill;  // [U-579][U-641]
    if (s >= 'A' && s <= 'D') return c.form[std::size_t(s - 'A')];        // [U-614]
    if (s >= 'H' && s <= 'K') return c.evolved[std::size_t(s - 'H')];     // [fin-kits]
    if (s >= 'L' && s <= 'O') return c.parts[std::size_t(s - 'L')];       // [U-734]
    if (s >= 'S' && s <= 'V') return c.evolved_more[std::size_t(s - 'S') * 2];      // [U-734] evolved2.q …
    if (s >= 'W' && s <= 'Z') return c.evolved_more[std::size_t(s - 'W') * 2 + 1];  // [U-734] evolved3.q …
    return s == 'p' ? c.p : s == 'w' ? c.w : s == 'e' ? c.e : s == 'r' ? c.r : s == 't' ? c.t : s == 'y' ? c.y : s == 'q' ? c.q_own : s == 'f' ? c.f_own : c.g_own;
}

// [U-734] when a new evolution comes: after the one before (its level / chakra + 5, its stat x 1.5); the first one at level 6
[[nodiscard]] std::string next_evolve(const SkillDef* before) {
    if (!before) return "level 6";
    if (before->evolve_level) return std::format("{} {}", before->chakra ? "chakra" : "level", std::min(before->evolve_level + 5, 30));
    if (before->evolve_stat == StatKey::AttackSpeed) return std::format("attack_speed {:g}%", (before->evolve_at - 10'000) / 100.0 * 1.5);
    if (before->evolve_stat != StatKey::Count) return std::format("{} {:g}", kStatKeyNames[int(before->evolve_stat)], before->evolve_at / 100.0 * 1.5);
    return "level 11";
}

// ================================================================ [U-667] the champion's 3D model (a .glb; copied into the pack on Save)
// Keep Save tied to the exact files inspected, even if a converter rewrites a source in place.
std::optional<Uint32> model_crc(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    std::array<char, 65536> bytes;
    Uint32 crc = 0;
    while (in) {
        in.read(bytes.data(), bytes.size());
        crc = SDL_crc32(crc, bytes.data(), std::size_t(in.gcount()));
    }
    if (!in.eof() || in.bad()) return {};
    return crc;
}

struct ModelEdit {
    std::string glb, lod;
    int near_id = -1, far_id = -1;
    bool loaded = false, from_pack = false, far = false;
    std::optional<Uint32> near_crc, far_crc;
    std::string result;  // the completed build, independent of the next method selection
    [[nodiscard]] int preview() const { return far ? far_id : near_id; }
};

// ================================================================ the app
class Maker {
public:
    bool init(const std::string& open_file);
    void frame();
    void run() {
        std::string drop;
        while (win.begin([&](const SDL_Event& e) {
            if (sets_.active()) return;
            if (e.type == SDL_EVENT_DROP_FILE && e.drop.data && !saving_ && !picker_.active()) drop = e.drop.data;
            if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat && (e.key.mod & SDL_KMOD_CTRL) && !saving_ && !picker_.active() && !discard_) {
                if (e.key.key == SDLK_Z && !(e.key.mod & SDL_KMOD_SHIFT)) wants_undo_ = true;
                if (e.key.key == SDLK_Y || (e.key.key == SDLK_Z && (e.key.mod & SDL_KMOD_SHIFT))) wants_redo_ = true;
            }
        })) {
            if (!drop.empty()) {
                take_drop(drop);
                drop.clear();
            }
            if (sets_.active()) sets_.draw(win); else frame();
            tour();  // [fin-ui]
            win.dirty = dirty_;
            win.end();
        }
    }
    tool::Window win;
    makers::SetDialog sets_;
    // [fin-ui] (a test: EM_MAKER_TOUR=<prefix>: a picture of every tab and every skill page (of the skills P and W), each scrolled to the end, as
    //  <prefix>_<tab>_<slot>_<page>_<scroll>.bmp, then it quits; EM_MAKER_TOUR_SLOTS=pw: the slots to go through)
    void tour() {
        // [U-734] (a test: EM_MAKER_SAVE=<keys>: one more evolution for each of q w e r in it (ww: two on W), then Save, and on W
        //  Save this skill and Save as a type; it prints where each went and quits)
        if (static bool saved = false; !saved && SDL_getenv("EM_MAKER_SAVE")) {
            saved = true;
            for (const char c : std::string_view(SDL_getenv("EM_MAKER_SAVE")))
                if (const std::size_t k = std::string_view("qwer").find(c); k != std::string_view::npos) add_evolution(k);
            save();
            std::println("{}", status_);
            slot_ = 'w';
            save_skill_file(false);
            std::println("{}", status_);
            save_skill_file(true);
            std::println("{}", status_);
            win.leave();
            return;
        }
        static const char* prefix = SDL_getenv("EM_MAKER_TOUR");
        if (!prefix) return;
        static int step = -1, wait = 0;
        static float at = 0;
        static std::vector<std::array<int, 3>> plan;  // tab, page, slot index
        static std::string slots = SDL_getenv("EM_MAKER_TOUR_SLOTS") ? SDL_getenv("EM_MAKER_TOUR_SLOTS") : "pw";
        if (plan.empty()) {
            if (const char* ps = SDL_getenv("EM_MAKER_PRESETS"))  // [U-730] (EM_MAKER_PRESETS=dota 707: the presets of that system and era)
                for (std::size_t i = 0; i < std::size(kStatSystemKeys); ++i)
                    if (std::string_view(ps).starts_with(kStatSystemKeys[i])) preset_sys_ = StatSystem(i), preset_era_ = std::atoi(ps + std::string_view(kStatSystemKeys[i]).size());
            plan.push_back({0, 0, 0});
            for (int sl = 0; sl < int(slots.size()); ++sl)
                for (int pg = 0; pg < int(skill_pages().size()); ++pg) plan.push_back({1, pg, sl});
            plan.push_back({2, 0, 0}), plan.push_back({3, 0, 0}), plan.push_back({4, 0, 0});
            step = 0, wait = 12;
            tab_ = plan[0][0], page_ = plan[0][1], slot_ = slots[0], scroll_ = 0;
        }
        if (--wait > 0) return;
        if (SDL_Surface* pic = SDL_RenderReadPixels(win.ren(), nullptr)) {
            SDL_SaveBMP(pic, std::format("{}_{}_{}_{:02}_{:04}.bmp", prefix, plan[std::size_t(step)][0], slots[std::size_t(plan[std::size_t(step)][2])], plan[std::size_t(step)][1], int(at)).c_str());
            SDL_DestroySurface(pic);
        }
        if (at < scroll_max_) {  // the page goes on below: the next screenful
            at = std::min(scroll_max_, at + (clip_bottom_ - clip_top_) - 40), scroll_ = at, wait = 6;
            return;
        }
        at = 0, scroll_ = 0, wait = 10;
        if (++step >= int(plan.size())) {
            win.leave();
            return;
        }
        const auto& n = plan[std::size_t(step)];
        tab_ = n[0], page_ = n[1], slot_ = slots[std::size_t(n[2])];
    }
    void start_at(int tab, int page, char slot) {
        tab_ = std::clamp(tab, 0, 4), page_ = std::clamp(page, 0, int(skill_pages().size()) - 1);
        if ((kSlots.find(slot) != std::string_view::npos || kCombos.find(slot) != std::string_view::npos || kForms.find(slot) != std::string_view::npos ||
             kEvolved.find(slot) != std::string_view::npos || kParts.find(slot) != std::string_view::npos ||  // ([fin-kits] evolved, [U-734] parts,
             kEvolved2.find(slot) != std::string_view::npos || kEvolved3.find(slot) != std::string_view::npos) && slot)  // evolutions 2 and 3)
            slot_ = slot;
    }
    // a file dropped on the window: by its kind
    void take_drop(const std::string& path) {
        std::string ext = fs::path(path).extension().string();
        for (char& c : ext) c = char(std::tolower(static_cast<unsigned char>(c)));
        if (ext == ".wav") got_file("sound_" + std::string(1, slot_), path);
        else if ((tab_ == 1 || tab_ == 3) && (ext == ".png" || ext == ".bmp"))  // ([U-763] the cast whose look is edited)
            got_file("picture_" + std::string(1, slot_) + (look_stage_ ? std::to_string(look_stage_) : std::string()), path);
        else got_file(ext == ".glb" ? "model" : "build", path);  // [U-667] a .glb is the model; a picture or another 3D file: Blender makes one
    }

private:
    // ---- data
    Draft d_;
    ChampionDef cur_;       // what the game's parser made of the draft (the last valid one)
    std::string error_;
    std::vector<Draft> undo_, redo_;
    int last_drag_ = -1;
    bool gallery_ = true, fit_model_ = true;
    int studio_light_ = 0;
    float gallery_scroll_ = 0;
    std::string gallery_query_, jump_key_, original_text_;
    float jump_to_ = -1;
    std::map<std::string, int> preview_models_;
    bool wants_undo_ = false, wants_redo_ = false;
    int discard_ = 0;
    void history(bool forward);
    void gallery(float x, float y, float w, float h);
    void find_field();
    std::string file_;      // the file it came from ("" = new)
    bool dirty_ = false;
    bool private_source_ = false;
    // ---- view
    int tab_ = 0, page_ = 0;
    int auto_mode_ = 1;  // [U-614] which autoattack mode the Autoattack section edits (1 … 4)
    int look_stage_ = 0;  // [U-763] whose look the Look page edits: 0 the skill's, 1 … 3 a cast stage's own (stageN.vis.*)
    char slot_ = 'w';
    float scroll_ = 0, scroll_max_ = 0;
    // [fin-ui] how far the page may scroll: its height measured when it was drawn
    void scroll_end(float py_end) { scroll_max_ = std::max(0.f, py_end + scroll_ - clip_top_ - (clip_bottom_ - clip_top_) + 14); }
    // [U-731] a tab's scrolled area: clipped, the wheel scrolls it, and what is scrolled out of sight takes no click
    float scroll_begin(float x, float top, float w);
    void scroll_finish(float py, float& y);
    bool inside_ = true, keep_click_ = false;
    // [U-731] sections open and close with a click on their title; all closed at first (EM_MAKER_OPEN=1: all open, for the tour's pictures)
    std::map<std::string, bool> open_;
    std::vector<std::string> sections_now_, sections_last_;  // drawn this frame / last frame (Open all, Close all)
    bool section(const std::string& id, const std::string& title, float x, float& py, float w, int changed = 0, float right = 0);
    void open_close_all(float x, float& py, float w);
    // [U-730] the game system the presets come from: the rows of Own rule values and Stats, the preview's hitbox circle. Count = the
    // game's own (hitbox.system, the lobby's rule set); preset_era_ = a Dota-like era's presets (kDotaEras, 0 = now)
    StatSystem preset_sys_ = StatSystem::Count;
    std::int32_t preset_era_ = 0;
    [[nodiscard]] StatSystem preset_sys() const { return preset_sys_ == StatSystem::Count ? active_hitbox_system() : preset_sys_; }
    [[nodiscard]] std::int32_t preset_rule(RuleKey k) const;
    void preset_button(float x, float y, float w);
    void system_stats(StatSystem s, float x, float& py, float w);
    void part_settings(float x, float& y, float w);  // [U-734] a part's key, time and start, and the phases of that key on a line
    // [U-734] the evolutions of key k (0 Q … 3 R): how many, the row that sets their number, adding (a copy of the one before) and removing the last
    [[nodiscard]] int evolutions(std::size_t k) const;
    void evolution_settings(std::size_t k, float x, float& y, float w);
    void add_evolution(std::size_t k);
    void remove_evolution(std::size_t k);
    [[nodiscard]] const ChampionDef& base_champ() const;  // the champion the draft starts from (base = …)
    std::string tip_, status_;
    std::map<std::string, std::string> typed_;  // text being typed per key
    // preview
    bool playing_ = true;
    float life_ = 0;   // 0 … 1 of the skill
    int speed_ = 100;
    float aim_x_ = 4400, aim_y_ = 3900;
    bool edit_corners_ = false;
    bool look_keys_ = false;  // [U-726] the time page edits the look script's keys (look.keyN), else the hitbox's (keyN)
    // [U-531][U-733] how the model faces and how the camera looks at it (sin of the look down: 0.72 the game camera, 1 from above):
    // a drag turns it to any side and tilts the view, the numbers below glide to a side; the zoom glides too
    OrbitView orbit_ = OrbitView::at(1.5707963f, 0.8038f, 0.4115f);
    float zoom_shown_ = 0.9f;
    bool model_special_ = false;  // [U-536] changing the model's size: only when asked for
    int draw_mode_ = 0;             // [U-536] 1: draw the body's hitbox with the mouse, 2: draw the skill's shape
    std::vector<std::pair<float, float>> stroke_;
    bool stroking_ = false;
    void finish_body_drawing(Dir facing, float cx, float cy, int scale_pct);
    void finish_skill_drawing(Dir facing, float cx, float cy);
    float zooms_[3] = {0.9f, 0.5f, 0.9f};  // each tab keeps its own (a model close, a skill from afar); [U-629] for champions ×3
    double last_t_ = 0;
    std::string anim_key_ = "idle";
    // resources
    std::unique_ptr<Resources> res_;
    std::unique_ptr<r3d::Renderer> r3d_;  // [U-667] the preview's 3D renderer (a stage: the model alone over the preview)
    Audio audio_;
    ModelEdit model_;
    std::map<std::string, std::string> picked_;  // what → file: "sound_w", "picture_w", "icon", "splash"
    int import_n_ = 0;
    // file dialog
    makers::FileChoice file_choice_;
    std::string path_text_;
    void ask_file(const std::string& what, bool picture);
    void got_file(const std::string& what, const std::string& path);
    // picker overlay
    using Pick = makers::Pick;
    makers::Picker picker_;
    // [U-734] saved skills and own types (custom_makers/skills/*.skill, custom_makers/types/*.type: docs/champion-file.md §0b)
    void start_from(char sl, const std::string& v);                       // the skill on slot sl starts from v (a skill, a template)
    void apply_skill_file(char sl, const std::string& path, bool as_copy = false);  // … from a saved skill / type (as_copy: named "… copy")
    void skill_lines(char sl, std::string& from, Pairs& lines) const;    // a skill as its start and its own lines
    void save_skill_file(bool as_type);                                   // the chosen skill into custom_makers/skills/ or types/
    [[nodiscard]] std::vector<Pick> skill_files(bool types) const;        // the saved skills / own types, for a picker
    // [U-734] the look and sound from the game: another skill's look on this skill or cast (pre "" / "stageN."), a sound of the packs
    void copy_look(const std::string& pre, const SkillDef::Visual& v);
    void look_and_sound_pickers(const std::string& pre, float x, float& y, float w);
    void open_picker(std::string title, std::vector<Pick> items, std::function<void(const std::string&)> done);
    // ---- work
    void changed(const Draft& before);
    void reparse();
    void new_champion();
    void open_file(const std::string& file);
    void start_from(const std::string& name);
    [[nodiscard]] std::string unique_name(const std::string& wanted) const;
    void save_as_new(const std::string& name);
    void overwrite();
    bool save(bool keep_private = false);
    bool saving_ = false;
    std::string save_name_;
    int overwrite_armed_ = 0;
    // [U-510] a model built from a picture or a 3D file (Blender, a while)
    SDL_Process* build_proc_ = nullptr;
    std::string build_output_, build_lod_, build_request_;
    int picture_method_ = 0;
    bool build_for_draft_ = false;
    void start_model_build(const std::string& file, bool bind = false);
    void poll_model_build();
    void load_model(const std::string& glb, const std::string& lod = {});
    void load_pack_model();
    // ---- drawing
    void toolbar();
    void tab_champion(float x, float& y, float w);
    void tab_skills(float x, float& y, float w);
    void tab_combined(float x, float& y, float w);  // [U-641]
    void skill_editor(float x, float& y, float w);
    void tab_model(float x, float& y, float w);
    void tab_aspects(float x, float& y, float w);  // [U-680] [fin-aspects]
    void page_shape(float x, float& y, float w);
    void page_time(float x, float& y, float w);
    void page_look(float x, float& y, float w);
    void field_row(const Field& f, float x, float& y, float w);
    void preview(float x, float y, float w, float h);
    void file_row(const std::string& what, const std::string& label, bool picture, float x, float& y, float w);
    bool in_view(float y) const { return y > clip_top_ - 30 && y < clip_bottom_; }
    float clip_top_ = 0, clip_bottom_ = 0;
    [[nodiscard]] int id_for(const std::string& k) const { return int(std::hash<std::string>{}(k) & 0x3fffffff) + 1000; }
    Pairs& kv() { return d_.skill[slot_]; }
    const SkillDef& sk() const { return slot_skill(cur_, slot_); }
    void set_skill(const std::string& k, const std::string& v);
    void set_champ(const std::string& k, const std::string& v);
};

void Maker::reparse() {
    ChampionDef out;
    error_ = parse_champion_text(draft_text(d_), out);
    if (error_.empty()) cur_ = out;
}

void Maker::changed(const Draft& before) {
    if (before == d_) return;
    // [U-775] Keep a whole slider drag as one action.
    if (win.ui.drag < 0 || last_drag_ != win.ui.drag) undo_.push_back(before);
    last_drag_ = win.ui.drag;
    redo_.clear();
    overwrite_armed_ = 0;
    if (undo_.size() > 80) undo_.erase(undo_.begin());
    dirty_ = true;
    reparse();
}

// [U-707] a number the tool writes is the value itself: "-3300" alone means "3300 less than the base" in the file ([U-482]), so a
// negative number gets "=" (cooldown per rank −3300 on a base with −1000 became −4300; every negative field of a copied skill was off)
[[nodiscard]] std::string file_value(const std::string& v) {
    const bool negative = v.size() > 1 && v[0] == '-' && std::ranges::all_of(v.substr(1), [](char c) { return std::isdigit(static_cast<unsigned char>(c)) || c == '.'; });
    return negative ? "=" + v : v;
}

void Maker::set_skill(const std::string& k, const std::string& v) {
    const Draft before = d_;
    set_kv(kv(), k, file_value(v));
    changed(before);
}
void Maker::set_champ(const std::string& k, const std::string& v) {
    const Draft before = d_;
    set_kv(d_.champ, k, file_value(v));
    changed(before);
}

void Maker::new_champion() {
    d_ = {};
    private_source_ = false;
    file_.clear();
    undo_.clear(), redo_.clear();
    gallery_ = true, scroll_ = gallery_scroll_ = 0;
    gallery_query_.clear();
    overwrite_armed_ = 0;
    dirty_ = false;
    model_ = {};
    file_choice_ = {};
    picked_.clear();
    build_for_draft_ = false;
    tab_ = page_ = 0;
    reparse();
}

// [U-519][U-769] a champion of the game (a pack's, an own one): a new own champion that starts from it, under a name of its own
void Maker::start_from(const std::string& name) {
    d_ = {};
    private_source_ = false;
    for (const auto& source : scan_custom_champions())
        if (source.ok && source.name == name && source.local_only) private_source_ = true;
    d_.base = name;
    d_.name = unique_name(name);
    file_.clear();
    undo_.clear(), redo_.clear();
    gallery_ = false, scroll_ = gallery_scroll_ = 0;
    gallery_query_.clear();
    overwrite_armed_ = 0;
    dirty_ = false;
    file_choice_ = {};
    picked_.clear();
    build_for_draft_ = false;
    model_ = {};
    reparse();
    load_pack_model();
    status_ = trf("opened {}", name);
}

[[nodiscard]] std::string Maker::unique_name(const std::string& wanted) const {
    const auto taken = [&](const std::string& n) {
        std::error_code ec;
        if (!champion_file_path(n + ".champ").empty()) return true;  // ([U-734] custom_champions/ or custom_makers/champions/)
        return std::ranges::any_of(champions(), [&](const ChampionDef& c) { return c.name == n; }) ||
               std::ranges::any_of(scan_custom_champions(), [&](const CustomChampionFile& f) { return f.name == n; });
    };
    std::string base = wanted.substr(0, 20);
    while (!base.empty() && (base.back() == ' ' || std::isdigit(static_cast<unsigned char>(base.back())))) base.pop_back();
    if (!taken(wanted)) return wanted;
    for (int i = 2; i < 100; ++i)
        if (const std::string n = std::format("{} {}", base, i); !taken(n)) return n;
    return wanted;
}

void Maker::save_as_new(const std::string& name) {
    const Draft previous = d_;
    const std::string old_file = file_;
    d_.name = unique_name(name.empty() ? d_.name : name);
    file_.clear();
    reparse();
    if (!save(private_source_ || (!old_file.empty() && net::dev_is_private(old_file)))) {
        d_ = previous;
        file_ = old_file;
        reparse();
        dirty_ = true;
    }
}

void Maker::overwrite() { save(); }

void Maker::open_file(const std::string& file) {
    // [U-734] an own champion file from custom_champions/ or custom_makers/champions/ (a path with a folder: that file)
    std::ifstream in(file.find('/') != std::string::npos ? file : champion_file_path(file), std::ios::binary);
    const std::string text((std::istreambuf_iterator<char>(in)), {});
    if (!in || text.empty()) { status_ = trf("Could not read {}", file); return; }
    original_text_ = text;
    d_ = draft_from_text(text);
    private_source_ = net::dev_is_private(fs::path(file).filename().string());
    // An imported path may be the source of a pack. Only the user's own
    // champion folders are overwrite targets. Imported drafts use Save as new.
    file_ = file.find_first_of("/\\") == std::string::npos ? file : std::string{};
    undo_.clear(), redo_.clear();
    gallery_ = false, scroll_ = gallery_scroll_ = 0;
    gallery_query_.clear();
    overwrite_armed_ = 0;
    dirty_ = false;
    file_choice_ = {};
    picked_.clear();
    build_for_draft_ = false;
    model_ = {};
    reparse();
    load_pack_model();
    status_ = trf("opened {}", file);
}

bool Maker::init(const std::string& open) {
    if (!win.embedded() && !win.open("Elemental MOBA - Champion maker", 1600, 900)) return false;
    std::error_code ec;
    fs::create_directories("resourcepacks/_maker", ec);
    res_ = std::make_unique<Resources>();
    res_->init(win.ren(), "_maker");
    res_->set_lobby_packs(default_lobby_packs());  // [U-775] same model and portrait sources as the game
    if (auto r = std::make_unique<r3d::Renderer>(); r->init(win.ren(), true)) r->set_quality(3), r3d_ = std::move(r);  // [U-667] (none: no model shown)
    audio_.init();
    if (!open.empty()) open_file(open);
    else new_champion();
    return true;
}

void Maker::ask_file(const std::string& what, bool picture) {
    static const SDL_DialogFileFilter kPic[] = {{"PNG / BMP", "png;bmp"}};
    static const SDL_DialogFileFilter kWav[] = {{"WAV", "wav"}};
    static const SDL_DialogFileFilter kModel[] = {{"Picture / 3D", "png;jpg;jpeg;webp;bmp;glb;gltf;fbx;obj"}};
    static const SDL_DialogFileFilter kStatic[] = {{"GLB / glTF / FBX / OBJ", "glb;gltf;fbx;obj"}};
    static const SDL_DialogFileFilter kView[] = {{"PNG / JPG / WebP / BMP", "png;jpg;jpeg;webp;bmp"}};
    static const SDL_DialogFileFilter kGlb[] = {{"3D model (glTF binary)", "glb"}};
    file_choice_.open(win.win(), what, what == "build" ? kModel : what == "bind" ? kStatic :
                      (what == "model" || what == "build_rig") ? kGlb : what.starts_with("build_") ? kView : picture ? kPic : kWav);
}

void Maker::got_file(const std::string& what, const std::string& path) {
    std::error_code ec;
    if (!fs::exists(path, ec)) {
        status_ = trf("file not found: {}", path);
        return;
    }
    if (what == "model") return load_model(path);
    if (what == "build") return start_model_build(path);
    if (what == "bind") return start_model_build(path, true);
    picked_[what] = path;
    if (what.starts_with("build_")) {
        status_ = trf("picked {}", fs::path(path).filename().string());
        return;
    }
    if (what.starts_with("sound")) {
        // a copy under a new name in the tool's own pack, so the preview always plays the new file
        const std::string rel = std::format("m{}_{}", ++import_n_, what);
        fs::create_directories("resourcepacks/_maker/sounds", ec);
        fs::copy_file(path, fs::path("resourcepacks/_maker/sounds") / (rel + ".wav"), fs::copy_options::overwrite_existing, ec);
        audio_.play(res_->sound(rel), SoundCat::Effects);
        picked_["play_" + what] = rel;
    } else if (what.starts_with("picture")) {
        const std::string rel = std::format("m{}_{}.png", ++import_n_, what);
        fs::create_directories("resourcepacks/_maker/skills", ec);
        fs::copy_file(path, fs::path("resourcepacks/_maker/skills") / rel, fs::copy_options::overwrite_existing, ec);
        picked_["show_" + what] = rel;
    }
    dirty_ = true;
    status_ = trf("picked {}", fs::path(path).filename().string());
}

// [U-510][U-667] Blender makes the 3D model (.glb) in the background; the tool stays usable
void Maker::start_model_build(const std::string& file, bool bind) {
    if (build_proc_) {
        status_ = tr("a model is being built already");
        return;
    }
    SDL_Time now = 0;
    SDL_GetCurrentTime(&now);
    build_output_ = std::format("resourcepacks/_maker/models3d/m{}_{}_built.glb", now, ++import_n_);
    std::vector<const char*> args{"python3", "tools/art/model_from_file.py", file.c_str(), build_output_.c_str()};
    std::string ext = fs::path(file).extension().string();
    for (char& c : ext) c = char(std::tolower(static_cast<unsigned char>(c)));
    build_lod_.clear();
    const bool picture = ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".webp" || ext == ".bmp";
    build_request_ = bind ? "rig" : "import";
    if (bind || picture) {
        build_lod_ = build_output_.substr(0, build_output_.size() - 4) + "_lod.glb";
        args.insert(args.end(), {"--lod", build_lod_.c_str()});
    }
    if (bind) {
        const auto donor = picked_.find("build_rig");
        if (donor == picked_.end()) return;
        args.insert(args.end(), {"--rig", donor->second.c_str()});
    } else if (picture) {
        static constexpr const char* methods[] = {"auto", "loft", "relief"};
        build_request_ = methods[picture_method_];
        args.insert(args.end(), {"--method", build_request_.c_str()});
        for (const auto& [key, option] : {std::pair{"build_side", "--side"}, std::pair{"build_back", "--back"}}) {
            if (const auto it = picked_.find(key); it != picked_.end()) {
                args.push_back(option);
                args.push_back(it->second.c_str());
            }
        }
    }
    args.push_back(nullptr);
    build_proc_ = SDL_CreateProcess(args.data(), false);
    build_for_draft_ = build_proc_ != nullptr;
    status_ = build_proc_ ? tr("Blender is building the model: this takes some minutes, you can keep working") : std::string(SDL_GetError());
}

void Maker::poll_model_build() {
    if (!build_proc_) return;
    int code = 0;
    if (!SDL_WaitProcess(build_proc_, false, &code)) return;
    SDL_DestroyProcess(build_proc_);
    build_proc_ = nullptr;
    if (!build_for_draft_) return;
    build_for_draft_ = false;
    std::error_code ec;
    if (code != 0 || !fs::is_regular_file(build_output_, ec) || (!build_lod_.empty() && !fs::is_regular_file(build_lod_, ec))) {
        if (build_request_ == "rig")
            status_ = tr("Binding failed. Match the static mesh to the rig's rest pose and facing. Remove props or try a closer rig.");
        else if (build_request_ == "import")
            status_ = tr("Import failed. Check the mesh and Blender installation. Open finished GLBs with Load GLB.");
        else if (build_request_ == "loft")
            status_ = tr("Fitting failed. Separate the arms from the body and show both feet, or try Automatic.");
        else
            status_ = tr("Picture build failed. Check Blender and use a full body against a contrasting background.");
        return;
    }
    load_model(build_output_, build_lod_);
    if (model_.glb != build_output_) return;  // keep the loader's diagnostic and the last usable preview
    std::string method;
    std::ifstream(build_output_ + ".method") >> method;
    if (method == "loft") model_.result = tr("Fitted");
    else if (method == "relief")
        model_.result = build_request_ == "auto" ? tr("Automatic used legacy relief. For a fitted mesh, leave gaps around the arms and legs.")
                                                 : tr("Legacy relief");
    else if (method == "rig") model_.result = tr("Bound to rig");
    else if (method == "import")
        model_.result = r3d_->model(model_.near_id)->clips.empty() ? tr("Static model imported") : tr("Animated model imported");
    if (!model_.result.empty()) status_ = model_.result;
}

// [U-667] a .glb file as the champion's model (the preview reads it now; Save copies it into the pack)
void Maker::load_model(const std::string& glb, const std::string& lod) {
    std::error_code ec;
    if (!lod.empty() && !fs::is_regular_file(lod, ec)) {
        status_ = trf("file not found: {}", lod);
        return;
    }
    const int m = r3d_ ? r3d_->load_model(glb) : -1;
    if (m < 0) {
        status_ = trf("this file could not be read as a 3D model: {}", r3d_ ? std::string(SDL_GetError()) : std::string("no 3D"));
        return;
    }
    const int far = lod.empty() ? -1 : r3d_->load_model(lod);
    const auto near_crc = model_crc(glb), far_crc = lod.empty() ? std::nullopt : model_crc(lod);
    if (!near_crc || (!lod.empty() && (!far_crc || far < 0 || !r3d::matching_lod(*r3d_->model(m), *r3d_->model(far))))) {
        status_ = tr("Check both GLBs. Joints, animation names and durations must match.");
        return;
    }
    build_for_draft_ = false;
    model_ = {glb, lod, m, far, true, false, false, near_crc, far_crc, {}};
    fit_model_ = true;
    dirty_ = true;
    anim_key_ = "idle";
    status_ = r3d_->model(m)->clips.empty() ? tr("Static model imported") : tr("model loaded with its animations");
}

// What the champion has already: its own model, else its base's ([U-707] the game draws the base's too until it has its own)
void Maker::load_pack_model() {
    model_ = {};
    for (const std::string& id : {id_of(d_.name), id_of(d_.base)}) {
        if (id.empty() || !r3d_) continue;
        const auto f = res_->model_file(id);
        if (f.empty()) continue;
        const auto preview = [&](const std::string& path) {
            if (const auto it = preview_models_.find(path); it != preview_models_.end()) return it->second;
            const int m = r3d_->load_model(path);
            if (m >= 0) preview_models_[path] = m;
            return m;
        };
        const int m = preview(f);
        if (m >= 0) {
            const auto lod = res_->model_file(id, true);
            int far = lod.empty() ? -1 : preview(lod);
            if (far >= 0 && !r3d::matching_lod(*r3d_->model(m), *r3d_->model(far))) far = -1;
            model_ = {f, far >= 0 ? lod : "", m, far, true, true, false, {}, {}, {}};
            fit_model_ = true;
            anim_key_ = "idle";
            return;
        }
    }
}

// [U-667] Stage both models before replacing either. Keep displaced files out of the
// active pack, including an old far model when switching to a single imported GLB.
std::string publish_models(const ModelEdit& model, const fs::path& folder, const std::string& id,
                           const fs::path& tmp, const fs::path& target, bool overwrite) {
    struct File {
        fs::path source, dest;
        std::optional<Uint32> crc;
        bool skip = false, backed_up = false, installed = false;
    };
    File files[] = {{model.glb, folder / (id + ".glb"), model.near_crc},
                    {model.lod, folder / (id + "_lod.glb"), model.far_crc}};
    std::error_code ec;
    fs::create_directories(folder, ec);
    if (ec) return trf("could not write {}", folder.generic_string());
    SDL_Time now = 0;
    SDL_GetCurrentTime(&now);
    const fs::path work = fs::path("resourcepacks/_maker/backups") / std::format("{}-{}", now, SDL_GetTicksNS());
    // A direct re-open of the installed near model leaves its sibling alone.
    if (model.lod.empty() && fs::equivalent(files[0].source, files[0].dest, ec)) files[1].skip = true;
    for (auto& f : files) {
        if (f.skip) continue;
        const auto state = fs::symlink_status(f.dest, ec);
        if (state.type() != fs::file_type::not_found && (!overwrite || !fs::is_regular_file(state)))
            return trf("Cannot replace {}. Choose a different name.", f.dest.generic_string());
        if (f.source.empty()) {
            f.skip = !fs::exists(state);
            continue;
        }
        if (!f.crc || model_crc(f.source) != f.crc)
            return trf("Could not verify {}. Reload the model before saving.", f.source.generic_string());
        f.skip = fs::exists(state) && model_crc(f.dest) == f.crc;
    }
    if (!files[0].skip || !files[1].skip) {
        if (!fs::create_directories(work / "new", ec)) return trf("could not write {}", work.generic_string());
    }
    for (auto& f : files) {
        if (f.skip || f.source.empty()) continue;
        const fs::path staged = work / "new" / f.dest.filename();
        if (!fs::copy_file(f.source, staged, ec) || model_crc(staged) != f.crc)
            return trf("Could not verify {}. Reload the model before saving.", f.source.generic_string());
    }
    const auto rollback = [&](const fs::path& failed) {
        for (auto& f : files) {
            if (f.installed) fs::rename(f.dest, work / "new" / f.dest.filename(), ec);
            if (f.backed_up) fs::rename(work / f.dest.filename(), f.dest, ec);
        }
        return trf("Could not write {}. Check backups in {}.", failed.generic_string(), work.generic_string());
    };
    for (auto& f : files) {
        if (f.skip) continue;
        if (fs::exists(f.dest, ec)) {
            if (!overwrite) return rollback(f.dest);
            fs::rename(f.dest, work / f.dest.filename(), ec);
            if (ec) return rollback(f.dest);
            f.backed_up = true;
        }
        if (!f.source.empty()) {
            fs::rename(work / "new" / f.dest.filename(), f.dest, ec);
            if (ec) return rollback(f.dest);
            f.installed = true;
        }
    }
    fs::rename(tmp, target, ec);
    if (ec) return rollback(target);
    return {};
}

bool Maker::save(bool keep_private) {
    if (!error_.empty()) {
        status_ = tr("fix the problem first: it would not load in the game");
        return false;
    }
    // Keep an existing file's real name, including the case and extension.
    const std::string file = file_.empty() ? d_.name + ".champ" : file_;
    const std::string at = file.find('/') == std::string::npos ? champion_file_path(file) : file;
    const fs::path target = at.empty() ? fs::path(kChampionDirs[1]) / file : fs::path(at);
    if (!file_.empty()) {
        std::ifstream in(target, std::ios::binary);
        const std::string current((std::istreambuf_iterator<char>(in)), {});
        if (!in || current != original_text_) {
            status_ = trf("Could not merge external changes. Reopen {} before saving.", file);
            return false;
        }
    } else if (!at.empty() || std::ranges::any_of(champions(), [&](const ChampionDef& c) { return d_.name == c.name; })) {
        status_ = tr("Choose a different name.");
        return false;
    }
    // Test in practice also saves a copy of an edited draft. Reserve its
    // private name before the new file can be picked up by a shared server.
    if (keep_private && !net::dev_keep_private(file)) {
        status_ = trf("could not write {}", "dev_share_private.txt");
        return false;
    }
    std::error_code ec;
    Draft output = d_;
    const std::string id = id_of(d_.name);
    const fs::path pack = "resourcepacks/default";
    const bool publish = model_.loaded && !model_.from_pack;
    const bool replace = publish && !file_.empty() && id_of(draft_from_text(original_text_).name) == id;
    if (publish && !replace) {
        for (const auto& name : {id + ".glb", id + "_lod.glb"}) {
            if (fs::exists(pack / "models3d" / name, ec)) {
                status_ = trf("Cannot replace {}. Choose a different name.", name);
                return false;
            }
        }
    }
    const auto copy = [&](const fs::path& src, const fs::path& dst) {
        if (fs::equivalent(src, dst, ec)) return true;
        fs::create_directories(dst.parent_path(), ec);
        if (!ec && fs::copy_file(src, dst, fs::copy_options::overwrite_existing, ec)) return true;
        status_ = trf("could not write {}", dst.generic_string());
        return false;
    };
    for (const auto& [what, path] : picked_) {
        if (what.starts_with("sound_")) {
            const auto wav = what == "sound_death" ? "death.wav" : "cast_" + what.substr(6) + ".wav";
            if (!copy(path, pack / "sounds/champions" / id / wav)) return false;
        } else if (what.starts_with("picture_") && what.size() > 8) {
            const std::string name = std::format("{}_{}.png", id, what.substr(8));
            if (!copy(path, pack / "skills" / name)) return false;
            set_kv(output.skill[what[8]], what.size() > 9 ? std::format("stage{}.vis.sheet", what[9]) : std::string("vis.sheet"), name);
        } else if (what == "icon" || what == "splash") {
            if (!copy(path, pack / "champions" / id / "base" / (what + fs::path(path).extension().string()))) return false;
        }
    }
    // Validate the actual serialized data, including the final names of imported assets.
    const auto text = draft_text(output);
    ChampionDef verified;
    if (const auto issue = parse_champion_text(text, verified); !issue.empty()) {
        status_ = loc::tr_server(issue);
        return false;
    }
    fs::create_directories(target.parent_path(), ec);
    const fs::path tmp = target.string() + ".tmp-" + std::to_string(SDL_GetTicksNS());
    std::ofstream out(tmp, std::ios::binary);
    out << text;
    out.close();
    if (out && !ec && publish) {
        const fs::path folder = pack / "models3d";
        if (const auto issue = publish_models(model_, folder, id, tmp, target, replace); !issue.empty()) {
            fs::remove(tmp, ec);
            status_ = issue;
            return false;
        }
        for (const auto& name : {id + ".glb", id + "_lod.glb"}) preview_models_.erase((folder / name).string());
    } else if (out && !ec) fs::rename(tmp, target, ec);
    if (!out || ec) {
        status_ = trf("could not write {}", target.generic_string());
        return false;
    }
    file_ = file;
    private_source_ = net::dev_is_private(file);
    original_text_ = text;
    d_ = std::move(output);
    cur_ = verified;
    dirty_ = false;
    status_ = trf("saved {}: switch it on in the game under Own champions", target.generic_string());
    return true;
}

void Maker::open_picker(std::string title, std::vector<Pick> items, std::function<void(const std::string&)> done) {
    picker_.open(win, std::move(title), std::move(items), std::move(done));
}

// ---------------------------------------------------------------- [U-731] scrolled areas and sections
float Maker::scroll_begin(float x, float top, float w) {
    Ui& ui = win.ui;
    clip_top_ = top;
    clip_bottom_ = win.h - 56;
    const SDL_Rect clip{int(x - 8), int(clip_top_), int(w + 16), int(clip_bottom_ - clip_top_)};
    SDL_SetRenderClipRect(win.ren(), &clip);
    if (hover(ui, x, clip_top_, w, clip_bottom_ - clip_top_) && !picker_.active() && !saving_) scroll_ -= ui.wheel * 44;  // (not under a list)
    scroll_ = std::clamp(scroll_, 0.f, scroll_max_);  // [fin-ui] (never past the end of the page: measured last frame, so nothing jumps)
    inside_ = hover(ui, x - 8, clip_top_, w + 16, clip_bottom_ - clip_top_) || ui.drag >= 0 || ui.focus >= 0;
    keep_click_ = ui.clicked;
    if (!inside_) ui.clicked = false;
    return clip_top_ - scroll_;
}

void Maker::scroll_finish(float py, float& y) {
    scroll_end(py);
    if (jump_to_ >= 0) scroll_ = std::min(scroll_max_, jump_to_), jump_to_ = -1;
    SDL_SetRenderClipRect(win.ren(), nullptr);
    makers::scroll_mark(win.ren(), std::min(win.w * 0.5f, 760.f) - 7, clip_top_, clip_bottom_ - clip_top_, scroll_, scroll_max_);
    if (!inside_) win.ui.clicked = keep_click_;
    y = clip_bottom_;
}

bool Maker::section(const std::string& id, const std::string& title, float x, float& py, float w, int changed, float right) {
    static const bool all_open = SDL_getenv("EM_MAKER_OPEN") != nullptr;
    const auto it = open_.try_emplace(id, all_open || id == "m.model").first;
    sections_now_.push_back(id);
    const float hw = w - right + 4, h = 28;
    if (in_view(py)) {
        const std::string note = changed ? trf("{} changed", changed) : std::string();
        makers::section_header(win, x-4, py, hw, clip_top_, clip_bottom_, title, note, it->second);
    }
    py += h + 6;
    return it->second;
}

void Maker::open_close_all(float x, float& py, float w) {
    SDL_Renderer* r = win.ren();
    Ui& ui = win.ui;
    if (in_view(py)) {
        text_fit(r, x, py + 6, tr("Click a title to open or close it."), w - 250, {150, 150, 170});
        if (button(r, ui, x + w - 244, py, 120, 22, tr("Open all")))
            for (const std::string& s : sections_last_) open_[s] = true;
        if (button(r, ui, x + w - 120, py, 120, 22, tr("Close all")))
            for (const std::string& s : sections_last_) open_[s] = false;
    }
    py += 30;
}

// ---------------------------------------------------------------- one setting of a skill
void Maker::field_row(const Field& f, float x, float& y, float w) {
    // [U-707] the rank rules (w_ultimate …) exist only for P W E R T Y: on Q / F / G the file did not load, on a form, an evolved skill or
    // a combination they were never saved
    if (f.key[0] == '_' && std::string_view("pwerty").find(slot_) == std::string_view::npos) return;
    // [U-718] a mask with many names needs more rows of buttons (the loop below wraps at the width)
    float mask_h = 56.f;
    if (f.type == FT::Mask) {
        const float bw = std::min(92.f, (w - 8) / 6);
        const int per = std::max(1, int(w / bw));
        mask_h = std::max(56.f, 16.f + 20.f * float((int(f.names.size()) + per - 1) / per));
    }
    const float rowh = f.type == FT::Mask ? mask_h : f.type == FT::Text ? 46.f : 28.f;  // ([U-596] a gap before the next label)
    if (!jump_key_.empty() && jump_key_ == f.key) {
        jump_to_ = std::max(0.f, y + scroll_ - clip_top_ - 10);
        jump_key_.clear();
    }
    if (!in_view(y)) {
        y += rowh;
        return;
    }
    Ui& ui = win.ui;
    SDL_Renderer* r = win.ren();
    if (hover(ui, x, y, w, rowh) && f.tip && *f.tip) tip_ = tr(f.tip);
    const bool changed_here = get_kv(kv(), f.key) != nullptr;
    switch (f.type) {
        case FT::Int: {
            int v = f.get(sk());
            if (slider(r, ui, id_for(std::string(1, slot_) + f.key), x, y, w - 56, v, f.lo, f.hi, tr(f.label), -kTyped, kTyped)) {
                if (f.step > 1) v = v / f.step * f.step;
                set_skill(f.key, std::to_string(v));
            }
            if (button(r, ui, x + w - 52, y, 24, 22, "-")) set_skill(f.key, std::to_string(std::clamp(f.get(sk()) - f.step, f.lo, f.hi)));
            if (button(r, ui, x + w - 26, y, 24, 22, "+")) set_skill(f.key, std::to_string(std::clamp(f.get(sk()) + f.step, f.lo, f.hi)));
            break;
        }
        case FT::Bool: {
            const bool on = f.get(sk()) != 0;
            if (button(r, ui, x, y, w, 24, std::format("{}: {}", tr(f.label), on ? tr("ON") : tr("OFF")), on)) set_skill(f.key, on ? "0" : "1");
            break;
        }
        case FT::Enum: {
            if (std::string_view(f.key) == "kind") {  // [U-734] the types: a kind alone, an own type or a standard skill (it sets everything)
                if (button(r, ui, x, y, w, 24, std::format("{}: {}", tr(f.label), tr(kKindNames[std::size_t(sk().kind)])))) {
                    std::vector<Pick> items;
                    for (std::string_view n : f.names) items.push_back({tr(n), std::string(n), tr("Only the kind (the numbers stay)")});
                    for (Pick& p : skill_files(true)) items.push_back(std::move(p));
                    for (const auto& [nm, ds] : skill_template_list()) items.push_back({std::string(nm), std::string(nm), tr(ds)});
                    const char sl = slot_;
                    open_picker(tr(f.label), std::move(items), [this, sl](const std::string& val) {
                        if (val.starts_with("file:")) apply_skill_file(sl, val.substr(5));
                        else if (val.starts_with("@")) start_from(sl, val);
                        else set_skill("kind", val);
                    });
                }
                break;
            }
            if (std::string_view(f.key) == "sub") {  // [U-534] every colour of fire by name; the element stays fire
                if (button(r, ui, x, y, w, 24, std::format("{}: {}", tr(f.label), tr(element_shown(sk().sub, sk().heat))))) {
                    std::vector<Pick> items;
                    for (const ElementChoice& c : element_choices()) items.push_back({tr(c.name), c.name, ""});
                    open_picker(tr(f.label), std::move(items), [this](const std::string& val) {
                        for (const ElementChoice& c : element_choices())
                            if (val == c.name) {
                                const bool fire = std::string_view(c.sub) == "Fire" || std::string_view(c.sub) == "BlueFire";
                                set_skill("sub", c.sub);
                                if (fire || sk().heat) set_skill("heat", std::to_string(c.heat));  // (the file holds the number)
                            }
                    });
                }
                break;
            }
            const int v = std::clamp(f.get(sk()), 0, int(f.names.size()) - 1);
            if (button(r, ui, x, y, w, 24, std::format("{}: {}", tr(f.label), tr(f.names[std::size_t(v)])))) {
                std::vector<Pick> items;
                for (std::string_view n : f.names) items.push_back({tr(n), std::string(n), ""});
                const std::string key = f.key;
                // [U-621] a field the file holds as a number (names_in_file off: grapple, heat, cd_reset_if) gets the index
                const bool by_index = !f.names_in_file;
                const std::vector<std::string_view> names = f.names;
                open_picker(tr(f.label), std::move(items), [this, key, by_index, names](const std::string& val) {
                    const auto it = std::ranges::find(names, std::string_view(val));
                    set_skill(key, by_index && it != names.end() ? std::to_string(it - names.begin()) : val);
                });
            }
            break;
        }
        case FT::Text: {
            const std::string key = std::string(1, slot_) + f.key;
            auto [it, fresh] = typed_.try_emplace(key, f.get_text ? f.get_text(sk()) : "");
            if (ui.focus != id_for(key)) it->second = f.get_text ? f.get_text(sk()) : "";
            const std::string before = it->second;
            y += 12;
            text_field(r, ui, id_for(key), x, y, w, it->second, tr(f.label));
            if (it->second != before) {
                std::string v = it->second;
                if (std::string(f.key) == "name") std::erase_if(v, [](char c) { return !(std::isalnum(static_cast<unsigned char>(c)) || c == ' ' || c == '\'' || c == '_' || c == '-'); });
                set_skill(f.key, v);
            }
            y -= 12;
            break;
        }
        case FT::Mask: {
            text(r, x, y + 2, tr(f.label), {210, 210, 220});
            const int v = f.get(sk());
            float bx = x, by = y + 16;
            const float bw = std::min(92.f, (w - 8) / 6);
            for (std::size_t i = 0; i < f.names.size(); ++i) {
                if (bx + bw > x + w) bx = x, by += 20;
                const bool on = (v >> i) & 1;
                if (button(r, ui, bx, by, bw - 2, 18, tr(f.names[i]), on)) {
                    const int nv = v ^ (1 << i);
                    if (f.names_in_file) {
                        std::string list;
                        for (std::size_t j = 0; j < f.names.size(); ++j)
                            if ((nv >> j) & 1) list += (list.empty() ? "" : " ") + std::string(f.names[j]);
                        set_skill(f.key, list.empty() ? " " : list);  // (a space: the line stays and says "nothing")
                    } else {
                        set_skill(f.key, std::to_string(nv));
                    }
                }
                bx += bw;
            }
            break;
        }
        default: break;
    }
    if (changed_here) fill_rect(r, x - 5, y + 2, 2, rowh - 8, {255, 190, 90, 255});  // marked: differs from what it copied
    y += rowh;
}

// ---------------------------------------------------------------- the Shape page
void Maker::page_shape(float x, float& y, float w) {
    SDL_Renderer* r = win.ren();
    Ui& ui = win.ui;
    text_fit(r, x, y, tr("Hitbox shape: click one. The preview shows the exact hitbox."), w, {255, 220, 150});
    y += 18;
    const bool projectile = sk().kind == SkillKind::Bolt || sk().kind == SkillKind::Dash || sk().kind == SkillKind::Wave || sk().kind == SkillKind::Boulder;
    const bool swing = sk().kind == SkillKind::Cone;
    const auto select_shape = [&](Geo g, std::string points = {}) {
        const Draft before = d_;
        set_kv(kv(), "geo", std::string(kGeoNames[std::size_t(g)]));
        if (!points.empty()) set_kv(kv(), "poly", points);
        const bool aimed = from_caster(swing ? FxKind::Cone : FxKind::Burst, g);
        if (g != Geo::Auto) {
            // Supply missing dimensions in the same undo step. Keep sizes already set by the author.
            if (aimed && sk().range <= 0) set_kv(kv(), "range", "450");
            if ((projectile || aimed || g == Geo::Rect || g == Geo::Ellipse) && sk().width <= 0)
                set_kv(kv(), "width", projectile ? "100" : aimed && g != Geo::Line ? "320" : "120");
            if (!aimed && !projectile && sk().radius <= 0) set_kv(kv(), "radius", "180");
            if (g == Geo::Arc || g == Geo::Ring) {
                const int size = aimed ? (sk().range > 0 ? sk().range : 450) : projectile ? (sk().width > 0 ? sk().width / 2 : 50) : (sk().radius > 0 ? sk().radius : 180);
                if (sk().inner <= 0 || sk().inner >= size) set_kv(kv(), "inner", std::to_string(size / 2));
            }
        }
        changed(before);
        draw_mode_ = 0;
        edit_corners_ = g == Geo::Custom && sk().npoly < 6;
        if (edit_corners_) playing_ = false, life_ = 0.5f;
    };
    const float cell = w / 7;
    for (std::size_t i = 0; i < kGeoNames.size(); ++i) {
        const float bx = x + cell * float(i % 7), by = y + 62 * float(i / 7);
        const Geo g = Geo(i);
        const bool sel = sk().geo == g;
        if (button(r, ui, bx, by, cell - 4, 56, "", sel)) select_shape(g);
        const float cx = bx + (cell - 4) / 2, cy = by + 22;
        View v;
        v.cx = 0, v.cy = 0, v.zoom = std::min(.09f, (cell - 10) / 400), v.sw = cx * 2, v.sh = cy * 2;
        const Rgba c = sel ? Rgba{255, 210, 140, 255} : Rgba{200, 205, 225, 255};
        if (geo_is_poly(g)) {
            const FxKind k = swing ? FxKind::Cone : FxKind::Burst;
            const bool aimed = from_caster(k, g);
            const int wide = g == Geo::Line || g == Geo::Rect ? 112 : aimed ? 320 : 190;
            if (g == Geo::Custom && sk().npoly < 6) text(r, cx - 8, cy - 8, "+", c, 2);
            else outline_poly(r, v, fx_poly(k, aimed ? -170 : 0, 0, 170, wide, 340, Dir{}, g, sk().poly.data(), sk().npoly, 155), c, 1.5f);
        } else if (g == Geo::Auto) {
            text(r, cx - 10, cy - 8, "?", c, 2);
        } else {
            ground_ring(r, v, 0, 0, 170, c, 32);
            if (g == Geo::Ring) ground_ring(r, v, 0, 0, 85, c, 24);
        }
        const std::string lab = fit_text(tr(kGeoNames[i]), cell - 8);
        text(r, cx - text_w(lab) / 2, by + 44, lab, {225, 225, 235});
    }
    y += 62 * 2;
    // Ready-to-edit silhouettes use the existing Custom format, including on the wire.
    struct Preset { const char* name; std::initializer_list<std::int8_t> points; };
    static const Preset presets[] = {
        {"Cross", {-30,-100, 30,-100, 30,-30, 100,-30, 100,30, 30,30, 30,100, -30,100, -30,30, -100,30, -100,-30, -30,-30}},
        {"Chevron", {-85,-100, 100,0, -85,100, -85,50, 5,0, -85,-50}},
        {"Arrow", {-100,-26, 10,-26, 10,-75, 100,0, 10,75, 10,26, -100,26}},
        {"Crescent", {-55,-100, 12,-84, 55,-48, 70,0, 55,48, 12,84, -55,100, -10,64, 10,34, 16,0, 10,-34, -10,-64}},
    };
    const float step = w / std::size(presets);
    for (std::size_t i = 0; i < std::size(presets); ++i) {
        const auto& preset = presets[i];
        const float bx = x + step * float(i);
        const bool active = sk().geo == Geo::Custom && sk().npoly == preset.points.size() && std::equal(preset.points.begin(), preset.points.end(), sk().poly.begin());
        if (button(r, ui, bx, y, step - 4, 46, "", active)) {
            std::string list;
            for (auto it = preset.points.begin(); it != preset.points.end(); it += 2) list += std::format("{},{} ", it[0], it[1]);
            select_shape(Geo::Custom, list);
        }
        View v;
        const float cx = bx + step / 2 - 2;
        v.cx = 0, v.cy = 0, v.zoom = 0.12f, v.sw = cx * 2, v.sh = (y + 15) * 2;
        outline_poly(r, v, fx_poly(FxKind::Burst, 0, 0, 100, 0, 0, Dir{}, Geo::Custom, preset.points.begin(), int(preset.points.size())), {220, 218, 198, 255}, 1.5f);
        const std::string lab = fit_text(tr(preset.name), step - 8);
        text(r, cx - text_w(lab) / 2, y + 31, lab, {225, 225, 235});
    }
    y += 52;
    auto num = [&](const char* key, const char* label, int v, int lo, int hi, const char* tip) {
        if (hover(ui, x, y, w, 26) && *tip) tip_ = tr(tip);
        if (slider(r, ui, id_for(std::string(1, slot_) + key), x, y, w - 56, v, lo, hi, tr(label), -kTyped, kTyped)) set_skill(key, std::to_string(v));
        y += 28;
    };
    const Geo g = sk().geo;
    const bool aimed = from_caster(swing ? FxKind::Cone : FxKind::Burst, g);
    num("range", "Range / length", sk().range, 0, 3000, "How far it reaches or flies");
    if (projectile || aimed || g == Geo::Auto || g == Geo::Rect || g == Geo::Ellipse)
        num("width", "Width", sk().width, 0, 1500, "Width of the projectile, line, cone's far side");
    if (!projectile && !aimed) num("radius", "Radius / size", sk().radius, 0, 1200, "Size of blasts, fields and the polygon shapes");
    if (g == Geo::Ring || g == Geo::Arc) num("inner", "Hole in the middle", sk().inner, 0, std::max(1, (aimed ? sk().range : projectile ? sk().width / 2 : sk().radius) - 1), "What is inside the hole is not hit");
    if (hover(ui, x, y, w, 26)) tip_ = tr("Hold the button in the preview and draw any shape: it becomes the exact hitbox of this skill");
    if (button(r, ui, x, y, w, 26, draw_mode_ == 2 ? tr("Now draw in the preview (click again to cancel)") : tr("Draw the shape with the mouse"), draw_mode_ == 2)) {
        draw_mode_ = draw_mode_ == 2 ? 0 : 2;
        edit_corners_ = false;
        if (draw_mode_) playing_ = false, life_ = 0.5f;
    }
    y += 32;
    if (g == Geo::Custom) {
        text_fit(r, x, y + 6, trf("{} / 24 corners", sk().npoly / 2), w * .26f, {210, 210, 220});
        if (button(r, ui, x + w * .27f, y, w * .54f, 24, edit_corners_ ? tr("Done") : tr("Edit corners"), edit_corners_)) {
            edit_corners_ = !edit_corners_;
            if (edit_corners_) draw_mode_ = 0, playing_ = false, life_ = 0.5f;
        }
        if (button(r, ui, x + w * .82f, y, w * .18f, 24, tr("Clear"))) set_skill("poly", "");
        y += 30;
        if (edit_corners_) {
            text_fit(r, x, y, tr("Left click adds a corner. Right click removes the last one."), w, {255, 220, 150});
            y += 18;
        }
    } else {
        edit_corners_ = false;
    }
    y += 6;
    text_fit(r, x, y, tr("Sweet spot: more damage in one part of the hitbox"), w, {255, 180, 240});
    y += 18;
    num("sweet_pct", "Bonus damage %", sk().sweet_pct, 0, 300, "0 = no sweet spot");
    const SweetZone z = sk().sweet_zone;
    const char* const zones[] = {"Auto", "Centre", "Edge", "Tip", "Band"};  // ([U-707] the fifth one is the band from "Starts at %": it said Custom)
    const float zw = (w - 8) / 5;
    for (int i = 0; i < 5; ++i)
        if (button(r, ui, x + zw * float(i), y, zw - 4, 24, tr(zones[i]), z == SweetZone(i))) set_skill("sweet_zone", std::string(kZoneNames[std::size_t(i)]));
    y += 30;
    num("sweet_size", "Its size % (0 = usual)", sk().sweet_size, 0, 100, "How much of the shape");
    if (z == SweetZone::Band) num("sweet_from", "Starts at %", sk().sweet_from, 0, 100, "Where the band begins, from the middle (or the caster)");
}

// ---------------------------------------------------------------- the time page
void Maker::page_time(float x, float& y, float w) {
    SDL_Renderer* r = win.ren();
    Ui& ui = win.ui;
    const SkillDef& d = sk();
    text_fit(r, x, y, tr("The hitbox over the skill's life. Between two keys it changes evenly."), w, {255, 220, 150});
    y += 20;
    // [U-726] two scripts at the same moment of its life: the hitbox's keys, or the look's own (only how it looks, on top of the hitbox)
    if (button(r, ui, x, y, 170, 24, tr("Hitbox script"), !look_keys_)) look_keys_ = false;
    if (button(r, ui, x + 176, y, 170, 24, tr("Look script"), look_keys_)) look_keys_ = true;
    y += 28;
    if (look_keys_) {
        text_fit(r, x, y, tr("Only the look changes, on top of the hitbox (none: the look is exactly the hitbox)"), w, {170, 210, 255});
        y += 18;
    }
    const std::string pre = look_keys_ ? "look." : "";
    const auto& keys = look_keys_ ? d.look_keys : d.keys;
    int n = look_keys_ ? d.look_nkeys : d.nkeys;
    auto write_key = [&](int i, int at, int size, int len, int rot, int fwd) {
        set_skill(std::format("{}key{}", pre, i + 1), std::format("{} {} {} {} {}", at, size, len, rot, fwd));
    };
    for (int i = 0; i < n; ++i) {
        const SkillDef::HitKey k = keys[std::size_t(i)];
        const std::string base = std::format("{}{}key{}", slot_, pre, i);
        text(r, x, y + 2, trf("Key {}", i + 1), {255, 200, 120});
        y += 16;
        int at = k.at, size = k.size, len = k.len, rot = k.rot, fwd = k.fwd;
        bool ch = false;
        ch |= slider(r, ui, id_for(base + "a"), x, y, w, at, 0, 100, tr("At % of its life"), -kTyped, kTyped);
        y += 24;
        ch |= slider(r, ui, id_for(base + "s"), x, y, w, size, 0, 500, tr("Size %"), -kTyped, kTyped);
        y += 24;
        ch |= slider(r, ui, id_for(base + "l"), x, y, w, len, 0, 500, tr("Length %"), -kTyped, kTyped);
        y += 24;
        ch |= slider(r, ui, id_for(base + "r"), x, y, w, rot, -360, 360, tr("Turned (degrees)"), -kTyped, kTyped);
        y += 24;
        ch |= slider(r, ui, id_for(base + "f"), x, y, w, fwd, -1000, 1000, tr("Moved along the aim"), -kTyped, kTyped);
        y += 28;
        if (ch) write_key(i, at, size, len, rot, fwd);
    }
    if (n < 6 && button(r, ui, x, y, 160, 28, tr("Add a key"))) {
        if (n == 0) write_key(0, 0, 100, 100, 0, 0), write_key(1, 100, 100, 100, 0, 0);
        else write_key(n, 100, keys[std::size_t(n - 1)].size, keys[std::size_t(n - 1)].len, keys[std::size_t(n - 1)].rot, keys[std::size_t(n - 1)].fwd);
    }
    if (n > 0 && button(r, ui, x + 170, y, 170, 28, tr("Remove the last key"))) {
        const Draft before = d_;
        // [U-707] its line goes, and key_count says how many stay (a key of the copied skill could not be removed)
        set_kv(kv(), std::format("{}key{}", pre, n), "");
        set_kv(kv(), pre + "key_count", std::to_string(n - 1));
        if (n == 1 && (look_keys_ ? d.nkeys : d.look_nkeys) == 0) set_kv(kv(), "key_loop_ms", get_kv(kv(), "key_loop_ms") ? "" : "0");
        changed(before);
    }
    y += 36;
    int loop = d.key_loop_ms;
    if (hover(ui, x, y, w, 26)) tip_ = tr("Above 0: the keys repeat with this period (a pulsing or spinning hitbox); one clock for the hitbox and the look");
    if (slider(r, ui, id_for(std::string(1, slot_) + "loop"), x, y, w, loop, 0, 5000, tr("Repeats every (ms)"), -kTyped, kTyped)) set_skill("key_loop_ms", std::to_string(loop / 50 * 50));
    y += 30;
    text_fit(r, x, y, tr("Quick:"), w, {210, 210, 220});
    const float qx = x + 60;
    // [U-726] the named scripts (fx_script.hpp kNamedScripts; .champ script = grows / look.script = grows)
    static constexpr const char* kQuick[] = {"Grows", "Shrinks", "Sweeps", "Pulses", "Appears"};
    static_assert(std::size(kQuick) == std::size(kNamedScripts));
    for (std::size_t i = 0; i < std::size(kNamedScripts); ++i)
        if (button(r, ui, qx + 92 * float(i), y - 4, 88, 24, tr(kQuick[i]))) {
            const Draft before = d_;
            set_kv(kv(), pre + "script", std::string(kNamedScripts[i].name));
            for (int k = 1; k <= 6; ++k) set_kv(kv(), std::format("{}key{}", pre, k), "");  // (the script's keys replace the old ones)
            set_kv(kv(), pre + "key_count", "");
            changed(before);
        }
    y += 30;
    text_fit(r, x, y, tr("Cast stages (a skill with more casts): set Casts on the Numbers page, each cast may have its own shape"), w, {150, 150, 170});
    y += 18;
    for (int st = 1; st <= 3 && st <= d.casts; ++st) {
        const SkillDef::CastStage& s = d.stages[std::size_t(st - 1)];
        text(r, x, y + 4, trf("Cast {}", st), {255, 200, 120});
        const std::string pre = std::format("stage{}.", st);
        if (button(r, ui, x + 70, y, 150, 24, std::format("{}: {}", tr("Type"), tr(kKindNames[std::size_t(s.kind)])))) {
            std::vector<Pick> items;
            for (std::string_view nm : kKindNames) items.push_back({tr(nm), std::string(nm), ""});
            open_picker(tr("Type"), std::move(items), [this, pre](const std::string& val) { set_skill(pre + "kind", val); });
        }
        if (button(r, ui, x + 226, y, 150, 24, std::format("{}: {}", tr("Shape"), tr(kGeoNames[std::size_t(s.geo)])))) {
            std::vector<Pick> items;
            for (std::string_view nm : kGeoNames) items.push_back({tr(nm), std::string(nm), ""});
            open_picker(tr("Shape"), std::move(items), [this, pre](const std::string& val) { set_skill(pre + "geo", val); });
        }
        y += 28;
        int dp = s.dmg_pct, rg = s.range, wd = s.width, rd = s.radius;
        const std::string base = std::format("{}st{}", slot_, st);
        if (slider(r, ui, id_for(base + "d"), x, y, w, dp, 0, 500, tr("Damage %"), -kTyped, kTyped)) set_skill(pre + "dmg_pct", std::to_string(dp));
        y += 24;
        if (slider(r, ui, id_for(base + "g"), x, y, w, rg, 0, 3000, tr("Range (0 = the skill's)"), -kTyped, kTyped)) set_skill(pre + "range", std::to_string(rg));
        y += 24;
        if (slider(r, ui, id_for(base + "w"), x, y, w, wd, 0, 1500, tr("Width (0 = the skill's)"), -kTyped, kTyped)) set_skill(pre + "width", std::to_string(wd));
        y += 24;
        if (slider(r, ui, id_for(base + "r"), x, y, w, rd, 0, 1200, tr("Radius (0 = the skill's)"), -kTyped, kTyped)) set_skill(pre + "radius", std::to_string(rd));
        y += 28;
    }
}

void Maker::file_row(const std::string& what, const std::string& label, bool picture, float x, float& y, float w) {
    SDL_Renderer* r = win.ren();
    Ui& ui = win.ui;
    if (button(r, ui, x, y, 240, 26, label)) ask_file(what, picture);
    const auto it = picked_.find(what);
    const std::string shown = it != picked_.end() ? fs::path(it->second).filename().string() : tr("(no file picked)");
    text(r, x + 250, y + 8, fit_text(shown, w - 330), it != picked_.end() ? Rgba{170, 240, 180} : Rgba{150, 150, 170});
    if (!picture && it != picked_.end()) {
        if (const auto p = picked_.find("play_" + what); p != picked_.end() && button(r, ui, x + w - 70, y, 70, 26, tr("Play"))) audio_.play(res_->sound(p->second), SoundCat::Effects);
    }
    y += 30;
}

// ---------------------------------------------------------------- look + sound
void Maker::page_look(float x, float& y, float w) {
    SDL_Renderer* r = win.ren();
    Ui& ui = win.ui;
    // [U-763] a skill with more casts: each cast may look its own way (stageN.vis.*); what a cast does not set is the skill's look
    if (sk().casts < 2 || look_stage_ > std::min<int>(3, sk().casts)) look_stage_ = 0;
    if (sk().casts > 1) {
        text_fit(r, x, y, tr("The look of: the skill, or one cast (what a cast does not set is the skill's; a 4th cast and later look like the skill)"), w, {150, 150, 170});
        y += 18;
        const int n = std::min<int>(3, sk().casts);
        const float bw = (w - 8) / float(n + 1);
        for (int i = 0; i <= n; ++i)
            if (button(r, ui, x + bw * float(i), y, bw - 4, 24, i == 0 ? tr("The skill") : trf("Cast {}", i), look_stage_ == i)) look_stage_ = i;
        y += 32;
    }
    const std::string pre = look_stage_ ? std::format("stage{}.", look_stage_) : std::string();  // (the keys of the look edited)
    const SkillDef::Visual v = look_stage_ ? stage_look(sk(), std::size_t(look_stage_ - 1)) : sk().vis;
    auto num = [&](const char* key, const char* label, int val, int lo, int hi, const char* tip) {
        if (hover(ui, x, y, w, 26) && *tip) tip_ = tr(tip);
        if (slider(r, ui, id_for(std::string(1, slot_) + pre + key), x, y, w - 56, val, lo, hi, tr(label), -kTyped, kTyped)) set_skill(pre + key, std::to_string(val));
        y += 28;
    };
    text_fit(r, x, y, tr("The colour and effects are drawn on the exact hitbox, so they always match its size."), w, {255, 220, 150});
    y += 20;
    look_and_sound_pickers(pre, x, y, w);  // [U-734]
    num("vis.size", "How big it looks %", v.size_pct, 10, 400, "Like a skin for the hitbox: only the look changes, it hits with the real size. The developer view shows the real size");
    {   // colour: R G B
        int cr = int(v.colour >> 16 & 255), cg = int(v.colour >> 8 & 255), cb = int(v.colour & 255);
        bool ch = false;
        const std::string b = std::string(1, slot_) + pre;
        ch |= slider(r, ui, id_for(b + "cr"), x, y, w - 90, cr, 0, 255, tr("Colour: red"));
        fill_rect(r, x + w - 80, y, 70, 72, hex(v.colour ? v.colour : element_colour(base_element(sk().sub))));
        rect(r, x + w - 80, y, 70, 72, {200, 200, 210, 255});
        y += 24;
        ch |= slider(r, ui, id_for(b + "cg"), x, y, w - 90, cg, 0, 255, tr("Colour: green"));
        y += 24;
        ch |= slider(r, ui, id_for(b + "cb"), x, y, w - 90, cb, 0, 255, tr("Colour: blue"));
        y += 28;
        if (ch) set_skill(pre + "vis.colour", std::format("{:06x}", cr << 16 | cg << 8 | cb));
        if (button(r, ui, x, y, 200, 22, tr("The element's own colour"))) set_skill(pre + "vis.colour", "000000");
        y += 28;
    }
    num("vis.fill", "Fill strength (0 = usual)", v.fill, 0, 255, "");
    num("vis.glow", "Glow", v.glow, 0, 255, "A soft light around the shape");
    num("vis.trail", "Trail", v.trail, 0, 11, "A fading trail behind moving skills");
    num("vis.flash", "Flash at start", v.flash, 0, 1, "");
    num("vis.particles", "Sparks", v.particles, 0, 40, "");
    num("vis.mark_ms", "Mark on the ground (ms)", v.mark_ms, 0, 20000, "It stays this long after the skill ends");
    y += 6;
    text_fit(r, x, y, tr("A picture of the skill: it is always stretched to the hitbox"), w, {255, 220, 150});
    y += 18;
    const std::string pic = "picture_" + std::string(1, slot_) + (look_stage_ ? std::to_string(look_stage_) : std::string());  // ([U-763] picture_w2: cast 2's)
    file_row(pic, tr("Pick a picture (PNG)"), true, x, y, w);
    num("vis.frames", "Frames side by side", v.frames, 1, 64, "How many pictures are in a row in the file");
    num("vis.fps", "Frames per second", v.fps, 1, 60, "");
    const char* const modes[] = {"Loops", "Plays once over its life", "Loops and grows with its life"};
    const float mw = (w - 8) / 3;
    for (int i = 0; i < 3; ++i)
        if (button(r, ui, x + mw * float(i), y, mw - 4, 24, tr(modes[i]), v.mode == i)) set_skill(pre + "vis.mode", std::to_string(i));
    y += 34;
    if (look_stage_) {  // [U-763] this cast's own keys off again
        if (button(r, ui, x, y, 320, 24, trf("Cast {}: the skill's look again", look_stage_))) {
            const Draft before = d_;
            std::erase_if(kv(), [&](const auto& p) { return p.first.starts_with(pre + "vis.") || p.first == pre + "sheet"; });
            picked_.erase(pic);
            changed(before);
        }
        y += 34;
    }
    text_fit(r, x, y, tr("Sound when it is cast (WAV)"), w, {255, 220, 150});
    y += 18;
    file_row("sound_" + std::string(1, slot_), tr("Pick a sound"), false, x, y, w);
}

// ---------------------------------------------------------------- tab: the skills
void Maker::tab_skills(float x, float& y, float w) {
    SDL_Renderer* r = win.ren();
    Ui& ui = win.ui;
    const float cw = (w - 8) / float(kSlots.size());
    for (std::size_t i = 0; i < kSlots.size(); ++i) {
        const char s = kSlots[i];
        const std::string key(1, char(std::toupper(static_cast<unsigned char>(s))));
        const bool sel = slot_ == s;
        if (button(r, ui, x + cw * float(i), y, cw - 4, 44, "", sel)) slot_ = s, scroll_ = 0, look_stage_ = 0;
        text(r, x + cw * float(i) + 6, y + 6, key, {255, 220, 150}, 2);
        text_fit(r, x + cw * float(i) + 6, y + 28, tr(slot_skill(cur_, s).name), cw - 16, {225, 225, 235}, 1, 0.65f);  // [fin-lang]
    }
    y += 50;
    if (kCombos.find(slot_) != std::string_view::npos) slot_ = 'w';  // ([U-641] the combinations have their own tab)
    {   // [U-614] the second form's own Q W E R (a Transform skill or a full own bar switches)
        const float bw = (w - 8) / float(kForms.size());
        for (std::size_t i = 0; i < kForms.size(); ++i) {
            const SkillDef& f = cur_.form[i];
            const std::string label = f.kind == SkillKind::None ? trf("Form {}: the normal one", "QWER"[i]) : std::format("{} {}: {}", tr("Form"), "QWER"[i], tr(f.name));
            if (button(r, ui, x + bw * float(i), y, bw - 4, 24, fit_text(label, bw - 14), slot_ == kForms[i])) slot_ = kForms[i], scroll_ = 0;
        }
        y += 30;
        if (kForms.find(slot_) != std::string_view::npos) {
            text_fit(r, x, y, tr("In the second form this skill is on the key (a Transform skill or a full own bar switches the form)."), w, {150, 150, 170});
            y += 22;
        }
    }
    {   // [fin-kits] the evolved Q W E R: the key becomes it for good when its "Evolves at" is reached (page Marks, summons, evolution)
        const float bw = (w - 8) / float(kEvolved.size());
        for (std::size_t i = 0; i < kEvolved.size(); ++i) {
            const SkillDef& f = cur_.evolved[i];
            const std::string label = f.kind == SkillKind::None ? trf("Evolved {}: none", "QWER"[i]) : std::format("{} {}: {}", tr("Evolved"), "QWER"[i], tr(f.name));
            if (button(r, ui, x + bw * float(i), y, bw - 4, 24, fit_text(label, bw - 14), evolution_key(slot_) == int(i))) slot_ = kEvolved[i], scroll_ = 0;
        }
        y += 30;
        if (const int k = evolution_key(slot_); k >= 0) evolution_settings(std::size_t(k), x, y, w);  // [U-734] how many, each one
    }
    {   // [U-734] a skill made of parts: each part is a skill of its own (kind, element, numbers, look), cast by its key's skill at its own time
        const float bw = (w - 8) / float(kParts.size());
        for (std::size_t i = 0; i < kParts.size(); ++i) {
            const SkillDef& f = cur_.parts[i];
            const std::string label = f.kind == SkillKind::None ? trf("Part {}: none", i + 1)
                                                                : trf("Part {}: {} +{} ms", i + 1, "?PQWERTYFG"[std::min<int>(f.part_key, 9)], f.part_at_ms);
            if (button(r, ui, x + bw * float(i), y, bw - 4, 24, fit_text(label, bw - 14), slot_ == kParts[i])) slot_ = kParts[i], scroll_ = 0;
        }
        y += 30;
        if (kParts.find(slot_) != std::string_view::npos) part_settings(x, y, w);
    }
    if (slot_ == 'q' || slot_ == 'f' || slot_ == 'g') {
        text_fit(r, x, y, tr("Its own skill for this key: only this champion can pick it (empty = it uses the shared ones)."), w, {150, 150, 170});
        y += 18;
    }
    skill_editor(x, y, w);
}

// [U-641] the editor of the chosen skill (a key's, a form's, a combination's outcome): start from a skill, swap, empty, its pages
void Maker::skill_editor(float x, float& y, float w) {
    SDL_Renderer* r = win.ren();
    Ui& ui = win.ui;
    const bool combo = kCombos.find(slot_) != std::string_view::npos;
    if (button(r, ui, x, y, 190, 26, tr("Start from a skill"))) {
        std::vector<Pick> items = skill_files(false);  // [U-734] the saved skills and own types first
        for (Pick& p : skill_files(true)) items.push_back(std::move(p));
        for (const auto& [nm, ds] : skill_template_list()) items.push_back({std::string(nm), std::string(nm), tr(ds)});
        for (const ChampionDef& c : champions())
            for (const SkillDef* s : {&c.p, &c.w, &c.e, &c.r, &c.t, &c.y})
                if (!s->name.empty()) items.push_back({std::string(s->name), std::string(s->name), std::format("{} - {}", c.name, tr(s->desc))});
        for (const SkillDef& s : q_options()) items.push_back({std::string(s.name), std::string(s.name), std::format("Q - {}", tr(s.desc))});
        for (const SkillDef& s : specials()) items.push_back({std::string(s.name), std::string(s.name), tr(s.desc)});
        const char sl = slot_;
        open_picker(tr("Start from a skill (it can be changed after)"), std::move(items), [this, sl](const std::string& v) {
            if (v.starts_with("file:")) apply_skill_file(sl, v.substr(5));
            else start_from(sl, v);
        });
    }
    const bool part = kParts.find(slot_) != std::string_view::npos;  // [U-734]
    const int evo_key = evolution_key(slot_);                         // [U-734] an evolution: only the last one can be removed
    if (!combo && !part && evo_key < 0 && button(r, ui, x + 196, y, 190, 26, tr("Put it on another key"))) {
        std::vector<Pick> items;
        for (char s : kSlots)
            if (s != slot_) items.push_back({std::string(1, char(std::toupper(static_cast<unsigned char>(s)))), std::string(1, s), std::string(slot_skill(cur_, s).name)});
        const char sl = slot_;
        open_picker(tr("Swap with the skill on this key"), std::move(items), [this, sl](const std::string& v) {
            const char other = v[0];
            const Draft before = d_;
            // both skills become explicit copies by name, then their changes move with them
            const std::string a(slot_skill(cur_, sl).name), b(slot_skill(cur_, other).name);
            Pairs ka = d_.skill[sl], kb = d_.skill[other];
            const auto ca = d_.copy.find(sl), cb = d_.copy.find(other);
            const std::string sa = ca != d_.copy.end() ? ca->second : std::string(slot_skill(base_champ(), sl).name);  // ([U-769] base_champ: also none)
            const std::string sb = cb != d_.copy.end() ? cb->second : std::string(slot_skill(base_champ(), other).name);
            d_.copy.erase(sl), d_.copy.erase(other);
            if (!sb.empty()) d_.copy[sl] = sb;
            if (!sa.empty()) d_.copy[other] = sa;
            d_.skill[sl] = kb, d_.skill[other] = ka;
            changed(before);
            slot_ = other;
        });
    }
    if (evo_key >= 0) {
        const int n = evolutions(std::size_t(evo_key));
        if (button(r, ui, x + 196, y, 120, 26, tr("Remove it"), false, n > 0 && slot_ == evo_slot(std::size_t(evo_key), n))) remove_evolution(std::size_t(evo_key));
    } else if (button(r, ui, x + (combo || part ? 196 : 392), y, 120, 26, combo || part ? tr("Remove it") : tr("Empty this key"))) {
        const Draft before = d_;
        d_.copy.erase(slot_);
        if (part) d_.skill.erase(slot_);  // [U-734] the whole part
        else if (combo) std::erase_if(d_.skill[slot_], [](const auto& kv) { return !combo_setting(kv.first); });  // [U-641] the skill only: the rule stays
        else {
            d_.skill[slot_].clear();
            set_kv(d_.skill[slot_], "kind", "None");
            set_kv(d_.skill[slot_], "name", "Empty");
        }
        changed(before);
    }
    y += 34;
    {   // [U-734] keep this skill as a saved skill or an own type (custom_makers/), or start it as a copy of a type
        if (hover(ui, x, y, 586, 24)) tip_ = tr("Saved skills and own types are kept in custom_makers/skills and custom_makers/types; Start from a skill and Type list them");
        if (button(r, ui, x, y, 190, 24, tr("Save this skill"))) save_skill_file(false);
        if (button(r, ui, x + 196, y, 190, 24, tr("Save as a type"))) save_skill_file(true);
        if (button(r, ui, x + 392, y, 190, 24, tr("Copy a type"))) {
            std::vector<Pick> items = skill_files(true);
            for (const auto& [nm, ds] : skill_template_list()) items.push_back({std::string(nm), std::string(nm), tr(ds)});
            const char sl = slot_;
            open_picker(tr("Copy a type (then change it and Save as a type)"), std::move(items), [this, sl](const std::string& v) {
                if (v.starts_with("file:")) return apply_skill_file(sl, v.substr(5), true);
                start_from(sl, v);
                const Draft before = d_;
                set_kv(d_.skill[sl], "name", std::format("{} copy", v.substr(1)));
                changed(before);
            });
        }
        y += 30;
    }
    const auto& pages = skill_pages();
    const float nav = std::min(194.f, w * 0.34f);
    if (button(r, ui, x, y, w - nav - 6, 28, std::format("{}/{}  ·  {}", page_ + 1, pages.size(), tr(pages[std::size_t(page_)].title)), true)) {
        std::vector<Pick> items;
        for (std::size_t i = 0; i < pages.size(); ++i)
            items.push_back({tr(pages[i].title), std::to_string(i), tr("Open this page")});
        open_picker(tr("Skill pages"), std::move(items), [this](const std::string& v) { page_ = std::atoi(v.c_str()), scroll_ = 0; });
    }
    if (button(r, ui, x + w - nav, y, nav, 28, tr("Find a setting"))) find_field();
    y += 34;
    const float pw = (w + 4) / 5;
    const auto step = [&](int dir) { page_ = (page_ + dir + int(pages.size())) % int(pages.size()); scroll_ = 0; };
    if (button(r, ui, x, y, pw - 4, 24, tr("Previous"))) step(-1);
    int shortcut = 1;
    for (const auto* key : {"What it is", "Shape", "Look & sound"}) {
        const auto at = std::ranges::find_if(pages, [&](const Page& pg) { return std::string_view(pg.title) == key; });
        if (at != pages.end() && button(r, ui, x + pw*float(shortcut), y, pw - 4, 24, tr(key), page_ == int(at - pages.begin())))
            page_ = int(at - pages.begin()), scroll_ = 0;
        ++shortcut;
    }
    if (button(r, ui, x + 4*pw, y, pw - 4, 24, tr("Next"))) step(1);
    y += 32;
    // ---- what the page holds, scrolled
    float py = scroll_begin(x, y, w) + 4;
    const Page& page = pages[std::size_t(page_)];
    const std::string title = page.title;
    if (title == "Shape") page_shape(x, py, w);
    else if (title == "Change with time") page_time(x, py, w);
    else if (title == "Look & sound") page_look(x, py, w);
    else {
        // [U-731] the page's first fields, then its sections (closed at first): a title shows how many of its fields this skill changes
        if (std::ranges::any_of(page.fields, [](const Field& f) { return f.type == FT::Head; })) open_close_all(x, py, w);
        bool shown = true;
        for (std::size_t i = 0; i < page.fields.size(); ++i) {
            const Field& f = page.fields[i];
            if (f.type != FT::Head) {
                if (shown) field_row(f, x, py, w);
                continue;
            }
            int changed = 0;
            for (std::size_t j = i + 1; j < page.fields.size() && page.fields[j].type != FT::Head; ++j) changed += get_kv(kv(), page.fields[j].key) != nullptr;
            shown = section(title + "." + f.label, tr(f.label), x, py, w, changed);
        }
    }
    const int learned_changed = int(std::ranges::count_if(kv(), [](const auto& p) { return p.first.starts_with("learned"); }));
    if (title == "Ranks & passive" && section(title + ".learned", tr("Stats it gives while it is learned"), x, py, w, learned_changed)) {
        for (std::size_t i = 0; i < sk().learned.size(); ++i) {
            const SkillDef::Learned& l = sk().learned[i];
            const std::string name = l.key == StatKey::Count ? tr("(none)") : std::string(kStatKeyNames[int(l.key)]);
            if (button(r, ui, x, py, 200, 24, name)) {
                std::vector<Pick> items;
                for (int k = 0; k < int(StatKey::Count); ++k) items.push_back({std::string(kStatKeyNames[k]), std::string(kStatKeyNames[k]), ""});
                // [U-707] another stat for this row: the old one goes (it stayed beside the new one; a copied skill's is set to 0)
                const std::string old = l.key == StatKey::Count ? std::string() : std::string(kStatKeyNames[int(l.key)]);
                open_picker(tr("Stat"), std::move(items), [this, old](const std::string& v) {
                    const Draft before = d_;
                    if (!old.empty() && old != v) {
                        const bool own = get_kv(kv(), "learned." + old) || get_kv(kv(), "learned_rank." + old);
                        set_kv(kv(), "learned." + old, own ? "" : "0"), set_kv(kv(), "learned_rank." + old, own ? "" : "0");
                    }
                    set_kv(kv(), "learned." + v, "100");
                    changed(before);
                });
            }
            if (l.key != StatKey::Count) {  // [U-707] in points (it showed hundredths), and per rank too
                const std::string k(kStatKeyNames[int(l.key)]);
                const float sw = (w - 210) / 2 - 4;
                int b = l.base / 100, pr = l.per_rank / 100;
                const auto put = [&](const std::string& key, int v) { set_skill(key + k, l.pct ? std::format("{}%", v) : std::to_string(v * 100)); };
                text(r, x + 210, py + 7, fit_text(tr(l.pct ? "Value %" : "Value"), 70), {200, 200, 210});
                if (slider_bar(r, ui, id_for(std::string(1, slot_) + "ln" + k), x + 284, py, sw - 74 - 62, 58, b, -500, 1000)) put("learned.", b);
                text(r, x + 214 + sw, py + 7, fit_text(tr("Per rank"), 70), {200, 200, 210});
                if (slider_bar(r, ui, id_for(std::string(1, slot_) + "lr" + k), x + 288 + sw, py, sw - 74 - 62, 58, pr, -200, 500)) put("learned_rank.", pr);
            }
            py += 28;
        }
    }
    scroll_finish(py, y);
}

// ---------------------------------------------------------------- [U-641] tab: combined abilities
// Up to 6 per champion, each one of two kinds: keys pressed together [U-579], or skills that MEET in the world [U-640]
// (own keys, another champion's skill, an element / sub-element / kind; a level, or a unique skill of its own). One format
// with the game's built-in table (core/combos.hpp); the skill is edited with the same pages as every other skill.
void Maker::tab_combined(float x, float& y, float w) {
    SDL_Renderer* r = win.ren();
    Ui& ui = win.ui;
    if (kCombos.find(slot_) == std::string_view::npos) slot_ = kCombos[0];
    const std::size_t ci = std::size_t(slot_ - '1');
    const ChampionDef::Combo& k = cur_.combos[ci];
    auto keys_text = [](const ChampionDef::Combo& c, const char* sep) {
        std::string t;
        for (std::uint8_t sl : c.keys)
            if (sl) t += (t.empty() ? "" : sep) + std::string(1, "PQWERTYFG"[sl]);
        return t;
    };
    // a part as the file writes it ("key W", "element Fire", "skill Gust Push" …)
    auto part_file = [](const MixPart& p) -> std::string {
        switch (p.by) {
            case MixBy::Element: return std::format("element {}", element_name(Element(p.value)));
            case MixBy::Sub: return std::format("sub {}", kSubNames[std::min<std::size_t>(p.value, kSubNames.size() - 1)]);
            case MixBy::Kind: return std::format("kind {}", kKindNames[std::min<std::size_t>(p.value, kKindNames.size() - 1)]);
            case MixBy::Skill: return std::format("skill {}", p.skill);
            case MixBy::Key: return std::format("key {}", "PQWERTYFG"[std::min<int>(p.value, 8)]);
            case MixBy::None: break;
        }
        return "";
    };
    auto rule_text = [&](const ChampionDef::Combo& c) {
        if (c.meets()) {
            std::string t;
            for (const MixPart& p : c.meet.parts)
                if (p.by != MixBy::None) t += (t.empty() ? "" : " + ") + mix_part_text(p);
            return std::format("{} → {}", t, mix_rule_name(c.meet, c.skill.kind != SkillKind::None ? &c.skill : nullptr));
        }
        return c.skill.kind == SkillKind::None ? std::string() : std::format("{}: {}", keys_text(c, " + "), tr(c.skill.name));
    };
    text(r, x, y, fit_text(tr("Combined abilities: skills that meet in the world, or keys pressed together"), w, 2), {255, 220, 150}, 2);
    y += 26;
    text_fit(r, x, y, tr("Meeting skills: a moving skill through another's area, or two hits on one target within 1 s. Own skills combine only for Avatars."), w, {150, 150, 170});
    y += 22;
    {
        const float bw = (w - 8) / 3;
        for (std::size_t i = 0; i < kCombos.size(); ++i) {
            const std::string t = rule_text(cur_.combos[i]);
            const std::string label = std::format("{}: {}", i + 1, t.empty() ? tr("empty") : t);
            if (button(r, ui, x + bw * float(i % 3), y + 28 * float(i / 3), bw - 4, 24, fit_text(label, bw - 14), slot_ == kCombos[i])) slot_ = kCombos[i], scroll_ = 0;
        }
        y += 28 * 2 + 6;
    }
    const auto set_many = [&](std::initializer_list<std::pair<const char*, std::string>> kv) {  // several settings, one undo step
        const Draft before = d_;
        for (const auto& [kk, vv] : kv) set_kv(d_.skill[slot_], kk, vv);
        changed(before);
    };
    // what kind of combination
    const bool meet = k.meets() || (get_kv(kv(), "meet") != nullptr);
    if (button(r, ui, x, y, w / 2 - 4, 26, tr("The skills meet in the world"), meet) && !meet) {
        const ChampionDef& cd = cur_;
        const char first = cd.w.kind != SkillKind::None ? 'W' : 'Q';
        set_many({{"keys", ""}, {"window_ms", ""}, {"any_order", ""}, {"meet", std::format("key {} + element {}", first, element_name(cd.element == Element::Fire ? Element::Air : Element::Fire))}});
    }
    if (hover(ui, x, y, w / 2 - 4, 26)) tip_ = tr("Two or three skills meet: they combine by a level, or a unique skill of its own appears");
    if (button(r, ui, x + w / 2, y, w / 2, 26, tr("Keys pressed together"), !meet && k.skill.kind != SkillKind::None) && meet)
        set_many({{"meet", ""}, {"who", ""}, {"level", ""}, {"outcome", ""}, {"label", ""}, {"effect", ""}, {"keys", "Q W"}});
    if (hover(ui, x + w / 2, y, w / 2, 26)) tip_ = tr("These keys pressed one after another cast the skill below instead, on the last key");
    y += 34;
    if (!meet) {  // [U-579] keys pressed together
        text_fit(r, x, y, tr("These keys pressed together cast this skill instead, on the last key (its rank, its cooldown)."), w, {150, 150, 170});
        y += 22;
        const std::string tkey = std::string(1, slot_) + "keys", now = keys_text(k, " ");
        auto [it, fresh] = typed_.try_emplace(tkey, now);
        if (ui.focus != id_for(tkey)) it->second = now;
        const std::string before = it->second;
        text_field(r, ui, id_for(tkey), x, y, w - 210, it->second, tr("Keys in order (2 or 3 of Q W E R T Y F G)"));
        if (it->second != before) set_skill("keys", it->second);
        if (button(r, ui, x + w - 200, y, 200, 24, k.any_order ? tr("Any order") : tr("Only in this order"), k.any_order)) set_skill("any_order", k.any_order ? "0" : "1");
        y += 32;
        int window = k.window_ms;
        if (slider(r, ui, id_for(std::string(1, slot_) + "window"), x, y, w - 56, window, 50, 5000, tr("Window (ms)"), -kTyped, kTyped))
            set_skill("window_ms", std::to_string(window / 50 * 50));
        if (button(r, ui, x + w - 52, y, 24, 22, "-")) set_skill("window_ms", std::to_string(std::max(50, k.window_ms - 50)));
        if (button(r, ui, x + w - 26, y, 24, 22, "+")) set_skill("window_ms", std::to_string(std::min(5'000, k.window_ms + 50)));
        y += 30;
    } else {  // [U-640] skills that meet
        // the parts: 2 or 3, each picked from a list
        std::array<std::string, 3> parts;
        for (std::size_t i = 0; i < 3; ++i) parts[i] = part_file(k.meet.parts[i]);
        const float pw = (w - 8) / 3;
        for (std::size_t i = 0; i < 3; ++i) {
            const std::string shown = k.meet.parts[i].by == MixBy::None ? tr(i < 2 ? "pick a part" : "(a third part)") : mix_part_text(k.meet.parts[i]);
            if (button(r, ui, x + pw * float(i), y, pw - 4, 26, fit_text(std::format("{} {}: {}", tr("Part"), i + 1, shown), pw - 14))) {
                std::vector<Pick> items;
                if (i == 2) items.push_back({tr("(none)"), "", ""});
                for (int s = 1; s <= 8; ++s)
                    items.push_back({trf("key {}", "PQWERTYFG"[s]), std::format("key {}", "PQWERTYFG"[s]), tr(slot_skill(cur_, "pqwertyfg"[s]).name)});
                for (int e = 0; e < 4; ++e) items.push_back({std::format("{}: {}", tr("Element"), tr(element_name(Element(e)))), std::format("element {}", element_name(Element(e))), ""});
                for (std::size_t s = 0; s + 1 < kSubNames.size(); ++s)
                    items.push_back({std::format("{}: {}", tr("Sub-element"), tr(kSubElementNames[s])), std::format("sub {}", kSubNames[s]), ""});
                for (std::size_t s = 1; s < kKindNames.size(); ++s)
                    items.push_back({std::format("{}: {}", tr("Kind"), kKindNames[s]), std::format("kind {}", kKindNames[s]), tr("any skill of this kind")});
                for (const ChampionDef& c : champions())
                    for (const SkillDef* s : {&c.w, &c.e, &c.r, &c.t, &c.y})
                        if (!s->name.empty() && s->kind != SkillKind::None) items.push_back({std::string(s->name), std::format("skill {}", s->name), std::format("{} - {}", c.name, tr(s->desc))});
                for (const SkillDef& s : q_options()) items.push_back({std::string(s.name), std::format("skill {}", s.name), std::format("Q - {}", tr(s.desc))});
                for (const SkillDef& s : specials()) items.push_back({std::string(s.name), std::format("skill {}", s.name), tr(s.desc)});
                const char sl = slot_;
                open_picker(tr("A part of the combination: one of your keys, an element, a sub-element, a kind of skill or one exact skill"), std::move(items),
                            [this, sl, parts, i](const std::string& v) {
                                std::array<std::string, 3> p = parts;
                                p[i] = v;
                                std::string t;
                                for (const std::string& s : p)
                                    if (!s.empty()) t += (t.empty() ? "" : " + ") + s;
                                const Draft before = d_;
                                set_kv(d_.skill[sl], "meet", t);
                                changed(before);
                            });
            }
        }
        y += 34;
        // who, level, its generic effect, its name
        text(r, x, y + 4, tr("Who:"), {200, 200, 210});
        const char* const kWho[] = {"ally", "own", "both"};
        const char* const kWhoLabel[] = {"With an ally's skill", "Own skills (Avatars)", "Both"};
        for (int i = 0; i < 3; ++i)
            if (button(r, ui, x + 80 + (w - 80) / 3 * float(i), y, (w - 80) / 3 - 4, 24, tr(kWhoLabel[i]), k.meet.who == std::uint8_t(i + 1)))
                set_skill("who", i == 2 ? "" : kWho[i]);
        y += 30;
        text(r, x, y + 4, tr("Level:"), {200, 200, 210});
        for (int i = 0; i < 4; ++i) {
            const float bx = x + 80 + (w - 80) / 4 * float(i), bw = (w - 80) / 4 - 4;
            const std::string name = tr(kMixLevelNames[std::size_t(i)]) + (kMixLevelPct[std::size_t(i)] ? std::format(" +{}%", kMixLevelPct[std::size_t(i)]) : std::string());
            if (button(r, ui, bx, y, bw, 24, fit_text(name, bw - 10), k.meet.level == MixLevel(i))) set_skill("level", i == 0 ? "" : std::string(kMixLevelNames[std::size_t(i)]));
            if (hover(ui, bx, y, bw, 24))
                tip_ = mix_level_text(MixLevel(i)) + ". " + trf("2 abilities: +{}%, 3: +{}%. Every skill still deals its own damage", mix_pct(MixLevel(i), 2), mix_pct(MixLevel(i), 3));
        }
        y += 30;
        const MixFx fx_now = k.meet.fx;
        if (button(r, ui, x, y, w, 24, fit_text(std::format("{}: {}", tr("What spreads"), fx_now == MixFx::None ? tr("the pair's own") : tr(kMixFx[std::size_t(fx_now)].says)), w - 14))) {
            std::vector<Pick> items{{tr("the pair's own (from the table)"), "", ""}};
            for (std::size_t f = 1; f < std::size(kMixFx); ++f) items.push_back({tr(kMixFx[f].says), std::string(kMixFxNames[f]), ""});
            open_picker(tr("What spreads when they meet"), std::move(items), [this](const std::string& v) { set_skill("effect", v); });
        }
        y += 44;  // (the name field's label above it)
        {
            const std::string tkey = std::string(1, slot_) + "label", now(k.meet.name);
            auto [it, fresh] = typed_.try_emplace(tkey, now);
            if (ui.focus != id_for(tkey)) it->second = now;
            const std::string before = it->second;
            text_field(r, ui, id_for(tkey), x, y, w, it->second, tr("Its name (empty = its skill's name)"));
            if (it->second != before) set_skill("label", it->second);
        }
        y += 32;
        // the outcome: the level only, or a unique skill that appears / replaces them
        const bool has_skill = k.skill.kind != SkillKind::None;
        const char* const kOut[] = {"Only the level", "Its own skill appears", "Its own skill replaces them"};
        for (int i = 0; i < 3; ++i) {
            const bool on = i == 0 ? !has_skill : has_skill && k.meet.outcome == i - 1;
            if (button(r, ui, x + (w / 3) * float(i), y, w / 3 - 4, 26, fit_text(tr(kOut[i]), w / 3 - 14), on) && !on) {
                const Draft before = d_;
                if (i == 0) {  // the skill goes, the rule stays
                    d_.copy.erase(slot_);
                    std::erase_if(d_.skill[slot_], [](const auto& p) { return !combo_setting(p.first); });
                } else {
                    if (!has_skill) d_.copy[slot_] = std::string(cur_.w.kind != SkillKind::None ? cur_.w.name : cur_.e.name);
                    set_kv(d_.skill[slot_], "outcome", i == 2 ? "replaces" : "");
                }
                changed(before);
            }
        }
        y += 32;
        if ((k.meet.who & kMixOwn) && !cur_.avatar) {
            text_fit(r, x, y + 4, tr("Own skills combine only for Avatars:"), w - 220, {255, 190, 120});
            if (button(r, ui, x + w - 210, y, 210, 24, tr("Make it an Avatar"))) set_champ("avatar", "1");
            y += 30;
        }
    }
    if (button(r, ui, x, y, 260, 24, tr("Remove the whole combination"))) {
        const Draft before = d_;
        d_.copy.erase(slot_);
        d_.skill[slot_].clear();
        changed(before);
    }
    y += 30;
    if (k.skill.kind == SkillKind::None && meet) {  // no skill of its own: nothing more to edit
        text_fit(r, x, y, tr("It works by its level and the pair's effect. A unique skill: 'Its own skill appears' above."), w, {150, 150, 170});
        y = clip_bottom_ = win.h - 56;
        return;
    }
    text(r, x, y, fit_text(tr(meet ? "Its own skill (cast by this champion where they meet):" : "The skill these keys cast:"), w, 2), {255, 220, 150}, 2);
    y += 26;
    skill_editor(x, y, w);
}

// ---------------------------------------------------------------- [U-734] a part of a skill (a phase)
void Maker::part_settings(float x, float& y, float w) {
    SDL_Renderer* r = win.ren();
    Ui& ui = win.ui;
    const SkillDef& p = slot_skill(cur_, slot_);
    const char key = "?PQWERTYFG"[std::min<int>(p.part_key, 9)];
    text_fit(r, x, y, tr("A part is a skill of its own (type, element, numbers, look): the cast of its key's skill casts it this long after."), w, {150, 150, 170});
    y += 20;
    if (button(r, ui, x, y, 190, 24, trf("Set off by key: {}", key))) {
        std::vector<Pick> items;
        for (const char k : std::string_view("PQWERTYFG")) items.push_back({std::string(1, k), std::string(1, k), std::string(slot_skill(cur_, char(std::tolower(static_cast<unsigned char>(k)))).name)});
        open_picker(tr("The key whose cast sets this part off"), std::move(items), [this](const std::string& v) { set_skill("key", v); });
    }
    if (hover(ui, x + 196, y, 300, 24)) tip_ = tr("From the caster towards the aimed point, or from the aimed point on along the aim");
    if (button(r, ui, x + 196, y, 300, 24, p.part_from == 2 ? tr("Timed volley") :
               p.part_from ? tr("Starts at: the aimed point") : tr("Starts at: the caster"), p.part_from != 0))
        set_skill("from", p.part_from == 0 ? "aim" : p.part_from == 1 &&
                  (p.kind == SkillKind::Bolt || p.kind == SkillKind::Wave) ? "volley" : "caster");
    y += 30;
    int at = p.part_at_ms;
    if (slider(r, ui, id_for(std::string(1, slot_) + "part_at"), x, y, w, at, 0, 10'000, tr("Its time after the key's cast (ms)"), -kTyped, kTyped)) set_skill("at_ms", std::to_string(at / 50 * 50));
    y += 30;
    // the phases of that key on one line: its own cast at 0, then every part of the same key at its time
    std::int32_t end = 1'000;
    for (const SkillDef& q : cur_.parts)
        if (q.kind != SkillKind::None && q.part_key == p.part_key) end = std::max(end, q.part_at_ms + std::max(q.dur_ms, q.delay_ms) + 500);
    const float lx = x + 120, lw = w - 130;
    text(r, x, y + 4, trf("Phases of {}", key), {255, 220, 150});
    fill_rect(r, lx, y + 10, lw, 3, {80, 80, 100, 255});
    struct Mark { std::int32_t ms, len; std::string label; Rgba c; };
    std::vector<Mark> marks{{0, 60, std::string(1, key), {255, 220, 150, 255}}};
    for (std::size_t i = 0; i < cur_.parts.size(); ++i)
        if (const SkillDef& q = cur_.parts[i]; q.kind != SkillKind::None && q.part_key == p.part_key)
            marks.push_back({q.part_at_ms, std::max({60, q.dur_ms, q.delay_ms}), std::to_string(i + 1), slot_ == kParts[i] ? Rgba{255, 190, 90, 255} : Rgba{150, 200, 255, 255}});
    std::ranges::stable_sort(marks, {}, &Mark::ms);
    float label_x = lx - 100;  // (labels at the same time stand side by side)
    for (const Mark& m : marks) {
        const float mx = lx + lw * float(m.ms) / float(end), mw = std::max(4.f, lw * float(m.len) / float(end));
        fill_rect(r, mx, y + 6, mw, 11, m.c);
        label_x = std::max(mx, label_x);
        text(r, label_x, y + 20, m.label, m.c);
        label_x += 14;
    }
    y += 40;
}

// ---------------------------------------------------------------- [U-734] the evolutions of a key
int Maker::evolutions(std::size_t k) const {
    return cur_.evolved[k].kind == SkillKind::None ? 0 : cur_.evolved_more[k * 2].kind == SkillKind::None ? 1 : cur_.evolved_more[k * 2 + 1].kind == SkillKind::None ? 2 : 3;
}

const ChampionDef& Maker::base_champ() const {
    static const ChampionDef kNeutral{};  // [U-769] no base (or one not in the roster): the neutral values
    const auto it = std::ranges::find_if(champions(), [&](const ChampionDef& c) { return c.name == d_.base; });
    return it != champions().end() ? *it : kNeutral;
}

void Maker::evolution_settings(std::size_t k, float x, float& y, float w) {
    SDL_Renderer* r = win.ren();
    Ui& ui = win.ui;
    const int n = evolutions(k);
    text(r, x, y + 5, trf("Evolutions of {}: {}", "QWER"[k], n), {255, 220, 150});
    if (hover(ui, x + 170, y, 62, 24)) tip_ = tr("- removes the last evolution, + adds one: a copy of the one before (or of the key's skill), to change by hand");
    if (button(r, ui, x + 170, y, 28, 24, "-", false, n > 0)) remove_evolution(k);
    if (button(r, ui, x + 204, y, 28, 24, "+", false, n < 3)) add_evolution(k);
    const float bw = (w - 244) / 3;
    for (int s = 1; s <= n; ++s) {
        const char sl = evo_slot(k, s);
        if (button(r, ui, x + 244 + bw * float(s - 1), y, bw - 4, 24, fit_text(std::format("{}: {}", s, tr(slot_skill(cur_, sl).name)), bw - 14), slot_ == sl))
            slot_ = sl, scroll_ = 0;
    }
    y += 30;
    text_fit(r, x, y, tr("The key becomes each evolution for good when its 'Evolves at' is reached (page Marks, summons, evolution)."), w, {150, 150, 170});
    y += 22;
}

void Maker::add_evolution(std::size_t k) {
    const int n = evolutions(k);
    if (n >= 3) return;
    const Draft before = d_;
    const char key = "qwer"[k], to = evo_slot(k, n + 1);
    d_.copy.erase(to), d_.skill.erase(to);
    if (n == 0) {  // the first: the key's skill as it is now (where it starts and its own changes; the key's rank rules stay on the key)
        const auto c = d_.copy.find(key);
        // (a file finds the champions' P W E R T Y skills by name, not an own Q)
        std::string from = c != d_.copy.end() ? c->second : key == 'q' ? std::string() : std::string(slot_skill(base_champ(), key).name);
        if (from.empty()) from = "@bolt";
        d_.copy[to] = from;
        if (const auto sk = d_.skill.find(key); sk != d_.skill.end())
            for (const auto& kv : sk->second)
                if (!kv.first.starts_with("_")) d_.skill[to].push_back(kv);
    } else {  // a copy of the evolution before as the file has it: its later changes go with it, until this one changes them
        d_.copy[to] = std::format("{}.{}", n == 1 ? "evolved" : "evolved2", key);
    }
    std::string name(slot_skill(cur_, key).name);
    if (name.empty() || name == "Empty") name = std::format("{} {}", d_.name, char(std::toupper(static_cast<unsigned char>(key))));
    set_kv(d_.skill[to], "name", std::format("{} {}", name, std::array{"II", "III", "IV"}[std::size_t(n)]));
    set_kv(d_.skill[to], "evolve", next_evolve(n == 0 ? nullptr : &slot_skill(cur_, evo_slot(k, n))));
    changed(before);
    slot_ = to, scroll_ = 0;
}

void Maker::remove_evolution(std::size_t k) {
    const int n = evolutions(k);
    if (n == 0) return;
    const Draft before = d_;
    const char from = evo_slot(k, n);
    d_.copy.erase(from), d_.skill.erase(from);
    if (slot_skill(base_champ(), from).kind != SkillKind::None) set_kv(d_.skill[from], "kind", "None");  // (the champion it starts from has it)
    changed(before);
    slot_ = evo_slot(k, std::max(1, n - 1)), scroll_ = 0;
}

// ---------------------------------------------------------------- [U-734] saved skills and own types
void Maker::start_from(char sl, const std::string& v) {
    const Draft before = d_;
    d_.copy[sl] = v;
    const bool part = kParts.find(sl) != std::string_view::npos;  // a part keeps its key and time (a new one: on W)
    const bool evo = evolution_key(sl) >= 0;                       // an evolution keeps when it comes
    std::erase_if(d_.skill[sl], [&](const auto& kv) { return !(part && part_setting(kv.first)) && !(evo && kv.first == "evolve"); });
    if (part && !get_kv(d_.skill[sl], "key")) d_.skill[sl].push_back({"key", "W"});
    changed(before);
}

void Maker::apply_skill_file(char sl, const std::string& path, bool as_copy) {
    std::ifstream in(path, std::ios::binary);
    std::string from, name;
    Pairs lines;
    for (std::string line; std::getline(in, line);) {
        if (const auto h = line.find(" #"); h != std::string::npos) line.resize(h);
        const auto eq = line.find('=');
        if (line.empty() || line[0] == '#' || eq == std::string::npos) continue;
        auto trim = [](std::string t) {
            while (!t.empty() && (t.back() == ' ' || t.back() == '\t' || t.back() == '\r')) t.pop_back();
            return t.substr(std::min(t.size(), t.find_first_not_of(" \t")));
        };
        const std::string k = trim(line.substr(0, eq)), v = trim(line.substr(eq + 1));
        if (k == "skill") from = v;
        else lines.push_back({k, v});
        if (k == "name") name = v;
    }
    if (from.empty()) {
        status_ = trf("{} has no line 'skill = …' (what it starts from)", path);
        return;
    }
    start_from(sl, from);
    const Draft before = d_;
    for (const auto& [k, v] : lines) set_kv(d_.skill[sl], k, v);
    if (as_copy) set_kv(d_.skill[sl], "name", std::format("{} copy", name.empty() ? fs::path(path).stem().string() : name));
    changed(before);
}

void Maker::skill_lines(char sl, std::string& from, Pairs& lines) const {
    // (a copy of the evolution before it, evolved2.w = evolved.w: that one's start and lines first)
    const auto c = d_.copy.find(sl);
    const int k = evolution_key(sl);
    if (c != d_.copy.end() && k >= 0 && (c->second == std::format("evolved.{}", "qwer"[k]) || c->second == std::format("evolved2.{}", "qwer"[k])))
        skill_lines(evo_slot(std::size_t(k), c->second.starts_with("evolved2") ? 2 : 1), from, lines);
    else
        from = c != d_.copy.end() ? c->second : std::string_view("pwerty").find(sl) != std::string_view::npos ? std::string(slot_skill(base_champ(), sl).name) : std::string();
    if (const auto sk = d_.skill.find(sl); sk != d_.skill.end())
        for (const auto& kv : sk->second)
            if (!kv.first.starts_with("_") && kv.first != "evolve" && !(kParts.find(sl) != std::string_view::npos && part_setting(kv.first))) set_kv(lines, kv.first, kv.second);
}

void Maker::save_skill_file(bool as_type) {
    std::string from;
    Pairs lines;
    skill_lines(slot_, from, lines);
    if (from.empty()) {
        status_ = tr("This skill is the base champion's own: start it from a skill first");
        return;
    }
    if (!get_kv(lines, "name")) lines.insert(lines.begin(), {"name", std::string(sk().name)});
    const fs::path dir = as_type ? "custom_makers/types" : "custom_makers/skills";
    std::error_code ec;
    fs::create_directories(dir, ec);
    const fs::path path = dir / (id_of(*get_kv(lines, "name")) + (as_type ? ".type" : ".skill"));
    std::ofstream out(path, std::ios::binary);
    out << std::format("# {} made with the champion maker (docs/champion-file.md 0b)\nskill = {}\n", as_type ? "a skill type" : "a skill", from);
    for (const auto& [k, v] : lines) out << std::format("{} = {}\n", k, v);
    if (!out) {
        status_ = trf("could not write {}", path.generic_string());
        return;
    }
    out.close();
    reload_saved_skills();
    status_ = trf("saved {}", path.generic_string());
}

std::vector<Maker::Pick> Maker::skill_files(bool types) const {
    std::vector<Pick> out;
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(types ? "custom_makers/types" : "custom_makers/skills", ec)) {
        if (e.path().extension() != (types ? ".type" : ".skill")) continue;
        std::ifstream in(e.path(), std::ios::binary);
        std::string name = e.path().stem().string(), desc;
        for (std::string line; std::getline(in, line);) {
            if (line.starts_with("name = ")) name = line.substr(7);
            else if (line.starts_with("desc = ")) desc = line.substr(7);
        }
        out.push_back({name, "file:" + e.path().generic_string(), types ? trf("Own type: {}", desc) : trf("Saved skill: {}", desc)});
    }
    std::ranges::sort(out, {}, &Pick::label);
    return out;
}

// ---------------------------------------------------------------- [U-734] the look and sound from the game
void Maker::copy_look(const std::string& pre, const SkillDef::Visual& v) {
    const Draft before = d_;
    std::erase_if(kv(), [&](const auto& p) { return p.first.starts_with(pre + "vis.") || p.first == pre + "sheet"; });
    const SkillDef::Visual usual{};
    const auto put = [&](const char* key, int val, int was) {
        if (val != was) set_kv(kv(), pre + "vis." + key, std::to_string(val));
    };
    if (v.colour) set_kv(kv(), pre + "vis.colour", std::format("{:06x}", v.colour));
    put("fill", v.fill, usual.fill), put("glow", v.glow, usual.glow), put("trail", v.trail, usual.trail), put("flash", v.flash, usual.flash);
    put("particles", v.particles, usual.particles), put("mark_ms", v.mark_ms, usual.mark_ms), put("size", v.size_pct, usual.size_pct);
    if (!v.sheet.empty()) {
        set_kv(kv(), pre + "vis.sheet", std::string(v.sheet));
        put("frames", v.frames, usual.frames), put("fps", v.fps, usual.fps), put("mode", v.mode, usual.mode);
    }
    picked_.erase("picture_" + std::string(1, slot_) + (pre.empty() ? std::string() : pre.substr(5, 1)));  // (an own picture picked before)
    changed(before);
}

void Maker::look_and_sound_pickers(const std::string& pre, float x, float& y, float w) {
    SDL_Renderer* r = win.ren();
    Ui& ui = win.ui;
    const float bw = std::min(260.f, (w - 8) / 3);
    if (hover(ui, x, y, bw * 3, 24))
        tip_ = tr("No own look: the usual look of its type and element in the loaded game version; the developer view always shows the real hitbox");
    if (button(r, ui, x, y, bw - 4, 24, tr("Copy the look of a game skill"))) {
        std::vector<Pick> items;
        std::vector<const SkillDef*> skills;
        for (const ChampionDef& c : champions())
            for (const SkillDef* s : {&c.p, &c.w, &c.e, &c.r, &c.t, &c.y, &c.q_own, &c.f_own, &c.g_own})
                if (s->kind != SkillKind::None && !s->name.empty()) {
                    const bool own = s->vis.colour || !s->vis.sheet.empty() || s->vis.glow || s->vis.particles || s->vis.trail;
                    items.push_back({std::string(s->name), std::to_string(skills.size()), std::format("{} - {}", c.name, own ? tr("its own look") : tr("the usual look"))});
                    skills.push_back(s);
                }
        open_picker(tr("Copy the look of a game skill"), std::move(items), [this, pre, skills](const std::string& v) {
            copy_look(pre, skills[std::size_t(std::stoi(v))]->vis);
        });
    }
    if (button(r, ui, x + bw, y, bw - 4, 24, tr("The usual look"))) copy_look(pre, {});
    if (button(r, ui, x + bw * 2, y, bw - 4, 24, tr("A sound of the game"))) {
        std::vector<Pick> items;
        std::error_code ec;
        std::vector<fs::path> packs;
        for (const auto& e : fs::directory_iterator("resourcepacks", ec))
            if (e.is_directory() && !e.path().filename().string().starts_with("_")) packs.push_back(e.path());
        std::ranges::sort(packs);
        for (const fs::path& p : packs) {
            for (const auto& e : fs::directory_iterator(p / "sounds", ec))  // the usual sounds of the elements
                if (e.path().filename().string().starts_with("cast_") && e.path().extension() == ".wav")
                    items.push_back({e.path().stem().string(), e.path().generic_string(), trf("{}: the usual sound of an element", p.filename().string())});
            for (const auto& c : fs::directory_iterator(p / "sounds" / "champions", ec))  // every champion's own
                for (const auto& e : fs::directory_iterator(c.path(), ec))
                    if (e.path().filename().string().starts_with("cast_") && e.path().extension() == ".wav")
                        items.push_back({std::format("{} {}", c.path().filename().string(), e.path().stem().string()), e.path().generic_string(), p.filename().string()});
        }
        const std::string what = "sound_" + std::string(1, slot_);
        open_picker(tr("A sound of the game (it is copied with the champion on Save)"), std::move(items), [this, what](const std::string& v) { got_file(what, v); });
    }
    y += 30;
}

// ---------------------------------------------------------------- [U-730] presets from a game system
std::int32_t Maker::preset_rule(RuleKey k) const {  // the value a rule has in the chosen system (hundredths)
    if (preset_sys() == StatSystem::Dota && preset_era_ != 0 && (rule_sections(k) & kSecDota))
        return k == RuleKey::DotaEra ? preset_era_ * 100 : era_default(k, preset_era_);
    return rule_value(k);
}

void Maker::preset_button(float x, float y, float w) {
    SDL_Renderer* r = win.ren();
    Ui& ui = win.ui;
    const StatSystem s = preset_sys();
    std::string now = tr(kStatSystemTitles[std::size_t(s)]);
    for (const DotaEraInfo& e : kDotaEras)
        if (s == StatSystem::Dota && e.era != 0 && e.era == preset_era_) now = trf("Dota-like {}", e.name);
    if (hover(ui, x, y, w, 28)) tip_ = tr("The game system whose values the rows show when not set (rules, stats) and whose hitbox circle the preview draws");
    if (button(r, ui, x, y + 2, w, 24, fit_text(trf("Presets from: {}", now), w - 8))) {
        std::vector<Pick> items;
        for (std::size_t i = 0; i < std::size(kStatSystemKeys); ++i) {
            if (StatSystem(i) != StatSystem::Dota) {
                items.push_back({tr(kStatSystemTitles[i]), kStatSystemKeys[i], ""});
                continue;
            }
            for (const DotaEraInfo& e : kDotaEras)  // a Dota-like patch's own presets (dota.era)
                items.push_back({e.era ? trf("Dota-like {}", e.name) : tr(kStatSystemTitles[i]), std::format("dota {}", e.era), e.era ? tr("The rules of that patch") : ""});
        }
        open_picker(tr("Presets from which game system"), std::move(items), [this](const std::string& v) {
            preset_era_ = v.starts_with("dota ") ? std::atoi(v.c_str() + 5) : 0;
            for (std::size_t i = 0; i < std::size(kStatSystemKeys); ++i)
                if (v.starts_with(kStatSystemKeys[i])) preset_sys_ = StatSystem(i);
        });
    }
}

// the Stats section in another system: its numbers (converted from ours unless written by hand) as "<system>.<key>" lines
void Maker::system_stats(StatSystem s, float x, float& py, float w) {
    SDL_Renderer* r = win.ren();
    Ui& ui = win.ui;
    struct Row {
        PK k;
        const char* label;
        int lo, hi;  // as the slider shows it: written units, or hundredths where dec
        bool dec;
    };
    static constexpr Row kRows[] = {
        {PK::Hp, "Health", 100, 5'000, false}, {PK::HpLvl, "Health per level", 0, 300, false}, {PK::Attack, "Attack", 0, 300, false},
        {PK::AttackLvl, "Attack per level (x 100)", 0, 3'000, true}, {PK::EpLvl, "Elemental power per level (x 100)", 0, 3'000, true},
        {PK::Def, "Defence", 0, 200, false}, {PK::DefLvl, "Defence per level (x 100)", 0, 2'000, true}, {PK::Edef, "Elemental defence", 0, 200, false},
        {PK::EdefLvl, "Elemental defence per level (x 100)", 0, 2'000, true}, {PK::As, "Attack speed", 1, 300, false},
        {PK::AsLvl, "Attack speed per level % (x 100)", 0, 1'000, true}, {PK::Ms, "Move speed", 100, 800, false}, {PK::Range, "Attack range", 0, 1'200, false},
        // (only the Dota-like system has these)
        {PK::Primary, "Primary attribute (0 none, 1 str, 2 agi, 3 int, 4 all)", 0, 4, false}, {PK::Str, "Strength (x 100)", 0, 10'000, true},
        {PK::Agi, "Agility (x 100)", 0, 10'000, true}, {PK::Int, "Intelligence (x 100)", 0, 10'000, true},
        {PK::StrLvl, "Strength per level (x 100)", 0, 1'000, true}, {PK::AgiLvl, "Agility per level (x 100)", 0, 1'000, true},
        {PK::IntLvl, "Intelligence per level (x 100)", 0, 1'000, true}, {PK::TurnRate, "Turn rate (x 100)", 0, 1'000, true},
    };
    const StatProfile p = system_profile(cur_, s);
    text_fit(r, x, py + 4, trf("{}: converted from our own numbers unless written here (each row a '{}.<key>' line)", tr(kStatSystemTitles[std::size_t(s)]),
                               kStatSystemKeys[std::size_t(s)]), w, {150, 150, 170});
    py += 26;
    for (const Row& row : kRows) {
        if (s != StatSystem::Dota && row.k >= PK::Primary) break;
        const std::size_t ki = std::size_t(row.k);
        const std::string key = std::format("{}.{}", kStatSystemKeys[std::size_t(s)], kProfileKeys[ki]);
        const bool own = get_kv(d_.champ, key) != nullptr;
        if (in_view(py)) {
            const std::int32_t stored = profile_value(p, row.k);
            int v = row.dec || kProfileScale[ki] == 1 ? stored : int(std::lround(stored / double(kProfileScale[ki])));
            if (slider(r, ui, id_for("s" + key), x, py, w - 56, v, row.lo, row.hi, own ? tr(row.label) : trf("{} (converted)", tr(row.label)), -kTyped, kTyped))
                set_champ(key, row.dec ? std::format("{:g}", v / 100.0) : std::to_string(v));
            if (own && button(r, ui, x + w - 52, py, 50, 22, tr("Unset"))) set_champ(key, "");
        }
        py += 26;
    }
}

// ---------------------------------------------------------------- tab: the champion
void Maker::tab_champion(float x, float& y, float w) {
    SDL_Renderer* r = win.ren();
    Ui& ui = win.ui;
    float py = scroll_begin(x, y, w) + 16;
    // [U-731] how many lines of the file a section changes (its title shows it, so a closed section still says where the changes are)
    const auto changed_in = [&](const auto& is_mine) { return int(std::ranges::count_if(d_.champ, [&](const auto& kv) { return is_mine(std::string_view(kv.first)); })); };
    {
        const Draft before = d_;
        text_field(r, ui, 10, x, py, 300, d_.name, tr("Champion name"));
        if (d_.name != before.name) changed(before);
    }
    if (button(r, ui, x + 320, py, w - 320, 28, std::format("{}: {}", tr("Base"), d_.base.empty() ? tr("Blank template") : d_.base))) {
        std::vector<Pick> items = {{tr("Blank template"), "", tr("no champion: every number its usual value")}};  // [U-769]
        for (const ChampionDef& c : champions())  // [U-769] every champion in the roster (a pack's, an own one)
            if (c.name != d_.name) items.push_back({std::string(c.name), std::string(c.name), std::format("{} - {}", tr(element_name(c.element)), tr(role_name(c.role)))});
        open_picker(tr("Start from a champion: everything is copied, then you change what you want"), std::move(items), [this](const std::string& v) {
            const Draft before = d_;
            d_.base = v;
            gallery_ = false;
            changed(before);
            if (model_.from_pack || !model_.loaded) load_pack_model();
        });
    }
    py += 38;
    if (button(r, ui, x, py, w, 26, gallery_ ? tr("Show 3D preview") : tr("Browse starting kits"), gallery_))
        gallery_ = !gallery_, ui.focus = -1;
    py += 32;
    open_close_all(x, py, w);
    auto choose = [&](const char* key, const char* label, std::string_view shown, std::vector<std::string_view> values) {
        if (button(r, ui, x, py, w, 24, std::format("{}: {}", tr(label), tr(shown)))) {
            std::vector<Pick> items;
            for (std::string_view n : values) items.push_back({tr(n), std::string(n), ""});
            const std::string k = key;
            open_picker(tr(label), std::move(items), [this, k](const std::string& v) { set_champ(k, v); });
        }
        py += 28;
    };
    const std::vector<std::string_view> elems{"Water", "Earth", "Fire", "Air", "None"}, roles{"Mage", "Marksman", "Fighter", "Tank", "Assassin", "Support"},
        res{"Water", "Fuel", "None", "Ammo", "Energy", "Rage", "Mana"}, attrs{"None", "Strength", "Agility", "Intelligence", "Universal"}, ranges{"Melee", "Ranged"};
    const int basics_changed = changed_in([](std::string_view k) {
        for (std::string_view b : {"element", "sub", "auto_heat", "auto_look", "role", "range", "resource", "attr", "mage", "crits", "spirit_return", "groups", "avatar", "dark", "innate", "colour", "coin_name"})
            if (k == b) return true;
        return false;
    });
    if (section("c.basics", tr("Element, role and resource"), x, py, w, basics_changed)) {
        choose("element", "Element", elems[std::size_t(cur_.element)], elems);
        if (button(r, ui, x, py, w, 24, std::format("{}: {}", tr("Autoattack element"), tr(element_shown(cur_.sub, cur_.auto_heat))))) {  // [U-534]
            std::vector<Pick> items;
            for (const ElementChoice& c : element_choices()) items.push_back({tr(c.name), c.name, ""});
            open_picker(tr("Autoattack element"), std::move(items), [this](const std::string& val) {
                for (const ElementChoice& c : element_choices())
                    if (val == c.name) {
                        const Draft before = d_;
                        set_kv(d_.champ, "sub", c.sub);
                        set_kv(d_.champ, "auto_heat", std::to_string(c.heat));
                        changed(before);
                    }
            });
        }
        py += 28;
        {  // [U-684] the look of its autoattack (the projectile of a ranged champion, the impact of a melee one): by its theme unless set
            const auto words = [](std::string_view id) {  // WaterOrb → "Water orb" (the text the picker shows and translates)
                std::string out;
                for (const char ch : id) {
                    if (std::isupper(static_cast<unsigned char>(ch)) && !out.empty()) out += ' ';
                    out += out.empty() || out.back() == ' ' ? ch : char(std::tolower(static_cast<unsigned char>(ch)));
                }
                return out;
            };
            const std::string now = words(kAutoLookNames[cur_.auto_look ? cur_.auto_look : std::size_t(auto_look_of(cur_))]);
            if (hover(ui, x, py, w, 24)) tip_ = tr("The look of the autoattack's projectile (ranged) or impact (melee); Auto = fits its theme");
            if (button(r, ui, x, py, w, 24, fit_text(std::format("{}: {}", tr("Autoattack look"), cur_.auto_look ? tr(now) : tr("Auto") + " - " + tr(now)), w - 8))) {
                std::vector<Pick> items;
                for (std::size_t i = 0; i < std::size(kAutoLookNames); ++i) items.push_back({tr(i ? words(kAutoLookNames[i]) : "Auto"), std::string(kAutoLookNames[i]), ""});
                open_picker(tr("Autoattack look"), std::move(items), [this](const std::string& v) { set_champ("auto_look", v); });
            }
            py += 28;
        }
        choose("role", "Role", roles[std::size_t(cur_.role)], roles);
        choose("range", "Range", ranges[cur_.range == Range::Ranged ? 1 : 0], ranges);
        choose("resource", "Resource", res[std::size_t(cur_.resource)], res);
        choose("attr", "Primary attribute (Dota)", attrs[std::min<std::size_t>(cur_.attr, 4)], attrs);
        if (hover(ui, x, py, w, 24)) tip_ = tr("Mages scale with elemental power, others with attack or ability power");
        if (button(r, ui, x, py, w / 2 - 4, 24, std::format("{}: {}", tr("Mage"), cur_.mage ? tr("ON") : tr("OFF")), cur_.mage)) set_champ("mage", cur_.mage ? "0" : "1");
        if (button(r, ui, x + w / 2, py, w / 2 - 4, 24, std::format("{}: {}", tr("Can crit"), cur_.crits ? tr("ON") : tr("OFF")), cur_.crits)) set_champ("crits", cur_.crits ? "0" : "1");
        py += 28;
        {  // [avl-b6] [U-719] a spirit that is never shown killed
            if (hover(ui, x, py, w, 24)) tip_ = tr("Its fall is shown as a return to the Spirit World: no death pose, the body sinks away");
            if (button(r, ui, x, py, w, 24, std::format("{}: {}", tr("Returns to the Spirit World"), cur_.spirit_return ? tr("ON") : tr("OFF")), cur_.spirit_return))
                set_champ("spirit_return", cur_.spirit_return ? "0" : "1");
            py += 28;
        }
        {  // [U-607] the groups conditions can ask for: a pick turns one group on / off
            std::string shown;
            for (std::size_t i = 0; i < std::size(kChampGroupNames); ++i)
                if ((cur_.groups >> i) & 1) shown += (shown.empty() ? "" : " ") + tr(kChampGroupNames[i]);
            if (hover(ui, x, py, w, 24)) tip_ = tr("Skill conditions can ask for a group (e.g. +damage against Spirits)");
            if (button(r, ui, x, py, w, 24, fit_text(std::format("{}: {}", tr("Groups"), shown.empty() ? tr("(none)") : shown), w - 8))) {
                std::vector<Pick> items;
                for (std::string_view n : kChampGroupNames) items.push_back({tr(n), std::string(n), ""});
                const std::uint16_t had = cur_.groups;
                open_picker(tr("Groups"), std::move(items), [this, had](const std::string& v) {
                    std::string list;
                    for (std::size_t i = 0; i < std::size(kChampGroupNames); ++i)
                        if ((((had >> i) & 1) != 0) != (kChampGroupNames[i] == v)) list += (list.empty() ? "" : " ") + std::string(kChampGroupNames[i]);
                    set_champ("groups", list);
                });
            }
            py += 34;
        }
        {  // [U-718] the Avatar types, the Birthright key, its colour and its own currency
            if (button(r, ui, x, py, w / 2 - 4, 24, std::format("{}: {}", tr("Avatar"), cur_.avatar ? tr("ON") : tr("OFF")), cur_.avatar)) {
                const Draft before = d_;
                set_kv(d_.champ, "avatar", cur_.avatar ? "0" : "1");
                if (cur_.avatar) set_kv(d_.champ, "dark", "0");  // (no Avatar: no Dark Avatar)
                changed(before);
            }
            if (button(r, ui, x + w / 2, py, w / 2 - 4, 24, std::format("{}: {}", tr("Dark Avatar"), cur_.dark ? tr("ON") : tr("OFF")), cur_.dark)) set_champ("dark", cur_.dark ? "0" : "1");
            if (hover(ui, x, py, w, 24)) tip_ = tr("An Avatar (one per team): its own skills combine. A Dark Avatar is an Avatar too (one per team)");
            py += 28;
            static const std::vector<std::string_view> kInnateKeys{"P", "W", "E", "R", "T", "Y"};
            if (hover(ui, x, py, w, 24)) tip_ = tr("Dota-like: which key's skill is its Birthright (P: the passive, always on)");
            choose("innate", "Birthright (innate) skill key", kInnateKeys[std::clamp<std::size_t>(cur_.innate > 1 ? cur_.innate - 1 : 0, 0, 5)], kInnateKeys);
            for (const char* key : {"colour", "coin_name"}) {  // text rows: the colour as 6 hex digits, the name of its own currency
                const bool colour = std::string_view(key) == "colour";
                const std::string now = colour ? std::format("{:06x}", cur_.colour) : std::string(cur_.coin_name);
                auto [it, fresh] = typed_.try_emplace(std::string("c.") + key, now);
                if (ui.focus != id_for(std::string("c.") + key)) it->second = now;
                const std::string before = it->second;
                if (hover(ui, x, py, w, 40)) tip_ = tr(colour ? "The colour of the champion in lists and bars: RRGGBB (6 hex digits)" : "What its own currency is called (shown with the coins)");
                text_field(r, ui, id_for(std::string("c.") + key), x, py + 12, colour ? 160 : w, it->second, tr(colour ? "Colour (RRGGBB)" : "Own currency name"), false, colour ? 6 : 24);
                if (colour) fill_rect(r, x + 170, py + 12, 28, 22, hex(cur_.colour));
                if (it->second != before) set_champ(key, it->second);
                py += 42;
            }
        }
    }
    // [U-590] its own rule values (level 2: a game version wins over them, they win over the map and the game)
    // [U-730] the button on the title picks the game system the presets come from: the core rules and that system's are listed, a row
    // not set shows the system's value (a Dota-like era: that patch's), Take writes it
    const StatSystem ps = preset_sys();
    const float rules_y = py;
    const bool rules_open = section("c.rules", tr("Rule overrides"), x, py, w, changed_in([](std::string_view k) { return k.starts_with("rule."); }), 280);
    if (in_view(rules_y)) preset_button(x + w - 272, rules_y, 272);
    if (rules_open) {
        const std::uint8_t mine = std::uint8_t(kSecCore | (1u << int(ps)));
        std::vector<std::size_t> differ;  // the system's presets that are not the game's value now (a Dota-like era)
        for (std::size_t k = 0; k < std::size(kRules); ++k)
            if (cur_.rules.v[k] == kRuleUnset && (rule_sections(RuleKey(k)) & mine) && preset_rule(RuleKey(k)) != rule_value(RuleKey(k))) differ.push_back(k);
        text_fit(r, x, py + 6, trf("The core rules and the {} ones. A row not set shows the preset; Take writes it.", tr(kStatSystemTitles[std::size_t(ps)])),
                 w - (differ.empty() ? 0.f : 250.f), {150, 150, 170});
        if (!differ.empty() && button(r, ui, x + w - 244, py, 244, 22, trf("Take the {} that differ", differ.size()))) {
            const Draft before = d_;
            for (const std::size_t k : differ) set_kv(d_.champ, std::string("rule.") + kRules[k].key, file_value(std::format("{:g}", preset_rule(RuleKey(k)) / 100.0)));
            changed(before);
        }
        py += 28;
        for (std::size_t k = 0; k < std::size(kRules); ++k) {
            const RuleInfo& ri = kRules[k];
            const bool own = cur_.rules.v[k] != kRuleUnset;
            if (!own && !(rule_sections(RuleKey(k)) & mine)) continue;  // (another system's rule; one the champion sets is always shown)
            if (in_view(py)) {
                if (hover(ui, x, py, w, 24)) tip_ = tr("Unset = the map's or the game's value; a game version can change it again");
                const std::int32_t preset = preset_rule(RuleKey(k));
                int v = (own ? cur_.rules.v[k] : preset) / 100;
                if (slider(r, ui, id_for(std::string("r") + ri.key), x, py, w - 56, v, ri.lo / 100, ri.hi / 100, own ? tr(ri.title) : trf("{} (preset)", tr(ri.title)), -kTyped, kTyped))
                    set_champ(std::string("rule.") + ri.key, std::to_string(v));
                if (own && button(r, ui, x + w - 52, py, 50, 22, tr("Unset"))) set_champ(std::string("rule.") + ri.key, "");
                if (!own && button(r, ui, x + w - 52, py, 50, 22, tr("Take"))) set_champ(std::string("rule.") + ri.key, std::format("{:g}", preset / 100.0));
            }
            py += 26;
        }
    }
    const int stats_changed = changed_in([](std::string_view k) {
        const std::size_t dot = k.find('.');  // [U-730] "<system>.<key>" lines too
        if (dot != std::string_view::npos && profile_key(k.substr(dot + 1)) >= 0 &&
            std::ranges::any_of(kStatSystemKeys, [&](std::string_view s) { return k.substr(0, dot) == s; }))
            return true;
        return std::ranges::any_of(champ_fields(), [&](const ChampField& f) { return k == f.key; });
    });
    if (section("c.stats", ps == StatSystem::Core ? tr("Stats") : trf("Stats: {}", tr(kStatSystemTitles[std::size_t(ps)])), x, py, w, stats_changed)) {
        if (ps != StatSystem::Core) {  // [U-730] the system's numbers first, then our own (the rest of the champion's numbers are only ours)
            system_stats(ps, x, py, w);
            text_fit(r, x, py + 6, tr("Our own numbers (Elemental-Moba):"), w, {255, 220, 150});
            py += 28;
        }
        for (const ChampField& f : champ_fields()) {
            if (in_view(py)) {
                if (hover(ui, x, py, w, 26) && *f.tip) tip_ = tr(f.tip);
                int v = f.get(cur_);
                if (slider(r, ui, id_for(std::string("c") + f.key), x, py, w - 56, v, f.lo, f.hi, tr(f.label), -kTyped, kTyped))
                    set_champ(f.key, f.dec ? std::format("{:.2f}", v / 100.0) : std::to_string(v));
                auto step = [&](int s) {
                    const int nv = std::clamp(f.get(cur_) + s, f.lo, f.hi);
                    set_champ(f.key, f.dec ? std::format("{:.2f}", nv / 100.0) : std::to_string(nv));
                };
                if (button(r, ui, x + w - 52, py, 24, 22, "-")) step(-f.step);
                if (button(r, ui, x + w - 26, py, 24, 22, "+")) step(f.step);
            }
            py += 26;
        }
    }
    if (section("c.autos", tr("Autoattack"), x, py, w, changed_in([](std::string_view k) { return k.starts_with("autos"); }))) {
        // [U-614] up to 4 autoattack modes: mode 1 = autos.*, mode 2 … 4 = autos2.* … (a skill or empty ammo switches between them)
        const float mw = (w - 8) / 5;
        for (int m = 1; m <= 4; ++m)
            if (button(r, ui, x + mw * float(m - 1), py, mw - 4, 24, m <= cur_.modes ? std::format("{} {}", tr("Mode"), m) : std::format("+ {} {}", tr("Mode"), m), auto_mode_ == m))
                auto_mode_ = std::min<int>(m, cur_.modes + 1);
        if (hover(ui, x, py, w, 24)) tip_ = tr("Autoattack modes: a skill switches them (Switch the autoattack mode) or the ammo of one runs out");
        py += 28;
        const std::string pre = auto_mode_ == 1 ? "autos." : std::format("autos{}.", auto_mode_);
        const AutoAttackDef& a = auto_mode_ == 1 || auto_mode_ > cur_.modes ? cur_.autos : cur_.auto_modes[std::size_t(auto_mode_ - 2)];
        const std::vector<std::string_view> shapes{"Single", "Splash", "Line", "Chain"};
        choose((pre + "shape").c_str(), "Shape", shapes[std::size_t(a.shape)], shapes);
        auto as = [&](const std::string& key, const char* label, int v, int lo, int hi, const char* tip = "") {
            if (in_view(py) && hover(ui, x, py, w, 26) && *tip) tip_ = tr(tip);
            if (in_view(py) && slider(r, ui, id_for("a" + key), x, py, w - 56, v, lo, hi, tr(label), -kTyped, kTyped)) set_champ(key, std::to_string(v));
            py += 26;
        };
        if (button(r, ui, x, py, w / 2 - 4, 24, std::format("{}: {}", tr("Attacks while walking"), a.move_while_attacking ? tr("ON") : tr("OFF")), a.move_while_attacking)) set_champ(pre + "move_while_attacking", a.move_while_attacking ? "0" : "1");
        if (button(r, ui, x + w / 2, py, w / 2 - 4, 24, std::format("{}: {}", tr("Can hit walls"), a.hits_walls ? tr("ON") : tr("OFF")), a.hits_walls)) set_champ(pre + "hits_walls", a.hits_walls ? "0" : "1");
        py += 28;
        if (button(r, ui, x, py, w / 2 - 4, 24, std::format("{}: {}", tr("Can cut bushes"), a.hits_bushes ? tr("ON") : tr("OFF")), a.hits_bushes)) set_champ(pre + "hits_bushes", a.hits_bushes ? "0" : "1");  // [U-614]
        {  // [U-650] autoattacks while swimming in deep water
            static constexpr const char* kWater[] = {"Waterbending only", "Yes", "Never"};
            if (button(r, ui, x + w / 2, py, w / 2 - 4, 24, std::format("{}: {}", tr("Attacks from deep water"), tr(kWater[std::min<int>(a.from_water, 2)])), a.from_water == 1))
                set_champ(pre + "from_water", std::to_string((a.from_water + 1) % 3));
        }
        py += 28;
        as(pre + "splash_radius", "Splash radius", a.splash_radius, 0, 1000);
        as(pre + "splash_pct", "Splash %", a.splash_pct, 0, 100);
        as(pre + "line_length", "Line length", a.line_length, 0, 2000);
        as(pre + "chain_count", "Chain jumps", a.chain_count, 0, 10);
        as(pre + "chain_range", "Chain range", a.chain_range, 0, 2000);
        as(pre + "chain_pct", "Chain %", a.chain_pct, 0, 100);
        as(pre + "wall_pct", "Damage to walls %", a.wall_pct, 0, 1000);
        // [U-614] split / merged hits, elements, heavy shots, range, ammo
        auto sub_name = [](int s) { return s == 255 ? std::string_view("Usual") : kSubNames[std::size_t(std::min(s, int(kSubNames.size()) - 1))]; };
        std::vector<std::string_view> subs{"Usual"};
        subs.insert(subs.end(), kSubNames.begin(), kSubNames.end());
        choose((pre + "sub").c_str(), "Autoattack made of", sub_name(a.sub), subs);
        choose((pre + "sub2").c_str(), "Second element", sub_name(a.sub2), subs);
        as(pre + "sub2_pct", "Second element %", a.sub2_pct, 0, 100, "This % of every hit is the second element (an Avatar marksman)");
        as(pre + "hits", "Hits per autoattack", a.hits, 1, 10, "One autoattack lands as this many hits");
        as(pre + "hit_pct", "Each hit %", a.hit_pct, 0, 500, "3 hits x 35 % = split; 1 hit x 150 % with 200 % time = two merged into one");
        as(pre + "hit_gap_ms", "Between the hits (ms)", a.hit_gap_ms, 0, 1000);
        as(pre + "period_pct", "Time between autoattacks %", a.period_pct, 10, 500, "200 = as slow as two autoattacks");
        as(pre + "windup_pct", "Windup % of the attack time", a.windup_pct, 0, 90,
           "The swing before the hit leaves; the animation's hit lands then (0 = the default: melee 20 %, ranged 15 %)");  // [U-765]
        as(pre + "pellets", "Heavy shot: pellets", a.pellets, 0, 12, "A fan of straight shots, each stops on the first enemy (0 = a normal autoattack)");
        as(pre + "spread", "Heavy shot: fan degrees", a.spread, 0, 180);
        as(pre + "land_ms", "Lands as an area after (ms)", a.land_ms, 0, 3000, "The shot lands where the target stood, after this long (0 = no)");
        as(pre + "land_radius", "Landing area radius", a.land_radius, 0, 600);
        as(pre + "range_add", "Range + flat", a.range_add, -300, 1000);
        as(pre + "range_pct", "Range + %", a.range_pct, -90, 300);
        as(pre + "ammo", "Ammo", a.ammo, 0, 100, "Shots in this mode; empty: the next mode comes (0 = no ammo)");
        for (int k = 0; k < 4; ++k)  // [U-614] Smite-like autoattack progression
            as(pre + "prog" + char('1' + k), k == 0 ? "Progression: autoattack 1 %" : k == 1 ? "Progression: autoattack 2 %" : k == 2 ? "Progression: autoattack 3 %" : "Progression: autoattack 4 %",
               a.prog[std::size_t(k)], 0, 500, k == 0 ? "Smite-like: each autoattack in a row deals its % (0 = the chain starts again there; all 0 = none)" : "");
        as(pre + "prog_reset_ms", "Progression resets after (ms)", a.prog_reset_ms, 0, 10000);
        py += 8;
    }
    if (section("c.form", tr("Second form"), x, py, w, changed_in([](std::string_view k) { return k.starts_with("form."); }))) {  // [U-614] size, look, stats
        int fs = cur_.form_size / 100;
        if (in_view(py) && slider(r, ui, id_for("cform.size"), x, py, w - 56, fs, -50, 200, tr("Form: model size +%"), -kTyped, kTyped)) set_champ("form.size", std::to_string(fs));
        py += 26;
        if (button(r, ui, x, py, w, 24, std::format("{}: {}", tr("Form: look"), cur_.form_look.empty() ? tr("its own form animations") : std::string(cur_.form_look)))) {
            std::vector<Pick> items{{tr("its own form animations"), "", ""}};
            for (const ChampionDef& c : champions()) items.push_back({std::string(c.name), std::string(c.name), ""});
            open_picker(tr("Form: look"), std::move(items), [this](const std::string& v) { set_champ("form.look", v); });
        }
        if (hover(ui, x, py, w, 24)) tip_ = tr("Another champion's model while in the form");
        py += 46;  // [fin-ui] (the next field's label sits over its top: it overlapped this button)
        std::string now;
        for (const SkillDef::Learned& l : cur_.form_stats)
            if (l.key != StatKey::Count) now += std::format("{}{} {:g}{}", now.empty() ? "" : " ", kStatKeyNames[int(l.key)], l.base / 100.0, l.pct ? "%" : "");
        auto [it, fresh] = typed_.try_emplace("form.stats", now);
        if (ui.focus != id_for("form.stats")) it->second = now;
        const std::string before = it->second;
        text_field(r, ui, id_for("form.stats"), x, py, w, it->second, tr("Form stats, e.g. attack 20% defence 15"));
        if (it->second != before) set_champ("form.stats", it->second);
        py += 38;
    }
    char go_design = 0;
    const int own_changed = int(std::ranges::count_if(std::string_view("qfg"), [&](char s) { return d_.copy.contains(s) || (d_.skill.contains(s) && !d_.skill.at(s).empty()); }));
    if (section("c.own", tr("Exclusive Q, F and G options"), x, py, w, own_changed)) {  // [U-535] its very own skills for these keys
        const float kw = w / 3;
        for (int i = 0; i < 3; ++i) {
            const char sl = "qfg"[i];
            const SkillDef& own = slot_skill(cur_, sl);
            if (button(r, ui, x + kw * float(i), py, kw - 4, 26, fit_text(std::format("{}: {}", char(std::toupper(static_cast<unsigned char>(sl))), own.name.empty() ? tr("design it") : std::string(own.name)), kw - 12)))
                go_design = sl;
        }
        py += 34;
    }
    const int q_changed = changed_in([](std::string_view k) { return k.size() == 2 && k[0] == 'q' && k[1] >= '1' && k[1] <= '6'; });
    const int blocked_count = int(std::ranges::count_if(cur_.q_pool, [&](std::string_view name) {
        if (name.empty()) return false;
        const auto choices = q_options();
        const auto it = std::ranges::find(choices, name, &SkillDef::name);
        return it == choices.end() || !draft_accepts_q(cur_, int(it - choices.begin()));
    }));
    if (q_choices_enabled() && section("c.qpool", blocked_count ? trf("Q options · {} blocked by kit rules", blocked_count) :
                tr("Shared Q options (up to 6)"), x, py, w, q_changed)) {
        if (blocked_count) {
            text_fit(r, x, py, tr("Choose a compatible element and damage scaling. Only one targeted skill is allowed."), w, {255,196,110});
            py += 22;
        }
        for (std::size_t i = 0; i < cur_.q_pool.size(); ++i) {
            const auto name = cur_.q_pool[i];
            const auto choices = q_options();
            const auto found = std::ranges::find(choices, name, &SkillDef::name);
            const bool blocked = !name.empty() && (found == choices.end() || !draft_accepts_q(cur_, int(found - choices.begin())));
            const auto shown = name.empty() ? tr("(free)") : blocked ? trf("Blocked · {}", tr(name)) : tr(name);
            const float bx = x + (w / 3) * float(i % 3), by = py + 28 * float(i / 3);
            if (button(r, ui, bx, by, w / 3 - 4, 24, shown)) {
                std::vector<Pick> items;
                for (int q = 0; q < int(choices.size()); ++q) {
                    const SkillDef& option = choices[std::size_t(q)];
                    if (draft_accepts_q(cur_, q) && (option.name == name || std::ranges::find(cur_.q_pool, option.name) == cur_.q_pool.end()))
                        items.push_back({tr(option.name), std::string(option.name), tr(option.desc)});
                }
                const std::string k = std::format("q{}", i + 1);
                if (get_kv(d_.champ, k)) items.push_back({tr("Reset this choice"), "", tr("Use the base value")});
                open_picker(tr("Q option"), std::move(items), [this, k](const std::string& v) { set_champ(k, v); });
            }
        }
        py += 66;
    }
    // [U-732] the talent tree: four tiers of two; each a stat bonus and / or skill lines on one skill (like an aspect's); an empty place
    // is made by the game from the role, the stats and the skills (what it makes is shown)
    if (section("c.talents", tr("Talent pairs by tier"), x, py, w,
                changed_in([](std::string_view k) { return k.starts_with("talent"); }))) {
        const TalentTree tree = talent_tree_of(cur_);
        for (int t = 0; t < kTalentTiers; ++t)
            for (int sd = 0; sd < 2; ++sd) {
                const TalentDef &own = cur_.talents[std::size_t(t)][std::size_t(sd)], &now = tree[std::size_t(t)][std::size_t(sd)];
                const std::string pre = std::format("talent{}.{}", t + 1, sd == 0 ? "left" : "right");
                const auto is_stat_key = [&](const std::string& k) { return k.starts_with(pre + ".") && k != pre + ".change" && k != pre + ".name"; };
                fill_rect(r, x - 4, py - 4, w + 8, 132, {24, 26, 36, 255});
                rect(r, x - 4, py - 4, w + 8, 132, own.empty() ? Rgba{80, 84, 100, 255} : Rgba{255, 190, 110, 255});
                text(r, x, py, fit_text(std::format("{} {} · {}{}", tr("Level"), talent_level(t), sd == 0 ? tr("left") : tr("right"),
                                                    own.empty() ? "  · " + tr("made from the role and the skills") : std::string()), w - 130), {255, 220, 120});
                if (button(r, ui, x + w - 126, py - 2, 126, 20, tr("Made one"), false, !own.empty())) {
                    const Draft before = d_;
                    std::erase_if(d_.champ, [&](const auto& kv) { return kv.first == pre || kv.first.starts_with(pre + "."); });
                    changed(before);
                }
                py += 22;
                // the stat: a picker (or none) and its value ([U-707] in points; % for a "+x %" one)
                const SkillDef::Learned& l = own.empty() ? now.stat : own.stat;
                const std::string shown = l.key == StatKey::Count ? tr("no stat bonus") : std::format("{} {:+g}{}", kStatKeyNames[int(l.key)], l.base / 100.0, l.pct ? "%" : "");
                if (button(r, ui, x, py, w * 0.4f, 24, fit_text(shown, w * 0.4f - 8))) {
                    std::vector<Pick> items{{tr("no stat bonus"), "", ""}};
                    for (int k = 0; k < int(StatKey::Count); ++k) items.push_back({std::string(kStatKeyNames[k]), std::string(kStatKeyNames[k]), ""});
                    open_picker(tr("Stat"), std::move(items), [this, pre, is_stat_key](const std::string& v) {
                        const Draft before = d_;
                        std::erase_if(d_.champ, [&](const auto& kv) { return kv.first == pre || is_stat_key(kv.first); });
                        if (!v.empty()) d_.champ.push_back({pre + "." + v, "1000"});
                        changed(before);
                    });
                }
                if (l.key != StatKey::Count && in_view(py)) {
                    int v = l.base / 100;
                    if (slider_bar(r, ui, id_for(pre + ".v"), x + w * 0.4f + 8, py, w * 0.6f - 8 - 62, 58, v, l.pct ? -100 : -500, l.pct ? 200 : 1000))
                        set_champ(pre + "." + kStatKeyNames[int(l.key)], l.pct ? std::format("{}%", v) : std::to_string(v * 100));
                }
                py += 30;
                auto field = [&](const char* key, const char* label, std::string val, float fx, float fw) {  // (as the aspects' fields)
                    const std::string k = std::format("{}.{}", pre, key);
                    auto [it, fresh] = typed_.try_emplace(k, val);
                    if (ui.focus != id_for(k)) it->second = val;
                    const std::string before = it->second;
                    text_field(r, ui, id_for(k), fx, py, fw, it->second, tr(label));
                    if (it->second != before) {
                        const Draft was = d_;
                        std::erase_if(d_.champ, [&](const auto& kv) { return kv.first == pre; });
                        set_kv(d_.champ, k, it->second);
                        changed(was);
                    }
                };
                field("name", "Name (empty: what it does)", std::string(own.name), x, w * 0.3f);
                field("change", "Skill lines it changes, e.g. w.dmg = +20%; w.cd_ms = -1000", std::string(own.change.empty() && own.empty() ? now.change : own.change),
                      x + w * 0.3f + 8, w * 0.7f - 8);
                py += 40;
                // what the game makes of it, and the game's own check
                std::string what = now.stat.key == StatKey::Count ? std::string() : std::format("{} {:+g}{}", kStatKeyNames[int(now.stat.key)], now.stat.base / 100.0, now.stat.pct ? "%" : "");
                if (const int sl = talent_slot(now); sl >= 0) what += std::format("{}{}: {}", what.empty() ? "" : "  ·  ", tr(champion_skill(cur_, sl)->name), now.change);
                const std::string why = talent_problem(cur_, own);
                text(r, x, py, fit_text(why.empty() ? what : trf("This talent cannot be used: {}", why), w), why.empty() ? Rgba{170, 220, 170} : Rgba{255, 130, 110});
                py += 38;
            }
    }
    scroll_finish(py, y);
    if (go_design) tab_ = 1, slot_ = go_design, page_ = 0, scroll_ = 0;  // (after the area is closed: the next frame draws the skill)
}

// ---------------------------------------------------------------- [U-680] [fin-aspects] tab: aspects
// Six places (aspect1 … aspect6 in the file): what the starting champion has, changed or emptied here. Each changes ONE skill
// with skill lines; the game's own rules check them (Q / F / G never, at most 3 per skill, an ultimate only when marked).
void Maker::tab_aspects(float x, float& y, float w) {
    SDL_Renderer* r = win.ren();
    Ui& ui = win.ui;
    float py = scroll_begin(x, y, w) + 8;
    for (const std::string& l : wrap_lines(tr("Aspects: the player picks 2 of these 6 in the loadout. Each changes ONE skill this champion has (P W E R T Y, never Q, G or H) with skill lines, e.g. w.radius = +30%; w.cd_ms = -1000 (w.if+ / w.stat+ = the next free row). The same group number (1-9): only one of them; 0: it stacks. An ultimate only with 'ultimate'."), w))
        text(r, x, py, l, {170, 175, 195}), py += 14;
    py += 8;
    open_close_all(x, py, w);
    for (int i = 0; i < kAspectOptions; ++i) {
        const AspectDef& a = cur_.aspects[std::size_t(i)];
        const std::string pre = std::format("aspect{}", i + 1);
        const int own = int(std::ranges::count_if(d_.champ, [&](const auto& kv) { return kv.first == pre || kv.first.starts_with(pre + "."); }));
        const int sl = aspect_slot(a);
        const std::string head = a.name.empty() ? trf("Aspect {}: empty", i + 1)
                                                : std::format("{} {}: {} [{}]{}", tr("Aspect"), i + 1, a.name, sl >= 0 ? "PQWERTYGH"[sl] : '?', own ? "" : "  · " + tr("from the starting champion"));
        if (!section("a." + pre, head, x, py, w, own)) continue;  // [U-731]
        fill_rect(r, x - 4, py - 4, w + 8, 168, {24, 26, 36, 255});
        rect(r, x - 4, py - 4, w + 8, 168, own ? Rgba{255, 190, 110, 255} : Rgba{80, 84, 100, 255});
        if (button(r, ui, x + w - 250, py - 2, 120, 20, tr("Empty it"), false, !a.name.empty())) {
            const Draft before = d_;
            std::erase_if(d_.champ, [&](const auto& kv) { return kv.first == pre || kv.first.starts_with(pre + "."); });
            d_.champ.push_back({pre, "none"});
            changed(before);
        }
        if (button(r, ui, x + w - 126, py - 2, 126, 20, tr("As the base has it"), false, own)) {
            const Draft before = d_;
            std::erase_if(d_.champ, [&](const auto& kv) { return kv.first == pre || kv.first.starts_with(pre + "."); });
            changed(before);
        }
        py += 30;
        auto field = [&](const char* key, const char* label, std::string now, float fx, float fw) {
            const std::string k = std::format("{}.{}", pre, key);
            auto [it, fresh] = typed_.try_emplace(k, now);
            if (ui.focus != id_for(k)) it->second = now;
            const std::string before = it->second;
            text_field(r, ui, id_for(k), fx, py, fw, it->second, tr(label));
            if (it->second != before) {
                const Draft was = d_;
                std::erase_if(d_.champ, [&](const auto& kv) { return kv.first == pre; });  // (an emptied place is filled again)
                set_kv(d_.champ, k, it->second);
                changed(was);
            }
        };
        field("name", "Name", std::string(a.name), x, w * 0.45f);
        field("desc", "What it does, in words", std::string(a.desc), x + w * 0.45f + 8, w * 0.55f - 8);
        py += 44;
        field("change", "The skill lines it changes (; between them)", std::string(a.change), x, w);
        py += 36;
        text(r, x, py + 5, tr("Group:"), {200, 200, 210});
        for (int g = 0; g <= 4; ++g)
            if (button(r, ui, x + 60 + float(g) * 34, py, 30, 22, std::to_string(g), a.group == g)) set_champ(pre + ".group", std::to_string(g));
        if (button(r, ui, x + 240, py, 150, 22, a.ultimate ? tr("ultimate: yes") : tr("ultimate: no"), a.ultimate)) set_champ(pre + ".ultimate", a.ultimate ? "0" : "1");
        py += 28;
        // the game's own check (the exact numbers before → after show in the game's loadout tooltip)
        const std::string why = a.name.empty() ? std::string() : aspect_problem(cur_, i);
        const SkillDef* base = a.name.empty() ? nullptr : champion_skill(cur_, sl);
        const std::string line = !why.empty() ? trf("This aspect cannot be used: {}", why) : base ? trf("Fits: it changes {} [{}]", tr(base->name), "PQWERTYGH"[sl]) : std::string();
        text(r, x, py, fit_text(line, w), why.empty() ? Rgba{170, 220, 170} : Rgba{255, 130, 110});
        py += 30;
    }
    scroll_finish(py, y);
}

// ---------------------------------------------------------------- tab: model, hitbox, animations, sounds
void Maker::tab_model(float x, float& y, float w) {
    SDL_Renderer* r = win.ren();
    Ui& ui = win.ui;
    float py = scroll_begin(x, y, w) + 6;
    open_close_all(x, py, w);
    // ---- the base hitbox
    const auto changed_in = [&](const auto& is_mine) { return int(std::ranges::count_if(d_.champ, [&](const auto& kv) { return is_mine(std::string_view(kv.first)); })); };
    if (section("m.hitbox", tr("Hitbox"), x, py, w, changed_in([](std::string_view k) { return k.starts_with("body") || k == "hitbox_size" || k == "collision_size"; }))) {
        text_fit(r, x, py, tr("The circles the game hits. Shown on the model in the preview."), w, {170, 170, 190});
        py += 18;
        // [U-712] the setup's hitbox system (game key hitbox.system); [U-730] the one the presets come from (Champion: Own rule values)
        if (const StatSystem hs = preset_sys(); hs == StatSystem::Core) {
            text_fit(r, x, py, trf("Hitbox system now: {}", tr(kHitboxSystemTitles[0])), w, {150, 220, 255});
            py += 18;
        } else {
            const CircleSize c = kCircleSizes[std::size_t(hs) - 1][std::size_t(champion_body_class(cur_.body))];
            text_fit(r, x, py, trf("Hitbox system now: {}", tr(kHitboxSystemTitles[std::size_t(hs)])), w, {150, 220, 255});
            py += 18;
            text_fit(r, x, py, trf("This champion is a circle of {} there (walks with {}; blue in the preview). The shape below is the Elemental-Moba one.", c.hit, c.move),
                     w, {150, 220, 255});
            py += 18;
        }
        {   // [U-536] its size alone: the model and its animations stay as they are
            int hs = cur_.hitbox_pct;
            if (hover(ui, x, py, w, 26)) tip_ = tr("Only the hitbox changes: the model and its animations stay as they are");
            if (slider(r, ui, id_for("hitbox_size"), x, py, w, hs, 20, 300, tr("Hitbox size %"), -kTyped, kTyped)) set_champ("hitbox_size", std::to_string(hs));
            py += 28;
            int cs = cur_.collision_pct;  // [U-761] the collision box
            if (hover(ui, x, py, w, 26)) tip_ = tr("Only this part of the hitbox blocks (other units, walls, trees); hits still use the whole hitbox");
            if (slider(r, ui, id_for("collision_size"), x, py, w, cs, 10, 100, tr("Collision box % of the hitbox"), -kTyped, kTyped)) set_champ("collision_size", std::to_string(cs));
            py += 28;
            if (hover(ui, x, py, w, 28)) tip_ = tr("Hold the button in the preview and draw around the body: it becomes the circles of the hitbox");
            if (button(r, ui, x, py, w, 28, draw_mode_ == 1 ? tr("Now draw in the preview (click again to cancel)") : tr("Draw the hitbox with the mouse"), draw_mode_ == 1)) draw_mode_ = draw_mode_ == 1 ? 0 : 1;
            py += 34;
        }
        const char* const bodies[] = {"Humanoid", "Slim", "Broad", "Beast"};
        const float bw = (w - 8) / 4;
        for (int i = 0; i < 4; ++i)
            if (button(r, ui, x + bw * float(i), py, bw - 4, 24, tr(bodies[i]))) {
                const Draft before = d_;
                std::erase_if(d_.champ, [](const auto& kv) { return kv.first.starts_with("body"); });
                d_.champ.push_back({"body", bodies[i]});
                changed(before);
            }
        py += 30;
        const BodyDef body = *cur_.body;
        for (int i = 0; i < std::min<int>(body.n + 1, 6); ++i) {
            const BodyPart bp = i < body.n ? body.parts[std::size_t(i)] : BodyPart{0, 0, 16, 0};
            text(r, x, py + 2, trf("Circle {}", i + 1), {255, 200, 120});
            py += 16;
            int fw = bp.fwd, sd = bp.side, rd = bp.r, sw = bp.swing;
            const std::string b = std::format("body{}", i);
            bool ch = false;
            ch |= slider(r, ui, id_for(b + "f"), x, py, w, fw, -150, 150, tr("Forward"), -kTyped, kTyped);
            py += 22;
            ch |= slider(r, ui, id_for(b + "s"), x, py, w, sd, -150, 150, tr("Sideways"), -kTyped, kTyped);
            py += 22;
            ch |= slider(r, ui, id_for(b + "r"), x, py, w, rd, 2, 150, tr("Radius"), -kTyped, kTyped);
            py += 22;
            ch |= slider(r, ui, id_for(b + "w"), x, py, w, sw, -30, 30, tr("Swing when walking"), -kTyped, kTyped);
            py += 26;
            if (ch) {
                const Draft before = d_;
                std::erase_if(d_.champ, [](const auto& kv) { return kv.first == "body"; });
                // all circles written out, so the hitbox is exactly what is shown
                for (int j = 0; j < std::max<int>(body.n, i + 1); ++j) {
                    const BodyPart o = j == i ? BodyPart{std::int16_t(fw), std::int16_t(sd), std::int16_t(rd), std::int16_t(sw)} : j < body.n ? body.parts[std::size_t(j)] : BodyPart{};
                    set_kv(d_.champ, std::format("body.part{}", j + 1), std::format("{} {} {} {}", o.fwd, o.side, o.r, o.swing));
                }
                changed(before);
            }
        }
        py += 8;
    }
    if (section("m.model", tr("Model: a 3D model (.glb) with its skeleton and animations."), x, py, w, changed_in([](std::string_view k) { return k == "model_scale"; }) + (model_.loaded && !model_.from_pack))) {
        const float half = (w - 8) * .5f;
        if (button(r, ui, x, py, half, 30, tr("Load GLB"))) ask_file("model", true);
        if (button(r, ui, x + half + 8, py, half, 30, tr("Use pack model"))) {
            build_for_draft_ = false;
            load_pack_model();
            status_ = model_.loaded ? tr("Pack model") : tr("No model in this pack.");
        }
        py += 36;
        if (model_.far_id >= 0) {
            if (button(r, ui, x, py, half, 26, tr("Near model"), !model_.far)) model_.far = false;
            if (button(r, ui, x + half + 8, py, half, 26, tr("Far model"), model_.far)) model_.far = true;
            py += 32;
        } else if (model_.loaded && !model_.from_pack) {
            if (button(r, ui, x, py, w, 26, fit_text(tr("Load matching _lod.glb beside this file"), w - 12))) {
                const fs::path near_file = model_.glb;
                load_model(model_.glb, (near_file.parent_path() / (near_file.stem().string() + "_lod.glb")).string());
            }
            py += 32;
        }
        if (const r3d::ModelData* md = model_.loaded && r3d_ ? r3d_->model(model_.preview()) : nullptr) {
            text_fit(r, x, py, model_.from_pack ? tr("Pack model") : trf("Loaded: {}", fs::path(model_.far ? model_.lod : model_.glb).filename().string()), w, {144, 223, 195});
            py += 18;
            text_fit(r, x, py, trf("{} triangles · {} joints · {} clips", md->indices.size() / 3, md->joints.size(), md->clips.size()), w,
                     {181, 202, 219});
            py += 22;
            if (!model_.result.empty()) {
                for (const auto& line : wrap_lines(model_.result, w)) {
                    text(r, x, py, line, {235, 201, 140});
                    py += 16;
                }
                py += 6;
            }
        }
        text_fit(r, x, py, tr("Build from pictures"), w, {235, 201, 140}, 1.4f);
        py += 22;
        const float third = (w - 12) / 3;
        const char* methods[] = {"Automatic", "Fitted", "Legacy relief"};
        for (int i = 0; i < 3; ++i) {
            if (button(r, ui, x + i * (third + 6), py, third, 26, fit_text(tr(methods[i]), third - 8), picture_method_ == i))
                picture_method_ = i;
        }
        py += 32;
        for (const auto& line : wrap_lines(tr("Optional views go first. Match the pose and face left in the side view."), w)) {
            text(r, x, py, line, {178, 200, 212});
            py += 16;
        }
        py += 4;
        for (const auto& [key, label] : {std::pair{"build_side", "Side view"}, std::pair{"build_back", "Back view"}}) {
            const float bw = std::min(170.f, w * 0.30f);
            if (button(r, ui, x, py, bw, 26, tr(label))) ask_file(key, true);
            if (const auto it = picked_.find(key); it != picked_.end()) {
                text(r, x + bw + 8, py + 7, fit_text(fs::path(it->second).filename().string(), w - bw - 100), {170, 240, 180});
                if (button(r, ui, x + w - 80, py, 80, 26, tr("Clear"))) picked_.erase(it);
            } else {
                text_fit(r, x + bw + 8, py + 7, tr("(no file picked)"), w - bw - 8, {150, 150, 170});
            }
            py += 30;
        }
        if (hover(ui, x, py, w, 28)) tip_ = tr("A full-body picture or a 3D file (.gltf .fbx .obj): Blender makes a 3D model (.glb) of it");
        const std::string build = build_proc_ ? tr("Blender is building the model...") : tr("Choose front picture or 3D file and build");
        if (button(r, ui, x, py, w, 30, fit_text(build, w - 16), true, !build_proc_)) ask_file("build", true);
        py += 36;
        text_fit(r, x, py, tr("Building needs Python 3 and Blender. GLB files also open directly."), w, {161, 185, 198});
        py += 25;
        if (hover(ui, x, py, w, 26)) tip_ = tr("Choose an animated GLB, then bind a static GLB, glTF, FBX or OBJ in the same pose.");
        if (button(r, ui, x, py, half, 26, fit_text(tr("Choose donor rig"), half - 12))) ask_file("build_rig", true);
        const auto donor = picked_.find("build_rig");
        if (button(r, ui, x + half + 8, py, half, 26, fit_text(tr("Bind static model"), half - 12), false,
                   donor != picked_.end() && !build_proc_)) ask_file("bind", true);
        py += 32;
        if (donor != picked_.end()) {
            text_fit(r, x, py + 6, trf("Use animations from {}", fs::path(donor->second).filename().string()), w - 90, {170, 240, 180});
            if (button(r, ui, x + w - 80, py, 80, 24, tr("Clear"))) picked_.erase(donor);
            py += 30;
        }
        py += 16;  // text_field draws its label above the input
        text_field(r, ui, 11, x, py, w - 90, path_text_, fit_text(tr("or paste a file path (or drop a file on this window)"), w - 8));
        if (button(r, ui, x + w - 80, py, 80, 28, tr("Load")))
            got_file(SDL_strcasecmp(fs::path(path_text_).extension().string().c_str(), ".glb") == 0 ? "model" : "build", path_text_);
        py += 38;
        if (const r3d::ModelData* md = model_.loaded && r3d_ ? r3d_->model(model_.preview()) : nullptr) {
            // [U-536] a special setting: it can put the model out of step with its hitbox, so it is closed at first
            if (hover(ui, x, py, w, 26)) tip_ = tr("Only if the model should look bigger or smaller than its hitbox");
            if (button(r, ui, x, py, w, 24, std::format("{}: {}", tr("Special: change the size of the model"), model_special_ ? tr("ON") : tr("OFF")), model_special_)) model_special_ = !model_special_;
            py += 28;
            if (model_special_) {
                int ms = cur_.model_scale;
                if (slider(r, ui, id_for("model_scale"), x, py, w, ms, 20, 300, tr("Size of the model %"), -kTyped, kTyped)) set_champ("model_scale", std::to_string(ms));
                py += 26;
            }
            if (!md->clips.empty()) {
                text(r, x, py, fit_text(tr("Animations in the file (click: play it)"), w, 2), {255, 220, 150}, 2);
                py += 26;
            }
            const float cw = (w - 4) / 3;
            int col = 0;
            for (const r3d::Clip& c : md->clips) {
                if (in_view(py) && button(r, ui, x + cw * float(col), py, cw - 4, 22, fit_text(std::format("{} ({:.1f} s)", c.name, c.duration), cw - 12), anim_key_ == c.name))
                    anim_key_ = c.name;
                if (++col == 3) col = 0, py += 26;
            }
            if (col) py += 26;
            py += 8;
        }
    }
    // ---- pictures and sounds of the champion
    const int files = int(std::ranges::count_if(picked_, [](const auto& p) { return p.first == "icon" || p.first == "splash" || p.first.starts_with("sound_"); }));
    if (section("m.files", tr("Pictures and sounds"), x, py, w, files)) {
        file_row("icon", tr("Icon (PNG)"), true, x, py, w);
        file_row("splash", tr("Big picture (PNG)"), true, x, py, w);
        file_row("sound_death", tr("Death sound (WAV)"), false, x, py, w);
        for (char s : kSlots) file_row("sound_" + std::string(1, s), trf("Sound of {} (WAV)", char(std::toupper(static_cast<unsigned char>(s)))), false, x, py, w);
    }
    scroll_finish(py, y);
}

// ---------------------------------------------------------------- [U-536] hitboxes drawn with the mouse
namespace {
[[nodiscard]] double dist_to_segment(double px, double py, double ax, double ay, double bx, double by) {
    const double dx = bx - ax, dy = by - ay, l = dx * dx + dy * dy;
    const double t = l > 0 ? std::clamp(((px - ax) * dx + (py - ay) * dy) / l, 0.0, 1.0) : 0.0;
    return std::hypot(px - ax - t * dx, py - ay - t * dy);
}
[[nodiscard]] bool inside_outline(const std::vector<std::pair<double, double>>& p, double x, double y) {
    bool in = false;
    for (std::size_t i = 0, j = p.size() - 1; i < p.size(); j = i++)
        if ((p[i].second > y) != (p[j].second > y) && x < (p[j].first - p[i].first) * (y - p[i].second) / (p[j].second - p[i].second) + p[i].first) in = !in;
    return in;
}
// keeps the points that matter (Douglas-Peucker)
void simplify(const std::vector<std::pair<double, double>>& p, std::size_t a, std::size_t b, double eps, std::vector<bool>& keep) {
    if (b <= a + 1) return;
    double best = -1;
    std::size_t at = a;
    for (std::size_t i = a + 1; i < b; ++i) {
        const double d = dist_to_segment(p[i].first, p[i].second, p[a].first, p[a].second, p[b].first, p[b].second);
        if (d > best) best = d, at = i;
    }
    if (best > eps) {
        keep[at] = true;
        simplify(p, a, at, eps, keep);
        simplify(p, at, b, eps, keep);
    }
}
}  // namespace

// The outline becomes the circles the game tests: the biggest circle that fits, then the biggest in what is left (at most 6).
void Maker::finish_body_drawing(Dir f, float cx, float cy, int scale_pct) {
    draw_mode_ = 0;
    if (stroke_.size() < 6) return status_ = tr("Too small: hold the button and draw around the body."), void();
    const double fx = double(f.x) / kOne, fy = double(f.y) / kOne, sc = 100.0 / std::max(1, scale_pct);
    std::vector<std::pair<double, double>> o;
    for (const auto& [wx, wy] : stroke_) {
        const double dx = double(wx) - cx, dy = double(wy) - cy;
        o.push_back({(dx * fx + dy * fy) * sc, (-dx * fy + dy * fx) * sc});  // forward, sideways
    }
    double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9;
    for (const auto& [a, b] : o) x0 = std::min(x0, a), x1 = std::max(x1, a), y0 = std::min(y0, b), y1 = std::max(y1, b);
    const double step = std::max(1.0, std::max(x1 - x0, y1 - y0) / 80);
    struct P { double x, y, edge; bool covered; };
    std::vector<P> pts;
    for (double yy = y0; yy <= y1; yy += step)
        for (double xx = x0; xx <= x1; xx += step)
            if (inside_outline(o, xx, yy)) {
                double e = 1e9;
                for (std::size_t i = 0, j = o.size() - 1; i < o.size(); j = i++) e = std::min(e, dist_to_segment(xx, yy, o[i].first, o[i].second, o[j].first, o[j].second));
                pts.push_back({xx, yy, e, false});
            }
    std::vector<BodyPart> parts;
    while (parts.size() < 6) {
        const P* best = nullptr;
        for (const P& p : pts)
            if (!p.covered && p.edge >= 2 && (!best || p.edge > best->edge)) best = &p;
        if (!best) break;
        const double r0 = std::min(best->edge, 150.0), bx = best->x, by = best->y;
        parts.push_back({std::int16_t(std::clamp(std::lround(bx), -300L, 300L)), std::int16_t(std::clamp(std::lround(by), -300L, 300L)), std::int16_t(std::max(2L, std::lround(r0))), 0});
        for (P& p : pts)
            if (std::hypot(p.x - bx, p.y - by) <= r0) p.covered = true;
    }
    if (parts.empty()) return status_ = tr("Too small: hold the button and draw around the body."), void();
    const Draft before = d_;
    std::erase_if(d_.champ, [](const auto& kv) { return kv.first.starts_with("body"); });
    for (std::size_t i = 0; i < parts.size(); ++i) set_kv(d_.champ, std::format("body.part{}", i + 1), std::format("{} {} {} 0", parts[i].fwd, parts[i].side, parts[i].r));
    changed(before);
    status_ = trf("The hitbox is now {} circles", parts.size());
    stroke_.clear();
}

// The outline becomes the corners of the skill's own shape, and its size.
void Maker::finish_skill_drawing(Dir f, float cx, float cy) {
    draw_mode_ = 0;
    if (stroke_.size() < 6) return status_ = tr("Too small: hold the button and draw the shape."), void();
    const double fx = double(f.x) / kOne, fy = double(f.y) / kOne;
    std::vector<std::pair<double, double>> o;
    double ext = 1;
    for (const auto& [wx, wy] : stroke_) {
        const double dx = double(wx) - cx, dy = double(wy) - cy;
        o.push_back({dx * fx + dy * fy, -dx * fy + dy * fx});
        ext = std::max(ext, std::max(std::abs(o.back().first), std::abs(o.back().second)));
    }
    std::vector<bool> keep;
    for (double eps = ext / 200;; eps *= 1.4) {
        keep.assign(o.size(), false);
        keep.front() = keep.back() = true;
        simplify(o, 0, o.size() - 1, eps, keep);
        if (std::ranges::count(keep, true) <= 24) break;
    }
    std::string list;
    if (std::ranges::count(keep, true) < 3) return status_ = tr("Too small: hold the button and draw the shape."), void();
    const int radius = int(std::ceil(ext));
    for (std::size_t i = 0; i < o.size(); ++i)
        if (keep[i]) list += std::format("{},{} ", std::clamp(int(std::lround(o[i].first * 100 / radius)), -127, 127), std::clamp(int(std::lround(o[i].second * 100 / radius)), -127, 127));
    const Draft before = d_;
    set_kv(kv(), "geo", "Custom");
    set_kv(kv(), "poly", list);
    set_kv(kv(), "radius", std::to_string(radius));
    set_kv(kv(), "width", std::to_string(radius * 2));
    changed(before);
    stroke_.clear();
}

// ---------------------------------------------------------------- the preview
void Maker::preview(float x, float y, float w, float h) {
    SDL_Renderer* r = win.ren();
    Ui& ui = win.ui;
    const SDL_Rect clip{int(x), int(y), int(w), int(h)};
    fill_rect(r, x, y, w, h, {20, 32, 43, 255});
    SDL_SetRenderClipRect(r, &clip);
    const float cwx = 4000, cwy = 4000;
    View v;
    float& zoom_ = zooms_[std::clamp(tab_, 0, 2)];
    const bool show_skill = tab_ == 1 || (tab_ == 3 && sk().kind != SkillKind::None);  // ([U-641] a combination's outcome too)
    // [U-629] × the champions' base size (its own rule value, else the game's), as in the game (World::kind_size_pct)
    const std::int32_t kind = (cur_.rules[RuleKey::SizeChampion] != kRuleUnset ? cur_.rules[RuleKey::SizeChampion] : rule_value(RuleKey::SizeChampion)) / 100;
    const int both_pct = std::max(10, (100 + cur_.model_size / 100) * kind / 100);
    // [U-775] Frame the loaded mesh without rescaling its body or changing the skill workspace.
    const auto* md_preview = model_.loaded && r3d_ ? r3d_->model(model_.preview()) : nullptr;
    const bool studio = md_preview && !show_skill && !draw_mode_;
    const float scene_scale = kUnitsPerMetre * float(both_pct * cur_.model_scale / 100) / 100.f;
    float height = 0;
    if (studio) {
        const auto extent = (md_preview->hi - md_preview->lo) * scene_scale;
        height = extent.y;
        if (fit_model_) {
            fit_model_ = false;
            zoom_ = std::clamp(std::min((w - 64.f) / std::max(1.f, std::hypot(extent.x, extent.z)),
                                       (h - 156.f) / std::max(1.f, extent.y + .44f * extent.z)), .15f, 5.5f);
            orbit_.preset(1.5707963f, .46f);
        }
    }
    const double dt = std::clamp(win.now_s - last_t_, 0.0, 0.1);
    last_t_ = win.now_s;
    orbit_.step(dt);  // [U-733] the view glides to where it was turned / zoomed
    zoom_shown_ += (zoom_ - zoom_shown_) * (1.f - std::exp(-float(dt) * 14.f));
    v.cx = cwx, v.cy = cwy, v.zoom = zoom_shown_;
    const float rise = studio ? std::min(h * .31f, height * v.zoom * std::cos(orbit_.pitch) * .5f) : h * .05f;
    v.sw = (x + w / 2) * 2, v.sh = (y + h * .50f + rise) * 2;
    v.gy = std::sin(orbit_.pitch), v.hz = std::min(0.7f, (1.f - v.gy) * 14.f);  // [U-531] (from straight above: no height)
    for (int i = -40; i <= 40; ++i) {  // the ground: a cell grid
        const float a = cwx + float(i) * 96;
        line(r, v.sx(a), v.sy(cwy - 3840), v.sx(a), v.sy(cwy + 3840), {38, 55, 66, 255});
        line(r, v.sx(cwx - 3840), v.sy(a), v.sx(cwx + 3840), v.sy(a), {38, 55, 66, 255});
    }
    const bool over = hover(ui, x, y, w, h) && !picker_.active() && !saving_ && !discard_;
    if (over) zoom_ = std::clamp(zoom_ * (1.f + ui.wheel * 0.08f), 0.15f, studio ? 5.5f : 4.f);
    const SkillDef& d = sk();
    const SkillDef::Visual lv = look_stage_ ? stage_look(d, std::size_t(look_stage_ - 1)) : d.vis;  // [U-763] the look the Look page edits
    // ---- the aim
    if (over && show_skill && (ui.down || ui.clicked) && !edit_corners_ && !draw_mode_) aim_x_ = v.wx(ui.mx), aim_y_ = v.wy(ui.my);
    const std::int32_t ux = std::int32_t(cwx), uy = std::int32_t(cwy);
    // [U-531] away from the skills the model faces where you turned it, and the hitbox turns with it
    const double dir_a = orbit_.yaw;  // [U-733] any side
    const Dir aim = show_skill ? dir_of(std::int64_t(aim_x_) - ux, std::int64_t(aim_y_) - uy)
                               : dir_of(std::int64_t(std::lround(std::cos(dir_a) * 1000)), std::int64_t(std::lround(std::sin(dir_a) * 1000)));
    // ---- the model and its hitbox [U-536] two numbers: the hitbox size does not touch the model
    const int hit_pct = std::max(10, both_pct * cur_.hitbox_pct / 100 * kChampionBodyPct / 100);  // ([U-758] as World::size_pct)
    const Shape body = place_body(*cur_.body, ux, uy, aim, 0, hit_pct);
    if (!show_skill && !draw_mode_)  // [U-531][U-733] a drag turns the model to any side, up / down tilts the view (not on the bars)
        orbit_.input(ui, over && ui.my > y + 64 && ui.my < y + h - 46, false);
    if (draw_mode_ == 1) {  // [U-536] draw the outline of the body
        if (over && ui.clicked && ui.my > y + 64) stroking_ = true, stroke_.clear(), ui.clicked = false;
        if (stroking_) {
            const std::pair<float, float> p{v.wx(ui.mx), v.wy(ui.my)};
            if (stroke_.empty() || std::hypot(p.first - stroke_.back().first, p.second - stroke_.back().second) > 2.f) stroke_.push_back(p);
            if (!ui.down) {
                stroking_ = false;
                finish_body_drawing(aim, cwx, cwy, hit_pct);
            }
        }
    }
    // [U-601] dashes / blinks / teleports: the champion itself moves there (the hitbox and the picture go with it)
    const bool mover = show_skill && (d.kind == SkillKind::Dash || d.kind == SkillKind::Blink);
    auto draw_champion = [&](float bx, float by, const std::string& key) {
        const Shape b = mover ? place_body(*cur_.body, std::int32_t(bx), std::int32_t(by), aim, 0, hit_pct) : body;
        fill_shape(r, v, b, {255, 255, 255, 40});  // [U-522] one clean shape
        outline_shape(r, v, b, {255, 230, 80, 255}, 1.5f);
        if (preset_sys() == StatSystem::Core && game_key(GK::HitboxCollision) != "off")  // [U-761] its collision box, darker ([U-730] by the presets' system)
            fill_shape(r, v, place_body(*cur_.body, std::int32_t(bx), std::int32_t(by), aim, 0, std::max(1, hit_pct * cur_.collision_pct / 100)), {255, 255, 255, 80});
        if (const StatSystem hs = preset_sys(); hs != StatSystem::Core) {  // [U-712] the circle of the hitbox system on now ([U-730] the presets' one)
            Shape c;
            c.add({std::int32_t(bx), std::int32_t(by), kCircleSizes[std::size_t(hs) - 1][std::size_t(champion_body_class(cur_.body))].hit});
            outline_shape(r, v, c, {120, 200, 255, 255}, 1.5f);
        }
        if (const r3d::ModelData* md = model_.loaded && r3d_ ? r3d_->model(model_.preview()) : nullptr) {  // [U-667] its 3D model, seen as the preview's camera sees the ground
            const float yaw = tab_ == 2 ? r3d::yaw_to(float(std::cos(dir_a)), float(std::sin(dir_a))) : r3d::yaw_to(float(aim.x), float(aim.y));
            r3d::CamInput ci;
            ci.focus = {cwx, 0, v.wy(y + h / 2)}, ci.zoom = v.zoom, ci.tilt = std::asin(std::clamp(v.gy, 0.05f, 1.f));
            const r3d::Camera cam = r3d::make_camera(r3d::CamMode::Classic, ci, std::round(w), std::round(h));
            r3d::Instance in;
            in.world = r3d::place({bx, 0, by}, yaw, kUnitsPerMetre * float(both_pct * cur_.model_scale / 100) / 100.f);
            int clip = md->clip(key);
            if (clip < 0) clip = md->clip("idle");
            r3d::AnimState st;
            st.play(std::max(clip, 0), 0.0);
            SkyState noon{};
            constexpr int hours[] = {12, 17, 23};
            noon.second_of_day = hours[studio ? studio_light_ : 0] * 3600, noon.moon_light_pct = 65;
            r3d_->begin(cam, r3d::sky_light(noon), win.now_s);
            if (md->skinned()) {
                std::vector<r3d::JointRows> rows(md->joints.size());
                r3d::evaluate(*md, st, win.now_s, rows);
                r3d_->draw_skinned(model_.preview(), in, rows);
            } else {
                r3d_->draw(model_.preview(), in);
            }
            if (SDL_Texture* pic = r3d_->end()) {
                SDL_SetTextureBlendMode(pic, SDL_BLENDMODE_BLEND_PREMULTIPLIED);
                const SDL_FRect dst{x, y, cam.w, cam.h};
                SDL_RenderTexture(r, pic, nullptr, &dst);
            }
        }
    };
    if (!mover) draw_champion(cwx, cwy, anim_key_);
    // ---- the chosen skill over its life
    if (show_skill) {
        float life_s = 0.5f;
        const float range = float(d.range), speed = float(std::max(1, d.speed));
        const float dist = std::hypot(aim_x_ - float(ux), aim_y_ - float(uy));
        const float clamped = range > 0 ? std::min(dist, range) : 0;
        // [U-601] how far the champion goes, as in the engine: a dash at least 120 to its range, a blink to the aim (at most its range)
        const float travel = d.kind == SkillKind::Dash ? std::min(range, std::max(dist, 120.f)) : clamped;
        FxKind fk = FxKind::Burst;
        switch (d.kind) {
            case SkillKind::Bolt: fk = FxKind::Bolt, life_s = range / speed; break;
            case SkillKind::Dash: fk = FxKind::Bolt, life_s = travel / speed; break;
            case SkillKind::Blink: fk = FxKind::Bolt, life_s = d.teleport ? 0.4f : travel / 4'000.f; break;  // (a very fast dash, or a jump)
            case SkillKind::Wave: fk = FxKind::Wave, life_s = range / speed; break;
            case SkillKind::Tornado: fk = FxKind::Tornado, life_s = std::max(0.5f, float(d.dur_ms) / 1000.f); break;
            case SkillKind::Cone: fk = FxKind::Cone, life_s = d.nkeys && d.dur_ms > 0 ? float(d.dur_ms) / 1000.f : 0.25f; break;
            case SkillKind::Field: case SkillKind::Heal: fk = FxKind::Field, life_s = std::max(0.3f, float(d.dur_ms) / 1000.f); break;
            default: fk = FxKind::Burst, life_s = float(d.delay_ms + 300) / 1000.f; break;
        }
        life_s = std::max(0.1f, life_s) + 0.001f;
        if (playing_) {
            life_ += float(dt) / life_s * float(speed_) / 100.f;
            if (life_ > 1.25f) life_ = 0;  // a short rest between the plays
        }
        const float q = std::clamp(life_, 0.f, 1.f);
        const std::int32_t qk = d.key_loop_ms > 0 ? std::int32_t(std::fmod(q * life_s * 1000.f, float(d.key_loop_ms)) * 1000.f / float(d.key_loop_ms)) : std::int32_t(q * 1000);
        const HitPose pose = d.nkeys ? hit_pose(d, qk) : HitPose{};
        const bool moves = fk == FxKind::Bolt || fk == FxKind::Wave;
        const bool caster = from_caster(fk, d.geo);
        const float afx = float(aim.x) / kOne, afy = float(aim.y) / kOne;
        // where the shape is, as in the engine
        float sx = float(ux), sy = float(uy);
        if (mover) {
            const float qm = d.kind == SkillKind::Blink && d.teleport ? (q >= 0.5f ? 1.f : 0.f) : q;
            sx += afx * travel * qm, sy += afy * travel * qm;
        } else if (moves) sx += afx * range * q, sy += afy * range * q;
        else if (fk != FxKind::Cone && (!caster || draw_mode_ == 2)) sx += afx * clamped, sy += afy * clamped;
        // [U-726] the hitbox script posed as the engine poses it, and the look script on top of it (fx_script.hpp)
        FxScript sc;
        sc.kind = fk, sc.geo = d.geo, sc.flow = flow_of(d.sub), sc.x = std::int32_t(sx), sc.y = std::int32_t(sy), sc.dir = aim, sc.seed = 7;
        sc.radius = d.kind == SkillKind::Blink ? 20 : cast_shape(d.kind, d.range, d.width, d.radius).radius;
        sc.width = d.width, sc.length = d.range, sc.inner = d.inner, sc.poly = d.poly.data(), sc.npoly = d.npoly, sc.q = qk, sc.life = std::int32_t(q * 1000);
        sc = posed(sc, pose);
        sx = float(sc.x), sy = float(sc.y);
        const std::int32_t radius = sc.radius, width = sc.width, length = sc.length;
        const Dir sd = sc.dir;
        const FxScript lsc = look_script(sc, d, lv), psc = picture_script(lsc, lv.mode);
        const Rgba col = lv.colour ? hex(lv.colour) : hex(element_colour(base_element(d.sub)));
        const std::uint8_t alpha = lv.fill ? lv.fill : fk == FxKind::Field ? 70 : 130;
        const float tick_q = float(win.now_s * 128);
        const Shape s = script_shape(sc, std::uint32_t(tick_q));
        const bool poly = geo_is_poly(d.geo);
        const Poly pl = script_poly(sc);
        // range
        if (range > 0) ground_ring(r, v, float(ux), float(uy), range, {255, 255, 255, 60}, 96);
        const bool armed = (fk != FxKind::Burst || q * life_s * 1000.f >= float(d.delay_ms)) && d.kind != SkillKind::Blink;  // (a blink hurts nobody)
        // its picture: on the look script, as in the game
        bool pictured = false;
        const auto shown = picked_.find("show_picture_" + std::string(1, slot_) + (look_stage_ ? std::to_string(look_stage_) : std::string()));
        const std::string pic_rel = shown != picked_.end() ? shown->second : std::string(lv.sheet);
        if (!pic_rel.empty() && !mover)
            if (SDL_Texture* pic = res_->texture("skills/" + pic_rel)) {
                // [U-726] the picture lies on the look script (the hitbox; its own keys, vis.size_pct, a growing picture on top of it)
                const float hf = caster ? float(psc.length) / 2 : float(psc.radius), hs = psc.width > 0 ? float(psc.width) / 2 : float(psc.radius);
                const float off = caster ? float(psc.length) / 2 : 0.f;
                const float ddx = float(psc.dir.x) / kOne, ddy = float(psc.dir.y) / kOne;
                const int frame = lv.mode == 1 ? int(q * float(lv.frames)) : int(win.now_s * double(lv.fps));
                if (poly) ground_picture(r, v, pic, float(psc.x) + ddx * off, float(psc.y) + ddy * off, ddx, ddy, hf, hs, frame, lv.frames);
                else fill_shape_picture(r, v, script_shape(psc, std::uint32_t(tick_q)), pic, ddx, ddy, frame, lv.frames);  // [U-639] as in the game
                pictured = true;
            }
        if (mover) {  // [U-601] a thin line on the way, an arrow at the end in its direction, the hitbox only outlined; the champion on top
            const float ex = float(ux) + afx * travel, ey = float(uy) + afy * travel;
            const Rgba thin = with_alpha(mixc(col, {255, 255, 255, 255}, 40), 200);
            line(r, v.sx(float(ux)), v.sy(float(uy)), v.sx(ex), v.sy(ey), thin);
            const float ah = 26.f;  // the arrow's arms, in world units
            for (const float side : {-1.f, 1.f})
                line(r, v.sx(ex), v.sy(ey), v.sx(ex - afx * ah + afy * ah * 0.6f * side), v.sy(ey - afy * ah - afx * ah * 0.6f * side), thin);
            if (life_ <= 1.f && armed) {
                if (poly) outline_poly(r, v, pl, thin, 1.f);
                else outline_shape(r, v, s, thin, 1.f);
            }
            draw_champion(sx, sy, q > 0.f && q < 1.f && !d.teleport ? "dash" : anim_key_);
        } else if (life_ <= 1.f) {
            if (poly) {
                if (armed && !pictured) fill_poly(r, v, pl, with_alpha(col, alpha));
                outline_poly(r, v, pl, mixc(col, {255, 255, 255, 255}, 40), 2);
            } else {
                if (armed && !pictured) fill_shape(r, v, s, with_alpha(col, alpha));
                outline_shape(r, v, s, mixc(col, {255, 255, 255, 255}, 40), 2);
            }
            if (d.inner > 0 && d.geo == Geo::Ring) ground_ring(r, v, sx, sy, float(d.inner), {0, 0, 0, 160}, 40);
            if (d.sweet_pct > 0) {
                const SweetZone z = sweet_zone_for(fk, d.geo, d.sweet_zone);
                const Shape sw = sweet_shape(fk, d.geo, z, d.sweet_size, std::int32_t(sx), std::int32_t(sy), radius, width, length, sd, d.sweet_from);
                if (!sw.empty()) {
                    fill_shape(r, v, sw, {255, 80, 220, 70});
                    outline_shape(r, v, sw, {255, 120, 230, 230}, 1.5f);
                } else if (z == SweetZone::Tip) {
                    const float tip_from = range * float(100 - sweet_size_for(z, d.sweet_size)) / 100.f;
                    line(r, v.sx(float(ux) + afx * tip_from), v.sy(float(uy) + afy * tip_from), v.sx(float(ux) + afx * range), v.sy(float(uy) + afy * range), {255, 120, 230, 255});
                }
            }
        }
        // the test dummies: red when the hitbox touches them now, as in the game
        int dummies_hit = 0;
        for (int i = 0; i < 5; ++i) {
            const Dir dd = kDirs[std::size_t(i * 13 + 4) & 63];
            const float rr = 240.f + float(i) * 110.f;
            const std::int32_t tx = ux + std::int32_t(float(dd.x) / kOne * rr), ty = uy + std::int32_t(float(dd.y) / kOne * rr);
            const Circle c{tx, ty, 30};
            const bool hit = life_ <= 1.f && armed && (poly ? touches(pl, c) : touches(s, c));
            dummies_hit += hit;
            ground_fill(r, v, float(tx), float(ty), 30, hit ? Rgba{255, 70, 60, 200} : Rgba{120, 120, 135, 170}, 16);
            ground_ring(r, v, float(tx), float(ty), 30, {220, 220, 230, 200}, 16);
        }
        if (d.look_nkeys || lv.size_pct != 100) {  // [U-538] [U-726] how it looks (its look script), around the real hitbox
            if (!poly) outline_shape(r, v, script_shape(lsc, std::uint32_t(tick_q)), {255, 255, 255, 120}, 1.f);
            else outline_poly(r, v, script_poly(lsc), {255, 255, 255, 120}, 1);
        }
        if (draw_mode_ == 2) {  // [U-536] draw the shape of the skill
            if (over && ui.clicked && ui.my > y + 64 && ui.my < y + h - 72) stroking_ = true, stroke_.clear(), ui.clicked = false;
            if (stroking_) {
                const std::pair<float, float> p{v.wx(ui.mx), v.wy(ui.my)};
                if (stroke_.empty() || std::hypot(p.first - stroke_.back().first, p.second - stroke_.back().second) > 2.f) stroke_.push_back(p);
                if (!ui.down) {
                    stroking_ = false;
                    finish_skill_drawing(sd, sx, sy);
                }
            }
        }
        // corners being drawn
        if (edit_corners_ && d.geo == Geo::Custom) {
            const float dx = float(sd.x) / kOne, dy = float(sd.y) / kOne;
            for (int i = 0; i + 1 < d.npoly; i += 2) {
                const float px = sx + (dx * float(d.poly[std::size_t(i)]) - dy * float(d.poly[std::size_t(i + 1)])) * float(radius) / 100.f;
                const float py = sy + (dy * float(d.poly[std::size_t(i)]) + dx * float(d.poly[std::size_t(i + 1)])) * float(radius) / 100.f;
                fill_circle(r, v.sx(px), v.sy(py), 5, {255, 230, 120, 255}, 10);
            }
            if (over && ui.my > y + 64 && ui.my < y + h - 72 && (ui.clicked || ui.rclicked) && radius > 0) {
                ui.clicked = false;
                std::string list;
                const int have = ui.rclicked ? std::max(0, d.npoly - 2) : d.npoly;
                for (int i = 0; i + 1 < have; i += 2) list += std::format("{},{} ", d.poly[std::size_t(i)], d.poly[std::size_t(i + 1)]);
                if (!ui.rclicked && d.npoly < 48) {
                    const float mx = v.wx(ui.mx) - sx, my = v.wy(ui.my) - sy;
                    const int fw = std::clamp(int((mx * dx + my * dy) * 100.f / float(radius)), -127, 127);
                    const int sd2 = std::clamp(int((-mx * dy + my * dx) * 100.f / float(radius)), -127, 127);
                    list += std::format("{},{}", fw, sd2);
                }
                set_skill("poly", list);
                ui.rclicked = false;
            }
        }
        // ---- the timeline
        SDL_SetRenderClipRect(r, nullptr);
        {   // [U-533] what the numbers mean, at a glance
            const float cd_s = float(d.cd_ms) / 1000.f;
            const std::string facts = trf("Damage {} per hit, every {:.1f} s = {:.0f} per second, cost {}. Hits {} of 5 test dummies now", d.dmg, cd_s, cd_s > 0 ? float(d.dmg) / cd_s : float(d.dmg), d.cost, dummies_hit);
            fill_rect(r, x, y + h - 72, w, 24, {22, 24, 32, 200});
            text(r, x + 8, y + h - 66, fit_text(facts, w - 16), {230, 230, 200});
        }
        const float ty = y + h - 40;
        fill_rect(r, x, ty - 6, w, 46, {22, 24, 32, 240});
        if (button(r, ui, x + 8, ty, 70, 28, playing_ ? tr("Pause") : tr("Play"), playing_)) playing_ = !playing_;
        const float bx = x + 90, bw = w - 330;
        fill_rect(r, bx, ty + 12, bw, 4, {70, 70, 90, 255});
        fill_rect(r, bx, ty + 12, bw * q, 4, {255, 190, 90, 255});
        for (int i = 0; i < d.nkeys; ++i) fill_rect(r, bx + bw * float(d.keys[std::size_t(i)].at) / 100.f - 2, ty + 6, 4, 16, {255, 240, 170, 255});
        fill_rect(r, bx + bw * q - 4, ty + 4, 8, 20, {240, 240, 240, 255});
        if (ui.clicked && hover(ui, bx - 6, ty, bw + 12, 28)) ui.drag = 9001, ui.clicked = false;
        if (!ui.down && ui.drag == 9001) ui.drag = -1;
        if (ui.drag == 9001) life_ = std::clamp((ui.mx - bx) / bw, 0.f, 1.f), playing_ = false;
        text(r, bx + bw + 10, ty + 8, std::format("{:.2f} / {:.2f} s", q * life_s, life_s), {230, 230, 235});
        int sp = speed_;
        const float spx = x + w - 130;
        if (button(r, ui, spx, ty, 36, 28, "-")) sp = std::max(10, sp - 10);
        text(r, spx + 40, ty + 8, std::format("{} %", sp), {230, 230, 235});
        if (button(r, ui, spx + 88, ty, 36, 28, "+")) sp = std::min(300, sp + 10);
        speed_ = sp;
        SDL_SetRenderClipRect(r, &clip);
    } else {
        // ---- the model's direction
        SDL_SetRenderClipRect(r, nullptr);
        const float ty = y + h - 40;
        fill_rect(r, x, ty - 6, w, 46, {22, 24, 32, 240});
        text(r, x + 8, ty + 8, tr("Direction"), {230, 230, 235});
        if (hover(ui, x + 90, ty, 8 * 34, 28)) tip_ = tr("Glides to face that way: 0 right, 2 towards you, 4 left, 6 away (drag the model for any side)");
        for (int i = 0; i < 8; ++i)  // [U-733] preset sides: it glides there
            if (button(r, ui, x + 90 + float(i) * 34, ty, 30, 28, std::to_string(i), orbit_.nearest(8) == i)) orbit_.preset(float(i) * 0.78539816f, orbit_.pitch_goal);
        text(r, x + 380, ty + 8, trf("Playing: {}", anim_key_), {230, 230, 235});
        SDL_SetRenderClipRect(r, &clip);
    }
    SDL_SetRenderClipRect(r, nullptr);
    rect(r, x, y, w, h, {90, 90, 110, 255});
    for (std::size_t i = 1; i < stroke_.size() && (stroking_ || draw_mode_); ++i)
        line(r, v.sx(stroke_[i - 1].first), v.sy(stroke_[i - 1].second), v.sx(stroke_[i].first), v.sy(stroke_[i].second), {255, 240, 120, 255});
    const bool above = orbit_.pitch_goal > 1.56f;  // [U-733] the camera's presets glide too
    if (button(r, ui, x + w - 130, y + 8, 122, 24, above ? tr("From above") : tr("Game camera"), false)) orbit_.preset(orbit_.yaw_goal, above ? 0.8038f : 1.5707963f);
    const float controls = studio ? std::min(248.f, w * .47f) : 0.f;
    if (studio) {
        const float half = (controls - 12) / 2;
        if (button(r, ui, x + 8, y + 36, half, 24, tr("Fit model"))) fit_model_ = true;
        constexpr const char* lights[] = {"Noon", "Dusk", "Night"};
        if (button(r, ui, x + 12 + half, y + 36, half, 24, tr(lights[studio_light_]))) studio_light_ = (studio_light_ + 1) % 3;
    }
    int tilt = int(std::lround(std::sin(orbit_.pitch_goal) * 100));
    const float slider_w = std::min(450.f, w - controls - 20);
    if (slider(r, ui, 9101, x + w - slider_w - 10, y + 36, slider_w, tilt, 15, 100, tr("Angle of the camera")))  // [U-531]
        orbit_.pitch = orbit_.pitch_goal = std::asin(float(tilt) / 100.f);
    text_fit(r, x + 10, y + 10, show_skill ? tr("Click to aim. Wheel = zoom. Yellow = the body's hitbox, pink = the sweet spot.") : (draw_mode_ == 1 ? tr("Hold and draw the outline of the body: it becomes the hitbox.") : tr("Wheel = zoom. Drag = turn the model to any side, up / down = the camera's angle. Yellow = the hitbox of the body.")), w - 152, {200, 200, 210});
}

// ---------------------------------------------------------------- the bar on top
// [U-775] Use the loaded roster and the same resource search as the match.
// Selecting a reference changes only the base. Explicit edits stay on top.
void Maker::gallery(float x, float y, float w, float h) {
    auto* r = win.ren();
    Ui& ui = win.ui;
    chrome::sheet(r, x, y, w, h);
    display_text(r, x + 17, y + 11, tr("Choose a starting kit"), w - 164, chrome::brass, 25);
    if (button(r, ui, x + w - 139, y + 11, 124, 28, tr("Preview"))) {
        gallery_ = false;
        ui.focus = -1;
        return;
    }
    text_fit(r, x + 17, y + 51, tr("Pick a base to inherit its skills and stats. Your edits stay in place."), w - 34, {175, 202, 212}, 1.15f);
    const auto old = gallery_query_;
    text_field(r, ui, 96, x + 17, y + 94, w - 34, gallery_query_, tr("Find a champion, element or role"));
    if (old != gallery_query_) gallery_scroll_ = 0;
    const auto query = loc::fold(gallery_query_);
    const float top = y + 138, bottom = y + h - 38;
    const int columns = std::clamp(int((w - 24) / 198), 1, 4);
    const float width = (w - 28) / float(columns), step = 79;
    const auto roster = champions();
    std::vector<std::size_t> results;
    for (std::size_t i = 0; i < roster.size(); ++i) {
        const auto& c = roster[i];
        if (d_.name == c.name) continue;
        if (!query.empty() && loc::fold(std::format("{} {} {} {} {}", c.name, element_name(c.element), role_name(c.role),
             tr(element_name(c.element)), tr(role_name(c.role)))).find(query) == std::string::npos) continue;
        results.push_back(i);
    }
    const int rows = (int(results.size()) + columns - 1) / columns;
    const float limit = std::max(0.f, step * float(rows) - (bottom - top));
    if (hover(ui, x, top, w, bottom - top)) gallery_scroll_ -= ui.wheel * step;
    gallery_scroll_ = std::clamp(gallery_scroll_, 0.f, limit);
    const SDL_Rect clip{int(x), int(top), int(w), std::max(0, int(bottom - top))};
    SDL_SetRenderClipRect(r, &clip);
    for (int i = 0; i < int(results.size()); ++i) {
        const float by = top + float(i / columns) * step - gallery_scroll_;
        if (by + step <= top || by >= bottom) continue;
        const float bx = x + 16 + float(i % columns) * width;
        const auto idx = results[std::size_t(i)];
        const auto& c = roster[idx];
        if (button(r, ui, bx, by, width - 7, step - 8, "", d_.base == c.name) ||
            (i == 0 && ui.enter && ui.focus == 96)) {
            const Draft old_draft = d_;
            d_.base = c.name;
            changed(old_draft);
            if (model_.from_pack || !model_.loaded) load_pack_model();
            ui.focus = -1;
            gallery_ = false;
            gallery_query_.clear();
            gallery_scroll_ = 0;
            break;
        }
        const SDL_FRect image{bx + 7, by + 7, 56, 56};
        if (SDL_Texture* portrait = res_->champion_icon(int(idx), "")) SDL_RenderTexture(r, portrait, nullptr, &image);
        text_fit(r, bx + 73, by + 12, std::string(c.name), width - 92, {240, 246, 245}, 1.45f);
        text_fit(r, bx + 73, by + 33, tr(element_name(c.element)), width - 92, {132, 219, 198}, 1.15f);
        text_fit(r, bx + 73, by + 49, tr(role_name(c.role)), width - 92, {187, 200, 219});
    }
    if (results.empty()) text(r, x + 18, top + 8, tr("No matches"), {211, 221, 229});
    SDL_SetRenderClipRect(r, nullptr);
    makers::scroll_mark(r, x + w - 9, top, bottom - top, gallery_scroll_, limit);
    text_fit(r, x + 17, bottom + 12, trf("{} kits available", results.size()), w - 34, {141, 207, 204}, 1.1f);
}

void Maker::history(bool forward) {
    auto& from = forward ? redo_ : undo_;
    auto& to = forward ? undo_ : redo_;
    if (from.empty()) return;
    to.push_back(d_);
    const bool reload = from.back().base != d_.base;
    d_ = std::move(from.back());
    from.pop_back();
    last_drag_ = -1;
    win.ui.focus = win.ui.num_id = win.ui.drag = -1;
    reparse();
    if (reload && (model_.from_pack || !model_.loaded)) load_pack_model();
    dirty_ = true;
}

void Maker::find_field() {
    // Use the live page definitions so new mechanics appear without another list.
    std::vector<Pick> items;
    const auto& pages = skill_pages();
    for (std::size_t pg = 0; pg < pages.size(); ++pg) {
        const Page& page = pages[pg];
        const auto id = std::to_string(pg);
        items.push_back({tr(page.title), id, tr("Open this page")});
        for (std::size_t j = 0; j < page.fields.size(); ++j) {
            const Field& f = page.fields[j];
            if (f.type == FT::Head || (f.key[0] == '_' && std::string_view("pwerty").find(slot_) == std::string_view::npos)) continue;
            items.push_back({tr(f.label), id + "/" + std::to_string(j), std::format("{}  ·  {}  ·  {}", tr(page.title), f.key, tr(f.tip))});
        }
    }
    open_picker(tr("Find a skill setting"), std::move(items), [this](const std::string& value) {
        page_ = std::atoi(value.c_str());
        scroll_ = 0;
        const auto pos = value.find('/');
        jump_key_.clear();
        if (pos == std::string::npos) return;
        const auto& page = skill_pages()[std::size_t(page_)];
        const auto field = std::size_t(std::atoi(value.c_str() + pos + 1));
        for (auto k = field; k > 0; --k) {
            const auto& f = page.fields[k - 1];
            if (f.type == FT::Head) {
                open_[std::string(page.title) + "." + f.label] = true;
                break;
            }
        }
        jump_key_ = page.fields[field].key;
    });
}

void Maker::toolbar() {
    SDL_Renderer* r = win.ren();
    Ui& ui = win.ui;
    float x = makers::editor_header(win, tr("Champion maker"));
    const float k = std::clamp((win.bar_end() - x - 32) / 940, .2f, 1.f);
    if (button(r, ui, x, 8, 90 * k, 28, tr("New"))) {
        if (dirty_) discard_ = 1;
        else new_champion();
    }
    x += 90 * k + 4;
    const bool open = button(r, ui, x, 8, 90 * k, 28, tr("Open"));
    if (open && dirty_) discard_ = 2;
    if ((open && !dirty_) || discard_ == 3) {
        discard_ = 0;
        std::vector<Pick> items;
        for (const CustomChampionFile& f : scan_custom_champions()) items.push_back({f.file, "f:" + f.file, f.ok ? f.name : f.error});
        for (const ChampionDef& c : champions())  // [U-769] a champion of the game: a new own one starts from it
            items.push_back({std::string(c.name), "b:" + std::string(c.name), std::format("{} - {}", tr("a new one from it"), tr(element_name(c.element)))});
        open_picker(tr("Open a champion: your own file, or a new one that starts from a champion of the game"), std::move(items), [this](const std::string& v) {
            if (v.starts_with("f:")) open_file(v.substr(2));
            else start_from(v.substr(2));
        });
    }
    x += 90 * k + 4;
    if (hover(ui, x, 8, 156 * k, 28)) tip_ = tr("A new champion beside the old one: nothing is overwritten");
    if (button(r, ui, x, 8, 156 * k, 28, dirty_ ? tr("Save as new *") : tr("Save as new"), dirty_)) {
        saving_ = true;
        save_name_ = file_.empty() ? d_.name : unique_name(d_.name);
        ui.focus = 98;
    }
    x += 156 * k + 4;
    const bool can_over = !file_.empty();
    if (can_over && hover(ui, x, 8, 162 * k, 28)) {
        if (model_.loaded && !model_.from_pack)
            tip_ = trf("Save {} and replace its models. Previous files go to resourcepacks/_maker/backups.", file_);
        else tip_ = trf("Writes over {}", file_);
    }
    if (button(r, ui, x, 8, 162 * k, 28, overwrite_armed_ > 0 ? tr("Click again to overwrite") : tr("Overwrite"), overwrite_armed_ > 0, can_over)) {
        if (overwrite_armed_ > 0) overwrite_armed_ = 0, overwrite();
        else overwrite_armed_ = 240;
    }
    if (overwrite_armed_ > 0) --overwrite_armed_;
    x += 162 * k + 4;
    if (button(r, ui, x, 8, 162 * k, 28, tr("Test in practice"))) {
        // Testing an unsaved edit must not overwrite the file used to start it.
        if (file_.empty() || dirty_) save_as_new(d_.name);
        if (!dirty_ && error_.empty() && !file_.empty()) {
            if (win.embedded()) {  // [U-529] the same window goes straight into practice
                win.exit.practice_file = file_;
                win.leave();
            } else {
                const char* base = SDL_GetBasePath();
                const std::string exe = (fs::path(base ? base : "") / "elemental_moba").string();
                const char* args[] = {exe.c_str(), "--practice-with", file_.c_str(), nullptr};
                if (SDL_Process* p = SDL_CreateProcess(args, false)) SDL_DestroyProcess(p);
                else status_ = SDL_GetError();
            }
        }
    }
    x += 162 * k + 4;
    if (button(r, ui, x, 8, 75 * k, 28, tr("Undo"), false, !undo_.empty()) || wants_undo_) history(false);
    x += 75 * k + 4;
    if (button(r, ui, x, 8, 75 * k, 28, tr("Redo"), false, !redo_.empty()) || wants_redo_) history(true);
    x += 75 * k + 4;
    if (button(r, ui, x, 8, 130 * k, 28, tr("Create set"))) sets_.open(win,creator::Kind::Champion);
    wants_undo_ = wants_redo_ = false;
    if (button(r, ui, win.w - 120, 8, 110, 28, loc::current() == "en" ? "EN" : "PL")) loc::load(tool::next_language(loc::current()));
    const char* const tabs[] = {"Champion", "Skills", "Model & audio", "Combinations", "Aspects"};  // [U-641] ([U-680] [fin-aspects] Aspects)
    float tx = 14;
    // [U-707] the five tabs share the left panel: as wide as the window allowed, the preview (drawn after) covered Aspects and half of
    // Combined abilities, so they could not be clicked
    const float panel = std::min(760.f, win.w * 0.5f), tw = (panel - 14 - 6) / 5 - 4;
    for (int i = 0; i < 5; ++i) {
        if (chrome::tab(r, ui, tx, 44, tw, 32, tr(tabs[i]), tab_ == i)) {
            if (i != tab_ && (i == 0 || i == 2)) fit_model_ = true;
            tab_ = i, scroll_ = 0;
            if (i == 3 && kCombos.find(slot_) == std::string_view::npos) slot_ = kCombos[0];  // [U-641]
        }
        tx += tw + 4;
    }
}

void Maker::frame() {
    Ui& ui = win.ui;
    tip_.clear();
    sections_last_ = std::move(sections_now_), sections_now_.clear();  // [U-731]
    file_choice_.poll([this](const auto& what, const auto& path) { got_file(what, path); });
    if (ui.drag < 0) last_drag_ = -1;
    const bool modal = picker_.active() || saving_ || discard_ == 1 || discard_ == 2;
    const makers::ModalInput input(ui, modal);
    if (modal) wants_undo_ = wants_redo_ = false;
    if (win.escape && !modal) gallery_ = false;
    toolbar();
    const float panel = std::min(760.f, win.w * 0.5f), x = 14, w = panel - 28;
    float y = 84;
    if (tab_ == 0) tab_champion(x, y, w);
    else if (tab_ == 1) tab_skills(x, y, w);
    else if (tab_ == 3) tab_combined(x, y, w);
    else if (tab_ == 4) tab_aspects(x, y, w);  // [U-680] [fin-aspects]
    else tab_model(x, y, w);
    if (gallery_ && tab_ == 0) gallery(panel, 44, win.w - panel - 6, win.h - 44 - 50);
    else preview(panel, 44, win.w - panel - 6, win.h - 44 - 50);
    // ---- the bottom line: what you are pointing at, what happened, what is wrong
    SDL_Renderer* r = win.ren();
    if (!error_.empty())
        makers::editor_footer(win, trf("Cannot be used yet: {}", loc::tr_server(error_)), tip_.empty() ? status_ : tip_, {}, true);
    else makers::editor_footer(win, tip_, status_.empty() ? tr("The game checks each edit. Use Preview to inspect the model before saving.") : status_,
                               dirty_ ? tr("Unsaved changes") : file_);
    poll_model_build();
    if (modal) input.restore(ui);
    if (discard_ == 1 || discard_ == 2) {
        const float width = std::min(480.f, win.w - 30), x0 = (win.w-width)/2, y0 = (win.h-140)/2;
        makers::dialog(win, x0, y0, width, 140, tr("Discard unsaved changes?"));
        if (button(r, ui, x0+18, y0+78, width/2-22, 38, tr("Keep editing"), true) || win.escape) discard_ = 0;
        if (button(r, ui, x0+width/2+4, y0+78, width/2-22, 38, tr("Discard changes"))) {
            if (discard_ == 1) new_champion(), discard_ = 0;
            else discard_ = 3;
        }
    } else if (saving_) {
        const float dw = 520, dx = (win.w - dw) / 2, dy = win.h / 2 - 90;
        makers::dialog(win, dx, dy, dw, 170, tr("Save as a new champion"));
        text_field(r, ui, 98, dx + 16, dy + 62, dw - 32, save_name_, tr("Name of the new champion"));
        if (button(r, ui, dx + 16, dy + 110, 200, 36, tr("Save")) || ui.enter) {
            saving_ = false;
            ui.focus = -1;
            save_as_new(save_name_);
        }
        if (win.escape || button(r, ui, dx + 226, dy + 110, 140, 36, tr("Close"))) {
            saving_ = false;
            ui.focus = -1;
        }
    } else if (picker_.active() && modal) picker_.draw(win);
    if (ui.enter && ui.focus >= 0 && ui.focus != 99) ui.focus = -1;
}

}  // namespace

namespace em::makers {

int champion_main(int argc, char** argv) {
    tool::go_to_game_folder();
    std::string open_file;
    int start_tab = 0, start_page = 0;
    char start_slot = 0;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--tab" && i + 1 < argc) start_tab = std::atoi(argv[++i]);       // opens on this tab (0 champion, 1 skills, 2 model, 3 combined abilities)
        else if (a == "--page" && i + 1 < argc) start_page = std::atoi(argv[++i]);  // … and this skill page
        else if (a == "--slot" && i + 1 < argc) start_slot = argv[++i][0];        // … and this key (w, e … or 1 … 6 = a combination: tab 3 [U-641])
        else open_file = a;
    }
    loc::load(tool::language_of_game());
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO)) {
        std::println(stderr, "SDL_Init: {}", SDL_GetError());
        return 1;
    }
    {
        makers::load_standalone_content();
        auto maker = std::make_unique<Maker>();
        if (!maker->init(open_file)) {
            SDL_Quit();
            return 1;
        }
        Maker* m = maker.get();
        m->start_at(start_tab, start_page, start_slot);
        m->run();
    }
    SDL_Quit();
    return 0;
}

// [U-529] inside the window of the game
tool::ToolExit champion_embedded(SDL_Window* win, SDL_Renderer* ren) {
    auto maker = std::make_unique<Maker>();
    maker->win.attach(win, ren);
    if (!maker->init("")) return {};
    maker->run();
    return maker->win.exit;
}

}  // namespace em::makers
