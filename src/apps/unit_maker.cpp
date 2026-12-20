// [U-546] The unit maker: minions, structures and monsters set like champions: their numbers, their body and skills they cast by themselves.
// They are bots that use the game's mechanics. It lives in a game version (unit.<name>.<key> = value), so it reaches everyone who joins it.
#include <SDL3/SDL.h>

#include <algorithm>
#include <filesystem>
#include <format>
#include <memory>
#include <print>
#include <span>
#include <string>
#include <vector>

#include "apps/maker_ui.hpp"
#include "apps/makers.hpp"
#include "client/resources.hpp"
#include <set>
#include "game/content.hpp"
#include "game/mobs/hitbox_systems.hpp"  // [U-712]
#include "game/mobs/monsters.hpp"
#include "game/mobs/unit_tweaks.hpp"
#include "game/versions.hpp"

using namespace em;
using namespace em::gfx;
using loc::tr;
using loc::trf;
namespace fs = std::filesystem;

namespace {

// [U-718] every number of a unit line, in the range the game reads (versions.cpp apply_unit_line_to): 1 … 2000 % of its own
// (gold and XP 0 …); the behaviour rows (respawn, gold, XP, sight, how far it chases, how long it chases) are for monsters
struct Row { const char* key; const char* label; int UnitTweak::*field; int lo, hi; };
constexpr Row kRows[] = {
    {"hp", "Health %", &UnitTweak::hp, 1, 2000}, {"attack", "Attack %", &UnitTweak::attack, 1, 2000}, {"defence", "Defence %", &UnitTweak::defence, 1, 2000},
    {"elemental_defence", "Elemental defence %", &UnitTweak::elemental_defence, 1, 2000}, {"move_speed", "Move speed %", &UnitTweak::move_speed, 1, 2000},
    {"attack_speed", "Attack speed %", &UnitTweak::attack_speed, 1, 2000}, {"attack_range", "Attack range %", &UnitTweak::attack_range, 1, 2000},
    {"size", "Model and hitbox size %", &UnitTweak::size, 1, 2000},
};
constexpr Row kBehaviour[] = {
    {"respawn", "Respawn time %", &UnitTweak::respawn, 1, 2000}, {"gold", "Gold it gives %", &UnitTweak::gold, 0, 2000}, {"xp", "XP it gives %", &UnitTweak::xp, 0, 2000},
    {"sight", "How far it sees %", &UnitTweak::sight, 1, 2000}, {"leash", "How far it chases %", &UnitTweak::leash, 1, 2000},
    {"give_up", "How long it chases out of reach %", &UnitTweak::give_up, 1, 2000},
};

class UnitMaker {
public:
    tool::Window win;
    bool init() {
        if (!win.embedded() && !win.open("Elemental MOBA - Unit maker", 1400, 860)) return false;
        resources_.init(win.ren(), "_maker");
        doc_.prefix = "unit.";
        for (const std::string& v : list_versions())
            if (v != kOfficialVersion && current_version() == v) doc_.load(v);
        rebuild();
        return true;
    }
    void run() {
        while (win.begin()) {
            frame();
            doc_.finish_edit(win.ui.drag);
            tour();  // [fin-ui]
            win.dirty = dirty_;
            win.end();
        }
    }

    // [fin-ui] (EM_MAKER_TOUR: the first four units of the list)
    void tour() {
        static tool::Tour t;
        t.run(win, 4, [&](std::size_t i) { chosen_ = tweakable_units()[i]; }, [&](std::size_t i) { return std::format("unit{}", i); });
    }

private:
    Resources resources_;
    makers::Picker picker_;
    makers::VersionDoc doc_;
    std::string search_, chosen_, status_, tip_, naming_text_;
    bool dirty_ = false, naming_ = false;
    float edit_scroll_ = 0, edit_limit_ = 0, scroll_ = 0, scroll_max_ = 0;  // [fin-ui] (the list's height measured last frame: it never scrolls past its end)

