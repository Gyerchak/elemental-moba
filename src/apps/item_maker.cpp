// [U-535] The item maker: own items and changes to built-in ones. They live in a game version (versions/<name>/version.txt,
// item.<name>.<key> = value), so they reach everyone who joins that version. The official game is never changed.
#include <SDL3/SDL.h>

#include <algorithm>
#include <filesystem>
#include <format>
#include <map>
#include <memory>
#include <print>
#include <span>
#include <string>
#include <vector>

#include "apps/maker_ui.hpp"
#include "apps/makers.hpp"
#include "core/items.hpp"
#include "core/stats.hpp"
#include "game/content.hpp"  // [U-740] kQuietNames
#include "game/item_keys.hpp"  // [U-718]
#include "game/skills/item_skills.hpp"  // [U-718] the names of the item skills
#include "game/match/game_rules.hpp"
#include "game/versions.hpp"

using namespace em;
using namespace em::gfx;
using loc::tr;
using loc::trf;
namespace fs = std::filesystem;

namespace {

class ItemMaker {
public:
    tool::Window win;
    bool init() {
        if (!win.embedded() && !win.open("Elemental MOBA - Item maker", 1400, 860)) return false;
        doc_.prefix = "item.";
        const auto all = list_versions();
        for (const std::string& v : all)
            if (v != kOfficialVersion && current_version() == v) doc_.load(v);
                typed_.clear(), scroll_ = list_scroll_ = 0;
        rebuild();
        return true;
    }
    void run() {
        while (win.begin([this](const SDL_Event& e) {
            if (e.type == SDL_EVENT_DROP_FILE && e.drop.data && !naming_ && !picker_.active()) icon_path_ = e.drop.data;
        })) {
            frame();
            tour();  // [fin-ui]
            win.dirty = dirty_;
            win.end();
        }
    }

    // [fin-ui] (EM_MAKER_TOUR: the first item of each tier and the first with an active, each at the top and scrolled to the end)
    void tour() {
        static tool::Tour t;
        static std::vector<std::string> names;
        if (names.empty())
            for (std::string_view want : {"Mythic", "Epic", "Basic", "active"})
                for (const ItemDef& d : kItems)
                    if (want == "active" ? d.active != ItemActive::None : tr(item_tier(d) == ItemTier::Basic ? "Basic" : item_tier(d) == ItemTier::Epic ? "Epic" : "Mythic") == tr(want)) {
                        names.push_back(std::string(d.name));
                        break;
                    }
        t.run(win, names.size() * 2, [&](std::size_t i) { item_ = names[i / 2], scroll_ = i % 2 ? scroll_max_ : 0.f; },
              [&](std::size_t i) { return std::format("item{}_{}", i / 2, i % 2 ? "end" : "top"); });
    }

private:
    makers::Picker picker_;
    makers::VersionDoc doc_;
    std::string item_, search_, status_, tip_, icon_path_;
    bool dirty_ = false, naming_ = false, new_item_ = false;
    std::string naming_text_;
    float list_scroll_ = 0, scroll_ = 0, list_max_ = 0, scroll_max_ = 0;  // [fin-ui] (the most each may scroll: its height measured last frame)
    makers::Fold fold_;                         // [U-718] the blocks of keys
    std::map<std::string, std::string> typed_;  // [U-718] the texts being typed (per key) …
    std::string typed_for_;                     // … of this item

