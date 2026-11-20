#pragma once
// [sec-roles] [U-687][U-693] LEAGUE SECTION — positions, path trials (role quests), the jungle's Spirit Strike (League's Smite), the
// hatchlings (jungle pets), the support quest (Shared Bounty) and the removed systems of older eras: the numbers in one place.
// Research: work/…/research/lol-roles-jungle.md (League patch 26.x; numbers marked there UNVERIFIED stay so). Names shown in the game are
// our own (elemental); League's names only in comments. Points of a trial are kept ×100 (1.5 points = 150); ms and gold plain;
// damage in points (League's scale = this game's).
// The code: mechanics/lol_roles.cpp (positions, trials, Shared Bounty), mechanics/lol_jungle.cpp (Spirit Strike, hatchlings, monsters).
#include <array>
#include <cstdint>

#include "game/match/game_rules.hpp"

namespace em::lol {

// ---------------------------------------------------------------- positions (champion select)
// League: Top, Jungle, Mid, Bot (ADC), Support, Fill
enum class Position : std::uint8_t { Top, Jungle, Mid, Bot, Support, Fill, Count };
inline constexpr std::uint8_t kNoPosition = 255;
inline constexpr const char* kPositionNames[] = {"Ridge Guard", "Spirit Hunter", "Heart Bender", "Far Strider", "Lotus Keeper", "Fill"};
inline constexpr const char* kPositionHints[] = {"top lane", "the jungle", "middle lane", "bottom lane, carry", "bottom lane, support", "any free position"};
static_assert(std::size(kPositionNames) == std::size_t(Position::Count));
// the lane of a position (0 top, 1 middle, 2 bottom; the jungle has none: −1)
[[nodiscard]] constexpr int position_lane(std::uint8_t p) {
    switch (Position(p)) {
        case Position::Top: return 0;
        case Position::Mid: return 1;
        case Position::Bot: case Position::Support: return 2;
        default: return -1;
    }
}
// bots and empty places are filled in this order (League's autofill takes what nobody chose)
inline constexpr Position kFillOrder[] = {Position::Top, Position::Jungle, Position::Mid, Position::Bot, Position::Support};
inline constexpr std::int64_t kSwapAskMs = 15'000;  // a position swap request waits this long for the ally's answer

// ---------------------------------------------------------------- eras of the removed systems [U-693] (rule values, game_rules.hpp)
//   lol_position_era     0 positions + path trials (26.x); 1 positions with the lane-swap checks (V25.09 … V25.S1); 2 free lanes (no
//                        positions: any lane, any Spirit Strike — the classic way)
//   lol_smite_era        0 26.x (600 / 1000 / 1400, the 2nd charge at 0:48); 1 V12.22 … V25 (600 / 900 / 1200, 2nd charge 1:30);
//                        2 V10.23 … V12.21 (450 flat + heals 10 % … 15 % on monsters); 3 before V11.10 (390 … 1000 by level + heal)
//   lol_support_era      0 Wanderer's Atlas (World Atlas, Shared Bounty); 1 Bulwark Token (Relic Shield: the old Spoils of War);
//                        2 Sight Stone (Sightstone: a ward item with 3 charges)
//   lol_jungle_item_era  0 hatchlings (pets); 1 Emberknife / Hailblade (V10.23 … V12.21); 2 Hunter's Machete / Talisman → Skirmisher's
//                        Sabre / Stalker's Blade (V5.22 … V10.22); 3 the 2015 enchantments on a tier 2 jungle item; 4 Spirit Stone (S1 … S4)
[[nodiscard]] inline int era(RuleKey k) { return rule_value(k) / 100; }
}  // namespace em::lol
namespace em {
// positions in champion select (the server, the client, World::positions_on): the League mechanic, and not the free-lanes era
[[nodiscard]] inline bool positions_allowed() { return allows(Mech::Positions) && lol::era(RuleKey::LolPositionEra) < 2; }
}  // namespace em
namespace em::lol {

// ---------------------------------------------------------------- path trials (role quests, 26.1)
// Ridge Guard / Heart Bender / Far Strider earn points by: minion kill, champion takedown, epic monster takedown, turret takedown; the
// minion and turret points are doubled in the own lane; + passive points (from 1:05: 1 every 3 s anywhere, 8 every 5 s in the own lane);
// the Heart Bender also gets a part of its damage to champions (melee 3 %, ranged 1.5 %). Spirit Hunter: the hatchling's offerings;
// Lotus Keeper: the support quest. (Turret plates do not exist in this game: their points stay out.)
struct TrialDef {
    const char* name;
    std::int32_t need = 0;                                   // ×100
    std::int32_t minion = 0, champ = 0, epic = 0, turret = 0;  // ×100 (minion and turret ×2 in the own lane)
    std::int32_t dmg_melee = 0, dmg_ranged = 0;              // hundredths of % of the damage dealt to champions
};
inline constexpr TrialDef kTrials[] = {
    {"Trial of the Ridge", 120'000, 100, 1'500, 3'000, 2'500},
    {"Trial of the Hunt", 0},
    {"Trial of the Heart", 135'000, 100, 2'500, 3'000, 2'500, 300, 150},  // (esports.gg: takedown 15; the official notes: 25)
    {"Trial of the Far Road", 135'000, 150, 1'500, 3'000, 2'500},
    {"Trial of the Lotus", 0},
};
inline constexpr std::int64_t kTrialPassiveFromMs = 65'000;
inline constexpr std::int32_t kTrialPassive = 100, kTrialPassiveMs = 3'000, kTrialLane = 800, kTrialLaneMs = 5'000;  // ×100
inline constexpr std::int32_t kTrialLaneReach = 1'400;  // "in and around the own lane": this near its path (units)
// rewards
inline constexpr std::int32_t kRidgeCapAdd = 2, kRidgeXp = 600, kRidgeXpPct = 1'250;   // level cap +2, +600 XP, +12.5 % XP (100 = 1 %)
inline constexpr std::int32_t kRidgeGateCdMs = 420'000, kRidgeShieldPct = 30, kRidgeShieldMs = 30'000;  // the Unbound Spirit Gate
inline constexpr std::int64_t kHeartRecallCdMs = 300'000, kHeartRecallCutMs = 60'000;  // empowered recall: every 5 min, −1 min per takedown
inline constexpr std::int32_t kFarGold = 300, kFarMinionGold = 2, kFarTakedownGold = 50;
inline constexpr std::int32_t kLotusWardCost = 40;      // a Truth Lantern (control ward) costs this much after the Lotus Keeper's quest
inline constexpr std::int32_t kHuntSpeedPct = 4, kHuntSpeedCalmPct = 8, kHuntGold = 10, kHuntXp = 10;  // the Spirit Hunter's reward
// anti lane-swap: minion gold and XP −25 % outside the own lane until level 3 (Ridge Guard, Heart Bender, Far Strider, Lotus Keeper)
inline constexpr std::int32_t kOffLanePct = 75, kOffLaneUntilLevel = 3;
// the V25.09 lane-swap checks (position era 1): a support quest item outside the bottom lane before 14:00 earns no Shared Bounty gold
inline constexpr std::int64_t kSwapCheckUntilMs = 840'000;

// ---------------------------------------------------------------- Spirit Strike (League's Smite) by era and stage
enum class SmiteVariant : std::uint8_t { None, Challenging, Chilling, Blasting, Scavenging, Count };
struct SmiteStage {
    const char* name;
    std::int32_t monster = 0;           // true damage to a monster or minion (points)
    std::int32_t champ = 0;             // true damage to a champion / a hatchling
    std::int32_t slow_pct = 0, slow_ms = 0;
    bool splash = false;                // also every monster within kSmiteSplash of the target
};
struct SmiteEra {
    std::array<SmiteStage, 3> stage;    // by the hatchling's growth (15 / 35 offerings); eras without hatchlings: only stage 0
    std::int32_t lvl_from = 0, lvl_to = 0;  // > 0: the damage grows from lvl_from at level 1 to lvl_to at level 18 (the old Smite)
    std::int32_t heal_pct = 0;          // heals me this % of my max health on a monster (removed in V12.22)
    std::int64_t second_ms = 0;         // the second charge comes then (0 = both at the start)
    std::uint8_t charges = 2;
    std::uint8_t grow1 = 0, grow2 = 0;  // offerings for stage 1 / 2
};
inline constexpr SmiteEra kSmiteEras[] = {
    {{{{"Spirit Strike", 600, 40}, {"Roused Spirit Strike", 1'000, 40, 20, 2'000}, {"Ancestral Spirit Strike", 1'400, 40, 20, 2'000, true}}}, 0, 0, 0, 48'000, 2, 15, 35},
    {{{{"Spirit Strike", 600, 40}, {"Roused Spirit Strike", 900, 40, 20, 2'000}, {"Ancestral Spirit Strike", 1'200, 40, 20, 2'000, true}}}, 0, 0, 0, 90'000, 2, 20, 40},
    {{{{"Spirit Strike", 450}}}, 0, 0, 15, 0, 2},
    {{{{"Spirit Strike", 390}}}, 390, 1'000, 10, 0, 2},
};
inline constexpr std::int32_t kSmiteSplash = 300;      // UNVERIFIED radius ("nearby")
inline constexpr std::int32_t kSmiteEpicPick = 125;    // no unit under the cursor: an epic monster this near the cursor
inline constexpr std::int32_t kSmiteRecallMs = 90'000;  // a charge comes back (ability haste counts)
// the removed upgrades (an item of the old eras gives one): Challenging marks a champion (its damage to me −20 %, my hits burn it true
// damage by level over 2.5 s), Chilling steals speed (true damage by level, 20 % slow and 20 % speed for me, 2 s), Blasting bursts
// (50 % around, 1.5 s stun, 15 % of my missing health and mana back), Scavenging (an enemy-jungle great monster: half the recharge, 30 gold)
inline constexpr std::int32_t kChallengeMs = 4'000, kChallengeLessPct = 20, kChallengeBurnLo = 48, kChallengeBurnHi = 125;
inline constexpr std::int32_t kChillLo = 28, kChillHi = 166, kChillPct = 20, kChillMs = 2'000;
inline constexpr std::int32_t kUpgradedMonster = 900;  // V11.10: an upgraded Spirit Strike deals this to monsters

// ---------------------------------------------------------------- hatchlings (jungle pets, 26.1)
enum class Pet : std::uint8_t { None, Gale, Mossback, Cinderclaw, Count };
inline constexpr const char* kPetNames[] = {"", "Gale Hatchling", "Mossback Seedling", "Cinderclaw Pup"};
inline constexpr const char* kPetBuffNames[] = {"", "Gale Stride", "Mossback Resolve", "Cinder Rake"};
struct JungleRules {
    std::int32_t pet_dmg_lo = 20, pet_dmg_hi = 150;      // the hatchling's true damage a second at level 1 … 18
    std::int32_t pet_heal_lo = 6, pet_heal_hi = 36;      // it heals me this much a second (levels 1 … 18)
    std::int32_t pet_bonus_ad = 1'000, pet_ap = 1'600, pet_armor = 2'500, pet_mr = 2'500, pet_hp = 400;  // + % of these (100 = 1 %)
    std::int32_t pet_radius = 650, pet_tail = 2;         // monsters fighting me this near; 2 more hits after I stop
    std::int64_t treat_from_ms = 150'000, treat_every_ms = 60'000, treat_every_final_ms = 90'000;  // stored bonus offerings
    std::int32_t treat_gold = 20;                        // a stored offering spent on a great monster gives this much gold
    std::int32_t great_xp = 80, great_first_xp = 150;    // a great monster's kill: + XP (the first one + more)
    std::int32_t heal_base = 90, heal_lvl = 20, heal_max = 250;  // … heals me (levels 1 … 9)
    std::int32_t mana_lo = 19, mana_hi = 87, energy = 15;        // … gives mana by level, energy
    std::int32_t dmg_to_monster_pct = 10, dmg_from_monster_pct = 50;  // a jungler: +10 % to non-epic monsters, takes 50 % from them
    std::int32_t minion_xp_cut_start = 70;               // a jungler's minion XP −70 % … falling to 0 % at 14:00 (UNVERIFIED curve)
    std::int64_t minion_xp_cut_until_ms = 840'000;
    std::int32_t hunter_share_pct = 40, hunter_gold = 13, hunter_xp_pct = 50;  // Beast Hunter's Toll: minion gold over 40 % of monster gold
    std::int64_t hunter_until_ms = 840'000;
    std::int32_t behind_levels = 150;                    // ×100: 1.5 levels under the average: no minion XP cut
    // Gale Stride: in a bush +30 % (fading 1.5 s after), a great monster +45 % (fading 1.5 s); Mossback Resolve: a shield of 200 … 360 that
    // comes back after a camp or 10 s without damage; Cinder Rake: +3 embers every 0.5 s (100 = full); a full rake on a champion hit burns
    // it and enemies within 250 for 5 % of its max health over 4 s, 30 % slow
    std::int32_t gale_bush = 30, gale_kill = 45, gale_fade_ms = 1'500;
    std::int32_t moss_lo = 200, moss_hi = 360;
    std::int64_t moss_calm_ms = 10'000;
    std::int32_t cinder_step = 3, cinder_full = 100, cinder_radius = 250, cinder_pct = 500, cinder_slow = 30;
};
inline constexpr JungleRules kJungle{};
// a value from lo at level 1 to hi at level 18 (straight: the real curve is not published, UNVERIFIED)
[[nodiscard]] constexpr std::int32_t by_level(std::int32_t lo, std::int32_t hi, int level) {
    const int l = level < 1 ? 1 : level > 18 ? 18 : level;
    return lo + (hi - lo) * (l - 1) / 17;
}

// ---------------------------------------------------------------- the river crab (Rift Scuttler) and its shrine
inline constexpr std::int64_t kCrabFirstMs = 175'000, kCrabRespawnMs = 150'000;  // 2:55, then 2:30
inline constexpr std::int64_t kShrineMs = 90'000;
inline constexpr std::int32_t kShrineRadius = 400, kShrineHaste = 45, kShrineHasteMs = 2'000, kShrineSight = 600;

// ---------------------------------------------------------------- the support quest: Shared Bounty (World Atlas) by era
struct Bounty {
    std::int64_t charge_ms = 20'000, first_ms = 65'000;
    std::uint8_t max = 3;
    std::int32_t ally_range = 1'050, gold = 18;
    std::int32_t exec_melee = 50, exec_ranged = 30;   // % max health of a minion it executes
    // minion gold cut: before 5:00 from the kills_early-th kill (÷ supports in the team) −cut_early %; later more than kills_min per minute
    std::int32_t kills_early = 24, cut_early = 80, kills_min = 6, cut_late = 50;
};
inline constexpr Bounty kBounty[] = {
    {},                                                    // Shared Riches (V26.16 gold 18)
    {35'000, 0, 3, 1'050, 0, 50, 30, 10, 80, 4, 50},       // Spoils of War (Relic Shield): the execute gives the kill gold to both
};

// ---------------------------------------------------------------- the 2015 enchantments [U-693] (jungle item era 3)
enum class Enchant : std::uint8_t { None, Warrior, RunicEchoes, Cinderhulk, Bloodrazor, Count };

}  // namespace em::lol
