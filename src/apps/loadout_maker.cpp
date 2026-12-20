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
#include "client/resources.hpp"
#include "core/numbers.hpp"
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
        resources_.init(win.ren(), "_maker");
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
    Resources resources_;
    std::string exact_;
    makers::Picker picker_;
    makers::VersionDoc doc_;
    int kind_ = 0;
    std::string search_, chosen_, status_, tip_, name_edit_, desc_edit_, impact_edit_, naming_text_, pending_new_;
    bool dirty_ = false, naming_ = false, naming_new_ = false;
    float edit_scroll_ = 0, edit_limit_ = 0, scroll_ = 0, scroll_max_ = 0;  // [fin-ui] (the list's height measured last frame: it never scrolls past its end)

    // [U-775] Use the setup screen's icon folders. Custom entries without
    // art inherit the stat graphic or, for keystones, the selected effect.
    static const KeystoneDef* effect_of(const Entry& e) {
        if (e.keystone)
            for (const auto& k : kDefaultKeystones)
                if (e.effect == kKeystoneEffectNames[std::size_t(k.id)]) return &k;
        return nullptr;
    }
    void icon(std::string_view name, StatKey stat, float x, float y, float side, const KeystoneDef* effect = nullptr) {
        constexpr const char* folders[] = {"keystones", "loadout", "loadout", "runes", "runes", "runes", "masteries"};
        auto image = [&](std::string_view id) { return resources_.texture(std::format("icons/{}/{}.png", folders[kind_], Resources::slug(id))); };
        auto* texture = image(name);
        if (!texture && effect) texture = image(effect->name);
        if (!texture && stat < StatKey::Count) texture = resources_.texture(std::format("icons/stats/{}.png", kStatKeyNames[int(stat)]));
        const SDL_FRect dst{x, y, side, side};
        if (texture) SDL_RenderTexture(win.ren(), texture, nullptr, &dst);
        else {
            fill_rect(win.ren(), x, y, side, side, {31, 62, 76});
            text(win.ren(), x + side / 2 - 4, y + side / 2 - 4, utf8_cut(name, 1), {131, 223, 201});
        }
        rect(win.ren(), x, y, side, side, {91, 135, 148});
    }

    static std::string stat_name(StatKey key) {
        if (key == StatKey::Count) return tr("(none)");
        std::string label = kStatKeyNames[int(key)];
        std::ranges::replace(label, '_', ' ');
        return tr(label);
    }
    static std::string amount(int value) {
        return value % 100 == 0 ? std::to_string(value / 100) : std::format("{:.2f}", value / 100.);
    }
    static std::string bonus(StatMod m, int copies = 1) {
        if (m.key == StatKey::Count || !m.value) return tr("No stat bonus");
        const auto n = std::string(m.value > 0 ? "+" : "") + amount(m.value * copies);
        if (m.pct) return trf("{}% of {}", n, stat_name(m.key));
        return stat_is_pct(m.key) ? trf("{}% {}", n, stat_name(m.key)) : trf("{} {}", n, stat_name(m.key));
    }

    void preview(const Entry& e, int matches, float x, float& y, float w) {
        auto* r = win.ren();
        const auto* effect = effect_of(e);
        const std::string_view kind = kKinds[kind_];
        const int copies = kind == "rune" ? kClassicSlots : kind == "quint" ? kQuintSlots : std::max(1, e.max_rank);
        const Rgba mint{126, 223, 206}, gold{255, 213, 144};
        const bool changed = name_edit_ != e.name || desc_edit_ != e.desc || impact_edit_ != e.impact || (e.has_stat && exact_ != amount(e.mod.value));
        const bool empty = e.has_stat && !effect && (e.mod.key == StatKey::Count || !e.mod.value);
        const std::string badge = changed ? tr("Text not applied") : dirty_ ? tr("Unsaved changes") : doc_.name.empty() ? tr("Official") : doc_.name;
        const float badge_w = std::min(w * .3f, text_w(badge) + 24);
        fill_rect(r, x, y, w, 94, {25, 45, 59});
        fill_rect(r, x, y, 3, 94, mint);
        icon(e.name, e.mod.key, x + 14, y + 13, 68, effect);
        text_fit(r, x + 96, y + 14, tr(e.name), w - badge_w - 120, gold, 1.85f);
        fill_rect(r, x + w - badge_w - 10, y + 10, badge_w, 24, {18, 31, 44});
        text_fit(r, x + w - badge_w, y + 17, badge, badge_w - 16, changed || dirty_ ? gold : mint);
        const auto group = e.group.empty() ? tr(kKindNames[kind_]) : tr(e.group);
        text_fit(r, x + 96, y + 43, group, w - 112, {176, 199, 215}, 1.1f);
        const std::string detail = effect ? tr(effect->desc) : e.has_stat ? bonus(e.mod) : tr(e.desc);
        text_fit(r, x + 96, y + 65, detail, w - 112, mint, 1.24f);
        y += 102;
        if (e.keystone && !e.desc.empty() && (!effect || e.desc != effect->desc)) {
            text_fit(r, x + 2, y + 3, trf("Description · {}", tr(e.desc)), w - 4, {176, 199, 215});
            y += 22;
        }
        if (e.keystone || copies > 1) {
            const float cw = (w - 6) / 2;
            auto tile = [&](float left, const std::string& heading, const std::string& value) {
                fill_rect(r, left, y, cw, 52, {23, 36, 51});
                text_fit(r, left + 12, y + 8, heading, cw - 24, {160, 186, 206});
                text_fit(r, left + 12, y + 28, value, cw - 24, mint, 1.25f);
            };
            tile(x, e.keystone ? tr("Stat bonus") : e.max_rank ? tr("Per rank") : tr("One slot"), bonus(e.mod));
            if (e.keystone) tile(x + cw + 6, tr("Post-game counter"), e.impact.empty() ? tr("(none)") : tr(e.impact));
            else tile(x + cw + 6, e.max_rank ? trf("Rank {}", copies) : trf("{} matching slots", copies), bonus(e.mod, copies));
            y += 60;
        }
        std::string help;
        if (!doc_.invalid.empty()) help = doc_.invalid;
        else if (changed) help = tr("Use Rename or Set to apply the text before saving.");
        else if (matches > 1) help = trf("This name appears in {} slots. Edits affect all of them.", matches);
        else if (empty) help = tr("Choose a stat and a nonzero amount to give this entry a bonus.");
        else if (e.keystone) help = tr("Effect controls gameplay. Keep the description and counter in sync with it.");
        else if (kind == "tree") help = tr("Choose a node below to edit its bonus. Players pick one node per tier.");
        else if (e.mod.pct) help = tr("Percentage bonuses apply after flat bonuses.");
        else help = tr("Use Exact amount for fractions or negative values.");
        text_fit(r, x + 2, y + 4, help, w - 4, changed || empty || matches > 1 ? gold : Rgba{176, 196, 211}, 1.1f);
        y += 32;
    }

    // Jump from a tree to the same entry in the node editor.
    void tree_preview(const Entry& e, float x, float& y, float w) {
        const auto& trees = spec_trees();
        const auto it = std::ranges::find(trees, e.name, &SpecTree::name);
        if (it == trees.end()) return;
        const float cw = (w - 6) / 2;
        for (const auto& tier : it->tiers) {
            for (std::size_t i = 0; i < tier.size(); ++i) {
                const auto& node = tier[i];
                const float bx = x + float(i) * (cw + 6);
                if (button(win.ren(), win.ui, bx, y, cw, 52, node.name.empty() ? tr("Empty slot") : "", false, !node.name.empty())) {
                    kind_ = 2;
                    chosen_ = node.name;
                    search_.clear();
                    scroll_ = 0;
                    choose_current();
                    win.ui.focus = -1;
                }
                if (node.name.empty()) continue;
                icon(node.name, node.mod.key, bx + 8, y + 8, 36);
                text_fit(win.ren(), bx + 54, y + 9, tr(node.name), cw - 66, {232, 236, 241}, 1.15f);
                text_fit(win.ren(), bx + 54, y + 30, bonus(node.mod), cw - 66, {124, 219, 199});
            }
            y += 58;
        }
    }

    void select(const Entry& e) {
        edit_scroll_ = 0;
        exact_ = amount(e.mod.value);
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
        if (value.contains('#')) {
            status_ = tr("Use text without # in a version file.");
            return;
        }
        if (doc_.name.empty()) {
            doc_.pending = {std::format("setup.{}.{}.{}", kKinds[kind_], name, key), value};
            naming_ = true, naming_new_ = false;
            naming_text_ = "my-loadouts";
            win.ui.focus = 98;
            return;
        }
        status_.clear();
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
            if (button(r, ui, tx, 44, tw - 4, 32, tr(kKindNames[i]), kind_ == int(i)) && kind_ != int(i)) {
                kind_ = int(i), chosen_.clear(), search_.clear(), scroll_ = 0;
                ui.focus = ui.num_id = -1;
            }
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
        resources_.load_budget(12);
        if (!all.empty() && std::ranges::find(all, chosen_, &Entry::name) == all.end()) select(all.front());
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
            if (!query.empty() && !loc::fold(e.name + " " + tr(e.name) + " " + tr(e.group) + " " + tr(e.desc) + " " + stat_name(e.mod.key)).contains(query)) continue;
            if (ly > lt - 46 && ly < bottom) {
                if (button(r, ui, 14, ly, lw - 4, 42, "", chosen_ == e.name) && hover(ui, 14, lt, lw, bottom - lt)) {
                    select(e);
                    ui.focus = ui.num_id = -1;
                }
                const auto* effect = effect_of(e);
                icon(e.name, e.mod.key, 20, ly + 5, 32, effect);
                text_fit(r, 62, ly + 6, tr(e.name), lw - 64, {232, 237, 241}, 1.18f);
                const std::string sub = effect ? tr(effect->impact) : !e.has_stat ? tr(e.desc) : !e.group.empty() ? tr(e.group) : bonus(e.mod);
                text_fit(r, 62, ly + 25, sub, lw - 64, {147, 205, 200});
            }
            ly += 46;
        }
        scroll_max_ = std::max(0.f, ly + scroll_ - bottom + 6);  // [fin-ui]
        SDL_SetRenderClipRect(r, nullptr);
        if (ly == lt - scroll_) text(r, 18, lt + 8, tr("No matches"), {170, 192, 212});
        // Short lists have room to show how many choices this version can hold.
        const int slots = kind_ == 0 ? kMaxKeystones : kind_ == 1 ? kMaxSpecTrees : kind_ == 5 ? kQuintKinds : 0;
        if (slots && query.empty() && ly + 104 < bottom) {
            fill_rect(r, 14, ly + 12, lw - 4, 86, {20, 33, 47});
            text_fit(r, 26, ly + 24, trf("{} of {} slots used", all.size(), slots), lw - 28, {190, 207, 220}, 1.16f);
            const float stride = (lw - 24) / slots;
            for (int i = 0; i < slots; ++i)
                fill_rect(r, 26 + stride * i, ly + 49, stride - 4, 6, i < int(all.size()) ? Rgba{101, 209, 195} : Rgba{57, 78, 99});
            const auto hint = kind_ == 0 ? tr("Players pick one keystone.") : kind_ == 1 ? tr("Players pick one tree.") : trf("Players can fill {} slots.", kQuintSlots);
            text_fit(r, 26, ly + 70, hint, lw - 28, {159, 189, 209});
        }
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
            preview(e, int(std::ranges::count(all, e.name, &Entry::name)), x, y, w);
            text_field(r, ui, 1, x, y + 12, w - 110, name_edit_, tr("Name"));
            if (button(r, ui, x + w - 100, y + 12, 100, 28, tr("Rename"), false, name_edit_ != e.name && !name_edit_.empty()) && name_edit_ != e.name && !name_edit_.empty()) {
                if (name_edit_.front() == ' ' || name_edit_.back() == ' ' || name_edit_.find_first_of(".=#") != std::string::npos || std::ranges::any_of(all, [&](const Entry& a) { return a.name == name_edit_; }))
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
                    for (const auto& k : kDefaultKeystones) items.push_back({tr(k.name), kKeystoneEffectNames[std::size_t(k.id)], tr(k.desc)});
                    items.push_back({tr("None"), "None", tr("Stat bonus")});
                    const std::string nm = e.name;
                    picker_.open(win, tr("Effect"), std::move(items), [this, nm](const std::string& v) { put(nm, "effect", v); });
                }
                y += 32;
                text_field(r, ui, 3, x, y + 12, w - 110, impact_edit_, tr("What the post-game screen counts for it"), false, 120);
                if (button(r, ui, x + w - 100, y + 12, 100, 28, tr("Set"))) put(e.name, "impact", impact_edit_);
                y += 54;
            }
            if (e.has_stat) {
                const std::string stat = stat_name(e.mod.key);
                if (button(r, ui, x, y, w, 26, std::format("{}: {}", tr("Stat it gives"), stat))) {
                    std::vector<makers::Pick> items;
                    for (int k = 0; k < int(StatKey::Count); ++k) items.push_back({stat_name(StatKey(k)), std::string(kStatKeyNames[k]), kStatKeyNames[k]});
                    const std::string nm = e.name;
                    picker_.open(win, tr("Stat it gives"), std::move(items), [this, nm](const std::string& v) { put(nm, "stat", v); });
                }
                y += 32;
                int v = e.mod.value / 100;
                const int was = v;
                // [U-718] also less than nothing (a drawback), and any number the game takes by typing it ("=" sets: a bare minus would subtract)
                if (slider(r, ui, 10, x, y, w, v, -100, 500, tr("Whole points"), -100'000, 100'000) && v != was) {
                    exact_ = std::to_string(v);
                    put(e.name, "value", "=" + exact_);
                }
                y += 28;
                const bool commit = text_field(r, ui, 5, x, y + 12, w - 110, exact_, tr("Exact amount"), false, 16);
                if (button(r, ui, x + w - 100, y + 12, 100, 28, tr("Set")) || commit) {
                    std::string decimal = exact_;
                    std::ranges::replace(decimal, ',', '.');
                    if (decimal.starts_with('+')) decimal.erase(0, 1);
                    const auto value = parse_num_expr("=" + decimal);
                    if (value && !value->relative() && value->v >= -100000 && value->v <= 100000) {
                        exact_ = amount(int(apply_num_expr(*value, 0, 100)));
                        put(e.name, "value", "=" + exact_);
                    } else status_ = tr("Enter a number between -100000 and 100000.");
                }
                y += 48;
                if (button(r, ui, x, y, w, 24, std::format("{}: {}", tr("A percentage of that stat"), e.mod.pct ? tr("ON") : tr("OFF")), e.mod.pct)) put(e.name, "pct", e.mod.pct ? "0" : "1");
                y += 32;
            }
            if (e.max_rank) {
                int v = e.max_rank;
                const int was = v;
                if (slider(r, ui, 11, x, y, w, v, 1, 9, tr("Ranks")) && v != was) put(e.name, "max_rank", std::to_string(v));
                y += 30;
            }
            if (!e.has_stat) tree_preview(e, x, y, w);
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
                    if (naming_text_.empty() || naming_text_.find_first_of(".=#") != std::string::npos ||
                        naming_text_.front() == ' ' || naming_text_.back() == ' ' ||
                        std::ranges::find(all, naming_text_, &Entry::name) != all.end()) status_ = tr("Choose a different name.");
                    else {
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
