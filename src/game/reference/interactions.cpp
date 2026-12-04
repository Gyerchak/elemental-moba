// [U-397] Every interaction of the systems in one list — generated from the SAME tables / constants the game uses,
// so it can never be out of date. Shown in the menu (Interactions) and written to docs/INTERACTIONS.md
// (./build/dump_content --interactions).
#include "game/reference/interactions.hpp"

#include <format>

#include "core/combos.hpp"
#include "core/elements.hpp"
#include "core/sky_effects.hpp"
#include "core/wall_rules.hpp"
#include "game/match/game_rules.hpp"
#include "game/mechanics/element_rules.hpp"
#include "game/mobs/monsters.hpp"
#include "game/mobs/rules.hpp"
#include "game/world.hpp"

namespace em {

namespace {
constexpr const auto& kSubNames = kSubElementNames;
constexpr const char* kElNames[] = {"Water", "Earth", "Fire", "Air", "None"};
const char* hit_name(WallHit h) {
    switch (h) {
        case WallHit::Stopped: return "stopped (damages the wall)";
        case WallHit::Melts: return "melts it (spent on it)";
        case WallHit::PassesOver: return "passes over";
        case WallHit::BreaksThrough: return "breaks through";
    }
    return "?";
}
}  // namespace

std::vector<std::string> interaction_lines() {
    std::vector<std::string> L;
    auto h = [&](std::string s) { L.push_back("## " + std::move(s)); };
    auto l = [&](std::string s) { L.push_back(std::move(s)); };

    // [U-640] combined abilities: the same tables the game uses (core/combos.hpp)
    h("Combined abilities: own and ally skills that meet");
    l(std::format("Skills meet when a moving skill passes through another skill's area, or when two skills hit the same champion / monster within {:.1f} s",
                  kMixWindowMs / 1000.0));
    l("Own skills combine only for Avatars and Dark Avatars (like an ally's, unless their own rules say more); every skill still deals its own damage");
    for (int lv = 0; lv < 4; ++lv)
        l(std::format("Level {:<8} + {:>2} % damage per ability in the combination (2 abilities +{} %, 3 +{} %, at most {} counted)", kMixLevelNames[std::size_t(lv)],
                      kMixLevelPct[std::size_t(lv)], mix_pct(MixLevel(lv), 2), mix_pct(MixLevel(lv), 3), kMixMax));
    for (const MixRule& r : kMixRules)
        l(std::format("{} + {} → {} ({}): {}", mix_part_english(r.parts[0]), mix_part_english(r.parts[1]), r.name, kMixLevelNames[std::size_t(r.level)],
                      kMixFx[std::size_t(r.fx)].says));
    for (const ChampionDef& c : champions())
        for (const ChampionDef::Combo& k : c.combos) {
            if (!k.meets()) continue;
            std::string parts;
            for (const MixPart& p : k.meet.parts)
                if (p.by != MixBy::None) parts += (parts.empty() ? "" : " + ") + mix_part_english(p);
            l(std::format("{}: {} → {} ({}{}{})", c.name, parts, k.meet.name.empty() ? k.skill.name : k.meet.name, k.meet.who == kMixOwn ? "own, " : "",
                          kMixLevelNames[std::size_t(k.meet.level)],
                          k.skill.kind == SkillKind::None ? "" : k.meet.outcome == 1 ? ", its skill replaces them" : ", its skill appears"));
        }
    h("Enemy skills that meet: strength = damage x edge; the stronger goes on with (1 - weaker / stronger), the weaker is gone");
    for (const ClashRule& r : kClashRules)
        l(std::format("{} vs {}: {} ({} % / {} %)", mix_part_english(r.a), mix_part_english(r.b), r.says, r.edge_a, r.edge_b));
    l("Every other pair passes each other; a skill without an element never clashes");

    h("Skills against walls (what happens when a skill meets a wall)");
    for (int s = 0; s <= int(SubElement::Physical); ++s) {
        const AttackInfo ai{.sub = SubElement(s)};
        l(std::format("{:<13} vs ice: {:<28} vs stone / metal: {}", kSubNames[s], hit_name(wall_hit(WallKind::Ice, ai)), hit_name(wall_hit(WallKind::Stone, ai))));
    }
    l("Air / fire from above (flying) pass over stone walls; water from above passes over every wall; earth stops water only partly (50 % goes on as mud)");

    h("Wall damage by element (% of the hit's damage; ice / stone / metal)");
    for (int s = 0; s <= int(SubElement::Physical); ++s)
        l(std::format("{:<13} ice {:>3} %   stone {:>3} %   metal {:>3} %", kSubNames[s], wall_effect_pct(Wall::Ice, SubElement(s)),
                      wall_effect_pct(Wall::Stone, SubElement(s)), wall_effect_pct(Wall::Metal, SubElement(s))));

    h("Walls (the standard)");
    l(std::format("Skill walls: segments {} units long, {} / {} / {} thick, 1 or 2 levels high; HP per segment {} (ice {}, metal {}); a segment falls as a whole",
                  kWallSegLen, kWallThickStep, kWallThickStep * 2, kWallThickStep * 3, kWallSegHp, kIceWallSegHp, kMetalSegHp));
    l("A unit whose whole body fits on a rising segment is lifted on top: level 1 = it can walk off, level 2 = trapped without mobility");
    l(std::format("Metal walls: one thin segment by default; lightning within {} units bends towards them and hits everything within {} units of the struck piece",
                  kMetalPull, kMetalSplash));
    l(std::format("Single cells (map rocks, lava rocks, thrown rocks): ice {} / stone {} / metal {} HP; map rocks × {} % and grow back after {} s",
                  wall_max_hp(Wall::Ice), wall_max_hp(Wall::Stone), wall_max_hp(Wall::Metal), elements::kNaturalWallHpPct, elements::kNaturalRockRegrowMs / 1000));
    l(std::format("Lava on the ground melts walls next to it every {} ms: stone {}, ice {}, metal {} HP; touching ice halves the lava's rest time once; {} % of lava cells cool into a rock",
                  elements::kLavaMeltMs, elements::kLavaMeltStone, elements::kLavaMeltIce, elements::kLavaMeltMetal, elements::kLavaRockPct));
    l("Thrown earth / lava bolts leave a small rock where they land; earth bolts / waves can lift a chosen rock first (click the rock, then the target): +25 % range, +20 % damage");
    l("Lifted stones (boulders) block walking like walls; Stone Push throws anyone's lifted stone");
    l("Some autoattacks hit walls (right click on a wall) — per champion");

    h("Water");
    l(std::format("Wet lasts {} s ({} s for waterbenders); a wet unit cannot catch fire; the first fire hit on a wet unit −{} % and dries it",
                  elements::kWetMs / 1000, elements::kWetWaterbenderMs / 1000, elements::kWetVsFirePct));
    l(std::format("Water on lava cools it into stone and makes steam ({} s); Heat Draw turns steam into puddles ({} s) and gives {} fuel",
                  elements::kSteamMs / 1000, elements::kPuddleMs / 1000, elements::kHeatDrawFuel / 100));
    l("Ice through steam freezes it into an ice patch; ice patches slow");  // ([U-674])
    l(std::format("Water skills from a source (river, sea, glacier, puddle, ice patch, snow cloud, ice wall) cost no carried water; chosen source: +{} % range, +{} % damage",
                  elements::kSourceRangePct - 100, elements::kWaterSourceBonusPct));
    l("Ice and water are both water: a water skill draws from whichever source is there; it stays what it is (an ice skill makes ice, a water skill water)");  // [U-674]
    l(std::format("Ice walls cost more water than a bender carries → need a source; an ice wall used as a source loses {} HP; the Avatar carries {} water ({} per skill)",
                  elements::kIceWallMeltPerUse, elements::kAvatarWaterMax / 100, elements::kAvatarWaterCost / 100));
    l("Moving water (Draw Stream…): the water is taken from the source (a river dries for a while, a puddle moves) and lies at the target as a new source");
    l("Swimming: no spells (only water mobility); freezing / slowing CC on a swimmer lasts 50 % longer; ice on a swimmer = an icing stun");

    h("Lightning");
    l("Lightning chains through connected shallow water; a redirect window sends incoming lightning to the cursor — also lightning thrown by an ALLY");
    l("Metal walls attract lightning (see Walls)");

    h("Sky (day, moon, comet, eclipse, alignment)");
    for (int pct : {0, 50, 100})
        l(std::format("Moon phase {:>3} %: water power +{:.1f} %", pct, moon_power_pm(pct) / 10.0));
    l(std::format("Full moon: water ranges / sizes +{} % (water autoattacks too), cooldowns × 0.{}", kFullMoonSizePct, kFullMoonCdPct));
    l(std::format("Comet = {} × full moon for fire: power +{} %, sizes +{} %, cooldowns × 0.{}, unlimited fuel", kCometMoonFactor,
                  kCometMoonFactor * moon_power_pm(100) / 10, kCometMoonFactor * kFullMoonSizePct, 100 - kCometMoonFactor * (100 - kFullMoonCdPct)));
    l("Solar eclipse: fire loses power towards the middle and is muted in the middle; planetary alignment: every bender's magic +25 % power / size / duration");
    l("Day: fire +5 % power, fuel regenerates faster towards noon; night: shorter sight (by the moon's light)");

    h("Crowd control and fights");
    l(std::format("Displacement (knock) = CC: the unit is held for distance / {} units per s", World::kKnockSpeed));
    l("Everybody collides with everybody (allies, minions, monsters); spirits, ghost items and mist form pass through");
    l(std::format("Champion kill: bounty {} gold (+{} per kill in a row, max {}; −{} per death in a row, min {}); assisters share {} %; XP {} + {} × level, shared nearby",
                  rules::kBaseBounty, rules::kBountyPerKill, rules::kMaxBounty, rules::kBountyPerDeath, rules::kMinBounty, rules::kAssistGoldPct,
                  rules::champion_kill_xp(0), rules::champion_kill_xp(1) - rules::champion_kill_xp(0)));
    l("A champion who hit the victim in the last 10 s gets the kill even when a turret / minion / monster lands the last hit");

    h("Sleep, charm, taunt, fear, grapples and pins");
    l("The same effect again on a unit follows the skill's rule: keeps the longer time (usual), adds the times together, or starts the time again");
    l("Sleep: first drowsy (slowed), then asleep; asleep cannot act; a hit wakes it and is stronger; a burn does not wake it");
    l("Charm: walks to the one who charmed it. Taunt: walks to the one who taunted it and attacks it. Fear: runs away from the source. Terrify: runs around in panic");
    l("A grapple is a projectile that catches the first wall or unit: it pulls you there, pulls the unit to you, or both meet halfway");
    l("A pin throws the target into a wall close by (airborne on the way), then the effect starts; without a wall nearby it does nothing");
    l("Structures, bosses and debuff immune units are not moved by grapples or pins; a grapple that meets them pulls only you, if it is one that pulls you");

    h("Stone: walls that move, dents, rocks that collide");
    l("Stone Push on a stone or metal wall: when no lifted stone is in reach, the whole wall slides away from the bender");
    l("Sinkhole: the ground sinks 2 levels in the middle and 1 at the edge for 3 s: out of the middle only with a mobility skill");
    l("Thrown rocks collide: the bigger goes on, smaller and weaker, the other breaks");

    h("Mud and the heat of fire");
    l(std::format("Mud lasts {} s; it is a water source at {} % strength and it counts as earth; fire or lava on it makes it normal ground at once",
                  elements::kMudMs / 1000, elements::kMudWaterPct));
    l(std::format("Fire leaves embers that glow for {:.1f} s and fade", elements::kFireEmberMs / 1000.0));
    for (const HeatLevel& hl : kHeat)
        l(std::format("{:<12} damage {:>3} %   speed {:>3} %   burn {:>3} %   light {:>3} %   melts ice {:>3} %", hl.name, hl.dmg_pct, hl.speed_pct, hl.burn_pct, hl.light_pct, hl.melt_pct));
    l("White fire and hotter turns water on the ground into steam and melts ice patches; the sweet spot of a skill may burn at its own heat");

    // [U-741] the stages of a tree on fire, from the numbers the game uses (game/mechanics/terrain.cpp: burn_cell, ignite_tree)
    h("Trees and fire (every tree goes through the same stages)");
    const auto sec = [](RuleKey k) { return double(rule_value(k)) / 100'000.0; };  // (rule values: ms x 100)
    const double regrow = sec(RuleKey::TreeRegrowMs), young = regrow * elements::kTreeYoungPct / 100.0;
    l(std::format("1. Catching ({:.1f} s): fire touching a tree (a fire or lava skill's path or area) sets embers in its crown", elements::kTreeCatchMs / 1000.0));
    l("   Its leaves stay on: it still blocks paths and sight. Water, ice or mud on it now: no fire at all");
    l(std::format("2. Burning ({:.1f} s): its leaves are gone (seen through); the bare trunk stands in flames, smoke and light", sec(RuleKey::TreeBurnMs)));
    l("   It still blocks walkers and skills; firebenders can draw fire from it; more fire on it changes nothing");
    l(std::format("   Put out by water, ice or mud: the bare trunk keeps standing and its leaves grow back after {:.0f} s", sec(RuleKey::TreeLeavesMs)));
    l(std::format("3. Burnt ({:.0f} s): not put out, it falls into a charred stump, walked and seen through", regrow - young));
    l(std::format("4. Regrowing ({:.0f} s): a young tree, walked and seen through; then the whole tree stands again", young));
    l(std::format("   The whole tree is back {:.0f} s after it fell; whoever stands there is moved aside", regrow));
    l("Spreading: a standing tree between two burning trees (in a row or a column) catches; fire never jumps by chance");
    l("Lava burns a tree down at once (no catching or burning); a skill that breaks trees breaks a standing or burning one at once");
    l("   Both then regrow as in 3 and 4");
    l(std::format("A bush burns or is cut at once and grows back after {} s", elements::kBushRegrowMs / 1000));
    l("Custom games can change the times (rules tree_burn_ms, tree_leaves_ms, tree_regrow_ms); the catching time is fixed");

    h("Jungle");
    for (const MonsterDef& m : kMonsters)
        l(std::format("{:<18} {:>6} HP  {:>4} gold  {:>4} XP  respawn {:>3} s{}{}{}", m.name, m.hp / 100, m.gold, m.xp, m.respawn_ms / 1000,
                      m.spirit ? "  spirit (passes through units)" : "", m.buff == JungleBuff::Ember ? "  → Ember buff" : m.buff == JungleBuff::Wisdom ? "  → Wisdom buff" : "",
                      m.team_reward == TeamReward::LionTurtleStack ? std::format("  → team +{} % power per stack", m.team_value)
                      : m.team_reward == TeamReward::DragonGold    ? std::format("  → {} gold for every team champion", m.team_value)
                      : m.team_reward == TeamReward::FaceSteal     ? std::string("  → steals a skill from a killer")
                                                                   : std::string()));
    l("Every respawn: +hp_growth % HP, +attack_growth % attack, more gold and XP (per monster in monsters.hpp)");

    h("Travel companions (recall)");
    l(std::format("The chosen animal runs from the base at {} units/s, carries the champion home at the same speed; it cannot be stopped or cancelled; the rider can be hit",
                  kCompanionSpeed));
    return L;
}

bool part_fits_skill(const MixPart& p, const SkillDef& d, int slot) {
    switch (p.by) {
        case MixBy::Element: case MixBy::Sub: return part_fits_sub(p, d.sub);
        case MixBy::Kind: return d.kind == SkillKind(p.value);
        case MixBy::Skill: return !d.name.empty() && d.name == p.skill;
        case MixBy::Key: return slot >= 0 && p.value == slot;
        case MixBy::None: return false;
    }
    return false;
}

std::vector<MixMatch> mix_partners(const SkillDef& d, const ChampionDef* c, int slot) {
    std::vector<MixMatch> out;
    const auto take = [&](const MixRule& r, int combo) {
        for (std::size_t i = 0; i < r.parts.size(); ++i)
            if (part_fits_skill(r.parts[i], d, combo >= 0 ? slot : -1)) {
                MixMatch m{&r, combo, {}};
                for (std::size_t k = 0; k < r.parts.size(); ++k)
                    if (k != i && r.parts[k].by != MixBy::None) m.with.push_back(r.parts[k]);
                out.push_back(std::move(m));
                return;
            }
    };
    if (c)
        for (std::size_t k = 0; k < c->combos.size(); ++k)
            if (c->combos[k].meets()) take(c->combos[k].meet, int(k));
    for (const MixRule& r : kMixRules) take(r, -1);
    return out;
}

std::string mix_part_english(const MixPart& p) {
    switch (p.by) {
        case MixBy::Element: return p.value < 4 ? kElNames[p.value] : "?";
        case MixBy::Sub: return std::string(p.value < std::size(kSubNames) ? kSubNames[p.value] : std::string_view("?"));
        case MixBy::Kind: return std::format("any {}", p.value < std::size(kSkillKindNames) ? kSkillKindNames[p.value] : std::string_view("?"));
        case MixBy::Skill: return std::string(p.skill);
        case MixBy::Key: return std::format("key {}", p.value < 9 ? "PQWERTYFG"[p.value] : '?');
        case MixBy::None: break;
    }
    return "-";
}

}  // namespace em
