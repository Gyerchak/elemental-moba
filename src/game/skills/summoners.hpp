#pragma once
// [fin-sections] [U-575] Summoner spells for the keys G / H (Slot F / G) where the League section is on (Mech::SummonerSpells):
// the League of Legends version of the game, picked in champion select (their own picker in the loadout part). Elemental-themed
// names and wording; the League spell each one follows is in its comment, and the numbers are League's (this game's health and
// damage use League's scale). They sit in specials() right after the elemental specials (game/champions/roster.cpp), so a pick
// is a special number like any other. World::cast_summoner (world.cpp) does what each one does; the SkillKind only tells the
// bots and the client how it is aimed (Redirect = a spell the generic bot logic leaves alone: World::bot_summoners uses it).
// Add a row = a new summoner spell (its Summoner value at the END).
#include "game/champions/common.hpp"

namespace em {

enum class Summoner : std::uint8_t { None, Flash, Ignite, Heal, Exhaust, Barrier, Cleanse, Ghost, Teleport, Smite,
                                     Clairvoyance,  // [sec-vision] [U-693] the old one (removed V5.22): only in the ward eras before it
                                     IceSeeker,  // [U-691] [sec-modes] ARAM's Mark / Dash (only where Mech::Snowball is)
                                     Clarity,    // [U-699] Clarity: the Howling Abyss's (and Twisted Treeline's until V5.22): where a mode lists it
                                     Garrison, Promote,  // [U-695] Dominion's two (research/lol-modes.md D12): where a mode lists them
                                     Count };

namespace data {

// base + per_level × (champion level − 1): Kindle's burn (all 5 s), Spring Water's heal, Stone Skin's shield, Phantom Stride's
// speed % ([sec-roles] Spirit Strike's numbers: its eras and stages in mechanics/lol_roles.hpp)
struct SummonerRow {
    SkillDef def;
    std::int32_t base = 0, per_level = 0;
};
inline constexpr SummonerRow kSummonerRows[] = {
    // [U-754] One row per file. Keep the existing order when adding skills.
    // clang-format off
#include "summoners/wind_step.inc"
#include "summoners/kindle.inc"
#include "summoners/spring_water.inc"
#include "summoners/chi_drain.inc"
#include "summoners/stone_skin.inc"
#include "summoners/purifying_mist.inc"
#include "summoners/phantom_stride.inc"
#include "summoners/spirit_gate.inc"
#include "summoners/spirit_strike.inc"
#include "summoners/far_glimpse.inc"
#include "summoners/ice_seeker.inc"
#include "summoners/moon_calm.inc"
#include "summoners/bastion_vow.inc"
#include "summoners/raise_the_guard.inc"
    // clang-format on
};
static_assert(std::size(kSummonerRows) + 1 == std::size_t(Summoner::Count));
[[nodiscard]] constexpr const SummonerRow* summoner_row(std::uint8_t s) {
    for (const SummonerRow& r : kSummonerRows)
        if (r.def.summoner == s && s != 0) return &r;
    return nullptr;
}

}  // namespace data
}  // namespace em
