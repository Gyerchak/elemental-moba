#pragma once
#include "game/loadout/loadout.hpp"
#include <string>

namespace em {
enum class Role : std::uint8_t;
namespace rune_page {
// Each edition supplies its own ordered slots. The same numeric id may have
// a different meaning in a later patch, so we never convert by id alone.
struct Choice { int id = 0; std::string_view name{}; };
using Row = std::array<Choice,4>;
using Path = std::array<Row,4>;
using Catalogue = std::array<Path,5>;
inline constexpr std::string_view paths[]{"Precision", "Domination", "Sorcery", "Resolve", "Inspiration"};
inline constexpr std::string_view labels[]{"Standard", "5.10", "9.22", "26.24"};
inline constexpr bool reforged(int era) { return era == 2 || era == 3; }
const Catalogue& catalogue(int era);
const Row& row(int era, int path, int tier);
std::string_view shard(int era, int tier, int index);
std::string_view effect(int era, int id);
LeaguePage preset(std::uint8_t era, Role role);
LeaguePage canonical(const LeaguePage& p, std::uint8_t era);
std::array<Choice,6> picks(const LeaguePage& page);
std::string summary(const LeaguePage& page);
bool has(const LeaguePage& page, int id);
}  // namespace rune_page
}  // namespace em
