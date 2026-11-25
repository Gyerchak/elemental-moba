#pragma once
// [U-691][U-693] [sec-modes] the running state of the League mode blocks (World::modes): mechanics/lol_modes.cpp, lol_arena.cpp.
// The numbers come from mode_rules() (match/modes.hpp), the objects from mode_objects(); every object that is seen on the map is a
// still unit (Unit::still = kStillMode, its model by its name), so the units' snapshots carry it.
#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "game/match/modes.hpp"
#include "map/default_map.hpp"

namespace em {

inline constexpr std::uint8_t kStillMode = 10;  // Unit::still of a mode object (1 shrine, 2 courier, 3 deployable are the others)

// a team as an index 0 … kMaxTeams − 1 (Fire 0, Earth 1, then Team3 …); −1 = neutral
[[nodiscard]] constexpr int team_index(Team t) {
    const int v = int(t);
    return v < int(Team::Neutral) ? v : v == int(Team::Neutral) ? -1 : v - 1;
}
[[nodiscard]] constexpr Team team_of_index(int i) { return i < 0 ? Team::Neutral : i < 2 ? Team(i) : Team(i + 1); }

struct ModeObj {
    ModeObjKind kind = ModeObjKind::Point;
    std::uint32_t unit = 0;            // its still unit (0: a place only — a pit, a spawn, a claim)
    std::int32_t x = 0, y = 0;         // game units
    std::string name;
    // capture points: owner = the unit's team; progress toward `toward` (0 … 10'000)
    Team toward = Team::Neutral;
    std::int32_t progress = 0;
    std::int64_t sealed_until = 0, next_shot_ms = 0, next_wave_ms = 0;
    // pads / battle objects: ready from then on (0 = never placed yet), the beam of a Life Bloom, its taker
    std::int64_t ready_at = 0, beam_at = 0;
    std::uint32_t by = 0;
    std::int32_t hits = 0;             // a lotus' hits; a pup's treats
    int pair = -1;                     // a Wind Gate's other end (index in ModeState::objs)
    std::int64_t gate_ready = 0;
    bool first2 = false;               // a Life Bloom of the inner pair (its own first time)
};

struct TeamMode {
    std::int32_t score = 0;            // the score block (a Nation Flame's HP, or race points)
    std::int32_t health = 0;           // the Spirit Pool (rounds)
    std::int8_t place = 0;             // its place when out (1 = the winner); 0 = still in
    std::int64_t out_ms = 0;
    bool first_turret = false;         // its first enemy turret fell (Pup Treats)
    std::int32_t quest_take = -1, quest_hold = -1;  // Spirit Pledges: the enemy point to take, the own point to hold (indices in objs)
    std::int64_t quest_hold_since = 0;
    std::array<std::uint8_t, 3> brawler{};  // Tide Shells: the brawler's level per area (0 attack, 1 health, 2 hired)
    std::int32_t kills = 0, cs = 0;    // the duel goals (Duel Pit)
};

struct ModeState {
    bool made = false;
    std::vector<ModeObj> objs;
    std::array<TeamMode, kMaxTeams> team{};
    int teams = 2;                     // teams in this match (match.teams; 2 = the usual game)
    // quests
    std::int64_t quest_next_ms = 0;
    // rounds (Arena)
    std::uint8_t phase = 0;            // 0 no rounds, 1 shop, 2 fight, 3 the pause after a fight
    int round = 0;
    std::int64_t phase_start = 0, phase_end = 0;
    std::vector<std::array<std::int8_t, 2>> pairs;  // this round's fights (team indices; −1: a bye)
    std::vector<std::uint32_t> played;              // bit per opponent each team met in this cycle
    // the closing ring of each fight (the pit of each pair), or of the whole map
    struct Ring { std::int32_t x = 0, y = 0, r = 0, r0 = 0; std::int64_t start = 0; };
    std::vector<Ring> rings;
    // random events (Blitz)
    std::int64_t event_next_ms = 0, event_end_ms = 0;
    std::uint8_t event = 0, event_next = 0;  // 0 none, 1 closing flame, 2 hill of spirits, 3 escort, 4 training dummy
    std::uint32_t event_unit = 0;
    std::int32_t event_x = 0, event_y = 0;
    std::array<std::int64_t, kMaxTeams> event_score{};
    // sudden death, waves, the ascendant
    bool sudden = false;
    std::int64_t wave_next_ms = 0;
    int wave = 0;
    std::uint32_t boss_unit = 0;       // the claim's monster (Ascension) / the last wave's boss
    std::int64_t claim_open_until = 0; // the Mantle can be claimed (the circle where the ascendant fell)
    std::int32_t claim_x = 0, claim_y = 0;
    std::int64_t boss_back_ms = 0;
    // economy
    std::int64_t gold_next_ms = 0, xp_next_ms = 0, shell_next_ms = 0;
    // moving champions: 0 an Ice Dash to `target`, 1 a Surge Cannon's flight to x / y, 2 a Wind Gate's travel (arrives at at_ms)
    struct Travel { std::uint32_t unit = 0, target = 0; std::int32_t x = 0, y = 0; std::int64_t at_ms = 0; std::uint8_t kind = 0; };
    std::vector<Travel> travels;
    std::array<std::int64_t, kMaxTeams> crest_until{};  // the Crest of Wrath of each team (its minions)
    std::vector<std::array<std::int16_t, 6>> balance;   // per champion (roster index): dealt, taken, heal, shield %, tenacity, haste
    std::vector<std::uint8_t> aug_offered;              // charms: how often each was offered this round
    std::int64_t charm_tick_ms = 0;
};

}  // namespace em
