// [U-718] See rules_ui.hpp.
#include "apps/rules_ui.hpp"

#include <algorithm>
#include <format>
#include <functional>

#include "client/draw.hpp"
#include "client/locale.hpp"
#include "core/items.hpp"
#include "core/stat_rules.hpp"
#include "game/champions/stat_systems.hpp"
#include "game/content.hpp"
#include "game/match/modes.hpp"
#include "game/match/pipeline.hpp"
#include "game/match/setup_parts.hpp"
#include "game/mobs/monsters.hpp"
#include "game/mobs/objectives.hpp"
#include "game/mobs/unit_tweaks.hpp"

namespace em::makers {

using namespace em::gfx;
using loc::tr;
using loc::trf;

namespace {
constexpr const char* kSystems[] = {"auto", "core", "league", "dota", "smite"};
constexpr const char* kLoadoutWords[] = {"keystone", "tree", "shards", "runes", "quints", "masteries", "aspects", "all", "none"};
// the titles of the blocks of the mode numbers (the order of MB)
constexpr const char* kBlockTitles[] = {"Economy and shop", "The match", "Champion select", "Capture points", "Score", "Quests", "Pads and relics", "Mode aura",
                                        "Boss buff", "Snowball summoner", "Frost pups", "Rounds", "Closing ring", "Battle objects", "Augments and anvils",
                                        "Random events", "On Fire", "Sudden death", "Brawlers", "Ascension", "Star well", "Waves", "Book of ultimates"};
static_assert(std::size(kBlockTitles) == std::size_t(MB::Count));

std::vector<std::string> split_commas(const std::string& s) {
    std::vector<std::string> out;
    for (std::size_t start = 0; start <= s.size();) {
        const std::size_t c = std::min(s.find(',', start), s.size());
        std::string w = s.substr(start, c - start);
        while (!w.empty() && w.front() == ' ') w.erase(0, 1);
        while (!w.empty() && w.back() == ' ') w.pop_back();
        if (!w.empty()) out.push_back(std::move(w));
        start = c + 1;
    }
    return out;
}
std::string join_commas(const std::vector<std::string>& v) {
    std::string s;
    for (const std::string& w : v) s += (s.empty() ? "" : ", ") + w;
    return s;
}
std::vector<Pick> pick_list(std::initializer_list<const char*> names) {
    std::vector<Pick> out;
    for (const char* n : names) out.push_back({tr(n), n, ""});
    return out;
}
// what a new unit line starts as (a value its key accepts)
const char* line_default(const std::string& key) {
    if (key == "body" || key == "same_source" || key == "other_source" || key == "source_is" || key == "values") return "Usual";
    if (key == "aggressive") return "1";
    if (key == "max_stacks" || key.starts_with("post_mitigation_")) return "0";
    if (key.starts_with("skill")) return "";
    return "100";
}
}  // namespace

// ---------------------------------------------------------------- widgets
bool RulesUi::bar(const std::string& id, const std::string& title, int set) {
    sections.emplace_back(tr(title), *c_.y);
    return fold_.bar(*c_.win, id, tr(title), c_.x, *c_.y, c_.w, c_.top, c_.bottom, set);
}

bool RulesUi::toggle(const std::string& label, bool on, float width) {
    bool hit = false;
    if (c_.seen(28)) hit = button(c_.win->ren(), c_.win->ui, c_.x, *c_.y, width > 0 ? width : c_.w, 24, std::format("{}: {}", tr(label), on ? tr("ON") : tr("OFF")), on);
    *c_.y += 28;
    return hit;
}

// a text field + Set; true when `out` got a new text (Enter or Set)
bool RulesUi::text_row(const std::string& id, const std::string& label, const std::string& now, std::string& out, std::size_t max_len) {
    bool done = false;
    std::string& buf = typed_.try_emplace(id, now).first->second;
    if (c_.seen(46)) {
        const bool enter = text_field(c_.win->ren(), c_.win->ui, field_id(id), c_.x, *c_.y + 14, c_.w - 70, buf, tr(label), false, max_len);
        if ((button(c_.win->ren(), c_.win->ui, c_.x + c_.w - 64, *c_.y + 14, 64, 28, tr("Set")) || enter) && buf != now) out = buf, done = true;
    }
    *c_.y += 50;
    if (done) typed_.erase(id);
    return done;
}

bool RulesUi::bar_row(const std::string& id, const std::string& label, int& v, int lo, int hi, int tlo, int thi) {
    bool changed = false;
    if (c_.seen()) changed = slider(c_.win->ren(), c_.win->ui, field_id(id), c_.x, *c_.y, c_.w, v, lo, hi, tr(label), tlo, thi);
    *c_.y += 26;
    return changed;
}

void RulesUi::choose(const std::string& title, const std::string& shown, std::vector<Pick> items, std::function<void(const std::string&)> done) {
    if (c_.seen(28) && button(c_.win->ren(), c_.win->ui, c_.x, *c_.y, c_.w, 24, fit_text(std::format("{}: {}", tr(title), shown), c_.w - 12)))
        (*c_.pick)(tr(title), std::move(items), std::move(done));
    *c_.y += 28;
}

// the entries of a list as buttons (a click takes one out), and Add (a choice of the options not in it yet)
void RulesUi::tokens(const std::string& title, const std::vector<std::string>& list, std::vector<Pick> options, std::function<void(std::vector<std::string>)> set) {
    SDL_Renderer* r = c_.win->ren();
    Ui& ui = c_.win->ui;
    if (c_.seen(20)) text(r, c_.x, *c_.y + 2, fit_text(tr(title), c_.w), {200, 200, 215});
    *c_.y += 20;
    const float bw = (c_.w - 8) / 3;
    for (std::size_t i = 0; i < list.size(); ++i) {
        const float bx = c_.x + bw * float(i % 3);
        if (c_.seen(28) && button(r, ui, bx, *c_.y, bw - 4, 24, fit_text(list[i] + "  x", bw - 12))) {
            std::vector<std::string> now = list;
            now.erase(now.begin() + std::ptrdiff_t(i));
            set(std::move(now));
        }
        if (i % 3 == 2 || i + 1 == list.size()) *c_.y += 28;
    }
    if (c_.seen(28) && button(r, ui, c_.x, *c_.y, 160, 24, tr("Add"))) {
        std::erase_if(options, [&](const Pick& p) { return std::ranges::find(list, p.value) != list.end(); });
        (*c_.pick)(tr(title), std::move(options), [list, set](const std::string& v) {
            std::vector<std::string> now = list;
            now.push_back(v);
            set(std::move(now));
        });
    }
    *c_.y += 32;
}

// ---------------------------------------------------------------- the blocks
void RulesUi::draw(tool::Window& win, const OpenPick& pick, MapRuleDoc& rules, float x, float& y, float w, float top, float bottom, std::string& tip, std::string& status) {
    sections.clear();
    c_ = {&win, &pick, &rules, x, w, top, bottom, &y, &tip, &status};
    game_keys();
    mode_numbers();
    mode_lists();
    shop_and_boss();
    mode_objects();
    unit_lines();
    variants();
    objectives();
}

// pipeline.hpp GK: what a version (and every level above) says about the match beyond numbers
void RulesUi::game_keys() {
    MapRules* ru = c_.ru;
    SDL_Renderer* r = c_.win->ren();
    Ui& ui = c_.win->ui;
    int set = 0;
    for (std::size_t i = 0; i < std::size(kGameKeys); ++i) set += ru->keys.set[i];
    if (!bar("r.keys", "Game keys: loadout parts, champions, stat lists, systems, setup parts", set)) return;
    for (int i = 0; i < int(GK::Count); ++i) {
        const std::string key = kGameKeys[i].key;
        const std::string* cur = ru->keys.get(GK(i));
        if (c_.seen(24)) {
            text(r, c_.x, *c_.y + 4, fit_text(std::format("{}  ({})", tr(kGameKeys[i].title), key), c_.w - 80), {255, 220, 150});
            if (cur && button(r, ui, c_.x + c_.w - 70, *c_.y, 70, 22, tr("Unset"))) set_game_key(ru->keys, key, "");
        }
        *c_.y += 26;
        const std::function<void(const std::string&)> put = [ru, key](const std::string& v) { set_game_key(ru->keys, key, v); };
        const std::function<void(std::vector<std::string>)> put_list = [ru, key](std::vector<std::string> v) { set_game_key(ru->keys, key, join_commas(v)); };
        const std::vector<std::string> now = cur ? split_commas(*cur) : std::vector<std::string>{};
        const std::string shown = cur ? *cur : tr("(not set)");
        auto one_of = [&](std::vector<Pick> items) {
            items.insert(items.begin(), Pick{tr("(not set)"), "", ""});
            choose(kGameKeys[i].title, shown, std::move(items), put);
        };
        std::vector<Pick> options;
        switch (GK(i)) {
            case GK::LoadoutParts:
                for (const char* w : kLoadoutWords) options.push_back({tr(w), w, ""});
                tokens(kGameKeys[i].title, now, std::move(options), put_list);
                break;
            case GK::Champions:  // all <name> -<name> (left to right)
                options.push_back({tr("all"), "all", ""});
                for (const ChampionDef& ch : champions()) {
                    options.push_back({std::string(ch.name), std::string(ch.name), ""});
                    options.push_back({"-" + std::string(ch.name), "-" + std::string(ch.name), tr("not this one")});
                }
                tokens(kGameKeys[i].title, now, std::move(options), put_list);
                break;
            case GK::HudStats:
                for (const char* w : kHudStatKeys) options.push_back({w, w, ""});
                tokens(kGameKeys[i].title, now, std::move(options), put_list);
                break;
            case GK::TooltipStats:
                for (const char* w : kTooltipStatKeys) options.push_back({w, w, ""});
                tokens(kGameKeys[i].title, now, std::move(options), put_list);
                break;
            case GK::StatSystems:
                for (const char* w : kSystems) options.push_back({w, w, ""});
                tokens(kGameKeys[i].title, now, std::move(options), put_list);
                break;
            case GK::Talents: {
                // Expand "all" for editing. An explicit "none" must survive saving and loading.
                const auto systems = cur ? now : game_key_list(GK::Talents);
                std::vector<std::string> enabled;
                for (const char* sys : kStatSystemKeys)
                    if (std::ranges::contains(systems, "all") || std::ranges::contains(systems, sys)) enabled.emplace_back(sys);
                for (std::size_t n = 0; n < std::size(kStatSystemKeys); ++n) {
                    const char* sys = kStatSystemKeys[n];
                    const bool on = std::ranges::contains(enabled, sys);
                    if (!toggle(kStatSystemTitles[n], on)) continue;
                    if (on) std::erase(enabled, sys);
                    else enabled.emplace_back(sys);
                    if (enabled.empty()) put("none");
                    else if (enabled.size() == std::size(kStatSystemKeys)) put("all");
                    else put_list(enabled);
                }
                break;
            }
            case GK::HitboxSystem: case GK::TurnSystem:
                for (const char* w : kSystems) options.push_back({w, w, ""});
                one_of(std::move(options));
                break;
            case GK::HitboxCollision: one_of(pick_list({"on", "off"})); break;
            case GK::QChoices: one_of(pick_list({"on", "off"})); break;
            case GK::RuneEra: one_of(pick_list({"standard", "classic", "reforged", "modern"})); break;
            case GK::CombatProfile: one_of(pick_list({"standard", "league"})); break;
            case GK::PartTurret: case GK::PartFountain: case GK::PartNexus: case GK::PartHomeguard: case GK::PartSpawns: case GK::PartMinions:
            case GK::PartAttackDistance:
                for (const PartVersion& v : part_versions(part_for_key(GK(i)))) options.push_back({tr(v.title), v.id, tr(v.desc)});
                one_of(std::move(options));
                break;
            case GK::Count: break;
        }
    }
}

// modes.hpp MK: the numbers of the mode blocks, a block by block
void RulesUi::mode_numbers() {
    MapRuleDoc* ru = c_.ru;
    SDL_Renderer* r = c_.win->ren();
    Ui& ui = c_.win->ui;
    for (int b = 0; b < int(MB::Count); ++b) {
        int changed = 0;
        for (std::size_t k = 0; k < std::size(kModeKeys); ++k)
            if (kModeKeys[k].block == MB(b) && ru->has_number(k)) ++changed;
        if (!bar(std::format("r.mode.{}", b), std::string("Mode numbers: ") + kBlockTitles[b], changed)) continue;
        for (std::size_t k = 0; k < std::size(kModeKeys); ++k) {
            const ModeKeyInfo& mk = kModeKeys[k];
            if (mk.block != MB(b)) continue;
            int v = ru->mode.v[k];
            if (c_.seen() && hover(ui, c_.x, *c_.y, c_.w, 24)) *c_.tip = std::string(mk.key) + " (" + tr("the game's value") + ": " + std::to_string(mk.def) + ")";
            if (c_.seen()) {
                const bool set = ru->has_number(k);
                if (slider(r, ui, 30000 + int(k), c_.x, *c_.y, c_.w - 60, v, mk.lo, mk.hi, tr(mk.title))) ru->set_number(k, v);
                if (hover(ui, c_.x + c_.w - 56, *c_.y, 54, 22))
                    *c_.tip = set ? tr("Remove this override and inherit the lower level's value.") : tr("Use the game's default at this level, overriding earlier values.");
                if (button(r, ui, c_.x + c_.w - 56, *c_.y, 54, 22, set ? tr("Unset") : tr("Set"), set))
                    ru->set_number(k, set ? std::nullopt : std::optional{mk.def});
            }
            *c_.y += 26;
        }
    }
}

// modes.hpp ML: the lists of numbers (respawn timers by death, round gold, augment rounds …)
void RulesUi::mode_lists() {
    MapRules* ru = c_.ru;
    SDL_Renderer* r = c_.win->ren();
    Ui& ui = c_.win->ui;
    int set = 0;
    for (const auto& l : ru->mode.lists) set += !l.empty();
    if (!bar("r.lists", "Mode lists: timers, rounds, rarities, costs", set)) return;
    for (std::size_t l = 0; l < std::size(kModeListKeys); ++l) {
        std::vector<std::int32_t>& list = ru->mode.lists[l];
        if (c_.seen(24)) {
            text(r, c_.x, *c_.y + 4, fit_text(kModeListKeys[l], c_.w - 80), {255, 220, 150});
            if (!list.empty() && button(r, ui, c_.x + c_.w - 70, *c_.y, 70, 22, tr("Unset"))) list.clear();
        }
        *c_.y += 26;
        for (std::size_t i = 0; i < list.size(); ++i) {
            int v = list[i];
            if (c_.seen()) {
                if (slider(r, ui, field_id(std::format("list.{}.{}", l, i)), c_.x, *c_.y, c_.w - 30, v, 0, 1'000, std::format("{} {}", tr("Entry"), i + 1), -2'000'000'000, 2'000'000'000)) list[i] = v;
                if (button(r, ui, c_.x + c_.w - 24, *c_.y, 22, 22, "x")) {
                    list.erase(list.begin() + std::ptrdiff_t(i));
                    break;
                }
            }
            *c_.y += 26;
        }
        if (list.size() < 64 && c_.seen(28) && button(r, ui, c_.x, *c_.y, 160, 24, tr("Add an entry"))) list.push_back(list.empty() ? 0 : list.back());
        *c_.y += 32;
    }
}

// shop.deny / shop.allow / shop.extra / shop.start (item names) and boss.monster
void RulesUi::shop_and_boss() {
    MapRules* ru = c_.ru;
    const int set = !ru->mode.shop_deny.empty() + !ru->mode.shop_allow.empty() + !ru->mode.shop_extra.empty() + !ru->mode.shop_start.empty() + !ru->mode.boss.empty();
    if (!bar("r.shop", "Mode shop and boss", set)) return;
    std::vector<Pick> items;
    for (const ItemDef& d : kItems) items.push_back({tr(d.name), std::string(d.name), trf("{} g", d.cost)});
    struct Row { const char* title; std::string ModeRules::*field; };
    for (const Row& row : {Row{"Items not sold (shop.deny)", &ModeRules::shop_deny}, Row{"Only these items are sold (shop.allow)", &ModeRules::shop_allow},
                           Row{"The mode's own items (shop.extra)", &ModeRules::shop_extra}, Row{"Everyone starts with (shop.start)", &ModeRules::shop_start}}) {
        auto field = row.field;
        tokens(row.title, split_commas(ru->mode.*field), items, [ru, field](std::vector<std::string> v) { ru->mode.*field = join_commas(v); });
    }
    std::vector<Pick> monsters{{tr("(not set)"), "", ""}};
    for (const MonsterDef& m : kMonsters) monsters.push_back({tr(m.name), std::string(m.name), m.boss ? tr("epic") : ""});
    choose("The monster whose kill gives the boss buff (boss.monster)", ru->mode.boss.empty() ? tr("(not set)") : ru->mode.boss, std::move(monsters), [ru](const std::string& v) { ru->mode.boss = v; });
}

// object <kind> <x> <y> [m] [name]: what a mode places on the map
void RulesUi::mode_objects() {
    MapRules* ru = c_.ru;
    SDL_Renderer* r = c_.win->ren();
    Ui& ui = c_.win->ui;
    auto& objs = ru->mode.objects;
    if (!bar("r.objects", "Mode objects: capture points, relics, lotuses, gates, spawns", int(objs.size()))) return;
    for (std::size_t i = 0; i < objs.size(); ++i) {
        ModeObject& o = objs[i];
        if (c_.seen(28)) {
            if (button(r, ui, c_.x, *c_.y, c_.w - 140, 24, fit_text(std::format("{} {}: {}", tr("Object"), i + 1, kObjKindKeys[std::size_t(o.kind)]), c_.w - 150))) {
                std::vector<Pick> kinds;
                for (std::size_t k = 0; k < std::size(kObjKindKeys); ++k) kinds.push_back({kObjKindKeys[k], kObjKindKeys[k], kObjUnitNames[k] ? kObjUnitNames[k] : ""});
                (*c_.pick)(tr("Which kind of object"), std::move(kinds), [this, ru, i](const std::string& v) {
                    for (std::size_t k = 0; k < std::size(kObjKindKeys); ++k)
                        if (v == kObjKindKeys[k] && i < ru->mode.objects.size()) {
                            auto& target = ru->mode.objects[i];
                            target.kind = ModeObjKind(k);
                            if (target.kind == ModeObjKind::Spawn && (target.name.size() != 1 || target.name.front() < '1' || target.name.front() > '8')) {
                                target.name = "1";
                                typed_.erase(std::format("o{}n", i));
                            }
                        }
                });
            }
            if (button(r, ui, c_.x + c_.w - 134, *c_.y, 70, 24, o.mirrored ? tr("Mirrored") : tr("Single"), o.mirrored)) o.mirrored = !o.mirrored;
            if (button(r, ui, c_.x + c_.w - 60, *c_.y, 60, 24, tr("Remove"))) {
                objs.erase(objs.begin() + std::ptrdiff_t(i));
                typed_.clear();
                return;
            }
        }
        *c_.y += 28;
        int x = o.cell.first, y = o.cell.second;
        if (bar_row(std::format("o{}x", i), "x", x, 0, kGridSize - 1, 0, kGridSize - 1)) o.cell.first = x;
        if (bar_row(std::format("o{}y", i), "y", y, 0, kGridSize - 1, 0, kGridSize - 1)) o.cell.second = y;
        std::string text_out;
        if (text_row(std::format("o{}n", i), "Name (a capture point's name, a spawn's team number, a claim's monster)", o.name, text_out, 60)) {
            if (o.kind == ModeObjKind::Spawn && (text_out.size() != 1 || text_out.front() < '1' || text_out.front() > '8'))
                *c_.status = tr("Use a team number from 1 to 8.");
            else o.name = text_out;
        }
    }
    if (objs.size() < 256 && c_.seen(28) && button(r, ui, c_.x, *c_.y, 200, 24, tr("Add an object"))) objs.push_back({ModeObjKind::Point, {256, 256}, true, {}});
    *c_.y += 32;
}

// unit.<name>.<key> <value>: the numbers and behaviour of minions and monsters on this map
void RulesUi::unit_lines() {
    MapRules* ru = c_.ru;
    SDL_Renderer* r = c_.win->ren();
    Ui& ui = c_.win->ui;
    auto& lines = ru->units;
    if (!bar("r.units", "Unit lines: minions, monsters and structures", int(lines.size()))) return;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        UnitLine& l = lines[i];
        const float half = c_.w / 2;
        if (c_.seen(28)) {
            if (button(r, ui, c_.x, *c_.y, half - 4, 24, fit_text(tr(l.name), half - 12))) {
                std::vector<Pick> names;
                for (const std::string& n : tweakable_units()) names.push_back({tr(n), n, ""});
                (*c_.pick)(tr("Which unit"), std::move(names), [this, ru, i](const std::string& v) {
                    if (i >= ru->units.size()) return;
                    UnitLine moved = ru->units[i];
                    if (moved.name == v) return;
                    typed_.clear();
                    ru->units.erase(ru->units.begin() + std::ptrdiff_t(i));
                    moved.name = v;
                    std::erase_if(ru->units, [&](const UnitLine& o) { return o.name == v && o.key == moved.key; });
                    ru->units.push_back(std::move(moved));
                });
            }
            if (button(r, ui, c_.x + half, *c_.y, half - 64, 24, fit_text(l.key, half - 72))) {
                std::vector<Pick> keys;
                for (const char* k : kUnitKeys) keys.push_back({k, k, ""});
                (*c_.pick)(tr("Which key"), std::move(keys), [this, ru, i](const std::string& v) {
                    if (i >= ru->units.size()) return;
                    UnitLine moved = ru->units[i];
                    if (moved.key == v) return;
                    typed_.clear();
                    ru->units.erase(ru->units.begin() + std::ptrdiff_t(i));
                    moved.key = v, moved.value = line_default(v);
                    std::erase_if(ru->units, [&](const UnitLine& o) { return o.name == moved.name && o.key == v; });
                    ru->units.push_back(std::move(moved));
                });
            }
            if (button(r, ui, c_.x + c_.w - 60, *c_.y, 60, 24, tr("Remove"))) {
                lines.erase(lines.begin() + std::ptrdiff_t(i));
                typed_.clear();
                return;
            }
        }
        *c_.y += 28;
        std::string out;
        if (text_row(std::format("u{}v", i), std::format("{} ({})", tr("Value"), l.key), l.value, out, 60)) {
            std::vector<UnitTweak> probe;
            if (const std::string e = apply_unit_line_to(probe, l.name, l.key, out); e.empty()) l.value = out;
            else *c_.status = e;
        }
    }
    if (c_.seen(28) && button(r, ui, c_.x, *c_.y, 200, 24, tr("Add a unit line"))) {
        std::vector<Pick> names;
        for (const std::string& n : tweakable_units()) names.push_back({tr(n), n, ""});
        // [U-775] The next picker opens after draw() returns. Keep its callable alive.
        (*c_.pick)(tr("Which unit"), std::move(names), [ru, pick = *c_.pick](const std::string& unit) {
            std::vector<Pick> keys;
            for (const char* k : kUnitKeys)
                if (std::ranges::none_of(ru->units, [&](const UnitLine& o) { return o.name == unit && o.key == k; })) keys.push_back({k, k, ""});
            pick(trf("Which key of {}", unit), std::move(keys), [ru, unit](const std::string& key) {
                ru->units.push_back({unit, key, line_default(key)});
            });
        });
    }
    *c_.y += 32;
}

// variant.<asset id> = 02, 01, base: the order of the model variants of an asset (game/packs.hpp)
void RulesUi::variants() {
    MapRules* ru = c_.ru;
    SDL_Renderer* r = c_.win->ren();
    Ui& ui = c_.win->ui;
    auto& list = ru->variants;
    if (!bar("r.variants", "Model variants: the order of an asset's variants", int(list.size()))) return;
    for (std::size_t i = 0; i < list.size(); ++i) {
        if (c_.seen(24)) {
            text(r, c_.x, *c_.y + 4, fit_text(list[i].first, c_.w - 80), {255, 220, 150});
            if (button(r, ui, c_.x + c_.w - 60, *c_.y, 60, 22, tr("Remove"))) {
                list.erase(list.begin() + std::ptrdiff_t(i));
                typed_.clear();
                return;
            }
        }
        *c_.y += 26;
        std::string out;
        if (text_row(std::format("v{}", i), "Order (numbers like 02, 01 and base, comma separated)", list[i].second, out, 60)) {
            MapRules probe;
            if (set_map_rule(probe, "variant." + list[i].first, out)) set_map_rule(*ru, "variant." + list[i].first, out);
            else *c_.status = trf("'{}': numbers like 01 and base, comma separated", out);
        }
    }
    std::string id, order;
    const bool got_id = text_row("v.new.id", "Add: the asset's id", "", id, 60);
    const bool got_order = text_row("v.new.order", "Add: its order", "", order, 60);
    if (got_id) typed_["v.new.id"] = id;
    if (got_order) typed_["v.new.order"] = order;
    if (c_.seen(28) && button(r, ui, c_.x, *c_.y, 200, 24, tr("Add the variant line"))) {
        const std::string& new_id = typed_["v.new.id"];
        const std::string& new_order = typed_["v.new.order"];
        if (!new_id.empty() && set_map_rule(*ru, "variant." + new_id, new_order)) typed_.erase("v.new.id"), typed_.erase("v.new.order");
        else *c_.status = tr("An id and an order like 02, 01, base are needed");
    }
    *c_.y += 32;
}

// rule.epic_era and epic.<objective>.<key>: the League-like objectives (dragons, the Great Gloom, grubs, the Herald …)
void RulesUi::objectives() {
    MapRules* ru = c_.ru;
    SDL_Renderer* r = c_.win->ren();
    Ui& ui = c_.win->ui;
    if (!bar("r.epic", "Objectives: the era and every number", int(ru->epic.size()) + !ru->epic_era.empty())) return;
    std::vector<Pick> eras{{tr("(not set)"), "", ""}};
    std::string shown = tr("(not set)");
    for (const EraDef& e : epic_eras()) {
        eras.push_back({e.id, e.id, tr(e.title)});
        if (ru->epic_era == e.id) shown = e.id;
    }
    choose("Objectives era (rule.epic_era)", shown, std::move(eras), [ru](const std::string& v) {
        if (v.empty()) ru->epic_era.clear();
        else set_map_rule(*ru, "rule.epic_era", v);
    });
    std::string obj;
    for (std::size_t k = 0; k < std::size(kEpicKeys); ++k) {
        const EpicKeyInfo& ek = kEpicKeys[k];
        if (obj != ek.obj) {  // (a block per objective: its keys follow each other)
            obj = ek.obj;
            int set = 0;
            for (const auto& [line, v] : ru->epic)
                if (line.starts_with("epic." + obj + ".")) ++set;
            if (!bar("r.epic." + obj, "Objective: " + obj, set)) {
                while (k + 1 < std::size(kEpicKeys) && obj == kEpicKeys[k + 1].obj) ++k;
                continue;
            }
        }
        const std::string line = std::format("epic.{}.{}", ek.obj, ek.key);
        const auto it = std::ranges::find_if(ru->epic, [&](const auto& kv) { return kv.first == line; });
        const bool present = it != ru->epic.end();
        int v = !present ? int(ek.def) : std::atoi(it->second.c_str());
        if (c_.seen()) {
            if (hover(ui, c_.x, *c_.y, c_.w, 24)) *c_.tip = line + " (" + tr("the game's value") + ": " + std::to_string(ek.def) + ")";
            if (slider(r, ui, 40000 + int(k), c_.x, *c_.y, c_.w - 60, v, int(ek.lo), int(ek.hi), line)) set_map_rule(*ru, line, std::to_string(v));
            if (present && button(r, ui, c_.x + c_.w - 56, *c_.y, 54, 22, tr("Unset"))) std::erase_if(ru->epic, [&](const auto& kv) { return kv.first == line; });
        }
        *c_.y += 26;
    }
}

}  // namespace em::makers
