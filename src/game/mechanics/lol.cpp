// [U-473] LEAGUE OF LEGENDS MECHANICS — one place for the LoL-style rules of the unified engine:
//   lifesteal (autoattacks), spellvamp (skills), omnivamp (everything), champion vamp (only damage to champions),
//   grievous wounds on hit, on-hit damage, charm, silence, polymorph, healing received (every source),
//   self-healing and heal & shield power [U-484]. LoL-MODIFIED (own): skill / magic power [U-482], buff power [U-484]. Ability power (SkillDef::ap → Scaling::ap_pct)
//   and magic penetration (flat / %, added to the elemental pens in core elemental_damage) are LoL stats too [U-475].
// Champions / items / skills only hold the NUMBERS (Stats fields, StatKey names, ChampionDef::crits, StatusKind::Fear);
// the rules live here ([U-588] critical strikes: the one crit system, World::roll_crit in chances.cpp). Dota-style rules stay in their own places (denies, …).
#include <algorithm>
#include <format>

#include "game/content.hpp"
#include "game/world.hpp"
#include "game/loadout/resolve.hpp"
#include "game/skills/summoners.hpp"
#include "game/match/modes.hpp"

#include "game/mechanics/item_actives.hpp"

namespace em {

// [U-656] (the League item passives further down: lol_items_step …)
namespace {
[[nodiscard]] bool item_fx(const Unit& u) { return u.kind == UnitKind::Champion && u.alive && allows(Mech::ItemEffects); }
template <class F> void each_item(const Unit& u, F&& f) {  // (slot, definition) of every carried item
    for (std::size_t s = 0; s < u.items.size(); ++s)
        if (u.items[s] >= 0 && league_inventory_item(u.items[s])) f(s, kItems[std::size_t(u.items[s])]);
}
}  // namespace

// After damage landed on dst (hund = hundredths of HP lost): the source heals by its vamp, the target gets grievous wounds.
void World::lol_after_damage(Unit* src, Unit& dst, std::int32_t hund, bool is_auto, bool physical) {
    if (!guarding_ && hund > 0 && src && src->kind == UnitKind::Champion && dst.kind == UnitKind::Champion &&
        src->team != dst.team && !dst.master && allows(Mech::ItemEffects)) {
        for (auto& guardian : units) {
            if (guardian.team != src->team || guardian.kind != UnitKind::Champion || !guardian.alive ||
                guardian.hp >= guardian.stats.health.total() || guardian.st.has(StatusKind::Break)) continue;
            for (std::size_t k = 0; k < guardian.items.size(); ++k) {
                const auto& link = guardian.item_stack[k];
                if (link.item != guardian.items[k] || link.n != int(src->id) || !item_equipped(guardian,k)) continue;
                const auto& d = kItems[std::size_t(link.item)];
                if (gear::links_ally(d) && d.skill == "Pledge" &&
                    dist2(guardian.ux(), guardian.uy(), src->ux(), src->uy()) <= std::int64_t(d.prange)*d.prange)
                    heal(guardian, int(std::int64_t(hund)*d.pv2/100), &guardian);
            }
        }
    }
    if (hund > 0 && src != &dst) lol_hit_taken(src, dst, hund, is_auto);  // [U-614] grit, a disguise, style, brittle
    if (hund > 0 && src && src != &dst && src->kind == UnitKind::Champion && src->team != dst.team) lol_role_damage(*src, dst, hund);  // [sec-roles] trials, monster vamp
    if (!src || src == &dst || src->kind != UnitKind::Champion || !classic_rules(cfg.ruleset) || hund <= 0) return;
    const Stats& s = src->stats;
    // ([U-614] + the vamp of this damage type: physical, magic (non-physical), true)
    std::int64_t life = s.lifesteal;
    if (const auto* p = src->skill[std::size_t(Slot::P)]; is_auto && p && p->missing_ls_bp &&
        !src->st.has(StatusKind::Break) && allowed().stat(StatKey::Lifesteal)) {
        const int max_hp = std::max(1, s.health.total());
        const int full = p->missing_ls_bp + SkillDef::level_gain(p->missing_ls_growth_bp, src->level);
        life += std::int64_t(full) * (max_hp - std::clamp(src->hp, 0, max_hp)) / max_hp;
    }
    const std::int64_t vamp = s.omnivamp + (is_auto ? life : s.spellvamp) + (dst.kind == UnitKind::Champion ? s.champion_vamp : 0) +
                              (dmg_type_ >= 1 ? s.true_vamp : physical ? s.physical_vamp : s.magic_vamp);
    if (vamp > 0) heal(*src, std::int32_t(std::int64_t(hund) * vamp / 10'000), src);  // (a self-heal [U-484])
    if (src->st.has(StatusKind::Break)) return;  // [U-614] Break: the on-hit effects of items are passives too
    if (s.grievous_on_hit > 0 && !dst.is_structure())
        dst.st.add(StatusKind::Grievous, now_ms + 3'000, std::int16_t(s.grievous_on_hit / 100), src->id);
    // [U-612] regen cut and the shield-breaking debuff, 3 s like grievous wounds (apply_cc: debuff immunity counts)
    if (s.regen_cut_on_hit > 0) apply_cc(s, src->id, dst, StatusKind::RegenCut, 3'000, std::min(100, s.regen_cut_on_hit / 100));
    if (s.shield_break_on_hit > 0) apply_cc(s, src->id, dst, StatusKind::ShieldBreak, 3'000, std::min(100, s.shield_break_on_hit / 100));
}

// [U-612] shield breaking on a hit, before the shields soak it: the attacker's shield_break % (items) + the skill's own
void World::lol_break_shields(Unit* src, Unit& dst) {
    if (!src || src->team == dst.team || !lol_rules(cfg.ruleset) || !allows(Mech::ShieldBreaking)) return;  // ([U-591])
    const std::int32_t pct = std::min(100, src->stats.shield_break / 100 + skill_break_);
    if (pct > 0) lol_credit_cut(*src, 2, dst.st.break_shields(pct));
}

// [U-612] what my healing cut / regen cut / shield breaking took away (hundredths): counted whole HP by whole HP for the
// stats panel (stat_cut) and credited to the items that give that stat
void World::lol_credit_cut(Unit& src, int what, std::int64_t hundredths) {
    if (hundredths <= 0 || src.kind != UnitKind::Champion) return;
    std::int64_t& acc = src.cut_acc[std::size_t(what)];
    acc += hundredths;
    const std::int64_t pts = acc / 100;
    if (pts == 0) return;
    acc -= pts * 100;
    src.stat_cut[std::size_t(what)] += pts;
    credit_items(src, pts, [what](const ItemDef& d) -> std::int64_t {
        return what == 0 ? d.grievous_on_hit + item_more(d, StatKey::GrievousOnHit)
             : what == 1 ? item_more(d, StatKey::RegenCutOnHit)
             : what == 2 ? item_more(d, StatKey::ShieldBreak)
                         : item_more(d, StatKey::ShieldBreakOnHit);
    });
}

// On-hit: every autoattack that lands adds flat damage + % of the target's max HP (same damage type as the auto).
// [U-614] then the League extras of an autoattack: a picked card, charged lightning (every 4th), a double hit (every 3rd)
void World::lol_on_hit(Unit& u, Unit& target, std::int32_t dmg, SubElement sub, bool physical) {
    if (item_fx(u) && !target.is_structure() && !target.ward && !u.st.has(StatusKind::Break))
        each_item(u,[&](std::size_t slot, const ItemDef& d) {
            auto& state = u.item_stack[slot];
            if (d.active != ItemActive::Use || d.skill != "Ultra Hydra" ||
                state.item != u.items[slot] || state.next_ms <= now_ms) return;
            state = {}; // consume before secondary damage
            const auto axis = dir_of(std::int64_t(target.x)-u.x, std::int64_t(target.y)-u.y);
            const auto old = dmg_tag_;
            dmg_tag_ = {DmgFrom::Item,0,u.items[slot]};
            const int amount = int(std::int64_t(u.stats.attack.total())*d.use_dmg_atk/1'000'000);
            for (auto& o : units) {
                if (!o.alive || o.is_structure() || o.ward || !hostile(u,o) || !targetable(o)) continue;
                const auto dx=std::int64_t(o.ux())-target.ux(), dy=std::int64_t(o.uy())-target.uy();
                const auto along=dx*axis.x+dy*axis.y, across=dx*axis.y-dy*axis.x;
                const auto r2=std::int64_t(d.use_radius)*d.use_radius;
                const bool behind = along > 0 && std::abs(across) <= along && dx*dx+dy*dy <= r2;
                if (behind || dist2(u.ux(),u.uy(),o.ux(),o.uy()) <= r2)
                    deal_damage(&u,o,amount,SubElement::Physical,true,false);
            }
            dmg_tag_=old;
        });
    if (!target.alive || u.st.has(StatusKind::Break)) return;  // ([U-614] Break: no on-hit effects)
    lol_item_hit(u, target);  // [sec-roles] [U-687] items on minions / monsters, Shared Bounty, Cinder Rake (lol_jungle.cpp)
    if (!target.alive) return;
    std::int64_t extra = u.stats.on_hit_dmg / 100 + std::int64_t(target.stats.health.total()) / 100 * u.stats.on_hit_max_hp / 10'000;
    if (item_fx(u))  // [U-656] items: slow, % of the target's current health, the armed spellblade
        each_item(u, [&](std::size_t s, const ItemDef& d) {
            extra += std::int64_t(std::max(0, target.hp)) / 100 * d.on_hit_cur_hp / 10'000;
            if (d.on_hit_slow > 0) apply_cc(u.stats, u.id, target, StatusKind::Slow, 2'000, d.on_hit_slow, SubElement::Physical, item_rule(d));  // ([U-739])
            if (d.on_hit_shred > 0 && !target.is_structure()) add_timed_stat(target, StatKey::Defence, -d.on_hit_shred, true, 6'000, 6, u.id, item_rule(d));
            if ((d.blade_dmg || d.blade_atk || d.blade_ap) && u.blade_until > now_ms && u.item_cd_ms[s] <= now_ms) {
                u.item_cd_ms[s] = now_ms + d.blade_cd_ms, u.blade_until = 0;
                const std::int64_t power = league_combat() ? u.stats.ability_power : u.stats.elemental_power.total();
                if (const std::int64_t b = d.blade_dmg / 100 + std::int64_t(u.stats.attack.total()) / 100 * d.blade_atk / 10'000 + power / 100 * d.blade_ap / 10'000; b > 0) {
                    const DmgTag keep = dmg_tag_;
                    dmg_tag_ = {DmgFrom::Item, 0, u.items[s]};
                    deal_damage(&u, target, std::int32_t(b), d.blade_magic ? champions()[std::size_t(u.champ)].sub : SubElement::Physical, !d.blade_magic, false);
                    dmg_tag_ = keep;
                }
                if (d.blade_slow > 0 && target.alive) apply_cc(u.stats, u.id, target, StatusKind::Slow, 1'500, d.blade_slow);
            }
        });
    if (!target.alive) return;
    if (extra > 0) deal_damage(&u, target, std::int32_t(extra), physical ? SubElement::Physical : champions()[std::size_t(u.champ)].sub, physical, true);  // (lifesteal counts, like LoL)
    if (u.card && u.cycle_def && allows(Mech::Cards)) lol_play_card(u, target);
    // [U-694] the on-attack effects: with Mech::OnAttack they fired when this autoattack left (lol_on_attack: a miss too) and this hit only
    // does what its counting armed (charged / double / phantom hits); elsewhere they come with the hits that land, as before
    std::uint8_t arm = auto_armed_;
    auto_armed_ = 0;  // (once: the hits below do not arm again)
    if (!allows(Mech::OnAttack) && !double_hit_ && !(arm & kArmBolt)) arm |= lol_on_attack(u, target, dmg, false, nullptr);  // (elsewhere: with the hit)
    lol_armed_hit(u, target, dmg, sub, physical, arm);
}

// [U-694] what an autoattack's counting armed, on its hit: lightning jumps on (a charged autoattack), it hits once more (with its
// on-hits: a double hit), its on-hit effects once more (a phantom hit)
void World::lol_armed_hit(Unit& u, Unit& target, std::int32_t dmg, SubElement sub, bool physical, std::uint8_t arm) {
    if ((arm & kArmChain) && u.stats.chain_dmg > 0 && target.alive) {
        const DmgTag keep = dmg_tag_;
        dmg_tag_ = {DmgFrom::Chain};
        deal_damage(&u, target, u.stats.chain_dmg / 100, SubElement::Lightning, false, false);
        chain_hits(u, target, u.stats.chain_dmg / 100, 4, 500, 100, SubElement::Lightning, false);
        dmg_tag_ = keep;
    }
    if ((arm & kArmDouble) && u.stats.double_hit > 0 && !double_hit_ && target.alive) {  // every 3rd autoattack hits once more (with its on-hits)
        double_hit_ = true;
        if (const std::int32_t again = std::int32_t(std::int64_t(dmg) * u.stats.double_hit / 10'000); again > 0) {
            deal_damage(&u, target, again, sub, physical, true);
            lol_on_hit(u, target, again, sub, physical);
        }
        double_hit_ = false;
    }
    if ((arm & kArmPhantom) && !double_hit_ && target.alive) {  // a phantom hit: the on-hit effects once more (not the autoattack's damage)
        double_hit_ = true;
        lol_on_hit(u, target, dmg, sub, physical);
        double_hit_ = false;
    }
}

// [U-694] League section (Mech::OnAttack): an autoattack leaves now (melee: its windup ended; ranged: the shot is launched) — or a skill
// that applies on-attack effects hit (skill: pct % of their strength). Its on-attack effects fire whether it lands or not: stacks that
// come per attack, the counting of every-n-th effects (what they arm goes with this attack's hit: kArm…), the bolts of a Runaan's-like
// item, a Pix-like companion's bolts (a passive with proc 7). Returns the kArm… bits for this attack's hit.
std::uint8_t World::lol_on_attack(Unit& u, Unit& target, std::int32_t dmg, bool crit, const SkillDef* skill) {
    if (u.kind != UnitKind::Champion || !u.alive || u.st.has(StatusKind::Break)) return 0;
    const int pct = skill ? std::clamp<int>(skill->on_attack_pct, 0, 100) : 100;
    std::uint8_t arm = 0;
    item_stack_event(u, 5);  // stacks per autoattack (Guinsoo's-like)
    if (u.stats.chain_dmg > 0 && ++u.chain_n >= 4) u.chain_n = 0, arm |= kArmChain;
    if (u.stats.double_hit > 0 && ++u.double_n >= 3) u.double_n = 0, arm |= kArmDouble;  // (Kraken's-like counting)
    const bool ranged = u.stats.range == Range::Ranged;
    if (item_fx(u))
        each_item(u, [&](std::size_t sl, const ItemDef& d) {
            if (d.phantom_every > 0 && d.stack_on == 5 && u.item_stack[sl].item == u.items[sl] && u.item_stack[sl].n >= d.stack_max &&
                ++u.phantom_n >= d.phantom_every)
                u.phantom_n = 0, arm |= kArmPhantom;
            if (d.bolts == 0 || !ranged || skill) return;  // the bolts: ranged autoattacks only
            std::array<Unit*, 4> pick{};
            std::array<std::int64_t, 4> best{};
            const std::int64_t r = d.bolt_range > 0 ? d.bolt_range : 600;
            const int n = std::min<int>(d.bolts, 4);
            for (Unit& o : units) {  // the closest enemies to me (not the target, no buildings / wards), within reach and seen
                if (&o == &target || !o.alive || o.team == u.team || o.is_structure() || o.ward || !targetable(o) || !visible_to(u.team, o)) continue;
                const std::int64_t g = edge_gap(u, o);
                if (g > r) continue;
                for (int k = 0; k < n; ++k)
                    if (!pick[std::size_t(k)] || g < best[std::size_t(k)]) {
                        for (int j = n - 1; j > k; --j) pick[std::size_t(j)] = pick[std::size_t(j - 1)], best[std::size_t(j)] = best[std::size_t(j - 1)];
                        pick[std::size_t(k)] = &o, best[std::size_t(k)] = g;
                        break;
                    }
            }
            for (int k = 0; k < n; ++k)
                if (Unit* o = pick[std::size_t(k)]) {  // an autoattack hit of its own (on-hit effects), but not an attack (no on-attack)
                    const std::uint8_t keep_arm = next_auto_arm_;  // (the main hit's marks and crowd control stay its own)
                    const AutoCc keep_cc = next_auto_cc_;
                    next_auto_arm_ = kArmBolt, next_auto_cc_ = {};
                    release_auto(u, *o, std::int32_t(std::int64_t(dmg) * d.bolt_pct / 100), auto_sub(u), crit);
                    next_auto_arm_ = keep_arm, next_auto_cc_ = keep_cc;
                }
        });
    // a passive that fires on-attack (proc 7): a companion's bolts (Pix-like), or its usual proc effect
    // Companion assistance follows the recipient's attacks while attached
    // to an ally. Enemy attachments provide an origin for the owner's shots.
    if (target.alive && u.kind == UnitKind::Champion && !target.is_structure() && !target.ward)
        for (auto& source : units) {
            if (source.team != u.team || source.kind != UnitKind::Champion || !source.alive || source.st.has(StatusKind::Break)) continue;
            const auto* passive = source.skill[0];
            if (!passive || !passive->companion_shot || !passive->attack_bolts || now_ms < source.proc_ready_ms) continue;
            const auto* host = source.companion_until > now_ms ? find(source.companion_host) : nullptr;
            if (!host || !host->alive) host = &source;
            if ((host->team == source.team ? host : &source) != &u) continue;
            source.proc_ready_ms = now_ms + passive->proc_cd_ms;
            const auto power = std::int64_t(std::max(0, source.stats.ability_power));
            const auto amount = passive->proc_dmg + passive->proc_dmg_growth*std::clamp(source.level-1,0,17)/17 + power*passive->ap/10'000;
            const auto axis = dir_of(std::int64_t(target.x)-host->x, std::int64_t(target.y)-host->y);
            for (int k = 0; k < passive->attack_bolts; ++k) {
                Effect bolt{};
                bolt.def = passive;
                bolt.sub = skill_sub(source, *passive);
                bolt.kind = FxKind::Bolt;
                bolt.x = host->x;
                bolt.y = host->y;
                bolt.dir = axis;
                bolt.radius = std::max(1, passive->width/2);
                bolt.team = source.team;
                bolt.owner = source.id;
                bolt.damage = std::int32_t(amount * pct / 100);
                bolt.src = source.stats;
                bolt.physical = false;
                const int step = (1500 + 150*k)*kSub/cfg.tick_hz;
                bolt.vx = std::int32_t(std::int64_t(axis.x)*step/kOne);
                bolt.vy = std::int32_t(std::int64_t(axis.y)*step/kOne);
                bolt.travel_left = std::int32_t(isqrt(dist2(target.x,target.y,host->x,host->y))) + 100*kSub;
                bolt.end_ms = now_ms + 3000;
                spawn_fx(bolt);
            }
        }
    if (const SkillDef* p = u.skill[std::size_t(Slot::P)]; p && !p->companion_shot && p->proc == 7 && target.alive && now_ms >= u.proc_ready_ms) {
        if (p->attack_bolts > 0) {
            u.proc_ready_ms = now_ms + p->proc_cd_ms;
            const std::int64_t power = std::int64_t(u.stats.ability_power) + u.stats.elemental_power.bonus;
            const std::int32_t each = std::int32_t((p->proc_dmg + power * p->ap / 10'000) * pct / 100);
            for (int k = 0; k < p->attack_bolts && each > 0; ++k) {
                Effect e;
                e.kind = FxKind::Auto, e.only_damage = true;
                e.team = u.team, e.owner = u.id, e.target = target.id;
                e.sub = p->sub != SubElement::Physical ? p->sub : SubElement::Air;
                e.flow = flow_of(e.sub);
                // three bolts side by side, a little apart (they leave from the companion beside me)
                const Dir side = dir_of(-(std::int64_t(target.y) - u.y), std::int64_t(target.x) - u.x);
                e.x = u.x + std::int32_t(side.x * (k - 1) * 24 / kOne) * kSub, e.y = u.y + std::int32_t(side.y * (k - 1) * 24 / kOne) * kSub;
                e.damage = each;
                e.physical = false;
                e.src = u.stats;
                e.radius = 10;
                e.end_ms = now_ms + 3'000;
                e.length = 1'500 + 150 * k;  // (speed units / s: they arrive one after another)
                spawn_fx(e);
            }
        } else {
            passive_proc(u, &target, 7);
        }
    }
    return arm;
}

// [U-605] Charm (League section only; apply_cc refuses it under other rules): walks to the one who charmed it, cannot
// act. The other "driven" kinds (fear, panic, taunt) are core: World::driven_step (movement.cpp) calls this.
void World::lol_charm_step(Unit& u, std::int32_t speed) {
    if (const Unit* src = find(u.st.source_of(StatusKind::Charm)); src && src->alive) move_towards(u, src->x, src->y, speed);
}

// Sleep (like Lillia, Zoe): first drowsy, then asleep; a hit wakes it. World::apply_hit does the waking.
void World::lol_step_sleep(Unit& u) {
    if (!u.sleep_at || u.sleep_at > now_ms) return;
    u.sleep_at = 0;
    u.st.remove(StatusKind::Drowsy);
    if (const Unit* s = find(u.sleep_src)) apply_cc(s->stats, u.sleep_src, u, StatusKind::Sleep, u.sleep_ms, u.sleep_val);
}

}  // namespace em

namespace em {

// [U-481] Healing received — EVERY source (skills, passives, lifesteal / spellvamp / omnivamp, items, HP regeneration,
// the fountain): × (1 + healing received %) (Stats::heal_amp: items, a Transform form like World Ender, Dota heal
// amplification), then the cut: [U-612] grievous wounds cut healing, the regen cut cuts regeneration (`regen`) — apart.
// What a cut took away is counted for whoever put it on (lol_credit_cut).
std::int64_t World::lol_healing(const Unit& u, std::int64_t hundredths, bool regen) {
    if (hundredths <= 0) return hundredths;
    if (u.stats.heal_amp) hundredths = hundredths * std::max(0, 10'000 + u.stats.heal_amp) / 10'000;
    if (classic_rules(cfg.ruleset))
        for (int i = 0; i < u.st.size(); ++i)
            if (u.st[i].kind == (regen ? StatusKind::RegenCut : StatusKind::Grievous)) {
                const std::int64_t cut = hundredths * std::clamp<int>(u.st[i].value, 0, 100) / 100;
                hundredths -= cut;
                if (Unit* s = find(u.st[i].source); s && s != &u) lol_credit_cut(*s, regen ? 1 : 0, cut);
            }
    return hundredths;
}

// ---------------------------------------------------------------- [U-482] LoL-MODIFIED (this game's own LoL-style rules)
// Skill power = ability power that only NON-mages use; magic power = ability power that only MAGES use. Items can give
// one of them so they help only one kind of champion. They join ability_power (what `ap` skill ratios scale with).
void World::lol_modified_power(Stats& s, const ChampionDef& c) { s.ability_power += c.mage ? s.magic_power : s.skill_power; }

// [U-484] the GIVER's side of heals / shields / buffs:
//   heal   × (1 + heal & shield power + buff power [+ self-healing when I heal myself])
//   shield × (1 + heal & shield power + buff power)
//   any other buff I give (hastes, form bonuses, item active buffs, my jungle buff's effects) × (1 + buff power)
std::int64_t World::lol_given_heal(const Unit* from, const Unit& to, std::int64_t hundredths) const {
    if (hundredths > 0) hundredths = hundredths * (10000 + resolve_path::revitalize(from, to)) / 10000;
    if (!from || hundredths <= 0) return hundredths;
    const std::int64_t pct = from->stats.heal_shield_power + from->stats.buff_power + (from == &to ? from->stats.self_heal : 0);
    return hundredths * std::max<std::int64_t>(0, 10'000 + pct) / 10'000;
}
std::int32_t World::lol_given_shield(const Unit* from, std::int32_t hundredths, const Unit* to) const {
    if (from && hundredths > 0)
        hundredths = std::int32_t(std::int64_t(hundredths) * (10000 + resolve_path::revitalize(from, to ? *to : *from)) / 10000);
    hundredths = mode_shield(hundredths);  // [U-691] [sec-modes] the mode aura's shields %
    if (!from || hundredths <= 0) return hundredths;
    return std::int32_t(std::int64_t(hundredths) * std::max(0, 10'000 + from->stats.heal_shield_power + from->stats.buff_power) / 10'000);
}
std::int32_t World::lol_buff(const Unit* from, std::int32_t value) const {
    if (!from || !from->stats.buff_power) return value;
    return std::int32_t(std::int64_t(value) * std::max(0, 10'000 + from->stats.buff_power) / 10'000);
}

constexpr std::int64_t kLolBlockCapPct = 20;  // [U-764] (Warden's Mail, V13.8: 20 % of the hit)
// [U-764] League's rules for damage modifiers (Mech::LolDamageModifiers; League wiki "Damage modifier", read 2026-12-04): damage-dealt
// modifiers ADD UP (since V26.09) and change the raw value before it is applied; damage-received modifiers multiply with each other and
// with armour / magic resistance; flat damage reduction does not work against true damage, and a post-mitigation one (Warden's Mail:
// "reduced by 15, with a maximum of 20% reduction each") takes at most kLolBlockCapPct % of the hit.
// The damage-dealt modifier of src's hits (100 = 1 %), on the raw damage: damage_dealt (an Exhaust-like weakness, [U-614]) and, with
// League's rules, its post_mitigation_pct (World::post_mitigation leaves it out then)
std::int32_t World::lol_damage_dealt(const Unit& src) const {
    std::int32_t pct = allows(StatKey::DamageDealt) ? src.stats.damage_dealt : 0;
    if (allows(Mech::LolDamageModifiers)) pct += src.stats.post_mit_dealt;
    return pct;
}
// what a flat post-mitigation block (hundredths) takes of a hit (hundredths): all of it in the core rules, at most kLolBlockCapPct % of
// the hit with League's
std::int64_t World::lol_post_block(std::int64_t hund, std::int64_t block) const {
    return allows(Mech::LolDamageModifiers) ? std::min(block, hund * kLolBlockCapPct / 100) : block;
}

// Silence: no abilities at all (bending or not); autoattacks still work.
bool World::lol_silenced(const Unit& u) const {
    if (u.st.has(StatusKind::Silence)) return true;
    if (u.kind != UnitKind::Champion || !targetable(u) || u.spirit_body) return false;
    // Ground effects are tested at spell input and release. A cleanse removes
    // timed statuses. It cannot remove a field or change its damage cadence.
    for (const Effect& e : fx) {
        if (e.kind != FxKind::Field || !e.def || !e.def->field_silence || e.def->cc != StatusKind::Silence ||
            e.dead || e.ally || e.team == u.team || now_ms < e.arm_ms || now_ms >= e.end_ms) continue;
        if (e.def->hits && !(e.def->hits & cat_bit(u.category()))) continue;
        if (blocks_effect(u, Block::Cc, true, StatusKind::Silence) || smite_cc_immune(u, StatusKind::Silence)) return false;
        if (const Mech m = status_mech(StatusKind::Silence); m != Mech::Count && !allows(m)) return false;
        const auto shape = hitbox(u);
        const bool overlap = geo_is_poly(Geo(e.geo)) ? touches(script_poly(script_of(e)), shape) : touches(shape_of(e), shape);
        if (!overlap || !area_hits(e, u)) continue;
        if (Geo(e.geo) == Geo::Ring && e.inner > 0) {
            const std::int64_t gap = std::int64_t(e.inner) - reach_of(u);
            if (gap > 0 && dist2(u.ux(), u.uy(), e.ux(), e.uy()) < gap * gap) continue;
        }
        if (!zone_protects(find(e.owner), u)) return true;
    }
    return false;
}

// ======================================================================== [U-589 … U-614] League section worker
// Every block works only where its League mechanic (Mech::…) is allowed: EM_RULESET 0 (the base game) has none of them.
namespace {
std::int64_t hp_pct100(const Unit& u) { return std::int64_t(std::max(0, u.hp)) * 10'000 / std::max<std::int64_t>(1, u.stats.health.total()); }
constexpr std::int32_t kBrittle = 1 << 16;  // a Mark value with this bit = brittle (low bits: the % of max HP)
}  // namespace

// [U-614] what any hit on dst does here: grit is stored, a disguise ends on a champion's hit, the hitter's style grows, brittle breaks
void World::lol_hit_taken(Unit* src, Unit& dst, std::int32_t hund, bool is_auto) {
    if (const SkillDef* p = dst.skill[std::size_t(Slot::P)]; p && p->grit_pct > 0 && dst.kind == UnitKind::Champion && allows(Mech::Grit))
        dst.grit = std::min(dst.grit + hund * p->grit_pct / 100, dst.stats.health.total() / 4);  // (gone 4 s after the last hit: lol_step)
    if (!src || src->team == dst.team) return;
    lol_item_hit_taken(*src, dst, hund, is_auto);  // [U-656]
    // A defensive stance retaliates on basic attacks only, while its self
    // defence buff is active. The response itself cannot trigger retaliation.
    if (is_auto && src->alive && !src->is_structure() && dst.kind == UnitKind::Champion) {
        for (std::size_t slot=1;slot<dst.skill.size();++slot) {
            const auto* d = dst.skill[slot];
            if (!d || d->kind!=SkillKind::Shield || !d->proc_dmg || !d->defences_to_ad_pct || !dst.ab[slot].rank) continue;
            const auto& buff = d->stat_changes[0];
            const int value = buff.value + (dst.ab[slot].rank-1)*d->self_stat1_rank;
            if (buff.key!=StatKey::Defence || buff.how!=1 ||
                std::ranges::none_of(dst.tstats,[&](const Unit::TimedStat& t) {
                    return t.source==dst.id && t.key==buff.key && t.value==value && t.pct==buff.pct && t.until>now_ms;
                })) continue;
            const auto def = std::int64_t(dst.stats.defence.total()) + dst.stats.elemental_defence.total();
            const auto previous = dmg_tag_;
            dmg_tag_ = {DmgFrom::Skill,std::uint8_t(slot)};
            deal_damage(&dst,*src,d->proc_dmg + int(std::max<std::int64_t>(0,def)*d->defences_to_ad_pct/10000),
                        d->sub,!d->arcane,false);
            dmg_tag_ = previous;
            break;
        }
    }
    const auto* passive = dst.kind == UnitKind::Champion ? dst.skill[0] : nullptr;
    const bool disguise = passive && passive->disguise_ms && allows(Mech::Disguise);
    if (src->kind == UnitKind::Champion || (disguise && src->kind == UnitKind::Turret)) {
        if (dst.look_champ >= 0 && !dst.look_all)
            dst.look_champ = -1, dst.look_until = 0;
        else if (disguise && !dst.no_cooldowns)
            dst.ab[0].cd_end_ms = std::max(dst.ab[0].cd_end_ms, now_ms + passive->proc_cd_ms);
    }
    if (const SkillDef* p = src->kind == UnitKind::Champion ? src->skill[std::size_t(Slot::P)] : nullptr; p && p->style_max > 0 && allows(Mech::Style)) {
        const std::uint8_t key = is_auto ? 9 : dmg_tag_.from == DmgFrom::Skill ? dmg_tag_.slot : 255;
        if (key != 255) {
            if (now_ms - src->style_at > std::max(500, p->style_ms)) src->style = 0, src->style_key = 255;
            if (key != src->style_key) src->style = std::uint8_t(std::min<int>(src->style + 1, p->style_max));
            src->style_key = key, src->style_at = now_ms;
        }
    }
    for (int i = 0; i < dst.st.size(); ++i)  // brittle: my next hit breaks it for + % of its max HP
        if (const Status& m = dst.st[i]; m.kind == StatusKind::Mark && m.source == src->id && (m.value & kBrittle) && allows(Mech::Brittle)) {
            const std::int32_t pct = m.value & 0xffff, val = m.value;
            dst.st.consume(StatusKind::Mark, src->id, val);
            const std::int64_t pts = std::int64_t(dst.stats.health.total()) / 100 * pct / 100;
            const DmgTag keep = dmg_tag_;
            dmg_tag_ = {DmgFrom::Passive};
            deal_damage(src, dst, std::int32_t(std::min<std::int64_t>(pts, 1'000'000)), SubElement::Ice, false, false);
            dmg_tag_ = keep;
            wall_flash(dst, SubElement::Ice);
            break;
        }
}

// [U-614] a unit becomes brittle for me (my crowd control holds it)
void World::lol_brittle(const Unit& src, Unit& o, std::int32_t pct, std::int32_t ms) {
    if (pct <= 0 || !o.alive || o.team == src.team || !allows(Mech::Brittle)) return;
    o.st.add(StatusKind::Mark, now_ms + std::max(0, ms) + 2'000, kBrittle | std::clamp(pct, 1, 0xffff), src.id);
}

// [U-594] execution: an enemy champion under the threshold falls at once (what keeps it alive still does: invulnerable, undying,
// stasis, a bailout)
void World::lol_execute(Unit* by, Unit& o) {
    if (!o.alive || blocks_effect(o, Block::Death) || o.bailout_until > now_ms) return;  // ([U-695] D10)
    if (by) o.last_hitter = by->id;
    add_feed(std::format("{} was executed", o.name));
    o.hp = 0;
    on_kill(by, o);
}

// A skill hit landed on o (effects.cpp, after its damage, before its crowd control)
void World::lol_skill_hit(Effect& e, Unit* owner, Unit& o, bool sweet, std::int32_t hp_before) {
    if (!e.def || !owner || e.auto_shot) return;
    const SkillDef& d = *e.def;
    const bool foe = o.team != owner->team;
    if (d.drain_pct > 0 && foe && hp_before > o.hp && allows(Mech::Drain))  // I heal a part of what it lost
        heal(*owner, std::int32_t(std::int64_t(hp_before - std::max(0, o.hp)) * d.drain_pct / 100), owner);
    if (!o.alive || !foe) return;
    lol_role_skill_hit(*owner, o, e.id);  // [sec-roles] [U-687] Shared Bounty, Citadel Cracker, Cinder Rake (lol_jungle.cpp)
    if (!o.alive) return;
    lol_item_skill_hit(*owner, o);  // [U-656]
    if (d.applies_on_attack && allows(Mech::OnAttack) && owner->kind == UnitKind::Champion) {  // [U-694] it sets off my on-attack effects
        const std::int32_t atk = std::int32_t(std::int64_t(owner->stats.attack.total()) / 100 * d.on_attack_pct / 100);
        lol_armed_hit(*owner, o, atk, SubElement::Physical, true, lol_on_attack(*owner, o, atk, false, &d));
        if (!o.alive) return;
    }
    if (owner->stats.on_hit_skills > 0 && owner->kind == UnitKind::Champion) {  // an item lets my on-hit effects work on skills
        const std::int64_t extra = (owner->stats.on_hit_dmg / 100 + std::int64_t(o.stats.health.total()) / 100 * owner->stats.on_hit_max_hp / 10'000) *
                                   owner->stats.on_hit_skills / 10'000;
        if (extra > 0) deal_damage(owner, o, std::int32_t(extra), e.sub, e.physical, false);
        if (!o.alive) return;
    }
    if (d.execute_pct > 0 && o.kind == UnitKind::Champion && (!d.execute_sweet || sweet) && allows(Mech::Execution) && hp_pct100(o) < d.execute_pct * 100)
        return lol_execute(owner, o);
    if (d.brittle_pct > 0 && e.cc != StatusKind::Count) lol_brittle(*owner, o, d.brittle_pct, e.cc_ms);
    // ([U-614] taking an enemy's ultimate is skill stealing, steal 4: dota.cpp)
}

// ---------------------------------------------------------------- borrowed skills (stolen ultimates, forms, picked-up skills)
// A learned passive with steal_to 9 collects the exact enemy active
// on its own key. Ordinary active grant_ms drops still use a random free key.
static bool collects_actives(const SkillDef* d) {
    return d && d->kind == SkillKind::Passive && d->steal_to == 9 &&
           d->grant_ms > 0 && d->drop_ms > 0 && d->drop_pick == 1;
}

// (it is put on the key at the next tick: a cast puts its own skill back on its key when it ends)
void World::lol_borrow(Unit& u, std::size_t sl, const SkillDef* d, std::int64_t until, bool once) {
    if (sl >= u.lent.size() || !d) return;
    auto& loan = u.lent[sl];
    loan.item = -1;
    loan.next = d;
    loan.next_until = until;
    loan.next_once = once;
}

void World::lol_lend_now(Unit& u, std::size_t sl) {
    Unit::Lent& l = u.lent[sl];
    if (!l.on) l.keep = u.skill[sl], l.keep_rank = u.ab[sl].rank, l.keep_cd = u.ab[sl].cd_end_ms, l.on = true;
    u.skill[sl] = l.next, l.until = l.next_until, l.once = l.next_once, l.next = nullptr;
    u.ab[sl].mc = {}, u.ab[sl].cd_end_ms = now_ms, u.ab[sl].rank = std::max<std::uint8_t>(1, u.ab[sl].rank);  // ready at once
}

void World::lol_give_back(Unit& u, std::size_t sl) {
    if (sl >= u.skill.size() || !u.lent[sl].on) return;
    const Unit::Lent l = u.lent[sl];
    if (collects_actives(l.keep)) u.ab[sl].charges_used = 0, u.ab[sl].charge_next_ms = 0;
    u.skill[sl] = l.keep, u.ab[sl].rank = l.keep_rank, u.ab[sl].mc = {};
    u.ab[sl].cd_end_ms = collects_actives(l.keep) ? l.keep_cd : std::max(u.ab[sl].cd_end_ms, l.keep_cd);
    u.lent[sl] = {};
}

// A dropped effect does not home. Its target carries a stable summoner
// number (1..255) or an item table index offset by 256. Never copy a bag slot.
void World::lol_drop_active(const Unit& source, std::uint32_t payload) {
    if (!league_combat() || source.master || source.kind != UnitKind::Champion ||
        !allows(Mech::GroundDrops) || !allows(Mech::BorrowedSkills)) return;
    for (const Unit& collector : units) {
        if (!collector.alive || collector.master || collector.kind != UnitKind::Champion || collector.team == source.team) continue;
        for (std::size_t k = std::size_t(Slot::Q); k <= std::size_t(Slot::R); ++k) {
            const auto* rule = collector.lent[k].on ? collector.lent[k].keep : collector.skill[k];
            if (!collects_actives(rule) || !collector.ab[k].rank) continue;
            drop_thing(*rule, collector.team, collector.id, source.x, source.y, source.face, rule->sub, collector.stats);
            fx_pending_.back().target = payload;
        }
    }
}

void World::lol_finished(Unit& u, std::size_t slot, const SkillDef& cast) {
    if (slot < u.lent.size() && league_combat() && u.kind == UnitKind::Champion &&
        !u.master && !u.cast.combo && allows(Mech::BorrowedSkills)) {
        auto& loan = u.lent[slot];
        const bool copy = loan.on && loan.once && collects_actives(loan.keep);
        const bool original = cast.summoner && allows(Mech::SummonerSpells) && !loan.on &&
                              (slot == std::size_t(Slot::F) || slot == std::size_t(Slot::G));
        if (original || copy) {
            if (cast.summoner == std::uint8_t(Summoner::IceSeeker) && !allows(Mech::Snowball)) return;
            // Refunded casts do not drop anything or consume the held spell.
            const auto& a = u.ab[slot];
            if (a.cd_end_ms <= now_ms) return;
            if (cast.casts > 1 && u.cast_stage > 0) {
                if (copy && !a.mc.casts_used) loan.until = now_ms;
                return;
            }
            if (original) lol_drop_active(u, cast.summoner);
            for (std::size_t k = std::size_t(Slot::Q); k <= std::size_t(Slot::R); ++k) {
                const auto* rule = u.lent[k].on ? u.lent[k].keep : u.skill[k];
                if (!collects_actives(rule) || !u.ab[k].rank || u.st.has(StatusKind::Break)) continue;
                const int rank = u.ab[k].rank - 1;
                const int duration = rule->dur_ms + rank * rule->dur_ms_rank;
                if (duration > 0) u.st.add(StatusKind::Haste, now_ms + duration,
                    lol_buff(&u, rule->cc_val + rank * rule->cc_val_rank), u.id);
                if (u.champ < 0 || !rule->volley_rounds) continue;
                const auto& parts = champions()[std::size_t(u.champ)].parts;
                for (std::size_t i = 0; i < parts.size(); ++i) {
                    const auto& part = parts[i];
                    if (part.part_key != k + 1 || !part.part_targets) continue;
                    for (int n = 0; n < rule->volley_rounds; ++n)
                        part_casts_.push_back({.owner = u.id, .part = std::uint8_t(i), .slot = std::uint8_t(k),
                                              .at_ms = now_ms + part.part_at_ms + n * rule->tick_ms,
                                              .x = u.ux(), .y = u.uy()});
                }
            }
            // One use includes the follow-up of a multi-stage summoner,
            // never a new first cast or the spare stock of a charged spell.
            if (copy && a.mc.casts_used) {
                loan.until = a.mc.window_end_ms;
                return;
            }
        }
    }
    if (slot < u.skill.size() && u.lent[slot].on && u.lent[slot].once && u.skill[slot] == &cast) u.lent[slot].until = now_ms;  // given back at the next tick (lol_step)
}

// ---------------------------------------------------------------- casts
bool World::lol_cast(Unit& u, const SkillDef& d, Slot slot, std::int32_t px, std::int32_t py, std::uint32_t target, std::int32_t range, std::int32_t dur_ms,
                     std::int32_t dmg) {
    const auto fail = [&](const char* why) {
        refuse(u, std::format("{}: {}", d.name, why));
        u.ab[std::size_t(slot)].cd_end_ms = now_ms + 1'000;
        return false;
    };
    // the unit nearest the point (the clicked one first) within range of me
    const auto nearest = [&](auto&& ok) -> Unit* {
        if (Unit* t = find(target); t && ok(*t)) return t;
        Unit* best = nullptr;
        std::int64_t bd = -1;
        for (Unit& o : units)
            if (ok(o) && dist2(o.ux(), o.uy(), u.ux(), u.uy()) <= std::int64_t(range + 150) * (range + 150))
                if (const std::int64_t dd = dist2(o.ux(), o.uy(), px, py); bd < 0 || dd < bd) bd = dd, best = &o;
        return best;
    };
    if (d.devour && allows(Mech::Devour)) {  // [U-594] someone goes inside me
        Unit* o = nearest([&](const Unit& o) {
            const bool ally = o.team == u.team;
            return o.alive && o.id != u.id && targetable(o) && o.vanish_until <= now_ms && ((ally && (d.devour & 2) && o.kind == UnitKind::Champion) ||
                   (!ally && (d.devour & 1) && visible_to(u.team, o) && (o.kind == UnitKind::Champion || (o.kind == UnitKind::Minion && !o.master))));
        });
        if (!o) return fail("nobody to devour there");
        if (o->team != u.team && dmg > 0) {
            dmg_tag_ = {DmgFrom::Skill, std::uint8_t(slot)};
            deal_damage(&u, *o, dmg, d.sub, d.sub == SubElement::Physical && !(league_combat() && d.arcane), false);
            dmg_tag_ = {};
        }
        if (o->alive) lol_devour(u, *o, d, std::int32_t(std::int64_t(d.devour_ms > 0 ? d.devour_ms : 3'000)));
    }
    if (d.borrow == 2 && allows(Mech::BorrowedSkills)) {  // [U-614] the form of a fallen enemy champion
        Unit* body = nearest([&](const Unit& o) {
            return !o.alive && o.kind == UnitKind::Champion && o.team != u.team && o.champ >= 0 && now_ms - o.killed_ms <= 10'000;
        });
        if (!body) return fail("no fallen enemy champion close by");
        const std::int64_t until = now_ms + (d.borrow_ms > 0 ? d.borrow_ms : 10'000);
        for (const Slot k : {Slot::Q, Slot::W, Slot::E})
            if (const SkillDef* s = body->skill[std::size_t(k)]; s && s->kind != SkillKind::None) lol_borrow(u, std::size_t(k), s, until, false);
        u.look_champ = body->champ, u.look_all = true, u.look_until = until;
        u.x = body->x, u.y = body->y;  // into the body
        place_on_walkable(u);
        u.order = {}, u.path.clear();
        body->killed_ms = -100'000;  // (taken once)
        add_feed(std::format("{} takes the form of {}", u.name, body->name));
    }
    if (d.disguise_ms > 0 && allows(Mech::Disguise))  // [U-614] enemies see me as an ally champion
        if (const Unit* a = nearest([&](const Unit& o) { return o.alive && o.id != u.id && o.team == u.team && o.kind == UnitKind::Champion && o.champ >= 0; }))
            u.look_champ = a->champ, u.look_all = false, u.look_until = now_ms + d.disguise_ms;
    if (d.reveal_all_ms > 0 && allows(Mech::Teleports) && u.team != Team::Neutral)  // [U-614] every enemy champion is seen
        for (Unit& o : units)
            if (o.alive && o.kind == UnitKind::Champion && o.team != u.team) o.shown_until[team_slot(u.team)] = now_ms + d.reveal_all_ms;
    if (d.cycle_ms > 0 && allows(Mech::Cards)) u.cycle_def = &d, u.cycle_from = now_ms, u.card = 0;  // [U-614] the cards start turning
    if (d.forge && allows(Mech::Forging))  // [U-614] one item of mine and of every ally around becomes its masterwork
        for (Unit& o : units)
            if (o.alive && o.kind == UnitKind::Champion && o.team == u.team &&
                (o.id == u.id || dist2(o.ux(), o.uy(), u.ux(), u.uy()) <= std::int64_t(std::max(d.radius, 600)) * std::max(d.radius, 600)))
                for (std::size_t sl = 0; sl < o.items.size(); ++sl)
                    if (const int up = o.items[sl] >= 0 ? item_index(kItems[std::size_t(o.items[sl])].upgrade) : -1; up >= 0) {
                        if (!league_inventory_item(kItems[std::size_t(up)])) continue;
                        put_in_bag(o, int(sl), std::int16_t(up), kItems[std::size_t(up)].charges);  // ([U-657] its charges / state too)
                        recompute_stats(o);
                        add_feed(std::format("{} forged {}", u.name, kItems[std::size_t(up)].name));
                        break;
                    }
    if (d.portal && allows(Mech::Portals)) {  // [U-614] the start where I stand, the end at the point (drawn as two fields)
        Effect p;
        p.kind = FxKind::Field, p.team = u.team, p.owner = u.id, p.def = &d, p.sub = skill_sub(u, d), p.flow = flow_of(p.sub);
        p.radius = std::max(60, d.radius), p.end_ms = now_ms + std::max(dur_ms, 1'000), p.next_tick_ms = std::numeric_limits<std::int64_t>::max() / 2;
        p.x = u.x, p.y = u.y, p.gx = px, p.gy = py;
        spawn_fx(p);
        p.x = px * kSub, p.y = py * kSub, p.gx = p.gy = -1;
        spawn_fx(p);
    }
    if (d.untargetable_ms > 0 && allows(Mech::Shroud)) u.untargetable_until = std::max(u.untargetable_until, now_ms + d.untargetable_ms);  // [U-614]
    if (d.heal_taken_pct > 0 && allows(Mech::Drain)) {  // [U-614] a rewind: back some of what I took lately
        std::int64_t took = 0;
        for (const TakenHit& h : u.taken)
            if (now_ms - h.ms <= (d.path_ms > 0 ? d.path_ms : 4'000)) took += h.amount;
        if (took > 0) heal(u, std::int32_t(std::min<std::int64_t>(took * 100 * d.heal_taken_pct / 100, 100'000'000)), &u);
    }
    if (d.grit_use > 0 && u.grit > 0 && allows(Mech::Grit)) {  // [U-614] grit becomes a shield
        u.st.add(StatusKind::Shield, now_ms + 2'000, lol_given_shield(&u, u.grit * d.grit_use / 100), u.id);
        u.grit = 0;
    }
    return true;
}

// [U-614] after the skill acted: a team teleport brings my allies from where I was
void World::lol_after_cast(Unit& u, const SkillDef& d, std::int32_t from_x, std::int32_t from_y) {
    lol_item_cast(u);  // [U-656]
    if (d.team_radius <= 0 || !allows(Mech::Teleports)) return;
    int n = 0;
    for (Unit& o : units)
        if (o.alive && o.id != u.id && o.team == u.team && o.kind == UnitKind::Champion && !o.riding &&
            dist2(o.ux(), o.uy(), from_x, from_y) <= std::int64_t(d.team_radius) * d.team_radius) {
            const Dir at = kDirs[std::size_t(++n * 13) & 63];
            teleport_now(o, u.ux() + at.x * 90 / kOne, u.uy() + at.y * 90 / kOne);  // ([sec-dota] D1: the one teleport)
        }
}

// [U-594] o goes inside the eater: an ally rides safe, an enemy is swallowed (both cannot act); the vanish code carries them
void World::lol_devour(Unit& eater, Unit& o, const SkillDef& d, std::int32_t ms) {
    o.vanish_until = now_ms + ms, o.vanish_def = &d, o.vanish_host = eater.id, o.vanish_dmg = 0;
    o.vanish_x = eater.ux(), o.vanish_y = eater.uy();
    o.untargetable_until = std::max(o.untargetable_until, o.vanish_until);
    o.st.add(StatusKind::Invisible, o.vanish_until, 0, o.id);
    o.casting = false, o.order = {}, o.path.clear(), o.channel_end_ms = 0;
    o.eaten_by = eater.id;
    add_feed(o.team == eater.team ? std::format("{} carries {} inside", eater.name, o.name) : std::format("{} devoured {}", eater.name, o.name));
}

bool World::lol_recast_ready(const Unit& u, const SkillDef& d) const {
    if (u.cycle_def == &d && u.card == 0 && u.cycle_from > 0) return true;  // pick the card shown
    return d.devour && std::ranges::any_of(units, [&](const Unit& o) { return o.eaten_by == u.id && o.vanish_def == &d && o.vanish_until > now_ms; });
}

bool World::lol_recast(Unit& u, const SkillDef& d) {
    if (!lol_recast_ready(u, d)) return false;
    if (u.cycle_def == &d && u.card == 0 && u.cycle_from > 0) {
        u.card = std::uint8_t((now_ms - u.cycle_from) / std::max(100, d.cycle_ms) % 3 + 1);
        u.cycle_from = now_ms;  // (the card waits 6 s for an autoattack)
        return true;
    }
    for (Unit& o : units)  // spat out toward the point
        if (o.eaten_by == u.id && o.vanish_def == &d && o.vanish_until > now_ms) {
            o.eaten_by = 0;
            come_out(o, u.cast.x, u.cast.y);
        }
    return true;
}

const char* World::lol_refuses(const Unit& u, const SkillDef& d) const {
    if (d.style_need && allows(Mech::Style))
        if (const SkillDef* p = u.skill[std::size_t(Slot::P)]; p && p->style_max > 0 && u.style < p->style_max) return "needs the full style grade";
    return nullptr;
}

// [U-614] the picked card on this autoattack: 1 the skill's cost back, 2 a hit all around (+ cc2), 3 its crowd control
void World::lol_play_card(Unit& u, Unit& target) {
    const SkillDef& d = *u.cycle_def;
    const int card = u.card;
    u.card = 0, u.cycle_def = nullptr, u.cycle_from = 0;
    const std::size_t sl = slot_of(u, &d);
    if (sl >= u.skill.size()) return;
    const ResolvedAbility r = resolved(u, Slot(sl));
    const std::int32_t dmg = std::int32_t(r.damage * d.stages[std::size_t(card - 1)].dmg_pct / 100);
    const DmgTag keep = dmg_tag_;
    dmg_tag_ = {DmgFrom::Skill, std::uint8_t(sl)};
    if (card == 2) {
        const std::int64_t rad = std::max<std::int64_t>(120, r.radius);
        for (Unit& o : units)
            if (o.alive && o.team != u.team && targetable(o) && dist2(o.ux(), o.uy(), target.ux(), target.uy()) <= rad * rad) {
                deal_damage(&u, o, dmg, d.sub, d.sub == SubElement::Physical && !(league_combat() && d.arcane), false);
                if (o.alive) apply_cc(u.stats, u.id, o, d.cc2, d.cc2_ms, 30, d.sub);
            }
    } else {
        deal_damage(&u, target, dmg, d.sub, d.sub == SubElement::Physical && !(league_combat() && d.arcane), false);
        if (card == 1) u.res = std::min(u.res_max, u.res + std::int32_t(r.cost * 100));
        if (card == 3 && target.alive) {
            const int rank = std::max(0, int(u.ab[sl].rank) - 1);
            apply_cc(u.stats, u.id, target, d.cc, d.cc_ms + rank * d.cc_ms_rank, d.cc_val + rank * d.cc_val_rank, d.sub);
        }
    }
    dmg_tag_ = keep;
}

// ---------------------------------------------------------------- death, takedowns
// [U-614] it would die now: saved by a bailout (given by an ally, or its own passive) — full health that drains away
bool World::lol_bailout(Unit& u) {
    if (u.kind != UnitKind::Champion || u.drain_until > now_ms || !allows(Mech::Bailout)) return false;
    std::int64_t ms = 0;
    if (u.bailout_until > now_ms) {
        for (auto& rune : fx) {
            if (rune.dead || !rune.visual_only || rune.target != u.id || !rune.def || !rune.def->bailout_ms ||
                rune.def->revive != 3 || rune.end_ms != u.bailout_until || rune.stage) continue;
            u.bailout_until = 0;
            begin_rise(u, std::max(500, rune.def->revive_ms), 0);
            rune.stage = 2;
            rune.end_ms = u.rise_until;
            return true;
        }
        ms = 3'000;
    }
    else if (const SkillDef* p = u.skill[std::size_t(Slot::P)]; p && p->bailout_ms > 0 && u.ab[std::size_t(Slot::P)].cd_end_ms <= now_ms && !u.st.has(StatusKind::Break))
        ms = p->bailout_ms, u.ab[std::size_t(Slot::P)].cd_end_ms = now_ms + p->cd_ms;
    if (ms <= 0) return false;
    u.bailout_until = 0;
    u.hp = u.stats.health.total();
    u.drain_from = now_ms, u.drain_until = now_ms + ms;
    for (int k = 0; k < int(StatusKind::Count); ++k)  // cleansed
        if (is_cc(StatusKind(k))) u.st.remove(StatusKind(k));
    add_feed(std::format("{} is saved from death for a moment", u.name));
    return true;
}

void World::lol_on_death(Unit& dead, Unit*& killer) {
    if (killer && killer != &dead && killer->team == dead.team) {  // a berserk ally's kill: the one who set it berserk gets it
        if (Unit* by = find(killer->st.source_of(StatusKind::Frenzy)); by && by->team != dead.team) killer = by;
        else if (Unit* pb = find(puppet_of(*killer)); pb && pb->team != dead.team) killer = pb;  // [avl-b2] [U-719] E3 a puppet's kill: its bloodbender's
        // [fin-bending] … and a champion is never an ally's kill: when the frenzy had ended (a projectile or a burn landing later) or the
        // berserker frenzied itself, the ally used to get the kill, the bounty and a kill for its own team. Now nobody's: on_kill gives
        // it to the enemy champion who hit last within 10 s ([U-300]), like a death to a minion or turret
        else if (dead.kind == UnitKind::Champion) killer = nullptr;
    }
    // The local lane rules identify siege waves but have no balloon
    // metadata. Award their payload to the collector who lands the last hit.
    if (dead.kind == UnitKind::Minion && dead.mtype == MinionType::Siege && !dead.master &&
        killer && killer->kind == UnitKind::Champion && killer->alive && !killer->master &&
        killer->team != dead.team && league_combat() && allows(Mech::GroundDrops) &&
        allows(Mech::BorrowedSkills) && allows(Mech::SummonerSpells)) {
        for (std::size_t k = std::size_t(Slot::Q); k <= std::size_t(Slot::R); ++k) {
            const auto* rule = killer->lent[k].on ? killer->lent[k].keep : killer->skill[k];
            if (!collects_actives(rule) || !killer->ab[k].rank) continue;
            std::vector<std::uint8_t> pool;
            for (auto s : {Summoner::Flash, Summoner::Ignite, Summoner::Heal, Summoner::Exhaust,
                           Summoner::Barrier, Summoner::Cleanse, Summoner::Ghost})
                if (mode_summoner_allowed(std::uint8_t(s))) pool.push_back(std::uint8_t(s));
            if (pool.empty()) continue;
            drop_thing(*rule, killer->team, killer->id, dead.x, dead.y, dead.face, rule->sub, killer->stats);
            fx_pending_.back().target = pool[random() % pool.size()];
        }
    }
    if (killer && killer->kind == UnitKind::Champion && killer->team != dead.team && allows(Mech::Stacks)) {  // a kill by a stacking skill
        const SkillDef* by = dmg_tag_.from == DmgFrom::Skill && dmg_tag_.slot < killer->skill.size() ? killer->skill[dmg_tag_.slot] : nullptr;
        if (!by || by->stack_key == StatKey::Count) by = killer->skill[std::size_t(Slot::P)];  // (a passive: any kill of mine)
        if (by && !by->stack_mark_ms && (by->stack_key != StatKey::Count || by->stack_size) && (by != killer->skill[std::size_t(Slot::P)] || by->proc < 5)) lol_add_stack(*killer, *by);
    }
    form_death(dead);
    if (dead.kind == UnitKind::Champion) dead.killed_by = killer && killer->kind == UnitKind::Champion ? killer->id : 0, dead.killed_ms = now_ms;
    for (std::size_t sl = 0; sl < dead.lent.size(); ++sl) lol_give_back(dead, sl), dead.lent[sl].next = nullptr;
    dead.look_champ = -1, dead.look_until = 0, dead.cycle_def = nullptr, dead.cycle_from = 0, dead.card = 0;
    dead.style = 0, dead.style_key = 255, dead.grit = 0, dead.bailout_until = dead.drain_until = 0, dead.eaten_by = 0;
    dead.chain_n = dead.double_n = 0;
    dead.blade_until = 0;  // [U-656] (the items' potion heal and stacks: items_on_death)
}

void World::lol_add_stack(Unit& u, const SkillDef& d) {
    if (u.kind != UnitKind::Champion) return;
    if (d.stack_key != StatKey::Count) {
        const auto it = std::ranges::find(u.stacks, d.stack_key, &std::pair<StatKey, std::int32_t>::first);
        if (it != u.stacks.end()) it->second += d.stack_value;
        else u.stacks.push_back({d.stack_key, d.stack_value});
    }
    u.stack_size += d.stack_size;
    recompute_stats(u);
}

void World::lol_stacks(Stats& s, const Unit& u) const {
    for (const auto& [k, v] : u.stacks) add_stat(s, k, v);
    s.model_size += u.stack_size;
}

// a champion takedown: k the killer (a champion or not), helpers the assisting champions
void World::lol_takedown(Unit* k, const std::vector<Unit*>& helpers, Unit& dead) {
    std::vector<Unit*> all = helpers;
    if (k && k->kind == UnitKind::Champion && std::ranges::find(all, k) == all.end()) all.push_back(k);
    for (Unit* x : all) {
        x->last_takedown_ms = now_ms;
        form_takedown(*x, dead);
        if (x->duelist_era()) duel_takedown(*x);
        if (x->drain_until > now_ms) x->drain_until = 0, add_feed(std::format("{} is saved", x->name));  // a takedown saves it
        passive_proc(*x, &dead, 5);
        item_stack_event(*x, 4);  // [U-656] item stacks per champion takedown (economy.cpp)
        lol_role_takedown(*x, dead);  // [sec-roles] [U-687] trial points and rewards, Citadel Cracker's Sabotage (lol_roles.cpp)
    }
    if (!k || k->kind != UnitKind::Champion) return;
    passive_proc(*k, &dead, 6);
    if (const SkillDef* p = k->skill[std::size_t(Slot::P)]; p && p->avenge && allows(Mech::Avenge))  // the fallen ally it avenged comes back
        for (Unit& a : units)
            if (!a.alive && a.kind == UnitKind::Champion && a.team == k->team && a.killed_by == dead.id && now_ms - a.killed_ms <= 60'000) {
                std::erase_if(companions, [&](const Companion& c) { return c.owner == a.id; });
                respawn(a);
                add_feed(std::format("{} avenged {}", k->name, a.name));
            }
}

// a takedown passive (proc 5 / 6): its own buffs ("self" stat changes), the reset of cd_reset_slots, a permanent stack
void World::lol_proc_self(Unit& u, const SkillDef& p) {
    for (const SkillDef::StatChange& c : p.stat_changes)
        if (c.key != StatKey::Count && c.how == 1) add_timed_stat(u, c.key, c.value, c.pct, c.ms, c.stacks, u.id, status_rule(p));
    for (std::size_t sl = 0; sl < u.ab.size(); ++sl)
        if ((p.cd_reset_slots >> sl) & 1) refund_cooldown(u, sl, p.cd_reset_pct, p.cd_reset_ms);
    if ((p.stack_key != StatKey::Count || p.stack_size) && allows(Mech::Stacks)) lol_add_stack(u, p);
}

bool World::lol_forge_here(const Unit& u) const {
    const SkillDef* p = u.skill[std::size_t(Slot::P)];
    return p && p->forge_anywhere && u.alive && now_ms - u.last_hurt_ms > 3'000 && allows(Mech::Forging);
}

void World::lol_picked(const Effect& e, Unit& by) {
    if (collects_actives(e.def)) {
        if (by.id != e.owner || !e.target || !allows(Mech::BorrowedSkills)) return;
        for (std::size_t k = std::size_t(Slot::Q); k <= std::size_t(Slot::R); ++k) {
            auto& loan = by.lent[k];
            if ((loan.on ? loan.keep : by.skill[k]) != e.def || !by.ab[k].rank || loan.next ||
                (by.casting && by.cast.slot == k)) continue;
            const SkillDef* use = nullptr;
            int item = -1;
            if (e.target < 256 && allows(Mech::SummonerSpells)) {
                const int id = summoner_special(std::uint8_t(e.target));
                if (is_summoner_special(id)) use = &specials()[std::size_t(id)];
            } else if (e.target >= 256 && e.target - 256 < kItems.size() && e.target - 256 <= 32767 && by.champ >= 0) {
                item = int(e.target - 256);
                const auto& gear = kItems[std::size_t(item)];
                if (!league_inventory_item(item)) continue;
                for (const auto& part : champions()[std::size_t(by.champ)].parts)
                    if (part.part_key == k + 1 && part.kind == SkillKind::Redirect && part.targeted == (gear.use_enemy_range > 0))
                        use = &part;
            }
            if (!use) continue;
            if (loan.on) lol_give_back(by, k);
            lol_borrow(by, k, use, now_ms + e.def->grant_ms, true);
            loan.item = std::int16_t(item);
            break;
        }
        return;
    }
    if (!e.def) return;
    if (e.def->drop_heal_pct > 0 && allows(Mech::Drain)) heal(by, by.stats.health.total() * e.def->drop_heal_pct / 100, &by);
    if (e.def->grant_ms > 0 && allows(Mech::BorrowedSkills)) {  // a random special skill on a free key
        const std::size_t sl = !by.skill[std::size_t(Slot::T)] ? std::size_t(Slot::T) : !by.skill[std::size_t(Slot::Y)] ? std::size_t(Slot::Y) : by.skill.size();
        std::vector<const SkillDef*> pool;
        for (const SkillDef& s : specials())
            if (s.kind != SkillKind::None && s.kind != SkillKind::Passive && !s.summoner) pool.push_back(&s);  // ([fin-sections] no summoner spells)
        if (sl < by.skill.size() && !pool.empty()) lol_borrow(by, sl, pool[random() % pool.size()], now_ms + e.def->grant_ms, true);
    }
}


// ---------------------------------------------------------------- [U-656] item effects
// The League passives of ItemDef (items_lol.hpp): a spellblade, on-hit slow / % current health, skill slow, a shield at low
// health, damage returned, income, a burning aura. Only champions, only where Mech::ItemEffects is allowed (League section).
// (The data active ItemActive::Use and the item stacks every item set shares: economy.cpp.)

// every tick: a shield at low health, income, a burning aura
void World::lol_items_step(Unit& u) {
    if (!item_fx(u)) return;
    each_item(u, [&](std::size_t s, const ItemDef& d) {
        auto& state = u.item_stack[s];
        if (state.item == u.items[s] && gear::stores_state(d)) {
            if (d.skill == "Soul Anchor" && state.next_ms && now_ms >= state.next_ms) {
                item_blink(u,state.n >> 16,state.n & 0xffff,2*kMapUnits);
                u.item_cd_ms[s] = now_ms + d.active_cd_ms;
                state = {};
            } else if (d.skill == "Mana Made Real" && state.next_ms > 0) {
                const auto through = std::min(now_ms,state.next_ms);
                // Accumulate fractional progress with wall time, even at 128 Hz.
                const auto gain = through*d.pv/100 - std::int64_t(state.n)*d.pv/100;
                state.n = int(through);
                for (auto key : {Slot::Q,Slot::W,Slot::E}) {
                    auto& cd = u.ab[std::size_t(key)].cd_end_ms;
                    if (cd > now_ms && gain > 0) cd = std::max(now_ms,cd-gain);
                }
                if (now_ms >= state.next_ms) state = {};
            } else if ((d.skill == "Promise" || gear::nemesis(d)) && now_ms >= state.next_ms) {
                state.next_ms = now_ms + 200;
                auto* linked = find(std::uint32_t(state.n));
                if (!linked || !linked->alive) return;
                if (d.skill == "Promise" && linked->team == u.team) {
                    add_timed_stat(u,StatKey::AbilityPower,int(std::int64_t(linked->stats.ability_power)*d.pv/100),false,300,1,u.id,item_rule(d));
                    add_timed_stat(*linked,StatKey::NonElementalHaste,int(std::int64_t(u.stats.non_elemental_haste)*d.pv2/100),false,300,1,u.id,item_rule(d));
                } else if (gear::nemesis(d) && hostile(u,*linked) &&
                           dist2(u.ux(),u.uy(),linked->ux(),linked->uy()) <= std::int64_t(d.prange)*d.prange)
                    add_timed_stat(*linked,StatKey::Tenacity,-100*d.pv2,false,300,1,u.id,item_rule(d));
            }
        }
        if (d.low_hp_pct > 0 && u.item_cd_ms[s] <= now_ms && hp_pct100(u) < d.low_hp_pct * 100) {
            u.item_cd_ms[s] = now_ms + d.low_hp_cd_ms;
            const std::int64_t sh = d.low_hp_shield + std::int64_t(u.stats.health.total()) * d.low_hp_shield_pct / 10'000;
            u.st.add(StatusKind::Shield, now_ms + 3'000, lol_given_shield(&u, std::int32_t(sh)), u.id, item_rule(d));  // ([U-739])
        }
        if (d.income > 0 && now_ms >= u.income_next_ms) {
            if (d.quest_gold > 0 && allows(Mech::SupportQuest)) bounty_gold(u, d.income);  // [sec-roles] [U-687] the support quest counts it
            else earn_gold(u, d.income);
        }
    });
    if (now_ms >= u.income_next_ms) u.income_next_ms = now_ms + 10'000;
    if (now_ms >= u.aura_next_ms) {  // a burning aura: every half second
        u.aura_next_ms = now_ms + 500;
        std::int32_t dps = 0;
        each_item(u, [&](std::size_t, const ItemDef& d) { dps += d.aura_dps; });
        if (dps >= 200) {
            const DmgTag keep = dmg_tag_;
            dmg_tag_ = {DmgFrom::Passive};
            for (Unit& o : units)
                if (o.alive && o.team != u.team && targetable(o) && dist2(o.ux(), o.uy(), u.ux(), u.uy()) <= 450LL * 450)
                    deal_damage(&u, o, dps / 200, champions()[std::size_t(u.champ)].sub, false, false);
            dmg_tag_ = keep;
        }
    }
}

// an autoattack of an enemy hit me: the damage returned (and grievous wounds on it)
void World::lol_item_hit_taken(Unit& src, Unit& dst, std::int32_t hund, bool is_auto) {
    if (!is_auto || !item_fx(dst) || src.team == dst.team || !src.alive) return;
    each_item(dst, [&](std::size_t s, const ItemDef& d) {
        if (d.reflect_pct <= 0 || !src.alive) return;
        const DmgTag keep = dmg_tag_;
        dmg_tag_ = {DmgFrom::Item, 0, dst.items[s]};
        if (const std::int64_t pts = std::int64_t(hund) / 100 * d.reflect_pct / 10'000; pts > 0) deal_damage(&dst, src, std::int32_t(pts), SubElement::Physical, true, false);
        dmg_tag_ = keep;
        if (d.reflect_grievous > 0 && src.alive && !src.is_structure()) src.st.add(StatusKind::Grievous, now_ms + 3'000, std::int16_t(d.reflect_grievous / 100), dst.id, item_rule(d));
    });
}

// my skill hit an enemy: my items slow it
void World::lol_item_skill_hit(Unit& owner, Unit& o) {
    if (!item_fx(owner) || !o.alive) return;
    std::int32_t slow = 0;
    each_item(owner, [&](std::size_t, const ItemDef& d) { slow = std::max(slow, d.skill_slow); });
    if (slow > 0) apply_cc(owner.stats, owner.id, o, StatusKind::Slow, 1'500, slow);
}

// a skill was cast: the next autoattack within 10 s is armed (a blade item that is ready)
void World::lol_item_cast(Unit& u) {
    if (!item_fx(u)) return;
    each_item(u, [&](std::size_t s, const ItemDef& d) {
        if ((d.blade_dmg || d.blade_atk || d.blade_ap) && u.item_cd_ms[s] <= now_ms) u.blade_until = now_ms + 10'000;
    });
}

// ---------------------------------------------------------------- every tick
void World::lol_step() {
    lol_roles_step();  // [sec-roles] [U-687] trials, Shared Bounty, the jungle (lol_roles.cpp, lol_jungle.cpp)
    for (Unit& u : units) {
        if (!u.alive) continue;
        lol_items_step(u);  // [U-656]
        for (std::size_t sl = 0; sl < u.lent.size(); ++sl) {
            if (u.lent[sl].next && !(u.casting && u.cast.slot == sl)) lol_lend_now(u, sl);
            if (u.lent[sl].on && u.lent[sl].until <= now_ms && !(u.casting && u.cast.slot == sl)) lol_give_back(u, sl);
        }
        if (u.look_champ >= 0 && u.look_until <= now_ms) u.look_champ = -1;
        if (u.eaten_by && u.vanish_until <= now_ms) u.eaten_by = 0;
        if (u.cycle_from > 0 && now_ms - u.cycle_from > 6'000) u.cycle_def = nullptr, u.cycle_from = 0, u.card = 0;  // not picked / not used
        if (u.drain_until > now_ms) {  // saved for a while: the health drains away (damage still counts)
            const std::int64_t cap = std::int64_t(u.stats.health.total()) * (u.drain_until - now_ms) / std::max<std::int64_t>(1, u.drain_until - u.drain_from);
            u.hp = std::int32_t(std::min<std::int64_t>(u.hp, std::max<std::int64_t>(1, cap)));
        } else if (u.drain_until > 0) {
            u.drain_until = 0, u.hp = 0;
            on_kill(find(u.last_hitter), u);
            continue;
        }
        if (u.grit > 0 && now_ms - u.last_hurt_ms > 4'000) u.grit = 0;
        const SkillDef* p = u.kind == UnitKind::Champion ? u.skill[std::size_t(Slot::P)] : nullptr;
        if (!p || u.st.has(StatusKind::Break)) continue;
        if (u.style && now_ms - u.style_at > std::max(500, p->style_ms)) u.style = 0, u.style_key = 255;
        if (u.style && p->style_pct && allows(Mech::Style)) u.st.add(StatusKind::Haste, now_ms + 200, u.style * p->style_pct, u.id);
        // A directional haste aura is received by allies facing the source.
        // Refresh briefly so turning away or leaving range ends the effect.
        if (p->kind == SkillKind::Passive && p->aura > 0 && p->ally_cc == StatusKind::Haste &&
            p->ally_cc_ms > 0 && !u.master) {
            for (Unit& ally : units) {
                if (ally.kind != UnitKind::Champion || !ally.alive || ally.team != u.team || ally.master || ally.id == u.id) continue;
                if (dist2(u.ux(), u.uy(), ally.ux(), ally.uy()) > std::int64_t(p->aura) * p->aura) continue;
                if (std::int64_t(u.x - ally.x) * ally.face.x + std::int64_t(u.y - ally.y) * ally.face.y > 0)
                    ally.st.add(StatusKind::Haste, now_ms + p->ally_cc_ms, p->ally_cc_val, u.id);
            }
        }
        if (p->seek_pct > 0 && p->seek_who && now_ms >= u.seek_next_ms && allows(Mech::Seeking)) {  // the wounded: sensed, and I run to them
            u.seek_next_ms = now_ms + 250;
            for (Unit& o : units)
                if (o.alive && o.id != u.id && o.kind == UnitKind::Champion && (p->seek_who == 2) == (o.team == u.team) && hp_pct100(o) < p->seek_pct * 100 &&
                    dist2(o.ux(), o.uy(), u.ux(), u.uy()) <= 2'500LL * 2'500) {
                    if (o.team != u.team && u.team != Team::Neutral) o.sensed_until[team_slot(u.team)] = now_ms + 300;
                    const bool toward = u.moving && (std::int64_t(o.x - u.x) * u.face.x + std::int64_t(o.y - u.y) * u.face.y) > 0;
                    if (toward && p->seek_haste) u.st.add(StatusKind::Haste, now_ms + 300, p->seek_haste, u.id);
                }
        }
    }
    const bool portals = allows(Mech::Portals), shrouds = allows(Mech::Shroud);
    for (const Effect& e : fx) {
        if (e.dead || e.kind != FxKind::Field || !e.def) continue;
        if (e.def->portal && portals && e.gx >= 0 && now_ms - e.born_ms >= 500)  // walked into the start (half a second after it opens): out at the end
            for (Unit& o : units)
                if (o.alive && o.kind == UnitKind::Champion && o.moving && !o.pulled && o.vanish_until <= now_ms &&
                    dist2(o.ux(), o.uy(), e.ux(), e.uy()) <= std::int64_t(e.radius) * e.radius) {
                    o.x = std::clamp(e.gx, 0, kMapUnits - 1) * kSub, o.y = std::clamp(e.gy, 0, kMapUnits - 1) * kSub;
                    place_on_walkable(o);
                    o.path.clear();
                }
        if (e.def->shroud && shrouds)  // my team inside is hidden
            for (Unit& o : units)
                if (o.alive && o.team == e.team && o.kind == UnitKind::Champion && dist2(o.ux(), o.uy(), e.ux(), e.uy()) <= std::int64_t(e.radius) * e.radius)
                    o.st.add(StatusKind::Invisible, now_ms + 150, 0, o.id);
    }
    lol_pickups();  // [fin-kits]
}

// [fin-kits] [U-614] a champion's own pickups on the map (a passive with pickup_ms: Bard-like chimes anywhere, an old-Corki-like package by
// the fountain): one appears every pickup_ms (at most pickup_max at once), only its team sees them (server_match), and walking over one
// takes it: the count grows (ScaleBy::Pickups) and the passive gives its drop_buff, drop_heal_pct, gold_give, xp_on_hit, empower_skills
void World::lol_pickups() {
    if (!allows(Mech::MapPickups)) return void(std::erase_if(pickups, [](const Pickup& p) { return p.kind == 4; }));
    if (tick % std::max<std::uint32_t>(1, cfg.tick_hz / 8) != 0) return;
    for (Unit& u : units) {
        const SkillDef* p = u.kind == UnitKind::Champion ? u.skill[std::size_t(Slot::P)] : nullptr;
        if (!p || p->pickup_ms <= 0) continue;
        for (auto it = pickups.begin(); u.alive && it != pickups.end();) {
            if (it->kind != 4 || it->owner != u.id || dist2(it->x, it->y, u.ux(), u.uy()) > std::int64_t(kPickupReach) * kPickupReach) {
                ++it;
                continue;
            }
            it = pickups.erase(it);
            u.pickups = std::int16_t(std::min(u.pickups + 1, 30'000));
            if (p->drop_buff != StatusKind::Count && p->drop_buff_ms > 0) apply_cc(u.stats, u.id, u, p->drop_buff, p->drop_buff_ms, p->drop_buff_val, p->sub);
            if (p->drop_heal_pct > 0) heal(u, u.stats.health.total() / 100 * p->drop_heal_pct, &u);
            if (p->gold_give > 0) earn_gold(u, p->gold_give), rewards.push_back({u.id, u.ux(), u.uy(), p->gold_give, 0, now_ms});
            if (p->xp_on_hit > 0) give_xp(u, p->xp_on_hit);
            if (p->empower_skills) u.esk_n = p->empower_skills, u.esk_def = p, u.esk_until = now_ms + (p->empower_skill_ms > 0 ? p->empower_skill_ms : 8'000);
            wall_flash(u, p->sub);
        }
        if (u.pickup_next_ms == 0) u.pickup_next_ms = now_ms + p->pickup_ms;
        if (now_ms < u.pickup_next_ms) continue;
        u.pickup_next_ms = now_ms + p->pickup_ms;
        if (std::ranges::count_if(pickups, [&](const Pickup& k) { return k.kind == 4 && k.owner == u.id; }) >= std::max<int>(1, p->pickup_max)) continue;
        std::int32_t x = -1, y = -1;
        if (p->pickup_at == 1) {  // by my fountain
            const auto [fx_, fy_] = fountain(u.team);
            const Dir off = kDirs[random() & 63];
            x = std::clamp(fx_ + off.x * 260 / kOne, 0, kMapUnits - 1), y = std::clamp(fy_ + off.y * 260 / kOne, 0, kMapUnits - 1);
        } else {
            for (int tries = 0; tries < 24 && x < 0; ++tries) {  // anywhere on free walkable ground (not water, not a tree)
                const int cx = int(random() % kGridSize), cy = int(random() % kGridSize);
                const Cell c = grid.at(cx, cy);
                if (c.walk() == Walk::Walk && c.surface() != Surface::DeepWater && c.tree() != Tree::Alive) x = cx * kCellUnits + 16, y = cy * kCellUnits + 16;
            }
        }
        if (x < 0) continue;
        drop_pickup(4, 0, 0, x, y);
        pickups.back().owner = u.id;
    }
}

// ================================================================ [U-710] the League-like fountain (Mech::LolFountain; World::step_fountains)
// The Nexus Obelisk's laser: every lol_fountain_every_ms the nearest enemy within lol_fountain_range (no preference for champions, never
// neutral monsters, blind to untargetable units) takes lol_fountain_damage as absolute damage (no defence or damage reduction counts)
// [S wiki.leagueoflegends.com/en-us/Nexus_Obelisk]. The platform (the fountain's circle) gives lol_fountain_hp_pct of the max health and
// lol_fountain_mana_pct of the max mana a second [S wiki.leagueoflegends.com/en-us/Fountain, V25.07].
void World::lol_fountain() {
    for (int i = 0; i < modes.teams; ++i) {
        const Team t = team_of_index(i);
        std::int64_t& next = fountain_next_ms_[team_slot(t)];
        if (now_ms < next) continue;
        Unit* o = fountain_nearest(t, fountain_reach(t, rule_value(RuleKey::LolFountainRange) / 100));
        if (!o) continue;
        next = now_ms + rule_value(RuleKey::LolFountainEveryMs) / 100;
        fountain_hit(nullptr, *o, rule_value(RuleKey::LolFountainDamage) / 100, SubElement::Physical, false, 2);
    }
}

bool World::lol_fountain_regen(const Unit& u, std::int64_t& hp, std::int64_t& res) const {
    const auto [fx_, fy_] = fountain(u.team);
    if (dist2(u.ux(), u.uy(), fx_, fy_) < std::int64_t(kFountainRadius) * kFountainRadius) {
        hp = std::int64_t(u.stats.health.total()) * rule_value(RuleKey::LolFountainHpPct) / 10'000;
        res = std::int64_t(u.res_max) * rule_value(RuleKey::LolFountainManaPct) / 10'000;
    }
    return true;
}

}  // namespace em
