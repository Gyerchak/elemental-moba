#pragma once
#include "client/draw.hpp"
#include "client/locale.hpp"
#include "game/loadout/rune_page.hpp"
#include <format>

namespace em::perk_icons {
// The same ID can refer to a different perk in another edition.
inline std::string tag(int era, int id) {
    if (era != 3 || id <= 0) return {};
    return gfx::icon_tag(std::format("icons/perks/3/{}.png", id));
}

inline std::string path(int era, int index) {
    constexpr int ids[]{8000, 8100, 8200, 8400, 8300};
    return index >= 0 && index < 5 ? tag(era, ids[index]) : std::string{};
}

inline std::string shard(int era, int tier, int index) {
    constexpr int ids[3][3]{{5008, 5005, 5007}, {5008, 5010, 5001}, {5011, 5013, 5001}};
    return tier >= 0 && tier < 3 && index >= 0 && index < 3 ? tag(era, ids[tier][index]) : std::string{};
}

inline std::string summary(const LeaguePage& page) {
    if (page.era != 3) return rune_page::summary(page);
    const auto p = rune_page::canonical(page, page.era);
    const auto key = rune_page::picks(p)[0];
    return std::format("{} · {}{} / {}{} · {}{}", rune_page::labels[p.era],
                       path(p.era, p.primary), tr(rune_page::paths[p.primary]),
                       path(p.era, p.secondary), tr(rune_page::paths[p.secondary]),
                       tag(p.era, key.id), tr(key.name));
}
} // namespace em::perk_icons