    void rebuild() {  // the table = the version as saved + what is being edited
        std::string e = doc_.name.empty() ? apply_version(kOfficialVersion) : std::string();
        if (!doc_.name.empty() && fs::exists(doc_.file())) e = apply_version(doc_.name);
        else if (!doc_.name.empty()) e = apply_version(kOfficialVersion);
        if (!e.empty()) status_ = e;
        restore_items();
        for (const makers::VersionDoc::Line& l : doc_.lines) {
            const auto d2 = l.key.rfind('.');
            if (d2 == std::string::npos || d2 <= 5) continue;
            if (const std::string er = apply_item_line(l.key.substr(5, d2 - 5), l.key.substr(d2 + 1), l.value); !er.empty()) status_ = er;
        }
    }
    void set(const std::string& key, const std::string& value) {
        if (doc_.name.empty()) {
            doc_.pending = {"item." + item_ + "." + key, value};
            naming_ = true, new_item_ = false;
            naming_text_ = "my-items";
            win.ui.focus = 98;
            return;
        }
        doc_.set("item." + item_ + "." + key, value);
        dirty_ = true;
        rebuild();
    }
    const ItemDef* cur() const {
        const int i = item_index(item_);
        return i >= 0 ? &kItems[std::size_t(i)] : nullptr;
    }
    void choose_version(bool confirmed = false) {
        if (!confirmed && !makers::confirm_switch(win, picker_, dirty_, [this] { choose_version(true); })) return;
        std::vector<makers::Pick> items;
        items.push_back({tr("New version"), "+", tr("A copy of the official game with your changes")});
        for (const std::string& v : list_versions())
            if (v != kOfficialVersion) items.push_back({v, v, version_description(v)});
        picker_.open(win, tr("Which game version do these items belong to"), std::move(items), [this](const std::string& v) {
            if (v == "+") {
                naming_ = true, new_item_ = false;
                naming_text_ = "my-items";
                win.ui.focus = 98;
            } else {
                doc_.load(v);
                typed_.clear(), scroll_ = list_scroll_ = 0;
                dirty_ = false;
                rebuild();
            }
        });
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
        return true;
    }
    void take_icon() {
        if (doc_.name.empty() || item_.empty() || icon_path_.empty()) return;
        std::string id;
        for (char c : item_) {
            if (c == '\'') continue;
            id += c == ' ' || c == '-' ? '_' : char(std::tolower(static_cast<unsigned char>(c)));
        }
        const fs::path dir = fs::path("versions") / doc_.name / "pack" / "icons" / "items";
        std::error_code ec;
        fs::create_directories(dir, ec);
        fs::copy_file(icon_path_, dir / (id + ".png"), fs::copy_options::overwrite_existing, ec);
        status_ = ec ? ec.message() : trf("The picture is the icon of {}", item_);
        icon_path_.clear();
    }

    void toolbar() {
        SDL_Renderer* r = win.ren();
        Ui& ui = win.ui;
        text(r, 14, 12, tr("Item maker"), {255, 200, 120}, 2);
        float x = 14 + text_w(tr("Item maker"), 2) + 16;
        if (button(r, ui, x, 8, 320, 28, fit_text(std::format("{}: {}", tr("Game version"), doc_.name.empty() ? tr("(choose one)") : doc_.name), 308), doc_.name.empty())) choose_version();
        x += 324;
        if (button(r, ui, x, 8, 110, 28, tr("New item"))) {
            naming_ = true, new_item_ = true;
            naming_text_ = "New Item";
            ui.focus = 98;
        }
        x += 114;
        if (button(r, ui, x, 8, 110, 28, dirty_ ? tr("Save *") : tr("Save"), dirty_)) save();
        x += 114;
        const bool can_use = !doc_.name.empty();
        if (can_use && hover(ui, x, 8, 170, 28)) tip_ = tr("Practice and hosting then run this version; players who join get it");
        if (button(r, ui, x, 8, 170, 28, tr("Use it in the game"), false, can_use) && can_use) {
            if (!save()) return;
            win.exit.use_version = doc_.name;
            if (!win.embedded()) status_ = trf("Choose the version {} in the menu of the game", doc_.name);
            else win.leave();
        }
        if (button(r, ui, win.w - 120, 8, 110, 28, std::format("{}: {}", tr("Language"), loc::current()))) loc::load(tool::next_language(loc::current()));
    }

