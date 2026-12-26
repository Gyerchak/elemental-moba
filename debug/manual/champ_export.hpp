#pragma once
// [U-769] A champion as a file that needs no other champion (dump_content --flatten / --export): the text is read with no champion in the
// roster, and every setting that differs from the wanted champion gets its line, until both are the same.
#include <algorithm>
#include <format>
#include <iterator>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "game/champions/custom.hpp"

namespace champ_export {
using namespace em;

struct Line {
    std::string text;                 // as it is in the file
    std::string key, value;           // a setting ("" = a comment, an empty line or a place)
    std::string place;                // where written out lines go: "base", or a skill's slot
    std::vector<ChampLine> written;   // … and they
};

inline std::string trimmed(std::string_view s) {
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.remove_suffix(1);
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
    return std::string(s);
}
inline Line line_of(std::string text) {  // (the same reading as parse_text: " #" starts a comment)
    Line l{.text = std::move(text), .key = {}, .value = {}, .place = {}, .written = {}};
    const std::string body = l.text.substr(0, l.text.find(" #"));
    const auto eq = body.find('=');
    if (l.text.starts_with('#') || eq == std::string::npos) return l;
    l.key = trimmed(std::string_view(body).substr(0, eq)), l.value = trimmed(std::string_view(body).substr(eq + 1));
    return l;
}
inline void set_value(Line& l, const std::string& v) {  // (its comment stays)
    const auto note = l.text.find(" #");
    const std::string tail = note == std::string::npos ? std::string() : l.text.substr(note);
    l.text = l.text.substr(0, l.text.find('=') + 1) + " " + v + tail, l.value = v;
}
inline std::string text_of(const std::vector<Line>& lines, bool apart) {  // apart: an empty line before every skill that is written out
    std::string out, last;
    for (const Line& l : lines) {
        if (l.place.empty()) {
            out += l.text + "\n";
            continue;
        }
        for (const ChampLine& w : l.written) {
            const std::string slot = w.key.substr(0, w.key.find_last_of("._"));
            const std::string top = slot.substr(0, slot.find('.'));
            if (apart && top != last && w.key.find('.') != std::string::npos) out += "\n";
            last = top;
            out += std::format("{} = {}\n", w.key, w.value);
        }
    }
    return out;
}

// the slot a key belongs to ("w" of w.dmg and w_ultimate, "form.q", "combo1" …); "" = the champion itself
inline std::string slot_of(const std::string& key, const std::vector<std::string>& slots) {
    for (const std::string& s : slots)
        if (key == s || key.starts_with(s + ".") || (s.size() == 1 && key.starts_with(s + "_") && key != "e_per_level")) return s;
    return {};
}

// `lines` (with a "base" place) completed so that it reads as `want` with no champion in the roster; "" = done, else what is wrong
inline std::string complete(std::vector<Line>& lines, const ChampionDef& want) {
    std::vector<std::string> slots;
    for (const auto& [s, sk] : champion_skill_slots(want)) slots.push_back(s);
    const std::vector<ChampLine> wanted = champ_file_lines(want);
    std::map<std::string, std::size_t> order;
    for (std::size_t i = 0; i < wanted.size(); ++i) order[wanted[i].key] = i;
    const auto place_for = [&](const std::string& key) -> Line& {
        const std::string slot = slot_of(key, slots);
        if (!slot.empty()) {
            for (Line& l : lines)
                if (l.place == slot) return l;
            for (std::size_t i = 0; i < lines.size(); ++i)
                if (!lines[i].key.empty() && slot_of(lines[i].key, slots) == slot) {  // before the skill's first line in the file
                    return *lines.insert(lines.begin() + std::ptrdiff_t(i), Line{.text = {}, .key = {}, .value = {}, .place = slot, .written = {}});
                }
        }
        return *std::ranges::find(lines, std::string("base"), &Line::place);
    };
    std::string problem;
    for (int round = 0; round < 12; ++round) {
        static ChampionDef have;
        const std::string err = parse_champion_text(text_of(lines, false), have);
        if (err.starts_with("line ")) return err;  // (a rule about the whole champion may hold only when everything is written)
        std::map<std::string, std::string> now;
        for (auto& [k, v] : champ_file_lines(have)) now[k] = std::move(v);
        problem.clear();
        for (const auto& [k, v] : wanted) {
            const auto it = now.find(k);
            if (k == "name" || (it != now.end() && it->second == v)) continue;
            if (it == now.end() && k.size() > 7 && k.starts_with("autos") && k[6] == '.' && !k.ends_with(".hits")) {  // a new mode: a copy of the first one
                problem += std::format(" {} (no such mode yet);", k);
                continue;
            }
            if (v.contains(" #") || v.contains('\n')) return std::format("{}: the value cannot be written in a file: {}", k, v);
            problem += std::format(" {} is '{}', not '{}';", k, it == now.end() ? "-" : it->second, v);
            if (const auto own = std::ranges::find(lines.rbegin(), lines.rend(), k, &Line::key); own != lines.rend()) {
                set_value(*own, v);
                continue;
            }
            std::vector<ChampLine>& w = place_for(k).written;
            if (const auto at = std::ranges::find(w, k, &ChampLine::key); at != w.end()) at->value = v;
            else w.insert(std::ranges::find_if(w, [&](const ChampLine& x) { return order[x.key] > order[k]; }), ChampLine{k, v});
        }
        for (const auto& [k, v] : now)
            if (!order.contains(k)) problem += std::format(" {} = {} is too much;", k, v);
        if (problem.empty()) return err;
    }
    return "it does not become the same:" + problem;
}

// every field of a champion in full, for a skill named in a file: is it the same one without the built-in champions?
inline std::string skill_as_text(const std::string& name) {
    static ChampionDef d;
    if (!parse_champion_text(std::format("name = X\nmage = 1\nw = {}\n", name), d).empty()) return {};
    std::string out;
    for (const auto& [k, v] : skill_fields(d.w)) out += std::format("{} = {}\n", k, v);
    return out;
}

// a champion file (`want`: what it is now) without its base and without skills copied from champions. `empty_roster` takes the champions away
template <class F>
std::string flatten(const std::string& text, const ChampionDef& want, F&& empty_roster, std::string& out) {
    std::vector<Line> lines;
    for (std::size_t from = 0; from < text.size();) {
        const std::size_t end = std::min(text.find('\n', from), text.size());
        lines.push_back(line_of(text.substr(from, end - from)));
        from = end + 1;
    }
    std::vector<std::string> slots;
    for (const auto& [s, sk] : champion_skill_slots(want)) slots.push_back(s);
    std::map<std::string, std::string> before;  // the skills it names
    for (const Line& l : lines)
        if (std::ranges::find(slots, l.key) != slots.end() && !l.value.starts_with('@')) before[l.value] = skill_as_text(l.value);
    empty_roster();
    bool base = false;
    for (Line& l : lines) {
        const bool is_base = l.key == "base";
        if (!is_base && (std::ranges::find(slots, l.key) == slots.end() || l.value.starts_with('@') || before[l.value] == skill_as_text(l.value))) continue;
        base |= is_base;
        l = Line{.text = {}, .key = {}, .value = {}, .place = is_base ? "base" : l.key, .written = {}};
    }
    if (!base) {  // no base line: nothing came from one; what was copied has its own place
        const auto first = std::ranges::find_if(lines, [](const Line& l) { return !l.key.empty() || !l.place.empty(); });
        lines.insert(first, Line{.text = {}, .key = {}, .value = {}, .place = "base", .written = {}});
    }
    const std::string err = complete(lines, want);
    out = text_of(lines, false);
    return err;
}

// a champion of the roster as a whole file (the roster is empty now)
inline std::string export_text(const ChampionDef& c, const std::string& head, std::string& out) {
    std::vector<Line> lines = {line_of(head), line_of(std::format("name = {}", c.name)), Line{.text = {}, .key = {}, .value = {}, .place = "base", .written = {}}};
    const std::string err = complete(lines, c);
    out = text_of(lines, true);
    return err;
}
}  // namespace champ_export
