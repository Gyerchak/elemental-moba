#pragma once
// [U-83..U-89] Default map generator. Layout explained in docs/map-layout.md.
#include <cstddef>

#include "core/grid.hpp"

namespace em {

// [U-06] + jungle monsters [U-82]; [U-691][U-695] the teams after the second (a mode with more than two teams: match.teams)
enum class Team : std::uint8_t { FireNation, EarthNation, Neutral, Team3, Team4, Team5, Team6, Team7, Team8 };
inline constexpr int kMaxTeams = 8;  // [U-691] Arena: up to 8 teams
// [U-695] a team as an index 0 … kMaxTeams − 1 (Fire 0, Earth 1, then Team3 …); −1 = neutral
[[nodiscard]] constexpr int team_index(Team t) {
    const int v = int(t);
    return v < int(Team::Neutral) ? v : v == int(Team::Neutral) ? -1 : v - 1;
}
[[nodiscard]] constexpr Team team_of_index(int i) { return i < 0 ? Team::Neutral : i < 2 ? Team(i) : Team(i + 1); }
// [U-695] a team's place in the per-team arrays (vision, reveals, kills): its index; neutral 0 (as the old "team & 1" gave)
[[nodiscard]] constexpr std::size_t team_slot(Team t) { return t == Team::Neutral ? 0 : std::size_t(team_index(t)); }

// Fire Nation half = y > x (bottom-left base), Earth Nation half = y < x.
[[nodiscard]] constexpr Team side_of(int x, int y) { return y > x ? Team::FireNation : Team::EarthNation; }

[[nodiscard]] Grid make_default_map();
[[nodiscard]] Grid make_twisted_grove();  // [U-421] the 3 v 3 two-lane map (map/twisted_grove.cpp)

}  // namespace em
