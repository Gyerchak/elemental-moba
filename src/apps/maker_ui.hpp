#pragma once
// [U-535] What the item maker and the loadout maker share: a list to choose from, and the game version they write into.
//   versions/<name>/version.txt keeps every other line as it was; a maker owns the lines that start with its prefix.
#include <SDL3/SDL.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <functional>
#include <future>
#include <memory>
#include <map>
#include <sstream>
#include <format>
#include <string>
#include <utility>
#include <vector>

#include "apps/set_dialog.hpp"
#include "client/custom_champions.hpp"
#include "client/draw.hpp"
#include "client/presentation.hpp"
#include "client/settings.hpp"
#include "client/locale.hpp"
#include "client/tool_shell.hpp"
#include "game/versions.hpp"
#include "game/match/map_file.hpp"

namespace em::makers {

// [U-775] Embedded tools inherit this roster from the game. Standalone
// tools also need the enabled files and default lobby packs in their lists.
inline void load_standalone_content() {
    Settings settings;
    settings.load();
    load_custom_maps();  // [U-775] versions may contain when.map conditions
    (void)apply_version(settings.version);
    load_custom_champions(settings.custom_champions);
}

// [U-778] SDL can call back after the document or editor is gone.
// Each request owns its result, including cancellation (an empty path).
class FileChoice {
    std::future<std::string> result_;
    std::string target_;
    static void SDLCALL finish(void* data, const char* const* list, int) {
        std::unique_ptr<std::promise<std::string>> reply(static_cast<std::promise<std::string>*>(data));
        reply->set_value(list && *list ? *list : "");
    }

public:
    void open(SDL_Window* window, const std::string& target, const SDL_DialogFileFilter* filter) {
        auto reply = std::make_unique<std::promise<std::string>>();
        target_ = target;
        result_ = reply->get_future();
        SDL_ShowOpenFileDialog(finish, reply.release(), window, filter, 1, nullptr, false);
    }
    explicit operator bool() const { return result_.valid(); }
    void poll(auto receive) {
        if (!result_.valid() || result_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
        const auto path = result_.get();
        if (!path.empty()) receive(target_, path);
    }
};

struct Pick { std::string label, value, note; };

// [U-775] Modal input must not scroll the page behind the dialog, or use
// the click which opened the dialog to choose one of its rows.
struct ModalInput {
    bool click, right, enter, down;
    float wheel;
    ModalInput(gfx::Ui& ui, bool active)
        : click(active && ui.clicked), right(active && ui.rclicked), enter(active && ui.enter), down(active && ui.down), wheel(active ? ui.wheel : 0) {
        if (active) {
            ui.clicked = ui.rclicked = ui.enter = ui.down = false;
            ui.wheel = 0;
        }
    }
    void restore(gfx::Ui& ui) const {
        ui.clicked = click, ui.rclicked = right, ui.enter = enter, ui.down = down, ui.wheel = wheel;
        ui.targets.clear();
    }
};

using chrome::scroll_mark;

// [U-777] The makers keep the same bar height in a standalone window and
// inside the game. Reserve the right end for language and return controls.
inline float editor_header(tool::Window& win, std::string_view title) {
    auto* r = win.ren();
    const float end = std::min(win.bar_end() * .28f, std::max(176.f, gfx::text_w(title, 2) + 60));
    gfx::fill_rect(r, 0, 0, win.w, 42, chrome::indigo);
    chrome::rule(r, 12, 41, win.w - 24);
    const bool mark = end > 155;
    if (mark) {
        // A brass pen nib and the short stroke it leaves on the page.
        const auto pen = chrome::brass;
        gfx::line(r, 13, 30, 17, 18, pen);
        gfx::line(r, 17, 18, 30, 12, pen);
        gfx::line(r, 30, 12, 34, 16, pen);
        gfx::line(r, 34, 16, 28, 26, pen);
        gfx::line(r, 28, 26, 13, 30, pen);
        gfx::line(r, 13, 30, 23, 22, pen);
        gfx::line(r, 25, 15, 31, 21, pen);
        gfx::fill_circle(r, 23, 22, 1.8f, pen, 12);
        gfx::line(r, 18, 32, 34, 32, chrome::jade);
    }
    const float start = mark ? 46 : 10;
    gfx::display_text(r, start, 8, title, end - start - 10, chrome::paper, 23);
    return end;
}

inline void editor_footer(tool::Window& win, std::string_view tip, std::string_view status, std::string_view context = {}, bool error = false) {
    auto* r = win.ren();
    const float y = win.h - 50;
    gfx::fill_rect(r, 0, y, win.w, 50, chrome::indigo);
    gfx::line(r, 0, y, win.w, y, chrome::line);
    const float reserved = context.empty() ? 0.f : std::min(win.w * .38f, gfx::text_w(context, 1.08f) + 20);
    const bool both = !tip.empty() && !status.empty();
    chrome::diamond(r, 16, y + (both ? 15 : 25), 3.5f, error ? chrome::vermilion : chrome::brass);
    const float room = win.w - 44 - reserved;
    gfx::text_fit(r, 28, y + (both ? 9 : 19), tip.empty() ? status : tip, room, error ? chrome::vermilion : chrome::paper, 1.18f);
    if (both) gfx::text_fit(r, 28, y + 29, status, room, chrome::soft, 1.06f);
    if (!context.empty()) gfx::text_fit(r, win.w - reserved, y + 20, context, reserved - 12, chrome::jade, 1.08f);
}

inline void dialog(tool::Window& win, float x, float y, float w, float h, std::string_view title) {
    auto* r = win.ren();
    gfx::fill_rect(r, 0, 0, win.w, win.h, {4, 10, 19, 192});
    chrome::sheet(r, x, y, w, h);
    gfx::display_text(r, x + 16, y + 11, title, w - 32, chrome::paper, 24);
}

class Picker {
public:
    void open(tool::Window& win, std::string title, std::vector<Pick> items, std::function<void(const std::string&)> done) {
        title_ = std::move(title), items_ = std::move(items), done_ = std::move(done);
        search_.clear(), scroll_ = 0;
        keys_.clear();
        for (const Pick& p : items_) keys_.push_back(loc::fold(p.label + " " + p.note + " " + p.value));
        win.ui.focus = 99;
    }
    [[nodiscard]] bool active() const { return done_ != nullptr; }
    void draw(tool::Window& win) {
        using namespace gfx;
        SDL_Renderer* r = win.ren();
        Ui& ui = win.ui;
        const float pw = std::min(880.f, win.w - 60), ph = std::min(win.h - 84, std::max(310.f, 162 + 36.f * float(items_.size())));
        const float x = (win.w - pw) / 2, y = (win.h - ph) / 2;
        dialog(win, x, y, pw, ph, title_);
        const std::string old = search_;
        text_field(r, ui, 99, x + 18, y + 60, pw - 150, search_, tr("Search"));
        if (button(r, ui, x + pw - 116, y + 58, 98, 30, tr("Close")) || win.escape) {
            done_ = {};
            ui.focus = -1;
            return;
        }
        if (old != search_) scroll_ = 0;
        std::istringstream query(loc::fold(search_));
        std::vector<std::string> terms;
        for (std::string word; query >> word;) terms.push_back(word);
        std::vector<std::size_t> matches;
        for (std::size_t i = 0; i < items_.size(); ++i)
            if (std::ranges::all_of(terms, [&](const auto& t) { return keys_[i].contains(t); })) matches.push_back(i);
        const float top = y + 102, bottom = y + ph - 54;
        constexpr float step = 36;
        const float limit = std::max(0.f, step * float(matches.size()) - (bottom - top));
        scroll_ = std::clamp(scroll_ - ui.wheel * step * 2, 0.f, limit);
        scroll_mark(r, x + pw - 11, top, bottom - top, scroll_, limit);
        text(r, x + 18, bottom + 12, std::format("{} / {}", matches.size(), items_.size()), {114, 215, 200});
        if (matches.empty()) {
            text(r, x + 18, top + 8, tr("No matches"), {214, 218, 227});
            return;
        }
        const SDL_Rect clip{int(x), int(top), int(pw), int(bottom - top)};
        SDL_SetRenderClipRect(r, &clip);
        const bool inside = hover(ui, x + 18, top, pw - 36, bottom - top);
        std::size_t current = std::min(matches.size() - 1, std::size_t((scroll_ + (inside ? ui.my - top : 0)) / step));
        bool chosen = ui.enter;
        for (std::size_t i = std::size_t(scroll_ / step); i < matches.size(); ++i) {
            const float ry = top - scroll_ + step * float(i);
            if (ry >= bottom) break;
            const Pick& p = items_[matches[i]];
            const float label = p.note.empty() ? pw - 64 : pw * 0.39f;
            if (button(r, ui, x + 18, ry, pw - 36, step - 3, "", current == i) && inside) current = i, chosen = true;
            text_fit(r, x + 30, ry + 11, p.label, label, {242, 245, 248}, 1.18f);
            if (!p.note.empty()) text_fit(r, x + label + 44, ry + 12, p.note, pw - label - 74, {184, 203, 218});
        }
        SDL_SetRenderClipRect(r, nullptr);
        const Pick& p = items_[matches[current]];
        const auto lines = wrap_lines(p.note.empty() ? p.label : p.note, pw - 156);
        for (std::size_t i = 0; i < std::min<std::size_t>(2, lines.size()); ++i)
            text(r, x + 126, bottom + 10 + 16 * float(i), lines[i], {205, 221, 231});
        if (chosen) {
            auto done = std::exchange(done_, {});
            ui.focus = -1;
            const std::string value = p.value;
            done(value);
        }
    }

private:
    std::string title_, search_;
    std::vector<Pick> items_;
    std::vector<std::string> keys_;
    std::function<void(const std::string&)> done_;
    float scroll_ = 0;
};

// The lines of one version file that belong to a maker, in order; every other line stays untouched.
struct VersionDoc {
    struct Line {
        std::string key, value;
        bool operator==(const Line&) const = default;
    };
    std::string name;          // "" = none chosen yet
    std::string prefix;        // "item." or "setup."
    std::vector<std::string> others;
    std::vector<Line> lines, original;
    Line pending;  // [U-775] first edit made before choosing a version
    bool read_error = false, in_patch = false;
    std::string invalid;
    std::vector<std::vector<Line>> undo, redo;
    std::vector<Line> previous;
    int last_drag = -1;

