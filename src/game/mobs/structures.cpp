// Structures [X-07][U-144]: spawning + turret targeting. [U-742] The turret part's rules (targets, calls for help, plates, fortification)
// and the nexus part's (does it shoot, its health and reach, the titan's heat and cleave): rule values turret.*, nexus.* (setup_parts.hpp).
#include <algorithm>
#include <format>
#include "game/match/dota_rules.hpp"
#include "game/match/layout.hpp"
#include "game/match/maps.hpp"
#include "game/champions/stat_systems.hpp"
#include "game/mobs/rules.hpp"
#include "game/world.hpp"

namespace em {

namespace {
std::int32_t cell_mid(int c) { return (c * kCellUnits + kCellUnits / 2) * kSub; }

Unit structure(UnitKind k, Team t, CellPt c, int lane, int tier) {
    Unit u;
    u.kind = k;
    u.team = t;
    u.lane = std::uint8_t(lane);
    u.tier = std::int8_t(tier);
    u.x = u.home_x = cell_mid(c.first);
    u.y = u.home_y = cell_mid(c.second);
    u.body = k == UnitKind::Nexus ? &kNexusBody : &kTowerBody;
    const bool turret = k == UnitKind::Turret;
    u.stats.health.base = k == UnitKind::Nexus ? 550'000 : k == UnitKind::Inhibitor ? 300'000 : tier == 4 ? 270'000 : 350'000;
    u.stats.attack.base = turret ? 16'000 + 2'000 * tier : k == UnitKind::Nexus ? 20'000 : 0;
    u.stats.defence.base = 6'000;
    u.stats.elemental_defence.base = 6'000;
    u.stats.range = Range::Ranged;
    u.hp = u.stats.health.total();
    u.as100 = 83;
    u.attack_range = turret || k == UnitKind::Nexus ? 680 : 0;
    u.sight = rules::kSightTurret;
    u.name = turret ? "Turret" : k == UnitKind::Inhibitor ? "Inhibitor" : "Nation Shrine";
    return u;
}
}  // namespace

// [X-07][U-144] Turrets, inhibitors, nexus turrets and the Nation Shrine for both teams.
void World::spawn_structures() {
    // [U-629] a bigger building does not shoot farther: its range (edge to edge) loses what its body grew, so the reach from its
    // centre stays as before (680 + 75 for a turret)
    // [tune-3v3] a mode's structure health by tier (match.structure_hp_pct: outer, inner, inhibitor turret, Nation Shrine turret, inhibitor,
    // Nation Shrine; the last value repeats): the old 3v3 mode's turrets had about 55 % of ours
    const auto& hp_pct = mode_rules().list(ML::StructHpPct);
    const bool scaled = mode_on(MB::Match) && !hp_pct.empty();
    const std::int32_t nexus_hp = rule_value(RuleKey::NexusHp), nexus_range = rule_value(RuleKey::NexusRange) / 100;  // [U-742] (0: the game's)
    const auto spawn_unit = [this, scaled, nexus_hp, nexus_range](Unit u) {
        const auto& m = mode_rules();
        const bool tower = u.kind == UnitKind::Turret && mode_on(MB::Match);
        const int hp = tower ? m.at(ML::TurretHp, u.tier, -1) : -1;
        if (hp == 0) return;  // A missing outer tier leaves the inner turret vulnerable.
        if (tower) {
            u.stats.attack.base = m.at(ML::TurretAd, u.tier, u.stats.attack.base / 100) * 100;
            u.stats.defence.base = m.at(ML::TurretArmor, u.tier, u.stats.defence.base / 100) * 100;
            u.stats.elemental_defence.base = m.at(ML::TurretMr, u.tier, u.stats.elemental_defence.base / 100) * 100;
            u.stats.hp_regen = m.at(ML::TurretRegen, u.tier, 0) * 100;
            u.attack_range = m.at(ML::TurretRange, u.tier, u.attack_range);
            u.sight = m.at(ML::TurretSight, u.tier, u.sight);
            if (const int ms = m.at(ML::TurretPeriodMs, u.tier, 0)) u.as100 = (100'000 + ms / 2) / ms;
        }
        if (u.kind == UnitKind::Nexus && nexus_hp > 0) u.stats.health.base = nexus_hp, u.hp = u.stats.health.total();
        if (u.kind == UnitKind::Nexus && nexus_range > 0) u.attack_range = nexus_range;
        // The circular rulesets install fixed gameplay and walking radii
        // at spawn. Only the core body grows with the building model.
        if (u.attack_range > 0 && active_hitbox_system() == StatSystem::Core)
            u.attack_range = std::max<std::int32_t>(0, u.attack_range - (body_reach(*u.body, size_pct(u)) - body_reach(*u.body, 100)));
        if (hp > 0) {
            u.stats.health.base = hp * 100;
            u.hp = u.stats.health.total();
        } else if (scaled) {
            const int row = u.kind == UnitKind::Nexus ? 6 : u.kind == UnitKind::Inhibitor ? 5 : std::clamp<int>(u.tier, 1, 4);
            u.stats.health.base = std::int32_t(std::int64_t(u.stats.health.base) * mode_rules().at(ML::StructHpPct, row, 100) / 100);
            u.hp = u.stats.health.total();
        }
        // [U-753] A short push even for a support. Friendly defences hold while the learner reads.
        if (cfg.map == kTutorialMap && u.team == Team::EarthNation) {
            u.stats.health.base /= 4;
            u.hp = u.stats.health.total();
            u.stats.attack.base /= 2;
        }
        this->spawn_unit(std::move(u));
    };
    const auto& map = cur_map();
    const int nl = int(map.lane_structs.size());
    for (int side = 0; side < 2; ++side) {
        const Team t = side == 0 ? Team::FireNation : Team::EarthNation;
        for (int lane = 0; lane < nl; ++lane) {
            const auto i = std::size_t(lane);
            const auto s = side ? map.away.lane(map.lane_structs, i) : map.lane_structs[i];
            spawn_unit(structure(UnitKind::Turret, t, s.t1, lane, 1));
            spawn_unit(structure(UnitKind::Turret, t, s.t2, lane, 2));
            if (s.t3.first >= 0) spawn_unit(structure(UnitKind::Turret, t, s.t3, lane, 3));
            spawn_unit(structure(UnitKind::Inhibitor, t, s.inhib, lane, 0));
        }
        auto guard = [&](CellPt c) { spawn_unit(structure(UnitKind::Turret, t, c, std::min(1, nl - 1), 4)); };
        if (side) map.away.each_turret(map.nexus_turrets, guard);
        else for (CellPt c : map.nexus_turrets) guard(c);
        spawn_unit(structure(UnitKind::Nexus, t, side ? map.away.core(map.nexus) : map.nexus, std::min(1, nl - 1), 5));
    }
}

void World::step_turret(Unit& u) {
    const auto& m = mode_rules();
    const bool tower = u.kind == UnitKind::Turret && mode_on(MB::Match);
    if (tower) {
        // Historical backdoor protection raises both defences before penetration.
        if (const int resist = m.at(ML::TurretBackdoorResist, u.tier, 0)) {
            const bool wave = enemy_minion_near(u, rule_value(RuleKey::TurretBackdoorRange) / 100);
            u.stats.defence.bonus = u.stats.elemental_defence.bonus = wave ? 0 : resist * 100;
        }
        if (const int growth = m.at(ML::TurretAdPerMin, u.tier, 0)) {
            const auto elapsed = now_ms - 1'000LL * m.at(ML::TurretAdFirstS, u.tier, 60);
            const int cap = m.at(ML::TurretAdCap, u.tier, 10'000) * 100;
            const auto gain = elapsed < 0 ? 0LL : (1 + elapsed / 60'000) * growth * 100;
            u.stats.attack.bonus = int(std::min<long long>(gain, std::max(0, cap - u.stats.attack.base)));
        }
        if (!m.list(ML::TurretRegen).empty() && u.hp < u.stats.health.total())
            u.hp = std::int32_t(std::min<std::int64_t>(u.stats.health.total(), u.hp + per_tick(u.stats.hp_regen, tick, cfg.tick_hz)));
    }
    unit_cast_skills(u);  // [U-546]
    if (u.kind == UnitKind::Inhibitor && !allows(Mech::SmiteStructures)) return;  // ([U-690] (sec-smite) a phoenix shoots)
    if (u.kind == UnitKind::Nexus && !rule_value(RuleKey::NexusShoots)) return;   // [U-742] League's nexus, Dota's ancient: no attack
    Unit* cur = find(u.order.target);
    const bool ok = u.order.kind == OrderKind::Attack && cur && cur->alive && targetable(*cur, u.kind == UnitKind::Turret) &&
                    (edge_gap(u, *cur) <= u.attack_range || committed_swing(u, *cur)) &&
                    visible_to(u.team, *cur);
    if (u.aggro && u.aggro_until && now_ms > u.aggro_until) u.aggro = 0;  // [U-742] a call for help that holds turret.help_ms
    Unit* ag = find(u.aggro);
    if (ag && ag->alive && targetable(*ag, u.kind == UnitKind::Turret) && edge_gap(u, *ag) <= u.attack_range && visible_to(u.team, *ag)) {
        u.order = {OrderKind::Attack, ag->id};
    } else if (!ok) {
        u.aggro = 0;
        std::uint32_t best = 0;
        std::int64_t bd = INT64_MAX;
        // [U-742] whom it takes (turret.target): 0 minions first (ours, Smite's), 1 League: summons > siege / super > melee > casters >
        // champions, 2 Dota: heroes and creeps alike, siege creeps last; then the closest
        const std::int32_t rule = rule_value(RuleKey::TurretTarget) / 100;
        const auto rank = [rule](const Unit& o) -> std::int64_t {
            const bool minion = o.kind == UnitKind::Minion;
            if (rule == 1) return o.master ? 0 : !minion ? 5 : o.mtype == MinionType::Siege || o.mtype == MinionType::Super ? 1 : o.mtype == MinionType::Melee ? 2 : 3;
            if (rule == 2) return minion && o.mtype == MinionType::Siege ? 1 : 0;
            return minion ? 0 : 1;
        };
        for (const Unit& o : units) {
            if (!o.alive || o.team == u.team || o.team == Team::Neutral || !targetable(o, u.kind == UnitKind::Turret) || o.is_structure() || o.kind == UnitKind::Inhibitor)
                continue;
            if (edge_gap(u, o) > u.attack_range || !visible_to(u.team, o)) continue;
            const std::int64_t score = rank(o) * 10'000'000 + dist2(o.ux(), o.uy(), u.ux(), u.uy());
            if (score < bd) {
                bd = score;
                best = o.id;
            }
        }
        u.order = best ? Order{OrderKind::Attack, best} : Order{};
    }
    if (u.order.kind != OrderKind::Attack) u.windup_end_ms = 0;
    if (tower && m.at(ML::TurretHelpVictim, u.tier, 0)) {
        if (!ag || u.order.target != ag->id) u.aggro = 0;
        if (u.order.target != u.windup_target) u.windup_end_ms = 0;
    }
    if (u.order.kind == OrderKind::Attack) {
        const std::int64_t was = u.attack_ready_ms;
        update_attack(u);
        // [U-742] the titan's cleave (Smite 2): each shot also hits the enemy minions round its target (nexus.cleave_pct of the attack)
        if (const std::int32_t cleave = rule_value(RuleKey::NexusCleavePct) / 100; u.attack_ready_ms != was && u.kind == UnitKind::Nexus && cleave > 0)
            if (const Unit* t = find(u.order.target)) {
                const std::int64_t r = rule_value(RuleKey::NexusCleaveR) / 100, tx = t->ux(), ty = t->uy();
                const std::int32_t hit = std::max(1, u.stats.attack.total() / 100 * cleave / 100);
                std::vector<std::uint32_t> near;
                for (const Unit& o : units)
                    if (o.alive && o.id != t->id && o.kind == UnitKind::Minion && o.team != u.team && o.team != Team::Neutral && dist2(o.ux(), o.uy(), tx, ty) <= r * r)
                        near.push_back(o.id);
                for (const std::uint32_t id : near)
                    if (Unit* o = find(id); o && o->alive) deal_damage(&u, *o, hit, SubElement::Physical, true, false);
            }
        // [sec-dota] [U-692] while the glyph is up, a turret hits several targets with each shot (rule dota.glyph_shots) [M]
        if (u.attack_ready_ms != was && u.kind == UnitKind::Turret && u.team != Team::Neutral && glyph_until[team_slot(u.team)] > now_ms) {
            int more = dota_rule(RuleKey::DotaGlyphShots) - 1;
            for (Unit& o : units)
                if (more > 0 && o.alive && o.id != u.order.target && o.team != u.team && o.team != Team::Neutral && targetable(o, u.kind == UnitKind::Turret) && !o.is_structure() &&
                    o.kind != UnitKind::Inhibitor && edge_gap(u, o) <= u.attack_range && visible_to(u.team, o))
                    fire_auto(u, o), --more;
        }
    }
}

// [U-742] the turret part's fortification: a turret of tiers 1 … turret.fortify_tiers takes turret.fortify_pct less damage until
// turret.fortify_s (League V6.9 … V25.04: from every source)
std::int32_t World::turret_fortified(const Unit& t, std::int32_t hund) const {
    const std::int64_t until = rule_value(RuleKey::TurretFortifyS) / 100, pct = rule_value(RuleKey::TurretFortifyPct) / 100;
    if (until <= 0 || pct <= 0 || now_ms >= until * 1'000 || t.tier < 1 || t.tier > rule_value(RuleKey::TurretFortifyTiers) / 100) return hund;
    return std::int32_t(std::int64_t(hund) * (100 - pct) / 100);
}

// [U-742] turret plating: a turret of tiers 1 … turret.plate_tiers has turret.plates plates; plate k breaks when k / plates of its health
// is lost (the last one with the turret) and pays turret.plate_gold, shared by the living enemy champions within turret.plate_range;
// at turret.plates_until_s they fall (no more gold)
void World::turret_plates(Unit& t) {
    const std::int32_t plates = rule_value(RuleKey::TurretPlates) / 100;
    if (plates <= 0 || t.team == Team::Neutral || t.tier < 1 || t.tier > rule_value(RuleKey::TurretPlateTiers) / 100) return;
    if (const std::int64_t until = rule_value(RuleKey::TurretPlatesUntilS) / 100; until > 0 && now_ms >= until * 1'000) return;
    const std::int64_t mx = std::max(1, t.stats.health.total()), lost = std::clamp<std::int64_t>(mx - t.hp, 0, mx);
    const int broken = int(std::min<std::int64_t>(plates, lost * plates / mx));
    const std::int64_t r = rule_value(RuleKey::TurretPlateRange) / 100;
    while (t.plates_lost < broken) {
        ++t.plates_lost;
        std::vector<Unit*> near;
        for (Unit& c : units)
            if (c.alive && c.kind == UnitKind::Champion && !c.master && c.team != t.team && c.team != Team::Neutral && dist2(c.ux(), c.uy(), t.ux(), t.uy()) <= r * r)
                near.push_back(&c);
        const std::int32_t gold = rule_value(RuleKey::TurretPlateGold) / 100;
        for (Unit* c : near) earn_gold(*c, gold / std::int32_t(near.size()));
        if (!near.empty()) add_feed(std::format("A turret plate broke: {} gold", gold));
    }
}

}  // namespace em
