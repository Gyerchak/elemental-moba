// Match flow [X-07][X-08][X-12]: setup, wave timer, passive gold, respawns of inhibitors / monsters.
#include <format>
#include <algorithm>
#include "game/match/layout.hpp"
#include "game/world.hpp"
#include "game/match/maps.hpp"

namespace em {

void World::setup_match(bool legacy_epics) {
    const bool rules = mode_on(MB::Match);  // [U-691] [sec-modes] a mode without buildings / jungle (Dominion, Arena)
    if (!rules || mode_rules()[MK::Structures]) spawn_structures();
    smite_structures_made();  // [U-690] (sec-smite) phoenixes shoot, the titan
    if (!rules || mode_rules()[MK::Jungle]) spawn_jungle(legacy_epics);
}

// [U-742] the time to the next wave: the spawns part's by the match time (spawns.wave_every_s; from spawns.wave2_s / wave3_s their own),
// else the map's
std::int64_t World::wave_period_ms() const {
    using K = RuleKey;
    std::int64_t every = rule_value(K::SpawnWaveEveryS) / 100 * 1'000;
    for (const auto& [from, own] : {std::pair{K::SpawnWave2S, K::SpawnWave2EveryS}, std::pair{K::SpawnWave3S, K::SpawnWave3EveryS}})
        if (const std::int64_t at = rule_value(from) / 100 * 1'000, e = rule_value(own) / 100 * 1'000; at > 0 && e > 0 && now_ms >= at) every = e;
    return every > 0 ? every : cur_map().minions.period_ms;
}

void World::step_match() {
    // [U-296] the planetary alignment awakens every non-bender (once): Q W E R become a bender's set
    if (sky.real_ms >= WorldClock::kAlignStartMs)
        for (Unit& u : units) {
            if (u.kind != UnitKind::Champion || u.awakened != 255) continue;
            const ChampionDef& c = champions()[std::size_t(u.champ)];
            if (c.element != Element::None) continue;
            const Element el = awaken_element_for(c, u.stat_dmg_from_champs);
            u.awakened = std::uint8_t(el);
            u.stance_el = std::uint8_t(el);
            for (int s = 0; s <= 4; ++s) u.base_set[std::size_t(s)] = u.skill[std::size_t(s)];  // [U-448] the physical stance
            for (int s = 1; s <= 4; ++s)
                if (const SkillDef* d = awakened_skill(c, el, s)) u.skill[std::size_t(s)] = d;  // ranks carry over
            add_feed(std::format("{} awakens as a {}bender! (Stance key: switch the whole set between the elements)", u.name, element_name(el)));
            announce(AnnounceKind::Awakened, u.id, std::uint32_t(el), u.team);
        }
    if (now_ms >= next_wave_ms) {
        if (!(mode_on(MB::Match) && !mode_rules()[MK::Minions]) && !modes.sudden) spawn_wave();  // ([sec-modes] match.minions, sudden death)
        next_wave_ms += wave_period_ms();  // [U-420] the map's minion config ([U-742] or the spawns part's)
    }
    // passive gold ~2 / s from 1:50 [X-11]: [U-691] [sec-modes] now the default numbers of the mode economy ([sec-dota] Dota-like: gold
    // per minute from 0:00 instead, dota_economy.cpp; [merge] the Economy block is core, so it is on in every match: Dota-like wins)
    if (allows(Mech::DotaEconomy)) dota_passive_gold();
    step_mode_economy();
    // inhibitors respawn; monsters respawn at home
    for (Unit& u : units) {
        if (u.alive || u.respawn_ms == 0 || now_ms < u.respawn_ms || u.obj) continue;  // ([U-689] [sec-epic] objectives: lol_objectives.cpp)
        if (u.kind == UnitKind::Inhibitor || u.kind == UnitKind::Monster || u.kind == UnitKind::Boss) {
            if (u.kind == UnitKind::Inhibitor) structure_cells_changed(u);  // ([final-sim] only its cells are built again)
            u.alive = true;
            if (u.mob >= 0) apply_monster_growth(u);  // [U-365]
            u.hp = u.stats.health.total();
            smite_respawned(u);  // [U-690] (sec-smite) a phoenix comes back at 25 %
            u.x = u.home_x;
            u.y = u.home_y;
            u.st.clear();
            u.order = {};
            u.aggro = 0;
        }
    }
    // [U-742] the nexus part's regeneration: nexus.regen health a second, with nexus.regen_ms only when nothing hurt it that long
    if (const std::int32_t back = rule_value(RuleKey::NexusRegen); back > 0 && tick % cfg.tick_hz == 0)
        for (Unit& n : units)
            if (n.kind == UnitKind::Nexus && n.alive && now_ms - n.last_hurt_ms >= rule_value(RuleKey::NexusRegenMs) / 100)
                n.hp = std::min(n.stats.health.total(), n.hp + back);
    // Spirit Flask revive window ends
}

}  // namespace em
