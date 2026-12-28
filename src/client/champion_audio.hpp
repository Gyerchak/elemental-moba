#pragma once
#include <cstddef>
#include <initializer_list>
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>

namespace em::champion_audio {

using View = std::string_view;

constexpr bool safe_path(View path) {
    if (!(path.starts_with("sounds/") || path.starts_with("library/audio/")) ||
        !(path.ends_with(".wav") || path.ends_with(".ogg")) || path.size() > 1024) return false;
    for (unsigned char c : path)
        if (c < 32 || c == ':' || c == '\\' || c == 127) return false;
    while (!path.empty()) {
        auto n = path.find('/');
        const auto part = path.substr(0, n);
        if (part.empty() || part.front() == '.' || part.back() == '.' || part.back() == ' ') return false;
        if (n == path.npos) break;
        path.remove_prefix(n + 1);
    }
    return true;
}

struct Row {
    View champion, skin, event, channel, path;
    constexpr explicit operator bool() const { return !path.empty(); }
};
constexpr Row parse(View line) {
    if (line.ends_with('\r')) line.remove_suffix(1);
    if (line.empty() || line.front() == '#') return {};
    Row row;
    for (auto* field : {&row.champion, &row.skin, &row.event, &row.channel}) {
        const auto tab = line.find('\t');
        if (tab == line.npos || tab == 0 || tab > 128) return {};
        *field = line.substr(0, tab);
        line.remove_prefix(tab + 1);
    }
    if ((row.channel != "voice" && row.channel != "sfx") || !safe_path(line)) return {};
    if (row.event == "choose") row.event = "lock";
    row.path = line;
    return row;
}

constexpr View fallback(View key) {
    if (key == "first_move" || key == "long_move") return "move";
    if (key.starts_with("first_encounter_")) return "first_encounter";
    if (key.starts_with("attack_")) return "attack";
    if (key.starts_with("kill_") || key == "first_blood") return "kill";
    if (key == "hit_tower") return "hit_stone";
    if (key == "hit_stone" || key == "hit_wood" || key == "hit_metal" || key == "hit_crit" || key == "hit_flesh") return "hit_auto";
    if (key.starts_with("cast_") && key.size() == 7 && key.back() >= '1' && key.back() <= '7')
        return key.substr(0, 6);
    return {};
}

// Within one pack try the most specific event first. For each key,
// the requested skin precedes the base recording.
constexpr bool lookup(View skin, View event, auto&& found) {
    for (auto key = event; !key.empty(); key = fallback(key)) {
        if (!skin.empty() && found(skin, key)) return true;
        if (found({}, key)) return true;
    }
    return false;
}

struct Rotation {
    std::size_t cursor = 0;
    constexpr std::size_t next(std::size_t count) {
        cursor %= count;
        return cursor++;
    }
};

// A multicast stage and its secondary effects share a short suppression window.
// A different numbered stage always starts a new cue.
struct Gate {
    std::int64_t last = -100'000;
    int stage = 0;
    bool handled = false;
    constexpr bool accept(std::int64_t now, int part, int ms) {
        if (now >= last && now - last < ms && (!part || !stage || stage == part)) return false;
        last = now;
        stage = part;
        return true;
    }
};

// The local HUD can confirm a T/Y cast without a projectile. Ignore the
// initial state, unlearned slots, expired recast windows and mid-cooldown joins.
struct ReadyEdge {
    bool ready = false;
    constexpr bool observe(bool active, int remaining, int total, int recast) {
        const bool start = ready && active && !recast && remaining > 0 && total > 0 &&
                           remaining <= total && total - remaining <= 250;
        ready = active && !remaining && !recast;
        return start;
    }
};

struct Match {
    std::int64_t snapshot = -1;
    int kills = -1, assists = -1, walk = -1;
    std::size_t announced = 0;
    std::int64_t pending_kill = -1;
    ReadyEdge extra_slots[2];
    bool moved = false, low = false, form = false;
    std::int64_t walk_start = -1, last_step = -1;
    std::unordered_set<std::uint32_t> encounters;
    std::unordered_map<std::uint32_t, std::int64_t> instant;
    std::unordered_map<std::uint32_t, std::uint16_t> extras;
    std::unordered_map<std::uint64_t, Gate> gates;
};

static_assert(parse("ember\t-\tchoose\tvoice\tlibrary/audio/Ember/Line 01.ogg\r").event == "lock");
static_assert(!parse("ember\t-\tattack\tmusic\tsounds/example.ogg"));
static_assert(!safe_path("sounds/../../example.wav") && !safe_path("library/audio/a\\b.ogg") &&
              !safe_path("/sounds/a.ogg") && !safe_path("sounds/a.ogg\tbad.wav"));
static_assert(fallback("first_encounter_ember") == "first_encounter" && fallback("first_encounter").empty());
static_assert(fallback("attack_ember") == "attack" && fallback("attack").empty());
static_assert(fallback("cast_q2") == "cast_q" && fallback("cast_q").empty() &&
              fallback("hit_q").empty() && fallback("hit_q2").empty() && fallback("hit_wood") == "hit_auto" && fallback("hit_tower") == "hit_stone");
static_assert([] {
    int attempts = 0;
    const bool hit = lookup("frost", "cast_q2", [&](View skin, View key) {
        ++attempts;
        return skin == "frost" && key == "cast_q";
    });
    Rotation a, b;
    return hit && attempts == 3 && a.next(2) == 0 && a.next(2) == 1 && b.next(2) == 0 && a.next(2) == 0;
}());
static_assert([] {
    ReadyEdge edge;
    Gate fx;
    return !edge.observe(true, 990, 1000, 0) && !edge.observe(true, 0, 1000, 0) &&
           fx.accept(10, 1, 250) && edge.observe(true, 960, 1000, 0) && !fx.accept(10, 0, 250) &&
           !edge.observe(true, 920, 1000, 0) && !edge.observe(true, 0, 1000, 1) &&
           !edge.observe(true, 1000, 1000, 0);
}());
static_assert([] {
    Gate g;
    return g.accept(1000, 1, 200) && !g.accept(1000, 1, 200) && !g.accept(1100, 0, 200) &&
           g.accept(1100, 2, 200) && g.accept(1300, 2, 200) && g.accept(0, 2, 200);
}());

} // namespace em::champion_audio
