// [U-691][U-693] [sec-modes] ARENA-LIKE BLOCKS of the League modes (research/lol-modes.md a5): bouts (a shop phase, then fights in
// the pits, round-robin), the Spirit Pool (team health), elimination and places, the Circle of Flame (ring of fire), battle objects
// (Spirit Lotus = power flower, Geyser Cone = blast cone, Earth Pillars, Wind Gates = hex-gates, the Surge Cannon's targets), Charms
// of the Four (augments), Elemental Forges (anvils) and the Avatar Scroll (Ultimate Spellbook's ult-ernates). The offers are one
// system: Unit::offer_kind / offer (charms, forge stats, forge items, ultimates), picked or redrawn by CmdKind::ModeAct.
#include <algorithm>
#include <format>
#include <limits>

#include "game/content.hpp"
#include "game/world.hpp"

namespace em {

namespace {
constexpr std::int64_t kForever = std::numeric_limits<std::int64_t>::max() / 4;
bool champ_alive(const Unit& u) { return u.kind == UnitKind::Champion && u.alive && !u.master && !u.clone; }
// the champion's ultimate (the Avatar Scroll's offers): the first of its skills marked ultimate
const SkillDef* ultimate_of(const ChampionDef& c) {
    for (const SkillDef* s : {&c.t, &c.y, &c.r, &c.e, &c.w})
        if (s->ultimate) return s;
    return nullptr;
}
}  // namespace

bool World::fighting(const Unit& u) const { return mode_on(MB::Rounds) && modes.phase == 2 && u.round_team >= 0; }
bool World::hostile(const Unit& a, const Unit& b) const {
    if (a.team == b.team) return false;
    if (!mode_on(MB::Rounds) || !modes.phase || a.kind != UnitKind::Champion || b.kind != UnitKind::Champion) return true;
    return modes.phase == 2 && a.round_team >= 0 && a.round_team == b.round_team;  // (the shop phase: no team can hurt another)
}

// ================================================================ bouts
void World::round_reset_unit(Unit& u, bool to_spawn) {
    const ModeRules& m = mode_rules();
    if (!u.alive) respawn(u);
    if (to_spawn) {
        const auto [fx_, fy_] = fountain(u.team);
        u.x = (fx_ + kDirs[u.id % 64].x * 60 / kOne) * kSub, u.y = (fy_ + kDirs[u.id % 64].y * 60 / kOne) * kSub;
        u.order = {}, u.path.clear(), u.pulled = false;
        place_on_walkable(u);
    }
    if (m[MK::RoundReset]) {
        u.st.clear();
        u.hp = u.stats.health.total();
        u.res = u.stats.resource == ResourceKind::Rage ? 0 : u.res_max;
        for (AbilityRt& a : u.ab) a.cd_end_ms = 0, a.charges_used = 0, a.mc = {};
    }
    u.scorch = 0;
}

void World::round_start_shop() {
    const ModeRules& m = mode_rules();
    ++modes.round;
    modes.phase = 1;
    modes.phase_start = now_ms, modes.phase_end = now_ms + m[MK::RoundShopMs];
    modes.aug_offered.assign(augments().size(), 0);
    const int r = modes.round;
    const auto in_list = [&](ML l) {
        const auto& v = m.list(l);
        for (std::size_t i = 0; i < v.size(); ++i)
            if (v[i] == r) return int(i);
        return -1;
    };
    const int aug = in_list(ML::AugRounds), anvil = in_list(ML::AnvilRounds);
    for (Unit& u : units) {
        if (u.kind != UnitKind::Champion || u.master) continue;
        const int ti = team_index(u.team);
        if (ti >= 0 && modes.team[std::size_t(ti)].place) continue;  // (out of the match)
        u.round_team = -1, u.ready = false;
        round_reset_unit(u, true);
        // the level of this round (XP is not earned in bouts) and its gold
        if (const int lvl = m.at(ML::RoundLevel, r, u.level); lvl > u.level) {
            u.skill_points += lvl - u.level;
            u.level = lvl, u.xp = total_xp_to(std::uint32_t(lvl));
            recompute_stats(u);
            u.hp = u.stats.health.total();
            if (u.bot)
                for (int k = 0; k < kSkillSlots && u.skill_points > 0; ++k)
                    for (Slot s : {Slot::Y, Slot::Q, Slot::W, Slot::E, Slot::R, Slot::T})
                        if (s == Slot::Y || u.ab[std::size_t(s)].rank <= u.ab[std::size_t(Slot::Q)].rank) level_up(u, s);
        }
        u.gold += m.at(ML::RoundGold, r, 0) * (r <= int(m.list(ML::RoundGold).size()) ? 1 : 1);
        if (aug >= 0 && mode_on(MB::Augments)) offer_charms(u, m.at(ML::AugRarity, aug + 1, 0));
        else if (anvil >= 0 && mode_on(MB::Augments)) offer_forge(u, m.at(ML::AnvilKind, anvil + 1, 0));
    }
    // the training dummies at the spawns (round.dummy)
    for (const ModeObj& o : modes.objs)
        if (o.kind == ModeObjKind::Spawn && m[MK::RoundDummy] && std::stoi(o.name.empty() ? "0" : o.name) <= modes.teams) {
            bool has = false;
            for (const Unit& u : units) has |= u.still == kStillMode && u.name == "Training Dummy" && u.home_x / kSub == o.x + 260 && u.alive;
            if (has) continue;
            Unit d;
            d.kind = UnitKind::Minion, d.team = Team::Neutral, d.still = kStillMode, d.name = "Training Dummy";
            d.x = d.home_x = (o.x + 260) * kSub, d.y = d.home_y = o.y * kSub;
            d.body = &kMinionBody, d.stats.health.base = 125'000 + 37'500 * r, d.hp = d.stats.health.total();
            d.stats.defence.base = 1'000 + 1'500 * r, d.stats.elemental_defence.base = d.stats.defence.base;
            d.auto_attack = false, d.respawn_ms = kForever, d.collide = kCollDefault;
            spawn_unit(std::move(d));
        }
    add_feed(std::format("Bout {}: the shop is open", r));
}

void World::round_start_fight() {
    const ModeRules& m = mode_rules();
    modes.phase = 2;
    modes.phase_start = now_ms, modes.phase_end = now_ms + m[MK::RoundCombatMs];
    // the pairs: a round-robin among the teams still in (nobody meets the same team again until it met all the others)
    std::vector<int> in;
    for (int t = 0; t < modes.teams; ++t)
        if (!modes.team[std::size_t(t)].place) in.push_back(t);
    for (std::size_t i = in.size(); i > 1; --i) std::swap(in[i - 1], in[random() % i]);
    if (modes.played.size() != std::size_t(kMaxTeams)) modes.played.assign(kMaxTeams, 0);
    modes.pairs.clear();
    std::vector<bool> used(kMaxTeams, false);
    for (const int a : in) {
        if (used[std::size_t(a)]) continue;
        int b = -1;
        for (int pass = 0; pass < 2 && b < 0; ++pass) {
            for (const int c : in)
                if (c != a && !used[std::size_t(c)] && (pass == 1 || !(modes.played[std::size_t(a)] >> c & 1))) {
                    b = c;
                    break;
                }
            if (b < 0 && pass == 0) modes.played[std::size_t(a)] = 0;  // met everyone: a new cycle
        }
        used[std::size_t(a)] = true;
        if (b >= 0) used[std::size_t(b)] = true, modes.played[std::size_t(a)] |= 1u << b, modes.played[std::size_t(b)] |= 1u << a;
        modes.pairs.push_back({std::int8_t(a), std::int8_t(b)});
    }
    // each fight in a pit (the pits in their order; more fights than pits share the last one)
    std::vector<const ModeObj*> pits;
    for (const ModeObj& o : modes.objs)
        if (o.kind == ModeObjKind::Pit) pits.push_back(&o);
    modes.rings.assign(modes.pairs.size(), {});
    for (std::size_t i = 0; i < modes.pairs.size(); ++i) {
        const auto& pr = modes.pairs[i];
        std::int32_t cx = kMapUnits / 2, cy = kMapUnits / 2;
        if (!pits.empty()) cx = pits[std::min(i, pits.size() - 1)]->x, cy = pits[std::min(i, pits.size() - 1)]->y;
        modes.rings[i] = {cx, cy, m[MK::RingRadius], m[MK::RingRadius], now_ms + m[MK::RingStartMs]};
        if (pr[1] < 0) continue;  // a bye: stays at the spawn
        int side = 0;
        for (const std::int8_t t : pr) {
            int nth = 0;
            for (Unit& u : units) {
                if (u.kind != UnitKind::Champion || u.master || team_index(u.team) != t) continue;
                u.round_team = std::int8_t(i);
                round_reset_unit(u, false);
                const std::int32_t off = m[MK::RingRadius] * 55 / 100;
                u.x = (cx + (side ? off : -off)) * kSub, u.y = (cy + (nth++ * 120 - 60)) * kSub;
                u.order = {}, u.path.clear(), u.face = dir_of(side ? -1 : 1, 0);
                place_on_walkable(u);
                for (const std::uint8_t c : u.charms)  // Thinking Cap-like: a shield as the fight starts
                    if (c < augments().size() && augments()[c].fx == AugEffect::ShieldStart)
                        u.st.add(StatusKind::Shield, now_ms + 20'000,
                                 lol_given_shield(&u, std::int32_t(std::int64_t(u.stats.elemental_power.total()) * augments()[c].value / 100)), u.id);
            }
            ++side;
        }
    }
    for (ModeObj& o : modes.objs) {  // the battle objects of a fight: lotuses and cones on their first time, pillars stand again
        Unit* p = find(o.unit);
        if (!p) continue;
        if (o.kind == ModeObjKind::Lotus) o.ready_at = now_ms + m[MK::LotusFirstMs], p->alive = false, o.hits = 0;
        if (o.kind == ModeObjKind::Cone) o.ready_at = now_ms + m[MK::ConeFirstMs], p->alive = false;
        if (o.kind == ModeObjKind::Pillar) p->alive = true, p->hp = 300;
    }
    for (Unit& u : units)
        if (u.name == "Training Dummy" && u.still == kStillMode) u.alive = false;
    add_feed(std::format("Bout {}: fight!", modes.round));
}

void World::round_end_fight() {
    const ModeRules& m = mode_rules();
    modes.phase = 3;
    modes.phase_end = now_ms + m[MK::RoundEndMs];
}

void World::step_rounds() {
    const ModeRules& m = mode_rules();
    if (modes.phase == 1) {
        bool all_ready = true;
        for (const Unit& u : units)
            if (u.kind == UnitKind::Champion && !u.master && !u.bot && !u.ready && !modes.team[std::size_t(std::max(0, team_index(u.team)))].place) all_ready = false;
        if (all_ready && modes.phase_end - now_ms > m[MK::RoundShopShortMs] && now_ms - modes.phase_start > 2'000)
            modes.phase_end = now_ms + m[MK::RoundShopShortMs];
        if (now_ms >= modes.phase_end) {
            for (Unit& u : units)  // what was not picked is picked at random
                if (u.offer_kind) pick_offer(u, int(random() % std::max<std::uint8_t>(1, u.offer_n)));
            round_start_fight();
        }
        return;
    }
    if (modes.phase == 3) {
        if (now_ms < modes.phase_end) return;
        int left = 0, last = -1;
        for (int t = 0; t < modes.teams; ++t)
            if (!modes.team[std::size_t(t)].place) ++left, last = t;
        if (left <= 1) {
            if (last >= 0) modes.team[std::size_t(last)].place = 1;
            return mode_end(team_of_index(std::max(0, last)));
        }
        return round_start_shop();
    }
    // the fights: a fight ends when one side has nobody standing (or the time is up: more health % wins)
    bool running = false;
    for (std::size_t i = 0; i < modes.pairs.size(); ++i) {
        auto& pr = modes.pairs[i];
        if (pr[1] < 0 || pr[0] < 0) continue;
        std::int64_t hp[2] = {}, mx[2] = {};
        int alive[2] = {};
        for (const Unit& u : units)
            if (u.kind == UnitKind::Champion && !u.master && u.round_team == std::int8_t(i))
                for (int s = 0; s < 2; ++s)
                    if (team_index(u.team) == pr[std::size_t(s)]) alive[s] += u.alive, hp[s] += u.alive ? u.hp : 0, mx[s] += u.stats.health.total();
        int loser = -1;
        if (!alive[0] || !alive[1]) loser = !alive[0] ? 0 : 1;
        else if (now_ms >= modes.phase_end) loser = hp[0] * std::max<std::int64_t>(1, mx[1]) < hp[1] * std::max<std::int64_t>(1, mx[0]) ? 0 : 1;
        if (loser < 0) {
            running = true;
            continue;
        }
        const int lt = pr[std::size_t(loser)], wt = pr[std::size_t(1 - loser)];
        TeamMode& L = modes.team[std::size_t(lt)];
        L.health -= m.at(ML::RoundDamage, modes.round, 20);
        add_feed(std::format("Bout {}: team {} beat team {} (Spirit Pool {} left)", modes.round, wt + 1, lt + 1, std::max(0, L.health)));
        if (L.health <= 0) {  // out: its place = the teams still in
            int left = 0;
            for (int t = 0; t < modes.teams; ++t) left += !modes.team[std::size_t(t)].place;
            L.place = std::int8_t(left), L.out_ms = now_ms;
            add_feed(std::format("Team {} is out ({}. place)", lt + 1, left));
        }
        for (Unit& u : units)
            if (u.round_team == std::int8_t(i)) u.round_team = -1;
        pr = {-1, -1};
    }
    if (!running) round_end_fight();
}

// ================================================================ the Circle of Flame (the ring of fire)
void World::step_rings() {
    const ModeRules& m = mode_rules();
    // a closing circle over the whole map (ring.whole_map_ms), or the fights' rings (bouts), or an omen's closing flame
    if (m[MK::RingWholeMapMs] > 0 && now_ms >= m[MK::RingWholeMapMs] && modes.rings.empty() && !modes.phase)
        modes.rings.push_back({kMapUnits / 2, kMapUnits / 2, kMapUnits * 6 / 10, kMapUnits * 6 / 10, now_ms});
    if (modes.rings.empty()) return;
    const bool per_fight = mode_on(MB::Rounds) && modes.phase;
    if (per_fight && modes.phase != 2) return;
    const std::int64_t cycle = std::max<std::int64_t>(1, m[MK::RingCloseMs] + m[MK::RingPauseMs]);
    for (std::size_t i = 0; i < modes.rings.size(); ++i) {
        auto& r = modes.rings[i];
        if (now_ms < r.start) continue;
        const std::int64_t t = now_ms - r.start, k = t / cycle, in = std::min<std::int64_t>(t % cycle, m[MK::RingCloseMs]);
        const std::int64_t stepw = (r.r0 - m[MK::RingMinRadius]) / std::max(1, m[MK::RingSteps]);
        r.r = std::int32_t(std::max<std::int64_t>(m[MK::RingMinRadius], r.r0 - k * stepw - stepw * in / std::max(1, m[MK::RingCloseMs])));
        if (tick % cfg.tick_hz != 0) continue;  // the Scorch: once a second
        for (Unit& u : units) {
            if (!champ_alive(u) || (per_fight && u.round_team != std::int8_t(i))) continue;
            if (dist2(u.ux(), u.uy(), r.x, r.y) <= std::int64_t(r.r) * r.r) {
                if (u.scorch && m[MK::RingChar] && u.scorch >= 2) u.char_n = std::uint8_t(std::min(50, u.char_n + 0));
                u.scorch = 0;
                continue;
            }
            ++u.scorch;
            if (u.scorch >= 2 && m[MK::RingChar]) u.char_n = std::uint8_t(std::min(50, u.char_n + 1));  // the Scorch Circle: stays
            const std::int64_t pct = m[MK::RingDmgPct] + m[MK::RingDmgGrow] * (u.scorch - 1 + u.char_n / 2);
            dmg_type_ = 1;
            dmg_tag_ = {DmgFrom::Burn};
            deal_damage(nullptr, u, std::int32_t(std::int64_t(u.stats.health.total()) / 100 * pct / 100), SubElement::Fire, false, false);
            dmg_type_ = 0;
            u.st.add(StatusKind::Grievous, now_ms + 1'100, std::int16_t(m[MK::RingGrievous]), u.id);
        }
    }
}

// ================================================================ battle objects
void World::step_battle_objects() {
    const bool fight = !mode_on(MB::Rounds) || !modes.phase || modes.phase == 2;
    for (ModeObj& o : modes.objs) {
        Unit* p = find(o.unit);
        if (!p) continue;
        if ((o.kind == ModeObjKind::Lotus || o.kind == ModeObjKind::Cone) && !p->alive && fight && o.ready_at > 0 && now_ms >= o.ready_at) {
            p->alive = true, o.hits = 0;
            p->hp = p->stats.health.total();
        }
        if (o.kind == ModeObjKind::Pillar && !p->alive && !modes.phase && o.ready_at > 0 && now_ms >= o.ready_at) p->alive = true, p->hp = 300;
    }
}

bool World::mode_object_hit(Unit* src, Unit& dst, std::int32_t points) {
    if (dst.still != kStillMode) return false;
    if (!src || src->kind != UnitKind::Champion || !dst.alive) return true;
    const ModeRules& m = mode_rules();
    if (dst.name == "Training Dummy") {  // it only counts the damage (an omen's DPS check)
        if (mode_on(MB::Events) && modes.event == 4 && dst.id == modes.event_unit)
            if (const int ti = team_index(src->team); ti >= 0) modes.event_score[std::size_t(ti)] += points;
        return true;
    }
    for (ModeObj& o : modes.objs) {
        if (o.unit != dst.id) continue;
        if (o.kind == ModeObjKind::Lotus) {  // each hit: heal, shield, mana and cooldowns back for the hitter
            Unit& u = *src;
            heal(u, u.stats.health.total() * m[MK::LotusHealPct] / 100, &u);
            u.st.add(StatusKind::Shield, now_ms + std::max(500, m[MK::LotusShieldMs]),
                     lol_given_shield(&u, std::int32_t(std::int64_t(u.stats.health.total()) * m[MK::LotusShield] / 10'000)), u.id);
            if (u.res_max > 0) u.res = std::min(u.res_max, u.res + u.res_max * m[MK::LotusManaPct] / 100);
            for (std::size_t s = 0; s < u.ab.size(); ++s)
                if (s != std::size_t(Slot::F) && s != std::size_t(Slot::G)) refund_cooldown(u, s, m[MK::LotusRefundPct], 0);
            if (++o.hits >= m[MK::LotusHp]) dst.alive = false, o.ready_at = now_ms + m[MK::LotusRespawnMs];
            dst.hp = std::max(100, dst.stats.health.total() - o.hits * 100);
            add_glow(o.x, o.y, 160, 90, 600);
        } else if (o.kind == ModeObjKind::Cone) {  // throws everyone near away from it
            for (Unit& u : units)
                if (u.alive && !u.still && !u.is_structure() && u.kind != UnitKind::Inhibitor && dist2(u.ux(), u.uy(), o.x, o.y) < 420LL * 420)
                    knock(u, o.x, o.y, m[MK::ConeKnock], src->id);
            dst.alive = false, o.ready_at = now_ms + m[MK::ConeRespawnMs];
        } else if (o.kind == ModeObjKind::Pillar) {  // three hits: it falls away from the hitter (true damage and a stun in its line)
            if (++o.hits < 3) {
                dst.hp = 300 - o.hits * 100;
                return true;
            }
            o.hits = 0;
            const Dir d = dir_of(std::int64_t(o.x) - src->ux(), std::int64_t(o.y) - src->uy());
            for (Unit& u : units) {
                if (!champ_alive(u) || !hostile(*src, u)) continue;
                const std::int64_t rx = u.ux() - o.x, ry = u.uy() - o.y;
                const std::int64_t along = (rx * d.x + ry * d.y) / kOne, side = (rx * d.y - ry * d.x) / kOne;
                if (along < 0 || along > 480 || std::abs(side) > 110) continue;
                dmg_type_ = 1;
                dmg_tag_ = {DmgFrom::Other};
                deal_damage(src, u, u.stats.health.total() / 100 * m[MK::PillarDmgPct] / 100, SubElement::Earth, true, false);
                dmg_type_ = 0;
                apply_cc(src->stats, src->id, u, StatusKind::Stun, m[MK::PillarKnockMs], 0);
            }
            dst.alive = false, o.ready_at = now_ms + 30'000;
            add_feed(std::format("{} toppled an Earth Pillar", src->name));
        }
        return true;
    }
    return true;
}

// ================================================================ offers: charms, forges, ultimates
void World::offer_charms(Unit& u, int rarity) {
    const ModeRules& m = mode_rules();
    std::vector<int> cand;
    for (std::size_t i = 0; i < augments().size(); ++i) {
        const AugmentDef& a = augments()[i];
        if (a.rarity != rarity || std::ranges::find(u.charms, std::uint8_t(i)) != u.charms.end()) continue;
        if (a.fx == AugEffect::Stat && ((a.stat < std::uint8_t(StatKey::Count) && !allows(StatKey(a.stat))))) continue;  // a stat not in this match
        if (i < modes.aug_offered.size() && modes.aug_offered[i] >= m[MK::AugOffersMax]) continue;
        cand.push_back(int(i));
    }
    u.offer_n = 0;
    while (!cand.empty() && u.offer_n < std::min(6, m[MK::AugChoices])) {
        const std::size_t k = random() % cand.size();
        u.mode_offer[u.offer_n++] = std::int16_t(cand[k]);
        if (std::size_t(cand[k]) < modes.aug_offered.size()) ++modes.aug_offered[std::size_t(cand[k])];
        cand.erase(cand.begin() + std::ptrdiff_t(k));
    }
    if (!u.offer_n) return;
    u.offer_kind = 1;
    u.offer_until = mode_on(MB::Rounds) && modes.phase == 1 ? modes.phase_end : now_ms + 30'000;
}

void World::offer_forge(Unit& u, int kind) {
    const ModeRules& m = mode_rules();
    std::vector<int> cand;
    if (kind == 0) {
        for (std::size_t i = 0; i < forge_stats().size(); ++i)
            if (allows(StatKey(forge_stats()[i].stat))) cand.push_back(int(i));
    } else {
        for (std::size_t i = 0; i < kItems.size(); ++i)
            if (kItems[i].cost >= 2'000 && item_available(kItems[i], cfg.features, cfg.ruleset) && std::ranges::find(u.items, std::int16_t(i)) == u.items.end())
                cand.push_back(int(i));
    }
    u.offer_n = 0;
    while (!cand.empty() && u.offer_n < std::min(6, m[MK::AnvilChoices])) {
        const std::size_t k = random() % cand.size();
        u.mode_offer[u.offer_n++] = std::int16_t(cand[k]);
        cand.erase(cand.begin() + std::ptrdiff_t(k));
    }
    if (!u.offer_n) return;
    u.offer_kind = std::uint8_t(kind == 0 ? 2 : 3);
    u.offer_until = mode_on(MB::Rounds) && modes.phase == 1 ? modes.phase_end : now_ms + 30'000;
}

void World::offer_book(Unit& u) {
    const ModeRules& m = mode_rules();
    std::vector<int> cand;
    for (std::size_t c = 0; c < champions().size(); ++c)
        if (int(c) != u.champ && int(c) != u.book_champ && ultimate_of(champions()[c])) cand.push_back(int(c));
    u.offer_n = 0;
    if (u.book_champ >= 0) u.mode_offer[u.offer_n++] = u.book_champ;  // a swap: the one I have comes first (keep it)
    while (!cand.empty() && u.offer_n < std::min(6, m[MK::BookOffers])) {
        const std::size_t k = random() % cand.size();
        u.mode_offer[u.offer_n++] = std::int16_t(cand[k]);
        cand.erase(cand.begin() + std::ptrdiff_t(k));
    }
    if (!u.offer_n) return;
    u.offer_kind = 4;
    u.offer_until = now_ms + m[MK::BookPickMs];
}

void World::pick_offer(Unit& u, int i) {
    if (!u.offer_kind || i < 0 || i >= u.offer_n) return;
    const ModeRules& m = mode_rules();
    const std::int16_t what = u.mode_offer[std::size_t(i)];
    switch (u.offer_kind) {
        case 1:
            if (what >= 0 && std::size_t(what) < augments().size() && int(u.charms.size()) < m[MK::AugMax]) {
                u.charms.push_back(std::uint8_t(what));
                if (augments()[std::size_t(what)].fx == AugEffect::Gold) u.gold += augments()[std::size_t(what)].value;
                add_feed(std::format("{} took the charm {}", u.name, augments()[std::size_t(what)].name));
            }
            break;
        case 2: if (what >= 0 && std::size_t(what) < forge_stats().size()) u.forged.push_back(std::uint8_t(what)); break;
        case 3:
            if (what >= 0 && std::size_t(what) < kItems.size()) {
                const int slot = bag_slot(u.items, kItems[std::size_t(what)]);
                if (slot >= 0) put_in_bag(u, slot, what, std::uint8_t(kItems[std::size_t(what)].charges));
                else u.gold += kItems[std::size_t(what)].cost;  // (a full bag: its worth in gold)
            }
            break;
        case 4: {
            if (what < 0 || std::size_t(what) >= champions().size()) break;
            const SkillDef* ult = ultimate_of(champions()[std::size_t(what)]);
            if (!ult) break;
            const bool swap = u.book_champ >= 0;
            if (swap && what != u.book_champ && u.book_swaps < m[MK::BookSwapBonus]) u.gold += m[MK::BookSwapGold];
            if (swap) ++u.book_swaps;
            if (what != u.book_champ) u.ab[std::size_t(Slot::G)].cd_end_ms = std::max(u.ab[std::size_t(Slot::G)].cd_end_ms, now_ms);
            u.book_champ = what;
            u.skill[std::size_t(Slot::G)] = ult;
            u.ab[std::size_t(Slot::G)].rank = std::uint8_t(1 + (u.level >= 11) + (u.level >= 16));
            add_feed(std::format("{} reads the Avatar Scroll: {} ({})", u.name, ult->name, champions()[std::size_t(what)].name));
            break;
        }
        default: break;
    }
    u.offer_kind = 0, u.offer_n = 0;
    recompute_stats(u);
}

void World::redraw_offer(Unit& u, int i) {
    if (!u.offer_kind || i < 0 || i >= u.offer_n) return;
    if (u.rerolls == 0) return refuse(u, "no redraws left");
    if (u.offer_kind == 2) return refuse(u, "forge stats cannot be redrawn");
    std::vector<int> cand;
    const auto offered = [&](int x) { return std::find(u.mode_offer.begin(), u.mode_offer.begin() + u.offer_n, std::int16_t(x)) != u.mode_offer.begin() + u.offer_n; };
    if (u.offer_kind == 1) {
        const int rarity = augments()[std::size_t(u.mode_offer[std::size_t(i)])].rarity;
        for (std::size_t k = 0; k < augments().size(); ++k)
            if (augments()[k].rarity == rarity && !offered(int(k)) && std::ranges::find(u.charms, std::uint8_t(k)) == u.charms.end() &&
                (augments()[k].fx != AugEffect::Stat || allows(StatKey(augments()[k].stat))))
                cand.push_back(int(k));
    } else if (u.offer_kind == 3) {
        for (std::size_t k = 0; k < kItems.size(); ++k)
            if (kItems[k].cost >= 2'000 && item_available(kItems[k], cfg.features, cfg.ruleset) && !offered(int(k))) cand.push_back(int(k));
    } else if (u.offer_kind == 4) {
        for (std::size_t k = 0; k < champions().size(); ++k)
            if (int(k) != u.champ && !offered(int(k)) && ultimate_of(champions()[k])) cand.push_back(int(k));
    }
    if (cand.empty()) return refuse(u, "nothing else to offer");
    u.mode_offer[std::size_t(i)] = std::int16_t(cand[random() % cand.size()]);
    --u.rerolls;
}

void World::step_charms(Unit& u) {
    if (u.offer_kind && now_ms >= u.offer_until && !(mode_on(MB::Rounds) && modes.phase == 1))
        pick_offer(u, u.bot ? 0 : 0);  // (time is up: the first offer)
    if (!u.alive) return;
    const ModeRules& m = mode_rules();
    // charms over time without bouts: offered at the minutes of augment.at_min
    if (mode_on(MB::Augments) && !modes.phase && !m.list(ML::AugAtMin).empty() && tick % cfg.tick_hz == 0)
        for (std::size_t k = 0; k < m.list(ML::AugAtMin).size(); ++k)
            if (now_ms / 1'000 == std::int64_t(m.list(ML::AugAtMin)[k]) * 60 && !u.offer_kind) offer_charms(u, m.at(ML::AugRarity, int(k) + 1, 0));
    // the Avatar Scroll: the swaps, the rank by level
    if (mode_on(MB::Book) && m[MK::BookOffers] > 0) {
        if (u.book_champ >= 0) u.ab[std::size_t(Slot::G)].rank = std::uint8_t(1 + (u.level >= 11) + (u.level >= 16));
        const std::int64_t first = m[MK::BookSwapFirstMs], every = std::max(10'000, m[MK::BookSwapEveryMs]);
        if (now_ms >= first && (now_ms - first) % every < 1'000 / std::int64_t(cfg.tick_hz) && !u.offer_kind && u.book_champ >= 0) offer_book(u);
    }
    if (!mode_on(MB::Augments)) return;
    for (const std::uint8_t c : u.charms) {
        if (c >= augments().size()) continue;
        const AugmentDef& a = augments()[c];
        if (a.fx == AugEffect::LowHeal && u.hp * 10 < u.stats.health.total() * 6 && now_ms >= u.charm_heal_ready) {
            u.pot_left += u.stats.health.total() * a.value / 100, u.pot_until = now_ms + 3'000;
            u.charm_heal_ready = now_ms + 60'000;
        }
        if (a.fx == AugEffect::ShieldStart && !modes.phase && now_ms >= u.charm_heal_ready + 0 && tick % (cfg.tick_hz * 60) == 0)
            u.st.add(StatusKind::Shield, now_ms + 20'000,
                     lol_given_shield(&u, std::int32_t(std::int64_t(u.stats.elemental_power.total()) * a.value / 100)), u.id);
        if (a.fx == AugEffect::Orbit && tick % cfg.tick_hz == 0)  // the stars: one hit a second on each enemy champion they touch
            for (Unit& o : units)
                if (champ_alive(o) && hostile(u, o) && dist2(o.ux(), o.uy(), u.ux(), u.uy()) < 260LL * 260) {
                    dmg_tag_ = {DmgFrom::Item};
                    deal_damage(&u, o, a.value2 * std::max(1, a.value / 3), SubElement::Air, false, false);
                }
    }
    if (u.charm_armor_until && u.charm_armor_until <= now_ms) u.charm_armor_until = 0, u.charm_armor_n = 0, recompute_stats(u);
    if (u.charm_crit_until && u.charm_crit_until <= now_ms) u.charm_crit_until = 0, u.charm_crit_n = 0, recompute_stats(u);
}

}  // namespace em
