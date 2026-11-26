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
    // Flash: a short blink
    {{.name = "Wind Step", .kind = K::Blink, .range = 425, .cast_ms = 0, .cd_ms = 300'000,
      .desc = "A gust carries you a short way toward the cursor at once (over walls). Cooldown 300 s", .turns_caster = false, .teleport = true,
      .summoner = std::uint8_t(Summoner::Flash)}},
    // Ignite: true damage over 5 s + grievous wounds
    {{.name = "Kindle", .kind = K::Bolt, .range = 600, .cast_ms = 0, .cd_ms = 180'000, .targeted = true,
      .desc = "Set an enemy alight: 70 + 20 per level damage over 5 s that no defence lowers, and 40 % less healing for them (a wet enemy does not catch fire). Cooldown 180 s",
      .summoner = std::uint8_t(Summoner::Ignite)}, 70, 20},
    // Heal: me and the ally nearest the cursor, a short burst of speed
    {{.name = "Spring Water", .kind = K::Heal, .radius = 850, .cast_ms = 0, .cd_ms = 240'000,
      .desc = "Heal yourself and the ally nearest the cursor (within 850) for 80 + 15 per level; both +30 % speed for 2 s. Cooldown 240 s",
      .turns_caster = false, .summoner = std::uint8_t(Summoner::Heal)}, 80, 15},
    // Exhaust: slow + less damage dealt
    {{.name = "Chi Drain", .kind = K::Bolt, .range = 650, .cast_ms = 0, .cd_ms = 240'000, .targeted = true,
      .desc = "Drain an enemy's chi: 30 % slower and 40 % less damage dealt for 3 s. Cooldown 240 s", .summoner = std::uint8_t(Summoner::Exhaust)}},
    // Barrier: a short self shield
    {{.name = "Stone Skin", .kind = K::Shield, .cast_ms = 0, .cd_ms = 180'000,
      .desc = "Your skin turns to stone: a shield of 120 + 21 per level for 2.5 s. Cooldown 180 s", .summoner = std::uint8_t(Summoner::Barrier)}, 120, 21},
    // Cleanse: every crowd control off (usable while held), then tenacity
    {{.name = "Purifying Mist", .kind = K::Redirect, .cast_ms = 0, .cd_ms = 210'000,
      .desc = "Usable while held: every crowd control and slow is washed off, then 65 % tenacity for 3 s. Cooldown 210 s",
      .turns_caster = false, .summoner = std::uint8_t(Summoner::Cleanse)}},
    // Ghost: speed growing with the level, through units
    {{.name = "Phantom Stride", .kind = K::Haste, .cast_ms = 0, .cd_ms = 210'000, .dur_ms = 10'000,
      .desc = "For 10 s you walk through units, 24 % faster (48 % at level 18). Cooldown 210 s", .turns_caster = false,
      .summoner = std::uint8_t(Summoner::Ghost)}, 24, 0},
    // Teleport: a 4 s channel to an own building, minion or ward
    {{.name = "Spirit Gate", .kind = K::Redirect, .cast_ms = 0, .cd_ms = 360'000,
      .desc = "Open a spirit gate: after 4 s you step out at the own building, minion or ward nearest the cursor. Cooldown 360 s",
      .turns_caster = false, .summoner = std::uint8_t(Summoner::Teleport)}},
    // Smite: true damage to a monster or minion (2 charges) — [sec-roles] [U-687] League's current one, World::lol_smite (lol_jungle.cpp)
    {{.name = "Spirit Strike", .kind = K::Redirect, .range = 500, .cast_ms = 0, .cd_ms = 15'000, .targeted = true,
      .desc = "Strike a monster or minion for 600 damage that no defence lowers (an epic monster near the cursor if none is under it). A hatchling makes it grow: 15 offerings 1 000 and champions too (40, 20 % slow), 35 offerings 1 400 to every monster around. Only the jungler takes it. 2 charges (the second at 0:48), 90 s each",
      .turns_caster = false, .hits = 0x3e, .charges = 2, .charge_ms = 90'000, .charge_gap_ms = 15'000, .summoner = std::uint8_t(Summoner::Smite)}},  // ([cmp-lol] 15 s between casts: the gap was the 0.3 s default)
    // [sec-vision] [U-693] Clairvoyance (V1.0 … V5.21, rule value ward_era 3 or 4): 5 s of sight 1 200 around a point anywhere, its bushes too;
    // no true sight (hidden units stay hidden) [CV]
    {{.name = "Far Glimpse", .kind = K::Redirect, .radius = 1'200, .cast_ms = 0, .cd_ms = 60'000,
      .desc = "Glimpse any place of the map: you see 1200 around it, its bushes too, for 5 s (hidden units stay hidden). Cooldown 60 s",
      .turns_caster = false, .summoner = std::uint8_t(Summoner::Clairvoyance)}},
    // [U-691] [sec-modes] Mark / Dash (ARAM's snowball): a long thin bolt; the first enemy hit takes true damage and is marked (seen
    // 3 s); cast again within 3 s: an Ice Dash to it (World::snowball_cast; a hit gives back 25 % of the cooldown). Its range, width,
    // cooldown and damage are the mode's numbers (snowball.*, lol_modes.cpp mode_ability)
    {{.name = "Ice Seeker", .kind = K::Bolt, .range = 1'600, .width = 80, .speed = 1'300, .cast_ms = 0, .cd_ms = 80'000, .casts = 2, .recast_ms = 3'000,
      .desc = "Throw a snowball: the first enemy hit takes 15 + 5 per level damage that no defence lowers and is seen for 3 s. Cast again within 3 s to dash to it (the same damage again; a dash gives back 25 % of the cooldown). Cooldown 80 s",
      .turns_caster = false, .summoner = std::uint8_t(Summoner::IceSeeker)}, 15, 5},
    // [U-699] Clarity (League wiki: "Restores 50 % maximum mana to yourself and 25 % to nearby allied champions"; exclusive to the Howling
    // Abyss, "[V5.22] Disabled on Summoner's Rift and Twisted Treeline"): only where a mode's pick.summoners lists it (World::cast_summoner)
    {{.name = "Moon Calm", .kind = K::Redirect, .radius = 600, .cast_ms = 0, .cd_ms = 240'000,
      .desc = "The calm of the moon: you get back 50 % of your max mana, the allies within 600 25 % of theirs. Cooldown 240 s",
      .turns_caster = false, .summoner = std::uint8_t(Summoner::Clarity)}, 50, 25},
    // [U-695] Garrison and Promote (Dominion; "Exact numbers NOT DOCUMENTED": the numbers are our proposal): World::mode_summoner
    {{.name = "Bastion Vow", .kind = K::Redirect, .range = 1'250, .cast_ms = 0, .cd_ms = 210'000,
      .desc = "Vow to a Spirit Seal near the cursor (within 1250): your own cannot be taken for 8 s; an enemy one is a quarter taken for your team. Cooldown 210 s",
      .turns_caster = false, .summoner = std::uint8_t(Summoner::Garrison)}, 8'000, 25},
    {{.name = "Raise the Guard", .kind = K::Redirect, .range = 1'000, .cast_ms = 0, .cd_ms = 240'000,
      .desc = "Your minion nearest the cursor (within 1000) rises as a great guard: twice its health, half again its attack. Cooldown 240 s",
      .turns_caster = false, .summoner = std::uint8_t(Summoner::Promote)}, 100, 50},
};
static_assert(std::size(kSummonerRows) + 1 == std::size_t(Summoner::Count));
[[nodiscard]] constexpr const SummonerRow* summoner_row(std::uint8_t s) {
    for (const SummonerRow& r : kSummonerRows)
        if (r.def.summoner == s && s != 0) return &r;
    return nullptr;
}

}  // namespace data
}  // namespace em