    void list_panel(float x, float y, float w, float h) {
        SDL_Renderer* r = win.ren();
        Ui& ui = win.ui;
        const std::string old = search_;
        text_field(r, ui, 1, x, y + 14, w, search_, tr("Search"));
        if (search_ != old) list_scroll_ = 0;
        const float top = y + 56, bottom = y + h;
        const SDL_Rect clip{int(x), int(top), int(w), int(bottom - top)};
        SDL_SetRenderClipRect(r, &clip);
        if (hover(ui, x, top, w, bottom - top)) list_scroll_ -= ui.wheel * 44;
        list_scroll_ = std::clamp(list_scroll_, 0.f, list_max_);  // [fin-ui]
        const std::string low = loc::fold(search_);
        float ly = top - list_scroll_;
        for (const ItemDef& d : kItems) {
            // [U-756] Match translated names and the keys used in version files.
            if (!low.empty() && loc::fold(d.name).find(low) == std::string::npos && loc::fold(tr(d.name)).find(low) == std::string::npos) continue;
            if (ly > top - 30 && ly < bottom) {
                const bool own = std::ranges::any_of(doc_.lines, [&](const auto& l) { return l.key.starts_with("item." + std::string(d.name) + "."); });
                if (button(r, ui, x, ly, w - 4, 26, fit_text(trf("{}{}   {} g", own ? "* " : "", tr(d.name), d.cost), w - 16), item_ == d.name) && hover(ui, x, top, w, bottom - top)) item_ = std::string(d.name), scroll_ = 0;
            }
            ly += 30;
        }
        list_max_ = std::max(0.f, ly + list_scroll_ - bottom + 6);  // [fin-ui]
        SDL_SetRenderClipRect(r, nullptr);
    }

    // [U-718] the block of the maker a key of the item is drawn in (the keys written by hand below included)
    static std::string section_of(const std::string& key) {
        if (const ItemKey* k = find_item_key(key)) return k->sec ? k->sec : "";
        if (key == "aura" || key == "for_range" || key == "quiet") return kIkGives;
        if (key == "mech" || key == "not_with") return kIkSold;
        if (key == "active" || key.starts_with("use_stat")) return kIkUse;
        if (key == "passive") return kIkPassive;
        if (key == "stack_key" || key == "same_source" || key == "other_source" || key == "source_is" || key == "values" || key == "max_stacks") return kIkStacks;
        return "";
    }
    static std::string bits_text(std::int64_t mask, std::span<const char* const> names) {
        std::string t;
        for (std::size_t i = 0; i < names.size(); ++i)
            if (mask >> i & 1) t += (t.empty() ? "" : ", ") + std::string(names[i]);
        return t.empty() ? "0" : t;
    }

