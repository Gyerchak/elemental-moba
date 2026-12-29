#pragma once
#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace em {
class NetClient;
struct Settings;
namespace rvc {
struct Slot {
    int id;
    std::string name;
};
struct Selection {
    // Only the explicit original setting allows direct microphone audio.
    static constexpr int original = -1, unassigned = -2, missing = -3, unavailable = -4, effect = -5;
    // Separate logical IDs isolate the optional five-voice bank from the
    // personal installation's 500 slots. The worker sees only physical IDs.
    static constexpr int starter_first=500, starter_count=5, last=starter_first+starter_count-1;
    int slot = original;
    int pitch = 0;
    unsigned revision = 0;
    int preset = 0;
    std::uint32_t seed = 0;
    [[nodiscard]] constexpr bool starter() const { return slot>=starter_first && slot<=last; }
    [[nodiscard]] constexpr int physical_slot() const { return starter() ? slot-starter_first : slot; }
    [[nodiscard]] constexpr bool native() const { return slot == effect; }
    [[nodiscard]] constexpr bool enabled() const { return slot != original; }
    bool operator==(const Selection&) const = default;
};
// Keep the same preset across installations, independent of roster order.
constexpr std::uint32_t character_seed(std::string_view key) {
    std::uint32_t hash=2166136261u;
    for (unsigned char c:key) hash=(hash^c)*16777619u;
    return hash;
}
constexpr bool valid_id(std::string_view s) {
    return !s.empty() && s.size() <= 72 && s.front() != '-' && std::ranges::all_of(s, [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
    });
}
constexpr bool valid_key(std::string_view s) {
    const auto slash = s.find('/');
    return slash != s.npos && valid_id(s.substr(0, slash)) && valid_id(s.substr(slash+1));
}
static_assert(!Selection{}.enabled());
static_assert(!Selection{499}.starter() && Selection{499}.physical_slot()==499);
static_assert(Selection{500}.starter() && Selection{500}.physical_slot()==0);
static_assert(Selection{504}.starter() && Selection{504}.physical_slot()==4 && !Selection{505}.starter());
static_assert(Selection{Selection::effect}.enabled() && Selection{Selection::effect}.native());
static_assert(Selection{Selection::missing}.enabled() && !Selection{Selection::missing}.native());
static_assert(valid_key("base/example_1") && !valid_key("../example") && !valid_key("base/a/b"));
[[nodiscard]] const std::vector<Slot>& slots();
void refresh_slots();
[[nodiscard]] bool installed();
[[nodiscard]] bool starters_ready();
[[nodiscard]] int assigned_slot(std::string_view key);
[[nodiscard]] std::string champion_key(const NetClient& net);
[[nodiscard]] Selection select(const Settings& settings, const NetClient& net);
} // namespace rvc
} // namespace em
