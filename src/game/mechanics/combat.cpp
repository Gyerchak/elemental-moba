// Damage [X-15][U-40][U-136], CC [U-127], knock-back, autoattacks edge to edge [U-41][U-55][U-56][U-133], kills + rewards [X-11][X-12].
#include <algorithm>
#include <format>
#include "game/mobs/unit_tweaks.hpp"  // [U-698]
#include "game/match/dota_rules.hpp"
#include "game/match/layout.hpp"
#include "game/mechanics/element_rules.hpp"
#include "game/mobs/monsters.hpp"
#include "game/mobs/turrets.hpp"
#include "game/world.hpp"
#include "game/mechanics/held_attack.hpp"
#include "game/mechanics/cc_canister.hpp"
#include "game/mechanics/growth.hpp"
#include "game/loadout/insight.hpp"
#include "game/loadout/domination.hpp"
#include "game/loadout/sorcery.hpp"
#include "game/loadout/ward_runes.hpp"
#include "game/loadout/resolve.hpp"
#include "game/loadout/classic_hooks.hpp"
#include "game/loadout/reforged.hpp"
#include "game/loadout/inspiration.hpp"
#include "game/loadout/rune_page.hpp"

#include "game/mechanics/item_actives.hpp"

namespace em {
namespace {
// Whole points enter mitigation. Preserve the same floor and cap in the
// attack estimate and the live hit, including very small periodic hits.
std::int32_t passive_block(const Unit* src, const Unit& dst, std::int32_t points) {
    const auto* p = dst.skill[0];
    if (!p || p->kind != SkillKind::Passive || !p->damage_block || points < 2 ||
        dst.st.has(StatusKind::Break)) return points;
    const bool monster = src && (src->kind == UnitKind::Monster || src->kind == UnitKind::Boss);
    const int base = monster && p->monster_block ? p->monster_block : p->damage_block;
    const int bonus = int(std::int64_t(std::max(0,dst.stats.ability_power))*p->damage_block_ap/10000);
    return points - std::min(points/2,base+bonus);
}
} // namespace

void World::heal(Unit& u, std::int32_t hundredths, const Unit* from) {
    if (!u.alive) return;
    // [U-484] the giver's heal power first, then [U-481] what the receiver gets (lol.cpp); [sec-modes] the mode's healing rules
    const std::int32_t before = u.hp;
    const auto restored = lol_healing(u, mode_heal(from, u, lol_given_heal(from, u, hundredths)));
    u.hp = std::int32_t(std::min<std::int64_t>(u.stats.health.total(), u.hp + restored));
    if (u.loadout.league.era == 2 && restored > u.hp - before)
        reforged::excess(*this,u,int(std::min<std::int64_t>(restored - (u.hp - before), 200000000)));
    if (u.hp > before) u.last_heal_ms = now_ms;  // [U-740]
    mode_healed(u, from, u.hp - before);
    if (u.attached_to) dota_share_heal(u, hundredths);  // [U-614] attached: a part goes to the ally (dota.cpp)
}

// [U-695] D10 (world.hpp Block): the one immunity check
bool World::blocks_effect(const Unit& dst, Block what, bool by_enemy, StatusKind cc) const {
    const bool spell_immune = by_enemy && dst.immune_until > now_ms;  // [U-614] (dota_spell_immunity, dota.cpp)
    switch (what) {
        case Block::AnyDamage: return dst.st.has(StatusKind::Invulnerable) || dst.st.has(StatusKind::Stasis);  // ([U-589] a statue)
        case Block::MagicDamage:
        case Block::EnemyTarget: return spell_immune;
        case Block::PhysicalDamage: return dst.st.has(StatusKind::Ethereal) && allows(Mech::Ethereal);  // [sec-dota]
        case Block::Cc: return (dst.st.has(StatusKind::Stasis) && cc != StatusKind::Stasis) || dst.st.immune_to(cc_group(cc));  // [U-589][U-476][U-614]
        case Block::Death: return dst.st.has(StatusKind::Invulnerable) || dst.st.has(StatusKind::Undying) || dst.st.has(StatusKind::Stasis);
    }
    return false;
}

void World::apply_cc(const Stats& src_stats, std::uint32_t src_id, Unit& dst, StatusKind k, std::int32_t ms,
                     std::int32_t value, SubElement sub, StackRule rule) {
    if (k == StatusKind::Count || ms <= 0 || !dst.alive) return;
    if (dst.take_at && src_id != dst.id) {
        const auto* source = find(src_id);
        if (!source || source->kind != UnitKind::Turret) return;
    }
    if (dst.is_structure()) return;
    if (dst.spirit_body && src_id != dst.id) {  // [avl-b2] [U-719] E1 a left body: an enemy's crowd control wakes its spirit and holds it
        const Unit* src = find(src_id);
        if (Unit* m = find(dst.master); !spirit_body_hit(src, dst) && m) apply_cc(src_stats, src_id, *m, k, ms, value, sub, rule);
        return;
    }
    if (k == StatusKind::Bloodbound && value > 0) value = puppet_value(src_id, dst, value);  // [avl-b2] E3 one more puppet (or a plain hold)
    if (blocks_effect(dst, Block::Cc, true, k)) return;  // [U-589] nothing lands on a statue; [U-476] debuff immunity ([U-614] or only to some groups)
    if (smite_cc_immune(dst, k)) return;         // [U-614] Smite-like: just after a hard CC (smite.cpp)
    if ((k == StatusKind::ShieldBreak || k == StatusKind::Charm) && !lol_rules(cfg.ruleset)) return;  // [U-612][U-605] League section only
    if (const Mech m = status_mech(k); m != Mech::Count && !allows(m)) return;  // [U-591] not allowed in this match
    // [U-344] a wet unit does not catch fire (the hit that dried it counts as wet too)
    if (!league_combat() && k == StatusKind::Burn && (dst.st.has(StatusKind::Wet) || dst.dried_ms == now_ms)) return;
    if (const StatusKind was = k; !bending_cc(dst, src_id, k, ms, value) || (k != was && blocks_effect(dst, Block::Cc, true, k))) return;  // [fin-bending] [U-59] (bending_cc.cpp)
    if (dst.kind == UnitKind::Boss && is_cc(k) && k != StatusKind::Slow && !is_cold_slow(k)) return;
    if (is_cc(k) && src_id != dst.id) {  // [U-588] an enemy's crowd control: CC evasion, then critical CC and "very" (chances.cpp)
        const Unit* src = find(src_id);
        if ((!src || src->team != dst.team) && !enemy_cc(src_stats, dst, k, ms, value)) return;
    }
    if (canister::immobilizes(k) && canister::intercept(*this, dst, src_id, cc_group(k))) return;
    // [U-218] slow resistance: ice slows and other slows are resisted separately (cap 80 %)
    if (k == StatusKind::Slow || is_cold_slow(k)) {  // ([fin-bending] [U-59] the cold slows are ice slows)
        const std::int32_t res = sub == SubElement::Ice || is_cold_slow(k) ? dst.stats.slow_resist_ice : dst.stats.slow_resist;
        value = value * (10'000 - std::clamp(res, 0, kMaxSlowResist)) / 10'000;
    }
    // [U-190] swimming: freezing / slowing CC lasts 50 % longer
    if (dst.st.has(StatusKind::Swimming) && (k == StatusKind::Frozen || k == StatusKind::Slow || is_cold_slow(k) || k == StatusKind::IceRoot)) ms = ms * 3 / 2;
    if (k == StatusKind::Leash && !dst.st.has(StatusKind::Leash)) dst.leash_x = dst.ux(), dst.leash_y = dst.uy();  // [sec-dota] where the leash holds it
    if (!dst.st.apply(k, now_ms, ms, value, src_id, src_stats, dst.stats, rule)) return;  // [U-127] ([U-739] a "never" rule: it did not land)
    if (is_cc(k) && src_id != dst.id) dst.last_cc_ms = now_ms;  // [U-740] (each tick it stays on: movement.cpp)
    if (is_cc(k) && squad_cleanse(dst, src_id, k)) return;  // [avl-b4] [U-719] an ally's passive (proc 8) cleansed it at once (legends.cpp)
    if (dst.innate() == Innate::MartialPoise || growth::has_star_basics(dst))
        growth::interrupt_effects(fx, dst, now_ms);
    if (is_cc(k) && dst.kind == UnitKind::Champion) {
        auto* from=find(src_id);
        resolve_path::landed(*this,from,dst,k);
        insight::landed(*this,from,dst,k);
    }
    bending_cc_landed(dst, k);  // [fin-bending] [U-59]
    smite_hard_cc(dst, k);  // [U-614]
    if (dst.kind == UnitKind::Champion && is_cc(k)) {  // [U-343] the death recap lists crowd control too
        const Unit* src = find(src_id);
        TakenHit h{now_ms, src_id, dmg_tag_, 0, 0, std::uint8_t(sub), false};
        h.src_kind = std::uint8_t(src ? int(src->kind) : 255);
        h.src_extra = src ? unit_extra(*src) : 0;
        h.cc = std::uint8_t(k);
        h.cc_ms = ms;
        if (dst.taken.size() < 400) dst.taken.push_back(h);
    }
    interrupt(dst, interrupt_of(k));  // [U-337] the cast / channel decides
}

// [U-337] one place that breaks casts and channels — by their own rules (SkillDef::interrupt / channel_interrupt)
void World::interrupt(Unit& u, std::uint32_t event) {
    if (event == 0) return;
    if (u.casting) {
        const SkillDef* d = u.cast.slot < u.skill.size() ? u.skill[u.cast.slot] : nullptr;
        std::uint32_t mask = d && d->interrupt ? d->interrupt : kIntDefaultCast;
        // [U-508] chi block stops only the bending it blocks: a water block leaves a fire cast and weapon skills alone
        if (d && !chi_blocked(u, base_element(skill_sub(u, *d)))) mask &= ~std::uint32_t(kIntMute);
        if (mask & event) {
            // [U-672] combustion backfires: a cast of it broken by a stun-like hold, knock-up, silence or displacement does not
            // just stop, it blows up on the caster and the allies near them (step_backfires, next tick); a slow, root, blind,
            // freeze or mute only breaks it
            if (d && (event & kIntBackfire) && skill_sub(u, *d) == SubElement::Combustion &&
                rule_value(RuleKey::CombustionBackfire, u.kind == UnitKind::Champion ? u.champ : -1) > 0)
                backfires_.push_back({u.id, d, u.cast.slot});
            u.casting = false;
            u.windup_end_ms = 0;
        }
    }
    if (u.channel_end_ms && (u.channel_interrupt & event)) {
        u.channel_end_ms = 0;
        u.st.remove(StatusKind::Channel);
        u.order = {};
        std::erase_if(clouds, [&](const Cloud& c) { return c.kind == CloudKind::Arrival && c.owner == u.id; });  // nobody comes
    }
}

// [U-672] combustion backfires: the cast that was broken blows up on the caster, with the skill's own size and damage (by the rule
// value combustion_backfire_pct), and hurts every ally of theirs the blast touches. Never enemies, buildings, walls or the ground's
// elements; nobody's kill (like own lava: no kill, assist, gold or statistics), but the feed says what happened. The blast is a
// picture only (an effect that already went off); the damage is dealt here.
void World::step_backfires() {
    if (backfires_.empty()) return;
    const std::vector<Backfire> list = std::move(backfires_);
    backfires_.clear();
    for (const Backfire& b : list) {
        Unit* c = find(b.unit);
        if (!c || !c->alive || !b.def || b.slot >= c->skill.size()) continue;
        const SkillDef& d = *b.def;
        const std::int64_t pct = rule_value(RuleKey::CombustionBackfire, c->kind == UnitKind::Champion ? c->champ : -1);
        const ResolvedAbility r = resolved(*c, Slot(b.slot));
        const std::int64_t dmg = r.damage * pct / 10'000;
        if (dmg <= 0) continue;
        Effect e;
        e.kind = FxKind::Burst;
        e.team = c->team;
        e.owner = c->id;
        e.def = &d;
        e.sub = skill_sub(*c, d);
        e.flow = flow_of(e.sub);
        e.x = c->x;
        e.y = c->y;
        e.radius = std::int32_t(std::max<std::int64_t>(80, r.radius > 0 ? r.radius : r.width > 0 ? r.width / 2 : 150));
        e.arm_ms = now_ms;
        e.end_ms = now_ms + 300;
        e.next_tick_ms = now_ms;  // it has "gone off" already: step_effects does not hit with it
        fx.reserve(fx.size() + 64);  // (scorch() may add effects while it holds this one)
        Effect& f = spawn_fx(e);
        const Shape sh = shape_of(f);
        scorch(f, false);  // ([fin-bending] trees burn, but no burning patch: it is the caster's team's and burned the enemies standing there)
        add_feed(std::format("{}'s combustion backfired!", c->name));
        for (std::size_t i = 0; i < units.size(); ++i) {  // (by index: a death may add units)
            c = find(b.unit);                              // (the caster stays the source even if their own blast killed them)
            Unit& o = units[i];
            if (!c || !o.alive || o.team != c->team || o.is_structure() || o.kind == UnitKind::Inhibitor) continue;
            if (o.id != c->id && !touches(sh, hitbox(o))) continue;
            dmg_tag_ = {DmgFrom::Skill};
            dmg_tag_.slot = b.slot;
            own_lava_ = backfire_ = true;  // (own_lava_ is the "nobody's kill" switch; backfire_ words the kill feed)
            deal_damage(c, o, std::int32_t(dmg), e.sub, false, false, &c->stats);
            own_lava_ = backfire_ = false;
            dmg_tag_ = {};
        }
    }
}

// [fin-bending] [U-59] frostbite (FreezingDamage: cold, like a burn) and [U-614] bleeding (Bleed: physical, through the defence
// when it hits): every source's damage a second is gathered and dealt every 0.5 s through apply_hit, like burns (shields, numbers,
// statistics, the death recap: "damage over time"). A source of the victim's own team is nobody's (like own lava).
void World::step_dots(Unit& u) {
    for (int k = 0; k < u.st.size(); ++k)
        if (const Status& s = u.st[k]; s.kind == StatusKind::Bleed) u.bleed_acc += per_tick(s.value, tick, cfg.tick_hz), u.bleed_src = s.source;
        else if (s.kind == StatusKind::FreezingDamage) u.frost_acc += per_tick(s.value, tick, cfg.tick_hz), u.frost_src = s.source;
    const bool due = now_ms - u.dot_flush_ms >= 500;
    if (due) u.dot_flush_ms = now_ms;
    const auto flush = [&](std::int64_t& acc, std::uint32_t src, StatusKind k, SubElement sub, bool physical) {
        if (acc <= 0 || !u.alive || (!due && u.st.has(k))) return;
        std::int64_t d = std::min<std::int64_t>(std::exchange(acc, 0), 2'000'000'000);
        if (physical) d = mitigate(d, u.stats.defence.total());
        Unit* by = find(src);
        const DmgTag saved = dmg_tag_;
        dmg_tag_ = {DmgFrom::Burn};
        own_lava_ = by && by->team == u.team;
        apply_hit(by, u, std::int32_t(post_mitigation(own_lava_ ? nullptr : by, u, d, true)), sub, physical, false);  // [U-764] (no block)
        own_lava_ = false;
        dmg_tag_ = saved;
    };
    flush(u.bleed_acc, u.bleed_src, StatusKind::Bleed, SubElement::Physical, true);
    flush(u.frost_acc, u.frost_src, StatusKind::FreezingDamage, SubElement::Ice, false);
}

// One batch per initial area. Targets keep their attachment when either side moves.
// Remove expired entries before damage callbacks. The final hit does not amplify itself.
void World::step_infections() {
    std::vector<Infection> due;
    std::erase_if(infections, [&](const Infection& mark) {
        const auto* target = find(mark.target);
        if (!target || !target->alive) return true;
        if (mark.until_ms > now_ms) return false;
        due.push_back(mark);
        return true;
    });
    std::vector<std::uint32_t> healed;
    for (const auto& mark : due) {
        Unit* src = find(mark.owner);
        Unit* dst = find(mark.target);
        if (!src || !dst || src->team == dst->team || !targetable(*dst) || blocks_effect(*dst, Block::AnyDamage)) continue;
        const auto& d = *mark.def;
        const auto saved = dmg_tag_;
        const auto key = slot_of(*src, &d);
        dmg_tag_ = {DmgFrom::Skill, std::uint8_t(key < src->skill.size() ? key : 0)};
        deal_damage(src, *dst, mark.damage, skill_sub(*src, d), !d.arcane, false);
        dmg_tag_ = saved;
        if (src->alive && dst->kind == UnitKind::Champion && !dst->master) {
            const bool extra = std::ranges::contains(healed, mark.cast);
            if (!extra) healed.push_back(mark.cast);
            const int pct = extra ? d.infection_extra_pct : d.infection_heal_pct;
            if (pct) heal(*src, int(std::min<std::int64_t>(std::int64_t(mark.damage) * pct, 1'000'000'000)), src);
        }
    }
}

// [U-456] chains: whoever is still inside the area when the chain ends is pulled to its anchor (+ cc2)
void World::step_tethers() {
    std::erase_if(tethers, [&](Tether& t) {
        if (t.def && t.def->tether_follow) {
            Unit* s = find(t.src);
            Unit* d = find(t.dst);
            const auto detach = [&] {
                if (d && t.sight_link) d->st.consume(StatusKind::Revealed, t.src, t.sight_link);
                return true;
            };
            if (!s || !d || !s->alive || !d->alive) return detach();
            t.ax = s->ux();
            t.ay = s->uy();
            if (dist2(d->ux(), d->uy(), t.ax, t.ay) > std::int64_t(t.radius) * t.radius) return detach();
            const auto hit = [&](int amount) {
                if (amount <= 0) return;
                const auto keep = dmg_tag_;
                const auto sl = std::ranges::find(s->skill, t.def) - std::begin(s->skill);
                dmg_tag_ = {DmgFrom::Skill, std::uint8_t(t.copied ? int(Slot::R) : sl < int(std::size(s->skill)) ? sl : 0)};
                deal_damage(s, *d, amount, t.sub, t.physical, false);
                dmg_tag_ = keep;
            };
            const int count = t.def->tether_pulses;
            // Impact applied the first share. Cumulative division preserves the total
            // when the damage or interval is not divisible by the number of pulses.
            const auto elapsed = now_ms - (t.until_ms - t.def->tether_ms);
            while (t.pulses_done < count && elapsed * count >= t.pulses_done * t.def->tether_ms) {
                const int i = t.pulses_done++;
                hit(int(std::int64_t(t.dmg) * (i + 1) / count - std::int64_t(t.dmg) * i / count));
                if (!s->alive || !d->alive) return detach();
            }
            if (now_ms < t.until_ms) return false;
            if (t.pull > 0) pull_toward(*d, t.ax, t.ay, t.pull, 0, t.def->grapple_speed, t.src);
            if (!count) hit(t.dmg);
            const int duration = std::clamp(t.def->cc2_ms + t.rank_steps * t.def->cc2_ms_rank, 0, 20'000);
            if (s->alive && d->alive && t.def->cc2 != StatusKind::Count && duration > 0)
                apply_cc(s->stats, t.src, *d, t.def->cc2, duration, 0, t.def->sub, status_rule(*t.def));
            return detach();
        }
        if (t.until_ms > now_ms) return false;
        Unit* d = find(t.dst);
        if (d && d->alive && dist2(d->ux(), d->uy(), t.ax, t.ay) <= std::int64_t(t.radius) * t.radius) {
            pull_toward(*d, t.ax, t.ay, t.pull, 0, t.def ? t.def->grapple_speed : 1'600, t.src);  // [U-600]
            if (Unit* s = find(t.src); s && t.dmg > 0) deal_damage(s, *d, t.dmg, t.sub, t.physical, false);
            if (t.def && t.def->cc2 != StatusKind::Count && d->alive)
                if (const Unit* s = find(t.src)) apply_cc(s->stats, t.src, *d, t.def->cc2, t.def->cc2_ms, 0, t.def->sub, status_rule(*t.def));
        }
        return true;
    });
}

bool World::knock(Unit& dst, std::int32_t from_x, std::int32_t from_y, std::int32_t dist, std::uint32_t src_id) {
    if (dist <= 0 || !dst.alive || dst.is_structure() || dst.kind == UnitKind::Boss) return false;
    if (dst.st.immune_to(kCcDisplace) && src_id != dst.id) return false;  // [U-508] a displacement is crowd control too
    if (canister::intercept(*this, dst, src_id, kCcDisplace)) return false;
    interrupt(dst, kIntKnock);  // [U-337] displacement
    for (Effect& f : fx)  // [U-508] thrown out of a dash: it ends (else the dash pulled the unit back onto its line)
        if (f.owner == dst.id && f.dash) f.dead = true;
    const Dir d = dir_of(std::int64_t(dst.ux()) - from_x, std::int64_t(dst.uy()) - from_y);
    std::int32_t moved = 0;
    bool walled = false;
    for (; moved < dist; moved += 8) {
        const std::int32_t nx = dst.x + d.x * 8 / kOne * kSub, ny = dst.y + d.y * 8 / kOne * kSub;
        if (!walkable_at(dst, nx, ny)) {
            walled = !walkable_at(dst, nx, ny, kCollUnit);  // [U-614] not only a body in the way
            break;
        }
        dst.x = nx;
        dst.y = ny;
    }
    // [U-368] a displacement is crowd control too: it holds the unit (distance / knock speed); tenacity does not shorten it
    const std::int32_t ms = std::max<std::int32_t>(100, std::max(moved, 8) * 1000 / kKnockSpeed);
    dst.st.add(StatusKind::Stun, now_ms + ms, 0, src_id);
    note_displaced(dst, src_id, ms);
    return walled;
}

void World::note_displaced(Unit& dst, std::uint32_t src_id, std::int32_t ms) {
    // Displacement adds its hold directly, outside apply_cc.
    if (dst.innate() == Innate::MartialPoise || growth::has_star_basics(dst))
        growth::interrupt_effects(fx, dst, now_ms);
    if (dst.kind == UnitKind::Champion) {
        const Unit* src = find(src_id);
        TakenHit h{now_ms, src_id, dmg_tag_, 0, 0, 0, false};
        h.src_kind = std::uint8_t(src ? int(src->kind) : 255);
        h.src_extra = src ? unit_extra(*src) : 0;
        h.cc = kCcDisplaced;
        h.cc_ms = ms;
        if (dst.taken.size() < 400) dst.taken.push_back(h);
    }
}

void World::deal_damage(Unit* src, Unit& dst, std::int32_t points, SubElement sub, bool physical, bool is_auto,
                        const Stats* src_stats) {
    if (grove_protects(src, dst)) return;
    if (dst.alive) ripple(dst, src);  // [sec-vision] [U-688] a hidden unit hit (even for 0) shimmers
    if (!dst.alive || dst.untargetable_until > now_ms || points <= 0) return;
    if (dst.take_at && (!src || src->kind != UnitKind::Turret) && dmg_tag_.from != DmgFrom::Burn) return;
    if (dst.spirit_body) {  // [avl-b2] [U-719] E1 a left body: the hit wakes its spirit and lands on it
        if (Unit* m = find(dst.master); !spirit_body_hit(src, dst) && m) deal_damage(src, *m, points, sub, physical, is_auto, src_stats);
        return;
    }
    if (dst.is_structure() && !vulnerable(dst)) return;
    // [sec-vision] [U-688] a ward / trap with hits: each autoattack takes one, skills nothing; an early hit gives its early gold [W]
    if (const WardDef* wd = ward_def_of(dst.ward_id); (wd && wd->hits) || (dst.summon_def && dst.summon_def->summon_ai == 2 && dst.summon_def->trap_hits)) {
        if (!is_auto || !src || (src->team == dst.team && wd && wd->ally_safe) || (!wd && src->kind != UnitKind::Champion)) return;
        if (wd && wd->early_gold && src->kind == UnitKind::Champion && src->team != dst.team && now_ms - dst.ward_born <= kWardEarlyMs && dst.bounty == wd->bounty)
            reward(*src, dst, wd->early_gold, 0), dst.bounty = std::int32_t(std::max(0, dst.bounty - wd->early_gold));
        apply_hit(src, dst, 100, SubElement::Physical, true, true, src_stats);
        return;
    }
    if (mode_object_hit(src, dst, points)) return;  // [U-691] [sec-modes] a mode object (lotus, cone, pillar, dummy) takes hits its own way
    // [sec-modes] bouts: only the two teams of one fight hurt each other ([merge] other teams only: an own team's damage — a deny, own
    // lava, a backfire — stays as it was; hostile() says no to the own team, so every deny had stopped)
    if (src && src->team != dst.team && !hostile(*src, dst)) return;
    if (league_combat() && dmg_type_) {
        if (zone_protects(src, dst) || guarded(src, dst)) return;
        last_pre_ = last_pre_pen_ = points;
        apply_hit(src, dst, std::min(points, 20'000'000) * 100, SubElement::Physical, false, is_auto, src_stats);
        return;
    }
    points = mode_damage(src, dst, points);          // [sec-modes] the mode aura, marks, charms
    // [U-614] League: more / less damage dealt (an Exhaust-like weakness); [U-764] with League's rules for damage modifiers my
    // post_mitigation_pct joins it here, on the raw damage (lol.cpp)
    if (const std::int32_t dd = src ? lol_damage_dealt(*src) : 0) points = std::int32_t(std::int64_t(points) * std::max(0, 10'000 + dd) / 10'000);
    if (league_combat() && !dmg_type_) points = passive_block(src,dst,points);
    points = lol_monster_damage(src, dst, points);  // [sec-roles] [U-687] League: a jungler and monsters, a challenging mark (lol_jungle.cpp)
    if (zone_protects(src, dst)) return;  // [U-614]
    if (guarded(src, dst)) return;        // [U-614] a guard toward that side (kit.cpp)
    if (!physical && !is_auto && dmg_type_ == 0 && src && blocks_effect(dst, Block::MagicDamage, src->team != dst.team)) return;  // [U-614] spell immunity ([U-695] D10)
    const Stats& as = src_stats ? *src_stats : (src ? src->stats : dst.stats);
    std::int64_t dmg = points;
    last_pre_ = points, last_pre_pen_ = points;  // [U-492] pre-mitigation; pre-penetration below
    if (dmg_type_ >= 1) {  // [U-492] TRUE / ABSOLUTE: no defensive stat counts ([U-614] true damage still meets damage reduction)
        if (dmg_type_ == 1) dmg = reduce_damage(src, dst, dmg, physical, is_auto);
        apply_hit(src, dst, std::int32_t(post_mitigation(src, dst, dmg * 100, false)), sub, physical, is_auto, src_stats);  // [U-764]
        return;
    }
    if (physical) {  // [X-15] same formula with defence; [U-317] physical penetration (%, then lethality) in smite_pierce
        std::int64_t def = dst.stats.defence.total();
        if (!league_combat() && def > 0 && dst.stats.range == Range::Melee && dst.kind == UnitKind::Champion) def = def * (100 + kMeleeDefenceBonusPct) / 100;
        const std::int64_t pierced = smite_pierce(as, def);  // [U-317] physical penetration; [U-657] Smite section: the elemental ones too
        // [U-624] a shredded (negative) defence: more damage ([sec-dota] [U-693] an older Dota armour formula: rule dota.armour_formula)
        const std::int64_t old_dota = allowed().section[std::size_t(Section::Dota)] ? dota_armour_mitigate(dmg, pierced, dota_rule(RuleKey::DotaArmourFormula)) : -1;
        dmg = old_dota >= 0 ? old_dota : mitigate(dmg, pierced);
        if (is_auto) dmg = dota_block(dst, dmg);  // [U-476] damage block
        last_pre_pen_ = pierced == def ? std::int32_t(dmg) : std::int32_t(is_auto ? dota_block(dst, mitigate(points, def)) : mitigate(points, def));  // (without the attacker's physical penetration)
    } else {
        if (league_combat()) {
            std::int64_t mr = dst.stats.elemental_defence.total();
            last_pre_pen_ = std::int32_t(mitigate(dmg, mr));
            if (mr > 0) mr = std::max<std::int64_t>(0, mr * std::clamp(10'000 - as.magic_pen_pct, 0, 10'000) / 10'000 - as.magic_pen);
            dmg = mitigate(dmg, mr);
            dmg = reduce_damage(src, dst, dmg, false, is_auto);
            apply_hit(src, dst, std::int32_t(post_mitigation(src, dst, dmg * 100, false)), SubElement::Physical, false, is_auto, src_stats);
            return;
        }
        {  // [U-492] what it would have dealt without the attacker's penetration (elemental / magic, flat and %)
            Stats nopen = as;
            nopen.elemental_penetration = nopen.elemental_lethality = nopen.magic_pen = nopen.magic_pen_pct = 0;
            last_pre_pen_ = std::int32_t(after_element_resist(std::int32_t(dota_magic_resist(elemental_damage(points, nopen, dst.stats), dst)),
                                                              base_element(sub), dst.stats));
        }
        dmg = elemental_damage(std::int32_t(dmg), as, dst.stats);  // (+ LoL magic pen [U-475])
        dmg = dota_magic_resist(dmg, dst);                         // [U-476] magic resistance %
        const std::int64_t before = dmg;
        dmg = after_element_resist(std::int32_t(dmg), base_element(sub), dst.stats);  // [U-136]
        // [U-209] credit the prevented damage to the resist items, split by their resist value
        if (before > dmg && dst.kind == UnitKind::Champion) {
            const Element el = base_element(sub);
            credit_items(dst, before - dmg, [el](const ItemDef& d) -> std::int64_t {
                return el == Element::Fire ? d.resist_fire : el == Element::Water ? d.resist_water
                     : el == Element::Air  ? d.resist_air  : el == Element::Earth ? d.resist_earth : 0;
            });
        }
    }
    dmg = reduce_damage(src, dst, dmg, physical, is_auto);  // [U-614]
    apply_hit(src, dst, std::int32_t(post_mitigation(src, dst, dmg * 100, false)), sub, physical, is_auto, src_stats);  // [U-764]
}

// [U-614] zones (Field skills with `zone`): my team inside cannot be hit from outside (1) / at all (2)
bool World::zone_protects(const Unit* src, const Unit& dst) const {
    if (!allows(Mech::Zones)) return false;  // [U-591]
    for (const Effect& e : fx)
        if (!e.dead && e.kind == FxKind::Field && e.def && e.def->zone && e.team == dst.team &&
            dist2(dst.ux(), dst.uy(), e.ux(), e.uy()) <= std::int64_t(e.radius) * e.radius &&
            (e.def->zone == 2 || (src && dist2(src->ux(), src->uy(), e.ux(), e.uy()) > std::int64_t(e.radius) * e.radius)))
            return true;
    return false;
}

// [U-614] damage reduction statuses: each one whose sources match takes its % of what is left (they multiply)
std::int64_t World::reduce_damage(const Unit* src, const Unit& dst, std::int64_t dmg, bool physical, bool is_auto) const {
    const std::uint16_t who = !src ? 0 : src->kind == UnitKind::Champion ? kDrChampion : src->kind == UnitKind::Minion ? kDrMinion
                            : (src->kind == UnitKind::Monster || src->kind == UnitKind::Boss) ? kDrMonster : kDrStructure;
    const std::uint16_t hit = is_auto ? kDrAuto : kDrSkill, type = physical ? kDrPhysical : kDrMagic;
    // A permanent passive reduction is not a spell shield or a periodic buff.
    const auto* p = dst.kind == UnitKind::Champion ? dst.skill[0] : nullptr;
    if (p && p->kind == SkillKind::Passive && p->self_cc == StatusKind::DamageReduction &&
        !p->self_cc_ms && p->cc_groups == type && !dst.st.has(StatusKind::Break))
        dmg = dmg * (100 - std::clamp(p->self_cc_val, 0, 100)) / 100;
    for (int i = 0; i < dst.st.size(); ++i)
        if (dst.st[i].kind == StatusKind::DamageReduction) {
            const std::uint16_t g = std::uint16_t(dst.st[i].value >> 8);
            auto fits = [&](std::uint16_t group, std::uint16_t mine) { return (g & group) == 0 || (g & mine) != 0; };
            if (fits(kDrChampion | kDrMinion | kDrMonster | kDrStructure, who) && fits(kDrAuto | kDrSkill, hit) && fits(kDrPhysical | kDrMagic, type))
                dmg = dmg * (100 - (dst.st[i].value & 0xff)) / 100;
        }
    return smite_damage(src, dst, dmg);  // [U-690] (sec-smite) curses, boss buffs, backdoor protection, the titan
}

// [U-764] POST-MITIGATION damage (core, every rule set: Stats post_mit_*), on what is left of a hit after the defences, the damage block
// and reduce_damage (hundredths; the whole order: docs/champion-file.md 5c): × (1 + the attacker's post_mitigation_pct) × (1 + the
// target's post_mitigation_taken_pct, at least −90 %), then − the target's post_mitigation_block. True damage takes the % but no block,
// absolute damage only what raises it, damage over time (dot) no block. League's rules (lol.cpp): the dealt % went into the raw damage
// already (deal_damage), the block takes at most 20 % of the hit
std::int64_t World::post_mitigation(const Unit* src, const Unit& dst, std::int64_t hund, bool dot) const {
    if (hund <= 0) return hund;
    std::int64_t dealt = src && !allows(Mech::LolDamageModifiers) ? src->stats.post_mit_dealt : 0;
    std::int64_t taken = std::max<std::int64_t>(-9'000, dst.stats.post_mit_taken);
    if (dmg_type_ == 2) dealt = std::max<std::int64_t>(0, dealt), taken = std::max<std::int64_t>(0, taken);  // (absolute: nothing lowers it)
    if (dealt || taken) hund = hund * std::max<std::int64_t>(0, 10'000 + dealt) / 10'000 * (10'000 + taken) / 10'000;
    if (!dot && dmg_type_ == 0 && dst.stats.post_mit_block > 0) hund = std::max<std::int64_t>(0, hund - lol_post_block(hund, dst.stats.post_mit_block));
    return std::min<std::int64_t>(hund, 2'000'000'000);
}

void World::apply_hit(Unit* src, Unit& dst, std::int32_t hund, SubElement sub, bool physical, bool is_auto, const Stats* src_stats) {
    // [U-658] own / allied lava: its maker shows in the death recap, but is no attacker (no kill, assist, gold, statistics,
    // vamp, calls for help …). (What this hit sets off is not own lava.)
    if (league_combat()) sub = SubElement::Physical;
    const bool own_lava = std::exchange(own_lava_, false);
    Unit* const by = src;
    if (own_lava) src = nullptr;
    if (grove_protects(src, dst)) return;
    if (dst.alive && dmg_tag_.from == DmgFrom::Burn) ripple(dst, src);  // [sec-vision] every tick of damage over time shimmers again [S]
    if (!dst.alive || hund <= 0) return;
    if (!infections.empty()) {
        int amp = 0;
        for (const auto& mark : infections)
            if (mark.target == dst.id && mark.until_ms > now_ms)
                amp = std::max(amp, int(mark.def->infection_amp_pct));
        if (amp) hund = int(std::min<std::int64_t>(2'000'000'000, std::int64_t(hund) * (100 + amp) / 100));
    }
    if (dst.innate() == Innate::Effigy) dst.effigy_idle_ms = now_ms;
    if (absorb_hit(dst, hund)) return;  // [avl-b4] [U-719] stored, not taken (SkillDef absorb_pct, legends.cpp)
    if (blocks_effect(dst, Block::AnyDamage)) return;  // [U-614] no damage of any type (burns too) ([U-589] a statue; [U-695] D10)
    if (!guarding_ && src && dst.kind == UnitKind::Champion && src->kind == UnitKind::Champion &&
        src->team != dst.team && allows(Mech::ItemEffects)) {
        for (std::size_t k=0;k<dst.items.size();++k) {
            const auto& link = dst.item_stack[k];
            if (link.item != dst.items[k] || link.n != int(src->id) || !item_equipped(dst,k)) continue;
            const auto& d = kItems[std::size_t(link.item)];
            if (gear::nemesis(d)) hund = int(std::int64_t(hund)*std::clamp(100-d.pv,0,100)/100);
        }
        for (std::size_t k=0;k<src->items.size();++k) {
            const auto& link = src->item_stack[k];
            if (link.item != src->items[k] || link.n != int(dst.id) || link.next_ms <= now_ms || !item_equipped(*src,k)) continue;
            const auto& d = kItems[std::size_t(link.item)];
            if (d.active == ItemActive::Use && d.skill == "Sandswipe")
                hund = int(std::min<std::int64_t>(2'000'000'000,std::int64_t(hund)*(100+d.pv2)/100));
        }
    }
    if ((hund = guard_share(src, dst, hund)) <= 0) return;  // [avl-b4] [U-719] an ally guardian takes its part (SkillDef guard_pct)
    if (smite_meter_hit(src, dst, hund)) return;  // [U-690] (sec-smite) the totem: each team fills its own meter
    // [U-524] LoL sleep: a hit (not a burn) wakes it, and the waking hit is stronger
    if (dst.st.has(StatusKind::Sleep) && dmg_tag_.from != DmgFrom::Burn) {
        hund = std::int32_t(std::int64_t(hund) * (100 + dst.st.value(StatusKind::Sleep)) / 100);
        dst.st.remove(StatusKind::Sleep);
    }
    if (dst.sleep_at && dmg_tag_.from != DmgFrom::Burn) dst.sleep_at = 0, dst.st.remove(StatusKind::Drowsy);  // (woken before it fell asleep)
    // [U-286] wet + fire: the first fire hit (skill, autoattack or burn) loses 25 %, and the water is gone.
    // Lightning is not part of this: water conducts it (+25 %, effects.cpp).
    if (fire_family(sub) && sub != SubElement::Lightning) warm(dst);  // [fin-bending] [U-59] fire ends the cold, burns the vines, melts the ice
    if (fire_family(sub) && sub != SubElement::Lightning && dst.st.has(StatusKind::Wet) && dmg_type_ < 2) {  // ([U-492] absolute ignores it)
        hund = hund * (100 - elements::kWetVsFirePct) / 100;
        dry(dst);
        dst.dried_ms = now_ms;  // [U-344] this same hit cannot set it on fire
    }
    if (dmg_tag_.from != DmgFrom::Burn) lol_break_shields(src, dst);  // [U-612] before the shields soak it
    if (!league_combat() || !dmg_type_) hund = obj_hit_scale(src, dst, hund, is_auto);  // [U-689] [sec-epic] Drake's Grudge, the Herald's eye, the Mire soul … (lol_objectives.cpp)
    if (src && (src->loadout.league.era == 1 || dst.loadout.league.era == 1)) {
        hund = classic510::hit(*this, src, dst, hund, physical, is_auto);
        if (hund <= 0) return;
    }
    if (src && (src->loadout.league.era>=2 || dst.loadout.league.era>=2))
        hund=inspiration::damage(*this,*src,dst,hund,is_auto);
    if (dst.loadout.league.era >= 2 || (src && src->loadout.league.era >= 2))
    {
        hund = reforged::hit(*this, src, dst, hund, is_auto);
        hund = domination::hit(*this, src, dst, hund, is_auto);
        hund = sorcery::hit(*this, src, dst, hund, physical, is_auto);
        hund = resolve_path::hit(*this, src, dst, hund, is_auto);
    }
    const bool paths = src && src->kind == UnitKind::Champion && dst.kind == UnitKind::Champion && src->team != dst.team &&
                       src->innate() == Innate::DualPath && dmg_tag_.from != DmgFrom::Burn && !src->st.has(StatusKind::Break);
    if (paths && src->paths.chosen == 2 && hund > 0) {
        auto& p = src->paths;
        if (now_ms >= p.burst_ready) p.burst_until = now_ms + 3000, p.burst_ready = now_ms + 8000;
        if (now_ms < p.burst_until)
            hund = int(std::min<std::int64_t>(2'000'000'000, std::int64_t(hund) * std::clamp(src->level + 109, 110, 127) / 100));
    }
    const std::int32_t before_shield = hund;
    hund = dst.st.soak(hund);
    if (dst.loadout.league.era >= 2)
        resolve_path::soaked(*this, dst, src && src->kind == UnitKind::Champion && src->team != dst.team ? hund : 0);
    // [U-254][U-262] what dealt it: set by the caller, else guessed from the source
    DmgTag tag = dmg_tag_;
    if (tag.from == DmgFrom::Other && src) {
        tag.from = is_auto ? DmgFrom::Auto
                 : src->kind == UnitKind::Turret ? DmgFrom::Turret
                 : src->kind == UnitKind::Minion ? DmgFrom::Minion
                 : (src->kind == UnitKind::Monster || src->kind == UnitKind::Boss) ? DmgFrom::Monster : DmgFrom::Other;
        if (tag.from == DmgFrom::Other && is_auto) tag.from = DmgFrom::Auto;
    }
    if (src && hund > 0 && dst.kind == UnitKind::Champion && src->team != dst.team && src->innate() == Innate::Possession) {
        auto& recent = src->spirit_hits;
        std::erase_if(recent, [&](const auto& hit) { return hit.first == dst.id || hit.second < now_ms - 3000; });
        recent.emplace_back(dst.id, now_ms);
    }
    if (paths && hund > 0) {
        auto& p = src->paths;
        const int before = p.first;
        p.gain(dst.stats.range == Range::Melee, 2, now_ms);
        if (!before && p.first) refuse(*src, p.first == 1 ? "Melee ready. Choose Melee at base." : "Ranged ready. Choose Ranged at base.");
        if (src->alive && p.chosen == 1 && tag.from == DmgFrom::Skill) {
            heal(*src, std::min(hund, std::max(0, dst.hp)) / 4, src);
            if (tag.slot == std::uint8_t(Slot::W)) apply_cc(src->stats, src->id, dst, StatusKind::Airborne, 1000, 0, SubElement::Physical);
        }
    }
    if (src && tag.from == DmgFrom::Auto && src->team != dst.team) note_hit(dst, src->id, 9);  // [U-602] (skill hits: effects.cpp)
    // [U-262] a champion's hits taken (src = who hit); [U-655] a champion's hits on enemies that are not minions (src = whom
    // it hit): both for its death recap
    const auto note = [&](std::vector<TakenHit>& list, const Unit* who) {
        std::erase_if(list, [&](const TakenHit& h) { return now_ms - h.ms > 30'000; });
        if (list.size() >= 400) return;
        list.push_back({now_ms, who ? who->id : 0, tag, hund / 100, (before_shield - hund) / 100, std::uint8_t(sub), physical,
                        std::uint8_t(who ? int(who->kind) : 255), who ? unit_extra(*who) : std::uint16_t(0)});
        list.back().pre = last_pre_, list.back().pre_pen = last_pre_pen_, list.back().dtype = dmg_type_;  // [U-492]
    };
    if (dst.kind == UnitKind::Champion) note(dst.taken, by);
    if (src && src->kind == UnitKind::Champion && src->team != dst.team && dst.kind != UnitKind::Minion) note(src->dealt, &dst);
    if (src) {
        dst.last_hitter = src->id;
        if (src->kind == UnitKind::Champion) {
            auto& slot = *std::ranges::min_element(dst.assist_by, {}, [](const auto& p) { return p.second; });
            bool found = false;
            for (auto& p : dst.assist_by)
                if (p.first == src->id) {
                    p.second = now_ms;
                    found = true;
                }
            if (!found) slot = {src->id, now_ms};
        }
        // [X-90] "call for help": hitting an enemy champion makes nearby minions / turrets target you ([U-742] the turrets by the turret
        // part: turret.help, turret.help_range, turret.help_ms, turret.help_busy)
        if (src->kind == UnitKind::Champion && dst.kind == UnitKind::Champion) {
            const bool focus = mode_on(MB::Match) && mode_rules()[MK::MinionFocus];
            const bool direct = tag.from == DmgFrom::Auto || (tag.from == DmgFrom::Skill && tag.slot < src->skill.size() &&
                                src->skill[tag.slot] && src->skill[tag.slot]->targeted);
            const bool tower_help = rule_value(RuleKey::TurretHelp) > 0, busy_off = rule_value(RuleKey::TurretHelpBusy) > 0;
            const std::int64_t tr = rule_value(RuleKey::TurretHelpRange) / 100, tms = rule_value(RuleKey::TurretHelpMs) / 100;
            for (Unit& o : units) {
                if (!o.alive || o.team != dst.team || (o.kind != UnitKind::Minion && o.kind != UnitKind::Turret)) continue;
                const bool tower = o.kind == UnitKind::Turret;
                if (!tower && focus) {
                    if (!direct || src->team == dst.team || o.master || o.still) continue;
                    const std::int64_t radius = rule_value(RuleKey::MinionHelpRange) / 100;
                    const auto hold = rule_value(RuleKey::MinionHelpMs) / 100;
                    if (!hold || dist2(o.ux(), o.uy(), dst.ux(), dst.uy()) >= radius * radius ||
                        dist2(o.ux(), o.uy(), src->ux(), src->uy()) >= radius * radius) continue;
                    // A second attacker cannot steal an active call.
                    if (const Unit* cur = find(o.aggro); cur && cur != src && o.aggro_until > now_ms && targetable(*cur) &&
                        visible_to(o.team, *cur) && dist2(o.ux(), o.uy(), cur->ux(), cur->uy()) < radius * radius) continue;
                    o.aggro = src->id;
                    o.aggro_until = now_ms + hold;
                    o.next_scan_ms = now_ms;
                    continue;
                }
                if (tower && (!tower_help || (busy_off && o.order.kind == OrderKind::Attack && [&] {
                                  const Unit* cur = find(o.order.target);
                                  return cur && cur->alive && cur->kind == UnitKind::Champion;
                              }())))
                    continue;  // (League: a turret already shooting a champion does not answer)
                const std::int64_t r = tower ? tr : turrets::kCallForHelpRange;
                const bool victim = tower && mode_on(MB::Match) && mode_rules().at(ML::TurretHelpVictim, o.tier, 0);
                const Unit& caller = victim ? dst : *src;
                if (dist2(o.ux(), o.uy(), caller.ux(), caller.uy()) >= r * r) continue;
                if (victim && (src->team == o.team || !targetable(*src) || edge_gap(o, *src) > o.attack_range || !visible_to(o.team, *src))) continue;
                o.aggro = src->id;
                o.aggro_until = tower ? (tms > 0 ? now_ms + tms : 0) : now_ms + turrets::kCallForHelpMs;  // [X-108][U-309] (0: until it dies or leaves)
            }
        }
        if (dst.camp_group >= 0) camp_focus(dst, src);
        else if (dst.kind == UnitKind::Monster || dst.kind == UnitKind::Boss) dst.aggro = src->id;
        if (src->kind == UnitKind::Champion && dst.kind == UnitKind::Champion && src->team != dst.team) scent_hit(*src, dst);  // [avl-b5] [U-719]
        if (src->kind == UnitKind::Champion && has_passive(*src, PassiveId::ChiFlow)) src->res = std::min(src->res_max, src->res + 2'000);
    }
    // [U-337] damage: to HP / only into a shield (LoL: a shield keeps the channel going)
    if (dst.kind == UnitKind::Turret) hund = turret_fortified(dst, hund);  // [U-742] the turret part's fortification (structures.cpp)
    hund = dota_item_hurt(dst, src, hund, physical);  // [U-657] Dota-like items: the auto shield, barriers, damage returned (dota.cpp)
    interrupt(dst, hund > 0 ? std::uint32_t(kIntDamageHp) : before_shield > 0 ? std::uint32_t(kIntDamageShield) : 0u);
    // Only health lost after shields and mitigation can be reclaimed.
    // Health paid as a spell cost never enters this damage path.
    if (hund > 0 && dst.kind == UnitKind::Champion && dst.hp > 0 &&
        std::ranges::any_of(dst.skill, [](const SkillDef* s) { return s && s->recovery_field; })) {
        for (auto& field : fx) {
            if (field.owner != dst.id || field.kind != FxKind::Field || !field.def || !field.def->recovery_field ||
                field.discharge || field.dead || now_ms < field.arm_ms || now_ms >= field.end_ms) continue;
            const int bp = now_ms - field.arm_ms < 750 ? 8000 + 1500*(std::clamp(int(dst.level),1,18)-1)/17 : 2500;
            const auto part = std::int64_t(std::min(hund,dst.hp))*bp/10000;
            field.recoverable = std::int32_t(std::min<std::int64_t>(dst.stats.health.total(),field.recoverable+part));
        }
    }
    if (hund>0 && src && src!=&dst && src->team!=dst.team && !dst.speed_marks.empty()) {
        std::erase_if(dst.speed_marks,[&](const auto& m){return m.until<=now_ms;});
        for (const auto& mark:dst.speed_marks) {
            auto* caster=find(mark.owner);
            if (!caster || !caster->alive || caster->team!=src->team) continue;
            add_timed_stat(*caster,StatKey::MoveSpeed,mark.amount*100,false,mark.duration,1,caster->id);
        }
    }
    dst.hp -= hund;
    if (dst.kind == UnitKind::Turret) turret_plates(dst);  // [U-742] plates that broke pay their gold (structures.cpp)
    dst.last_hurt_ms = now_ms;
    if (const Element el = base_element(sub); el != Element::None) dst.elem_hit_ms[std::size_t(el)] = now_ms;  // [U-740]
    if (src && src->team != dst.team) dst.shop_log.clear(), src->shop_log.clear();  // [U-745] combat ends the shop's undo (League)
    if (src && src->team != dst.team) homeguard_hit(*src, dst);  // [U-742] a hit ends the homeguard (fountains.cpp)
    if (src && !echo_pop_)  // [U-614] marks that record my damage to repeat it later (kit.cpp)
        for (Echo& ec : echoes_)
            if (ec.src == src->id && ec.dst == dst.id && ec.until > now_ms) ec.sum += hund;
    lol_after_damage(src, dst, hund, is_auto, physical);  // [U-416][U-473] vamp + grievous wounds (lol.cpp)
    obj_after_hit(src, dst, hund, is_auto, src_stats);    // [U-689] keep the projectile's attack type through impact
    mode_damage_dealt(src, dst, hund);                    // [U-691] [sec-modes] the Great Spirit Core's strike, charms
    if (dst.kind == UnitKind::Champion && dst.hp > 0) passive_proc(dst, src, 4);  // [U-416] low-HP passives
    // [U-268] rage fills by fighting
    if (dst.stats.resource == ResourceKind::Rage && !dst.duelist_era()) dst.res = std::min(dst.res_max, dst.res + hund * kRageTakenPct / 100);
    if (src && src->stats.resource == ResourceKind::Rage && src != &dst && !src->duelist_era()) src->res = std::min(src->res_max, src->res + hund * kRageDealtPct / 100);
    if (src && src != &dst && src->team != dst.team && hund > 0) {
        if (dst.duelist_era()) duel_refresh(dst, *src);
        if (src->duelist_era()) duel_refresh(*src, dst);
    }
    // ---- statistics [U-179]
    if (src && src->kind == UnitKind::Champion) {  // [U-371]
        if (dst.kind == UnitKind::Minion) src->stat_dmg_minions += hund / 100;
        if (dst.kind == UnitKind::Monster || dst.kind == UnitKind::Boss) src->stat_dmg_monsters += hund / 100;
    }
    const std::int64_t pre_hit = tag.from == DmgFrom::Burn ? hund / 100 : std::max<std::int64_t>(last_pre_, before_shield / 100);  // [U-520] (a burn has no defence)
    if (dst.kind == UnitKind::Champion) dst.stat_dmg_taken += hund / 100, dst.stat_taken_pre += pre_hit;
    if (src && src->kind == UnitKind::Champion && dst.kind == UnitKind::Champion) {
        src->stat_dmg_champs += hund / 100;
        src->stat_dealt_pre += pre_hit;
        src->stat_high_hit = std::max(src->stat_high_hit, hund / 100);  // [U-371]
        if (is_auto) src->stat_high_auto = std::max(src->stat_high_auto, hund / 100);
        dst.stat_dmg_from_champs += hund / 100;  // [U-296]
    }
    if (src && hund > 0 && dst.hp > 0) {  // [fin-kits] marks this hit sets off (mark_trigger, side marks): kit.cpp
        mark_set_off(src, dst, is_auto, tag.from);
        if (!dst.alive) return;
    }
    // ---- keystone: Elemental Surge — 3 skill hits on the same champion within 3 s [U-177]
    // ([U-508] burn ticks and passives are not skill hits: a burn alone used to fire it every 1.5 s)
    if (src && !is_auto && tag.from != DmgFrom::Burn && tag.from != DmgFrom::Passive && src->kind == UnitKind::Champion &&
        dst.kind == UnitKind::Champion && dst.alive && keystone_on(*src, KeystoneId::ElementalSurge)) {  // ([U-614] not under Break)
        if (src->surge_target == dst.id && now_ms - src->surge_ms <= 3'000) ++src->surge_count;
        else src->surge_count = 1;
        src->surge_target = dst.id;
        src->surge_ms = now_ms;
        if (src->surge_count >= 3) {
            src->surge_count = 0;
            const std::int32_t extra = 40 + src->stats.elemental_power.total() * 15 / 10'000;
            keystone_used(*src, extra, &dst);
            const DmgTag saved = dmg_tag_;
            dmg_tag_ = {DmgFrom::Keystone};
            deal_damage(src, dst, extra, sub, false, /*is_auto=*/true);  // flagged as auto → no re-trigger
            dmg_tag_ = saved;
            if (!dst.alive) return;
        }
    }
    // ---- keystone: Stoneheart — shield when falling under 35 % HP
    if (dst.kind == UnitKind::Champion && dst.hp > 0 && keystone_on(dst, KeystoneId::Stoneheart) &&
        now_ms >= dst.stoneheart_ready_ms && dst.hp * 100 < dst.stats.health.total() * 35) {
        const std::int32_t shield = (80 + 10 * dst.level) * 100;
        dst.st.add(StatusKind::Shield, now_ms + 3'000, lol_given_shield(&dst, shield), dst.id);  // [U-484]
        dst.shield_sub = std::uint8_t(SubElement::EarthArmor);
        dst.stoneheart_ready_ms = now_ms + 60'000;
        keystone_used(dst, shield / 100);
        dst.stat_shielding += shield / 100;
    }
    if (src) {  // [U-194] "who hit whom" for minion calls for help
        src->last_victim = dst.id;
        src->last_victim_ms = now_ms;
    }
    if (hund > 0)  // (a hit fully eaten by a shield shows no number)
        hits.push_back({src ? src->id : 0, dst.id, std::max(1, hund / 100), now_ms, std::uint8_t(is_auto), std::uint8_t(sub),
                    std::uint8_t(hit_flags_ | (physical ? kHitPhysical : 0) | (tag.from == DmgFrom::Burn ? kHitDot : 0)), hit_popup_,
                    std::uint8_t(!is_auto && src && src->kind == UnitKind::Champion && tag.from == DmgFrom::Skill &&
                                 tag.slot < src->skill.size() ? tag.slot : 0)});
    if (dst.hp <= 0 && dst.st.has(StatusKind::Undying)) dst.hp = 1;  // [U-614] it cannot fall below 1 HP while it lasts
    if (dst.hp <= 0 && !(src && src->kind == UnitKind::Nexus) && kit_rise(dst)) return;  // [sec-roles] [U-614] an alive revive (kit.cpp)
    if (dst.hp <= 0 && lol_bailout(dst)) return;                      // [U-614] saved for a moment (League section)
    // A cast can hit several units or tick repeatedly. Charge it once per slot and cast.
    if (src && src->team != dst.team && src->kind == UnitKind::Champion && dst.hp > 0 && !dst.is_structure() &&
        src->ally_strike.remaining && now_ms < src->ally_strike.until) {
        auto& buff = src->ally_strike;
        bool consume = is_auto && tag.from == DmgFrom::Auto;
        if (tag.from == DmgFrom::Skill && tag.slot >= std::uint8_t(Slot::Q) && tag.slot <= std::uint8_t(Slot::R)) {
            auto& previous = buff.procced[tag.slot - std::uint8_t(Slot::Q)];
            const auto time = src->ab[tag.slot].last_cast_ms;
            if (previous != time) previous = time, consume = true;
        }
        if (consume) {
            --buff.remaining;
            Unit* caster = find(buff.caster);
            if (!caster || caster->team != src->team) caster = src;
            if (buff.slow > 0 && buff.slow_ms > 0)
                apply_cc(caster->stats, caster->id, dst, StatusKind::Slow, buff.slow_ms, buff.slow, SubElement::Physical);
            const auto previous = dmg_tag_;
            const auto previous_type = dmg_type_;
            dmg_tag_ = {DmgFrom::Passive};
            dmg_type_ = 0;
            deal_damage(caster, dst, buff.damage, SubElement::Physical, false, false);
            dmg_type_ = previous_type;
            dmg_tag_ = previous;
            return; // the bonus hit dispatches a lethal event itself
        }
    }
    if (dst.hp > 0) return;
    // [U-81] Spiritual Water Flask: immortal while drinking → 3 s "dead", then 5 × 5 % heals
    if (dst.flask_until > now_ms) {
        dst.flask_until = 0;
        dst.hp = 1;
        dst.st.add(StatusKind::Stun, now_ms + 3'000, 0, dst.id);
        dst.untargetable_until = now_ms + 3'000;
        dst.flask_revive = 5;
        dst.flask_next_ms = now_ms + 3'000;
        add_feed(std::format("{} cheats death (Spirit Flask)", dst.name));
        return;
    }
    on_kill(by, dst, own_lava);
}

// [U-628] Following a target. While it can be acted on (`ok`: seen, or sensed for a skill that may), its spot is remembered.
// A champion keeps following a target that went out of sight: to the spot where it was seen last, for kChaseMemoryMs (it acts on
// it again as soon as it is seen). Then, or when it is dead / gone, the order ends (end_target_order).
bool World::follow_target(Unit& u, const Unit* t, bool ok) {
    if (ok) {
        u.order.x = t->ux(), u.order.y = t->uy(), u.order.seen_ms = now_ms;
        return true;
    }
    if (t && t->alive && u.kind == UnitKind::Champion && !u.auto_acquired && u.order.seen_ms > 0 && now_ms - u.order.seen_ms < kChaseMemoryMs) {
        u.windup_end_ms = 0;
        if (dist2(u.ux(), u.uy(), u.order.x, u.order.y) > 48LL * 48) {  // (there: it waits, in case the target shows up again)
            if (now_ms - u.repath_ms > 300) path_to(u, u.order.x, u.order.y);
            follow_path(u);
        }
        return false;
    }
    end_target_order(u);
    return false;
}

void World::end_target_order(Unit& u) {
    u.windup_end_ms = 0;
    if (u.order.from_amove) {  // [U-628] an attack-move goes on where it was going
        const Order o = u.order;
        u.order = {OrderKind::AttackMove, 0, o.mx, o.my, o.mslot};
        path_to(u, o.mx, o.my);
        return;
    }
    u.order = {};
}

void World::update_attack(Unit& u) {
    Unit* t = find(u.order.target);
    if (t && t->alive && ((t->is_structure() && !vulnerable(*t)) || zone_protects(&u, *t))) t = nullptr;  // ends at once ([U-614] a zone: not from outside)
    if (!follow_target(u, t, t && t->alive && targetable(*t, u.kind == UnitKind::Turret) && (u.team == Team::Neutral || visible_to(u.team, *t)))) return;  // [U-628]
    const int attack_reach = t->rifle_owner == u.id && t->rifle_until > now_ms && u.innate() == Innate::Arsenal ? 1800 : u.attack_range;
    if (grove_protects(&u, *t)) {
        if (u.kind != UnitKind::Champion || u.auto_acquired || u.order.from_amove) return end_target_order(u);
        return tend_grove(u, *t, false);
    }
    const bool elemental = u.kind == UnitKind::Champion && champions()[std::size_t(u.champ)].element != Element::None;
    // A replacement target needs its own windup. Reissuing the same order keeps the original strike time.
    if (u.windup_target != t->id) u.windup_end_ms = 0;
    const bool swinging = u.windup_end_ms != 0;
    const std::int32_t buffer = swinging ? swing_hold(u) : 0;
    const bool committed = buffer == kUnlimitedSwingHold;
    const std::int64_t gap = edge_gap(u, *t);  // [U-133] closest edges
    if (!committed && u.auto_acquired && gap > attack_reach) {  // [X-99] finish a committed attack, never chase
        u.auto_acquired = false;
        end_target_order(u);
        return;
    }
    // [sec-vision] [U-688] an ambush (SkillDef stealth_leap): from my stealth — a passive's also from a bush — my autoattack reaches farther:
    // I leap at the target (the leap ends the stealth, like Rengar's), then strike
    if (!committed && gap > attack_reach && !u.pulled && u.kind == UnitKind::Champion) {
        const int bx = u.ux() / kCellUnits, by = u.uy() / kCellUnits;
        const bool bush = Grid::in_bounds(bx, by) && grid.at(bx, by).bush() == Bush::Alive;
        std::int32_t leap = u.stealth_def && stealthed(u) ? u.stealth_def->stealth_leap : 0;
        for (const SkillDef* d : u.skill)
            if (d && d->stealth_leap > 0 && d->kind == SkillKind::Passive && bush) leap = std::max<std::int32_t>(leap, d->stealth_leap);
        if (leap > 0 && gap <= attack_reach + leap) {
            const Dir dd = dir_of(std::int64_t(t->x) - u.x, std::int64_t(t->y) - u.y);
            const std::int64_t go = gap - attack_reach / 2;
            const Order keep = u.order;
            domination::mobility(*this, u);
            reveal(u, kStealthKeepAutos);
            start_pull(u, u.x + std::int32_t(dd.x * go / kOne) * kSub, u.y + std::int32_t(dd.y * go / kOne) * kSub, 1'600);
            u.order = keep;
            return;
        }
    }
    // [U-712] Dota-like: a swing that has started holds up to 250 beyond the range (the attack range buffer, npc_units.txt); [U-758] in the
    // other systems 16 (the bodies' sway and turning moved the edge in and out of range by a few units: the swing started over);
    // [U-758] in range, the next swing not ready yet: a chaser that was walking closes in to close_in inside its range (League: it "may
    // finish its movement at a slightly closer distance"), so the target's next step does not take it out of range again (it stood and
    // walked every other tick)
    const std::int32_t close_in = std::min(16, attack_reach / 4);
    const bool closing = !swinging && now_ms < u.attack_ready_ms && now_ms - u.last_move_ms <= 2 * 1'000 / std::int64_t(cfg.tick_hz) &&
                         gap > attack_reach - close_in;
    if ((!committed && gap > attack_reach + buffer) || closing) {
        u.windup_end_ms = 0;
        if (u.kind == UnitKind::Minion)
            chase_step(u, *t);  // [U-724] round the others, not into their backs
        else  // [U-758] the shortest way, like League's (champions, monsters: they walked straight into walls)
            chase(u, *t, attack_reach - close_in + reach_of(u) + reach_of(*t));
        return;
    }
    const Dir want = dir_of(std::int64_t(t->x) - u.x, std::int64_t(t->y) - u.y);
    turn_towards(u, want);
    if (!auto_allowed(u)) {  // [U-474] hard CC, chi block (bending autos), disarm (weapon autos)
        u.windup_end_ms = 0;  // [U-508] the swing starts over (it used to land the moment the block ended)
        return;
    }
    // [U-191] melee autoattacks can't reach flying / water-raised units
    const bool melee_auto = u.kind == UnitKind::Champion || u.clone ? u.stats.range == Range::Melee : attack_reach < 200;  // ([U-766] champions: the flag)
    if (melee_auto && unit_height(*t) > ground_height(u.ux(), u.uy()) + 40) {  // [U-216] melee reach 40
        if (u.kind == UnitKind::Champion) refuse(u, "target is in the air / on water: melee can't reach");
        u.order = {};
        u.windup_end_ms = 0;
        return;
    }
    if (u.st.has(StatusKind::Blind) && !allows(Mech::BlindMiss)) {  // [U-160] blinded: no autoattacks ([U-694] League: they go, but miss)
        u.windup_end_ms = 0;
        return;
    }
    if (elemental) {  // [U-125] eclipse mutes fire autoattacks too
        const Element el = champions()[std::size_t(u.champ)].element;
        if (sky_boost(el, sky).muted) return;
    }
    if (u.windup_end_ms == 0) {
        if (now_ms < u.attack_ready_ms) return;
        // [U-715] Dota-like: the swing starts only once the attacker faces the target (within 11.5°)
        if (turn_sys_ == StatSystem::Dota && (std::int64_t(u.face.x) * want.x + std::int64_t(u.face.y) * want.y) / kOne < face_min()) return;
        domination::windup(*this, u, *t);
        u.attack_motion.begin(now_ms);
        u.windup_end_ms = now_ms + std::max(1, attack_windup_ms(u));  // [U-765] (it was 30 % of the attack time for everyone)
        u.windup_target = t->id;
        return;
    }
    if (now_ms < u.windup_end_ms) return;
    u.windup_end_ms = 0;
    u.attack_ready_ms = now_ms + attack_period_ms(u) - attack_windup_ms(u);  // [U-765] the recovery: the rest of the attack time
    fire_auto(u, *t);
}

// [U-393] autoattacks on a wall cell (champions whose AutoAttackDef has hits_walls): walk in range, hit it at the
// autoattack speed with wall_pct % of the autoattack, by the element rules of walls (wall_effect_pct).
void World::update_attack_wall(Unit& u) {
    const int cx = u.order.x / kCellUnits, cy = u.order.y / kCellUnits;
    const bool bush = Grid::in_bounds(cx, cy) && grid.at(cx, cy).wall() == Wall::None && grid.at(cx, cy).bush() == Bush::Alive && auto_def(u).hits_bushes;  // [U-614]
    if (u.kind != UnitKind::Champion || !Grid::in_bounds(cx, cy) || (grid.at(cx, cy).wall() == Wall::None && !bush)) {
        u.order = {};
        u.windup_end_ms = 0;
        return;
    }
    const AutoAttackDef& a = champions()[std::size_t(u.champ)].autos;
    const std::int32_t wx = cx * kCellUnits + kCellUnits / 2, wy = cy * kCellUnits + kCellUnits / 2;
    const std::int64_t gap = isqrt(dist2(u.ux(), u.uy(), wx, wy)) - body_reach(*u.body, size_pct(u)) - kCellUnits / 2;
    if (gap > u.attack_range) {
        u.windup_end_ms = 0;
        if (now_ms - u.repath_ms > 300) path_to(u, wx, wy);
        follow_path(u);
        return;
    }
    turn_towards(u, dir_of(std::int64_t(wx) - u.ux(), std::int64_t(wy) - u.uy()));
    const bool elemental = champions()[std::size_t(u.champ)].element != Element::None;
    if (!auto_allowed(u) || u.st.has(StatusKind::Blind)) return;  // [U-474]
    if (u.windup_end_ms == 0) {
        if (now_ms < u.attack_ready_ms) return;
        u.attack_motion.begin(now_ms);
        u.windup_end_ms = now_ms + std::max(1, attack_windup_ms(u));  // [U-765]
        return;
    }
    if (now_ms < u.windup_end_ms) return;
    u.windup_end_ms = 0;
    u.attack_ready_ms = now_ms + attack_period_ms(u) - attack_windup_ms(u);
    u.attack_motion.release(now_ms, u.attack_ready_ms, false);
    if (bush) {  // [U-614] the hit cuts the bush (and the ones touching it)
        cut_bushes(wx, wy, kCellUnits);
        u.order = {};
        return;
    }
    const SubElement sub = elemental ? champions()[std::size_t(u.champ)].sub : SubElement::Physical;
    const std::int64_t dmg = std::int64_t(u.stats.attack.total()) / 100 * a.wall_pct / 100 * wall_effect_pct(grid.at(cx, cy).wall(), sub) / 100;
    damage_wall(cx, cy, std::int32_t(std::max<std::int64_t>(1, dmg)), dir_of(std::int64_t(wx) - u.ux(), std::int64_t(wy) - u.uy()));
}

namespace {
int learned_target_pct(const Unit& target, const SkillDef& d) {
    return d.monster_pct && d.kind == SkillKind::Passive && (target.kind == UnitKind::Monster || target.kind == UnitKind::Boss)
               ? d.monster_pct : 100;
}
}  // namespace

AttackBonus World::attack_bonus(const Unit& u, const Unit& t, const SkillDef& d) const {
    for (std::size_t s = 0; s <= std::size_t(Slot::R); ++s) {
        if (u.skill[s] != &d) continue;
        const auto rank = std::max<int>(1, u.ab[s].rank);
        const auto percent = std::min(10'000, d.proc_pct_max_hp + (rank - 1) * d.proc_pct_max_hp_rank);
        const auto floor = resolved(u, Slot(s)).damage;
        if (held_attack::matches(d)) {
            const int extra = u.emp_hits == 1 ? held_attack::health_damage(d,t,rank-1) : 0;
            return {int(std::clamp<std::int64_t>(floor+extra,0,1'000'000)),std::uint8_t(s),d.dmg_type,d.arcane};
        }
        const auto health = std::int64_t(t.stats.health.total()) * percent / 1'000'000;
        // proc_pct_max_hp is the percentage alternative to a flat minimum. Ordinary pct_* fields are additive.
        const auto amount = (std::max(floor, health) + pct_hp_part(d, t) / 100) * learned_target_pct(t, d) / 100;
        return {std::int32_t(std::clamp<std::int64_t>(amount, 0, 1'000'000)), std::uint8_t(s), d.dmg_type, d.arcane};
    }
    return {};
}

namespace {
// A learned attack effect can share a key with a temporary buff. Its active uses stat1/2,
// leaving the damage formula for the passive. Keep the two counters independent of P.
const SkillDef* learned_hit(const Unit& u, std::size_t s) {
    const auto* d = u.skill[s];
    if (!d || d->proc != 1 || !u.ab[s].rank) return nullptr;
    return d->kind == SkillKind::Passive || d->kind == SkillKind::Haste ? d : nullptr;
}

bool restart_hits(const Unit& u, const Unit& t, const SkillDef& d, std::size_t i, std::int64_t now) {
    return (d.proc_same_target && u.learned_on[i] != t.id) ||
           (d.proc_window_ms > 0 && now - u.learned_time[i] > d.proc_window_ms);
}
}  // namespace

void World::add_hit_stack(Unit& source, Unit& target, std::size_t slot, const SkillDef& d) {
    if (!d.hit_stack_max || !d.hit_stack_ms || !target.alive || target.is_structure() || target.ward ||
        source.team == target.team || source.st.has(StatusKind::Break) || !allows(Mech::Stacks)) return;
    auto& list = target.hit_stacks;
    std::erase_if(list, [&](const auto& m) { return m.until <= now_ms; });
    for (auto& m : list) {
        if (m.source != source.id || m.slot != slot) continue;
        m.count = std::min<int>(d.hit_stack_max, m.count + 1);
        m.until = now_ms + d.hit_stack_ms;
        return;
    }
    list.push_back({source.id, std::uint8_t(slot), 1, now_ms + d.hit_stack_ms});
}

void World::league_attack_bonus(Unit& u, Unit& t, AttackBonus bonus, const Stats* src) {
    if (!league_combat()) return;
    const auto apply = [&](AttackBonus hit, const Stats* snapshot) {
        if (hit.damage <= 0 || !t.alive) return;
        const auto saved = dmg_tag_;
        const auto previous = dmg_type_;
        dmg_tag_ = {hit.slot ? DmgFrom::Skill : DmgFrom::Passive, hit.slot};
        dmg_type_ = hit.type;
        deal_damage(&u, t, hit.damage, SubElement::Physical, !hit.magic, false, snapshot);
        dmg_type_ = previous;
        dmg_tag_ = saved;
    };
    apply(bonus, src);
    if (t.is_structure() || u.st.has(StatusKind::Break)) return;
    for (std::size_t sl = 0; sl <= std::size_t(Slot::R); ++sl) {
        const auto* rule = u.skill[sl];
        if (!rule || (sl && !u.ab[sl].rank)) continue;
        if (rule->hit_stack_max) add_hit_stack(u, t, sl, *rule);
        if (rule->hit_refund_ms) refund_cooldown(u, sl, 0, rule->hit_refund_ms);
        if (rule->hit_magic_hp_bp && t.alive) {
            const auto bp = rule->hit_magic_hp_bp + std::int64_t(std::max(0, u.stats.attack.bonus)) * rule->hit_magic_hp_bonus_ad_bp / 10'000;
            auto amount = std::int64_t(t.stats.health.total()) * bp / 1'000'000;
            if (t.kind != UnitKind::Champion && rule->hit_magic_cap >= rule->hit_magic_min && rule->hit_magic_cap)
                amount = std::clamp<std::int64_t>(amount, rule->hit_magic_min, rule->hit_magic_cap);
            apply({std::int32_t(std::min<std::int64_t>(1'000'000,amount)), std::uint8_t(sl), 0, true}, src);
        }
    }
    for (std::size_t i = 0; i < u.learned_hits.size() && t.alive; ++i) {
        const auto s = i + std::size_t(Slot::Q);
        const auto* d = learned_hit(u, s);
        if (!d) continue;
        if (restart_hits(u, t, *d, i, now_ms)) u.learned_hits[i] = 0;
        u.learned_on[i] = t.id;
        u.learned_time[i] = now_ms;
        if (++u.learned_hits[i] < d->proc_every) continue;
        u.learned_hits[i] = 0;
        apply(attack_bonus(u, t, *d), &u.stats);
        if (t.alive && d->proc_dot > 0 && d->tick_ms > 0 && d->dur_ms >= d->tick_ms) {
            // Snapshot rank and offensive ratios on contact. One timer per attacker and slot
            // means rapid attacks extend the effect without suppressing or multiplying ticks.
            const auto base = d->proc_dot + std::int64_t(d->proc_dot_rank) * (u.ab[s].rank - 1);
            const auto scaling = std::int64_t(u.stats.attack.bonus) * d->proc_dot_bonus_ad_bp +
                                 std::int64_t(u.stats.ability_power) * d->proc_dot_ap_bp;
            const auto raw = (base * 1'000'000 + scaling) * learned_target_pct(t, *d) / 100'000'000;
            const auto amount = std::int32_t(std::clamp<std::int64_t>(raw, 0, 1'000'000));
            const auto found = std::ranges::find_if(t.learned_dots, [&](const Unit::LearnedDot& dot) {
                return dot.source == u.id && dot.slot == s;
            });
            auto& dot = found == t.learned_dots.end() ? t.learned_dots.emplace_back() : *found;
            const auto next = dot.next && dot.until >= now_ms ? dot.next : now_ms + d->tick_ms;
            dot = {u.id, std::uint8_t(s), d->dmg_type, d->arcane, amount, d->tick_ms, next, now_ms + d->dur_ms};
        }
        if (t.alive && d->proc_cc != StatusKind::Count && d->proc_cc_ms > 0)
            apply_cc(u.stats, u.id, t, d->proc_cc, d->proc_cc_ms, d->cc_val, SubElement::Physical);
    }
}

void World::apply_passive_dot(Unit& source, Unit& target, const SkillDef& p) {
    if (p.tick_ms <= 0 || p.dur_ms < p.tick_ms) return;
    const auto slot = std::uint8_t(Slot::P);
    auto& dots = target.learned_dots;
    const auto it = std::ranges::find_if(dots, [&](const Unit::LearnedDot& dot) {
        return dot.source == source.id && dot.slot == slot;
    });
    auto& dot = it == dots.end() ? dots.emplace_back() : *it;
    const bool refresh = dot.next && dot.until >= now_ms;
    const int stacks = refresh ? std::min<int>(dot.stacks + 1, std::max<int>(1, p.proc_dot_stack_max)) : 1;
    const auto next = refresh ? dot.next : now_ms + p.tick_ms;
    const int ticks = p.dur_ms / p.tick_ms;
    const int carry = refresh && dot.ticks == ticks ? dot.carry : 0;
    const auto hp_bp = p.proc_dot_hp_bp + std::int64_t(std::max(0, source.stats.ability_power)) * p.proc_dot_hp_ap_bp / 10'000;
    std::int64_t total = p.proc_dot_total + SkillDef::level_gain(p.proc_dot_growth, source.level)
                       + std::int64_t(source.stats.attack.bonus) * p.proc_dot_bonus_ad_bp / 1'000'000
                       + std::int64_t(target.stats.health.total()) * hp_bp / 1'000'000;
    if (p.proc_dot_camp_cap && (target.kind == UnitKind::Monster || target.kind == UnitKind::Boss))
        total = std::min<std::int64_t>(total, p.proc_dot_camp_cap + SkillDef::level_gain(p.proc_dot_camp_growth, source.level));
    if (target.kind == UnitKind::Turret) total = total * p.proc_dot_tower_pct / 100;
    total = total * (100 + (stacks - 1) * p.proc_dot_stack_pct) / 100;
    dot = {source.id, slot, p.dmg_type, p.arcane, 0, p.tick_ms, next, next + (ticks - 1) * p.tick_ms};
    dot.total = std::int32_t(std::clamp<std::int64_t>(total, 0, 1'000'000));
    dot.ticks = ticks;
    dot.carry = carry;
    dot.stacks = stacks;
    dot.heal_pct = p.proc_dot_heal_pct;
    dot.death_heal_pct = p.proc_dot_death_heal_pct;
}

void World::tick_learned_dots(Unit& target) {
    if (!league_combat() || !target.alive) return;
    for (auto& dot : target.learned_dots) {
        while (dot.next <= now_ms && dot.next <= dot.until) {
            dot.next += dot.interval;
            Unit* source = find(dot.source);
            if (!source || source->team == target.team) continue;
            const auto tag = dmg_tag_;
            const auto type = dmg_type_;
            dmg_tag_ = {DmgFrom::Burn, dot.slot};
            dmg_type_ = dot.type;
            int amount = dot.amount;
            if (dot.ticks) {
                dot.carry += dot.total;
                amount = dot.carry / dot.ticks;
                dot.carry %= dot.ticks;
                ++dot.elapsed;
                if (source->alive && dot.heal_pct) heal(*source, amount * dot.heal_pct, source);
            }
            if (amount > 0) deal_damage(source, target, amount, SubElement::Physical, !dot.magic, false);
            dmg_type_ = type;
            dmg_tag_ = tag;
            if (!target.alive || target.hp <= 0) return;
        }
    }
    std::erase_if(target.learned_dots, [&](const auto& dot) { return now_ms >= dot.until; });
}

// One autoattack leaves now: damage, then melee hit at once or a projectile [U-41][U-55][U-56][U-186].
void World::fire_auto(Unit& u, Unit& target) {
    if (std::ranges::any_of(volleys,[&](const auto& v){return v.projectile.owner==u.id && v.end>now_ms;})) return;
    if (grove_protects(&u, target)) return;
    Unit* t = &target;
    domination::fired(*this, u, target);
    u.last_auto_ms = now_ms;       // [U-740]
    if (u.innate() == Innate::MartialPoise && growth::can_hop(*this, u))
        u.poise_until = now_ms + 150;
    reveal(u, kStealthKeepAutos);  // [U-478] attacking ends invisibility ([sec-vision] unless the stealth keeps through autoattacks)
    attack_reveal(u, target);      // [sec-vision] [U-688] League: from fog / a bush the attacker is seen 2 s
    const bool elemental = u.kind == UnitKind::Champion && champions()[std::size_t(u.champ)].element != Element::None;
    // damage: physical attack, or elemental auto [U-56]
    std::int32_t dmg = (elemental ? elemental_auto_damage(u.stats) : u.stats.attack.total()) / 100;
    if (u.kind == UnitKind::Minion && t->kind == UnitKind::Champion) dmg = dmg * (rule_value(RuleKey::MinionChampPct) / 100) / 100;  // [U-156] ([U-742] minion.champ_pct)
    if (u.kind == UnitKind::Turret) {  // [U-309] turret rules ([U-742] rule values turret.*: the turret part's version)
        if (t->kind == UnitKind::Minion) {
            if (const std::int32_t pct = turrets::minion_hit_pct(std::size_t(t->mtype)); pct > 0) dmg = t->stats.health.total() / 100 * pct / 100;
        } else if (t->kind == UnitKind::Champion) {
            // the heat: +ramp_pct a shot in a row up to ramp_max_pct; a switch starts again unless ramp_keep; it ends ramp_ms after the last
            // shot on a champion (0: never)
            const std::int64_t cool = rule_value(RuleKey::TurretRampMs) / 100;
            const bool cold = !u.turret_last || (cool > 0 && now_ms - u.turret_heat_ms > cool);
            if (mode_on(MB::Match) && !mode_rules().list(ML::TurretHeat).empty()) {
                const auto& m = mode_rules();
                const int next = cold ? 0 : std::min(int(m.list(ML::TurretHeat).size()) - 1, u.turret_streak + 1);
                u.turret_streak = u.turret_last == t->id ? next : std::min(next, m.at(ML::TurretHeatKeep, u.tier, 0));
                dmg = std::int32_t(std::int64_t(dmg) * (1'000 + m.at(ML::TurretHeat, u.turret_streak + 1, 0)) / 1'000);
            } else {
                u.turret_streak = !cold && (u.turret_last == t->id || rule_value(RuleKey::TurretRampKeep) > 0) ? u.turret_streak + 1 : 0;
                dmg = dmg * (100 + std::min(rule_value(RuleKey::TurretRampMaxPct) / 100, rule_value(RuleKey::TurretRampPct) / 100 * u.turret_streak)) / 100;
            }
            u.turret_last = t->id, u.turret_heat_ms = now_ms;
        }
    }
    if (const std::int32_t rp = rule_value(RuleKey::NexusRampPct) / 100; u.kind == UnitKind::Nexus && rp > 0 && t->kind == UnitKind::Champion) {
        u.turret_streak = u.turret_last == t->id ? u.turret_streak + 1 : 0;  // [U-742] the titan's heat on one champion (nexus.ramp_*)
        u.turret_last = t->id, u.turret_heat_ms = now_ms;
        dmg = dmg * (100 + std::min(rule_value(RuleKey::NexusRampMaxPct) / 100, rp * u.turret_streak)) / 100;
    }
    if (u.chirush_until > now_ms && keystone_on(u, KeystoneId::ChiRush)) {  // keystone Chi Rush: first auto after a skill +30 % [U-177] ([U-614] not under Break)
        u.chirush_until = 0;
        keystone_used(u, dmg * 30 / 100, t);
        dmg = dmg * 130 / 100;
    }
    const AutoAttackDef& a = auto_def(u);  // [U-614] the autoattack mode in use (kit.cpp)
    dmg = dmg * smite_progression(u) / 100;  // [U-614] Smite-like progression chain (smite.cpp)
    SubElement sub = SubElement::Physical;
    if (elemental) {
        sub = a.sub != 255 ? SubElement(a.sub) : champions()[std::size_t(u.champ)].sub;  // ([U-614] the mode's own element)
        dmg = dmg * sky_boost(base_element(sub), sky_for(u)).power_pm() / 1000;  // [U-370] ([avl-b4] [U-719] E9 my own comet too)
        if (const HeatLevel* hl = heat_of(champions()[std::size_t(u.champ)].auto_heat)) dmg = dmg * hl->dmg_pct / 100;  // [U-534]
    } else if (a.sub != 255 || u.magic_until > now_ms) {  // [U-264] a non-bender in a magic stance ([U-614] or a mode with an element)
        sub = SubElement(a.sub != 255 ? a.sub : u.magic_sub);
        dmg = dmg * sky_boost(base_element(sub), sky_for(u)).power_pm() / 1000;  // [U-370] ([avl-b4] [U-719] E9 my own comet too)
    } else if (u.summon_def && u.summon_def->summon_elem && u.summon_def->sub != SubElement::Physical) {  // [avl-b3] [U-719] E6 a summon's
        sub = u.summon_def->sub;                                                                          // own element (a dragon's fire)
        dmg = dmg * sky_boost(base_element(sub), sky_for(u)).power_pm() / 1000;
    }
    if (u.overheat_until > now_ms) dmg = dmg * (100 + champions()[std::size_t(u.champ)].own.full_pct) / 100;  // [U-614] overheated autoattacks
    const SkillDef* emp = u.emp_hits && now_ms < u.emp_until ? u.emp_def : nullptr;  // [U-614] an empowered autoattack (kit.cpp)
    const bool separate = emp && emp->empower_skill && league_combat();
    auto bonus = separate ? attack_bonus(u, *t, *emp) : AttackBonus{};
    if (u.innate() == Innate::Arsenal) {
        const bool marked = t->rifle_owner == u.id && t->rifle_until > now_ms;
        bonus.weapon = marked ? u.arsenal.off : u.arsenal.main;
        if (marked) t->rifle_until = 0;
        if (bonus.weapon == Arsenal::Flame) dmg = dmg * 110 / 100;
        if (bonus.weapon == Arsenal::Disc) {
            const auto travel = isqrt(dist2(u.ux(), u.uy(), t->ux(), t->uy()));
            const int speed = 600 + 75 * std::max(0, u.stats.attack_speed.bonus / 1000);
            u.attack_ready_ms = now_ms + 200 + travel / 5 + travel * 1000 / speed;
        }
    }
    if (emp && !separate) dmg = dmg * (100 + emp->empower_pct) / 100;
    // [sec-roles] [U-614] an empowered one's own crit chance, its % on monsters, its heal (kit mechanics, SkillDef empower_*)
    const std::int32_t emp_crit = emp ? emp->empower_crit * 100 : 0;
    if (emp && emp->monster_pct && (t->kind == UnitKind::Monster || t->kind == UnitKind::Boss)) dmg = dmg * emp->monster_pct / 100;
    if (emp && emp->empower_heal) heal(u, std::int32_t(std::int64_t(u.stats.health.total()) * emp->empower_heal / 10'000 / (t->kind == UnitKind::Champion ? 1 : 2)), &u);
    u.stats.crit_chance += emp_crit;
    const bool crit_roll = roll_crit(u, dmg, nullptr, false);  // [U-463][U-588] (chances.cpp): both rolls always
    u.stats.crit_chance -= emp_crit;
    const bool crit = roll_very(u, dmg) > 10'000 || crit_roll;
    u.attack_motion.release(now_ms, u.attack_ready_ms, crit);
    if (emp) {
        if (!separate) dmg += emp->empower_dmg;
        if (emp->empower_cc && emp->cc != StatusKind::Count) {
            const auto idx = slot_of(u, emp);
            const int steps = idx < u.ab.size() ? std::max(0, int(u.ab[idx].rank) - 1) : 0;
            next_auto_cc_ = {emp->cc, emp->cc_ms + steps * emp->cc_ms_rank, emp->cc_val + steps * emp->cc_val_rank};
        }
        if (emp->drop_ms > 0 && allows(Mech::GroundDrops))  // [U-614] a held thing: the hit throws it up, it lands by the target (catch it to hold it again)
            drop_thing(*emp, u.team, u.id, t->x, t->y, dir_of(std::int64_t(t->x) - u.x, std::int64_t(t->y) - u.y), emp->sub, u.stats);
        // An area charge is consumed by land_auto only after evasion checks.
        if (!separate || !held_attack::matches(*emp)) {
            if (--u.emp_hits == 0) u.emp_def = nullptr, recompute_stats(u);
            else u.emp_until = empower_after_use(*emp, now_ms, u.emp_until, u.emp_hits);
        }
    }
    // [U-614] one autoattack as several hits (or one merged hit): the first leaves now, the others after hit_gap_ms each
    const std::int32_t each = dmg * a.hit_pct / 100;
    // [U-694] League section: the on-attack effects fire now, as it leaves (a miss too); what their counting armed goes with its first hit
    next_auto_arm_ = allows(Mech::OnAttack) ? lol_on_attack(u, *t, dmg, crit, nullptr) : 0;
    if (emp && emp->extra_shot_ms) {
        const int split=u.level>=13?60:u.level>=7?55:50;
        auto_hits_.push_back({u.id,t->id,now_ms+emp->extra_shot_ms,each,sub,crit,split});
        for (int i=1;i<=4;++i)
            if (const auto* d=u.skill[i]; d && d->extra_shot_refund_ms) {
                const int refund=t->kind==UnitKind::Champion?d->extra_shot_champ_ms:d->extra_shot_refund_ms;
                u.ab[i].cd_end_ms=std::max(now_ms,u.ab[i].cd_end_ms-refund);
            }
    }
    release_auto(u, *t, each, sub, crit, bonus);
    for (int k = 1; k < a.hits; ++k) auto_hits_.push_back({u.id, t->id, now_ms + std::int64_t(k) * a.hit_gap_ms, each, sub, crit});
    if (u.innate() == Innate::Arsenal) arsenal_switch(u, 1);
    else if (a.ammo > 0) {  // [U-614] ammo: the last shot of the mode brings the next mode
        if (u.auto_ammo < 0) u.auto_ammo = a.ammo;
        if (--u.auto_ammo <= 0) set_auto_mode(u, (u.auto_mode + 1) % std::max<int>(1, champions()[std::size_t(u.champ)].modes));
    }
}

// [U-765] the same steps as fire_auto, land_auto (a divided autoattack's second element), deal_damage and apply_hit for one plain hit
// (all hits of a split one), read-only: the Smite-like progression is only looked at, a chance damage block never counted
std::int64_t World::auto_damage_preview(const Unit& a, const Unit& t) const {
    const ChampionDef* c = a.kind == UnitKind::Champion ? &champions()[std::size_t(a.champ)] : nullptr;
    const bool elemental = c && c->element != Element::None;
    std::int64_t dmg = (elemental ? elemental_auto_damage(a.stats) : a.stats.attack.total()) / 100;
    if (a.kind == UnitKind::Minion && t.kind == UnitKind::Champion) dmg = dmg * (rule_value(RuleKey::MinionChampPct) / 100) / 100;
    if (a.kind == UnitKind::Turret && t.kind == UnitKind::Minion)  // (the turret part's share of a minion's health: what it takes, defences or not)
        if (const std::int32_t pct = turrets::minion_hit_pct(std::size_t(t.mtype)); pct > 0) return std::int64_t(t.stats.health.total()) * pct / 100;
    if (c && a.chirush_until > now_ms && keystone_on(a, KeystoneId::ChiRush)) dmg = dmg * 130 / 100;
    const AutoAttackDef& ad = auto_def(a);
    if (ad.prog[0] > 0 && allows(Mech::AttackProgression)) {  // (smite_progression, without stepping it)
        const bool again = now_ms - a.prog_ms > ad.prog_reset_ms || a.prog_step >= ad.prog.size() || ad.prog[a.prog_step] <= 0;
        dmg = dmg * ad.prog[again ? 0 : a.prog_step] / 100;
    }
    SubElement sub = SubElement::Physical;
    if (elemental) {
        sub = ad.sub != 255 ? SubElement(ad.sub) : c->sub;
        dmg = dmg * sky_boost(base_element(sub), sky_for(a)).power_pm() / 1000;
        if (const HeatLevel* hl = heat_of(c->auto_heat)) dmg = dmg * hl->dmg_pct / 100;
    } else if (ad.sub != 255 || a.magic_until > now_ms) {
        sub = SubElement(ad.sub != 255 ? ad.sub : a.magic_sub);
        dmg = dmg * sky_boost(base_element(sub), sky_for(a)).power_pm() / 1000;
    } else if (a.summon_def && a.summon_def->summon_elem && a.summon_def->sub != SubElement::Physical) {
        sub = a.summon_def->sub;
        dmg = dmg * sky_boost(base_element(sub), sky_for(a)).power_pm() / 1000;
    }
    if (c && a.overheat_until > now_ms) dmg = dmg * (100 + c->own.full_pct) / 100;
    AttackBonus bonus;
    if (const SkillDef* emp = a.emp_hits && now_ms < a.emp_until ? a.emp_def : nullptr) {
        const bool separate = emp->empower_skill && league_combat();
        if (separate) bonus = attack_bonus(a, t, *emp);
        else dmg = dmg * (100 + emp->empower_pct) / 100;
        if (emp->monster_pct && (t.kind == UnitKind::Monster || t.kind == UnitKind::Boss)) dmg = dmg * emp->monster_pct / 100;
        if (!separate) dmg += emp->empower_dmg;
    }
    const std::int64_t each = dmg * ad.hit_pct / 100;
    // one hit's part of one element after the defences (deal_damage with dmg_type_ 0, then apply_hit's sleep and wet-against-fire)
    const auto landed = [&](std::int64_t points, SubElement s, bool spell = false, bool magic = false) -> std::int64_t {
        if (points <= 0) return 0;
        const bool physical = s == SubElement::Physical && !magic;
        points = mode_damage(&a, t, std::int32_t(points));
        if (const std::int32_t dd = lol_damage_dealt(a)) points = points * std::max(0, 10'000 + dd) / 10'000;
        if (league_combat()) points = passive_block(&a,t,std::int32_t(points));
        points = lol_monster_damage(&a, t, std::int32_t(points));
        std::int64_t d = points;
        if (physical) {
            std::int64_t def = t.stats.defence.total();
            if (!league_combat() && def > 0 && t.stats.range == Range::Melee && t.kind == UnitKind::Champion) def = def * (100 + kMeleeDefenceBonusPct) / 100;
            const std::int64_t pierced = smite_pierce(a.stats, def);
            const std::int64_t old_dota = allowed().section[std::size_t(Section::Dota)] ? dota_armour_mitigate(d, pierced, dota_rule(RuleKey::DotaArmourFormula)) : -1;
            d = old_dota >= 0 ? old_dota : mitigate(d, pierced);
            if (!spell && t.stats.damage_block > 0 && !t.st.has(StatusKind::Break) && t.stats.block_chance <= 0) d = std::max<std::int64_t>(0, d - t.stats.damage_block / 100);
        } else if (league_combat()) {
            std::int64_t mr = t.stats.elemental_defence.total();
            if (mr > 0) mr = std::max<std::int64_t>(0, mr * std::clamp(10'000 - a.stats.magic_pen_pct, 0, 10'000) / 10'000 - a.stats.magic_pen);
            d = mitigate(d, mr);
        } else {
            d = after_element_resist(std::int32_t(dota_magic_resist(elemental_damage(std::int32_t(d), a.stats, t.stats), t)), base_element(s), t.stats);
        }
        std::int64_t hund = post_mitigation(&a, t, reduce_damage(&a, t, d, physical, !spell) * 100, false);
        if (t.st.has(StatusKind::Sleep)) hund = hund * (100 + t.st.value(StatusKind::Sleep)) / 100;
        if (fire_family(s) && s != SubElement::Lightning && t.st.has(StatusKind::Wet)) hund = hund * (100 - elements::kWetVsFirePct) / 100;
        return hund;
    };
    const std::int64_t part = ad.sub2 != 255 && ad.sub2_pct > 0 ? each * std::clamp<int>(ad.sub2_pct, 0, 100) / 100 : 0;
    auto total = (landed(part, SubElement(ad.sub2)) + landed(each - part, sub)) * std::max<int>(1, ad.hits);
    const auto value = [&](AttackBonus hit) {
        return hit.type ? std::int64_t(hit.damage) * 100 : landed(hit.damage, SubElement::Physical, true, hit.magic);
    };
    total += value(bonus);
    if (c && league_combat() && !t.is_structure() && !a.st.has(StatusKind::Break)) {
        for (std::size_t i = 0; i < a.learned_hits.size(); ++i) {
            const auto s = i + std::size_t(Slot::Q);
            const auto* d = learned_hit(a, s);
            if (!d) continue;
            const bool reset = restart_hits(a, t, *d, i, now_ms);
            if ((reset ? 0 : a.learned_hits[i]) + 1 >= d->proc_every) total += value(attack_bonus(a, t, *d));
        }
    }
    return total;
}

// Passive damage uses whole points, while the stored stats and HP use hundredths.
// For current-HP hits, the flat amount is a floor and HP is sampled before the attack.
static int passive_damage(const SkillDef& p, const Unit& u, const Unit& target, int pre_hit_hp) {
    const auto gain = [&](int n) { return SkillDef::level_gain(n, u.level); };
    const std::int64_t ap = std::max(0, u.stats.ability_power);
    const auto hp_bp = p.proc_pct_max_hp + gain(p.proc_hp_growth_bp) + ap * p.proc_hp_ap_bp / 10'000;
    const auto max_hp = std::int64_t(target.stats.health.total()) / 100;
    std::int64_t damage = p.proc_dmg + gain(p.proc_dmg_growth) + max_hp * hp_bp / 10'000;
    if (p.proc_current_hp_bp)
        damage = std::max(damage, std::int64_t(pre_hit_hp) * p.proc_current_hp_bp / 1'000'000);
    damage += (std::int64_t(u.stats.attack.total()) * (p.proc_ad_pct + gain(p.proc_ad_growth)) +
               std::int64_t(std::max(0, u.stats.attack.bonus)) * p.proc_bonus_ad_pct + ap * p.proc_ap_pct) / 10'000;
    if (target.kind == UnitKind::Minion && p.proc_minion_pct) damage = damage * p.proc_minion_pct / 100;
    if (target.kind == UnitKind::Monster && p.proc_monster_pct) damage = damage * p.proc_monster_pct / 100;
    if (target.is_structure() && p.proc_tower_pct) damage = damage * p.proc_tower_pct / 100;
    if (target.kind != UnitKind::Champion && p.proc_nonchamp_cap)
        damage = std::min<std::int64_t>(damage, p.proc_nonchamp_cap);
    return int(std::clamp<std::int64_t>(damage, 0, 1'000'000));
}

void World::passive_proc(Unit& u, Unit* target, std::uint8_t trigger, std::int32_t pre_hit_hp) {
    if (u.kind != UnitKind::Champion || !u.alive || now_ms < u.proc_ready_ms || u.st.has(StatusKind::Break)) return;  // [U-476]
    const SkillDef* p = u.skill[std::size_t(Slot::P)];
    if (!p || ((trigger == 5 || trigger == 6) && !allows(Mech::Takedowns))) return;  // ([U-594] takedown triggers: League section)
    if (p->needs && !missing_need(u, *p).empty()) return;  // [avl-b5] [U-719] only while what it needs is near (Hakoda by the water)
    if (!cond_refuses(u, *p, false).empty()) return;     // [avl-b5] [U-719] its refuse rows stop it while they hold (Desna: only with Eska near)
    if (p->proc_per_target && target && (trigger == 1 || trigger == 2)) {
        auto& locks = u.proc_target_cooldowns;
        std::erase_if(locks, [&](const auto& lock) { return lock.second <= now_ms; });
        if (std::ranges::any_of(locks, [&](const auto& lock) { return lock.first == target->id; })) return;
    }
    if (p->proc_every > 1 && (trigger == 1 || trigger == 2) && (p->proc == 1 || p->proc == 2)) {  // [U-614] only every N-th counted hit (kit.cpp)
        if (!count_hit(u, target, trigger)) return;
    } else if ((p->proc != trigger && p->proc_also != trigger) || ((trigger == kProcOnCast || trigger == kProcOnMobKill) &&
                                      p->proc_every > 1 && !count_hit(u, nullptr, 0))) {
        return;
    }
    if (p->proc_champion_only && (!target || target->kind != UnitKind::Champion || target->master || target->team == u.team)) return;
    if (trigger == 2 && p->proc_skill_slot && dmg_tag_.slot != p->proc_skill_slot) return;
    if ((p->proc_dot_total || p->proc_dot_hp_bp) && (!target || !target->alive || target->team == u.team ||
        (target->is_structure() && (target->kind != UnitKind::Turret || !p->proc_dot_tower_pct)))) return;
    if (trigger == 1 && p->travel_charge_units) {
        const bool full = u.travel_charge == 100;
        u.travel_charge = full ? 0 : std::max(0, u.travel_charge - p->charge_auto_cost);
        if (!full) return;
    }
    if (p->proc_target_below && (pre_hit_hp <= 0 || !target || !target->alive || target->team == u.team ||
        std::int64_t(pre_hit_hp) * 100 >= std::int64_t(target->stats.health.total()) * p->proc_target_below)) return;
    if (p->proc_behind) {
        if (!target || std::int64_t(u.x - target->x) * target->face.x +
                       std::int64_t(u.y - target->y) * target->face.y >= 0) return;
    }
    if (p->proc_new_target && target && trigger == 1) {
        // A hit on the same target refreshes the mark, but never pays a second bonus.
        const bool same = u.proc_last_target == target->id && (!p->proc_window_ms || now_ms - u.hit_count_ms < p->proc_window_ms);
        u.proc_last_target = target->id;
        u.hit_count_ms = now_ms;
        if (same) return;
    }
    if (p->proc_mana_base100 && u.stats.resource == ResourceKind::Mana) {
        if (target && (target->team == u.team || target->is_structure())) return;
        auto mana = p->proc_mana_base100 + SkillDef::level_gain(p->proc_mana_growth100, u.level);
        if (target && target->kind == UnitKind::Champion && p->proc_mana_champion_pct)
            mana = mana * p->proc_mana_champion_pct / 100;
        u.res = std::int32_t(std::min<std::int64_t>(u.res_max, std::int64_t(u.res) + mana));
    }
    if (trigger == 4 && std::int64_t(u.hp) * 100 > std::int64_t(u.stats.health.total()) * p->proc_hp_pct) return;
    if (trigger == 3 && p->mark_sides && !vital_near(u, *p)) return void(u.proc_ready_ms = now_ms + 500);  // [fin-kits] a side mark: needs an enemy near
    // A team-wide marker must not disclose a hit outside the team's vision.
    if (!target || target->team == u.team || visible_to(u.team, *target)) u.extra_cue_ms[0] = now_ms;
    const auto ready = now_ms + std::max(0, p->proc_cd_ms - SkillDef::level_gain(p->proc_cd_reduction, u.level));
    if (p->proc_per_target && target && (trigger == 1 || trigger == 2))
        u.proc_target_cooldowns.emplace_back(target->id, ready);
    else u.proc_ready_ms = ready;
    if (p->proc_speed_decay_ms) u.passive_speed_until = now_ms + p->proc_speed_decay_ms;
    if (target && league_combat() && (p->proc_dot_total || p->proc_dot_hp_bp)) apply_passive_dot(u, *target, *p);
    std::int64_t dealt = 0;
    if (const int dmg = target && target->alive && target->team != u.team ? passive_damage(*p, u, *target, pre_hit_hp) : 0; dmg > 0) {
        const std::int32_t before = target->hp;
        const DmgTag saved = dmg_tag_;
        dmg_tag_ = {DmgFrom::Passive};
        dmg_type_ = p->dmg_type;  // [fin-kits] a true-damage passive (a third-stack burst)
        deal_damage(&u, *target, std::int32_t(dmg), p->sub, p->sub == SubElement::Physical && !(league_combat() && p->arcane), /*is_auto=*/false);
        dmg_type_ = 0;
        dmg_tag_ = saved;
        dealt = std::max<std::int64_t>(0, before - target->hp);
    }
    if (target && target->alive && target->team != u.team && p->proc_cc != StatusKind::Count) {
        const int duration = p->proc_cc_ms + SkillDef::level_gain(p->proc_cc_growth_ms, u.level);
        apply_cc(u.stats, u.id, *target, p->proc_cc, duration, p->cc_val, p->sub);
        lol_brittle(u, *target, p->brittle_pct, duration);
    }
    const std::int64_t max_hp = u.stats.health.total();
    const auto below = [&](int pct) { return std::int64_t(u.hp) * 100 < max_hp * pct; };
    const int drain = below(p->proc_heal_low_below) ? p->proc_heal_low_pct : p->proc_heal_pct;
    const int heal_bp = p->proc_heal_max_hp + SkillDef::level_gain(p->proc_heal_hp_growth_bp, u.level);
    const std::int64_t h = p->proc_heal_below && !below(p->proc_heal_below) ? 0 :
        p->proc_healing(u.level, u.stats.ability_power) + SkillDef::level_gain(p->proc_heal_growth100, u.level) +
        dealt * drain / 100 + max_hp * heal_bp / 10'000;
    if (h > 0) heal(u, std::int32_t(h), &u);  // [U-484] a self-heal
    if (p->proc_attached_heal && u.attached_to && h > 0)
        if (Unit* ally = find(u.attached_to); ally && ally->alive && ally->team == u.team && ally->kind == UnitKind::Champion)
            heal(*ally, std::int32_t(h), &u);
    if (p->proc_heal_ally > 0 || p->proc_shield_ally > 0) {  // [U-719] … and the ally champion nearest to me ([avl-b4] proc 8: the ally it cleansed)
        Unit* best = trigger == 8 ? target : nullptr;
        std::int64_t bd = 700LL * 700;
        for (Unit& o : units)
            if (trigger != 8 && &o != &u && o.alive && o.team == u.team && o.kind == UnitKind::Champion && !o.master)
                if (const std::int64_t d2 = dist2(o.ux(), o.uy(), u.ux(), u.uy()); d2 <= bd) bd = d2, best = &o;
        const auto give = [&](Unit& a) {
            if (p->proc_heal_ally > 0) heal(a, std::int32_t(std::int64_t(a.stats.health.total()) * p->proc_heal_ally / 10'000), &u);
            if (p->proc_shield_ally > 0)  // [avl-b5] its shield (Gyatso's gift)
                a.st.add(StatusKind::Shield, now_ms + 3'000, lol_given_shield(&u, std::min(p->proc_shield_ally, 30'000), &a), u.id), a.shield_sub = std::uint8_t(p->sub);
        };
        if (p->radius > 0 && trigger != 8) {  // [avl-b6] [U-719] with a radius: every ally champion within it (Appa's warm fur)
            for (Unit& o : units)
                if (&o != &u && o.alive && o.team == u.team && o.kind == UnitKind::Champion && !o.master &&
                    dist2(o.ux(), o.uy(), u.ux(), u.uy()) <= std::int64_t(p->radius) * p->radius)
                    give(o);
        } else if (best) {
            give(*best);
        }
    }
    const auto shield = std::min(p->proc_shield, 30'000) + SkillDef::level_gain(p->proc_shield_growth100, u.level) +
        (max_hp * p->proc_shield_hp_pct + std::int64_t(u.stats.health.bonus) * p->proc_shield_bonus_hp_pct +
         std::int64_t(u.stats.ability_power) * p->proc_shield_ap_pct + std::int64_t(u.res_max) * p->proc_shield_mana_pct) / 100;
    if (shield > 0) {
        const int ms = p->proc_shield_ms ? p->proc_shield_ms : 3'000;
        u.st.add(StatusKind::Shield, now_ms + ms, lol_given_shield(&u, int(std::min<std::int64_t>(shield, 10'000'000))), u.id);
    }
    if (p->empower_hits) empower_autos(u, *p);  // [avl-b5] [U-719] its proc empowers my next autoattacks (Bumi II's charge after a dash)
    if (p->self_cc != StatusKind::Count && p->self_cc_ms > 0)  // [avl-b4] [U-719] its own status on me at every proc (a spell shield every 10 s)
        u.st.add(p->self_cc, now_ms + p->self_cc_ms, status_value(p->self_cc, p->self_cc_val, p->cc_groups), u.id, status_rule(*p));  // ([U-739])
    if (trigger == 4 && p->clone && p->summon && p->summon_ms) {
        const auto first = units_pending_.size();
        summon(u, *p, u.ux(), u.uy(), p->summon_ms);
        for (auto i = first; i < units_pending_.size(); ++i) {
            auto& image = units_pending_[i];
            image.hp = std::min(u.hp, image.stats.health.total());
            image.stats.attack = {};
            image.skill = {};
            if (p->self_cc == StatusKind::Invisible)
                image.st.add(StatusKind::Invisible, now_ms + p->self_cc_ms, 0, u.id);
        }
    }
    if (p->kill_attack_power_pct && (trigger == 6 || trigger == kProcOnMobKill)) {
        const auto& buff = p->stat_changes[0];
        if (buff.key == StatKey::AttackSpeed && buff.ms > 0) {
            add_timed_stat(u, buff.key, buff.value, buff.pct, buff.ms, 1, u.id, status_rule(*p));
            const int power = std::max(0, u.stats.attack_speed.bonus) * p->kill_attack_power_pct / 100;
            for (const auto key : {StatKey::Attack, StatKey::AbilityPower})
                add_timed_stat(u, key, power, false, buff.ms, 1, u.id, status_rule(*p));
            return;
        }
    }
    if (trigger == 5 || trigger == 6) lol_proc_self(u, *p);  // [U-594] a takedown passive's buffs, resets, stacks ([U-694] 7: on-attack)
    else  // [fin-kits] its own stat changes on me ("self") at every proc too: stacks that build on hits (Volibear-like attack speed)
        for (const SkillDef::StatChange& c : p->stat_changes) {
            if (c.key != StatKey::Count && c.how == 1) add_timed_stat(u, c.key, c.value, c.pct, c.ms, c.stacks, u.id, status_rule(*p));
            // [avl-b5] [U-719] its "hit" stat changes land on the enemy the proc hit (Huan sees the weak points)
            if (c.key != StatKey::Count && c.how == 0 && target && target->alive && target->team != u.team)
                add_timed_stat(*target, c.key, c.value, c.pct, c.ms, c.stacks, u.id, status_rule(*p));
        }
}

// [U-217] the special shapes of an autoattack, after the main hit: splash around the target, a line behind it,
// or chain jumps. Champions use their AutoAttackDef; plain single hits do nothing here.
void World::auto_extras(Unit& u, Unit& primary, std::int32_t dmg, SubElement sub, bool physical, std::int32_t pre_hit_hp) {
    if (u.terrain_blade()) {
        blade_reveal(u);
        blade_hit(u, primary, u.blade.edge, u.blade.edge != Unit::Edge::None);
    }
    if (u.mob >= 0 && std::size_t(u.mob) < std::size(kMonsters)) {  // [U-564] a monster's attack: slow, dimmed sight, life steal
        const MonsterDef& m = kMonsters[std::size_t(u.mob)];
        if (primary.alive && m.hit_slow > 0) apply_cc(u.stats, u.id, primary, StatusKind::Slow, m.hit_ms, m.hit_slow);
        if (primary.alive && m.hit_blind > 0) apply_cc(u.stats, u.id, primary, StatusKind::Blind, m.hit_ms, m.hit_blind);
        if (m.hit_lifesteal > 0 && dmg > 0) heal(u, dmg * m.hit_lifesteal / 100, &u);
        return;
    }
    // [avl-b5] [U-719] E6 a summon skill with proc_every N: every N-th hit of each of its summons puts the skill's crowd control on what
    // it hits (June's shirshu paralyses with its tongue)
    if (const SkillDef* sd = u.summon_def; sd && sd->proc_every > 0 && sd->cc != StatusKind::Count && primary.alive && primary.team != u.team && ++u.hit_count >= sd->proc_every)
        u.hit_count = 0, apply_cc(u.stats, u.id, primary, sd->cc, sd->cc_ms, sd->cc_val, sd->sub);
    if (u.kind != UnitKind::Champion) return;
    if (primary.team != u.team && !primary.ward && !u.st.has(StatusKind::Break)) {
        for (auto sl = std::size_t(Slot::Q); sl <= std::size_t(Slot::E); ++sl) {
            const auto* rule = u.skill[sl];
            auto& rt = u.ab[sl];
            if (!rule || !rule->decoy_every || !rt.rank || ++rt.decoy_attacks < rule->decoy_every) continue;
            rt.decoy_attacks = 0;
            const bool monster = primary.kind == UnitKind::Monster || primary.kind == UnitKind::Boss;
            const auto extra = resolved(u, Slot(sl)).damage + (monster ? rule->decoy_monster : 0);
            const int bp = rule->decoy_haste_bp + (rt.rank - 1) * rule->decoy_haste_rank_bp;
            if (bp && rule->decoy_haste_ms)
                add_timed_stat(u, StatKey::MoveSpeed, bp, true, rule->decoy_haste_ms, 1, u.id, status_rule(*rule));
            if (!primary.alive) continue;
            const auto saved = dmg_tag_;
            dmg_tag_ = {DmgFrom::Skill, std::uint8_t(sl)};
            deal_damage(&u, primary, int(std::min<std::int64_t>(extra, 1'000'000)), skill_sub(u, *rule), !rule->arcane, false);
            dmg_tag_ = saved;
        }
    }
    champ_stack_hit(u, primary);   // [sec-roles] [U-614] champion stacks (kit.cpp)
    if (u.duelist_era()) duel_hit(u, primary);
    else passive_proc(u, &primary, 1, pre_hit_hp);  // [U-416] on-hit passives (empowered autoattack)
    lol_on_hit(u, primary, dmg, sub, physical);  // [U-473] on-hit damage (lol.cpp; [U-614] charged, double hits, cards)
    dota_on_hit(u, primary);           // [U-476] bash, mana break (dota.cpp)
    dota_item_on_hit(u, primary, dmg); // [U-657] the Dota-like item passives (cleave, armour cut, slows, procs …)
    if (u.jbuff == std::uint8_t(JungleBuff::Ember) && u.jbuff_until > now_ms && primary.alive) {  // [U-366]
        apply_cc(u.stats, u.id, primary, StatusKind::Burn, 2'000, lol_buff(&u, primary.stats.health.total() / 200));  // 1 %/s over 2 s ([U-484] buff power)
        apply_cc(u.stats, u.id, primary, StatusKind::Slow, 1'000, lol_buff(&u, kEmberSlowPct));
    }
    const AutoAttackDef& a = auto_def(u);  // [avl-b6] [U-719] the mode in use: a second mode's shape (Azula's chain, Siege Mode's line) used to fall back to the first
    switch (a.shape) {
        case AutoShape::Single: return;
        case AutoShape::Splash: {
            const Circle area{primary.ux(), primary.uy(), a.splash_radius};
            for (Unit& o : units)
                if (&o != &primary && o.alive && o.team != u.team && targetable(o) && touches(hitbox(o), area))
                    deal_damage(&u, o, dmg * a.splash_pct / 100, sub, physical, true);
            return;
        }
        case AutoShape::Line: {
            const Dir d = dir_of(std::int64_t(primary.x) - u.x, std::int64_t(primary.y) - u.y);
            const Shape line = fluid_line(primary.ux(), primary.uy(), d, a.line_length, a.line_width, Flow::Plain, 0, 0);
            for (Unit& o : units)
                if (&o != &primary && o.alive && o.team != u.team && targetable(o) && touches(line, hitbox(o)))
                    deal_damage(&u, o, dmg, sub, physical, true);
            return;
        }
        case AutoShape::Chain: chain_hits(u, primary, dmg, a.chain_count, a.chain_range, a.chain_pct, sub, physical); return;
    }
}

void World::chain_hits(Unit& u, Unit& from_unit, std::int32_t dmg, int count, std::int32_t range, int pct, SubElement sub, bool physical) {
    std::vector<std::uint32_t> done{from_unit.id};
    const Unit* from = &from_unit;
    std::int32_t d = dmg;
    for (int k = 0; k < count; ++k) {
        Unit* next = nullptr;
        std::int64_t bd = std::int64_t(range) * range;
        for (Unit& o : units)
            if (o.alive && o.team != u.team && targetable(o) && std::ranges::find(done, o.id) == done.end()) {
                const std::int64_t dd = dist2(o.ux(), o.uy(), from->ux(), from->uy());
                if (dd <= bd) bd = dd, next = &o;
            }
        if (!next) return;
        d = d * pct / 100;
        deal_damage(&u, *next, d, sub, physical, true);
        done.push_back(next->id);
        from = next;
    }
}

// [U-217] walking AND autoattacking: fire at the closest enemy in range whenever the attack is ready.
void World::attack_on_the_move(Unit& u) {
    if (now_ms < u.attack_ready_ms || !auto_allowed(u) || (u.st.has(StatusKind::Blind) && !allows(Mech::BlindMiss))) return;  // [U-474] ([U-694])
    Unit* best = nullptr;
    std::int64_t bg = u.attack_range + 1;
    for (Unit& o : units)
        if (o.alive && o.team != u.team && o.team != Team::Neutral && targetable(o) && vulnerable(o) && visible_to(u.team, o)) {
            const std::int64_t g = edge_gap(u, o);
            if (g < bg) bg = g, best = &o;
        }
    if (!best) return;
    domination::windup(*this, u, *best);
    u.attack_ready_ms = now_ms + attack_period_ms(u);
    fire_auto(u, *best);
}

// "Fire" / "Earth" / "Team 3" … (+ the suffix for the two nations) for a feed line
static std::string side_name(Team t, std::string_view nation) {
    return t == Team::FireNation ? "Fire" + std::string(nation) : t == Team::EarthNation ? "Earth" + std::string(nation) : std::format("Team {}", team_slot(t) + 1);
}

void World::announce(AnnounceKind kind, std::uint32_t a, std::uint32_t b, Team t) {
    Announce an{kind, a, b, t, now_ms};
    if (const Unit* src = a ? find(a) : nullptr) {  // [U-363]
        an.a_kind = std::uint8_t(src->kind);
        an.a_extra = unit_extra(*src);
    }
    announces.push_back(an);
}

void World::on_kill(Unit* killer, Unit& dead, bool own_lava) {
    if (!dead.alive) return;
    if (mode_spares(dead, killer)) return;  // [U-691] [sec-modes] (the Star Well: champions die only in it)
    // [U-658] own / allied lava killed it: nobody's kill (no kill, assists, gold or team kill; nearby enemies still share the XP)
    const Unit* const lava_by = own_lava ? killer : nullptr;
    if (own_lava) killer = nullptr;
    // [U-695] who saw a monster die (asked while it is alive): a Smite-like camp's timer is shown only to them (server_match.cpp)
    // [U-738] a minion's too: who saw it die is told of its killing hit (hit_seen), so its death plays there
    const bool mob = dead.kind == UnitKind::Minion || dead.kind == UnitKind::Monster || dead.kind == UnitKind::Boss;
    if (mob) {  // (one bit per team of the match: bit = team_slot)
        dead.death_seen = 0;
        for (int t = 0; t < modes.teams; ++t)
            if (visible_to(team_of_index(t), dead)) dead.death_seen = std::uint8_t(dead.death_seen | (1u << t));
    }
    // [U-695] a hero deny's XP taker: asked while the body is alive and still has its debuffs (both are cleared below)
    Unit* const deny_xp = killer && killer->kind == UnitKind::Champion && killer->team == dead.team && killer != &dead ? hero_deny_by(dead) : nullptr;
    lol_on_death(dead, killer);  // [U-614] League: what ends, the berserk kill's credit, stacks (lol.cpp)
    items_on_death(dead);        // [U-656] item effects: a potion's heal, stacks lost on death (economy.cpp)
    resolve_path::death(*this, dead);
    dead.alive = false;
    for (auto& rt : dead.ab) rt.cast_stacks = {};
    world_innate_death(dead);
    dead.hp = 0;
    for (const auto& dot : dead.learned_dots) {
        if (!dot.death_heal_pct || !dot.ticks || dot.elapsed >= dot.ticks || dot.until < now_ms) continue;
        if (Unit* by = find(dot.source); by && by->alive && by->team != dead.team) {
            const auto left = dot.total - std::int64_t(dot.total) * dot.elapsed / dot.ticks;
            heal(*by, std::int32_t(left * dot.death_heal_pct), by);
        }
    }
    dead.casting = false;
    if (mob || (dead.kind == UnitKind::Champion && !dead.master)) {
        for (Unit& by : units) {
            if (!by.alive || by.kind != UnitKind::Champion || by.master || by.team == dead.team || by.st.has(StatusKind::Break)) continue;
            const auto* p = by.skill[std::size_t(Slot::P)];
            if (!p) continue;
            if (p->near_death_heal_bp && p->radius > 0 && dist2(by.ux(), by.uy(), dead.ux(), dead.uy()) <= std::int64_t(p->radius) * p->radius) {
                const int bp = p->near_death_heal_bp + SkillDef::level_gain(p->near_death_growth_bp, by.level);
                heal(by, std::int32_t(std::int64_t(dead.stats.health.total()) * bp / 10'000), &by);
            }
            if (&by != killer) continue;
            if (p->kill_gold_die) {
                int gold = 1 + int(random() % p->kill_gold_die);
                const int crit = std::clamp(by.stats.crit_chance, 0, 10'000);
                if (crit && int(random() % 10'000) < crit) gold += 1 + int(random() % p->kill_gold_die);
                earn_gold(by, gold);
            }
            if (p->kill_skill_mana && dmg_tag_.from == DmgFrom::Skill && by.stats.resource == ResourceKind::Mana &&
                dmg_tag_.slot >= std::uint8_t(Slot::Q) && dmg_tag_.slot <= std::uint8_t(Slot::R)) {
                const int mana = p->kill_skill_mana + SkillDef::level_gain(p->kill_skill_mana_growth, by.level);
                by.res = std::int32_t(std::min<std::int64_t>(by.res_max, std::int64_t(by.res) + mana * 100));
            }
        }
    }
    if (mob && killer && killer->kind == UnitKind::Champion && killer->team != dead.team) {
        const auto* passive = killer->skill[std::size_t(Slot::P)];
        if (passive && passive->proc == kProcOnMobKill) passive_proc(*killer, nullptr, kProcOnMobKill);
    }
    if (mob) {  // [U-738] its killing hit says so (the client plays the death on it); a death without a hit this tick gets one of 0 HP
        auto h = hits.rbegin();  // (the newest first: only this tick's)
        while (h != hits.rend() && h->ms == now_ms && h->dst != dead.id) ++h;
        if (h != hits.rend() && h->ms == now_ms) h->flags |= kHitKill;
        else hits.push_back({killer ? killer->id : 0, dead.id, 0, now_ms, 0, std::uint8_t(SubElement::Physical), kHitKill});
    }
    // [U-508] the body keeps no shields, burns, hastes … (they were drawn on it), a channel dies with its channeller
    dead.st.clear();
    for (const Unit::TimedStat& t : dead.tstats)  // [U-614] (champions: recompute_stats when they come back)
        if (dead.kind != UnitKind::Champion) add_stat(dead.stats, t.key, -t.applied);
    dead.tstats.clear();
    if (dead.form_on) set_form(dead, false);  // [U-614] back to the normal form
    dead.pulled = false, dead.sleep_at = 0, dead.pend_cc = StatusKind::Count;  // [U-524]
    dead.carried_by = 0, dead.vanish_until = 0;  // [U-614]
    dead.burn_acc = 0;
    dead.bleed_acc = dead.frost_acc = 0;  // [fin-bending]
    dead.windup_end_ms = 0;
    dead.poise_until = 0;
    dead.rock_surf = {};
    if (dead.channel_end_ms) {
        dead.channel_end_ms = 0;
        std::erase_if(clouds, [&](const Cloud& c) { return c.kind == CloudKind::Arrival && c.owner == dead.id; });
    }
    // credit goes to the champion owning the killer (minion/turret kills give no gold)
    Unit* k = killer;
    if (k && k->world_object == Innate::SunDisc && k->master)
        if (Unit* owner = find(k->master); owner && owner->team == k->team && owner->kind == UnitKind::Champion)
            k = owner;
    // Use the same killer and helper lists as rewards. Bystanders who
    // merely share lane XP are not credited for a large minion.
    const auto grant_scales = [&](Unit* by) {
        if (!by || by->innate() != Innate::Scalemail || by->kind != UnitKind::Champion ||
            by->master || by->team == dead.team || by->st.has(StatusKind::Break) || dead.master || own_lava) return;
        const auto size = growth::monster_size(dead);
        const int n = growth::scales(dead.kind, dead.mtype, size == MonsterSize::Great, size == MonsterSize::Epic);
        if (!n) return;
        by->scalemail += n;
        recompute_stats(*by);
    };
    if (dead.kind != UnitKind::Champion && k && k->loadout.league.era >= 2) reforged::takedown(*this, *k, dead, true);
    if (dead.kind != UnitKind::Champion && k && k->loadout.league.era == 1) classic510::slain(*this, k, dead);
    dead.classic_state.bleed_at = 0;
    if (k && k->kind == UnitKind::Champion) item_stack_event(*k, 2);  // [U-657] item stacks per kill
    // (nobody killed it: with two teams the other one; with more, nobody's — "the other team" is not one team there)
    Team kt = k ? k->team : (modes.teams != 2 ? Team::Neutral : dead.team == Team::FireNation ? Team::EarthNation : dead.team == Team::EarthNation ? Team::FireNation : Team::Neutral);
    if (k && k->kind == UnitKind::Champion && dmg_tag_.from == DmgFrom::Skill && dmg_tag_.slot < k->skill.size() && k->skill[dmg_tag_.slot])
        k->coins += k->skill[dmg_tag_.slot]->coins_on_kill;  // [U-614] a kill by this skill gives more of the own currency
    auto champs_near = [&](Team t, std::int32_t x, std::int32_t y, std::int64_t r) {
        std::vector<Unit*> out;
        for (Unit& o : units)
            if (o.alive && o.kind == UnitKind::Champion && o.team == t && dist2(o.ux(), o.uy(), x, y) <= r * r) out.push_back(&o);
        return out;
    };
    // the enemies of a team: every team but its own (and the neutrals), not "the other one of two"
    auto foes_near = [&](Team mine, std::int32_t x, std::int32_t y, std::int64_t r) {
        std::vector<Unit*> out;
        for (Unit& o : units)
            if (o.alive && o.kind == UnitKind::Champion && o.team != mine && o.team != Team::Neutral && dist2(o.ux(), o.uy(), x, y) <= r * r) out.push_back(&o);
        return out;
    };
    if (dead.kind == UnitKind::Champion)  // [U-621] takedowns: a skill that hit this champion lately may reset its cooldown
        for (Unit& o : units)
            for (std::size_t sl = 0; sl < o.ab.size() && sl < o.skill.size(); ++sl)
                if (AbilityRt& a = o.ab[sl]; a.reset_on == dead.id && a.reset_until >= now_ms && o.skill[sl]) {
                    a.reset_on = 0;
                    cd_reset(o, *o.skill[sl], sl);
                }
    switch (dead.kind) {
        case UnitKind::Champion: {
            // [sec-dota] [U-692] a hero deny (an ally killed it while an enemy's damage over time made it deniable): no kill, no gold;
            // the enemy who put the debuff gets the XP share (its team near) [F 7.36] (deny_xp: above)
            const bool hero_denied = k && k->kind == UnitKind::Champion && k->team == dead.team && k != &dead;
            if (hero_denied) {
                add_feed(std::format("{} denied {}", k->name, dead.name));
                k = deny_xp;  // (its team takes the XP; nobody gets gold below)
            }
            // [U-300] like LoL: a turret / minion / monster never takes the kill from a champion who hit the victim
            // in the last 10 s — the champion who hit last gets it
            if ((!k || k->kind != UnitKind::Champion) && !own_lava) {
                std::int64_t best = -1;
                for (const auto& [id, ms] : dead.assist_by)
                    if (id && now_ms - ms <= 10'000 && ms > best)
                        if (Unit* c = find(id); c && c->kind == UnitKind::Champion && c->team != dead.team) best = ms, k = c;
            }
            if (k && k->team != Team::Neutral) kt = k->team;  // [U-383] the credited champion's team (also after a monster finished it)
            if (kt == Team::Neutral && modes.teams == 2) kt = dead.team == Team::FireNation ? Team::EarthNation : Team::FireNation;  // ([U-695] more teams: nobody's)
            if (dead.loadout.league.era == 1 || (k && k->loadout.league.era == 1)) classic510::slain(*this, k, dead);
            ++dead.deaths;
            smite_champion_died(dead, k, kt);  // [U-690] (sec-smite) the curse's bounty, fallen buffs, tickets, points
            dota_champion_died(dead);  // [U-657] urns fill, items that fall where it died (dota.cpp)
            // [U-495] −3 s: after the timer the companion still has to fetch the body
            dead.respawn_ms = now_ms + mode_respawn_ms(dead, respawn_time_ms(dead));  // [sec-dota] (the game's 8 s + 2 s per level, or the Dota-like table of its patch; [sec-modes] the mode's timers)
            try_revive(dead);  // [U-614] a revive shortens it
            if (kt != Team::Neutral && !own_lava) ++team_kills[team_slot(kt)];
            if (dead.loadout.league.era == 1)
                dead.respawn_ms -= (dead.respawn_ms - now_ms) * dead.classic_state.extras.respawn_pct / 10'000;
            std::vector<Unit*> helpers;
            for (const auto& [id, ms] : dead.assist_by)
                if (id && now_ms - ms <= 10'000 && (!k || id != k->id) && !own_lava)
                    if (Unit* h = find(id); h && h->team != dead.team) helpers.push_back(h);
            obj_champion_died(dead, k, helpers);  // [U-689] [sec-epic] objective buffs end, Atakhan, Borrowed Life (lol_objectives.cpp)
            grant_scales(k);
            for (Unit* helper : helpers) grant_scales(helper);
            // [U-262] death recap: the fight that killed — walk back while hits come less than 10 s apart
            {
                DeathRecap rc{dead.id, k ? k->id : 0, now_ms, {}, {}};
                std::int64_t edge = now_ms;
                for (auto h = dead.taken.rbegin(); h != dead.taken.rend(); ++h) {
                    if (edge - h->ms > 10'000 || now_ms - h->ms > 30'000) break;
                    edge = h->ms;
                    rc.hits.push_back(*h);
                }
                std::ranges::reverse(rc.hits);
                // [U-655] what I dealt in the same fight (at least its last 10 s)
                const std::int64_t from = std::min(edge, now_ms - 10'000);
                for (const TakenHit& h : dead.dealt)
                    if (h.ms >= from) rc.dealt.push_back(h);
                recaps.push_back(std::move(rc));
                dead.taken.clear();
                dead.dealt.clear();
            }
            // [U-263] kill announcements: first blood, multikills (next kill within 10 s), sprees, shutdowns, ace
            // ([sec-dota] D6: the one kill bounty, each section its numbers; Dota-like: a streak of 3+ is the shutdown)
            const bool shutdown = allows(Mech::DotaEconomy) ? dead.spree >= 3 : dead.bounty > rules::kBaseBounty;  // [U-413] a bounty above the base = a shutdown
            const std::int32_t bounty = hero_denied ? 0 : mode_bounty(kill_bounty(dead));  // ([sec-modes] the mode's kill gold)
            const std::int64_t kxp = kill_xp(dead);
            dead.spree = 0;
            dead.multi = 0;
            ++dead.death_streak;
            dead.bounty = kill_bounty(dead);
            // [U-410] XP: split between the killer, the assisters and allies nearby
            {
                std::vector<Unit*> share = champs_near(kt, dead.ux(), dead.uy(), rules::kXpRange);
                for (Unit* x : helpers)
                    if (std::ranges::find(share, x) == share.end()) share.push_back(x);
                if (k && k->kind == UnitKind::Champion && std::ranges::find(share, k) == share.end()) share.push_back(k);
                const std::int64_t each = kxp / std::int64_t(std::max<std::size_t>(1, share.size()));
                for (Unit* x : share) reward(*x, dead, 0, kept_xp(*x, each, kxp));  // ([U-614] less sharing loss)
            }
            for (Unit* x : helpers) gain_charge(*x, 8), own_gain(*x, champions()[std::size_t(x->champ)].own.per_takedown);  // [U-614] charges, the own bar,
            if (k && k->kind == UnitKind::Champion) gain_charge(*k, 8), own_gain(*k, champions()[std::size_t(k->champ)].own.per_takedown);
            for (Unit* x : helpers) x->coins += champions()[std::size_t(x->champ)].coin_takedown;  // … the own currency by takedowns
            if (k && k->kind == UnitKind::Champion) k->coins += champions()[std::size_t(k->champ)].coin_takedown;
            for (Unit* helper : helpers)
                if (helper->loadout.league.era == 1) classic510::assist(*this, *helper);
            if (k && k->team != dead.team) reforged::takedown(*this, *k, dead, true);
            for (auto* a : helpers) if (a != k) reforged::takedown(*this, *a, dead, false);
            if (k && k->team != dead.team) domination::takedown(*this, *k);
            for (auto* a : helpers) domination::takedown(*this, *a);
            if (k && k->team != dead.team) sorcery::takedown(*this, *k);
            for (auto* a : helpers) sorcery::takedown(*this, *a);
            lol_takedown(k, helpers, dead);  // [U-594] takedown passives, saved allies, avenging (lol.cpp)
            if (k && k->kind == UnitKind::Champion && !hero_denied) {
                ++k->kills;
                reward(*k, dead, bounty, 0);
                std::string names;  // [U-410] assists in the kill feed
                for (Unit* h : helpers)
                    if (h != k) names += (names.empty() ? "" : ", ") + h->name;
                const std::string sd = shutdown ? std::format(" (shutdown {} g)", bounty) : "";
                if (champions()[std::size_t(dead.champ)].spirit_return)  // [avl-b6] [U-719] a spirit is never shown killed
                    add_feed(names.empty() ? std::format("{} drives {} back to the Spirit World{}", k->name, dead.name, sd)
                                           : std::format("{} drives {} back to the Spirit World — assists: {}{}", k->name, dead.name, names, sd));
                else
                    add_feed(names.empty() ? std::format("{} slew {}{}", k->name, dead.name, sd) : std::format("{} slew {} — assists: {}{}", k->name, dead.name, names, sd));
                k->multi = now_ms - k->last_kill_ms <= 10'000 ? k->multi + 1 : 1;
                k->last_kill_ms = now_ms;
                ++k->spree;
                k->death_streak = 0;
                k->bounty = kill_bounty(*k);  // [U-413]
                if (!first_blood) {
                    first_blood = true;
                    if (allows(Mech::DotaEconomy)) reward(*k, dead, dota_rule(RuleKey::DotaFirstBloodGold), 0);  // [sec-dota] (+135 [F 7.42])
                    announce(AnnounceKind::FirstBlood, k->id, dead.id, k->team);
                } else if (shutdown) {
                    announce(AnnounceKind::Shutdown, k->id, dead.id, k->team);
                } else {
                    announce(AnnounceKind::Kill, k->id, dead.id, k->team);
                }
                if (k->multi >= 2) announce(AnnounceKind(int(AnnounceKind::DoubleKill) + std::min(k->multi, 5) - 2), k->id, dead.id, k->team);
                else if (k->spree >= 3) announce(AnnounceKind(int(AnnounceKind::KillingSpree) + std::min(k->spree, 8) - 3), k->id, dead.id, k->team);
            } else if (!hero_denied) {
                if (backfire_ && lava_by && lava_by != &dead) add_feed(std::format("{} was blown up by the combustion of an ally ({})", dead.name, lava_by->name));  // [U-672]
                else if (backfire_) add_feed(std::format("{} was blown up by their own combustion", dead.name));
                else if (lava_by && lava_by != &dead) add_feed(std::format("{} burned in the lava of an ally ({})", dead.name, lava_by->name));  // [U-658]
                else if (own_lava) add_feed(std::format("{} burned in their own lava", dead.name));
                else if (champions()[std::size_t(dead.champ)].spirit_return) add_feed(std::format("{} returns to the Spirit World", dead.name));  // [avl-b6]
                else add_feed(std::format("{} died", dead.name));
                announce(AnnounceKind::Executed, killer ? killer->id : 0, dead.id, kt);
            }
            {  // ace: every champion of the dead one's team is dead
                bool all_dead = true;
                for (const Unit& o : units)
                    if (o.kind == UnitKind::Champion && o.team == dead.team && o.alive) all_dead = false;
                if (all_dead) announce(AnnounceKind::Ace, 0, 0, kt);
            }
            for (Unit* h : helpers) ++h->assists;  // [U-410] assisters share half of the bounty (the XP was shared above)
            if (!hero_denied) {
                if (k && k->kind==UnitKind::Champion) ward_runes::takedown(*this,*k);
                for (Unit* helper:helpers) ward_runes::takedown(*this,*helper);
            }
            if (!hero_denied) assist_gold(k, dead, helpers, bounty);  // ([sec-dota] D6: Dota-like: the net-worth share of everyone near)
            dead.assist_by = {};
            break;
        }
        case UnitKind::Minion: {
            if (dead.obj) {  // [U-689] [sec-epic] a Shade Mite, the Spirit Charger
                obj_killed(k, {}, dead, kt);
                break;
            }
            if (dead.still) {  // [fin-sections] a still object: a courier's body pays its enemy killer; shrines / deployables nothing
                if (dead.courier_of && k && k->kind == UnitKind::Champion && k->team != dead.team) {
                    reward(*k, dead, allows(Mech::CourierLevels) ? dota_rule(RuleKey::DotaCourierBounty) + dota_rule(RuleKey::DotaCourierBountyLvl) * dead.courier_level : 50, 0);  // ([sec-dota] 25 + 5 per level)
                    const Unit* owner = find(dead.courier_of);
                    add_feed(std::format("{} killed the courier of {}", k->name, owner ? owner->name : std::string("?")));
                }
                if (dead.bounty > 0 && dead.still != 2 && k && k->team != dead.team && k->team != Team::Neutral) {  // [sec-dota] a banner, an old shrine
                    for (Unit& c : units)
                        if (c.kind == UnitKind::Champion && (dead.still == 1 ? c.team == k->team : &c == k)) reward(c, dead, dead.bounty, 0);
                    add_feed(std::format("{} breaks the {}", k->name, dead.name));
                }
                dead.respawn_ms = now_ms + 600;
                break;
            }
            if (dead.ward) {  // [sec-vision] [U-688] a ward: its bounty, XP, the vision score (stealth.cpp)
                ward_killed(k, dead);
                dead.respawn_ms = now_ms + 600;
                break;
            }
            if (dead.master && dead.clone && k && k->team != dead.team && allows(Mech::DotaEconomy)) {  // [sec-dota] an illusion: 5 + level gold and XP [F 7.00]
                if (const std::int32_t b = dota_rule(RuleKey::DotaIllusionBounty); b > 0 && k->kind == UnitKind::Champion) reward(*k, dead, b + dead.level, b + dead.level);
            }
            if (dead.master) {  // [U-614] a summon or a clone gives nothing
                dead.respawn_ms = now_ms + 600;
                break;
            }
            // ([sec-dota] Dota-like lane minion gold / XP: melee, ranged, siege, mega [M] — rule dota.creep_gold)
            const bool dcreep = allows(Mech::DotaEconomy) && dota_rule(RuleKey::DotaCreepGold);
            static constexpr std::int32_t kGoldLol[] = {21, 14, 60, 60}, kXpLol[] = {60, 30, 93, 97}, kGoldDota[] = {37, 47, 69, 22}, kXpDota[] = {57, 69, 88, 25};
            const std::int32_t* kGold = dcreep ? kGoldDota : kGoldLol;
            const std::int32_t* kXp = dcreep ? kXpDota : kXpLol;
            const auto t = std::size_t(dead.mtype);
            if (k && k->team == dead.team) {  // [U-416] a deny (Dota-like): no gold; the enemies nearby get half the XP
                const auto en = foes_near(dead.team, dead.ux(), dead.uy(), rules::kXpRange);  // (every team but the minion's own)
                // ([sec-dota] [U-693] the Dota-like numbers of its patch: enemy XP %, the denier's XP % and gold % of the bounty)
                const std::int64_t epct = allows(Mech::DotaEconomy) ? dota_rule(RuleKey::DotaDenyEnemyXpPct) : 50;
                for (Unit* c : en) reward(*c, dead, 0, kXp[t] * epct / 100 / std::int64_t(std::max<std::size_t>(1, en.size())));
                if (allows(Mech::DotaEconomy) && k->kind == UnitKind::Champion)
                    reward(*k, dead, kGold[t] * dota_rule(RuleKey::DotaDenyGoldPct) / 100, kXp[t] * dota_rule(RuleKey::DotaDenyOwnXpPct) / 100);
                if (k->kind == UnitKind::Champion) add_feed(std::format("{} denied a minion", k->name));
                dead.respawn_ms = now_ms + 600;
                break;
            }
            if (k && k->team == Team::Neutral && allows(Mech::NeutralCamps)) {  // [sec-dota] pulled: killed by neutrals, the enemies near get its XP
                const auto en = foes_near(dead.team, dead.ux(), dead.uy(), rules::kXpRange);
                for (Unit* c : en) reward(*c, dead, 0, kXp[t] * dota_rule(RuleKey::DotaPullXpPct) / 100 / std::int64_t(std::max<std::size_t>(1, en.size())));
                dead.respawn_ms = now_ms + 600;
                break;
            }
            // [U-692] A champion last hit on a standard pays its bonus once per nearby teammate,
            // including the killer even if the finishing projectile travelled farther.
            if (dead.standard_bearer && k && k->kind == UnitKind::Champion && kt != Team::Neutral) {
                const auto bonus = mode_unit_gold(kGold[t]);
                for (Unit& a : units)
                    if (a.kind == UnitKind::Champion && !a.master && a.team == kt &&
                        (&a == k || (a.alive && dist2(a.ux(), a.uy(), dead.ux(), dead.uy()) <= 1'200LL * 1'200)))
                        reward(a, dead, bonus, 0);
            }
            const auto near = champs_near(kt, dead.ux(), dead.uy(), rules::kXpRange);  // [U-195] XP range 1 000
            const std::int64_t share = kXp[t] * 130 / 100 / std::int64_t(std::max<std::size_t>(1, near.size())) + kXp[t] / 4;
            Unit* partner = nullptr;
            int refund = 0;
            if (k && k->kind == UnitKind::Champion && !k->st.has(StatusKind::Break) &&
                near.size() > 1 && std::ranges::find(near, k) != near.end()) {
                const auto* p = k->skill[std::size_t(Slot::P)];
                if (p && p->shared_xp_refund_pct && p->radius > 0) {
                    refund = p->shared_xp_refund_pct;
                    auto nearest = std::int64_t(p->radius) * p->radius;
                    for (Unit* ally : near) {
                        if (ally == k || ally->master) continue;
                        const auto gap = dist2(k->ux(), k->uy(), ally->ux(), ally->uy());
                        if (gap <= nearest) nearest = gap, partner = ally;
                    }
                }
            }
            std::int32_t k_gold = 0;
            for (Unit* c : near) {  // gold: last hit only ([U-614] XP kept)
                std::int32_t g = c == k ? mode_unit_gold(kGold[t]) : 0;  // ([sec-modes] the mode's %)
                std::int64_t x = kept_xp(*c, share, kXp[t] * 130 / 100 + kXp[t] / 4);
                if (refund && (c == k || c == partner)) {
                    const std::int64_t solo = kXp[t] * 130 / 100 + kXp[t] / 4;
                    x += std::max<std::int64_t>(0, solo - x) * refund / 100;
                }
                lol_minion_reward(*c, dead, g, x);  // [sec-roles] [U-687] League: lane-swap, jungle and support penalties (lol_roles.cpp)
                if (c == k) k_gold = g;
                reward(*c, dead, g, x);
            }
            if (k && k->kind == UnitKind::Champion) {
                ++k->cs;
                grant_scales(k);
                gain_charge(*k, 16);  // [U-614] charges, the own currency by last hits
                k->coins += champions()[std::size_t(k->champ)].coin_last_hit;
                if (std::ranges::find(near, k) == near.end()) {
                    std::int32_t g = mode_unit_gold(kGold[t]);  // ([sec-modes] the mode's %)
                    std::int64_t x = 0;
                    lol_minion_reward(*k, dead, g, x);  // [sec-roles]
                    k_gold = g;
                    reward(*k, dead, g, 0);
                }
                lol_minion_killed(*k, dead, k_gold);  // [sec-roles] [U-687] trial points, Gleaning, the Far Strider's gold
            }
            smite_minion_died(dead, kt);  // [U-690] (sec-smite) tickets, siege points
            dead.respawn_ms = now_ms + 600;  // corpse time
            break;
        }
        case UnitKind::Monster:
        case UnitKind::Boss: {
            const bool boss = dead.kind == UnitKind::Boss;
            const MonsterDef* md = dead.mob >= 0 ? &kMonsters[std::size_t(dead.mob)] : nullptr;  // [U-308] its own reward
            // [U-365] worth more after every respawn
            const UnitTweak* tw = tweak_of(dead.name);  // [U-698] its reward and respawn: map data, the version over it (%)
            const std::int32_t gold = (md ? md->gold + md->gold_growth * dead.deaths : boss ? 300 : 70) * (tw ? tw->gold : 100) / 100;
            const std::int64_t xp = (md ? md->xp + std::int64_t(md->xp_growth) * dead.deaths : boss ? 600 : 140) * (tw ? tw->xp : 100) / 100;
            // [U-195] sharers: the killer (no range needed) + champions of the killer's team who hit it in the
            // last 3 s and are within the XP range. Killer counts as N people, every helper as 1.
            std::vector<Unit*> near;
            Unit* kc = k && k->kind == UnitKind::Champion ? k : nullptr;
            if (kc) near.push_back(kc);
            for (const auto& [id, ms] : dead.assist_by)
                if (Unit* h = find(id); h && h != kc && h->alive && h->kind == UnitKind::Champion && h->team == kt &&
                                        now_ms - ms <= rules::kJungleAssistWindowMs &&
                                        dist2(h->ux(), h->uy(), dead.ux(), dead.uy()) <= std::int64_t(rules::kXpRange) * rules::kXpRange)
                    near.push_back(h);
            for (Unit* sharer : near) grant_scales(sharer);
            if (dead.obj) {  // [U-689] [sec-epic] an objective: its own rewards and what comes next (lol_objectives.cpp)
                lol_monster_killed(kc, dead, near, gold);  // [cmp-lol] [U-687] its trial points (+30 each) and monster gold too (they were skipped)
                const Team credited = kc || !near.empty() ? kt : Team::Neutral;
                if (dead.obj == 1 + int(ObjKind::Vilemaw)) kt = credited;  // the Crest uses the same credit as the Web Mother's rewards
                obj_killed(k, near, dead, credited);
                ++dead.deaths;
                break;
            }
            const int n = int(near.size());
            for (Unit* c : near)
                reward(*c, dead, mode_unit_gold(c == kc || !kc ? gold : gold / 2),  // ([sec-modes] %)
                       c == kc ? rules::jungle_killer_xp(xp, n) : kc ? rules::jungle_helper_xp(xp, n) : xp / std::max(1, n));
            if (k && k->kind == UnitKind::Champion) ++k->cs, gain_charge(*k, 16), k->coins += champions()[std::size_t(k->champ)].coin_last_hit;  // ([U-614] charges, coins)
            if (kc) dota_neutral_drop(*kc, dead);  // [U-478]
            dead.respawn_ms = now_ms + (md ? md->respawn_ms : boss ? 300'000 : 120'000) * (tw ? tw->respawn : 100) / 100;
            if (const std::int64_t part = camp_time_s(dead, false); part > 0) dead.respawn_ms = now_ms + part * 1'000;  // [U-742] the spawns part's
            ++dead.deaths;  // [U-365] the next one grows
            if (boss) announce(AnnounceKind::BossSlain, kc ? kc->id : 0, dead.id, kt);  // [U-263] objective taken
            if (md && md->buff != JungleBuff::None && kc) {  // [U-366] the killer carries the buff
                kc->jbuff = std::uint8_t(md->buff);
                kc->jbuff_until = now_ms + md->buff_ms + md->buff_ms * kc->classic_state.extras.buff_pct / 10'000;
            }
            if (!kc && near.empty()) kt = Team::Neutral;  // [U-383] nobody killed it (e.g. a minion): no team reward
            if (md && kt != Team::Neutral && md->team_reward == TeamReward::LionTurtleStack) {  // [U-364] permanent team stack
                ++lion_stacks[team_slot(kt)];
                add_feed(std::format("The Lion Turtle blesses the {} (stack {})", side_name(kt, " Nation"), lion_stacks[team_slot(kt)]));
            }
            if (md && kt != Team::Neutral && md->team_reward == TeamReward::DragonGold)  // [U-364] gold for the whole team
                for (Unit& c : units)
                    if (c.kind == UnitKind::Champion && c.team == kt) reward(c, dead, md->team_value + md->gold_growth * (dead.deaths - 1), 0);
            if (boss) smite_objective_buff(kt, dead);  // [fin-sections] [U-614] Smite-like: a buff for the whole team (smite.cpp)
            lol_monster_killed(kc, dead, near, gold);  // [sec-roles] [U-687] League: offerings, great monster rewards (lol_jungle.cpp)
            // ([sec-dota] where the Ancient Colossus has its pits, only it gives the extra life: dota_monster_died drops the cloak)
            if (md && md->aegis && kc && allows(Mech::Aegis) && !(allows(Mech::RoshanPits) && !cur_map().dota.roshan_pits.empty())) {  // [U-614] Dota-like: the killer gets an extra life for 5 min
                kc->aegis_until = now_ms + 300'000;
                add_feed(std::format("{} takes the {}'s extra life", kc->name, md->name));
            }
            if (boss && !near.empty() && md && md->team_reward == TeamReward::FaceSteal) {  // [X-55] the Face Stealer steals a skill of a random killer for 2 min
                Unit* victim = near[random() % near.size()];
                victim->stolen_slot = std::uint8_t(1 + random() % 4);  // Q W E R
                victim->stolen_until = now_ms + 120'000;
                victim->bending_lost = false;  // ([avl-b2] E2 this one is the Face Stealer's)
                add_feed(std::format("The Face Stealer took a face from {}!", victim->name));
            }
            dota_monster_died(k, dead, kt);  // [sec-dota] [U-692] camps, the Colossus's drops, a Spirit Idol's gifts (dota_world.cpp)
            smite_monster_died(dead, k, near, kt);  // [U-690] (sec-smite) Smite rewards, buffs, timers (smite_objectives.cpp)
            break;
        }
        case UnitKind::Turret:
        case UnitKind::Inhibitor:
        case UnitKind::Nexus: {
            structure_cells_changed(dead);  // its wall is gone [X-95] ([final-sim] only its cells are built again)
            obj_structure_died(dead, kt);  // [U-689] [sec-epic] objective bounties on turrets
            const bool denied = k && k->team == dead.team;  // [U-657] Dota-like: a denied turret gives the enemies half its gold
            // (the enemies: the other team with two, every team but its own with more — not "the other one of two")
            if (denied) kt = modes.teams == 2 ? (dead.team == Team::FireNation ? Team::EarthNation : Team::FireNation) : Team::Neutral;
            const int gold = dead.kind == UnitKind::Inhibitor ? 50 : dead.kind == UnitKind::Turret && mode_on(MB::Match)
                                 ? mode_rules().at(ML::TurretGold, dead.tier, 150) : 150;
            for (Unit& o : units)
                if (o.kind == UnitKind::Champion && (denied ? o.team != dead.team && o.team != Team::Neutral : o.team == kt))
                    earn_gold(o, gold / (denied ? 2 : 1));
            lol_structure_killed(k, dead, kt);  // [sec-roles] [U-687] League: trial points (lol_roles.cpp)
            add_feed(std::format("{} {} destroyed", side_name(dead.team, ""),
                                 dead.kind == UnitKind::Turret ? "turret" : dead.kind == UnitKind::Inhibitor ? "inhibitor" : "NATION SHRINE"));
            announce(dead.kind == UnitKind::Turret ? AnnounceKind::TurretDestroyed : dead.kind == UnitKind::Inhibitor ? AnnounceKind::InhibitorDestroyed
                                                                                    : AnnounceKind::ShrineDestroyed,
                     k ? k->id : 0, dead.id, kt);  // [U-263]
            if (dead.kind == UnitKind::Inhibitor) dead.respawn_ms = now_ms + 240'000;
            smite_structure_died(dead);  // [U-690] (sec-smite) the phoenix's time back, the titan's health
            if (dead.kind == UnitKind::Nexus) {  // [X-12] win
                over = true;
                winner = dead.team == Team::FireNation ? Team::EarthNation : Team::FireNation;
                add_feed(winner == Team::FireNation ? "FIRE NATION WINS" : "EARTH NATION WINS");
            }
            break;
        }
    }
    if (dead.camp_group >= 0) {
        auto& group = camp_groups[std::size_t(dead.camp_group)];
        const auto delay = dead.kind == UnitKind::Monster ? mode_rules()[MK::CampRespawnMs] : 0;
        dead.aggro = 0;
        dead.returning_home = false;
        if (delay) dead.respawn_ms = 0;  // step_match waits for the remaining members
        if (std::ranges::none_of(group.members, [&](auto id) { return find(id)->alive; })) {
            group.focus = 0;
            group.attackers.clear();
            group.outside_ms = -1;
            if (delay) for (auto id : group.members) find(id)->respawn_ms = now_ms + delay;
        }
    }
    mode_on_kill(k, dead, kt);  // [U-691] [sec-modes] score, streaks, shells, treats, crests, bosses
}

}  // namespace em