    void edit_panel(float x, float y, float w, float h) {
        SDL_Renderer* r = win.ren();
        Ui& ui = win.ui;
        const ItemDef* dp = cur();
        if (!dp) {
            text_fit(r, x, y + 10, tr("Choose an item on the left, or press New item."), w, {200, 200, 215});
            return;
        }
        const ItemDef d = *dp;  // rebuild() replaces the table mid-frame
        if (typed_for_ != item_) typed_.clear(), typed_for_ = item_;
        const SDL_Rect clip{int(x - 4), int(y), int(w + 8), int(h)};
        SDL_SetRenderClipRect(r, &clip);
        if (hover(ui, x, y, w, h)) scroll_ -= ui.wheel * 44;
        scroll_ = std::clamp(scroll_, 0.f, scroll_max_);  // [fin-ui]
        float py = y + 6 - scroll_;
        const auto seen = [&](float rows = 26) { return py + rows > y - 4 && py < y + h; };
        text(r, x, py, fit_text(tr(d.name), w, 2), {255, 220, 150}, 2);
        py += 28;
        const ItemTier tier = item_tier(d);
        text(r, x, py, fit_text(trf("Price {} g, recipe {} g, {}", d.cost, recipe_cost(d), tr(tier == ItemTier::Basic ? "Basic" : tier == ItemTier::Epic ? "Epic" : tier == ItemTier::Mythic ? "Mythic" : "Legendary")), w), {190, 190, 205});
        py += 22;
        // a number: written "=-10" when negative (a bare -10 would subtract); typed numbers may go beyond the bar (lo..hi) up to what the game stores
        auto number = [&](const char* key, const char* label, int v, int lo, int hi, int id, std::int64_t tmin, std::int64_t tmax) {
            if (seen()) {
                int nv = v;
                if (slider(r, ui, id, x, py, w, nv, lo, hi, tr(label), int(tmin), int(tmax)) && nv != v) set(key, (nv < 0 ? "=" : "") + std::to_string(nv));
            }
            py += 26;
        };
        auto choice = [&](const char* key, const char* label, const char* shown, std::vector<const char*> names) {
            if (seen(28) && button(r, ui, x, py, w, 24, std::format("{}: {}", tr(label), tr(shown)))) {
                std::vector<makers::Pick> items;
                for (const char* n : names) items.push_back({tr(n), n, ""});
                const std::string k = key;
                picker_.open(win, tr(label), std::move(items), [this, k](const std::string& v) { set(k, v); });
            }
            py += 28;
        };
        auto toggle = [&](const char* key, const char* label, bool on) {
            if (seen(28) && button(r, ui, x, py, w, 24, std::format("{}: {}", tr(label), on ? tr("ON") : tr("OFF")), on)) set(key, on ? "0" : "1");
            py += 28;
        };
        // one row of kItemKeys by its kind
        auto key_row = [&](std::size_t i) {
            const ItemKey& k = kItemKeys[i];
            const std::int64_t n = item_key_number(d, k);
            switch (k.kind) {
                case IKind::Num: number(k.key, k.label, int(n), k.lo, k.hi, 2000 + int(i), item_key_min(k), item_key_max(k)); break;
                case IKind::Flag: toggle(k.key, k.label, n != 0); break;
                case IKind::Name: {
                    std::vector<const char*> names(k.names.begin(), k.names.end());
                    choice(k.key, k.label, std::size_t(n) < k.names.size() ? k.names[std::size_t(n)] : "?", names);
                    break;
                }
                case IKind::Bits: {
                    if (seen(18)) text(r, x, py, fit_text(tr(k.label), w), {200, 200, 215});
                    py += 18;
                    const float cw = w / 2;
                    for (std::size_t b = 0; b < k.names.size(); ++b) {
                        const float bx = x + cw * float(b % 2);
                        if (seen(28) && button(r, ui, bx, py, cw - 4, 24, fit_text(tr(k.names[b]), cw - 16), (n >> b & 1) != 0)) set(k.key, bits_text(n ^ (std::int64_t(1) << b), k.names));
                        if (b % 2 == 1 || b + 1 == k.names.size()) py += 28;
                    }
                    break;
                }
                case IKind::Text: {  // typed here; Enter or Set writes it
                    const std::string now(item_key_text(d, k));
                    std::string& buf = typed_.try_emplace(k.key, now).first->second;
                    if (seen(46)) {
                        const bool enter = text_field(r, ui, 3000 + int(i), x, py + 14, w - 70, buf, tr(k.label), false, 120);
                        if ((button(r, ui, x + w - 64, py + 14, 64, 28, tr("Set")) || enter) && buf != now) set(k.key, buf.empty() ? "none" : buf);
                    }
                    py += 50;
                    break;
                }
                case IKind::Item: case IKind::Skill: {  // chosen from a list
                    const std::string now(item_key_text(d, k));
                    if (seen(28) && button(r, ui, x, py, w, 24, fit_text(std::format("{}: {}", tr(k.label), now.empty() ? tr("(none)") : tr(now)), w - 12))) {
                        std::vector<makers::Pick> items{{tr("(none)"), "none", ""}};
                        if (k.kind == IKind::Item)
                            for (const ItemDef& o : kItems) items.push_back({tr(o.name), std::string(o.name), trf("{} g", o.cost)});
                        else
                            for (const SkillDef& sk : data::kItemSkills) items.push_back({tr(sk.name), std::string(sk.name), tr(sk.desc)});
                        const std::string key = k.key;
                        picker_.open(win, tr(k.label), std::move(items), [this, key](const std::string& v) { set(key, v); });
                    }
                    py += 28;
                    break;
                }
            }
        };
        number("cost", "Price", d.cost, 0, 6000, 1000, 0, 100'000'000);
        constexpr const char* kGroups[] = {"None", "Boots", "ElementWard", "Special"};
        constexpr const char* kLimits[] = {"Many", "One", "OnePerGroup"};
        choice("group", "Group", kGroups[std::size_t(d.group)], {kGroups, kGroups + 4});
        choice("limit", "How many one champion may carry", kLimits[std::size_t(d.limit)], {kLimits, kLimits + 3});
        const float half = w / 2;
        if (seen(30)) {
            if (button(r, ui, x, py, half - 4, 24, std::format("{}: {}", tr("Unique"), d.unique ? tr("ON") : tr("OFF")), d.unique)) set("unique", d.unique ? "0" : "1");
            if (button(r, ui, x + half, py, half - 4, 24, std::format("{}: {}", tr("Walks through units"), d.ghost ? tr("ON") : tr("OFF")), d.ghost)) set("ghost", d.ghost ? "0" : "1");
        }
        py += 30;
        if (seen(30)) {
            if (button(r, ui, x, py, half - 4, 24, std::format("{}: {}", tr("Mythic (one per champion)"), d.mythic ? tr("ON") : tr("OFF")), d.mythic)) set("mythic", d.mythic ? "0" : "1");  // [fin-sections] [U-321]
            if (button(r, ui, x + half, py, half - 4, 24, std::format("{}: {}", tr("Taken off the shop"), d.mod == "removed" ? tr("ON") : tr("OFF")), d.mod == "removed")) set("removed", d.mod == "removed" ? "0" : "1");
        }
        py += 30;
        // ---- the parts
        text(r, x, py, tr("Made of (parts)"), {255, 220, 150});
        py += 18;
        for (std::size_t i = 0; i < d.from.size(); ++i) {
            const float pw = w / 3;
            if (seen(28) && button(r, ui, x + pw * float(i), py, pw - 4, 24, d.from[i].empty() ? tr("(none)") : fit_text(tr(d.from[i]), pw - 12))) {
                std::vector<makers::Pick> items{{tr("(none)"), "", ""}};
                for (const ItemDef& o : kItems)
                    if (o.name != d.name) items.push_back({tr(o.name), std::string(o.name), trf("{} g", o.cost)});
                picker_.open(win, tr("Made of (parts)"), std::move(items), [this, i](const std::string& v) {
                    const ItemDef* c = cur();
                    if (!c) return;
                    std::array<std::string, 3> parts;
                    for (std::size_t k = 0; k < 3; ++k) parts[k] = std::string(c->from[k]);
                    parts[i] = v;
                    std::string joined;
                    for (const std::string& p : parts)
                        if (!p.empty()) joined += (joined.empty() ? "" : ", ") + p;
                    set("from", joined);
                });
            }
        }
        py += 30;
        // ---- the blocks of keys [U-718]: every key of the item is in one of them
        std::map<std::string, int> changed;
        const std::string mine = "item." + item_ + ".";
        for (const makers::VersionDoc::Line& l : doc_.lines)
            if (l.key.starts_with(mine)) ++changed[section_of(l.key.substr(mine.size()))];
        if (seen(30)) {
            text_fit(r, x, py + 6, tr("Click a title to open or close it."), w - 250, {150, 150, 170});
            if (button(r, ui, x + w - 244, py, 120, 22, tr("Open all"))) fold_.set_all(true);
            if (button(r, ui, x + w - 120, py, 120, 22, tr("Close all"))) fold_.set_all(false);
        }
        py += 30;
        constexpr const char* kPlain[] = {"Both", "Melee", "Ranged"};  // [U-614]
        for (const char* sec : kItemSections) {
            if (!fold_.bar(win, sec, tr(sec), x, py, w, y, y + h, changed[sec])) continue;
            // by hand: the keys that name an enum or are more than one number
            if (sec == std::string_view(kIkSold)) {
                std::vector<const char*> mechs{"none"};
                for (const MechInfo& m : kMechs) mechs.push_back(m.key);
                choice("mech", "Sold only where this is allowed", d.mech < std::size(kMechs) ? kMechs[d.mech].key : "none", mechs);
                choice("not_with", "Not sold where this is allowed", d.not_with < std::size(kMechs) ? kMechs[d.not_with].key : "none", mechs);
            } else if (sec == std::string_view(kIkUse)) {
                choice("active", "Use (key)", kItemActiveNames[std::min<std::size_t>(std::size_t(d.active), std::size(kItemActiveNames) - 1)], {std::begin(kItemActiveNames), std::end(kItemActiveNames)});
                number("active_cd_ms", "Use: cooldown (ms)", d.active_cd_ms, 0, 300000, 1001, 0, 100'000'000);
                toggle("consumed", "Used up when used", d.consumed);  // [U-614] (wards, dust)
            } else if (sec == std::string_view(kIkPassive)) {
                choice("passive", "Passive", kItemPassiveNames[std::min<std::size_t>(std::size_t(d.passive), std::size(kItemPassiveNames) - 1)], {std::begin(kItemPassiveNames), std::end(kItemPassiveNames)});
            } else if (sec == std::string_view(kIkStacks)) {
                std::vector<const char*> stats{"none"};
                for (const char* n : kStatKeyNames) stats.push_back(n);
                choice("stack_key", "Stacks give", d.stack_key == StatKey::Count ? "none" : kStatKeyNames[int(d.stack_key)], stats);
            }
            for (std::size_t i = 0; i < std::size(kItemKeys); ++i)
                if (kItemKeys[i].sec && sec == std::string_view(kItemKeys[i].sec)) key_row(i);
            if (sec == std::string_view(kIkGives)) {
                number("aura", "Aura: its other stats for allies within", d.aura, 0, 3000, 1002, 0, 3'000);  // [U-614] Dota-like
                choice("for_range", "Its stats count for", kPlain[std::min<std::size_t>(d.for_range, 2)], {kPlain, kPlain + 3});
                std::vector<const char*> events{"none"};  // [U-740] its stats only while its carrier has not been <event> for a time
                for (const std::string_view n : kQuietNames) events.push_back(n.data());
                const char* ev = d.quiet_ms > 0 && d.quiet_event < std::size(kQuietNames) ? kQuietNames[d.quiet_event].data() : "none";
                choice("quiet", "Its stats count only while not been", ev, events);
                if (d.quiet_ms > 0 && seen()) {
                    int ms = d.quiet_ms;
                    if (slider(r, ui, 1004, x, py, w, ms, 500, 60'000, tr("... for (ms)"), 1, 600'000) && ms != d.quiet_ms) set("quiet", std::format("{} {}", ev, ms));
                }
                if (d.quiet_ms > 0) py += 26;
            } else if (sec == std::string_view(kIkUse)) {
                for (std::size_t u = 0; u < d.use_stats.size(); ++u) {  // use_stat1 … 3: a stat the use gives for its time
                    const ItemDef::More& m = d.use_stats[u];
                    const std::string key = std::format("use_stat{}", u + 1);
                    if (m.key == StatKey::Count) continue;
                    if (seen()) {
                        int v = m.value / 100;
                        const int before = v;
                        if (slider(r, ui, 1310 + int(u), x, py, w - 30, v, 0, 500, std::format("{}: {}{}", tr("Use"), kStatKeyNames[int(m.key)], m.pct ? " %" : ""), -100'000, 100'000) && v != before)
                            set(key, std::format("{}{} {}{}", m.pct ? "pct_" : "", kStatKeyNames[int(m.key)], v < 0 ? "=" : "", v));
                        if (button(r, ui, x + w - 24, py, 22, 22, "x")) set(key, "none");
                    }
                    py += 26;
                }
                const auto free_slot = std::ranges::find_if(d.use_stats, [](const ItemDef::More& m) { return m.key == StatKey::Count; });
                if (free_slot != d.use_stats.end() && seen(30) && button(r, ui, x, py, half - 4, 24, tr("Use: add a stat"))) {
                    std::vector<makers::Pick> items;
                    for (int k = 0; k < int(StatKey::Count); ++k) {
                        items.push_back({std::string(kStatKeyNames[k]), std::string(kStatKeyNames[k]), ""});
                        items.push_back({std::format("{} %", kStatKeyNames[k]), std::format("pct_{}", kStatKeyNames[k]), tr("A percentage of that stat")});
                    }
                    const std::string key = std::format("use_stat{}", free_slot - d.use_stats.begin() + 1);
                    picker_.open(win, tr("Use: add a stat"), std::move(items), [this, key](const std::string& v) { set(key, v + " 10"); });
                }
                py += 30;
            } else if (sec == std::string_view(kIkStacks)) {
                // [U-739] how what it puts on units stacks (its use, its low-health shield, its auras, its cuts); Usual: the tables
                choice("same_source", "Its effects: same source again", kStackNames[std::size_t(d.stack.same)], {std::begin(kStackNames), std::end(kStackNames)});
                choice("other_source", "Its effects: other sources", kStackNames[std::size_t(d.stack.other)], {std::begin(kStackNames), std::end(kStackNames)});
                constexpr const char* kBy[] = {"Usual", "Unit", "Item"};
                choice("source_is", "Its effects: one source is", kBy[std::min<std::size_t>(d.stack.by, 2)], {std::begin(kBy), std::end(kBy)});
                choice("values", "Its effects: added values", kCombineNames[std::size_t(d.stack.combine)], {std::begin(kCombineNames), std::end(kCombineNames)});
                number("max_stacks", "Its effects: most stacks (0 = the usual)", d.stack.max, 0, 20, 1003, 0, 255);
            }
        }
        py += 6;
        // ---- any other stat
        text(r, x, py, tr("Any other stat"), {255, 220, 150});
        py += 18;
        for (const ItemDef::More& m : d.more) {
            if (m.key == StatKey::Count) continue;
            const std::string k = std::string(m.pct ? "pct_" : "") + std::string(kStatKeyNames[int(m.key)]);
            if (seen()) {
                int v = m.value / 100;
                const int before = v;
                // [U-764] the post-mitigation % may be negative (less damage dealt / taken): "=-10" sets it (a bare -10 would subtract)
                const int lo = m.pct ? 0 : m.key == StatKey::PostMitigationPct ? -100 : m.key == StatKey::PostMitigationTakenPct ? -90 : 0;
                if (slider(r, ui, 1300 + int(m.key), x, py, w - 30, v, lo, 500, std::format("{}{}", kStatKeyNames[int(m.key)], m.pct ? " %" : ""), -100'000, 100'000) && v != before)
                    set(k, (v < 0 ? "=" : "") + std::to_string(v));
                if (button(r, ui, x + w - 24, py, 22, 22, "x")) set(k, "0");
            }
            py += 26;
        }
        if (seen(30) && button(r, ui, x, py, half - 4, 24, tr("Add a stat"))) {
            std::vector<makers::Pick> items;
            for (int k = 0; k < int(StatKey::Count); ++k) {
                items.push_back({std::string(kStatKeyNames[k]), std::string(kStatKeyNames[k]), ""});
                items.push_back({std::format("{} %", kStatKeyNames[k]), std::format("pct_{}", kStatKeyNames[k]), tr("A percentage of that stat")});
            }
            picker_.open(win, tr("Add a stat"), std::move(items), [this](const std::string& v) { set(v, "10"); });
        }
        py += 34;
        // ---- the icon
        text(r, x, py, tr("Icon (PNG), goes with the version"), {255, 220, 150});
        py += 18;
        if (seen(44)) {
            text_field(r, ui, 2, x, py + 12, w - 90, icon_path_, tr("Paste a file path, or drop a file on this window"), false, 1024);
            if (button(r, ui, x + w - 80, py + 12, 80, 28, tr("Load"))) take_icon();
        }
        py += 44;  // (the icon field)
        scroll_max_ = std::max(0.f, py + scroll_ - (y + h) + 14);  // [fin-ui]
        SDL_SetRenderClipRect(r, nullptr);
    }

    void frame() {
        SDL_Renderer* r = win.ren();
        Ui& ui = win.ui;
        tip_.clear();
        const bool modal = picker_.active() || naming_;
        const makers::ModalInput input(ui, modal);
        toolbar();
        const float list_w = std::min(380.f, win.w * 0.3f);
        list_panel(14, 44, list_w, win.h - 44 - 56);
        edit_panel(14 + list_w + 16, 48, win.w - list_w - 44, win.h - 48 - 56);
        makers::scroll_mark(r, 14 + list_w, 100, win.h - 156, list_scroll_, list_max_);
        makers::scroll_mark(r, win.w - 8, 48, win.h - 104, scroll_, scroll_max_);
        fill_rect(r, 0, win.h - 50, win.w, 50, {16, 17, 24, 255});
        text(r, 14, win.h - 42, fit_text(tip_, win.w - 28), {230, 230, 200});
        text(r, 14, win.h - 24, fit_text(status_.empty() ? tr("The official game never changes: items live in a game version. Players who join that version get them.") : status_, win.w - 28), {170, 240, 180});
        if (naming_) {
            input.restore(ui);
            const float dw = 560, dx = (win.w - dw) / 2, dy = win.h / 2 - 90;
            fill_rect(r, 0, 0, win.w, win.h, {0, 0, 0, 170});
            fill_rect(r, dx, dy, dw, 170, {30, 32, 44, 255});
            rect(r, dx, dy, dw, 170, {255, 190, 110, 255});
            text(r, dx + 16, dy + 12, new_item_ ? tr("Name of the new item") : tr("Name of the new game version"), {255, 220, 150}, 2);
            text_field(r, ui, 98, dx + 16, dy + 62, dw - 32, naming_text_, tr("Name"));
            if (button(r, ui, dx + 16, dy + 110, 200, 36, tr("OK")) || ui.enter) {
                naming_ = false;
                ui.focus = -1;
                if (new_item_) {
                    std::string nm = naming_text_;
                    std::erase_if(nm, [](char c) { return std::string_view(".#=/\\").contains(c); });
                    if (doc_.name.empty()) {
                        pending_item_ = nm;
                        naming_ = true, new_item_ = false;
                        naming_text_ = "my-items";
                        ui.focus = 98;
                    } else if (!nm.empty()) {
                        item_ = nm;
                        set("cost", "500");
                    }
                } else {
                    doc_.start(makers::version_folder_name(naming_text_));
                    dirty_ = true;
                    if (!pending_item_.empty()) {
                        item_ = pending_item_;
                        pending_item_.clear();
                        set("cost", "500");
                    }
                    rebuild();
                }
            }
            if (button(r, ui, dx + 226, dy + 110, 140, 36, tr("Close")) || win.escape) {
                naming_ = false, ui.focus = -1;
                doc_.pending = {};
                pending_item_.clear();
            }
        } else if (picker_.active()) {
            input.restore(ui);
            picker_.draw(win);
        }
    }
    std::string pending_item_;
};

}  // namespace

namespace em::makers {

int item_main(int, char**) {
    tool::go_to_game_folder();
    loc::load(tool::language_of_game());
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::println(stderr, "SDL_Init: {}", SDL_GetError());
        return 1;
    }
    {
        auto maker = std::make_unique<ItemMaker>();
        if (!maker->init()) {
            SDL_Quit();
            return 1;
        }
        maker->run();
    }
    SDL_Quit();
    return 0;
}

tool::ToolExit item_embedded(SDL_Window* win, SDL_Renderer* ren) {
    auto maker = std::make_unique<ItemMaker>();
    maker->win.attach(win, ren);
    if (!maker->init()) return {};
    maker->run();
    return maker->win.exit;
}

}  // namespace em::makers
