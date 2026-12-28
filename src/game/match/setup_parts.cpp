// [U-742] The setup parts and their historical versions (setup_parts.hpp). Every number has its source in
// research/setup-history.md (work folder): [S] read on the page, [snippet] a search result's quote, [guess] / [approx] ours.
#include "game/match/setup_parts.hpp"

#include <algorithm>
#include <cmath>
#include <format>

#include "game/match/maps.hpp"

namespace em {

namespace {
using K = RuleKey;
// a rule value as written (40 = 40 %, 10.4 = 10.4 %): kept in hundredths
PartSet S(K k, double v) { return {k, std::int32_t(std::lround(v * 100))}; }
using Sets = std::vector<PartSet>;
Sets join(Sets a, const Sets& b) {  // b over a (a later line of the same key wins)
    for (const PartSet& s : b) {
        std::erase_if(a, [&](const PartSet& o) { return o.key == s.key; });
        a.push_back(s);
    }
    return a;
}
const PartVersion kAuto{"auto", "As before", "the game's own rules, with what each section that is on adds (no version picked)", {}, {}};

// ---------------------------------------------------------------- turrets (W-T = wiki.leagueoflegends.com/en-us/Turret)
std::vector<PartVersion> turret_versions() {
    // Elemental-Moba: minions first, a champion hurting a champion within 900 is shot until it dies or leaves, +40 % a shot up to +120 %
    // (reset on a switch), minions lose a share of their max health a shot; no plates, no fortification, no backdoor protection of its own
    const Sets ours = {S(K::TurretTarget, 0), S(K::TurretHelp, 1), S(K::TurretHelpRange, 900), S(K::TurretHelpMs, 0), S(K::TurretHelpBusy, 0),
                       S(K::TurretRampPct, 40), S(K::TurretRampMaxPct, 120), S(K::TurretRampKeep, 0), S(K::TurretRampMs, 0),
                       S(K::TurretMinionMeleePct, 45), S(K::TurretMinionRangedPct, 70), S(K::TurretMinionSiegePct, 14), S(K::TurretMinionSuperPct, 7),
                       S(K::TurretPlates, 0), S(K::TurretFortifyPct, 0), S(K::TurretFortifyS, 0), S(K::TurretBackdoorPct, 0)};
    // League now (V26.03): the first in range kept; then siege / super > melee > caster > champions, the closest; a champion hurting a
    // champion within 1400 (unless it already shoots a champion) until it dies or leaves; heat +50 % a shot up to +150 %, kept on a switch,
    // gone 5 s after the last shot (V25.S1.1); 5 plates on outer, inner and inhibitor turrets, 120 gold, never falling (V26.01); no
    // fortification (V26.01); backdoor 80 % with no enemy minion near (V14.1; the radius is not given: 1000 [guess])
    const Sets lol26 = {S(K::TurretTarget, 1), S(K::TurretHelp, 1), S(K::TurretHelpRange, 1'400), S(K::TurretHelpMs, 0), S(K::TurretHelpBusy, 1),
                        S(K::TurretRampPct, 50), S(K::TurretRampMaxPct, 150), S(K::TurretRampKeep, 1), S(K::TurretRampMs, 5'000),
                        S(K::TurretMinionMeleePct, 45), S(K::TurretMinionRangedPct, 70), S(K::TurretMinionSiegePct, 14), S(K::TurretMinionSuperPct, 7),
                        S(K::TurretPlates, 5), S(K::TurretPlateGold, 120), S(K::TurretPlatesUntilS, 0), S(K::TurretPlateTiers, 3), S(K::TurretPlateRange, 1'200),
                        S(K::TurretFortifyPct, 0), S(K::TurretFortifyS, 0), S(K::TurretBackdoorPct, 80), S(K::TurretBackdoorRange, 1'000),
                        S(K::TurretBackdoorRegen, 0), S(K::TurretBackdoorTier, 1), S(K::TurretBackdoorBuildings, 0)};
    // V25.S1.1 … V25.04: plates on outer turrets only, 125 gold, falling at 14:00; fortification 50 % until 5:00
    const Sets lol25 = join(lol26, {S(K::TurretPlateGold, 125), S(K::TurretPlatesUntilS, 840), S(K::TurretPlateTiers, 1), S(K::TurretFortifyPct, 50),
                                    S(K::TurretFortifyS, 300)});
    // V14.18 … V14.24: heat +40 % up to +120 % for 3 s; fortification 85 %
    const Sets lol24 = join(lol25, {S(K::TurretRampPct, 40), S(K::TurretRampMaxPct, 120), S(K::TurretRampMs, 3'000), S(K::TurretFortifyPct, 85)});
    // V9.1 … V9.22: plates 160 gold; fortification 50 % until 5:00 (V6.15); backdoor 66.66 % (V6.9)
    const Sets lol19 = join(lol24, {S(K::TurretPlateGold, 160), S(K::TurretFortifyPct, 50), S(K::TurretBackdoorPct, 67)});
    // V6.22 … V8.22: no plates yet (V8.23); super minions 5 % a shot (V6.22)
    const Sets lol16 = join(lol19, {S(K::TurretPlates, 0), S(K::TurretPlateGold, 0), S(K::TurretMinionSuperPct, 5)});
    // V3.5 … V3.9: +25 % a shot up to 225 % of the first (+120 % here), reset on a switch; no share of a minion's health yet (its
    // attack: 0); no fortification (V3.10 added armour); backdoor +150 armour / MR over 100 = 58 % less [approx]
    const Sets lol13 = join(lol16, {S(K::TurretRampPct, 25), S(K::TurretRampMaxPct, 120), S(K::TurretRampKeep, 0), S(K::TurretRampMs, 0),
                                    S(K::TurretMinionMeleePct, 0), S(K::TurretMinionRangedPct, 0), S(K::TurretMinionSiegePct, 0),
                                    S(K::TurretMinionSuperPct, 0), S(K::TurretFortifyPct, 0), S(K::TurretFortifyS, 0), S(K::TurretBackdoorPct, 58),
                                    S(K::TurretBackdoorBuildings, 1)});
    // Dota 2 (LP-B Buildings): heroes and creeps alike, siege creeps last, the closest; a hero within 500 attacking a hero is shot at once,
    // until the tower picks again; no heat; creeps take its plain attack; no plates; Backdoor Protection on tier 2 up and every other
    // building: 50 % (7.29), 180 health a second back (now; 90 from 6.68), off with an enemy lane creep within 900
    const Sets dota42 = join(ours, {S(K::TurretTarget, 2), S(K::TurretHelpRange, 500), S(K::TurretRampPct, 0), S(K::TurretRampMaxPct, 0),
                                    S(K::TurretMinionMeleePct, 0), S(K::TurretMinionRangedPct, 0), S(K::TurretMinionSiegePct, 0),
                                    S(K::TurretMinionSuperPct, 0), S(K::TurretBackdoorPct, 50), S(K::TurretBackdoorRange, 900),
                                    S(K::TurretBackdoorRegen, 180), S(K::TurretBackdoorTier, 2), S(K::TurretBackdoorBuildings, 1),
                                    S(K::DotaTowerHeroArmour, 0)});
    const Sets dota20 = join(dota42, {S(K::TurretBackdoorPct, 40), S(K::TurretBackdoorRegen, 90)});  // 7.07b … 7.28: 40 % (90 / s [approx])
    const Sets dota07 = join(dota20, {S(K::DotaTowerHeroArmour, 3)});  // 7.05 … 7.19: + 3 armour for every enemy hero near (Tower Armor Bonus)
    const Sets dota688 = join(dota20, {S(K::TurretBackdoorPct, 25)});  // 6.78 … 7.07: 25 %, 90 / s
    // Smite (SF-S Structures, Smite 1's last season): the first in range kept, minions first; a god in range hurting a god in range at
    // once; +20 % of the first hit a hit (no cap given: up to +1000 %); its plain attack on minions [guess: no share found]; backdoor 50 %
    // with no enemy minion in range, on every structure. Smite 2 (OB3): a tower already on a god ignores calls for help
    const Sets smite1 = join(ours, {S(K::TurretTarget, 0), S(K::TurretHelpRange, 900), S(K::TurretRampPct, 20), S(K::TurretRampMaxPct, 1'000),
                                    S(K::TurretMinionMeleePct, 0), S(K::TurretMinionRangedPct, 0), S(K::TurretMinionSiegePct, 0),
                                    S(K::TurretMinionSuperPct, 0), S(K::TurretBackdoorPct, 50), S(K::TurretBackdoorRange, 1'000),
                                    S(K::TurretBackdoorRegen, 0), S(K::TurretBackdoorTier, 1), S(K::TurretBackdoorBuildings, 1)});
    const Sets smite2 = join(smite1, {S(K::TurretHelpBusy, 1)});
    return {kAuto,
            {"elemental", "Elemental-Moba", "minions first; a champion hurting a champion is shot until it dies or leaves; +40 % a shot up to +120 %", ours, {}},
            {"league_2026", "League 2026 (V26.03)", "siege > melee > caster > champions; heat +50 % up to +150 % (5 s); 5 plates on 3 tiers, 120 gold, never fall; backdoor 80 %", lol26, {}},
            {"league_2025", "League 2025 (V25.S1.1)", "heat +50 % up to +150 %; 5 plates on outer turrets, 125 gold, fall at 14:00; fortification 50 % until 5:00", lol25, {}},
            {"league_s14", "League 2024 (V14.18)", "heat +40 % up to +120 % (3 s); plates 125 gold until 14:00; fortification 85 % until 5:00; backdoor 80 %", lol24, {}},
            {"league_s9", "League 2019 (V9.1)", "plates 160 gold until 14:00; fortification 50 % until 5:00; backdoor 66.7 %", lol19, {}},
            {"league_s6", "League 2016 (V6.22)", "heat +40 % up to +120 %; no plates; fortification 50 % until 5:00; backdoor 66.7 %", lol16, {}},
            {"league_s3", "League 2013 (V3.5)", "+25 % a shot up to +120 %, reset on a switch; minions take the plain shot; backdoor armour (~58 %)", lol13, {}},
            {"dota_7.42", "Dota 2 (7.42)", "the closest, siege creeps last; a hero within 500 hitting a hero at once; no heat; backdoor 50 %, 180 a second back", dota42, {}},
            {"dota_7.20", "Dota 2 (7.20)", "the same; backdoor 40 %, 90 a second back", dota20, {}},
            {"dota_7.07", "Dota 2 (7.07)", "the same; + 3 armour for every enemy hero near; backdoor 40 %", dota07, {}},
            {"dota_6.88", "Dota 2 (6.88)", "the same; backdoor 25 %, 90 a second back", dota688, {}},
            {"smite_s11", "Smite (season 11)", "minions first; a god hurting a god at once; +20 % of the first hit a hit; backdoor 50 % on every structure", smite1, {}},
            {"smite2", "Smite 2", "as Smite; a tower already on a god ignores calls for help", smite2, {}}};
}

// ---------------------------------------------------------------- the fountain (W-OB Nexus_Obelisk, W-SP the platform; LP-B Buildings;
// SF Conquest, S2 Open Beta 5)
std::vector<PartVersion> fountain_versions() {
    const Sets lol26 = {S(K::FountainKind, 2), S(K::LolFountainDamage, 1'000), S(K::LolFountainEveryMs, 500), S(K::LolFountainRange, 1'250),
                        S(K::LolFountainHpPct, 8), S(K::LolFountainManaPct, 10)};
    // Dota 2: the fountain's attack 290-310 since 7.25 (300 here), each hit on the same target +3 for 12 s since 7.27; 270-280 in 7.23 …
    // 7.24, 220-240 before; the aura 5 % health and 6 % mana a second
    const Sets dota42 = {S(K::FountainKind, 3), S(K::DotaFountainDamage, 300), S(K::DotaFountainStack, 3)};
    // Smite: 35 % of the max health a second to an enemy inside; Smite 2 ticks every 0.2 s (OB5), Smite 1 every 0.5 s [approx]
    const Sets smite1 = {S(K::FountainKind, 4), S(K::SmiteFountainPct, 35), S(K::SmiteFountainEveryMs, 500)};
    return {kAuto,
            {"elemental", "Elemental-Moba", "the fountain spirit wakes and hunts enemies; 12.5 % health a second", {S(K::FountainKind, 1)}, {}},
            {"league_2026", "League 2026 (V25.07)", "laser 1000 true damage twice a second, 1250 range; 8 % health, 10 % mana a second", lol26, {}},
            {"league_2024", "League 2024 (V14.4)", "the same laser; 10.4 % health, 12.4 % mana a second", join(lol26, {S(K::LolFountainHpPct, 10.4), S(K::LolFountainManaPct, 12.4)}), {}},
            {"league_2015", "League 2015 (V4.20)", "the same laser; 8.4 % health a second (mana as health [guess])", join(lol26, {S(K::LolFountainHpPct, 8.4), S(K::LolFountainManaPct, 8.4)}), {}},
            {"league_2009", "League 2009 (V0.9.22)", "the shrine turret: 999 damage once a second, 2250 range; 8.5 % health a second",
             join(lol26, {S(K::LolFountainDamage, 999), S(K::LolFountainEveryMs, 1'000), S(K::LolFountainRange, 2'250), S(K::LolFountainHpPct, 8.5),
                          S(K::LolFountainManaPct, 8.5)}), {}},
            {"dota_7.42", "Dota 2 (7.42)", "the fountain shoots: 300 a hit, +3 each hit on the same target; 5 % health, 6 % mana a second", dota42, {}},
            {"dota_7.25", "Dota 2 (7.25)", "the fountain shoots: 300 a hit, no stacking", join(dota42, {S(K::DotaFountainStack, 0)}), {}},
            {"dota_7.23", "Dota 2 (7.23)", "the fountain shoots: 275 a hit, no stacking", join(dota42, {S(K::DotaFountainDamage, 275), S(K::DotaFountainStack, 0)}), {}},
            {"dota_6.88", "Dota 2 (6.88)", "the fountain shoots: 230 a hit, no stacking", join(dota42, {S(K::DotaFountainDamage, 230), S(K::DotaFountainStack, 0)}), {}},
            {"smite_s11", "Smite (season 11)", "an enemy inside loses 35 % of its health a second", smite1, {}},
            {"smite2", "Smite 2", "the same, in 0.2 s ticks", join(smite1, {S(K::SmiteFountainEveryMs, 200)}), {}}};
}

// ---------------------------------------------------------------- the nexus (W-NX Nexus; LP-B Buildings; SF Titan, S2 Open Beta 3 / 15)
std::vector<PartVersion> nexus_versions() {
    const Sets ours = {S(K::NexusShoots, 1), S(K::NexusHp, 0), S(K::NexusRegen, 0), S(K::NexusRegenMs, 0), S(K::NexusGuard, 1), S(K::NexusTitan, 3),
                       S(K::NexusRange, 0), S(K::NexusRampPct, 0), S(K::NexusRampMaxPct, 0), S(K::NexusCleavePct, 0)};
    // League: no attack; 5500 health, 20 a second (out of a fight or not: not documented); hurt only with an inhibitor and both nexus
    // turrets down
    const Sets lol26 = join(ours, {S(K::NexusShoots, 0), S(K::NexusHp, 5'500), S(K::NexusRegen, 20), S(K::NexusGuard, 3)});
    // Dota 2: the Ancient has no attack (since 6.04), 4500 health, 12 a second (8 before 7.15), hurt once both tier-4 towers fell
    const Sets dota42 = join(ours, {S(K::NexusShoots, 0), S(K::NexusHp, 4'500), S(K::NexusRegen, 12), S(K::NexusGuard, 1)});
    // Smite: the titan fights back (melee: 250 here [approx]), +20 % a hit on the same god; hurt once a phoenix fell; loses max health for
    // every fallen tower and phoenix and heals out of a fight (the Smite-like section's titan numbers). Smite 2 (OB3): its hits cleave the
    // enemy minions round the target (50 % [guess]); 0.2 % of its health a second out of a fight (OB15; 8 s [approx]); 4 % less damage
    // for each own building standing
    const Sets smite1 = join(ours, {S(K::NexusShoots, 1), S(K::NexusRange, 250), S(K::NexusRampPct, 20), S(K::NexusRampMaxPct, 1'000), S(K::NexusGuard, 2),
                                    S(K::NexusTitan, 1)});
    const Sets smite2 = join(smite1, {S(K::NexusTitan, 2), S(K::NexusCleavePct, 50), S(K::NexusCleaveR, 250), S(K::NexusRegen, 11), S(K::NexusRegenMs, 8'000)});
    return {kAuto,
            {"elemental", "Elemental-Moba", "the Nation Shrine shoots like a turret; it can be hurt when the shrine turrets fell", ours, {}},
            {"league_2026", "League 2026", "it never attacks; 5500 health, 20 a second back; hurt only with an inhibitor and both nexus turrets down", lol26, {}},
            {"dota_7.42", "Dota 2 (7.42)", "the Ancient never attacks; 4500 health, 12 a second back; hurt once both tier-4 towers fell", dota42, {}},
            {"dota_7.14", "Dota 2 (7.14)", "the same with 8 health a second back", join(dota42, {S(K::NexusRegen, 8)}), {}},
            {"smite_s11", "Smite (season 11): the titan", "it fights back in melee, +20 % a hit; hurt once a phoenix fell; less max health for every fallen building",
             smite1, {}},
            {"smite2", "Smite 2: the titan", "as Smite; its hits also cleave minions; 4 % less damage for each own building standing", smite2, {}}};
}

// ---------------------------------------------------------------- the homeguard (W-HG Homeguard, W-EHG Enchantment:_Homeguard)
std::vector<PartVersion> homeguard_versions() {
    // V26.01: from the start; before 14:00 80 % falling to 40 % over 4 s, after 14:00 150 % to 65 % (it ends at the lane's end there: 4 s
    // here); damage ends it, 8 s lockout; the platform gives 16 % of the missing health and mana a second (V25.07); Deathguard 75 %
    const Sets lol26 = {S(K::HomeguardPct, 80), S(K::HomeguardEndPct, 40), S(K::HomeguardLateS, 840), S(K::HomeguardLatePct, 150),
                        S(K::HomeguardLateEndPct, 65), S(K::HomeguardMaxS, 840), S(K::HomeguardMaxPct, 150), S(K::HomeguardFromS, 0),
                        S(K::HomeguardMs, 4'000), S(K::HomeguardLockMs, 8'000), S(K::HomeguardRestorePct, 16), S(K::HomeguardRespawnPct, 75),
                        S(K::HomeguardRespawnMs, 8'000)};
    // V25.07 … V25.24: 65 % until 14:00, then 65 → 150 % at 40:00, falling to nothing over 6 s (V25.S1.2); from 0:20; Deathguard 20 s
    const Sets lol25 = join(lol26, {S(K::HomeguardPct, 65), S(K::HomeguardEndPct, 0), S(K::HomeguardLatePct, 65), S(K::HomeguardLateEndPct, 0),
                                    S(K::HomeguardMaxS, 2'400), S(K::HomeguardFromS, 20), S(K::HomeguardMs, 6'000), S(K::HomeguardRespawnMs, 20'000)});
    // V13.10 … V14.24: only from 14:00, 75 % → 150 % at 40:00 over 8 s; 12 % of the missing a second [approx: 6 → 12 % over 0 … 14 min];
    // Deathguard before 14:00: 66.67 % for 8 s (V14.16)
    const Sets lol23 = join(lol25, {S(K::HomeguardPct, 0), S(K::HomeguardFromS, 840), S(K::HomeguardLatePct, 75), S(K::HomeguardMs, 8'000),
                                    S(K::HomeguardRestorePct, 12), S(K::HomeguardRespawnPct, 66.67), S(K::HomeguardRespawnMs, 8'000)});
    // V6.9 … V10.7: only from 20:00, 75 % → 150 % at 40:00 over 7 s; no Deathguard yet (V10.8)
    const Sets lol16 = join(lol23, {S(K::HomeguardFromS, 1'200), S(K::HomeguardLateS, 1'200), S(K::HomeguardMs, 7'000), S(K::HomeguardRespawnPct, 0),
                                    S(K::HomeguardRespawnMs, 0)});
    // V4.5 … V5.22, the boots' enchantment (everyone has it here): 200 % over 8 s from the start, 35 % of the missing a second, 6 s lockout
    const Sets lol14 = {S(K::HomeguardPct, 200), S(K::HomeguardEndPct, 0), S(K::HomeguardLateS, 0), S(K::HomeguardFromS, 0), S(K::HomeguardMs, 8'000),
                        S(K::HomeguardLockMs, 6'000), S(K::HomeguardRestorePct, 35), S(K::HomeguardRespawnPct, 0), S(K::HomeguardRespawnMs, 0)};
    // V1.0.0.152 … V4.4: the same, but the fountain refills at once (100 % a second here)
    const Sets lol12 = join(lol14, {S(K::HomeguardRestorePct, 100)});
    return {kAuto,
            {"elemental", "Elemental-Moba (none)", "no homeguard: the fountain's own heal only", {S(K::HomeguardPct, 0), S(K::HomeguardLateS, 0), S(K::HomeguardRestorePct, 0),
                                                                                                S(K::HomeguardRespawnPct, 0)}, {}},
            {"league_2026", "League 2026 (V26.01)", "80 % → 40 % over 4 s (after 14:00 150 % → 65 %); damage ends it for 8 s; 16 % of the missing a second; 75 % after a respawn", lol26, {}},
            {"league_2025", "League 2025 (V25.07)", "65 %, after 14:00 growing to 150 % at 40:00, over 6 s; 16 % of the missing a second", lol25, {}},
            {"league_2023", "League 2023 (V13.10)", "only from 14:00: 75 % → 150 % at 40:00 over 8 s; 66.7 % after a respawn before 14:00", lol23, {}},
            {"league_2016", "League 2016 (V6.9)", "only from 20:00: 75 % → 150 % at 40:00 over 7 s; 12 % of the missing a second", lol16, {}},
            {"league_2014", "League 2014 (V4.5): the boots' enchantment", "200 % over 8 s; 35 % of the missing a second; 6 s lockout (everyone has it)", lol14, {}},
            {"league_2012", "League 2012 (V1.0.0.152): the boots' enchantment", "200 % over 8 s; the fountain refills at once (everyone has it)", lol12, {}}};
}

// ---------------------------------------------------------------- spawn times (W Minion, Monster and the camp pages, patch notes)
std::vector<PartVersion> spawn_versions() {
    const Sets ours = {S(K::SpawnFirstWaveS, 0), S(K::SpawnWaveEveryS, 0), S(K::SpawnWave2S, 0), S(K::SpawnWave3S, 0), S(K::SpawnBuffFirstS, 0),
                       S(K::SpawnBuffRespawnS, 0), S(K::SpawnSmallFirstS, 0), S(K::SpawnSmallRespawnS, 0), S(K::SpawnBigFirstS, 0),
                       S(K::SpawnBigRespawnS, 0), S(K::SpawnMinuteCamps, 0)};
    // V26.01: waves from 0:30, every 30 s, 25 s from 14:00, 20 s from 30:00; buffs 0:55 / 5:00, the outer camps (wolves, raptors: our
    // small camps) 0:55 / 2:15, the inner camps (gromp, krugs: our aggressive camps) 1:07 / 2:15
    const Sets lol26 = {S(K::SpawnFirstWaveS, 30), S(K::SpawnWaveEveryS, 30), S(K::SpawnWave2S, 840), S(K::SpawnWave2EveryS, 25), S(K::SpawnWave3S, 1'800),
                        S(K::SpawnWave3EveryS, 20), S(K::SpawnBuffFirstS, 55), S(K::SpawnBuffRespawnS, 300), S(K::SpawnSmallFirstS, 55),
                        S(K::SpawnSmallRespawnS, 135), S(K::SpawnBigFirstS, 67), S(K::SpawnBigRespawnS, 135), S(K::SpawnMinuteCamps, 0)};
    // V12.22 … V25.24: waves from 1:05 every 30 s; buffs 1:30, outer camps 1:30, inner camps 1:42; small camps back after 2:15
    const Sets lol22 = join(lol26, {S(K::SpawnFirstWaveS, 65), S(K::SpawnWave2S, 0), S(K::SpawnWave3S, 0), S(K::SpawnBuffFirstS, 90),
                                    S(K::SpawnSmallFirstS, 90), S(K::SpawnBigFirstS, 102)});
    // V7.22 … V9.22: the same times; small camps back after 2:30 (V6.22), 2:00 from V9.23
    const Sets lol17 = join(lol22, {S(K::SpawnSmallRespawnS, 150), S(K::SpawnBigRespawnS, 150)});
    // V6.22 … V7.21: waves from 1:15 (V5.22); buffs and outer camps about 1:37 [approx 1:37 / 1:40 in V7.2], inner camps 1:52
    const Sets lol16 = join(lol17, {S(K::SpawnFirstWaveS, 75), S(K::SpawnBuffFirstS, 97), S(K::SpawnSmallFirstS, 97), S(K::SpawnBigFirstS, 112)});
    // V4.20 … V5.21: waves from 1:30; every camp at 1:55 together; small camps back after 100 s
    const Sets lol15 = join(lol16, {S(K::SpawnFirstWaveS, 90), S(K::SpawnBuffFirstS, 115), S(K::SpawnSmallFirstS, 115), S(K::SpawnBigFirstS, 115),
                                    S(K::SpawnSmallRespawnS, 100), S(K::SpawnBigRespawnS, 100)});
    // V3.10 … V4.19: buffs 1:55, the small camps later at 2:05, back after 50 s
    const Sets lol13 = join(lol15, {S(K::SpawnSmallFirstS, 125), S(K::SpawnBigFirstS, 125), S(K::SpawnSmallRespawnS, 50), S(K::SpawnBigRespawnS, 50)});
    // V1.0.0.130 … V3.7 (Season 2): buffs 1:55, every other camp 1:40; wraiths back after 50 s, wolves and golems after 60 s
    const Sets lol11 = join(lol15, {S(K::SpawnSmallFirstS, 100), S(K::SpawnBigFirstS, 100), S(K::SpawnSmallRespawnS, 50), S(K::SpawnBigRespawnS, 60)});
    // Dota 2 (LP-LC, LP-N): creeps at 0:00 of its clock, which starts at -1:30 (our 1:30 [approx]), every 30 s; the camps on every minute
    // from 1:00 (our 2:30) while their box is empty (stacking); 7.00 … 7.05: every 2 minutes; 6.55 … 6.88: the first at 0:30
    const Sets dota42 = join(ours, {S(K::SpawnFirstWaveS, 90), S(K::SpawnWaveEveryS, 30), S(K::SpawnMinuteCamps, 1), S(K::DotaCampFirstS, 150),
                                    S(K::DotaCampEveryS, 60)});
    // Smite (SF Jungle, S1 v11.4): waves from 1:00 (S6.1, was 1:30), every 30 s; buffs 0:10 / 2:00, the back harpies 0:30 / 1:00, the mid
    // harpies 1:00 / 2:30; the Gold Fury 5:00 / 5:00, the Fire Giant 15:00 / 5:00 (the Smite-like jungle's own rule values). Smite 2 (AW1,
    // OB16): buffs 3:00 [approx], the back harpies 1:30, the mid harpies 4:00
    const Sets smite1 = join(ours, {S(K::SpawnFirstWaveS, 60), S(K::SpawnWaveEveryS, 30), S(K::SpawnBuffFirstS, 10), S(K::SpawnBuffRespawnS, 120),
                                    S(K::SpawnSmallFirstS, 30), S(K::SpawnSmallRespawnS, 60), S(K::SpawnBigFirstS, 60), S(K::SpawnBigRespawnS, 150),
                                    S(K::FuryFirstS, 300), S(K::FuryRespawnS, 300), S(K::GiantFirstS, 900), S(K::GiantRespawnS, 300),
                                    S(K::BuffCampRespawnS, 120)});
    const Sets smite2 = join(smite1, {S(K::SpawnBuffFirstS, 180), S(K::SpawnSmallFirstS, 90), S(K::SpawnBigFirstS, 240)});
    return {kAuto,
            {"elemental", "Elemental-Moba", "waves and camps by the map and each monster's own times", ours, {}},
            {"league_2026", "League 2026 (V26.01)", "waves 0:30, every 30 s (25 s from 14:00, 20 s from 30:00); buffs 0:55, outer camps 0:55, inner camps 1:07", lol26, {}},
            {"league_2022", "League 2022-2025 (V12.22)", "waves 1:05 every 30 s; buffs and outer camps 1:30, inner camps 1:42; camps back after 2:15", lol22, {}},
            {"league_2017", "League 2017 (V7.22)", "waves 1:05; buffs and outer camps 1:30, inner camps 1:42; camps back after 2:30", lol17, {}},
            {"league_2016", "League 2016 (V6.22)", "waves 1:15; buffs and outer camps 1:37, inner camps 1:52", lol16, {}},
            {"league_2015", "League 2015 (V4.20)", "waves 1:30; every camp at 1:55; camps back after 100 s", lol15, {}},
            {"league_2013", "League 2013 (V3.10)", "waves 1:30; buffs 1:55, the other camps 2:05, back after 50 s", lol13, {}},
            {"league_2011", "League 2011 (V1.0.0.130)", "waves 1:30; buffs 1:55, the other camps 1:40, back after 50 / 60 s", lol11, {}},
            {"dota_7.42", "Dota 2 (7.42)", "creeps 1:30 (Dota's 0:00), every 30 s; every camp comes on the minute from 2:30 while its spot is empty", dota42, {}},
            {"dota_7.00", "Dota 2 (7.00)", "the same; the camps every 2 minutes", join(dota42, {S(K::DotaCampEveryS, 120)}), {}},
            {"dota_6.88", "Dota 2 (6.88)", "the same; the first camps at 2:00 (Dota's 0:30)", join(dota42, {S(K::DotaCampFirstS, 120)}), {}},
            {"smite_s11", "Smite (season 11)", "waves 1:00 every 30 s; buffs 0:10, back harpies 0:30, mid harpies 1:00; Gold Fury 5:00, Fire Giant 15:00", smite1, {}},
            {"smite2", "Smite 2", "waves 1:00; buffs 3:00, back harpies 1:30, mid harpies 4:00; Fire Giant 15:00", smite2, {}}};
}

// ---------------------------------------------------------------- minions (W Minion and its old copies, patch notes)
std::vector<PartVersion> minion_versions() {
    const Sets ours = {S(K::MinionPriority, 0), S(K::MinionAcquire, 650), S(K::MinionHelpRange, 900), S(K::MinionHelpMs, 2'000), S(K::MinionChampPct, 60),
                       S(K::MinionMelee, 0), S(K::MinionRanged, 0), S(K::MinionSiegeEvery, 0), S(K::MinionFirstSiege, 0), S(K::MinionSiege2S, 0),
                       S(K::MinionSiegeAllS, 0), S(K::MinionSuper, 1), S(K::MinionSuperAll, 1), S(K::MinionSuperReplaces, 0)};
    // V26.10: the 6-step list (no "champion hitting an allied minion"), 500 reach (1000 for a champion hurting a champion), 55 % on
    // champions (V25.S1.1); 3 melee + 3 casters, a cannon in waves 3, 6, 9 …, every 2nd wave from 14:00, every wave from 25:00; a super
    // minion instead of the cannon where the enemy inhibitor is down, 2 in every lane with all three down
    const Sets lol26 = {S(K::MinionPriority, 1), S(K::MinionAcquire, 500), S(K::MinionHelpRange, 1'000), S(K::MinionHelpMs, 2'000), S(K::MinionChampPct, 55),
                        S(K::MinionMelee, 3), S(K::MinionRanged, 3), S(K::MinionSiegeEvery, 3), S(K::MinionFirstSiege, 3), S(K::MinionSiege2S, 840),
                        S(K::MinionSiege2Every, 2), S(K::MinionSiegeAllS, 1'500), S(K::MinionSuper, 1), S(K::MinionSuperAll, 2), S(K::MinionSuperReplaces, 1)};
    // V25.S1.1 … V26.09: the 7-step list; the first cannon with wave 4; every 2nd wave from 15:00
    const Sets lol25 = join(lol26, {S(K::MinionPriority, 0), S(K::MinionFirstSiege, 4), S(K::MinionSiege2S, 900)});
    // V8.23 … V14.24: 50 % on champions; the first cannon with wave 3
    const Sets lol19 = join(lol25, {S(K::MinionChampPct, 50), S(K::MinionFirstSiege, 3)});
    // V4.20 … V8.22: 60 % on champions; every 2nd wave from 20:00, every wave from 35:00
    const Sets lol15 = join(lol19, {S(K::MinionChampPct, 60), S(K::MinionSiege2S, 1'200), S(K::MinionSiegeAllS, 2'100)});
    // 2011 … V4.19: every 3rd wave, every 2nd from 35:00, never every wave
    const Sets lol11 = join(lol15, {S(K::MinionSiege2S, 2'100), S(K::MinionSiegeAllS, 0)});
    // Dota 2 (LP-LC): 3 melee + 1 ranged every 30 s; a siege creep every 10th wave from wave 11 (5:00, 7.06), every 5th from 30:00 (7.42);
    // the closest target, but an attack on a hero pulls the creeps within 500 for 2.3 s; full damage on heroes; acquisition 500 [guess];
    // super creeps where the lane's barracks fell; denies
    const Sets dota42 = {S(K::MinionPriority, 2), S(K::MinionAcquire, 500), S(K::MinionHelpRange, 500), S(K::MinionHelpMs, 2'300), S(K::MinionChampPct, 100),
                         S(K::MinionMelee, 3), S(K::MinionRanged, 1), S(K::MinionSiegeEvery, 10), S(K::MinionFirstSiege, 11), S(K::MinionSiege2S, 1'800),
                         S(K::MinionSiege2Every, 5), S(K::MinionSiegeAllS, 0), S(K::MinionSuper, 1), S(K::MinionSuperAll, 1), S(K::MinionSuperReplaces, 0)};
    // Smite (SF-M): 3 melee + 3 archers every 30 s; a brute (our siege minion) every 3rd wave, every 2nd from 6:00, every wave from 10:30
    // (2 and 3 from 15:00 / 20:00: one here [approx]); minions take buildings, then minions, then gods, but a god hurting a god pulls them;
    // 40 % less damage to gods. Smite 2 (OB40): a brute every 3rd wave until 15:00, then in every wave
    const Sets smite1 = {S(K::MinionPriority, 3), S(K::MinionAcquire, 650), S(K::MinionHelpRange, 900), S(K::MinionHelpMs, 2'000), S(K::MinionChampPct, 60),
                         S(K::MinionMelee, 3), S(K::MinionRanged, 3), S(K::MinionSiegeEvery, 3), S(K::MinionFirstSiege, 3), S(K::MinionSiege2S, 360),
                         S(K::MinionSiege2Every, 2), S(K::MinionSiegeAllS, 630), S(K::MinionSuper, 1), S(K::MinionSuperAll, 1), S(K::MinionSuperReplaces, 0)};
    return {kAuto,
            {"elemental", "Elemental-Moba", "the 7-step target list, 650 reach; 60 % damage on champions; waves by the map", ours, {}},
            {"league_2026", "League 2026 (V26.10)", "6-step list, 500 reach; 55 % on champions; cannons every 3rd wave, every 2nd from 14:00, all from 25:00", lol26, {}},
            {"league_2025", "League 2025 (V25.S1.1)", "7-step list; 55 % on champions; first cannon in wave 4, every 2nd from 15:00, all from 25:00", lol25, {}},
            {"league_2019", "League 2019 (V8.23)", "7-step list; 50 % on champions; cannons every 3rd wave, every 2nd from 15:00, all from 25:00", lol19, {}},
            {"league_2015", "League 2015 (V4.20)", "7-step list; 60 % on champions; cannons every 3rd wave, every 2nd from 20:00, all from 35:00", lol15, {}},
            {"league_2011", "League 2011", "7-step list; 60 % on champions; cannons every 3rd wave, every 2nd from 35:00", lol11, {}},
            {"dota_7.42", "Dota 2 (7.42)", "3 melee + 1 ranged; the closest, a hero hitting a hero first (500, 2.3 s); full damage on heroes; siege every 10th wave, every 5th from 30:00",
             dota42, {{"denies", 1}}},
            {"dota_7.05", "Dota 2 (7.05)", "the same; a siege creep every 7th wave", join(dota42, {S(K::MinionSiegeEvery, 7), S(K::MinionFirstSiege, 7), S(K::MinionSiege2S, 0)}),
             {{"denies", 1}}},
            {"smite_s11", "Smite (season 11)", "3 + 3; buildings, then minions, then gods (a god hurting a god first); 40 % less on gods; a brute every 3rd wave, every wave from 10:30",
             smite1, {}},
            {"smite2", "Smite 2", "the same; a brute every 3rd wave, every wave from 15:00", join(smite1, {S(K::MinionSiege2S, 0), S(K::MinionSiegeAllS, 900)}), {}}};
}

const std::array<std::vector<PartVersion>, std::size_t(Part::Count)>& all_versions() {
    static const std::array<std::vector<PartVersion>, std::size_t(Part::Count)> v = {
        turret_versions(), fountain_versions(), nexus_versions(), homeguard_versions(), spawn_versions(), minion_versions(),
        {kAuto, {"unlimited", "No range limit", "After an autoattack starts, distance alone cannot cancel it.",
                 {S(K::AttackSwingHold, kUnlimitedSwingHold), S(K::DotaSwingHold, kUnlimitedSwingHold), S(K::SmiteSwingHold, kUnlimitedSwingHold)}, {}}},
        {kAuto, {"off", "Fixed Q", "Use the champion's default Q.", {}, {}},
                {"on", "Choose Q", "Choose a compatible Q in the draft.", {}, {}}},
        {kAuto, {"standard", "Standard page", "Use the active loadout parts.", {}, {}},
                {"classic", "5.10", "Marks, seals, glyphs, quintessences and 30 mastery points.", {}, {}},
                {"reforged", "9.22", "Two paths and three stat shards from 2019.", {}, {}},
                {"modern", "26.24", "Two paths and three stat shards from 2026.", {}, {}}}};
    return v;
}

// the active versions (by the levels' game keys), their rule values and allow lines: built once per rules change
struct Active {
    unsigned gen = 0;
    const MapDef* map = nullptr;
    std::array<int, std::size_t(Part::Count)> idx{};
    RuleValues def;
    AllowList allow;
};
const Active& active() {
    static Active c;
    if (c.gen == rules_gen() && c.map == &cur_map()) return c;
    c.gen = rules_gen(), c.map = &cur_map();
    c.def = RuleValues{}, c.allow = AllowList{};
    for (std::size_t p = 0; p < std::size_t(Part::Count); ++p) {
        const std::string id = picked_game_key(kPartGameKeys[p]);
        c.idx[p] = std::max(0, part_version_index(Part(p), id.empty() ? "auto" : id));
        const PartVersion& v = all_versions()[p][std::size_t(c.idx[p])];
        for (const PartSet& s : v.set) c.def.v[std::size_t(s.key)] = std::clamp(s.value, kRules[std::size_t(s.key)].lo, kRules[std::size_t(s.key)].hi);
        for (const auto& [name, on] : v.allow) set_allow(c.allow, name, on ? "1" : "0");
    }
    return c;
}

std::string g_lobby;
GameKeys g_lobby_keys;
std::vector<std::pair<std::string, std::string>> g_lobby_pairs;
}  // namespace

const std::vector<PartVersion>& part_versions(Part p) { return all_versions()[std::size_t(p)]; }
int part_version_index(Part p, std::string_view id) {
    const auto& v = part_versions(p);
    for (std::size_t i = 0; i < v.size(); ++i)
        if (v[i].id == id) return int(i);
    return -1;
}
const PartVersion* part_version(Part p) {
    const int i = active().idx[std::size_t(p)];
    return i > 0 ? &part_versions(p)[std::size_t(i)] : nullptr;
}
std::int32_t part_rule_default(RuleKey k) { return active().def[k]; }
const AllowList& part_allow_level() { return active().allow; }

std::vector<std::pair<std::string, std::string>> part_default_lines() {
    std::vector<std::pair<std::string, std::string>> out;
    for (std::size_t p = 0; p < std::size_t(Part::Count); ++p)
        if (const PartVersion* v = part_version(Part(p))) {
            for (const PartSet& s : v->set)
                out.push_back({std::format("rule.{}", kRules[std::size_t(s.key)].key), std::format("{:g} ({} {})", s.value / 100.0, kPartKeys[p], v->id)});
            for (const auto& [name, on] : v->allow) out.push_back({"allow." + name, std::format("{} ({} {})", on, kPartKeys[p], v->id)});
        }
    return out;
}

// ---- the lobby owner's picks
void set_lobby_parts(std::string_view text) {
    if (text == g_lobby) return;
    g_lobby = std::string(text);
    g_lobby_keys = GameKeys{}, g_lobby_pairs.clear();
    for (auto& [k, v] : rule_line_pairs(text)) {
        const int gi = game_key_index(k);
        if (gi < 0 || part_for_key(GK(gi)) == Part::Count || !set_game_key(g_lobby_keys, k, v)) continue;
        std::erase_if(g_lobby_pairs, [&](const auto& kv) { return kv.first == k; });
        g_lobby_pairs.push_back({std::move(k), std::move(v)});
    }
    rules_changed();
}
const std::string& lobby_parts() { return g_lobby; }
const GameKeys& lobby_part_keys() { return g_lobby_keys; }
const std::vector<std::pair<std::string, std::string>>& lobby_part_pairs() { return g_lobby_pairs; }

std::string lobby_part_pick(std::string_view text, Part p) {
    std::string id;
    for (const auto& [k, v] : rule_line_pairs(text))
        if (k == kPartKeys[std::size_t(p)]) id = v;
    return id;
}
std::string lobby_parts_with(std::string_view text, Part p, std::string_view id) {
    std::string out;
    for (std::size_t q = 0; q < std::size_t(Part::Count); ++q) {  // (one line a part, in the parts' order)
        const std::string v = q == std::size_t(p) ? std::string(id) : lobby_part_pick(text, Part(q));
        if (!v.empty() && v != "auto") out += std::format("{}{} {}", out.empty() ? "" : "; ", kPartKeys[q], v);
    }
    return out;
}

}  // namespace em
