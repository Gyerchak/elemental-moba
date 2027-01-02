// [sec-vision] [U-688][U-693] LEAGUE SECTION — vision (beside lol.cpp: the same section, its own file so the section workers do not
// collide): the reveal of an attacker in fog or a bush, trinkets that recharge, sweepers (a drone around me, a sweep at a point, an elixir of
// sight), point-and-click skills on allies, the ward eras (their items: core/items_vision.hpp, picked by the rule value ward_era).
// The core of hiding (true sight, camouflage, the shimmer, wards, traps, the vision score): mechanics/stealth.cpp.
#include <algorithm>

#include "game/ai/bot_goal.hpp"
#include "game/match/dota_rules.hpp"  // [U-695] dota_item_price
#include "game/world.hpp"
#include "game/loadout/sorcery.hpp"
#include "game/loadout/inspiration.hpp"
#include "game/loadout/classic_hooks.hpp"

namespace em {

// A champion that attacks an enemy champion (an autoattack or a targeted skill) while that team does not see it (fog, a bush) is seen
// 300 around for 2 s by that team [SI][BR]
void World::attack_reveal(Unit& u, const Unit& target) {
    if (dota_caster_vision(u, target)) return;  // [U-695] the Dota-like section's own rule (dota_world.cpp)
    if (!allows(Mech::AttackReveal) || u.kind != UnitKind::Champion || target.kind != UnitKind::Champion || target.team == u.team ||
        target.team == Team::Neutral || visible_to(target.team, u))
        return;
    u.bared_until[team_slot(target.team)] = now_ms + kAttackRevealMs, u.bared_r[team_slot(target.team)] = 0;
}

// A sweeper: true sight (what the item shows) around me for sweep_ms — the Seeker Wisp follows me (Oracle Lens; an elixir of sight) —
// or a sweep at the aimed point (the old Sweeping Lens, the Mist Sweeper). Its circle grows with my level.
bool World::sweep(Unit& u, const ItemDef& d, std::int32_t x, std::int32_t y) {
    if (!allows(Mech::Wards) || d.sweep_ms <= 0) return false;
    const std::int32_t lv = std::clamp(u.level, 1, 18);
    const std::int32_t r = d.sweep_r18 > 0 ? d.sweep_r + (d.sweep_r18 - d.sweep_r) * (lv - 1) / 17 : d.sweep_r;
    if (d.sweep_point) {
        const std::int64_t reach = classic510::extend(d.prange > 0 ? d.prange : kWardRange, d.group == ItemGroup::Special ? u.classic_state.extras.trinket_pct : 0), dd = isqrt(dist2(x, y, u.ux(), u.uy()));
        const std::int32_t px = dd > reach ? u.ux() + std::int32_t((x - u.ux()) * reach / dd) : x;
        const std::int32_t py = dd > reach ? u.uy() + std::int32_t((y - u.uy()) * reach / dd) : y;
        place_ward(u, px, py, WardId::SweepSpot, r, r, d.sweep_ms);
        Unit& w = units_pending_.back();
        w.tsight_sees = d.sweep_sees, w.tsight_disables = d.sweep_disables;
        return true;
    }
    u.tsight = r, u.tsight_until = u.sweep_until = now_ms + d.sweep_ms;
    u.tsight_sees = d.sweep_sees, u.tsight_disables = d.sweep_disables;
    return true;
}

// trinket charges come back one by one (faster at a higher average level); refilling items fill up in the shop (Sightstone)
void World::trinket_step(Unit& u) {
    for (std::size_t sl = 0; sl < u.items.size(); ++sl) {
        if (u.items[sl] < 0) {
            u.item_recharge[sl] = 0;
            continue;
        }
        const ItemDef& d = kItems[std::size_t(u.items[sl])];
        if (d.refill && d.charges && u.alive && in_shop(u)) u.item_charges[sl] = d.charges;
        if (d.recharge_ms <= 0 || !d.charges) continue;
        if (u.item_charges[sl] >= d.charges) {
            u.item_recharge[sl] = 0;
            continue;
        }
        if (!u.item_recharge[sl]) {
            const std::int64_t lv = std::clamp(average_level(), 1, 18);
            const auto duration=d.recharge_lv18_ms > 0 ? d.recharge_ms + (d.recharge_lv18_ms - d.recharge_ms) * (lv - 1) / 17 : d.recharge_ms;
            const int haste=sl==kSpecialSlot && !inspiration::memento_haste(u) ? 6*u.inspiration_state.mementos : 0;
            u.item_recharge[sl]=now_ms+duration*100/(100+haste);
        } else if (now_ms >= u.item_recharge[sl]) {
            ++u.item_charges[sl];
            u.item_recharge[sl] = 0;
        }
    }
}

// Only opted-in movement spells spend the resolved ability amount on a shield.
void World::grant_mobility_shield(Unit& caster, const SkillDef& d, Slot slot, std::uint32_t target) {
    Unit* ally = find(target);
    if (!ally || !ally->alive || ally->team != caster.team || ally->kind != UnitKind::Champion ||
        !d.targeted || d.ally_cc != StatusKind::Shield || d.ally_cc_ms <= 0) return;
    auto amount = std::int64_t(resolved(caster,slot).damage) * 100;
    const auto hp = std::max<std::int64_t>(1, ally->stats.health.total());
    if (d.ally_shield_amp_pct && d.ally_shield_threshold_pct < 100) {
        const auto cap = hp * (100 - d.ally_shield_threshold_pct);
        const auto missing = std::clamp<std::int64_t>((hp - ally->hp) * 100, 0, cap);
        const auto bonus = missing * d.ally_shield_amp_pct * 100 / cap;
        amount += amount * bonus / 10'000;
    }
    const auto raw = std::int32_t(std::clamp<std::int64_t>(amount, 0, 100'000'000));
    const auto shield = lol_given_shield(&caster, sorcery::support(*this, caster, *ally, d, raw), ally);
    if (shield <= 0) return;
    ally->st.add(StatusKind::Shield, now_ms + d.ally_cc_ms, shield, caster.id, status_rule(d));
    ally->shield_sub = std::uint8_t(d.sub);
    caster.stat_shielding += shield / 100;
}

// a point-and-click skill cast on an ally ("where it makes sense", SkillDef target_side; the command checked the side): no damage, no enemy
// crowd control; the ally gets the skill's ally effect (ally_cc), a dash / blink goes to them. An ally skill (heal, shield) acts as usual.
bool World::ally_cast(Unit& u, const SkillDef& d, std::uint32_t target) {
    Unit* t = find(target);
    if (!t || !t->alive || t->team != u.team || d.ally) return false;
    if (d.ally_cc != StatusKind::Count && d.ally_cc_ms > 0) {
        const auto key = slot_of(u, &d);
        const int rk = key < u.ab.size() ? std::max(0, int(u.ab[key].rank) - 1) : 0;
        const int duration = std::clamp(d.ally_cc_ms + rk*d.ally_cc_ms_rank, 0, 120'000);
        if (d.companion_ally_ms > 0) {
            u.companion_host = t->id;
            u.companion_until = now_ms + d.companion_ally_ms;
        }
        std::int32_t amount = d.ally_cc_val * 100;
        if (d.direct_hit && target_side_of(d) == 2 && d.ally_cc == StatusKind::Shield) {
            if (const auto sl = slot_of(u, &d); sl < u.skill.size())
                amount = std::int32_t(std::clamp<std::int64_t>(resolved(u, Slot(sl)).damage, 0, 1'000'000) * 100);
            Effect wrap{};
            wrap.kind = FxKind::Burst;
            wrap.def = &d;
            wrap.owner = u.id;
            wrap.target = t->id;
            wrap.team = u.team;
            wrap.x = t->x;
            wrap.y = t->y;
            wrap.radius = 120;
            wrap.visual_only = true;
            wrap.arm_ms = now_ms;
            wrap.end_ms = now_ms + duration;
            spawn_fx(wrap);
        }
        const int bonus = d.ally_cc == StatusKind::Haste ?
            int(std::int64_t(std::max(0,u.stats.ability_power))*d.ally_haste_ap/10'000) : 0;
        const std::int32_t val = d.ally_cc == StatusKind::Shield ?
            lol_given_shield(&u, sorcery::support(*this, u, *t, d, amount), t) : lol_buff(&u, d.ally_cc_val + bonus);
        if (d.ally_attack_bp)
            add_timed_stat(*t, StatKey::AttackSpeed, d.ally_attack_bp + rk*d.ally_attack_rank_bp,
                           true, duration, 1, u.id, status_rule(d));
        if (d.ally_cc != StatusKind::Shield) sorcery::support(*this, u, *t, d, 0);
        t->st.add(d.ally_cc, now_ms + duration, val, u.id, status_rule(d));  // ([U-739])
        // An ally-only haste cast returns before the usual self-buff path.
        if (t!=&u && d.ally_cc==StatusKind::Haste && d.self_cc==StatusKind::Haste && d.self_cc_ms>0 &&
            d.kind!=SkillKind::Dash && d.kind!=SkillKind::Blink)
            apply_cc(u.stats, u.id, u, d.self_cc, d.self_cc_ms, d.self_cc_val, d.sub, status_rule(d));
    }
    // A selected ally can set the direction of a hostile beam or be swallowed.
    // These have their own resolution after the immediate ally status above.
    if (target_side_of(d) == 2 && ((d.kind == SkillKind::Cone && d.geo == Geo::Line) || (d.devour & 2))) return false;
    return d.kind != SkillKind::Dash && d.kind != SkillKind::Blink;
}

}  // namespace em

namespace em {

// [sec-vision] [U-688] what a bot does about vision (every think, before its fight logic; bots.cpp): buys a beacon (control ward) and its
// level-9 trinket, places wards in the bushes ahead (where my team has no ward yet), sweeps before an objective, peeks far ahead with a
// far-eye, kills the enemy wards it sees, warns its team of a shimmer, casts its ally point-and-click skills on hurt allies. It obeys the
// fog like any player (it knows only what its team sees). true: it acted this think
bool World::bot_vision(Unit& u) {
    if (!u.alive || u.riding || u.casting || !allows(Mech::Wards)) return false;
    const ChampionDef& def = champions()[std::size_t(u.champ)];
    const bool support = def.role == Role::Support || def.role == Role::Tank, beat = (now_ms / 1'000 + u.id) % 3 == 0 && now_ms % 1'000 < 130;
    const auto [fx, fy] = fountain(u.team);
    const auto [ex, ey] = fountain(u.team == Team::FireNation ? Team::EarthNation : Team::FireNation);
    // ---- the shop: a beacon (supports always, the others from 8 min), the level-9 trinket by role
    if ((in_shop(u)) && beat) {
        for (std::size_t i = 0; i < kItems.size(); ++i) {
            const ItemDef& d = kItems[i];
            const WardDef* wd = ward_def_of(d.ward);
            if (!item_available(d, cfg.features, cfg.ruleset)) continue;
            const bool beacon = wd && !wd->stealth && wd->group == 2 && d.consumed;
            if (beacon && (support || now_ms > 480'000) && u.gold >= d.cost + 300 && std::ranges::find(u.items, std::int16_t(i)) == u.items.end()) {
                command(u.id, {.kind = CmdKind::Buy, .item = std::int16_t(i)});
                break;
            }
            // [U-695] where the Dota-like / Smite-like section is on: a plain ward item (the Owl Totem, the Watcher Stone: Smite's Sky Idol),
            // supports from the start, the others from 8 min, one carried at a time (the Dota-like stock may say no)
            const bool plain = d.active == ItemActive::Ward && !d.ward && d.consumed && allowed().any_section(kSecDota | kSecSmite);
            if (plain && (support || now_ms > 480'000) && u.gold >= dota_item_price(d, d.cost) + 200 && std::ranges::find(u.items, std::int16_t(i)) == u.items.end()) {
                command(u.id, {.kind = CmdKind::Buy, .item = std::int16_t(i)});
                break;
            }
            const bool trinket9 = d.recharge_ms > 0 && d.level_req && d.group == ItemGroup::Special && u.level >= d.level_req && u.gold >= d.cost;
            const std::int16_t cur = u.items[kSpecialSlot];
            if (trinket9 && cur >= 0 && kItems[std::size_t(cur)].start_with && cur != std::int16_t(i) &&
                ((support && d.active == ItemActive::Sweep) || (!support && d.active == ItemActive::Ward && d.prange > 2'000) || (def.role == Role::Assassin && d.active == ItemActive::Sweep))) {
                command(u.id, {.kind = CmdKind::Buy, .item = std::int16_t(i)});
                break;
            }
        }
    }
    if (in_base(u)) return false;
    // ---- the enemy wards it sees: hit them (none of its foes' champions near)
    if (beat || (u.order.kind == OrderKind::Attack && find(u.order.target) && find(u.order.target)->ward)) {
        bool danger = false;
        for (const Unit& e : units) danger |= e.alive && e.team != u.team && e.kind == UnitKind::Champion && visible_to(u.team, e) && dist2(e.ux(), e.uy(), u.ux(), u.uy()) < 1'100LL * 1'100;
        if (!danger)
            for (const Unit& w : units)
                if (w.alive && w.ward_id && w.team != u.team && targetable(w) && visible_to(u.team, w) && dist2(w.ux(), w.uy(), u.ux(), u.uy()) < 800LL * 800) {
                    if (u.order.kind != OrderKind::Attack || u.order.target != w.id) command(u.id, {.kind = CmdKind::Attack, .target = w.id});
                    return true;
                }
    }
    // ---- a shimmer near: a danger ping there (its team learns where the hidden one is), now and then
    if (beat)
        for (const Unit& e : units)
            if (e.alive && e.team != u.team && e.kind == UnitKind::Champion && ghost_to(u.team, e) == 1 && dist2(e.ux(), e.uy(), u.ux(), u.uy()) < 1'500LL * 1'500) {
                command(u.id, {.kind = CmdKind::Ping, .slot = std::uint8_t(PingKind::Danger), .x = e.ux(), .y = e.uy()});
                break;
            }
    // ---- its ward items, trinkets and sweepers
    for (int sl = 0; sl < kItemSlots; ++sl) {
        if (u.items[std::size_t(sl)] < 0 || u.item_cd_ms[std::size_t(sl)] > now_ms) continue;
        const ItemDef& d = kItems[std::size_t(u.items[std::size_t(sl)])];
        if ((d.recharge_ms > 0 || d.refill) && d.charges && !u.item_charges[std::size_t(sl)]) continue;
        if (d.active == ItemActive::Sweep) {  // before an objective / a push: sweep the way
            const bool goal = (u.botm.goal == kGoalEpic || u.botm.goal == kGoalPickup || u.botm.goal == kGoalPush) &&
                              dist2(u.botm.goal_x, u.botm.goal_y, u.ux(), u.uy()) < 1'800LL * 1'800;
            if (goal || (support && beat && now_ms > 300'000 && random() % 6 == 0)) {
                command(u.id, {.kind = CmdKind::UseItem, .slot = std::uint8_t(sl), .x = u.botm.goal ? u.botm.goal_x : u.ux(), .y = u.botm.goal ? u.botm.goal_y : u.uy()});
                return true;
            }
            continue;
        }
        const WardDef* wd = d.active == ItemActive::Ward ? (d.ward ? ward_def_of(d.ward) : &ward_def(WardId::Watcher)) : nullptr;
        if (!wd || !beat) continue;
        const std::int32_t reach = classic510::extend(d.prange > 0 ? d.prange : kWardRange, d.group == ItemGroup::Special ? u.classic_state.extras.trinket_pct : 0);
        if (reach > 2'000) {  // a far-eye: a look far ahead toward the enemy base (every charge)
            const std::int64_t dd = std::max<std::int64_t>(1, isqrt(dist2(ex, ey, u.ux(), u.uy())));
            const std::int32_t px = u.ux() + std::int32_t((ex - u.ux()) * std::min<std::int64_t>(reach - 200, dd) / dd), py = u.uy() + std::int32_t((ey - u.uy()) * std::min<std::int64_t>(reach - 200, dd) / dd);
            command(u.id, {.kind = CmdKind::UseItem, .slot = std::uint8_t(sl), .x = px, .y = py});
            return true;
        }
        // a bush within reach, toward the enemy side, where my team sees nothing of its own wards (1 100); else a spot ahead of me
        const int cx = u.ux() / kCellUnits, cy = u.uy() / kCellUnits, r = reach / kCellUnits;
        int bx = -1, by = -1;
        std::int64_t best = INT64_MIN;
        for (int y = cy - r; y <= cy + r; y += 2)
            for (int x = cx - r; x <= cx + r; x += 2) {
                if (!Grid::in_bounds(x, y) || (x - cx) * (x - cx) + (y - cy) * (y - cy) > r * r || grid.at(x, y).bush() != Bush::Alive) continue;
                const std::int32_t wx = x * kCellUnits + kCellUnits / 2, wy = y * kCellUnits + kCellUnits / 2;
                const std::int64_t score = dist2(wx, wy, fx, fy) / 1'000 - dist2(wx, wy, ex, ey) / 1'000;
                if (score > best) best = score, bx = wx, by = wy;
            }
        const std::int32_t wx = bx >= 0 ? bx : u.ux() + std::int32_t((ex - u.ux()) * reach / std::max<std::int64_t>(1, isqrt(dist2(ex, ey, u.ux(), u.uy()))) * 3 / 4);
        const std::int32_t wy = bx >= 0 ? by : u.uy() + std::int32_t((ey - u.uy()) * reach / std::max<std::int64_t>(1, isqrt(dist2(ex, ey, u.ux(), u.uy()))) * 3 / 4);
        bool covered = false;
        for (const Unit& o : units) covered |= o.alive && o.ward_id && o.team == u.team && dist2(o.ux(), o.uy(), wx, wy) < 1'100LL * 1'100;
        if (covered || (bx < 0 && !wd->stealth)) continue;  // (a beacon only into a bush)
        command(u.id, {.kind = CmdKind::UseItem, .slot = std::uint8_t(sl), .x = wx, .y = wy});
        return true;
    }
    // ---- its ally point-and-click skills (heals, shields, buffs that go on an ally): on a hurt ally in a fight
    for (std::size_t s = 1; s < u.skill.size(); ++s) {
        const SkillDef* d = u.skill[s];
        if (!d || !d->targeted || !can_cast_now(u, Slot(s))) continue;
        const int side = target_side_of(*d);
        if (!(side == 1 || (side == 2 && allows(Mech::AllyTargets) && d->ally_cc != StatusKind::Count))) continue;
        const std::int64_t reach = resolved(u, Slot(s)).range + 50;
        for (const Unit& a : units)
            if (a.alive && a.team == u.team && a.kind == UnitKind::Champion && (a.id != u.id || side == 1) && now_ms - a.last_hurt_ms < 2'000 &&
                a.hp * 100 < a.stats.health.total() * 60 && edge_gap(u, a) <= reach) {
                command(u.id, {.kind = CmdKind::Cast, .slot = std::uint8_t(s), .target = a.id, .x = a.ux(), .y = a.uy()});
                return true;
            }
    }
    return false;
}

}  // namespace em
