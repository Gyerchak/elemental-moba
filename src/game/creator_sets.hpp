#pragma once
#include "game/own_games.hpp"

namespace em::creator {
enum class Kind { Champion, Map, Item, Loadout, Unit };
inline constexpr const char* labels[] = {"Champion maker", "Map maker", "Item maker", "Loadout maker", "Unit maker"};

struct Entry {
    std::string name, data;
    bool selected = false;
};
struct Set {
    Kind kind{};
    std::string name;
    int count = 0;
    bool selected = false;
};
// Saved sets are local snapshots. A later change to a maker file cannot
// silently change an already composed version.
std::vector<Entry> sources(Kind kind, std::string_view version = {});
std::string save(Kind kind, std::string_view name, const std::vector<Entry>& entries);
std::vector<Set> list();
// With no base, make a new game. Otherwise fork a new version of that base.
std::string compose(const std::vector<Set>& sets, std::string_view name, const games::Game* base,
                    const games::Version* from, games::Launch& result, bool patch = false);
}  // namespace em::creator