    void rebuild() {
        const std::string e = !doc_.name.empty() && fs::exists(doc_.file()) ? apply_version(doc_.name) : apply_version(kOfficialVersion);
        doc_.invalid.clear();
        if (!e.empty()) status_ = e;
        clear_unit_tweaks();
        for (const makers::VersionDoc::Line& l : doc_.lines) {
            const auto d2 = l.key.rfind('.');
            if (d2 == std::string::npos || d2 <= 5) continue;
            if (const std::string er = apply_unit_line(l.key.substr(5, d2 - 5), l.key.substr(d2 + 1), l.value); !er.empty()) doc_.invalid = status_ = er;
        }
    }
    void put(const std::string& key, const std::string& value) {
        if (doc_.name.empty()) {
            doc_.pending = {"unit." + chosen_ + "." + key, value};
            naming_ = true;
            naming_text_ = "my-units";
            win.ui.focus = 98;
            return;
        }
        status_.clear();
        doc_.set("unit." + chosen_ + "." + key, value);
        dirty_ = true;
        rebuild();
    }
    void drop(const std::string& key) {  // [U-718] a key back to the usual: its line goes
        std::erase_if(doc_.lines, [&](const auto& l) { return l.key == "unit." + chosen_ + "." + key; });
        dirty_ = true;
        rebuild();
    }
    bool save() {
        std::string e;
        if (doc_.name.empty()) return choose_version(), false;
        if (doc_.save(&e)) {
            dirty_ = false;
            status_ = trf("Saved in versions/{}: choose this version in the menu, or press Use it in the game", doc_.name);
        } else {
            status_ = e;
            return false;
        }
        rebuild();
        return current_version() == doc_.name;
    }
    void choose_version(bool confirmed = false) {
        if (!confirmed && !makers::confirm_switch(win, picker_, dirty_, [this] { choose_version(true); })) return;
        std::vector<makers::Pick> items;
        items.push_back({tr("New version"), "+", tr("A copy of the official game with your changes")});
        for (const std::string& v : list_versions())
            if (v != kOfficialVersion) items.push_back({v, v, version_description(v)});
        picker_.open(win, tr("Which game version do these belong to"), std::move(items), [this](const std::string& v) {
            if (v == "+") {
                naming_ = true;
                naming_text_ = "my-units";
                win.ui.focus = 98;
            } else {
                doc_.load(v);
                chosen_.clear(), search_.clear(), edit_scroll_ = scroll_ = 0;
                dirty_ = false;
                rebuild();
            }
        });
    }
    void pick_skill(int slot) {
        std::vector<makers::Pick> items{{tr("(none)"), "", ""}};
        std::vector<std::string> seen;
        auto add = [&](const SkillDef& s, std::string_view from) {
            if (s.name.empty() || s.kind == SkillKind::Passive || s.kind == SkillKind::None || std::ranges::find(seen, std::string(s.name)) != seen.end()) return;
            seen.emplace_back(s.name);
            items.push_back({tr(s.name), std::string(s.name), std::format("{} - {}", from, tr(s.desc))});
        };
        for (const ChampionDef& c : champions())
            for (const SkillDef* s : {&c.q_own, &c.w, &c.e, &c.r, &c.t, &c.y, &c.f_own, &c.g_own}) add(*s, c.name);
        for (const SkillDef& s : q_options()) add(s, "Q");
        for (const SkillDef& s : specials()) add(s, "F / G");
        picker_.open(win, tr("A skill it casts by itself"), std::move(items), [this, slot](const std::string& v) {
            const std::string key = std::format("skill{}", slot + 1);
            if (!v.empty()) put(key, v);
            else if (!doc_.name.empty()) drop(key);
        });
    }

    // [U-775] Show the multipliers actually used by the current map. A
    // fixed health or attack value would be misleading as waves grow.
    bool preview(float x, float& y, float w, const UnitTweak& unit) {
        auto* r = win.ren();
        const float gap = 5, width = (w - gap * 3) / 4;
        const int values[] = {unit.hp, unit.attack, unit.defence, unit.attack_speed};
        constexpr StatKey keys[] = {StatKey::Health, StatKey::Attack, StatKey::Defence, StatKey::AttackSpeed};
        const std::string labels[] = {tr("Health"), tr("Attack"), tr("Defence"), tr("Attack speed")};
        for (int i = 0; i < 4; ++i) {
            const float bx = x + i * (width + gap);
            fill_rect(r, bx, y, width, 59, {25, 45, 59});
            float left = bx + 10;
            if (width > 125) {
                if (auto* tex = resources_.texture(std::format("icons/stats/{}.png", kStatKeyNames[int(keys[i])]))) {
                    const SDL_FRect dst{left, y + 10, 36, 36};
                    SDL_RenderTexture(r, tex, nullptr, &dst);
                    left += 46;
                }
            }
            const float space = bx + width - left - 8;
            text_fit(r, left, y + 9, labels[i], space, {174, 202, 224}, 1.05f);
            const auto ink = values[i] == 100 ? Rgba{225, 233, 239} : values[i] > 100 ? Rgba{121, 227, 188} : Rgba{255, 190, 133};
            text_fit(r, left, y + 29, std::format("{}%", values[i]), space, ink, 1.65f);
            // Equal steps for half and double, with 100% in the centre.
            fill_rect(r, bx, y + 56, width, 3, {66, 92, 111});
            const float fraction = float(values[i]) / (float(values[i]) + 100);
            fill_rect(r, bx, y + 56, width * fraction, 3, ink);
            fill_rect(r, bx + width / 2, y + 53, 1, 6, {230, 235, 245});
        }
        y += 66;
        const auto count = std::ranges::count_if(unit.skills, [](auto* skill) { return skill != nullptr; });
        const float bw = std::min(w * .32f, 190.f);
        const auto help = tr("100% keeps the base value. Type a number or drag a slider.");
        text_fit(r, x, y + 8, help, w - bw - 12, {164, 196, 209}, 1.08f);
        const bool jump = button(r, win.ui, x + w - bw, y, bw, 26, trf("Auto-cast skills  {}/3", count), count > 0);
        y += 36;
        return jump;
    }

