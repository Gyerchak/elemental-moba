// [U-690][U-693] (sec-smite) THE SMITE SECTION'S RULES — each behind its Mech (game_rules.hpp), numbers in rule values / smite_data.hpp:
//   damage    the curses (burden stacks), boss buffs (structure damage, backdoor ignore), the primal dread, vengeful gaze, the effigy's
//             weakness, structure buffs / debuffs (smite_damage, called by reduce_damage)
//   buildings (Mech::SmiteStructures) the phoenix = the inhibitor (it shoots, comes back at 25 % and regenerates to 70 %), the titan =
//             the nexus (hurt only once a phoenix fell, loses max health per fallen structure, regenerates out of a fight, Smite 2: less
//             damage per own structure standing), backdoor protection (no attacking minions near: less damage)
//   modes     (Mech::SmiteModes) boosted waves, Arena-like siege beasts, Siege-like golems (the tickets / points: smite_objectives.cpp)
//   rules     ward limits (Mech::SmiteWards), shop only at the start / after a death (rule fountain_shop), base teleporters
//             (Mech::SmiteTeleporters), the flame seer's bomb (a deployable that bursts)
//   aim       (Mech::MouseAttack) the aimed left-click autoattack: the aim assist picks the target near the aim; none: a straight shot
//             that can miss (the client side: client/smite_input.cpp)
//   bots      pots, fallen buffs, the bomb, camps
#include <algorithm>
#include <format>

#include "game/match/maps.hpp"
#include "game/mobs/monsters.hpp"
#include "game/mobs/smite_data.hpp"
#include "game/world.hpp"

