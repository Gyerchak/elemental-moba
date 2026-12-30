// Jungle monsters [U-82][U-147][X-55][X-97]: camps and behaviour.
#include <algorithm>
#include "game/match/layout.hpp"
#include "game/match/maps.hpp"
#include "game/mobs/monsters.hpp"
#include "game/mobs/rules.hpp"
#include "game/mobs/unit_tweaks.hpp"
#include "game/world.hpp"

namespace em {

namespace {
std::int32_t cell_mid(int c) { return (c * kCellUnits + kCellUnits / 2) * kSub; }
bool camp_visible(const Unit& target, std::int64_t now) {
    return target.vanish_until <= now && (!target.st.has(StatusKind::Invisible) || target.st.has(StatusKind::Revealed));
}
}  // namespace

// [U-308] a monster from the table (game/mobs/monsters.hpp) at a camp
Unit World::make_monster(std::string_view name, std::int32_t x_sub, std::int32_t y_sub) {
    int mi = smite_mob(name);  // [U-693] (sec-smite) the row of this era (a name may have several)
    if (mi < 0) mi = monster_index(name);
    const MonsterDef& d = kMonsters[std::size_t(std::max(0, mi))];
    Unit m;
    m.kind = d.boss ? UnitKind::Boss : UnitKind::Monster;
    m.team = Team::Neutral;
    m.mob = std::int8_t(mi);
    m.name = std::string(d.name);
    m.body = d.body;
    m.aggressive = d.aggressive;
    if (d.spirit) m.collide &= std::uint8_t(~kCollUnit);  // [U-367] spirits pass through units
    m.x = m.home_x = x_sub;
    m.y = m.home_y = y_sub;
    m.stats.health.base = d.hp;
    m.stats.attack.base = d.attack;
    m.stats.defence.base = d.defence;
    m.stats.elemental_defence.base = d.elemental_defence;
    m.stats.move_speed.base = d.move_speed;
    m.stats.turn_rate.base = d.boss ? 300 : 400;
    m.stats.range = d.range;
    m.stats.model_size = d.model_size;
    m.hp = m.stats.health.total();
    m.as100 = d.attack_speed;
    m.attack_range = d.attack_range;
    m.sight = d.sight;
    return m;
}

// [U-365] every respawn: + hp_growth_pct / attack_growth_pct of the base (deaths = how often it was killed)
void World::apply_monster_growth(Unit& m) {
    if (m.mob < 0) return;
    const MonsterDef& d = kMonsters[std::size_t(m.mob)];
    if (d.dota) return dota_monster_stats(m);  // [sec-dota] [U-692] the Colossus / an Idol: its numbers from the dota.* rules (dota_world.cpp)
    m.stats.health.base = d.hp + std::int32_t(std::int64_t(d.hp) * d.hp_growth_pct * m.deaths / 100);
    m.stats.attack.base = d.attack + std::int32_t(std::int64_t(d.attack) * d.attack_growth_pct * m.deaths / 100);
    if (d.hp_at_18 || d.attack_at_18) {
        m.level = std::clamp(average_level(), 1, 18);
        const auto scale = [&](int base, int end) {
            return base + std::int32_t((std::int64_t(end) - base) * (m.level - 1) / 17);
        };
        if (d.hp_at_18) m.stats.health.base = scale(d.hp, d.hp_at_18);
        if (d.attack_at_18) m.stats.attack.base = scale(d.attack, d.attack_at_18);
    }
    if (const UnitTweak* t = tweak_of(m.name)) {  // [U-546]
        m.stats.health.base = std::int32_t(std::int64_t(m.stats.health.base) * t->hp / 100);
        m.stats.attack.base = std::int32_t(std::int64_t(m.stats.attack.base) * t->attack / 100);
    }
    smite_monster_stats(m);  // [U-690] (sec-smite) Smite monsters grow with the match minute
}

// [U-546] set like a champion by the game version: the numbers, the body, the skills
void World::apply_unit_tweak(Unit& u) {
    static constexpr const char* kMinion[] = {"Melee Minion", "Ranged Minion", "Siege Minion", "Super Minion"};
    const UnitTweak* t = tweak_of(u.kind == UnitKind::Minion ? std::string(kMinion[std::min<int>(int(u.mtype), 3)]) : u.name);
    if (!t) return;
    auto pct = [](std::int32_t& v, int p) { v = std::int32_t(std::int64_t(v) * p / 100); };
    pct(u.stats.health.base, t->hp), pct(u.stats.attack.base, t->attack), pct(u.stats.defence.base, t->defence), pct(u.stats.elemental_defence.base, t->elemental_defence);
    pct(u.stats.move_speed.base, t->move_speed), pct(u.as100, t->attack_speed), pct(u.attack_range, t->attack_range);
    u.stats.model_size += (t->size - 100) * 100;
    if (t->body) u.body = t->body;
    u.hp = u.stats.health.total();
    pct(u.sight, t->sight);                                // [U-698] behaviour (map data, the version over it)
    if (t->aggressive >= 0) u.aggressive = t->aggressive != 0;
    if (t->collision > 0) u.collision_pct = std::uint8_t(t->collision), u.size_tick = ~0ull;  // [U-761] (its sizes again)
    if (t->post_mit_dealt) u.stats.post_mit_dealt = t->post_mit_dealt * 100;  // [U-764] (% → 100 = 1 %)
    if (t->post_mit_taken) u.stats.post_mit_taken = t->post_mit_taken * 100;
    if (t->post_mit_block) u.stats.post_mit_block = t->post_mit_block * 100;  // (points → hundredths)
    u.st.set_own(t->stack);  // [U-739] how effects stack on it
    u.stats.resource = ResourceKind::None;  // (its skills cost nothing)
    static constexpr Slot kSlots[] = {Slot::W, Slot::E, Slot::R};
    for (std::size_t i = 0; i < t->skills.size(); ++i)
        if (const SkillDef* d = t->skills[i]) {
            u.skill[std::size_t(kSlots[i])] = d;
            u.ab[std::size_t(kSlots[i])].rank = 1;
            u.casts = true;
        }
}

// [U-546] a bot like the others: what is ready goes at the nearest enemy it can reach
void World::unit_cast_skills(Unit& u) {
    if (!u.casts || !u.alive || u.casting || now_ms < u.next_cast_scan_ms) return;
    u.next_cast_scan_ms = now_ms + 250;
    if (!u.st.can_cast()) return;
    const ChampId keep = u.champ;
    u.champ = 0;  // (the casting rules read a champion's table: their champion-only parts ask for the kind first)
    for (Slot s : {Slot::R, Slot::E, Slot::W}) {
        const SkillDef* d = u.skill[std::size_t(s)];
        if (!d || !can_cast_now(u, s)) continue;
        const ResolvedAbility r = resolved(u, s);
        const std::int64_t reach = std::max<std::int64_t>(120, std::int64_t(r.range) + r.radius);
        const Unit* best = nullptr;
        std::int64_t bd = reach * reach;
        for (const Unit& o : units) {
            if (!o.alive || o.team == u.team || !targetable(o) || !visible_to(u.team, o)) continue;
            if (u.team == Team::Neutral && (o.id != u.aggro)) continue;  // a monster only at who it fights
            if (o.team == Team::Neutral && u.team != Team::Neutral) continue;
            if (const std::int64_t dd = dist2(o.ux(), o.uy(), u.ux(), u.uy()); dd <= bd) bd = dd, best = &o;
        }
        if (!best) continue;
        start_cast(u, {OrderKind::Cast, best->id, best->ux(), best->uy(), std::uint8_t(s)});
        if (u.casting) finish_cast(u);
        break;
    }
    u.champ = keep;
}

// [U-82][U-147] Jungle: passive spirits / animals, aggressive camps [X-97], the Face Stealer [X-55].
void World::spawn_jungle(bool legacy_epics) {
    smite_spawn_jungle();  // [U-690] (sec-smite) the Smite section's jungle, pots, sites, teleporters (smite_objectives.cpp) …
    const bool own = !smite_jungle();  // … which replaces the map's own camps, buff camps and epic monsters
    // On maps with grouped camps a mirrored spot exactly on a camp marker supplies its leader.
    // Spawn leaders first, independent of file order, so followers cannot become the leash anchor.
    std::vector<const MonsterSpot*> leaders;
    if (own && mode_on(MB::Match) && mode_rules()[MK::CampRadius]) {
        for (const MonsterSpot& s : cur_map().spots)
            if (s.mirrored && std::ranges::find(cur_map().camps, s.cell) != cur_map().camps.end() &&
                std::ranges::find(leaders, s.cell, &MonsterSpot::cell) == leaders.end()) leaders.push_back(&s);
    }
    for (int side = 0; side < 2 && own; ++side) {
        auto P = [&](CellPt c) { return side == 0 ? c : opposite_camp(c); };
        for (std::size_t i = 0; i < cur_map().camps.size(); ++i) {  // [U-82] jungle spirits and animals
            const CellPt c = P(cur_map().camps[i]);
            const auto leader = std::ranges::find(leaders, cur_map().camps[i], &MonsterSpot::cell);
            const std::string_view name = leader != leaders.end() ? (*leader)->monster : i % 2 ? "Spirit Wolf" : "Wandering Spirit";
            spawn_unit(make_monster(name, cell_mid(c.first), cell_mid(c.second)));
        }
        // [X-97] aggressive jungle: cursed spirit (ranged curse), angry beast (body-blocks [X-96]), bandit pair
        for (std::size_t i = 0; i < cur_map().aggro_camps.size(); ++i) {
            const CellPt c = P(cur_map().aggro_camps[i]);
            if (i == 2) {
                spawn_unit(make_monster("Bandit", cell_mid(c.first), cell_mid(c.second)));
                spawn_unit(make_monster("Bandit Archer", cell_mid(c.first) + 50 * kSub, cell_mid(c.second)));
            } else {
                // ([sec-roles] [U-693] the Spirit Stone era of the League jungle: the old Wight stands at the cursed spirit's camp)
                const bool wight = i == 0 && allows(Mech::JungleRules) && lol::era(RuleKey::LolJungleItemEra) == 4;
                spawn_unit(make_monster(wight ? "Wight" : i == 0 ? "Cursed Spirit" : "Angry Beast", cell_mid(c.first), cell_mid(c.second)));
            }
        }
    }
    for (int side = 0; side < 2 && own; ++side)  // [U-366] buff camps
        for (std::size_t i = 0; i < cur_map().buff_camps.size(); ++i) {
            const CellPt c = side == 0 ? cur_map().buff_camps[i] : opposite_camp(cur_map().buff_camps[i]);
            spawn_unit(make_monster(i == 0 ? "Platypus Bear" : "Knowledge Seeker", cell_mid(c.first), cell_mid(c.second)));
        }
    for (CellPt c : cur_map().dark_spirits)  // [U-401] dark spirits at both portals
        for (CellPt p : {c, mirror(c)}) spawn_unit(make_monster("Dark Spirit", cell_mid(p.first), cell_mid(p.second)));
    // [X-55][U-364][U-404][U-420] the map's epic monsters (some appear later: first_spawn_ms)
    obj_setup();  // [U-689] [sec-epic] the League-like objectives on the map's slots (their pits: no map epic there)
    // ([U-690] (sec-smite) not where the Smite jungle replaces it; [U-695] the map's aegis boss not where the Ancient Colossus has its pits:
    // the Dota-like section's Roshan takes its place)
    const bool colossus = allows(Mech::RoshanPits) && !cur_map().dota.roshan_pits.empty();
    if (own) for (const EpicSpot& e : cur_map().epics) {
        const bool main = !legacy_epics && cfg.ruleset == 0 && cfg.preset == 0 && cur_map().id == "elemental_world" && e.monster == "Face Stealer";
        const std::string_view name = main ? std::string_view("Korg") : std::string_view(e.monster);
        const int mi = monster_index(name);
        if (!obj_takes(e.cell) && !(colossus && mi >= 0 && kMonsters[std::size_t(mi)].aegis))
            spawn_unit(make_monster(name, cell_mid(e.cell.first), cell_mid(e.cell.second)));
    }
    for (const MonsterSpot& s : cur_map().spots) {  // [U-518] an own map's monsters
        if (std::ranges::find(leaders, &s) != leaders.end()) continue;
        spawn_unit(make_monster(s.monster, cell_mid(s.cell.first), cell_mid(s.cell.second)));
        if (s.mirrored) {
            const auto c = opposite_camp(s.cell);
            spawn_unit(make_monster(s.monster, cell_mid(c.first), cell_mid(c.second)));
        }
    }
    // ([tune-3v3] a mode's first spawn of the camps: match.camps_first_ms; the epic monsters keep their own)
    const std::int64_t camps_first = mode_on(MB::Match) ? mode_rules()[MK::CampsFirstMs] : 0;
    for (Unit& u : units)
        if (u.mob >= 0 && u.alive && u.respawn_ms == 0) {
            std::int64_t first = camps_first > 0 && u.kind == UnitKind::Monster && !u.obj ? camps_first : kMonsters[std::size_t(u.mob)].first_spawn_ms;
            if (const std::int64_t part = camp_time_s(u, true); part > 0) first = part * 1'000;  // [U-742] the spawns part's
            if (first > 0) {
                u.alive = false;
                u.respawn_ms = first;
            }
        }
}

// [U-742] the spawns part: a camp's first spawn and its respawn by its kind (s; 0 = the monster's own): the buff camps, the aggressive
// camps (League's inner camps), the other camps (League's outer camps); never a boss, an objective, a Dota-like or a Smite-like monster
// (the Smite-like jungle: its own rule values, fury_first_s …)
std::int64_t World::camp_time_s(const Unit& u, bool first) const {
    if (u.kind != UnitKind::Monster || u.mob < 0 || u.obj) return 0;
    const MonsterDef& d = kMonsters[std::size_t(u.mob)];
    if (d.boss || d.dota || d.role != smite::Role::None || d.size == MonsterSize::Epic) return 0;
    using K = RuleKey;
    const RuleKey k = d.buff != JungleBuff::None ? (first ? K::SpawnBuffFirstS : K::SpawnBuffRespawnS)
                      : d.aggressive         ? (first ? K::SpawnBigFirstS : K::SpawnBigRespawnS)
                                             : (first ? K::SpawnSmallFirstS : K::SpawnSmallRespawnS);
    return rule_value(k) / 100;
}

// Anchor each group to the first spawn. Nearby strays cannot chain two camps
// together, and chasing a player through another camp never changes membership.
void World::join_camp(Unit& u) {
    if (u.team != Team::Neutral || u.mob < 0 || u.master || (u.obj && u.kind != UnitKind::Boss)) return;
    if (u.obj == 1 + int(ObjKind::Vilemaw) && ek(EpicKey::VilemawPitRange)) return;  // the pit picks its closest target
    const auto& d = kMonsters[std::size_t(u.mob)];
    if (d.dota || d.role != smite::Role::None) return;
    const std::int64_t radius = mode_rules()[MK::CampRadius];
    auto best = radius * radius + 1;
    u.camp_group = -1;
    if (u.kind == UnitKind::Monster) {
        for (std::size_t i = 0; i < camp_groups.size(); ++i) {
            const Unit* anchor = find(camp_groups[i].members.front());
            if (!anchor || anchor->kind != UnitKind::Monster) continue;
            const auto distance = dist2(u.home_x / kSub, u.home_y / kSub, anchor->home_x / kSub, anchor->home_y / kSub);
            if (distance < best) best = distance, u.camp_group = int(i);
        }
    }
    if (u.camp_group < 0) {
        u.camp_group = int(camp_groups.size());
        camp_groups.emplace_back();
    }
    camp_groups[std::size_t(u.camp_group)].members.push_back(u.id);
}

void World::camp_focus(Unit& u, const Unit* attacker) {
    auto& group = camp_groups[std::size_t(u.camp_group)];
    if (!attacker && !group.focus) return;
    const Unit& anchor = *find(group.members.front());
    const auto& d = kMonsters[std::size_t(anchor.mob)];
    const UnitTweak* tw = tweak_of(anchor.name);
    const std::int64_t leash = d.patience * (tw ? tw->leash : 100) / 100;
    const auto patience = d.give_up_ms * (tw ? tw->give_up : 100) / 100;
    const auto distance = [&](const Unit& t) {
        return dist2(t.ux(), t.uy(), anchor.home_x / kSub, anchor.home_y / kSub);
    };
    const auto eligible = [&](const Unit& t) {
        return t.team != Team::Neutral && !t.is_structure() && t.kind != UnitKind::Inhibitor && targetable(t) &&
               camp_visible(t, now_ms);
    };
    if (attacker && eligible(*attacker) && distance(*attacker) <= leash * leash) {
        if (std::ranges::any_of(group.members, [&](auto id) {
                const Unit* m = find(id);
                return m && m->alive && m->returning_home;
            })) return;
        std::erase_if(group.attackers, [&](auto a) { return a.first == attacker->id || now_ms - a.second > patience; });
        group.attackers.emplace_back(attacker->id, now_ms);
    }
    // Keep a valid tank even when another player hits harder or stands closer.
    // Crossing the leash starts a timer which repeated hits cannot refresh.
    if (const Unit* t = find(group.focus); t && eligible(*t)) {
        const auto r2 = distance(*t);
        if (r2 <= leash * leash) group.outside_ms = -1;
        else if (group.outside_ms < 0) group.outside_ms = now_ms;
        if (group.outside_ms < 0 || (r2 < (leash + 300) * (leash + 300) && now_ms - group.outside_ms < patience)) {
            u.aggro = group.focus;  // a respawn during combat
            return;
        }
    }
    // Only recent participants can inherit focus. Break equal distances by ID.
    std::uint32_t next = 0;
    auto best = leash * leash + 1;
    for (const auto& [id, ms] : group.attackers) {
        const Unit* t = find(id);
        if (!t || now_ms - ms > patience || !eligible(*t)) continue;
        const auto r2 = distance(*t);
        if (r2 < best || (r2 == best && next && id < next)) best = r2, next = id;
    }
    if (!next && !group.focus) return;
    group.focus = next;
    group.outside_ms = -1;
    if (!next) group.attackers.clear();
    for (auto id : group.members) {
        Unit* m = find(id);
        if (!m || !m->alive) continue;
        m->aggro = next;
        m->returning_home = !next;
        m->order = {};
        m->windup_end_ms = 0;
        m->windup_target = 0;
        m->path.clear();
    }
}

void World::step_monster(Unit& u) {
    if (u.obj && obj_unit_step(u)) return;  // [U-689] [sec-epic] the River Crab runs its own way
    if (u.mob >= 0 && kMonsters[std::size_t(u.mob)].dota == 2) return;  // [sec-dota] a Spirit Idol never moves or attacks (dota_world.cpp)
    unit_cast_skills(u);  // [U-546]
    if (smite_step_monster(u)) return;  // [U-690] (sec-smite) a Smite monster's own rules (true: it stands still: the totem, the effigy)
    // [X-97] aggressive monsters pick the closest non-neutral unit near their camp
    const bool hunt = u.mob == monster_index("Korg");
    if (u.camp_group >= 0) camp_focus(u);
    if (u.aggressive && ((hunt && u.camp_group < 0) || !u.aggro) && !u.returning_home && now_ms >= u.next_scan_ms && !neutral_asleep(u)) {
        u.next_scan_ms = now_ms + 250;
        const std::int64_t reach = hunt ? u.sight : rules::kAggressiveSightRange;
        const std::int64_t home = hunt ? kMonsters[std::size_t(u.mob)].patience : 650;
        std::int64_t bd = reach * reach;
        for (const Unit& o : units)
            if (o.alive && o.team != Team::Neutral && targetable(o) && !o.is_structure() && o.kind != UnitKind::Inhibitor &&
                (!hunt || (o.kind == UnitKind::Champion && !o.master)) &&
                // Otherwise the nearest hidden unit wins the scan, is rejected
                // by camp_focus, and screens the next visible enemy indefinitely.
                (u.camp_group < 0 || camp_visible(o, now_ms)) &&
                dist2(o.ux(), o.uy(), u.ux(), u.uy()) < bd &&
                dist2(o.ux(), o.uy(), u.home_x / kSub, u.home_y / kSub) < home * home) {
                bd = dist2(o.ux(), o.uy(), u.ux(), u.uy());
                u.aggro = o.id;
            }
        if (u.camp_group >= 0 && u.aggro) {
            const Unit* seen = find(u.aggro);
            u.aggro = 0;
            camp_focus(u, seen);
        }
    }
    Unit* t = find(u.aggro);
    const std::int64_t from_home = dist2(u.x / kSub, u.y / kSub, u.home_x / kSub, u.home_y / kSub);
    // [U-154][X-107] leash like LoL: give up only when the target is gone / far from the camp AND
    // nobody has hit me for 2.5 s; then walk home healing 5 % per second.
    const MonsterDef* md = u.mob >= 0 ? &kMonsters[std::size_t(u.mob)] : nullptr;  // [U-308] its own numbers
    const UnitTweak* tw = tweak_of(u.name);  // [U-698] how far / how long it chases: map data, the version over it
    const std::int64_t leash = (md ? md->patience : u.kind == UnitKind::Boss ? rules::kBossLeash : rules::kMonsterLeash) * (tw ? tw->leash : 100) / 100;
    const std::int64_t give_up = (md ? md->give_up_ms : rules::kMonsterGiveUpMs) * (tw ? tw->give_up : 100) / 100;
    const bool target_ok = t && t->alive && targetable(*t) &&
                           dist2(t->ux(), t->uy(), u.home_x / kSub, u.home_y / kSub) < (leash + 300) * (leash + 300);
    const bool fighting = u.camp_group >= 0 ? t != nullptr : target_ok && (from_home < leash * leash || now_ms - u.last_hurt_ms < give_up);
    if (fighting) {
        u.order = {OrderKind::Attack, t->id};
        update_attack(u);
        if (u.obj) obj_monster_step(u, *t);  // [U-689] [sec-epic] an objective's own abilities (it has no slam)
        // the Face Stealer slams the ground every 6 s (spirit shockwave)
        if (u.kind == UnitKind::Boss && !u.obj && !(md && md->dota) && tick % (cfg.tick_hz * 6) == 0) {  // ([sec-dota] the Colossus: its own slam)
            const Shape me = place_body(*u.body, u.ux(), u.uy(), u.face, 0, size_pct(u) + 150);
            for (Unit& o : units)
                if (o.alive && o.team != Team::Neutral && touches(me, hitbox(o))) {
                    deal_damage(&u, o, 120, SubElement::Physical, true, false);
                    apply_cc(u.stats, u.id, o, StatusKind::Slow, 1'500, 40);
                }
        }
        return;
    }
    if (u.camp_group < 0 && now_ms - u.last_hurt_ms < give_up && from_home < leash * leash) return;  // just hit by someone unseen: hold
    // reset: walk home, heal 5 % / s
    u.aggro = 0;
    u.order = {};
    // [U-758] home on a path (it walked straight into the trees between, for good); a camp mate standing on the spot: home enough (it
    // pushed into it for the rest of the match)
    const auto home_taken = [&] {
        for (const Unit& o : units) {
            if (&o == &u || !o.alive || o.is_structure() || !(collide_mask(u) & o.collide & kCollUnit)) continue;
            const std::int64_t rr = move_reach(u) + move_reach(o);
            if (from_home < 4 * rr * rr && dist2(o.ux(), o.uy(), u.home_x / kSub, u.home_y / kSub) < rr * rr) return true;
        }
        return false;
    };
    if (from_home > 40LL * 40 && !home_taken()) walk_path_to(u, u.home_x / kSub, u.home_y / kSub, move_speed_sub(u) * 3 / 2);
    else u.returning_home = false;
    // [U-308] the fight is over: heal (walking home AND standing at the camp) until full, like LoL
    const std::int32_t heal_pct = md ? md->reset_heal_pct : rules::kMonsterResetHealPctPerS;
    u.hp = std::min<std::int32_t>(u.stats.health.total(), u.hp + std::max<std::int32_t>(1, u.stats.health.total() * heal_pct / 100 / std::int32_t(cfg.tick_hz)));
}

}  // namespace em
