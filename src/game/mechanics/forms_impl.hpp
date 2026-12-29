// Included once by kit.cpp. Form state belongs to the unit, never to shared skill definitions.
#pragma once
#include "game/world.hpp"
#include "game/match/layout.hpp"

namespace em {
namespace {
constexpr std::size_t qkey = std::size_t(Slot::Q), rkey = std::size_t(Slot::R);
constexpr const char* weapons[]{"Rifle", "Siphon", "Gravity", "Flame", "Disc"};

std::string queue_text(const Arsenal& a) {
    return std::format("{} {} / {} {} | next {} > {} > {}", weapons[a.main], a.ammo[a.main],
                       weapons[a.off], a.ammo[a.off], weapons[a.reserve[0]], weapons[a.reserve[1]], weapons[a.reserve[2]]);
}

bool at_cap(const World& w, const Unit& t) {
    const int cap = rule_value(RuleKey::LevelCap) / 100;
    const int limit = cap > 0 ? cap : w.trials_on() ? lol::kTrialLevelCap : 0;
    return (limit && t.level >= limit + t.cap_add) ||
           (mode_on(MB::Economy) && mode_rules()[MK::LevelCap] > 0 && t.level >= mode_rules()[MK::LevelCap]);
}

void clear_orders(Unit& u) {
    u.order = {};
    u.has_queued = false;
    u.windup_end_ms = 0;
    u.path.clear();
    u.waypoints.clear();
    u.path_i = 0;
    u.path_pending = false;
}

// A visual-only drop, scoped to this caster. No pickup definition or game object is required.
void end_spirit_marker(std::vector<Effect>& effects, const Unit& u, const Unit::Spirit& s) {
    for (Effect& e : effects)
        if (!e.dead && e.kind == FxKind::Dropped && !e.def && e.owner == u.id &&
            e.ux() == s.x && e.uy() == s.y && e.end_ms == s.until) e.dead = true;
}
}  // namespace

bool World::form_command(Unit& u, const Cmd& c) {
    const bool passive = c.kind == CmdKind::Cast && c.slot == std::uint8_t(Slot::P);
    if (!passive && c.kind != CmdKind::AttackMove && c.kind != CmdKind::Attack) return false;
    const auto kind = u.innate();
    if (u.kind != UnitKind::Champion || (kind != Innate::Possession &&
        (!passive || (kind != Innate::DualPath && kind != Innate::TimeBank && kind != Innate::Arsenal)))) return false;
    const auto tell = [&](std::string text) { refuse(u, std::move(text)); return true; };
    if (kind == Innate::Arsenal) return tell(queue_text(u.arsenal));
    if (c.kind != CmdKind::Attack && !Grid::in_bounds(c.x / kCellUnits, c.y / kCellUnits)) return passive;
    auto spirit = u.spirits.end();
    if (kind == Innate::Possession) {
        const Unit* corpse = c.kind == CmdKind::Attack ? find(c.target) : nullptr;
        if (c.kind == CmdKind::Attack && (!corpse || corpse->alive)) return false;
        auto best = std::int64_t(150 * 150 + 1);
        for (auto it = u.spirits.begin(); it != u.spirits.end(); ++it) {
            if (it->until <= now_ms) continue;
            const auto dd = dist2(it->x, it->y, corpse ? corpse->ux() : c.x, corpse ? corpse->uy() : c.y);
            if (dd < best) best = dd, spirit = it;
        }
        if (spirit == u.spirits.end()) return passive && tell("Aim at a fallen spirit within attack range");
    }
    if (u.casting || u.channel_end_ms || u.vanish_until > now_ms || u.pulled || u.riding || u.ride_on ||
        u.st.has(StatusKind::Break) || !u.st.can_cast() || !targetable(u)) return tell("Cannot use the passive now");
    if (kind == Innate::DualPath) {
        auto& p = u.paths;
        if (p.chosen) return tell(p.chosen == 1 ? "Melee form" : "Ranged form");
        if (!p.first) return tell(std::format("Melee {} + ranged {} / {}", p.melee, p.ranged, p.goal));
        if (!in_base(u)) return tell("Return to base. Aim left for melee or right for ranged");
        const int request = c.x < u.ux() ? 1 : 2;
        if (!p.available(request, now_ms))
            return tell(std::format("Other form ready in {} s", (p.other_at - now_ms + 999) / 1000));
        p.chosen = request;
        add_feed(std::format("{} chose the {} path", u.name, request == 1 ? "melee" : "ranged"));
        return true;
    }
    if (kind == Innate::TimeBank) {
        auto& bank = u.bank;
        if (now_ms < bank.ready_at)
            return tell(std::format("{} XP stored, ready in {} s", bank.half_xp / 2, (bank.ready_at - now_ms + 999) / 1000));
        Unit* ally = nullptr;
        auto best = std::int64_t(150 * 150 + 1);
        for (Unit& t : units) {
            if (t.kind != UnitKind::Champion || t.team != u.team || &t == &u || !targetable(t) ||
                edge_gap(u, t) > 875 || at_cap(*this, t)) continue;
            const auto dd = dist2(c.x, c.y, t.ux(), t.uy());
            if (c.target == t.id || dd < best) ally = &t, best = dd;
            if (c.target == t.id) break;
        }
        if (!ally) return tell(std::format("{} XP stored. Aim at an ally within 875", bank.half_xp / 2));
        const auto need = total_xp_to(std::uint32_t(ally->level + 1)) - ally->xp;
        if (mode_xp(*ally, 1000) <= 0) return tell("Experience is disabled");
        if (!bank.transfer(need, now_ms))
            return tell(std::format("{} XP stored, {} needed", bank.half_xp / 2, need));
        u.ab[std::size_t(Slot::P)].cd_end_ms = bank.ready_at;
        credit_xp(*ally, need);
        if (!at_cap(*this, u) && mode_xp(u, 1000) > 0) credit_xp(u, need);
        add_feed(std::format("{} shared {} XP with {}", u.name, need, ally->name));
        return true;
    }
    if (!auto_allowed(u) || u.attack_ready_ms > now_ms) return tell("Attack not ready");
    const auto travelling = [&u](const Effect& e) { return e.dash && !e.dead && e.owner == u.id; };
    if (std::ranges::any_of(fx, travelling) || std::ranges::any_of(fx_pending_, travelling))
        return tell("Finish your dash before taking a spirit");
    const auto reach = std::int64_t(u.attack_range) + 100;
    if (dist2(u.ux(), u.uy(), spirit->x, spirit->y) > reach * reach) return tell("Move closer to the spirit");
    clear_orders(u);
    u.taking = *spirit;
    if (spirit->x != u.ux() || spirit->y != u.uy()) u.face = dir_of(spirit->x - u.ux(), spirit->y - u.uy());
    end_spirit_marker(fx, u, *spirit);
    end_spirit_marker(fx_pending_, u, *spirit);
    u.spirits.erase(spirit);
    u.attack_motion.begin(now_ms);
    u.take_at = now_ms + 1000;
    return true;
}

void World::form_takedown(Unit& u, const Unit& dead) {
    if (u.kind != UnitKind::Champion || dead.kind != UnitKind::Champion || u.team == dead.team || u.st.has(StatusKind::Break)) return;
    if (u.innate() == Innate::DualPath) {
        const bool unlocked = u.paths.first;
        u.paths.gain(dead.stats.range == Range::Melee, 12, now_ms);
        if (!unlocked && u.paths.first)
            refuse(u, u.paths.first == 1 ? "Melee form ready. Aim P left at base" : "Ranged form ready. Aim P right at base");
        return;
    }
    if (u.innate() != Innate::Possession || !u.alive || dead.champ < 0 ||
        std::ranges::none_of(u.spirit_hits, [&](const auto& hit) {
            return hit.first == dead.id && hit.second >= now_ms - 3000;
        })) return;
    std::erase_if(u.spirit_hits, [&](const auto& hit) { return hit.first == dead.id; });
    const auto& s = u.spirits.emplace_back(Unit::Spirit{dead.champ, dead.q_pick, dead.ux(), dead.uy(), dead.stats.health.total(), now_ms + 8000});
    Effect e;
    e.kind = FxKind::Dropped;
    e.team = u.team;
    e.owner = u.id;
    e.x = s.x * kSub;
    e.y = s.y * kSub;
    e.radius = 90;
    e.end_ms = s.until;
    fx_pending_.push_back(e);
    refuse(u, "Attack-move or press P over the spirit within 8 s");
}

void World::finish_possession(Unit& u) {
    if (!u.possession_until) return;
    u.possession_until = 0;
    u.look_champ = -1;
    u.look_all = false;
    u.look_until = 0;
    for (auto k = qkey; k <= rkey; ++k) {
        lol_give_back(u, k);
        u.lent[k] = {};
        u.ab[k] = u.saved_keys[k - qkey];
    }
    u.saved_keys = {};
    u.auto_mode = u.auto_mode_back = 0;
    u.auto_mode_until = 0;
    u.auto_ammo = -1;
    u.emp_hits = 0;
    u.emp_def = nullptr;
    u.charge_from_ms = 0;
    if (u.order.kind == OrderKind::Cast) u.order = {};
    u.has_queued = false;
    recompute_stats(u);
}

void World::form_death(Unit& u) {
    u.rifle_until = u.gravity_until = 0;
    u.rifle_owner = u.gravity_owner = 0;
    if (u.innate() == Innate::Arsenal) {
        const Unit::Spirit sentry{.x = u.arsenal.sentry_x, .y = u.arsenal.sentry_y, .until = u.arsenal.sentry_until};
        end_spirit_marker(fx, u, sentry);
        end_spirit_marker(fx_pending_, u, sentry);
        u.arsenal.volley_left = 0;
        u.arsenal.sentry_until = 0;
    }
    if (u.innate() != Innate::Possession) return;
    finish_possession(u);
    u.take_at = 0;
    u.taking = {};
    for (const auto& s : u.spirits) {
        end_spirit_marker(fx, u, s);
        end_spirit_marker(fx_pending_, u, s);
    }
    u.spirits.clear();
    u.spirit_hits.clear();
}

void World::form_resolve(const Unit& u, Slot s, ResolvedAbility& r) const {
    if (u.innate() == Innate::TimeBank && s == Slot::P) r.cooldown_ms = 120'000;
    if (u.possession_until && s >= Slot::Q && s <= Slot::E) r.cost = 0;
    if (u.innate() == Innate::DualPath && u.paths.chosen == 2) {
        if (s == Slot::W) r.range += 200;
        if (s == Slot::R) r.range = 750;
        if (s == Slot::E) r.cooldown_ms = std::min<std::int64_t>(r.cooldown_ms, 8000);
    }
    if (u.innate() != Innate::Arsenal) return;
    if (s == Slot::W) r.cooldown_ms = 800, r.cast_time_ms = 250;
    if (s != Slot::Q) return;
    constexpr int ranges[]{1450, 550, 0, 650, 475}, casts[]{400, 0, 300, 400, 250};
    r.range = ranges[u.arsenal.main];
    r.cast_time_ms = casts[u.arsenal.main];
    r.cooldown_ms = r.cooldown_ms * u.arsenal.q_ms(u.level) / 10'000;
}

void World::arsenal_switch(Unit& u, int cost) {
    auto& a = u.arsenal;
    auto& q = u.ab[qkey];
    a.cooldown[a.main] = q.cd_end_ms;
    if (!cost) a.swap_hands();
    else if (!a.spend(cost)) {
        u.auto_ammo = std::int16_t(a.ammo[a.main]);
        return;
    }
    u.auto_ammo = std::int16_t(a.ammo[a.main]);
    q.cd_end_ms = a.cooldown[a.main];
    recompute_stats(u);
    refuse(u, queue_text(a));
}

void World::arsenal_hit(Unit& u, Unit& t, int weapon, int dealt, int power, bool ability) {
    if (u.team == t.team || t.is_structure() || t.ward || u.st.has(StatusKind::Break)) return;
    const auto lv = std::clamp(u.level - 1, 0, 17);
    if (weapon == Arsenal::Siphon && u.alive && dealt > 0) {
        const int bp = ability ? 500 + 1500 * lv / 17 : 200 + 600 * lv / 17;
        heal(u, int(std::int64_t(dealt) * bp / 10'000), &u);
    }
    if (weapon == Arsenal::Rifle && ability && t.alive) {
        t.rifle_owner = u.id;
        t.rifle_until = now_ms + 4500;
        if (u.team != Team::Neutral) {
            auto& shown = t.shown_until[team_slot(u.team)];
            shown = std::max(shown, t.rifle_until);
        }
    }
    if (weapon == Arsenal::Gravity && t.alive) {
        t.gravity_owner = u.id;
        t.gravity_until = now_ms + 2500;
        apply_cc(u.stats, u.id, t, StatusKind::Slow, 2500, 15, SubElement::Physical);
        apply_cc(u.stats, u.id, t, StatusKind::Slow, 700, 30, SubElement::Physical);
    }
    if (weapon == Arsenal::Flame && power > 0) {
        const auto dir = dir_of(t.ux() - u.ux(), t.uy() - u.uy());
        const auto saved = dmg_tag_;
        dmg_tag_ = {DmgFrom::Passive};
        for (Unit& enemy : units) {
            if (&enemy == &t || enemy.team == u.team || enemy.is_structure() || !targetable(enemy)) continue;
            const auto dx = std::int64_t(enemy.ux() - t.ux()), dy = std::int64_t(enemy.uy() - t.uy());
            const auto along = dx * dir.x + dy * dir.y;
            if (along <= 0 || along > 300LL * kOne || std::abs(dx * dir.y - dy * dir.x) > along / 2 + 40 * kOne) continue;
            const int pct = enemy.kind == UnitKind::Minion ? (u.level < 9 ? 23 : 30) : (u.level < 9 ? 75 : 100);
            deal_damage(&u, enemy, int(std::int64_t(power) * pct / 100), SubElement::Physical, true, false);
        }
        dmg_tag_ = saved;
    }
}

bool World::arsenal_cast(Unit& u, Slot s, int x, int y, const ResolvedAbility& r) {
    if (s == Slot::W) {
        arsenal_switch(u, 0);
        return true;
    }
    if (s != Slot::Q) return false;
    auto& a = u.arsenal;
    const auto weapon = a.main, off = a.off;
    arsenal_switch(u, 10);
    if (weapon == Arsenal::Rifle) return false;  // the ordinary skill projectile
    if (weapon == Arsenal::Siphon) {
        a.volley_left = 6;
        a.volley_at = now_ms;
        a.volley_off = off;
        return true;
    }
    const auto dir = dir_of(std::int64_t(x) - u.ux(), std::int64_t(y) - u.uy());
    if (weapon == Arsenal::Disc) {
        const auto distance = std::min<std::int64_t>(475, isqrt(dist2(u.ux(), u.uy(), x, y)));
        a.sentry_x = u.ux() + int(dir.x * distance / kOne);
        a.sentry_y = u.uy() + int(dir.y * distance / kOne);
        a.sentry_until = now_ms + 6000;
        a.sentry_at = now_ms + 250;
        a.sentry_weapon = off;
        Effect e;
        e.kind = FxKind::Dropped;
        e.team = u.team;
        e.owner = u.id;
        e.x = a.sentry_x * kSub;
        e.y = a.sentry_y * kSub;
        e.radius = 55;
        e.end_ms = a.sentry_until;
        fx_pending_.push_back(e);
        return true;
    }
    const auto saved = dmg_tag_;
    for (Unit& t : units) {
        if (!u.alive || t.team == u.team || t.is_structure() || t.ward || !targetable(t)) continue;
        if (weapon == Arsenal::Gravity) {
            if (t.gravity_owner != u.id || t.gravity_until <= now_ms) continue;

        } else {
            const auto dx = std::int64_t(t.ux() - u.ux()), dy = std::int64_t(t.uy() - u.uy());
            const auto along = dx * dir.x + dy * dir.y;
            if (along <= 0 || dx * dx + dy * dy > 650 * 650 || 100 * std::abs(dx * dir.y - dy * dir.x) > along * 36) continue;
        }
        // Only a valid mark or an in-cone target can spend a spell shield.
        const bool gravity = weapon == Arsenal::Gravity;
        if (t.st.has(StatusKind::SpellShield) && t.st.block_spell(std::uint16_t(kSpellDamage | (gravity ? kSpellCc : 0)))) continue;
        if (gravity) {
            t.gravity_until = 0;
            apply_cc(u.stats, u.id, t, StatusKind::Root, 1000, 0, SubElement::Physical);
        }
        dmg_tag_ = {DmgFrom::Skill, std::uint8_t(Slot::Q)};
        const auto hp = t.hp;
        deal_damage(&u, t, int(r.damage), SubElement::Physical, weapon != Arsenal::Gravity, false);
        if (weapon == Arsenal::Flame) arsenal_hit(u, t, off, hp - std::max(0, t.hp), int(r.damage), true);
    }
    dmg_tag_ = saved;
    return true;
}

void World::form_step(Unit& u) {
    const auto kind = u.innate();
    if (kind == Innate::TimeBank) {
        if (now_ms >= u.bank.next) {
            const bool enabled = !u.st.has(StatusKind::Break) && std::ranges::any_of(units, [&](const Unit& t) {
                return t.kind == UnitKind::Champion && t.team == u.team && !at_cap(*this, t);
            });
            u.bank.step(u.level, now_ms, enabled);
        }
        if (u.alive && u.bot && now_ms >= u.bank.ready_at && u.bank.half_xp > 0) {
            for (const Unit& t : units)
                if (&t != &u && t.kind == UnitKind::Champion && t.team == u.team && targetable(t) && edge_gap(u, t) <= 875 &&
                    !at_cap(*this, t) && total_xp_to(std::uint32_t(t.level + 1)) - t.xp <= u.bank.half_xp / 2) {
                    form_command(u, {.kind = CmdKind::Cast, .slot = std::uint8_t(Slot::P), .target = t.id});
                    break;
                }
        }
        return;
    }
    if (!u.alive) return;
    if (kind == Innate::DualPath && u.bot && u.paths.first && !u.paths.chosen && in_base(u)) {
        form_command(u, {.kind = CmdKind::Cast, .slot = std::uint8_t(Slot::P), .x = u.ux() + (u.paths.first == 1 ? -1 : 1)});
        return;
    }
    if (kind == Innate::Possession) {
        std::erase_if(u.spirit_hits, [&](const auto& hit) { return hit.second < now_ms - 3000; });
        std::erase_if(u.spirits, [&](const auto& s) { return s.until <= now_ms; });
        if (u.possession_until && now_ms >= u.possession_until) {
            if (u.casting && u.cast.slot >= qkey && u.cast.slot < rkey) u.casting = false;
            finish_possession(u);
        }
        if (u.bot && !u.take_at && !u.spirits.empty() && now_ms >= u.attack_ready_ms)
            for (const auto& s : u.spirits) {
                const auto reach = std::int64_t(u.attack_range) + 100;
                if (dist2(u.ux(), u.uy(), s.x, s.y) > reach * reach) continue;
                form_command(u, {.kind = CmdKind::Cast, .slot = std::uint8_t(Slot::P), .x = s.x, .y = s.y});
                break;
            }
        if (!u.take_at || u.take_at > now_ms) return;
        u.take_at = 0;
        const auto s = std::exchange(u.taking, {});
        if (s.champ < 0 || std::size_t(s.champ) >= champions().size()) return;
        finish_possession(u);
        u.x = s.x * kSub;
        u.y = s.y * kSub;
        place_on_walkable(u);
        const auto& body = champions()[std::size_t(s.champ)];
        u.possession_until = now_ms + 10'000;
        u.look_champ = s.champ;
        u.look_until = u.possession_until;
        u.look_all = true;
        const SkillDef* basic[]{s.q >= 0 && std::size_t(s.q) < q_options().size() ? &q_options()[std::size_t(s.q)] : nullptr, &body.w, &body.e};
        for (auto k = qkey; k <= rkey; ++k) {
            lol_give_back(u, k);
            u.saved_keys[k - qkey] = u.ab[k];
            if (k == rkey) {
                u.ab[k].cd_end_ms = now_ms + 1000;
                u.ab[k].rank = std::max<std::uint8_t>(1, u.ab[k].rank);
                continue;
            }
            const auto* skill = basic[k - qkey];
            if (!skill || skill->kind == SkillKind::None) continue;
            lol_borrow(u, k, skill, u.possession_until, false);
            lol_lend_now(u, k);
            const auto rank = u.ab[k].rank;
            u.ab[k] = {};
            u.ab[k].rank = rank;
        }
        const auto& st = u.stats;
        const auto bp = 200 + (250LL * st.attack.bonus + 200LL * st.ability_power +
                              40LL * st.health.bonus + 500LL * st.attack_speed.bonus) / 10'000;
        heal(u, int(std::int64_t(s.hp) * std::clamp<std::int64_t>(bp, 0, 10'000) / 10'000), &u);
        recompute_stats(u);
        add_feed(std::format("{} took the form of {}", u.name, body.name));
        return;
    }
    if (kind != Innate::Arsenal) return;
    auto& a = u.arsenal;
    const bool volley = a.volley_left > 0 && now_ms >= a.volley_at;
    if (!volley && (a.sentry_until <= now_ms || now_ms < a.sentry_at)) return;
    const int x = volley ? u.ux() : a.sentry_x, y = volley ? u.uy() : a.sentry_y;
    const auto weapon = volley ? (a.volley_left % 2 ? a.volley_off : Arsenal::Siphon) : a.sentry_weapon;
    if (volley) --a.volley_left, a.volley_at = now_ms + 250;
    else a.sentry_at = now_ms + 800;
    Unit* nearest = nullptr;
    auto best = std::int64_t(550 * 550 + 1);
    for (Unit& t : units) {
        if (t.team == u.team || !targetable(t) || t.is_structure() || t.ward || !visible_to(u.team, t)) continue;
        const auto distance = dist2(x, y, t.ux(), t.uy());
        if (distance < best) nearest = &t, best = distance;
    }
    if (!nearest) return;
    const auto saved = dmg_tag_;
    dmg_tag_ = {DmgFrom::Skill, std::uint8_t(Slot::Q)};
    const int hp = nearest->hp, damage = u.stats.attack.total() / (volley ? 300 : 150);
    deal_damage(&u, *nearest, damage, SubElement::Physical, true, false);
    arsenal_hit(u, *nearest, weapon, hp - std::max(0, nearest->hp), damage, true);
    dmg_tag_ = saved;
}

}  // namespace em