    void frame() {
        SDL_Renderer* r = win.ren();
        Ui& ui = win.ui;
        tip_.clear();
        const bool modal = picker_.active() || naming_;
        const makers::ModalInput input(ui, modal);
        const auto action = makers::version_bar(win, tr("Unit maker"), doc_, dirty_, tip_);
        if (action == makers::Action::Version) choose_version();
        if (action == makers::Action::History) {
            dirty_ = doc_.lines != doc_.original || !fs::exists(doc_.file());
            ui.focus = ui.drag = ui.num_id = -1;
            status_.clear();
            rebuild();
            edit_scroll_ = 0;
        }
        if (action == makers::Action::Save) save();
        if (action == makers::Action::Use && save()) {
            win.exit.use_version = doc_.name;
            if (!win.embedded()) status_ = trf("Choose the version {} in the menu of the game", doc_.name);
            else win.leave();
        }
        // ---- the list
        const float lw = std::min(380.f, win.w * 0.3f), top = 102, bottom = win.h - 56;
        makers::list_background(win, 44, lw);
        const std::string was = search_;
        text_field(r, ui, 1, 14, 58, lw - 4, search_, tr("Search"));
        if (search_ != was) scroll_ = 0;
        const std::string query = loc::fold(search_);
        const SDL_Rect clip{14, int(top), int(lw), int(bottom - top)};
        SDL_SetRenderClipRect(r, &clip);
        if (hover(ui, 14, top, lw, bottom - top)) scroll_ -= ui.wheel * 44;
        scroll_ = std::clamp(scroll_, 0.f, scroll_max_);  // [fin-ui]
        float ly = top - scroll_;
        auto units = tweakable_units();
        // Monster eras can define several rows for one version key.
        std::set<std::string> seen;
        std::erase_if(units, [&](const auto& name) { return !seen.insert(name).second; });
        if (chosen_.empty() && !units.empty()) chosen_ = units.front();
        for (const std::string& n : units) {
            if (!query.empty() && !loc::fold(n).contains(query) && !loc::fold(tr(n)).contains(query)) continue;
            if (ly > top - 30 && ly < bottom) {
                const std::string label = std::format("{}{}", tweak_of(n) ? "* " : "", tr(n));
                if (button(r, ui, 14, ly, lw - 4, 26, fit_text(label, lw - 16), chosen_ == n) && hover(ui, 14, top, lw, bottom - top)) {
                    chosen_ = n, edit_scroll_ = 0;
                    ui.focus = ui.num_id = -1;
                }
            }
            ly += 30;
        }
        scroll_max_ = std::max(0.f, ly + scroll_ - bottom + 6);  // [fin-ui]
        SDL_SetRenderClipRect(r, nullptr);
        if (ly == top - scroll_) text(r, 18, top + 8, tr("No matches"), {170, 192, 212});
        // ---- the chosen one
        const float x = 14 + lw + 16, w = win.w - x - 14;
        const SDL_Rect edit{int(x - 4), 48, int(w + 8), int(bottom - 48)};
        SDL_SetRenderClipRect(r, &edit);
        if (hover(ui, x, 48, w, bottom - 48)) edit_scroll_ -= ui.wheel * 52;
        edit_scroll_ = std::clamp(edit_scroll_, 0.f, edit_limit_);
        const bool pin = bottom >= 530;
        float y = pin ? 52 : 52 - edit_scroll_, jump_at = -1;
        if (chosen_.empty()) {
            text_fit(r, x, y + 6, tr("Choose a unit on the left."), w, {200, 200, 215});
        } else {
            static const UnitTweak kUsual{};
            const UnitTweak* t = tweak_of(chosen_);
            const UnitTweak v = t ? *t : kUsual;  // rebuild() replaces the tweak table mid-frame
            text_fit(r, x, y, tr(chosen_), w - 164, {255, 220, 150}, 2);
            const auto own = [&](const std::string& unit) {
                const std::string prefix = "unit." + unit + ".";
                return std::ranges::any_of(doc_.lines, [&](const auto& l) { return l.key.starts_with(prefix); });
            };
            const bool can_copy = std::ranges::any_of(doc_.lines, [&](const auto& l) { return !l.key.starts_with("unit." + chosen_ + "."); });
            if (button(r, ui, x + w - 155, y, 155, 25, tr("Copy settings from…"), false, can_copy)) {
                std::vector<makers::Pick> items;
                for (const auto& source : units)
                    if (source != chosen_ && own(source)) items.push_back({tr(source), source, ""});
                picker_.open(win, tr("Copy settings from…"), std::move(items), [this](const std::string& source) {
                    const std::string prefix = "unit." + source + ".";
                    status_.clear();
                    const auto lines = doc_.lines;
                    for (const auto& l : lines)
                        if (l.key.starts_with(prefix)) doc_.set("unit." + chosen_ + "." + l.key.substr(prefix.size()), l.value);
                    dirty_ = true;
                    rebuild();
                });
            }
            y += 32;
            const bool jump = preview(x, y, w, v);
            const float fields_top = pin ? y : 52.f;
            if (pin) {
                const SDL_Rect fields{int(x - 4), int(y), int(w + 8), int(bottom - y)};
                SDL_SetRenderClipRect(r, &fields);
                y -= edit_scroll_;
            }
            int id = 100;
            for (const Row& row : kRows) {
                int n = v.*row.field;
                const int was = n;
                if (slider(r, ui, id++, x, y, w, n, row.lo, row.hi, tr(row.label)) && n != was) put(row.key, std::to_string(n));
                y += 28;
            }
            {  // [U-761] its collision box (Elemental-Moba hitboxes): what blocks and is blocked, % of its hitbox
                int n = v.collision > 0 ? v.collision : 50;
                const int was = n;
                if (hover(ui, x, y, w, 26)) tip_ = tr("Only this part of the hitbox blocks (other units, walls, trees); hits still use the whole hitbox");
                if (slider(r, ui, id++, x, y, w, n, 10, 100, tr("Collision box % of the hitbox")) && n != was) put("collision", std::to_string(n));
                y += 28;
            }
            {  // [U-764] its post-mitigation damage: after every defence and damage reduction (docs/champion-file.md 5c)
                struct Pm { const char* key; int UnitTweak::*field; int lo, hi; const char* label; const char* tip; };
                static constexpr Pm kPm[] = {
                    {"post_mitigation_pct", &UnitTweak::post_mit_dealt, -100, 1000, "Damage it deals after mitigation %", "Minus = less"},
                    {"post_mitigation_taken_pct", &UnitTweak::post_mit_taken, -90, 1000, "Damage it takes after mitigation %", "Minus = less (at most 90 % less)"},
                    {"post_mitigation_block", &UnitTweak::post_mit_block, 0, 10000, "Damage blocked from every hit it takes", "Points off every hit after mitigation (not true damage, not damage over time)"}};
                for (const Pm& pm : kPm) {
                    int n = v.*pm.field;
                    const int was = n;
                    if (hover(ui, x, y, w, 26)) tip_ = tr(pm.tip);
                    if (slider(r, ui, id++, x, y, w, n, pm.lo, pm.hi, tr(pm.label)) && n != was) put(pm.key, std::to_string(n));
                    y += 28;
                }
            }
            {  // [U-739] how effects stack ON it (under the effect's own skill / item rule; Usual: the version's table, then the game's)
                struct Pick { const char* key; const char* label; int value; std::span<const char* const> names; const char* tip; };
                const Pick picks[] = {
                    {"same_source", "Same source again", int(v.stack.same), kStackNames, "An effect on it meets the same effect of the same source"},
                    {"other_source", "Other sources", int(v.stack.other), kStackNames, "An effect on it meets the same effect of another source"},
                    {"source_is", "One source is", v.stack.by, kStackByNames, "The unit that put it, or the skill / item (the same one of anyone)"},
                    {"values", "Added values", int(v.stack.combine), kCombineNames, "How 'Add' combines the values"}};
                const float half = w / 2;
                for (std::size_t i = 0; i < std::size(picks); ++i) {
                    const Pick& pk = picks[i];
                    const float bx = x + float(i % 2) * half;
                    if (hover(ui, bx, y, half - 4, 26)) tip_ = tr(pk.tip);
                    if (button(r, ui, bx, y, half - 4, 26, fit_text(std::format("{}: {}", tr(pk.label), tr(pk.names[std::size_t(std::clamp<int>(pk.value, 0, int(pk.names.size()) - 1))])), half - 16))) {
                        std::vector<makers::Pick> items;
                        for (const char* n : pk.names) items.push_back({tr(n), n, ""});
                        const std::string key = pk.key;
                        picker_.open(win, tr(pk.label), std::move(items), [this, key](const std::string& val) { put(key, val); });
                    }
                    if (i % 2) y += 30;
                }
                int n = v.stack.max;
                const int was = n;
                if (hover(ui, x, y, w, 26)) tip_ = tr("Add: at most this many stacks per source (0 = the usual)");
                if (slider(r, ui, id++, x, y, w, n, 0, 99, tr("Most stacks")) && n != was) put("max_stacks", std::to_string(n));
                y += 28;
            }
            {  // [U-718] its behaviour (unit_tweaks.hpp [U-698]): % of its own; attacks on sight: its own / yes / no
                // (only sight works for minions and structures: World::apply_unit_tweak; the rest is read for monsters alone)
                const bool mob = monster_index(chosen_) >= 0;
                y += 4;
                text(r, x, y, tr("Behaviour"), {255, 220, 150});
                y += 22;
                for (const Row& row : kBehaviour) {
                    if (!mob && row.field != &UnitTweak::sight) continue;
                    int n = v.*row.field;
                    const int was = n;
                    if (slider(r, ui, id++, x, y, w, n, row.lo, row.hi, tr(row.label)) && n != was) put(row.key, std::to_string(n));
                    y += 28;
                }
                static constexpr const char* kSight[] = {"Its own", "Yes", "No"};
                if (mob) {
                    if (hover(ui, x, y, w, 26)) tip_ = tr("Yes: it attacks whoever comes in sight. No: only what attacks it. Its own: as the game made it");
                    if (button(r, ui, x, y, w, 26, std::format("{}: {}", tr("Attacks on sight"), tr(kSight[v.aggressive < 0 ? 0 : v.aggressive ? 1 : 2])), v.aggressive >= 0)) {
                        if (v.aggressive < 0) put("aggressive", "1");
                        else if (v.aggressive == 1) put("aggressive", "0");
                        else drop("aggressive");
                    }
                    y += 32;
                }
            }
            y += 6;
            const std::string body = !v.body ? "Usual" : v.body == &kHumanoidBody ? "Humanoid" : v.body == &kSlimBody ? "Slim" : v.body == &kBroadBody ? "Broad" : "Beast";
            if (button(r, ui, x, y, w, 26, std::format("{}: {}", tr("Hitbox of the body"), tr(body)))) {
                std::vector<makers::Pick> items;
                for (const char* n : {"Usual", "Humanoid", "Slim", "Broad", "Beast"}) items.push_back({tr(n), n, ""});
                picker_.open(win, tr("Hitbox of the body"), std::move(items), [this](const std::string& val) { put("body", val); });
            }
            y += 30;
            {  // [U-712] the setup's hitbox system (game key hitbox.system): in a circle system this unit is the system's circle
                const StatSystem hs = active_hitbox_system();
                std::string line = trf("Hitbox system now: {}", tr(kHitboxSystemTitles[std::size_t(hs)]));
                static constexpr const char* kNamed[] = {"Melee Minion", "Ranged Minion", "Siege Minion", "Super Minion", "Turret", "Inhibitor", "Nation Shrine"};
                static constexpr BodyClass kNamedClass[] = {BodyClass::MeleeMinion, BodyClass::RangedMinion, BodyClass::SiegeMinion, BodyClass::SuperMinion,
                                                            BodyClass::Turret, BodyClass::Inhibitor, BodyClass::Nexus};
                int c = -1;
                for (std::size_t i = 0; i < std::size(kNamed); ++i)
                    if (chosen_ == kNamed[i]) c = int(kNamedClass[i]);
                if (const int mi = monster_index(chosen_); c < 0 && mi >= 0)
                    c = kMonsters[std::size_t(mi)].boss ? int(BodyClass::Boss) : int(BodyClass::SmallMonster) + int(kMonsters[std::size_t(mi)].size);
                if (hs != StatSystem::Core && c >= 0) {
                    const CircleSize cs = kCircleSizes[std::size_t(hs) - 1][std::size_t(c)];
                    line += "  ·  " + trf("{}: a circle of {} (walks with {}); the body and the size above count only in Elemental-Moba", tr(kBodyClassTitles[c]), cs.hit, cs.move);
                }
                text_fit(r, x, y, line, w, {150, 220, 255});
            }
            y += 26;
            if (jump) jump_at = y + edit_scroll_ - fields_top;
            text_fit(r, x, y, tr("Skills it casts by itself"), w, {255, 220, 150}, 2);
            y += 28;
            for (int i = 0; i < 3; ++i) {
                const SkillDef* s = v.skills[std::size_t(i)];
                if (s && hover(ui, x, y, w, 28)) tip_ = tr(s->desc);
                if (button(r, ui, x, y, w, 28, s ? tr(s->name) : tr("(none)"))) pick_skill(i);
                y += 32;
            }
            y += 6;
            text_fit(r, x, y, tr("It casts what is ready at the nearest enemy it can reach, without paying for it. A monster casts only at who it fights."), w, {170, 170, 190});
            y += 26;
            if (own(chosen_) && button(r, ui, x, y, 240, 28, tr("Back to the usual"))) {
                std::erase_if(doc_.lines, [&](const auto& l) { return l.key.starts_with("unit." + chosen_ + "."); });
                dirty_ = true;
                rebuild();
            }
        }
        edit_limit_ = std::max(0.f, y + edit_scroll_ + 38 - bottom);
        if (jump_at >= 0) edit_scroll_ = std::min(jump_at, edit_limit_);
        SDL_SetRenderClipRect(r, nullptr);
        makers::scroll_mark(r, x + w + 4, 48, bottom - 48, edit_scroll_, edit_limit_);
        makers::scroll_mark(r, 14 + lw, top, bottom - top, scroll_, scroll_max_);
        fill_rect(r, 0, win.h - 50, win.w, 50, {16, 17, 24, 255});
        text(r, 14, win.h - 42, fit_text(tip_, win.w - 28), {230, 230, 200});
        text(r, 14, win.h - 24, fit_text(status_.empty() ? tr("Minions, structures and monsters are bots that use the game's mechanics. It lives in a game version; players who join it get it.") : status_, win.w - 28), {170, 240, 180});
        if (naming_) {
            input.restore(ui);
            const float dw = 560, dx = (win.w - dw) / 2, dy = win.h / 2 - 90;
            fill_rect(r, 0, 0, win.w, win.h, {0, 0, 0, 170});
            fill_rect(r, dx, dy, dw, 170, {30, 32, 44, 255});
            rect(r, dx, dy, dw, 170, {255, 190, 110, 255});
            text(r, dx + 16, dy + 12, tr("Name of the new game version"), {255, 220, 150}, 2);
            text_field(r, ui, 98, dx + 16, dy + 62, dw - 32, naming_text_, tr("Name"));
            if (button(r, ui, dx + 16, dy + 110, 200, 36, tr("OK")) || ui.enter) {
                naming_ = false;
                ui.focus = -1;
                doc_.start(makers::version_folder_name(naming_text_));
                dirty_ = true;
                rebuild();
            }
            if (button(r, ui, dx + 226, dy + 110, 140, 36, tr("Close")) || win.escape) {
                naming_ = false, ui.focus = -1;
                doc_.pending = {};
            }
        } else if (picker_.active()) {
            input.restore(ui);
            picker_.draw(win);
        }
    }
};

}  // namespace

namespace em::makers {

int unit_main(int, char**) {
    tool::go_to_game_folder();
    loc::load(tool::language_of_game());
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::println(stderr, "SDL_Init: {}", SDL_GetError());
        return 1;
    }
    load_standalone_content();
    {
        auto maker = std::make_unique<UnitMaker>();
        if (!maker->init()) {
            SDL_Quit();
            return 1;
        }
        maker->run();
    }
    SDL_Quit();
    return 0;
}

tool::ToolExit unit_embedded(SDL_Window* win, SDL_Renderer* ren) {
    auto maker = std::make_unique<UnitMaker>();
    maker->win.attach(win, ren);
    if (!maker->init()) return {};
    maker->run();
    return maker->win.exit;
}

}  // namespace em::makers
