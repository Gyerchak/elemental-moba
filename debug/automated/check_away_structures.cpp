// Standalone C++23 test. Link against the rebuilt em_game and em_core.
#include "game/match/map_file.hpp"
#include "game/world.hpp"

#include <algorithm>
#include <memory>
#include <stdexcept>

namespace {
using namespace em;

void check(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

void check_match(const std::string& blob, bool custom) {
    set_custom_maps({blob});
    const int index = map_index("away_fixture");
    check(index >= 0, "registered map");
    const auto& map = map_at(index);
    check(doc_to_blob(doc_of(map)) == blob, "editor copy");
    MapDef detached = map;
    detached.cells = std::make_shared<const std::vector<std::uint32_t>>(*map.cells);
    check(doc_to_blob(doc_of(detached)) == blob, "copy without source blob");
    const auto world = std::make_unique<World>(MatchConfig{.map = std::uint8_t(index)});
    auto placed = [&](Team team, int lane, int tier, CellPt p) {
        return std::ranges::any_of(world->units, [&](const Unit& u) {
            const auto kind = tier == 5 ? UnitKind::Nexus : tier == 0 ? UnitKind::Inhibitor : UnitKind::Turret;
            return u.kind == kind && u.team == team && u.lane == lane && u.tier == tier &&
                   u.ux() == p.first * kCellUnits + 16 && u.uy() == p.second * kCellUnits + 16;
        });
    };
    const auto earth = Team::EarthNation;
    check(placed(Team::FireNation, 0, 1, {185, 140}), "home tower unchanged");
    check(placed(earth, 0, 1, custom ? CellPt{306, 134} : mirror({190, 371})), "physical lane zero");
    check(placed(earth, 1, 0, custom ? CellPt{450, 377} : mirror({70, 140})), "physical lane one");
    check(placed(earth, 1, 5, custom ? CellPt{467, 60} : mirror({46, 465})), "nexus");
    check(placed(earth, 1, 4, custom ? CellPt{438, 60} : mirror({60, 458})), "nexus turret");
    check(std::ranges::count_if(world->units, [&](const Unit& u) {
        return u.team == earth && u.kind == UnitKind::Turret && u.tier == 4;
    }) == (custom ? 1 : 2), "guard replacement");
    check(placed(earth, 0, 3, mirror({100, 371})) == !custom, "absent optional tower");
    check(world->grid.at(custom ? 475 : 473, custom ? 51 : 37).surface() == Surface::Water, "pond near core");
}
}  // namespace

int main() {
    using namespace em;
    MapDoc d;
    d.id = "away_fixture";
    d.pack = "map_away_fixture";
    d.cells.assign(kGridSize * kGridSize, Cell{}.raw());
    d.exact_terrain = false;
    d.lanes = {{{50, 140}, {461, 140}}, {{50, 371}, {461, 371}}};
    d.lane_structs = {{{185, 140}, {120, 140}, kNoCell, {70, 140}},
                      {{190, 371}, {125, 371}, {100, 371}, {75, 371}}};
    d.nexus_turrets = {{60, 458}, {53, 451}};
    const auto base = doc_to_blob(d);
    check(base.find("\naway_") == std::string::npos, "legacy export");
    check_match(base, false);
    const auto with = [&](const std::string& rows) {
        return std::string(base).insert(base.find('\n') + 1, rows);
    };
    MapDoc parsed;
    const std::string first = "away_structs 306 134 386 134 -1 -1 448 134\n";
    check(doc_from_blob(with("away_nexus 467 60\naway_nexus_turret 438 60\n" + first +
                             "away_structs 309 377 389 377 415 377 450 377\n"), parsed).empty(), "parse");
    check_match(doc_to_blob(parsed), true);
    check(doc_from_blob(with("away_nexus 467 60\n"), parsed).empty() &&
          parsed.away.lane(parsed.lane_structs, 0).t1 == mirror({190, 371}), "independent fallback");
    for (const auto* row : {"away_nexus 512 511\n", "away_nexus 1 2\naway_nexus 3 4\n", "away_nexus_turret 12\n",
                            "away_nexus 1 2 3\n", "away_nexus_turret -1 -1\n", "away_nexus 1+2\n"})
        check(!doc_from_blob(with(row), parsed).empty(), "malformed placement");
    for (const auto* row : {"away_structs 1 2 3 4 -1 5 6 7\n", "away_structs 1 2 3 4 5 6 7\n",
                            "away_structs 1 2 3 4 -1 -1 6 7 8\n"})
        check(!doc_from_blob(with(first + row), parsed).empty(), "malformed lane");
    check(!doc_from_blob(with(first), parsed).empty(), "partial lanes");
    check(!doc_from_blob(with(first + first + first), parsed).empty(), "excess lanes");
}