    // [U-775] Commit all changes made by one interaction together, even
    // when a recipe changes several keys or a slider moves for many frames.
    void finish_edit(int drag) {
        if (previous != lines) {
            if (drag < 0 || drag != last_drag) {
                undo.push_back(std::move(previous));
                if (undo.size() > 32) undo.erase(undo.begin());
            }
            previous = lines;
            redo.clear();
            last_drag = drag;
        } else if (drag < 0) last_drag = -1;
    }
    void history(bool forward) {
        auto& from = forward ? redo : undo;
        auto& to = forward ? undo : redo;
        if (from.empty()) return;
        to.push_back(std::move(lines));
        lines = std::move(from.back());
        from.pop_back();
        previous = lines;
        last_drag = -1;
    }

    [[nodiscard]] std::filesystem::path file() const { return std::filesystem::path("versions") / name / "version.txt"; }
    void load(const std::string& version) {
        name = version;
        others.clear(), lines.clear();
        std::ifstream in(file());
        in_patch = false;
        for (std::string l; std::getline(in, l);) {
            std::string t = l;
            if (const auto h = t.find('#'); h != std::string::npos) t.resize(h);
            const auto eq = t.find('=');
            const auto cut = [](std::string s) {
                while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.pop_back();
                std::size_t i = 0;
                while (i < s.size() && (s[i] == ' ' || s[i] == '\t')) ++i;
                return s.substr(i);
            };
            // [U-775] Conditional patch overrides stay in their own block.
            const std::string header = cut(t);
            if (header == "[version]") in_patch = false;
            else if (header.starts_with("[patch") && header.ends_with(']')) in_patch = true;
            if (!in_patch && eq != std::string::npos && cut(t.substr(0, eq)).starts_with(prefix)) lines.push_back({cut(t.substr(0, eq)), cut(t.substr(eq + 1))});
            else others.push_back(l);
        }
        original = previous = lines;
        last_drag = -1;
        undo.clear(), redo.clear();
        read_error = !in.eof();
    }
    void start(const std::string& version) {
        load(version);
        if (!std::filesystem::exists(file())) others = {std::string("base = ") + kOfficialVersion}, read_error = false;
        if (!pending.key.empty()) set(pending.key, pending.value);
        pending = {};
    }
    void set(const std::string& key, const std::string& value) {
        for (auto it = lines.rbegin(); it != lines.rend(); ++it)
            if (it->key == key) {
                it->value = value;
                return;
            }
        lines.push_back({key, value});
    }
    [[nodiscard]] bool save(std::string* error) {
        if (!invalid.empty()) {
            if (error) *error = invalid;
            return false;
        }
        std::error_code ec;
        // A map or another maker may have saved unrelated lines while we were editing.
        if (std::filesystem::exists(file(), ec)) {
            VersionDoc latest;
            latest.prefix = prefix;
            latest.load(name);
            if (latest.read_error || latest.lines != original) {
                if (error) *error = trf("Could not merge external changes. Reopen {} before saving.", file().string());
                return false;
            }
            others = std::move(latest.others);
            in_patch = latest.in_patch;
        }
        if (read_error || ec || name.empty() || name == kOfficialVersion) {
            if (error) *error = trf("could not write {}", file().string());
            return false;
        }
        std::filesystem::create_directories(file().parent_path(), ec);
        const std::string tmp = file().string() + ".tmp";
        {
            std::ofstream out(tmp, std::ios::binary);
            bool has_description = false;
            for (const std::string& l : others) {
                out << l << '\n';
                has_description |= l.starts_with("description");
            }
            if (in_patch) out << "[version]\n";
            if (!has_description) out << "description = Made with the makers\n";
            for (const Line& l : lines) out << l.key << " = " << l.value << '\n';
            out.close();
            if (!out) {
                if (error) *error = loc::trf("could not write {}", file().string());
                return false;
            }
        }
        std::filesystem::rename(tmp, file(), ec);
        if (ec && error) *error = ec.message();
        if (!ec) {
            // Compare against the same normalized syntax when saving again.
            VersionDoc saved;
            saved.prefix = prefix;
            saved.load(name);
            original = saved.read_error ? lines : std::move(saved.lines);
        }
        return !ec;
    }
};

// [U-775] Use the space before the embedded Back button. Keep the title,
// version selector, history and save actions aligned across all makers.
enum class Action { None, Version, New, Save, Use, History };

inline Action version_bar(tool::Window& win, const std::string& title, VersionDoc& doc, SetDialog& sets, bool dirty, std::string& tip, bool create = false, bool modal = false) {
    using namespace gfx;
    SDL_Renderer* r = win.ren();
    Ui& ui = win.ui;
    float x = editor_header(win, title);
    const float k = std::clamp((win.bar_end() - x - 28) / (create ? 1020 : 900), 0.25f, 1.f);
    auto action = [&](float w, const std::string& label, bool active = false, bool enabled = true) {
        const float left = x;
        x += w * k + 4;
        return button(r, ui, left, 7, w * k, 29, label, active, enabled);
    };
    Action result = Action::None;
    if (action(310, doc.name.empty() ? tr("Choose a game version") : trf("Game version: {}", doc.name), doc.name.empty())) result = Action::Version;
    if (create && action(120, tr("New item"))) result = Action::New;
    using Shortcut = tool::Window::Shortcut;
    const auto key = modal || ui.clicked ? Shortcut::None : win.shortcut;
    if (action(86, tr("Undo"), false, !doc.undo.empty()) || (key == Shortcut::Undo && !doc.undo.empty()))
        doc.history(false), result = Action::History;
    if (action(86, tr("Redo"), false, !doc.redo.empty()) || (key == Shortcut::Redo && !doc.redo.empty()))
        doc.history(true), result = Action::History;
    if (action(108, dirty ? tr("Save *") : tr("Save"), dirty) || (key == Shortcut::Save && dirty)) result = Action::Save;
    if (!doc.name.empty() && hover(ui, x, 7, 180 * k, 29)) tip = tr("Practice and hosting then run this version; players who join get it");
    if (action(180, tr("Use version"), false, !doc.name.empty())) result = Action::Use;
    if (action(130, tr("Create set"))) {
        const auto kind = doc.prefix == "item." ? creator::Kind::Item : doc.prefix == "unit." ? creator::Kind::Unit : creator::Kind::Loadout;
        sets.open(win,kind,doc.name);
    }
    if (button(r, ui, win.w - 120, 8, 110, 28, std::format("{}: {}", tr("Language"), loc::current()))) loc::load(tool::next_language(loc::current()));
    return result;
}

inline void list_background(tool::Window& win, float top, float width) {
    gfx::fill_rect(win.ren(), 0, top, width + 23, win.h - top - 50, chrome::indigo);
    gfx::fill_rect(win.ren(), width + 22, top, 1, win.h - top - 50, chrome::line);
}

// [U-775] A version switch is destructive only while there are unsaved edits.
inline bool confirm_switch(tool::Window& win, Picker& picker, bool dirty, std::function<void()> next) {
    if (!dirty) return true;
    picker.open(win, tr("Discard unsaved changes?"), {{tr("Keep editing"), "", ""}, {tr("Discard changes"), "discard", ""}},
                [next = std::move(next)](const std::string& v) { if (!v.empty()) next(); });
    return false;
}

// [U-718] Titles that open and close the block of rows under them (the item maker, the map maker); EM_MAKER_OPEN opens every one.
// Consistent disclosure controls in the item, rules and champion editors.
inline void section_header(tool::Window& win, float x, float y, float w, float top, float bottom,
                           const std::string& title, const std::string& note, bool& expanded) {
    using namespace gfx;
    SDL_Renderer* r = win.ren();
    auto& ui = win.ui;
    const bool inside = ui.my >= top && ui.my < bottom;
    const bool hot = inside && hover(ui, x, y, w, 28);
    if (inside && control(r, ui, x, y, w, 28)) expanded = !expanded;
    fill_rect(r, x, y, w, 28, hot ? chrome::raised : expanded ? chrome::selected : chrome::panel);
    fill_rect(r, x, y+27, w, 1, chrome::line);
    const auto accent = !note.empty() ? chrome::brass : expanded ? chrome::jade : chrome::soft;
    if (expanded || !note.empty()) fill_rect(r, x, y, 3, 27, accent);
    const float dx = x+17, dy = y+14;
    if (expanded) {
        line(r, dx-5, dy-2, dx, dy+3, accent);
        line(r, dx, dy+3, dx+5, dy-2, accent);
    } else {
        line(r, dx-2, dy-5, dx+3, dy, accent);
        line(r, dx+3, dy, dx-2, dy+5, accent);
    }
    const float badge = note.empty() ? 0.f : std::min(w*.4f, text_w(note)+20);
    text_fit(r, x+32, y+8, title, w-44-badge, expanded ? chrome::jade : chrome::paper, 1.36f);
    if (badge > 0) text_fit(r, x+w-badge, y+10, note, badge-8, accent);
}

class Fold {
public:
    // The bar at py (drawn when it is between y0 and y1); py moves below it. True when the block is open. `changed` = how many rows of it are set.
    bool bar(tool::Window& win, const std::string& id, const std::string& title, float x, float& py, float w, float y0, float y1, int changed = 0) {
        using namespace gfx;
        static const bool all_open = SDL_getenv("EM_MAKER_OPEN") != nullptr;
        const auto it = open_.try_emplace(id, all_open).first;
        if (py > y0 - 34 && py < y1) {
            const std::string note = changed ? loc::trf("{} set", changed) : std::string();
            section_header(win, x-4, py, w+8, y0, y1, title, note, it->second);
        }
        py += 34;
        return it->second;
    }
    void expand(const std::string& id) { open_[id] = true; }
    void set_all(bool on) {
        for (auto& [id, o] : open_) o = on;
    }

private:
    std::map<std::string, bool> open_;
};

[[nodiscard]] inline std::string version_folder_name(std::string s) {
    for (char& c : s)
        if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_')) c = '-';
    return s.empty() || s == kOfficialVersion ? std::string("my-version") : s;
}

}  // namespace em::makers
