// [U-535] The loadout maker: what players can choose in their setups: keystones, trees and their nodes, shards, classic runes,
// quintessences, masteries. Changes and new ones live in a game version (versions/<name>/version.txt: setup.<kind>.<name>.<key> = …),
// so they reach everyone who joins that version. The official game is never changed. A new keystone gives a stat (its own rule needs code).
#include <SDL3/SDL.h>

#include <algorithm>
#include <filesystem>
#include <format>
#include <memory>
#include <print>
#include <string>
#include <vector>

#include "apps/maker_ui.hpp"
#include "apps/makers.hpp"
#include "core/stats.hpp"
#include "game/loadout/loadout.hpp"
#include "game/versions.hpp"

using namespace em;
using namespace em::gfx;
using loc::tr;
using loc::trf;
namespace fs = std::filesystem;

namespace {

struct Entry {
    std::string name, group, desc;
    StatMod mod{StatKey::Count, 0, false};
    int max_rank = 0;   // masteries
    bool has_stat = true, has_desc = false;
    bool keystone = false;       // [U-718] a keystone also has an effect and a post-game count
    std::string effect{}, impact{};
};

constexpr const char* kKinds[] = {"keystone", "tree", "node", "shard", "rune", "quint", "mastery"};
constexpr const char* kKindNames[] = {"Keystones", "Trees", "Tree nodes", "Shards", "Classic runes", "Quintessences", "Masteries"};

class LoadoutMaker {
public:
    tool::Window win;
    bool init() {
        if (!win.embedded() && !win.open("Elemental MOBA - Loadout maker", 1400, 860)) return false;
        doc_.prefix = "setup.";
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

    // [fin-ui] (EM_MAKER_TOUR: every kind, its first entry chosen)
    void tour() {
        static tool::Tour t;
        t.run(win, std::size(kKinds), [&](std::size_t i) {
            kind_ = int(i), scroll_ = 0;
            choose_current();
        }, [&](std::size_t i) { return std::format("loadout{}_{}", i, kKinds[i]); });
    }

private:
    makers::Picker picker_;
    makers::VersionDoc doc_;
    int kind_ = 0;
    std::string search_, chosen_, status_, tip_, name_edit_, desc_edit_, impact_edit_, naming_text_, pending_new_;
    bool dirty_ = false, naming_ = false, naming_new_ = false;
    float edit_scroll_ = 0, edit_limit_ = 0, scroll_ = 0, scroll_max_ = 0;  // [fin-ui] (the list's height measured last frame: it never scrolls past its end)

    void select(const Entry& e) {
        edit_scroll_ = 0;
        chosen_ = name_edit_ = e.name;
        desc_edit_ = e.desc;
        impact_edit_ = e.impact;
    }
    void choose_current() {
        const auto all = entries();
        if (all.empty()) return chosen_.clear();
        const auto i = std::ranges::find(all, chosen_, &Entry::name);
        select(i == all.end() ? all.front() : *i);
    }
    void rebuild() {
        std::string e;
        if (!doc_.name.empty() && fs::exists(doc_.file())) e = apply_version(doc_.name);
        else e = apply_version(kOfficialVersion);
        doc_.invalid.clear();
        if (!e.empty()) status_ = e;
        restore_setup();
        for (const makers::VersionDoc::Line& l : doc_.lines) {  // setup.<kind>.<name>.<key>, in order
            const auto d1 = l.key.find('.', 6), d2 = l.key.rfind('.');
            if (d1 == std::string::npos || d2 <= d1) continue;
            if (const std::string er = apply_setup_text(l.key.substr(6, d1 - 6), l.key.substr(d1 + 1, d2 - d1 - 1), l.key.substr(d2 + 1), l.value); !er.empty()) doc_.invalid = status_ = er;
        }
    }
    [[nodiscard]] std::vector<Entry> entries() const {
        std::vector<Entry> out;
        const std::string_view k = kKinds[kind_];
        if (k == "keystone") {
            for (const KeystoneDef& d : keystones())
                if (!d.name.empty())
                    out.push_back({std::string(d.name), "", std::string(d.desc), d.mod, 0, true, true, true, kKeystoneEffectNames[std::size_t(d.id)], std::string(d.impact)});
        } else if (k == "tree") {
            for (const SpecTree& t : spec_trees())
                if (!t.name.empty()) out.push_back({std::string(t.name), "", std::string(t.theme), {StatKey::Count, 0, false}, 0, false, true});
        } else if (k == "node") {
            for (const SpecTree& t : spec_trees())
                if (!t.name.empty())
                    for (std::size_t i = 0; i < t.tiers.size(); ++i)
                        for (const SpecNode& n : t.tiers[i])
                            if (!n.name.empty()) out.push_back({std::string(n.name), std::format("{} {}", t.name, i + 1), "", n.mod});
        } else if (k == "shard") {
            for (std::size_t r = 0; r < shards().size(); ++r)
                for (const RuneDef& d : shards()[r])
                    if (!d.name.empty()) out.push_back({std::string(d.name), kRuneSlotNames[r], "", d.mod});
        } else if (k == "rune") {
            for (std::size_t r = 0; r < classic_runes().size(); ++r)
                for (const RuneDef& d : classic_runes()[r])
                    if (!d.name.empty()) out.push_back({std::string(d.name), kClassicSectionNames[r], "", d.mod});
        } else if (k == "quint") {
            for (const RuneDef& d : quints())
                if (!d.name.empty()) out.push_back({std::string(d.name), "", "", d.mod});
        } else {
            for (const MasteryTree& t : mastery_trees())
                for (std::size_t i = 0; i < t.tiers.size(); ++i)
                    for (const MasteryDef& m : t.tiers[i])
                        if (m.max_rank) out.push_back({std::string(m.name), std::format("{} {}", t.name, i + 1), "", m.mod, m.max_rank});
        }
        return out;
    }
    void put(const std::string& name, const std::string& key, const std::string& value) {
        if (doc_.name.empty()) {
            doc_.pending = {std::format("setup.{}.{}.{}", kKinds[kind_], name, key), value};
            naming_ = true, naming_new_ = false;
            naming_text_ = "my-loadouts";
            win.ui.focus = 98;
            return;
        }
        doc_.set(std::format("setup.{}.{}.{}", kKinds[kind_], name, key), value);
        dirty_ = true;
        rebuild();
    }
    void choose_version(bool confirmed = false) {
        if (!confirmed && !makers::confirm_switch(win, picker_, dirty_, [this] { choose_version(true); })) return;
        std::vector<makers::Pick> items;
        items.push_back({tr("New version"), "+", tr("A copy of the official game with your changes")});
        for (const std::string& v : list_versions())
            if (v != kOfficialVersion) items.push_back({v, v, version_description(v)});
        picker_.open(win, tr("Which game version do these belong to"), std::move(items), [this](const std::string& v) {
            if (v == "+") {
                naming_ = true, naming_new_ = false;
                naming_text_ = "my-loadouts";
                win.ui.focus = 98;
            } else {
                doc_.load(v);
                chosen_.clear(), search_.clear(), scroll_ = 0;
                dirty_ = false;
                rebuild();
            }
        });
    }
    bool save() {
        if (doc_.name.empty()) return choose_version(), false;
        std::string e;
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
    void add_new(const std::string& name, const std::string& place) {
        if (name.empty() || name.contains('.') || name.contains('=') || name.contains('#') || std::ranges::any_of(entries(), [&](const Entry& e) { return e.name == name; })) {
            status_ = tr("Choose a different name.");
            return;
        }
        const auto before = doc_.lines;
        const bool changed = dirty_;
        put(name, "place", place);
        if (doc_.invalid.empty() && std::string_view(kKinds[kind_]) != "tree") {
            put(name, "stat", "elemental_power");
            put(name, "value", "5");
        }
        if (!doc_.invalid.empty()) {
            doc_.lines = before;
            dirty_ = changed;
            rebuild();
            return;
        }
        chosen_ = name;
        search_.clear();
        choose_current();
    }
    void ask_place() {  // where a new one goes
        const std::string_view k = kKinds[kind_];
        std::vector<makers::Pick> items;
        if (k == "keystone" || k == "tree" || k == "quint") return add_new(naming_text_, "new");
        else if (k == "shard")
            for (const char* n : kRuneSlotNames) items.push_back({n, n, ""});
        else if (k == "rune")
            for (const char* n : {"Marks", "Seals", "Glyphs"}) items.push_back({n, n, ""});
        else if (k == "node") {
            for (const SpecTree& t : spec_trees())
                if (!t.name.empty())
                    for (int tier = 1; tier <= 3; ++tier)
                        for (int side = 1; side <= 2; ++side) {
                            if (!t.tiers[std::size_t(tier - 1)][std::size_t(side - 1)].name.empty()) continue;
                            const std::string p = std::format("{} {} {}", t.name, tier, side);
                            items.push_back({p, p, ""});
                        }
        } else {
            for (const MasteryTree& t : mastery_trees())
                for (int tier = 1; tier <= kMasteryTiers; ++tier) {
                    if (std::ranges::none_of(t.tiers[std::size_t(tier - 1)], [](const MasteryDef& m) { return !m.max_rank; })) continue;
                    const std::string p = std::format("{} {}", t.name, tier);
                    items.push_back({p, p, ""});
                }
        }
        if (items.empty()) {
            status_ = tr("No free slots. Remove an entry first.");
            return;
        }
        const std::string nm = naming_text_;
        picker_.open(win, tr("Where does it go"), std::move(items), [this, nm](const std::string& v) { add_new(nm, v); });
    }

    void toolbar() {
        SDL_Renderer* r = win.ren();
        Ui& ui = win.ui;
        const auto action = makers::version_bar(win, tr("Loadout maker"), doc_, dirty_, tip_);
        if (action == makers::Action::Version) choose_version();
        if (action == makers::Action::History) {
            dirty_ = doc_.lines != doc_.original || !fs::exists(doc_.file());
            ui.focus = ui.drag = ui.num_id = -1;
            status_.clear();
            rebuild();
            choose_current();
        }
        if (action == makers::Action::Save) save();
        if (action == makers::Action::Use && save()) {
            win.exit.use_version = doc_.name;
            if (!win.embedded()) status_ = trf("Choose the version {} in the menu of the game", doc_.name);
            else win.leave();
        }
        float tx = 14;
        const float tw = (win.w - 28) / float(std::size(kKinds));
        for (std::size_t i = 0; i < std::size(kKinds); ++i) {
            if (button(r, ui, tx, 44, tw - 4, 32, fit_text(tr(kKindNames[i]), tw - 14), kind_ == int(i))) kind_ = int(i), chosen_.clear(), search_.clear(), scroll_ = 0;
            tx += tw;
        }
    }

    void frame() {
        SDL_Renderer* r = win.ren();
        Ui& ui = win.ui;
        tip_.clear();
        const bool modal = picker_.active() || naming_;
        const makers::ModalInput input(ui, modal);
        toolbar();
        const std::vector<Entry> all = entries();
        if (chosen_.empty() && !all.empty()) select(all.front());
        const float lw = std::min(460.f, win.w * 0.36f), top = 84, bottom = win.h - 56;
        makers::list_background(win, 80, lw);
        // ---- the list
        if (button(r, ui, 14, top, lw - 4, 28, tr("Add a new one"))) {
            naming_ = true, naming_new_ = true;
            naming_text_ = tr("New");
            ui.focus = 98;
        }
        const std::string old = search_;
        text_field(r, ui, 4, 14, top + 48, lw - 4, search_, tr("Search"));
        if (search_ != old) scroll_ = 0;
        const std::string query = loc::fold(search_);
        const float lt = top + 84;
        const SDL_Rect clip{14, int(lt), int(lw), int(bottom - lt)};
        SDL_SetRenderClipRect(r, &clip);
        if (hover(ui, 14, lt, lw, bottom - lt)) scroll_ -= ui.wheel * 44;
        scroll_ = std::clamp(scroll_, 0.f, scroll_max_);  // [fin-ui]
        float ly = lt - scroll_;
        for (const Entry& e : all) {
            if (!query.empty() && !loc::fold(e.name + " " + e.group + " " + e.desc).contains(query)) continue;
            if (ly > lt - 30 && ly < bottom) {
                const std::string label = e.group.empty() ? e.name : std::format("{}  ({})", e.name, e.group);
                if (button(r, ui, 14, ly, lw - 4, 26, fit_text(label, lw - 16), chosen_ == e.name) && hover(ui, 14, lt, lw, bottom - lt)) select(e);
            }
            ly += 30;
        }
        scroll_max_ = std::max(0.f, ly + scroll_ - bottom + 6);  // [fin-ui]
        SDL_SetRenderClipRect(r, nullptr);
        if (ly == lt - scroll_) text(r, 18, lt + 8, tr("No matches"), {170, 192, 212});
        // ---- the chosen one
        const float x = 14 + lw + 16, w = win.w - x - 14;
        const SDL_Rect edit{int(x - 4), int(top), int(w + 8), int(bottom - top)};
        SDL_SetRenderClipRect(r, &edit);
        if (hover(ui, x, top, w, bottom - top)) edit_scroll_ -= ui.wheel * 52;
        edit_scroll_ = std::clamp(edit_scroll_, 0.f, edit_limit_);
        float y = top - edit_scroll_;
        const auto it = std::ranges::find_if(all, [&](const Entry& e) { return e.name == chosen_; });
        if (it == all.end()) {
            text_fit(r, x, y + 6, tr("Choose one on the left, or add a new one."), w, {200, 200, 215});
        } else {
            const Entry& e = *it;
            text(r, x, y, fit_text(e.name, w, 2), {255, 220, 150}, 2);
            y += 34;
            text_field(r, ui, 1, x, y + 12, w - 110, name_edit_, tr("Name"));
            if (button(r, ui, x + w - 100, y + 12, 100, 28, tr("Rename"), false, name_edit_ != e.name && !name_edit_.empty()) && name_edit_ != e.name && !name_edit_.empty()) {
                if (name_edit_.find_first_of(".=#") != std::string::npos || std::ranges::any_of(all, [&](const Entry& a) { return a.name == name_edit_; }))
                    status_ = tr("Choose a different name.");
                else {
                    put(e.name, "name", name_edit_);
                    if (!doc_.name.empty()) chosen_ = name_edit_;
                }
            }
            y += 54;
            if (e.has_desc) {
                text_field(r, ui, 2, x, y + 12, w - 110, desc_edit_, std::string_view(kKinds[kind_]) == "tree" ? tr("Theme") : tr("What it does (text)"), false, 300);
                if (button(r, ui, x + w - 100, y + 12, 100, 28, tr("Set"))) put(e.name, std::string_view(kKinds[kind_]) == "tree" ? "theme" : "desc", desc_edit_);
                y += 54;
            }
            if (e.keystone) {  // [U-718] which of the game's effects it has (None: only its stat), and what the post-game screen counts
                if (hover(ui, x, y, w, 26)) tip_ = tr("The effect the keystone works with in a match (None: it only gives its stat)");
                if (button(r, ui, x, y, w, 26, std::format("{}: {}", tr("Effect"), tr(e.effect)))) {
                    std::vector<makers::Pick> items;
                    for (const char* n : kKeystoneEffectNames) items.push_back({tr(n), n, ""});
                    const std::string nm = e.name;
                    picker_.open(win, tr("Effect"), std::move(items), [this, nm](const std::string& v) { put(nm, "effect", v); });
                }
                y += 32;
                text_field(r, ui, 3, x, y + 12, w - 110, impact_edit_, tr("What the post-game screen counts for it"), false, 120);
                if (button(r, ui, x + w - 100, y + 12, 100, 28, tr("Set"))) put(e.name, "impact", impact_edit_);
                y += 54;
            }
            if (e.has_stat) {
                const std::string stat = e.mod.key == StatKey::Count ? tr("(none)") : std::string(kStatKeyNames[int(e.mod.key)]);
                if (button(r, ui, x, y, w, 26, std::format("{}: {}", tr("Stat it gives"), stat))) {
                    std::vector<makers::Pick> items;
                    for (int k = 0; k < int(StatKey::Count); ++k) items.push_back({std::string(kStatKeyNames[k]), std::string(kStatKeyNames[k]), ""});
                    const std::string nm = e.name;
                    picker_.open(win, tr("Stat it gives"), std::move(items), [this, nm](const std::string& v) { put(nm, "stat", v); });
                }
                y += 32;
                int v = e.mod.value / 100;
                const int was = v;
                // [U-718] also less than nothing (a drawback), and any number the game takes by typing it ("=" sets: a bare minus would subtract)
                if (slider(r, ui, 10, x, y, w, v, -100, 500, tr("How much"), -100'000, 100'000) && v != was) put(e.name, "value", std::format("={}", v));
                y += 30;
                if (button(r, ui, x, y, w, 24, std::format("{}: {}", tr("A percentage of that stat"), e.mod.pct ? tr("ON") : tr("OFF")), e.mod.pct)) put(e.name, "pct", e.mod.pct ? "0" : "1");
                y += 32;
            }
            if (e.max_rank) {
                int v = e.max_rank;
                const int was = v;
                if (slider(r, ui, 11, x, y, w, v, 1, 9, tr("Ranks")) && v != was) put(e.name, "max_rank", std::to_string(v));
                y += 30;
            }
            if (button(r, ui, x, y + 10, 200, 30, tr("Remove it"))) {
                put(e.name, "removed", "1");
                chosen_.clear();
            }
        }
        edit_limit_ = std::max(0.f, y + edit_scroll_ + 50 - bottom);
        SDL_SetRenderClipRect(r, nullptr);
        makers::scroll_mark(r, x + w + 4, top, bottom - top, edit_scroll_, edit_limit_);
        makers::scroll_mark(r, 14 + lw, lt, bottom - lt, scroll_, scroll_max_);
        fill_rect(r, 0, win.h - 50, win.w, 50, {16, 17, 24, 255});
        text(r, 14, win.h - 42, fit_text(tip_, win.w - 28), {230, 230, 200});
        text(r, 14, win.h - 24, fit_text(status_.empty() ? tr("What players can choose in their setups. It lives in a game version; players who join it get it. A new keystone gives a stat.") : status_, win.w - 28), {170, 240, 180});
        if (naming_) {
            input.restore(ui);
            const float dw = 560, dx = (win.w - dw) / 2, dy = win.h / 2 - 90;
            fill_rect(r, 0, 0, win.w, win.h, {0, 0, 0, 170});
            fill_rect(r, dx, dy, dw, 170, {30, 32, 44, 255});
            rect(r, dx, dy, dw, 170, {255, 190, 110, 255});
            text(r, dx + 16, dy + 12, naming_new_ ? tr("Name of the new one") : tr("Name of the new game version"), {255, 220, 150}, 2);
            text_field(r, ui, 98, dx + 16, dy + 62, dw - 32, naming_text_, tr("Name"));
            if (button(r, ui, dx + 16, dy + 110, 200, 36, tr("OK")) || ui.enter) {
                naming_ = false;
                ui.focus = -1;
                if (naming_new_) {
                    std::erase_if(naming_text_, [](char c) { return std::string_view(".#=").contains(c); });
                    if (!naming_text_.empty()) {
                        if (doc_.name.empty()) {
                            pending_new_ = naming_text_;
                            naming_ = true, naming_new_ = false;
                            naming_text_ = "my-loadouts";
                            ui.focus = 98;
                        } else {
                            ask_place();
                        }
                    }
                } else {
                    doc_.start(makers::version_folder_name(naming_text_));
                    dirty_ = true;
                    rebuild();
                    choose_current();
                    if (!pending_new_.empty()) {
                        naming_text_ = pending_new_;
                        pending_new_.clear();
                        ask_place();
                    }
                }
            }
            if (button(r, ui, dx + 226, dy + 110, 140, 36, tr("Close")) || win.escape) {
                naming_ = false, ui.focus = -1;
                doc_.pending = {};
                pending_new_.clear();
            }
        } else if (picker_.active()) {
            input.restore(ui);
            picker_.draw(win);
        }
    }
};

}  // namespace

namespace em::makers {

int loadout_main(int, char**) {
    tool::go_to_game_folder();
    loc::load(tool::language_of_game());
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::println(stderr, "SDL_Init: {}", SDL_GetError());
        return 1;
    }
    load_standalone_content();
    {
        auto maker = std::make_unique<LoadoutMaker>();
        if (!maker->init()) {
            SDL_Quit();
            return 1;
        }
        maker->run();
    }
    SDL_Quit();
    return 0;
}

tool::ToolExit loadout_embedded(SDL_Window* win, SDL_Renderer* ren) {
    auto maker = std::make_unique<LoadoutMaker>();
    maker->win.attach(win, ren);
    if (!maker->init()) return {};
    maker->run();
    return maker->win.exit;
}

}  // namespace em::makers