namespace em {

namespace {
std::size_t ti(Team t) { return std::size_t(t) & 1; }
bool structure_like(const Unit& u) { return u.is_structure() || u.kind == UnitKind::Inhibitor; }
}  // namespace

// ---------------------------------------------------------------- damage (reduce_damage, after every other reduction)
std::int64_t World::smite_damage(const Unit* src, const Unit& dst, std::int64_t dmg) const {
    if (dmg <= 0) return dmg;
    if (dst.vuln_until > now_ms) dmg = dmg * 115 / 100;  // the giant's effigy fell
    if (!src) return dmg;
    const Unit* champ = src->kind == UnitKind::Champion ? src : nullptr;
    // the curses of the gold boss's kinds
    if (dst.burden && dst.burden_until > now_ms && dst.burden_kind == std::uint8_t(smite::Burden::War)) dmg = dmg * (100 + smite::kBurdenPct * dst.burden) / 100;
    if (src->burden && src->burden_until > now_ms && src->burden_kind == std::uint8_t(smite::Burden::Dread)) dmg = dmg * (100 - smite::kBurdenPct * src->burden) / 100;
    const bool src_mob = src->kind == UnitKind::Monster || src->kind == UnitKind::Boss, dst_mob = dst.kind == UnitKind::Monster || dst.kind == UnitKind::Boss;
    // the primal dread: +7 % a stack to jungle monsters, 7 % less from them
    if (champ && dst_mob && champ->team != Team::Neutral && primal_stacks[ti(champ->team)]) dmg = dmg * (100 + 7 * primal_stacks[ti(champ->team)]) / 100;
    if (src_mob && dst.team != Team::Neutral && primal_stacks[ti(dst.team)]) dmg = dmg * 93 / 100;
    // Smite 2's vengeful gaze: the gold boss is fiercer toward a team that already killed it (up to 3 times)
    if (src_mob && src->mob >= 0 && kMonsters[std::size_t(src->mob)].role == smite::Role::Fury && dst.team != Team::Neutral) dmg = dmg * (100 + 10 * vengeant[ti(dst.team)]) / 100;
    if (dst_mob && dst.mob >= 0 && kMonsters[std::size_t(dst.mob)].role == smite::Role::Fury && src->team != Team::Neutral) dmg = dmg * (100 - 7 * vengeant[ti(src->team)]) / 100;
    if (structure_like(*src) && src->team != Team::Neutral) {  // a structure's shot
        if (towers_off_until[ti(src->team)] > now_ms) return 0;                  // the ox-spirit king (Joust): it is silent
        if (fury_ward_until[ti(src->team)] > now_ms) dmg = dmg * 115 / 100;      // the Y12 gold boss's ward
        if (struct_weak_until[ti(src->team)] > now_ms) dmg = dmg * 70 / 100;     // the elder cinder's fury
    }
    if (!structure_like(dst) || dst.team == Team::Neutral) return dmg;
    if (fury_ward_until[ti(dst.team)] > now_ms) dmg = dmg * 85 / 100;
    if (src->kind == UnitKind::Minion && src->name == "Siege Golem") dmg *= 5;  // [U-693] Siege: the golem breaks structures
    if (!champ) return dmg;
    const smite::BuffDef* sb = smite_buff_with(*champ, &smite::BuffDef::structure_pct);
    if (sb) dmg = dmg * (100 + sb->structure_pct) / 100;
    if (allows(Mech::SmiteStructures)) {
        // backdoor protection: no minion of the attacker's team near the structure ([merge] the test is sec-dota's, enemy_minion_near)
        if (!enemy_minion_near(dst, smite::kBackdoorRange) && !rule_value(RuleKey::TurretBackdoorPct)) {  // ([U-742] or the turret part's: dota_world.cpp)
            const smite::BuffDef* ig = smite_buff_with(*champ, &smite::BuffDef::backdoor_ignore);
            const std::int64_t prot = std::int64_t(rule_value(RuleKey::BackdoorPct)) * (100 - (ig ? ig->backdoor_ignore : 0)) / 100;  // (hundredths of %)
            dmg = dmg * std::max<std::int64_t>(0, 10'000 - prot) / 10'000;
        }
    }
    // Smite 2's titan: 4 % less damage per own structure still standing ([U-742] or the nexus part's titan: titan_rules)
    if (const int titan = titan_rules(); dst.kind == UnitKind::Nexus && titan) {
        const std::int32_t per = rule_value(RuleKey::TitanMitigationPct) > 0 ? rule_value(RuleKey::TitanMitigationPct) / 100
                                 : titan == 1                               ? 0
                                 : titan == 2 || smite_era() == smite::kNow ? 4
                                                                            : 0;
        int standing = 0;
        for (const Unit& s : units) standing += s.alive && s.team == dst.team && (s.kind == UnitKind::Turret || s.kind == UnitKind::Inhibitor);
        dmg = dmg * std::max(20, 100 - per * standing) / 100;
    }
    return dmg;
}

// [U-742] the titan's own rules (max health lost per fallen building, healing out of a fight, Smite 2: less damage per own building):
// the Smite-like section's buildings (by its era), or the nexus part's version (nexus.titan: 1 Smite's, 2 Smite 2's, 3 none)
int World::titan_rules() const {
    switch (rule_value(RuleKey::NexusTitan) / 100) {
        case 1: return 1;
        case 2: return 2;
        case 3: return 0;
        default: return allows(Mech::SmiteStructures) ? 3 : 0;  // (3: by the section's era)
    }
}

// ---------------------------------------------------------------- structures
bool World::smite_titan_guarded(const Unit& u) const {
    if (u.kind != UnitKind::Nexus) return false;
    if (allows(Mech::SmiteModes) && (rule_value(RuleKey::Tickets) > 0 || rule_value(RuleKey::CaptureSites) > 0)) return true;  // won by points
    bool phoenix = false;
    for (const Unit& o : units)
        if (o.team == u.team && o.kind == UnitKind::Inhibitor) {
            phoenix = true;
            if (!o.alive) return false;  // one phoenix fell: the titan can be hurt
        }
    return phoenix;
}

void World::smite_structures_made() {
    if (!allows(Mech::SmiteStructures)) return;
    for (Unit& s : units) {
        if (s.kind == UnitKind::Inhibitor) {  // the phoenix shoots like a tower ([V FIRE12] 3,000 HP, 320 power)
            s.name = "Phoenix";
            s.stats.attack.base = 24'000;
            s.as100 = 83;
            s.attack_range = std::max<std::int32_t>(0, smite::kPhoenixRange - (body_reach(*s.body, size_pct(s)) - body_reach(*s.body, 100)));
        }
        if (s.kind == UnitKind::Nexus) s.name = "Titan";
    }
}

void World::smite_respawned(Unit& u) {
    if (u.kind == UnitKind::Inhibitor && allows(Mech::SmiteStructures)) {  // the phoenix comes back at 25 %, regenerates to 70 %
        u.hp = u.stats.health.total() * smite::kPhoenixBackHpPct / 100;
        u.phoenix_back = true;
    }
}

void World::smite_structure_died(Unit& dead) {
    if (dead.kind == UnitKind::Inhibitor && allows(Mech::SmiteStructures)) {
        const std::int64_t back = std::int64_t(rule_value(RuleKey::PhoenixRespawnS)) * 10;
        dead.respawn_ms = back > 0 ? now_ms + back : 0;
        dead.phoenix_back = false;
    }
    if (!titan_rules()) return;  // [U-742] (the section's titan or the nexus part's)
    const std::int32_t loss = dead.kind == UnitKind::Inhibitor ? rule_value(RuleKey::TitanHpPerPhoenix) : dead.kind == UnitKind::Turret ? rule_value(RuleKey::TitanHpPerTower) : 0;
    if (loss > 0)  // the titan was as strong as its structures
        for (Unit& n : units)
            if (n.kind == UnitKind::Nexus && n.team == dead.team && n.alive) {
                n.stats.health.base = std::max(n.stats.health.base / 4, n.stats.health.base - loss);
                n.hp = std::min(n.hp, n.stats.health.total());
            }
}

// ---------------------------------------------------------------- waves (spawn_wave): boosted waves, siege beasts, golems
void World::smite_wave_spawned(std::uint32_t first_id) {
    if (!allows(Mech::SmiteObjectives) && !allows(Mech::SmiteModes)) return;
    std::vector<std::size_t> fresh;
    for (std::size_t i = 0; i < units.size(); ++i)
        if (units[i].id >= first_id && units[i].kind == UnitKind::Minion) fresh.push_back(i);
    for (int t = 0; t < 2; ++t) {
        if (oni_wave[std::size_t(t)]) {  // [V DIG6] +75 % damage, +30 % health, +50 defence, +60 elemental defence
            oni_wave[std::size_t(t)] = false;
            for (const std::size_t i : fresh)
                if (Unit& m = units[i]; ti(m.team) == std::size_t(t)) {
                    add_timed_stat(m, StatKey::Attack, 7'500, true, 600'000, 1, 1);
                    add_timed_stat(m, StatKey::Health, 3'000, true, 600'000, 1, 1);
                    add_timed_stat(m, StatKey::Defence, 5'000, false, 600'000, 1, 1);
                    add_timed_stat(m, StatKey::ElementalDefence, 6'000, false, 600'000, 1, 1);
                    m.hp = m.stats.health.total();
                }
        }
        // [V DIGMODE] Arena: a siege beast (worth 10 tickets at the portal); [U-693] Siege: a golem of the team
        for (std::uint8_t* queue : {&siege_beasts[std::size_t(t)], &golems[std::size_t(t)]}) {
            const bool golem = queue == &golems[std::size_t(t)];
            for (; *queue > 0; --*queue) {
                std::size_t from = units.size();
                for (const std::size_t i : fresh)
                    if (ti(units[i].team) == std::size_t(t) && units[i].mtype == MinionType::Melee) from = i;  // (the lane of the last melee minion)
                if (from == units.size()) break;
                Unit b = units[from];
                b.name = golem ? "Siege Golem" : "Stone Ox";
                b.mtype = MinionType::Super;
                b.stats.health.base = golem ? 500'000 : 300'000;
                b.stats.attack.base = golem ? 15'000 : 9'000;
                b.stats.defence.base = b.stats.elemental_defence.base = golem ? 6'000 : 4'000;
                b.stats.model_size = golem ? 4'000 : 2'000;
                b.hp = b.stats.health.total();
                b.tstats.clear();
                spawn_unit(std::move(b));
                add_feed(std::format("A {} marches with the {} wave", golem ? "Siege Golem" : "Stone Ox", t == 0 ? "Fire Nation" : "Earth Nation"));
            }
        }
    }
}

// ---------------------------------------------------------------- shop, teleporters, the bomb ([U-695] wards: the shared WardDef rows, economy.cpp)
bool World::smite_shop_closed(const Unit& u) const {
    return u.alive && !u.shop_open && rule_value(RuleKey::FountainShop) > 0 && allows(Mech::SmiteModes);
}

// [V FIRE12][V S2MAP] base teleporters: in the base, a 4.5 s channel to the farthest own tower of the lane nearest the aim, then 2 min
bool World::smite_teleport(Unit& u, std::int32_t x, std::int32_t y) {
    if (!allows(Mech::SmiteTeleporters) || teles_.empty() || !u.alive || u.channel_end_ms) return false;
    const SmiteTele* tp = nullptr;
    for (const SmiteTele& t : teles_)
        if (t.team == u.team && dist2(t.x, t.y, u.ux(), u.uy()) <= 300LL * 300) tp = &t;
    if (!tp) return false;
    const std::int64_t moon = std::int64_t(rule_value(RuleKey::MoonEveryS)) * 10;
    const std::int64_t open = smite_timer(RuleKey::TeleporterFirstS, smite_era() == smite::kNow && moon > 0 ? moon : 480'000);
    if (now_ms < open) return refuse(u, std::format("the teleporter opens at {}:{:02}", open / 60'000, open / 1'000 % 60)), true;
    if (now_ms < u.tele_ready_ms) return refuse(u, std::format("the teleporter is ready in {} s", (u.tele_ready_ms - now_ms + 999) / 1'000)), true;
    const Unit* best = nullptr;
    std::int64_t bd = INT64_MAX;
    for (int lane = 0; lane < lane_count(); ++lane) {
        const Unit* front = nullptr;
        for (const Unit& s : units)
            if (s.alive && s.team == u.team && s.kind == UnitKind::Turret && s.lane == lane && s.tier >= 1 && s.tier <= 3 && (!front || s.tier < front->tier)) front = &s;
        if (!front) continue;
        const std::int64_t d = x > 0 || y > 0 ? dist2(front->ux(), front->uy(), x, y) : lane;
        if (d < bd) bd = d, best = front;
    }
    if (!best) return refuse(u, "no tower of yours stands to go to"), true;
    const auto [fx_, fy_] = fountain(u.team);
    const Dir back = dir_of(std::int64_t(fx_) - best->ux(), std::int64_t(fy_) - best->uy());
    // ([merge] the one teleport: sec-dota's start_teleport, D1)
    start_teleport(u, best->ux() + std::int32_t(back.x * 260 / kOne), best->uy() + std::int32_t(back.y * 260 / kOne), 4'500, kIntRecall);
    u.tele_ready_ms = now_ms + 120'000;
    return true;
}

// the Rune-Fire Charge bursts (a deployable, still_kind 4: smite.cpp step_deployables)
void World::smite_bomb(Unit& b) {
    Unit* owner = find(b.master);
    Unit* src = owner ? owner : &b;
    const std::int64_t r = std::max(100, b.still_radius);
    for (Unit& o : units) {
        if (!o.alive || o.team == b.team || &o == &b || o.still || o.ward || !targetable(o) || dist2(o.ux(), o.uy(), b.ux(), b.uy()) > r * r) continue;
        dmg_tag_ = {DmgFrom::Item};
        if (o.kind == UnitKind::Champion) {  // 300 physical, thrown away, −35 % attack speed for 10 s
            deal_damage(src, o, b.still_value, SubElement::Physical, true, false);
            if (o.alive) {
                knock(o, b.ux(), b.uy(), 220, src->id);
                add_timed_stat(o, StatKey::AttackSpeed, -3'500, false, 10'000, 1, b.id);
            }
        } else {  // 1,000 true damage to structures, minions and monsters
            dmg_type_ = 1;
            deal_damage(src, o, 1'000, SubElement::Fire, false, false);
            dmg_type_ = 0;
        }
        dmg_tag_ = {};
    }
    add_glow(b.ux(), b.uy(), int(r), 255, 900);
    wall_breaks.push_back({std::int16_t(b.ux() / kCellUnits), std::int16_t(b.uy() / kCellUnits), 0, 0, std::uint8_t(Wall::Stone), now_ms});
}

// ---------------------------------------------------------------- the aimed autoattack (Mech::MouseAttack)
// the enemy nearest the aim line inside the assist's cone and reach (0 off: only one the line passes through)
Unit* World::smite_aim_target(const Unit& u, std::int32_t x, std::int32_t y, int assist) {
    const Dir aim = dir_of(std::int64_t(x) - u.ux(), std::int64_t(y) - u.uy());
    if (aim.x == 0 && aim.y == 0) return nullptr;
    const std::int64_t reach = (std::int64_t(u.attack_range) + body_reach(*u.body, size_pct(u))) * rule_value(RuleKey::AimReachPct) / 10'000 + 40;
    const std::int64_t cone_deg = assist <= 0 ? 0 : std::int64_t(rule_value(RuleKey::AimConeDeg)) / 100 * (assist >= 2 ? 2 : 1);
    Unit* best = nullptr;
    std::int64_t bp = INT64_MAX;
    for (Unit& o : units) {
        if (!o.alive || o.team == u.team || &o == &u || o.ward || !targetable(o) || !visible_to(u.team, o)) continue;
        if (o.still && o.still != 3) continue;
        const std::int64_t dx = o.ux() - u.ux(), dy = o.uy() - u.uy();
        const std::int64_t along = (dx * aim.x + dy * aim.y) / kOne, perp = std::abs(dx * aim.y - dy * aim.x) / kOne;
        const std::int64_t body = body_reach(*o.body, size_pct(o));
        if (along <= 0 || along - body > reach) continue;
        if (perp * 1'000 > along * cone_deg * 17 + body * 1'000) continue;  // (tan of a small angle: degrees × 0.0175)
        if (perp < bp) bp = perp, best = &o;
    }
    return best;
}

void World::smite_aim_attack(Unit& u, const Cmd& c) {
    if (!allows(Mech::MouseAttack) || !u.alive || u.kind != UnitKind::Champion) return;
    u.aim_x = std::clamp(c.x, 0, kMapUnits - 1), u.aim_y = std::clamp(c.y, 0, kMapUnits - 1);
    u.aim_until = now_ms + 600;
    if (Unit* t = smite_aim_target(u, c.x, c.y, std::clamp<int>(c.slot, 0, 2))) {  // the shot goes at it (straight: it can still miss)
        u.aim_x = t->ux(), u.aim_y = t->uy();
        if (u.order.kind != OrderKind::Attack || u.order.target != t->id) u.order = {OrderKind::Attack, t->id};
        return;
    }
    smite_free_shot(u);
}

// nothing near the aim: a ranged champion shoots straight along it (a melee one swings at the air)
void World::smite_free_shot(Unit& u) {
    if (u.casting || u.channel_end_ms || u.windup_end_ms || now_ms < u.attack_ready_ms || !auto_allowed(u) || u.st.has(StatusKind::Blind)) return;
    u.order = {}, u.path.clear();
    turn_towards(u, dir_of(std::int64_t(u.aim_x) - u.ux(), std::int64_t(u.aim_y) - u.uy()));
    u.attack_ready_ms = now_ms + attack_period_ms(u);
    u.attack_motion.release(now_ms, u.attack_ready_ms, false);
    if (u.stats.range == Range::Melee) smite_swing_pots(u);  // [U-695] a melee swing breaks the pots it reaches
    // (only a flying shot can go without a target: a melee swing, an instant hit or a landing shot needs one)
    if (u.stats.range != Range::Ranged || !champions()[std::size_t(u.champ)].auto_projectile || auto_def(u).land_ms > 0) return;
    const bool elemental = champions()[std::size_t(u.champ)].element != Element::None;
    std::int32_t dmg = (elemental ? elemental_auto_damage(u.stats) : u.stats.attack.total()) / 100;
    dmg = dmg * smite_progression(u) / 100;
    const bool crit = roll_crit(u, dmg, nullptr, false);
    u.attack_motion.crit = crit;
    release_auto(u, u, dmg, auto_sub(u), crit);  // (aimed: release_auto shoots along aim_x / aim_y; the target is not used)
}

// ---------------------------------------------------------------- recompute_stats: what the Smite section adds for good
void World::smite_stats(const Unit& u, Stats& s, StatPcts& pcts) const {
    if (u.kind != UnitKind::Champion || u.team == Team::Neutral) return;
    if (u.imp_stacks)  // fire imps: +1 a stack of the higher of attack / elemental power
        add_stat(s, s.attack.total() >= s.elemental_power.total() ? StatKey::Attack : StatKey::ElementalPower, 100 * u.imp_stacks);
    const std::int32_t pct = shards[ti(u.team)] / 5 * 100 + (star_strike[ti(u.team)] ? 500 : 0);  // moon shards: +1 % a 5; the moon queen +5 %
    if (pct) pcts[std::size_t(StatKey::Attack)] += pct, pcts[std::size_t(StatKey::ElementalPower)] += pct;
}

// ---------------------------------------------------------------- bots: the bomb, fallen buffs, pots, camps (true: busy with it)
bool World::smite_bot(Unit& u) {
    if (rule_value(RuleKey::FountainShop) > 0) u.botm.recall_to_shop = false;  // (no going home to shop in this mode)
    if (!u.alive || u.casting) return false;
    const Unit* foe = nullptr;  // (an enemy champion or minion near: the lane logic plays)
    for (const Unit& o : units)
        if (o.alive && (o.kind == UnitKind::Champion || (o.kind == UnitKind::Minion && !o.still && !o.ward)) && o.team != u.team && o.team != Team::Neutral &&
            visible_to(u.team, o) && dist2(o.ux(), o.uy(), u.ux(), u.uy()) < 900LL * 900)
            foe = &o;
    // the bomb: thrown at the nearest enemy structure or champion within 600
    for (std::size_t sl = 0; sl < u.items.size(); ++sl)
        if (u.items[sl] >= 0 && kItems[std::size_t(u.items[sl])].name == "Rune-Fire Charge") {
            const Unit* t = nullptr;
            for (const Unit& o : units)
                if (o.alive && o.team != u.team && o.team != Team::Neutral && (structure_like(o) || o.kind == UnitKind::Champion) && visible_to(u.team, o) &&
                    dist2(o.ux(), o.uy(), u.ux(), u.uy()) < 600LL * 600)
                    t = &o;
            if (t) {
                command(u.id, {.kind = CmdKind::UseItem, .slot = std::uint8_t(sl), .x = t->ux(), .y = t->uy()});
                return true;
            }
        }
    // [U-695] an open site (a moon ritual, a Domination-like capture site) my team does not hold: the bots share them out by id and stand
    // in it (it is the fight: enemies there do not send them away)
    std::vector<const SmiteSite*> open;
    for (const SmiteSite& s : sites_)
        if (s.open && (s.owner != u.team || std::abs(s.prog) < 1'000)) open.push_back(&s);
    if (!open.empty() && (capture_points[0] > 0 || !foe)) {
        const SmiteSite& s = *open[u.id % open.size()];
        if (dist2(s.x, s.y, u.ux(), u.uy()) > std::int64_t(smite::kSiteRadius / 2) * (smite::kSiteRadius / 2) && (u.order.kind != OrderKind::AttackMove || dist2(u.order.x, u.order.y, s.x, s.y) > 100LL * 100))
            command(u.id, {.kind = CmdKind::AttackMove, .slot = 1, .x = s.x, .y = s.y});
        if (dist2(s.x, s.y, u.ux(), u.uy()) > std::int64_t(smite::kSiteRadius / 2) * (smite::kSiteRadius / 2) || !foe) return true;
    }
    if (foe) return false;
    // things on the ground near me: a fallen buff (walk over it), the bomb (pick it up), a pot (walk into it)
    const Pickup* best = nullptr;
    std::int64_t bd = 0;
    for (const Pickup& p : pickups) {
        const bool bomb = p.kind == 0 && p.what >= 0 && kItems[std::size_t(p.what)].name == "Rune-Fire Charge";
        const std::int64_t reach = p.kind == 6 || bomb ? 1'000 : p.kind == 5 ? 450 : 0;
        const std::int64_t d = dist2(p.x, p.y, u.ux(), u.uy());
        if (reach > 0 && d < reach * reach && (!best || d < bd)) best = &p, bd = d;
    }
    if (best) {
        if (best->kind == 0) command(u.id, {.kind = CmdKind::PickUp, .target = best->id});
        else if (u.order.kind != OrderKind::Move || u.order.x != best->x || u.order.y != best->y) command(u.id, {.kind = CmdKind::Move, .x = best->x, .y = best->y});
        return true;
    }
    // a camp near me (a buff camp, harpies, the totem) while healthy and nobody to fight: take it
    if (u.hp * 100 < u.stats.health.total() * 60 || u.botm.goal != 0) return false;
    const Unit* camp = nullptr;
    for (const Unit& m : units) {
        if (!m.alive || m.mob < 0 || m.kind != UnitKind::Monster) continue;
        const smite::Role r = kMonsters[std::size_t(m.mob)].role;
        if (r != smite::Role::BuffCamp && r != smite::Role::Harpy && r != smite::Role::Totem && r != smite::Role::Rogue) continue;
        const std::int64_t d = dist2(m.ux(), m.uy(), u.ux(), u.uy());
        if (d < 1'300LL * 1'300 && (!camp || d < dist2(camp->ux(), camp->uy(), u.ux(), u.uy()))) camp = &m;
    }
    if (!camp) return false;
    if (u.order.kind != OrderKind::Attack || u.order.target != camp->id) command(u.id, {.kind = CmdKind::Attack, .target = camp->id});
    return true;
}

// ================================================================ [U-710] the Smite-like fountain (Mech::SmiteFountain)
// The enemies in the fountain's circle take smite_fountain_pct of their max health a second as true damage, a tick every
// smite_fountain_every_ms [S smite.fandom.com/wiki/Structures (its search text); wiki.smite2.com SMITE 2 Open Beta 5: 0.2 s ticks]; the
// allies there get smite_fountain_hp_pct / smite_fountain_mana_pct of their max health / mana a second (our numbers: none were found).
void World::smite_fountain() {
    const std::int64_t every = std::max<std::int64_t>(50, rule_value(RuleKey::SmiteFountainEveryMs) / 100);
    for (int i = 0; i < modes.teams; ++i) {
        const Team t = team_of_index(i);
        std::int64_t& next = fountain_next_ms_[team_slot(t)];
        if (now_ms < next) continue;
        next = now_ms + every;
        const auto [fx_, fy_] = fountain(t);
        const std::int64_t area = fountain_reach(t, kFountainRadius);
        std::vector<std::uint32_t> in;
        for (const Unit& o : units)
            if (fountain_foe(o, t) && targetable(o) && dist2(o.ux(), o.uy(), fx_, fy_) <= area * area) in.push_back(o.id);
        for (const std::uint32_t id : in)
            if (Unit* o = find(id); o && o->alive)
                fountain_hit(nullptr, *o, std::int32_t(std::int64_t(o->stats.health.total()) * rule_value(RuleKey::SmiteFountainPct) / 10'000 * every / 1'000 / 100),
                             SubElement::Physical, false, 1);
    }
}

bool World::smite_fountain_regen(const Unit& u, std::int64_t& hp, std::int64_t& res) const {
    const auto [fx_, fy_] = fountain(u.team);
    if (dist2(u.ux(), u.uy(), fx_, fy_) < std::int64_t(kFountainRadius) * kFountainRadius) {
        hp = std::int64_t(u.stats.health.total()) * rule_value(RuleKey::SmiteFountainHpPct) / 10'000;
        res = std::int64_t(u.res_max) * rule_value(RuleKey::SmiteFountainManaPct) / 10'000;
    }
    return true;
}

}  // namespace em
