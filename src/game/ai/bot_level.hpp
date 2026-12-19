#pragma once
// [U-752] Bot difficulty levels (like League's custom lobbies: picked per bot). ONE table of numbers: the bot logic (bots.cpp and
// the section hooks it calls) reads only this table, never the level itself. No level cheats: the same Cmds as a player, only what
// its team sees, no extra gold or stats — a higher level only thinks better and reacts faster (never under a human's 180 ms).
#include <algorithm>
#include <array>
#include <cstdint>
#include <string_view>

namespace em {

enum class BotLevel : std::uint8_t { Intro, Beginner, Intermediate, Expert, Master, Count };
inline constexpr BotLevel kDefaultBotLevel = BotLevel::Intermediate;
// (English names: the lobby shows them through tr(); server.cfg / sim_run read them in lower case too)
inline constexpr const char* kBotLevelNames[] = {"Intro", "Beginner", "Intermediate", "Expert", "Master"};
static_assert(std::size(kBotLevelNames) == std::size_t(BotLevel::Count));

// what a level does at all (bits of BotLevelDef::can)
enum BotCan : std::uint32_t {
    kBotCasts = 1u << 0,       // casts its damage skills at champions (one at a time)
    kBotCombos = 1u << 1,      // crowd control first, then damage; ultimates for kills / groups; keeps the escape; pokes; zone skills on waves
    kBotLastHits = 1u << 2,    // times autoattacks to the minions' health (else it hits what is near)
    kBotRetreat = 1u << 3,     // goes home when low, defensive skills, no tower dives
    kBotDodge = 1u << 4,       // steps out of telegraphs and skillshots it sees
    kBotTeam = 1u << 5,        // defends, joins fights, answers pings, groups late, epic monsters, pushes after won fights
    kBotJungle = 1u << 6,      // a jungle position clears camps (else it plays a lane)
    kBotVision = 1u << 7,      // wards, trinkets, sweepers, enemy wards, point-and-click help on allies
    kBotSummoners = 1u << 8,   // summoner spells, deployables, summons, night lanterns
    kBotOrbWalk = 1u << 9,     // [U-765] moves between its hits (kites back / chases), never cancels its windup
    kBotPower = 1u << 10,      // a power estimate (health, level, items, skills ready, allies / enemies / turrets near) for trades, chases, dives
    kBotWave = 1u << 11,       // the wave: freezes when ahead, pushes before a recall, recalls on a pushed wave with an item's gold
    kBotObjectives = 1u << 12, // objectives on time (epic monsters as they come back, with the team), ends the game when the base is open
    kBotRoam = 1u << 13,       // its lane pushed: helps a lane next to it where an enemy is low or outnumbered
    kBotSkillData = 1u << 14,  // every skill by its data: buffs on allies, walls, traps, zones, summons, recasts, sweet spots
    kBotShapes = 1u << 15,     // dodges by the skills' shape scripts (the hitbox the sim tests), not only circles and lines
    kBotWorld = 1u << 16,      // the world of this game: its element's day / night / moon, sources before casting, no standing in fields
    kBotCover = 1u << 18,      // rotate to an undefended wave and peel for allies before committing damage
    kBotCounter = 1u << 17,    // items per role AND per enemy (armour / resistance / healing cut), skill order by its data
};

struct BotLevelDef {
    std::int32_t react_ms;      // a new threat / enemy is noticed this long after it appeared
    std::int32_t aim_err;       // aim error (units) at 1 000 units of distance, either side
    std::int32_t lead_pct;      // how much of a moving target's way it leads its skillshots
    std::int32_t dodge_pct;     // chance to try to dodge one seen threat
    std::int32_t last_hit_pct;  // chance a last hit is timed right (else it comes late)
    std::int32_t think_ms;      // the quick look's beat (fight, dodge, farm)
    std::int32_t plan_ms;       // the plan's beat (shop, the team, the map)
    std::uint32_t can;          // BotCan bits
};

inline constexpr std::uint32_t kBotIntermediateCan =
    kBotCasts | kBotCombos | kBotLastHits | kBotRetreat | kBotDodge | kBotTeam | kBotJungle | kBotVision | kBotSummoners;
inline constexpr std::uint32_t kBotExpertCan = kBotIntermediateCan | kBotOrbWalk | kBotPower | kBotWave | kBotObjectives | kBotRoam | kBotSkillData |
                                               kBotShapes | kBotWorld | kBotCounter;
// (Intermediate = the bots before U-752 with a human's reaction: about the same strength)
inline constexpr std::array<BotLevelDef, std::size_t(BotLevel::Count)> kBotLevels{{
    //  react  aim  lead dodge lasthit think  plan  can
    {900, 220, 0, 0, 25, 250, 2'000, 0},                                    // Intro: walks its lane, autoattacks, buys
    {600, 140, 50, 25, 55, 180, 1'500, kBotCasts | kBotLastHits | kBotRetreat},  // Beginner: single skills, some last hits, retreats when low
    {300, 60, 100, 75, 85, 125, 1'000, kBotIntermediateCan},                // Intermediate (default)
    {220, 30, 100, 85, 93, 110, 750, kBotExpertCan},                        // Expert
    {180, 12, 100, 95, 98, 100, 500, kBotExpertCan | kBotCover},                        // Master (human limits: reaction >= 180 ms)
}};

[[nodiscard]] constexpr const BotLevelDef& bot_level(BotLevel l) { return kBotLevels[std::min<std::size_t>(std::size_t(l), kBotLevels.size() - 1)]; }
[[nodiscard]] constexpr BotLevel bot_level_clamped(int l) { return BotLevel(l < 0 ? 0 : l >= int(BotLevel::Count) ? int(BotLevel::Count) - 1 : l); }
// a name (any case) or a number 0 … 4; -1: not a level
[[nodiscard]] constexpr int bot_level_index(std::string_view s) {
    if (s.size() == 1 && s[0] >= '0' && s[0] < char('0' + int(BotLevel::Count))) return s[0] - '0';
    for (int i = 0; i < int(BotLevel::Count); ++i) {
        const std::string_view n = kBotLevelNames[i];
        bool same = n.size() == s.size();
        for (std::size_t k = 0; same && k < n.size(); ++k) same = (n[k] | 0x20) == (s[k] | 0x20);
        if (same) return i;
    }
    return -1;
}

}  // namespace em
