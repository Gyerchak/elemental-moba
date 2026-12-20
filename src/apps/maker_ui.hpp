#pragma once
// [U-535] What the item maker and the loadout maker share: a list to choose from, and the game version they write into.
//   versions/<name>/version.txt keeps every other line as it was; a maker owns the lines that start with its prefix.
#include <SDL3/SDL.h>

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <sstream>
#include <format>
#include <string>
#include <utility>
#include <vector>

#include "client/draw.hpp"
#include "client/locale.hpp"
#include "client/tool_shell.hpp"
#include "game/versions.hpp"

namespace em::makers {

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

inline void scroll_mark(SDL_Renderer* r, float x, float y, float h, float scroll, float max_scroll) {
    if (max_scroll <= 0 || h <= 0) return;
    const float thumb = std::min(h, std::max(16.f, h * h / (h + max_scroll)));
    gfx::fill_rect(r, x, y, 4, h, {52, 65, 78});
    gfx::fill_rect(r, x, y + (h - thumb) * std::clamp(scroll / max_scroll, 0.f, 1.f), 4, thumb, {110, 203, 195});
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
        fill_rect(r, 0, 0, win.w, win.h, {4, 9, 17, 200});
        fill_rect(r, x, y, pw, ph, {22, 32, 45});
        rect(r, x, y, pw, ph, {72, 111, 130});
        fill_rect(r, x, y, pw, 3, {103, 207, 194});
        text_fit(r, x + 18, y + 16, title_, pw - 150, {255, 220, 150}, 1.7f);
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
        original = lines;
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
        if (!ec) original = lines;
        return !ec;
    }
};

// [U-775] A version switch is destructive only while there are unsaved edits.
inline bool confirm_switch(tool::Window& win, Picker& picker, bool dirty, std::function<void()> next) {
    if (!dirty) return true;
    picker.open(win, tr("Discard unsaved changes?"), {{tr("Keep editing"), "", ""}, {tr("Discard changes"), "discard", ""}},
                [next = std::move(next)](const std::string& v) { if (!v.empty()) next(); });
    return false;
}

// [U-718] Titles that open and close the block of rows under them (the item maker, the map maker); EM_MAKER_OPEN opens every one.
class Fold {
public:
    // The bar at py (drawn when it is between y0 and y1); py moves below it. True when the block is open. `changed` = how many rows of it are set.
    bool bar(tool::Window& win, const std::string& id, const std::string& title, float x, float& py, float w, float y0, float y1, int changed = 0) {
        using namespace gfx;
        static const bool all_open = SDL_getenv("EM_MAKER_OPEN") != nullptr;
        const auto it = open_.try_emplace(id, all_open).first;
        if (py > y0 - 34 && py < y1) {
            SDL_Renderer* r = win.ren();
            Ui& ui = win.ui;
            const bool hv = hover(ui, x - 4, py, w + 8, 28);
            fill_rect(r, x - 4, py, w + 8, 28, hv ? Rgba{62, 62, 86, 255} : Rgba{32, 34, 46, 255});
            rect(r, x - 4, py, w + 8, 28, changed ? Rgba{255, 190, 110, 255} : Rgba{84, 88, 108, 255});
            const std::string note = changed ? loc::trf("{} set", changed) : std::string();
            const float nw = note.empty() ? 0.f : text_w(note) + 12;
            text(r, x + 4, py + 7, fit_text(std::string(it->second ? "▾ " : "▸ ") + title, w - 16 - nw, 1.5f), {255, 220, 150}, 1.5f);
            if (!note.empty()) text(r, x + w - nw, py + 10, note, {255, 190, 110});
            if (hv && ui.clicked) ui.clicked = false, it->second = !it->second;
        }
        py += 34;
        return it->second;
    }
    void set_all(bool on) {
        for (auto& [id, o] : open_) o = on;
    }

private:
    std::map<std::string, bool> open_;
};

[[nodiscard]] inline std::string version_folder_name(std::string s) {
    for (char& c : s)
        if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_')) c = '-';
    return s.empty() ? std::string("my-version") : s;
}

}  // namespace em::makers
