// Standalone, isolated test. Pass - to read the profile rows from stdin.
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <array>
#include <cassert>
#include <iostream>
#include <sstream>
#include <string_view>
#include <string>
#include "game/match/maps.hpp"
#include "game/world.hpp"

using namespace em;

int main(int argc, char** argv) {
    std::istringstream sample(R"(rule.minion.move_speed=350
rule.minion.melee_rate_milli=1250
rule.minion.melee_contact_bp=4913
rule.minion.ranged_rate_milli=667
rule.minion.ranged_contact_bp=3133
rule.minion.ranged_acquire=700
rule.minion.siege_rate_milli=1000
rule.minion.siege_contact_bp=3000
rule.minion.super_rate_milli=850
rule.minion.super_contact_bp=3472
rule.minion.super_acquire=600
)");
    assert(argc == 1 || (argc == 2 && std::string_view(argv[1]) == "-"));
    std::istream& source = argc == 1 ? sample : std::cin;
    MapRules patch;
    int count = 0;
    for (std::string line; std::getline(source, line);) {
        const auto sep = line.find('=');
        assert(sep != std::string::npos && set_map_rule(patch, line.substr(0, sep), line.substr(sep + 1)));
        ++count;
    }
    assert(count == 11);
    assert(set_map_rule(patch, "rule.minion.first_siege", "1"));
    assert(set_map_rule(patch, "rule.minion.siege_every", "1"));

    World w;
    const auto first = w.units.size();
    w.spawn_wave();
    assert(w.units.size() > first);
    for (auto i = first; i < w.units.size(); ++i) {
        const auto& m = w.units[i];
        if (m.kind != UnitKind::Minion) continue;
        assert(!m.wave_rate_milli && !m.wave_contact_bp && !m.wave_acquire);
        assert(m.stats.move_speed.base == 32'500);
        assert(w.attack_windup_ms(m) == w.attack_period_ms(m) * 30 / 100);
    }
    set_version_rule_values(patch.values, {});
    const auto changed = w.units.size();
    w.spawn_wave();
    for (auto& u : w.units) if (u.kind == UnitKind::Inhibitor) u.alive = false;
    w.spawn_wave();
    constexpr int period[] = {800, 1499, 1000, 1176};
    constexpr int contact[] = {393, 470, 300, 408};
    constexpr int acquire[] = {0, 700, 0, 600};
    std::array<bool, 4> found{};
    for (auto i = changed; i < w.units.size(); ++i) {
        const auto& m = w.units[i];
        if (m.kind != UnitKind::Minion) continue;
        const auto r = std::size_t(m.mtype);
        found.at(r) = true;
        assert(m.stats.move_speed.base == 35'000 && m.wave_acquire == acquire[r]);
        assert(w.attack_period_ms(m) == period[r] && w.attack_windup_ms(m) == contact[r]);
    }
    for (bool seen : found) assert(seen);
    Unit other;
    other.kind = UnitKind::Minion;
    other.as100 = 125;
    assert(w.attack_period_ms(other) == 800 && w.attack_windup_ms(other) == 240);
    set_version_rule_values({}, {});
}
