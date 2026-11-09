// [U-473] LEAGUE OF LEGENDS MECHANICS — one place for the LoL-style rules of the unified engine:
//   lifesteal (autoattacks), spellvamp (skills), omnivamp (everything), champion vamp (only damage to champions),
//   grievous wounds on hit, critical strikes, on-hit damage, fear, silence, polymorph, healing received (every source),
//   self-healing and heal & shield power [U-484]. LoL-MODIFIED (own): skill / magic power [U-482], buff power [U-484]. Ability power (SkillDef::ap → Scaling::ap_pct)
//   and magic penetration (flat / %, added to the elemental pens in core elemental_damage) are LoL stats too [U-475].
// Champions / items / skills only hold the NUMBERS (Stats fields, StatKey names, ChampionDef::crits, StatusKind::Fear);
// the rules live here. Dota-style rules stay in their own places (denies, …).
#include <algorithm>

#include "game/content.hpp"
#include "game/world.hpp"

namespace em {

// After damage landed on dst (hund = hundredths of HP lost): the source heals by its vamp, the target gets grievous wounds.
void World::lol_after_damage(Unit* src, Unit& dst, std::int32_t hund, bool is_auto) {
    if (!src || src == &dst || src->kind != UnitKind::Champion || !classic_rules(cfg.ruleset) || hund <= 0) return;
    const Stats& s = src->stats;
    const std::int64_t vamp = s.omnivamp + (is_auto ? s.lifesteal : s.spellvamp) + (dst.kind == UnitKind::Champion ? s.champion_vamp : 0);
    if (vamp > 0) heal(*src, std::int32_t(std::int64_t(hund) * vamp / 10'000), src);  // (a self-heal [U-484])
    if (s.grievous_on_hit > 0 && !dst.is_structure())
        dst.st.add(StatusKind::Grievous, now_ms + 3'000, std::int16_t(s.grievous_on_hit / 100), src->id);
    // [U-612] regen cut and the shield-breaking debuff, 3 s like grievous wounds (apply_cc: debuff immunity counts)
    if (s.regen_cut_on_hit > 0) apply_cc(s, src->id, dst, StatusKind::RegenCut, 3'000, std::min(100, s.regen_cut_on_hit / 100));
    if (s.shield_break_on_hit > 0) apply_cc(s, src->id, dst, StatusKind::ShieldBreak, 3'000, std::min(100, s.shield_break_on_hit / 100));
}

// [U-612] shield breaking on a hit, before the shields soak it: the attacker's shield_break % (items) + the skill's own
void World::lol_break_shields(Unit* src, Unit& dst) {
    if (!src || src->team == dst.team || !lol_rules(cfg.ruleset)) return;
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

// Critical strike of an autoattack: champions that can crit (ChampionDef::crits), crit_chance 100 = 1 % → × crit_damage.
bool World::lol_crit(const Unit& u, std::int32_t& dmg) {
    if (u.kind != UnitKind::Champion || !champions()[std::size_t(u.champ)].crits || u.stats.crit_chance <= 0) return false;
    if (std::int32_t(random() % 10'000) >= u.stats.crit_chance) return false;
    dmg = std::int32_t(std::int64_t(dmg) * u.stats.crit_damage / 10'000);
    return true;
}

// On-hit: every autoattack that lands adds flat damage + % of the target's max HP (same damage type as the auto).
void World::lol_on_hit(Unit& u, Unit& target, bool physical) {
    if (!target.alive || (u.stats.on_hit_dmg <= 0 && u.stats.on_hit_max_hp <= 0)) return;
    const std::int64_t extra = u.stats.on_hit_dmg / 100 + std::int64_t(target.stats.health.total()) / 100 * u.stats.on_hit_max_hp / 10'000;
    if (extra > 0) deal_damage(&u, target, std::int32_t(extra), physical ? SubElement::Physical : champions()[std::size_t(u.champ)].sub, physical, true);  // (lifesteal counts, like LoL)
}

// Fear and its kinds: the unit cannot act, its feet are not its own. Returns true when one holds it (its normal step is skipped).
//   Fear:    runs straight away from the one who scared it
//   Terrify: runs in panic, the direction changes every half second
//   Charm:   walks to the one who charmed it
//   Taunt:   walks to the one who taunted it and attacks it
bool World::lol_fear_step(Unit& u) {
    if (!u.st.driven() || u.is_structure()) return false;
    u.casting = false;
    const bool held = u.st.has(StatusKind::Stun) || u.st.has(StatusKind::Airborne) || u.st.has(StatusKind::Root) || u.st.has(StatusKind::Frozen) ||
                      u.st.has(StatusKind::Bloodbound) || u.st.has(StatusKind::Sleep);
    if (u.st.has(StatusKind::Taunt) && !u.st.has(StatusKind::Fear) && !u.st.has(StatusKind::Terrify) && !u.st.has(StatusKind::Charm)) {
        Unit* src = find(u.st.source_of(StatusKind::Taunt));
        if (src && src->alive && !held) {
            u.order = {OrderKind::Attack, src->id};
            update_attack(u);
        }
        return true;
    }
    u.windup_end_ms = std::min<std::int64_t>(u.windup_end_ms, 0);
    if (held) return true;
    const std::int32_t sp = move_speed_sub(u);
    if (u.st.has(StatusKind::Terrify)) {
        const Dir d = kDirs[std::size_t(mix_hash(u.id + 77, std::uint32_t(now_ms / 500))) & 63];
        move_towards(u, u.x + d.x * 200 / kOne * kSub, u.y + d.y * 200 / kOne * kSub, sp);
    } else if (u.st.has(StatusKind::Fear)) {
        if (const Unit* src = find(u.st.source_of(StatusKind::Fear))) {
            const Dir away = dir_of(std::int64_t(u.ux()) - src->ux(), std::int64_t(u.uy()) - src->uy());
            move_towards(u, u.x + away.x * 200 / kOne * kSub, u.y + away.y * 200 / kOne * kSub, sp);
        }
    } else if (u.st.has(StatusKind::Charm)) {
        if (const Unit* src = find(u.st.source_of(StatusKind::Charm)); src && src->alive) move_towards(u, src->x, src->y, sp);
    }
    return true;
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
    if (!from || hundredths <= 0) return hundredths;
    const std::int64_t pct = from->stats.heal_shield_power + from->stats.buff_power + (from == &to ? from->stats.self_heal : 0);
    return hundredths * std::max<std::int64_t>(0, 10'000 + pct) / 10'000;
}
std::int32_t World::lol_given_shield(const Unit* from, std::int32_t hundredths) const {
    if (!from || hundredths <= 0) return hundredths;
    return std::int32_t(std::int64_t(hundredths) * std::max(0, 10'000 + from->stats.heal_shield_power + from->stats.buff_power) / 10'000);
}
std::int32_t World::lol_buff(const Unit* from, std::int32_t value) const {
    if (!from || !from->stats.buff_power) return value;
    return std::int32_t(std::int64_t(value) * std::max(0, 10'000 + from->stats.buff_power) / 10'000);
}

// Silence: no abilities at all (bending or not); autoattacks still work.
bool World::lol_silenced(const Unit& u) const { return u.st.has(StatusKind::Silence); }

}  // namespace em
