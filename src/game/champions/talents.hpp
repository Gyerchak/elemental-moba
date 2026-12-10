#pragma once
// ======================================================================================
//  [U-732] TALENTS — the Dota-like talent tree, usable by every game system. Four tiers (rule talent.level 10, + talent.step 5:
//  levels 10 / 15 / 20 / 25), each a choice of one of two talents, for the rest of the match. A talent costs talent.points skill
//  points (1, like Dota's ability point); from talent.late_level (27) the other side of a tier can be learned too, one more each
//  level (Dota's levels 27-30; our level 27 is the late game at 60:00, U-120 / U-121).
//  A talent (TalentDef, content.hpp) gives a stat bonus ([X-287] order: flat in step 2, % in step 3) and / or changes ONE skill of
//  the champion with skill lines like an aspect's (P W E R T Y; the aspect machinery applies them: aspects.hpp aspect_skill).
//  Data: own champions .champ talent<1-4>.<left|right>.<stat|change|name>; every empty place (built-in and pack champions:
//  all of them) is made by the default generator from the champion's role, stats and skills.
//  On / off: the Feature Talents of the match (the lobby, server.cfg features), started on where the game key `talents` lists the
//  picked system (pipeline.hpp; by default the Dota-like one); allow.talents = 0 switches the mechanic off.
//  Picked: World::dota_talent (CmdKind::Talent, slot = tier × 2 + side); bots: World::bot_talents (bot_talent_side).
// ======================================================================================
#include <array>
#include <cstdint>
#include <string>
#include <string_view>

#include "game/content.hpp"

namespace em {

// the level a tier opens at and the late level (0 = never), the skill points one costs (a champion's own rule values count)
[[nodiscard]] int talent_level(int tier, int champ = -1);
[[nodiscard]] int talent_late_level(int champ = -1);
[[nodiscard]] int talent_cost(int champ = -1);
// the picks (Unit::talents[tier]: bit 1 left, bit 2 right) as one byte: bit tier × 2 + side
[[nodiscard]] constexpr std::uint8_t talent_bits(const std::array<std::uint8_t, kTalentTiers>& t) {
    std::uint8_t b = 0;
    for (int i = 0; i < kTalentTiers; ++i) b = std::uint8_t(b | (t[std::size_t(i)] & 3) << (2 * i));
    return b;
}
// "" = this talent may be picked now, else why not (its level, already picked, the late rule, skill points)
[[nodiscard]] std::string talent_refusal(const std::array<std::uint8_t, kTalentTiers>& picked, int level, int points, int tier, int side, int champ);
// the tree a champion plays with: its own talents, every empty place made by the default generator. Kept per champion (valid until
// the champions change: aspects_changed)
[[nodiscard]] const TalentTree& talent_tree(int champ);
[[nodiscard]] TalentTree talent_tree_of(const ChampionDef& c);  // the same for a champion outside the roster (the maker's draft)
[[nodiscard]] TalentDef default_talent(const ChampionDef& c, int tier, int side);
[[nodiscard]] int talent_slot(const TalentDef& t);  // the skill its change touches (Slot P … Y), −1 = none / mixed
[[nodiscard]] std::string talent_problem(const ChampionDef& c, const TalentDef& t);  // "" = fine
[[nodiscard]] int bot_talent_side(int champ, int tier);  // the side that fits the champion's class better
// one key of a .champ talent (talent1.left.<key>): a stat name (value flat or "+10%"), change, name ("" = fine, else the reason)
std::string set_talent_key(TalentDef& t, std::string_view key, std::string_view value);

}  // namespace em
