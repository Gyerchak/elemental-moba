// Structures [X-07][U-144]: spawning + turret targeting.
#include <algorithm>
#include "game/match/dota_rules.hpp"
#include "game/match/layout.hpp"
#include "game/match/maps.hpp"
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
    const auto spawn_unit = [this, scaled](Unit u) {
        if (u.attack_range > 0) u.attack_range = std::max<std::int32_t>(0, u.attack_range - (body_reach(*u.body, size_pct(u)) - body_reach(*u.body, 100)));
        if (scaled) {
            const int row = u.kind == UnitKind::Nexus ? 6 : u.kind == UnitKind::Inhibitor ? 5 : std::clamp<int>(u.tier, 1, 4);
            u.stats.health.base = std::int32_t(std::int64_t(u.stats.health.base) * mode_rules().at(ML::StructHpPct, row, 100) / 100);
            u.hp = u.stats.health.total();
        }
        this->spawn_unit(std::move(u));
    };
    for (int side = 0; side < 2; ++side) {
        const Team t = side == 0 ? Team::FireNation : Team::EarthNation;
        auto P = [&](CellPt c) { return side == 0 ? c : mirror(c); };
        const int nl = int(cur_map().lane_structs.size());
        for (int lane = 0; lane < nl; ++lane) {
            // Earth's lane L is the mirror of Fire's lane (lanes − 1 − L) [U-420]
            const LaneStructs& s = cur_map().lane_structs[std::size_t(side == 0 ? lane : nl - 1 - lane)];
            spawn_unit(structure(UnitKind::Turret, t, P(s.t1), lane, 1));
            spawn_unit(structure(UnitKind::Turret, t, P(s.t2), lane, 2));
            if (s.t3.first >= 0) spawn_unit(structure(UnitKind::Turret, t, P(s.t3), lane, 3));  // small maps: 2 per lane
            spawn_unit(structure(UnitKind::Inhibitor, t, P(s.inhib), lane, 0));
        }
        for (CellPt c : cur_map().nexus_turrets) spawn_unit(structure(UnitKind::Turret, t, P(c), std::min(1, nl - 1), 4));
        spawn_unit(structure(UnitKind::Nexus, t, P(cur_map().nexus), std::min(1, nl - 1), 5));
    }
}

void World::step_turret(Unit& u) {
    unit_cast_skills(u);  // [U-546]
    if (u.kind == UnitKind::Inhibitor && !allows(Mech::SmiteStructures)) return;  // ([U-690] (sec-smite) a phoenix shoots)
    Unit* cur = find(u.order.target);
    const bool ok = u.order.kind == OrderKind::Attack && cur && cur->alive && targetable(*cur) && edge_gap(u, *cur) <= u.attack_range &&
                    visible_to(u.team, *cur);
    Unit* ag = find(u.aggro);
    if (ag && ag->alive && targetable(*ag) && edge_gap(u, *ag) <= u.attack_range && visible_to(u.team, *ag)) {
        u.order = {OrderKind::Attack, ag->id};
    } else if (!ok) {
        u.aggro = 0;
        std::uint32_t best = 0;
        std::int64_t bd = INT64_MAX;
        for (const Unit& o : units) {
            if (!o.alive || o.team == u.team || o.team == Team::Neutral || !targetable(o) || o.is_structure() || o.kind == UnitKind::Inhibitor)
                continue;
            if (edge_gap(u, o) > u.attack_range || !visible_to(u.team, o)) continue;
            const std::int64_t score = (o.kind == UnitKind::Minion ? 0 : 1) * 10'000'000 + dist2(o.ux(), o.uy(), u.ux(), u.uy());
            if (score < bd) {
                bd = score;
                best = o.id;
            }
        }
        u.order = best ? Order{OrderKind::Attack, best} : Order{};
    }
    if (u.order.kind == OrderKind::Attack) {
        const std::int64_t was = u.attack_ready_ms;
        update_attack(u);
        // [sec-dota] [U-692] while the glyph is up, a turret hits several targets with each shot (rule dota.glyph_shots) [M]
        if (u.attack_ready_ms != was && u.kind == UnitKind::Turret && u.team != Team::Neutral && glyph_until[std::size_t(u.team) & 1] > now_ms) {
            int more = dota_rule(RuleKey::DotaGlyphShots) - 1;
            for (Unit& o : units)
                if (more > 0 && o.alive && o.id != u.order.target && o.team != u.team && o.team != Team::Neutral && targetable(o) && !o.is_structure() &&
                    o.kind != UnitKind::Inhibitor && edge_gap(u, o) <= u.attack_range && visible_to(u.team, o))
                    fire_auto(u, o), --more;
        }
    }
}

}  // namespace em
