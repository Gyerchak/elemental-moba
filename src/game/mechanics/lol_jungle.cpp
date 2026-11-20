// [sec-roles] [U-687][U-693] LEAGUE SECTION — the jungle: Spirit Strike (League's Smite; it lives here, not in the shared summoner
// code), the hatchlings (jungle pets) with their offerings, growth and final buffs, the great monsters' rewards, the jungler's rules
// (+10 % to monsters, half damage from them, minion penalties: lol_roles.cpp), the river crab and its shrine, item effects on minions and
// monsters, and the older eras (Spirit Strike by level with a heal, its removed upgrades from the old jungle items). Numbers: lol_roles.hpp.
#include <algorithm>
#include <format>

#include "game/mobs/monsters.hpp"
#include "game/skills/summoners.hpp"
#include "game/world.hpp"

namespace em {

using lol::Pet;
using lol::SmiteVariant;

namespace {
template <class F> void each_item(const Unit& u, F&& f) {
    for (std::size_t s = 0; s < u.items.size(); ++s)
        if (u.items[s] >= 0) f(s, kItems[std::size_t(u.items[s])]);
}
[[nodiscard]] const MonsterDef* monster_of(const Unit& u) { return u.mob >= 0 && std::size_t(u.mob) < kMonsters.size() ? &kMonsters[std::size_t(u.mob)] : nullptr; }
[[nodiscard]] bool epic(const Unit& u) {
    const MonsterDef* m = monster_of(u);
    return u.kind == UnitKind::Boss || (m && m->size == MonsterSize::Epic);
}
[[nodiscard]] bool great(const Unit& u) {
    const MonsterDef* m = monster_of(u);
    return m && m->size == MonsterSize::Great && u.kind == UnitKind::Monster;
}
}  // namespace

bool World::jungler(const Unit& u) const {
    if (u.kind != UnitKind::Champion) return false;
    return u.pet || std::ranges::any_of(u.items, [](std::int16_t i) { return i >= 0 && (kItems[std::size_t(i)].jungle || kItems[std::size_t(i)].pet); });
}

const lol::SmiteEra& World::smite_era() const { return lol::kSmiteEras[std::size_t(std::clamp(lol::era(RuleKey::LolSmiteEra), 0, int(std::size(lol::kSmiteEras)) - 1))]; }

std::uint8_t World::smite_variant(const Unit& u) const {
    std::uint8_t v = 0;
    each_item(u, [&](std::size_t, const ItemDef& d) {
        if (d.smite_variant && (d.smite_uses == 0 || u.smites >= d.smite_uses)) v = d.smite_variant;
        if (d.enchant && u.smite_keep) v = u.smite_keep;
    });
    return v;
}

// a new match: one charge at the start, the second at the era's second_ms
void World::lol_smite_charges(Unit& u, Slot slot) {
    const lol::SmiteEra& e = smite_era();
    AbilityRt& a = u.ab[std::size_t(slot)];
    if (e.second_ms <= now_ms || !allows(Mech::SummonerSpells)) return;
    a.charges_used = 1, a.charge_next_ms = e.second_ms;
}

// ---------------------------------------------------------------- Spirit Strike (League's Smite; cast_summoner sends it here)
// true damage to a monster or minion (by the hatchling's stage, or by level in the old eras), to a champion only from stage 1 (40 + a slow)
// or with an old upgrade (Challenging: a mark; Chilling: steals speed). No unit under the cursor: an epic monster near the cursor. The
// ancestral stage hits every monster around the target; the old eras heal on a monster. Nothing to hit: the charge comes back.
bool World::lol_smite(Unit& u, const SkillDef& d, Slot slot, std::uint32_t target, std::int32_t tx, std::int32_t ty) {
    const lol::SmiteEra& era = smite_era();
    const int era_i = int(&era - lol::kSmiteEras);
    const std::uint8_t var = smite_variant(u);
    const int stage = allows(Mech::SmiteStages) && era.grow1 ? std::min<int>(u.smite_stage, 2) : 0;
    const lol::SmiteStage& st = era.stage[std::size_t(stage)];
    const bool on_champs = st.champ > 0 || var == std::uint8_t(SmiteVariant::Challenging) || var == std::uint8_t(SmiteVariant::Chilling);
    const auto valid = [&](const Unit& o) {
        if (!o.alive || o.team == u.team || !targetable(o) || o.still || edge_gap(u, o) > d.range + 60) return false;
        if (o.kind == UnitKind::Champion) return on_champs && !o.master && visible_to(u.team, o);
        return (d.hits & cat_bit(o.category())) != 0;
    };
    Unit* t = target ? find(target) : nullptr;
    if (t && !valid(*t)) t = nullptr;
    if (!t)  // an epic monster near the cursor
        for (Unit& o : units)
            if (epic(o) && valid(o) && dist2(o.ux(), o.uy(), tx, ty) <= std::int64_t(lol::kSmiteEpicPick + body_reach(*o.body, size_pct(o))) * (lol::kSmiteEpicPick + body_reach(*o.body, size_pct(o))))
                t = &o;
    if (!t) {  // nothing there: nothing is used
        AbilityRt& a = u.ab[std::size_t(slot)];
        if (a.charges_used > 0 && --a.charges_used == 0) a.charge_next_ms = 0;
        a.cd_end_ms = now_ms;
        refuse(u, std::format("{}: no monster, minion or champion in reach", d.name));
        return true;
    }
    ++u.smites;
    const DmgTag keep = dmg_tag_;
    dmg_tag_ = {DmgFrom::Skill, std::uint8_t(slot)};
    dmg_type_ = 1;
    const auto hit = [&](Unit& o, std::int32_t pts) { if (pts > 0 && o.alive) deal_damage(&u, o, pts, SubElement::Physical, false, false); };
    if (t->kind == UnitKind::Champion) {
        const int lvl = std::max(1, u.level);
        if (var == std::uint8_t(SmiteVariant::Chilling)) {  // true damage by level, its speed is mine for 2 s
            hit(*t, lol::by_level(lol::kChillLo, lol::kChillHi, lvl));
            if (t->alive) apply_cc(u.stats, u.id, *t, StatusKind::Slow, lol::kChillMs, lol::kChillPct);
            u.st.add(StatusKind::Haste, now_ms + lol::kChillMs, lol::kChillPct, u.id);
        } else if (var == std::uint8_t(SmiteVariant::Challenging)) {  // a mark: its damage to me −20 %, my autoattacks burn it
            t->challenged = u.id, t->challenged_until = now_ms + lol::kChallengeMs;
            u.challenge_next_ms = now_ms;
        } else {
            hit(*t, st.champ);
            if (t->alive && st.slow_pct > 0) apply_cc(u.stats, u.id, *t, StatusKind::Slow, st.slow_ms, st.slow_pct);
        }
    } else {
        std::int32_t dmg = era.lvl_from > 0 ? lol::by_level(era.lvl_from, era.lvl_to, u.level) : st.monster;
        if (var && era_i == 2) dmg = lol::kUpgradedMonster;  // (V11.10: an upgraded one 900)
        const bool monster = t->kind == UnitKind::Monster || t->kind == UnitKind::Boss;
        const std::int32_t tx_ = t->ux(), ty_ = t->uy();
        const bool scav = var == std::uint8_t(SmiteVariant::Scavenging) && great(*t) &&
                          dist2(tx_, ty_, fountain(u.team).first, fountain(u.team).second) > dist2(tx_, ty_, fountain(u.team == Team::FireNation ? Team::EarthNation : Team::FireNation).first,
                                                                                                     fountain(u.team == Team::FireNation ? Team::EarthNation : Team::FireNation).second);
        hit(*t, dmg);
        if (monster && (st.splash || var == std::uint8_t(SmiteVariant::Blasting)))  // the ancestral stage: every monster around; Blasting: half around, a stun
            for (Unit& o : units)
                if (&o != t && o.alive && o.team != u.team && (o.kind == UnitKind::Monster || o.kind == UnitKind::Boss || var == std::uint8_t(SmiteVariant::Blasting)) &&
                    o.kind != UnitKind::Champion && !o.still && targetable(o) && dist2(o.ux(), o.uy(), tx_, ty_) <= std::int64_t(lol::kSmiteSplash) * lol::kSmiteSplash) {
                    hit(o, var == std::uint8_t(SmiteVariant::Blasting) ? dmg / 2 : dmg);
                    if (var == std::uint8_t(SmiteVariant::Blasting) && o.alive) apply_cc(u.stats, u.id, o, StatusKind::Stun, 1'500, 0);
                }
        if (monster && era.heal_pct > 0) heal(u, std::int32_t(std::int64_t(u.stats.health.total()) * era.heal_pct / 100), &u);  // (removed in V12.22)
        if (var == std::uint8_t(SmiteVariant::Blasting)) {  // 15 % of my missing health and mana
            heal(u, (u.stats.health.total() - u.hp) * 15 / 100, &u);
            if (u.stats.resource == ResourceKind::Mana) u.res = std::min(u.res_max, u.res + (u.res_max - u.res) * 15 / 100);
        }
        if (scav) {  // an enemy-jungle great monster: the next charge comes twice as fast; its kill: 30 gold and a burst of speed
            refund_cooldown(u, std::size_t(slot), 50, 0);
            if (!t->alive) u.gold += 30, u.stat_gold += 30, u.st.add(StatusKind::Haste, now_ms + 2'000, 60, u.id);
        }
    }
    dmg_type_ = 0, dmg_tag_ = keep;
    return true;
}

// what my Spirit Strike deals to `on` now (the bots wait for this)
std::int32_t World::smite_damage(const Unit& u, const Unit& on) const {
    const lol::SmiteEra& era = smite_era();
    const int stage = allows(Mech::SmiteStages) && era.grow1 ? std::min<int>(u.smite_stage, 2) : 0;
    if (on.kind == UnitKind::Champion) return era.stage[std::size_t(stage)].champ;
    if (smite_variant(u) && &era == &lol::kSmiteEras[2]) return lol::kUpgradedMonster;
    return era.lvl_from > 0 ? lol::by_level(era.lvl_from, era.lvl_to, u.level) : era.stage[std::size_t(stage)].monster;
}

// ---------------------------------------------------------------- the jungler's damage with monsters
std::int32_t World::lol_monster_damage(const Unit* src, const Unit& dst, std::int32_t points) const {
    if (!src || points <= 0) return points;
    std::int64_t p = points;
    if (src->challenged == dst.id && src->challenged_until > now_ms) p = p * (100 - lol::kChallengeLessPct) / 100;  // Challenging's mark
    if (!allows(Mech::JungleRules)) return std::int32_t(p);
    const bool to_monster = dst.kind == UnitKind::Monster && !epic(dst), from_monster = src->kind == UnitKind::Monster && !epic(*src);
    if (src->kind == UnitKind::Champion && to_monster) {
        if (jungler(*src) && dmg_type_ == 0) p = p * (100 + lol::kJungle.dmg_to_monster_pct) / 100;
        if (allows(Mech::MinionItemEffects)) {
            std::int32_t more = 0;
            each_item(*src, [&](std::size_t, const ItemDef& d) { more += d.vs_monster_pct; });
            p = p * (10'000 + more) / 10'000;
        }
    }
    if (from_monster && jungler(dst)) p = p * (100 - lol::kJungle.dmg_from_monster_pct) / 100;
    return std::int32_t(p);
}

// ---------------------------------------------------------------- my autoattack hit (lol_on_hit)
void World::lol_item_hit(Unit& u, Unit& target) {
    if (!target.alive || u.kind != UnitKind::Champion) return;
    if (lol_bounty_hit(u, target, true)) return;  // the minion was executed
    const DmgTag keep = dmg_tag_;
    dmg_tag_ = {DmgFrom::Item};
    const bool minion = target.kind == UnitKind::Minion && !target.still && !target.master, monster = target.kind == UnitKind::Monster || target.kind == UnitKind::Boss;
    if (allows(Mech::MinionItemEffects) && (minion || monster)) {  // Kindly Strike (Helping Hand), the Nail / Tooth, monster vamp and burns
        std::int64_t flat = 0, vamp = 0, burn = 0;
        each_item(u, [&](std::size_t, const ItemDef& d) {
            flat += minion ? d.vs_minion : d.vs_monster;
            if (monster) vamp += d.monster_vamp, burn += d.monster_burn;
        });
        if (flat > 0) {
            const std::int32_t before = target.hp;
            deal_damage(&u, target, std::int32_t(flat / 100), SubElement::Physical, true, false);
            if (vamp > 0) heal(u, std::int32_t(std::int64_t(std::max(0, before - target.hp)) * vamp / 10'000), &u);
        }
        if (burn > 0 && target.alive) apply_cc(u.stats, u.id, target, StatusKind::Burn, 5'000, std::int32_t(burn * 100 / 5));
    }
    // Citadel Cracker's Sabotage: a takedown armed my next hit on a turret or epic monster
    if (u.crack_armed_until > now_ms && (target.is_structure() || epic(target)) && allows(Mech::MinionItemEffects)) {
        u.crack_armed_until = 0;
        const bool melee = u.stats.range == Range::Melee;
        dmg_type_ = 1;
        deal_damage(&u, target, (melee ? 300 : 240) + u.stats.physical_lethality / 100 * (melee ? 25 : 20), SubElement::Physical, true, false);
        dmg_type_ = 0;
    }
    if (target.alive && target.challenged == u.id && target.challenged_until > now_ms && now_ms >= u.challenge_next_ms) {  // Challenging's burn
        u.challenge_next_ms = now_ms + 2'500;
        dmg_type_ = 1;
        deal_damage(&u, target, lol::by_level(lol::kChallengeBurnLo, lol::kChallengeBurnHi, u.level), SubElement::Physical, false, false);
        dmg_type_ = 0;
    }
    dmg_tag_ = keep;
    if (target.alive && target.kind == UnitKind::Champion) lol_role_skill_hit(u, target, 0);  // (Cinder Rake works on autoattacks too)
}

// my skill hit (lol_skill_hit; fx = its effect, 0 = an autoattack): Shared Bounty once per skill, Citadel Cracker, Cinder Rake
void World::lol_role_skill_hit(Unit& u, Unit& target, std::uint32_t fx) {
    if (!target.alive || target.team == u.team || u.kind != UnitKind::Champion) return;
    if (fx && fx != u.riches_fx && (target.kind == UnitKind::Champion || target.is_structure()) && u.riches > 0) {
        u.riches_fx = fx;
        lol_bounty_hit(u, target, false);
    }
    if (fx && allows(Mech::MinionItemEffects) && now_ms >= u.crack_ready_ms && (target.kind == UnitKind::Champion || epic(target))) {  // Shaped Charge
        std::int32_t melee = 0, leth = 0, cd = 0;
        each_item(u, [&](std::size_t, const ItemDef& d) {
            if (d.crack > melee) melee = d.crack, leth = d.crack_leth, cd = d.crack_cd_ms;
        });
        if (melee > 0) {
            const bool m = u.stats.range == Range::Melee;
            u.crack_ready_ms = now_ms + cd;
            const DmgTag keep = dmg_tag_;
            dmg_tag_ = {DmgFrom::Item};
            dmg_type_ = 1;
            deal_damage(&u, target, (m ? melee : melee / 2) + std::int32_t(std::int64_t(u.stats.physical_lethality) / 100 * leth / (m ? 100 : 200)), SubElement::Physical, true, false);
            dmg_type_ = 0, dmg_tag_ = keep;
        }
    }
    // Cinder Rake (the cinderclaw's final buff): full embers on a champion hit: a burn on it and enemies near it, a slow
    if (target.alive && target.kind == UnitKind::Champion && u.smite_stage >= 2 && u.pet == std::uint8_t(Pet::Cinderclaw) && u.embers >= lol::kJungle.cinder_full &&
        allows(Mech::JunglePets)) {
        u.embers = 0;
        const lol::JungleRules& j = lol::kJungle;
        const std::int32_t total = std::int32_t(std::int64_t(target.stats.health.total()) * j.cinder_pct / 10'000);  // hundredths
        for (Unit& o : units)
            if (o.alive && o.team != u.team && o.team != Team::Neutral && targetable(o) && (&o == &target || dist2(o.ux(), o.uy(), target.ux(), target.uy()) <= std::int64_t(j.cinder_radius) * j.cinder_radius)) {
                apply_cc(u.stats, u.id, o, StatusKind::Burn, 4'000, total / 4, SubElement::Fire);
                apply_cc(u.stats, u.id, o, StatusKind::Slow, 2'000, j.cinder_slow);
            }
        wall_flash(target, SubElement::Fire);
    }
}

// ---------------------------------------------------------------- every tick, for each living champion (lol_roles_step)
void World::lol_jungle_step(Unit& u) {
    const bool pets = allows(Mech::JunglePets) && lol::era(RuleKey::LolJungleItemEra) == 0;
    if (!pets) {
        if (u.pet_unit) lol_pet_body(u);
        return;
    }
    const lol::JungleRules& j = lol::kJungle;
    if (!u.pet)
        each_item(u, [&](std::size_t, const ItemDef& d) {
            if (d.pet) u.pet = d.pet, u.treat_next_ms = std::max(now_ms + j.treat_every_ms, j.treat_from_ms);
        });
    if (!u.pet) return;
    lol_pet_body(u);
    const bool final_ = u.smite_stage >= 2;
    if (now_ms >= u.treat_next_ms && u.treat_next_ms > 0)  // a bonus offering is stored (spent on the next great monster)
        u.stored = std::uint8_t(std::min(u.stored + 1, 9)), u.treat_next_ms = now_ms + (final_ ? j.treat_every_final_ms : j.treat_every_ms);
    // the hatchling bites the monsters fighting me (once a second; 2 more after I stop), never the last bite of an epic one; it heals me
    if (now_ms >= u.pet_next_ms) {
        u.pet_next_ms = now_ms + 1'000;
        const std::int64_t dmg = lol::by_level(j.pet_dmg_lo, j.pet_dmg_hi, u.level) + std::int64_t(u.stats.attack.bonus) / 100 * j.pet_bonus_ad / 10'000 +
                                 std::int64_t(u.stats.ability_power) / 100 * j.pet_ap / 10'000 + std::int64_t(u.stats.defence.bonus) / 100 * j.pet_armor / 10'000 +
                                 std::int64_t(u.stats.elemental_defence.bonus) / 100 * j.pet_mr / 10'000 + std::int64_t(u.stats.health.bonus) / 100 * j.pet_hp / 10'000;
        Unit* aimed = u.order.kind == OrderKind::Attack ? find(u.order.target) : nullptr;
        bool bit = false;
        const DmgTag keep = dmg_tag_;
        dmg_tag_ = {DmgFrom::Passive};
        for (Unit& o : units) {
            if (!o.alive || (o.kind != UnitKind::Monster && o.kind != UnitKind::Boss) || dist2(o.ux(), o.uy(), u.ux(), u.uy()) > std::int64_t(j.pet_radius) * j.pet_radius) continue;
            if (o.aggro != u.id && &o != aimed && !(u.pet_tail > 0 && o.last_hitter == u.id)) continue;
            const std::int32_t pts = epic(o) ? std::int32_t(std::min<std::int64_t>(dmg, std::max(0, o.hp / 100 - 1))) : std::int32_t(dmg);
            dmg_type_ = 1;
            if (pts > 0) deal_damage(&u, o, pts, SubElement::Physical, false, false);
            dmg_type_ = 0;
            bit = true;
        }
        dmg_tag_ = keep;
        if (bit) heal(u, lol::by_level(j.pet_heal_lo, j.pet_heal_hi, u.level) * 100, &u);
        u.pet_tail = bit && (aimed || std::ranges::any_of(units, [&](const Unit& o) { return o.alive && o.aggro == u.id && o.kind == UnitKind::Monster; })) ? std::uint8_t(j.pet_tail)
                     : u.pet_tail > 0 ? std::uint8_t(u.pet_tail - 1) : 0;
    }
    if (!final_) return;
    switch (Pet(u.pet)) {  // the final buffs (for good)
        case Pet::Gale: {  // in a bush +30 % (45 % after a great monster killed in it), fading 1.5 s after leaving / after a kill
            const Cell c = grid.at(std::clamp(u.ux() / kCellUnits, 0, kGridSize - 1), std::clamp(u.uy() / kCellUnits, 0, kGridSize - 1));
            if (c.bush() == Bush::Alive) u.gale_pct = std::int16_t(std::max<int>(u.gale_pct, j.gale_bush)), u.gale_until = now_ms + j.gale_fade_ms;
            if (u.gale_until > now_ms && tick % 8 == 0)
                u.st.add(StatusKind::Haste, now_ms + 80, std::int32_t(std::int64_t(u.gale_pct) * (u.gale_until - now_ms) / j.gale_fade_ms), u.id);
            else if (u.gale_until <= now_ms) u.gale_pct = 0;
            break;
        }
        case Pet::Mossback:  // a shield that comes back after 10 s without damage (or a camp)
            if (now_ms - u.last_hurt_ms > j.moss_calm_ms && now_ms >= u.moss_calm_ms) {
                u.moss_calm_ms = now_ms + 1'000;
                const std::int32_t cap = lol::by_level(j.moss_lo, j.moss_hi, u.level) * 100, now_sh = u.st.value(StatusKind::Shield);
                if (now_sh < cap) u.st.add(StatusKind::Shield, now_ms + 600'000, cap - now_sh, u.id), u.shield_sub = std::uint8_t(SubElement::Earth);
            }
            break;
        case Pet::Cinderclaw:  // embers grow
            if (now_ms >= u.ember_next_ms) u.ember_next_ms = now_ms + 500, u.embers = std::int16_t(std::min(u.embers + j.cinder_step, j.cinder_full));
            break;
        default: break;
    }
}

// the hatchling's body: a still unit of my team that nothing can hit, a step behind me; it grows with its stage
void World::lol_pet_body(Unit& u) {
    Unit* b = u.pet_unit ? find(u.pet_unit) : nullptr;
    if (!b && u.pet)
        for (Unit& o : units)
            if (o.still == 4 && o.courier_of == u.id && o.alive) b = &o, u.pet_unit = o.id;
    const bool want = u.pet && allows(Mech::JunglePets) && lol::era(RuleKey::LolJungleItemEra) == 0;
    if (!want) {
        if (b) b->alive = false, b->hp = 0, b->respawn_ms = now_ms;
        u.pet_unit = 0;
        return;
    }
    const std::int32_t bx = u.x - u.face.x * 70 / kOne * kSub + u.face.y * 40 / kOne * kSub, by = u.y - u.face.y * 70 / kOne * kSub - u.face.x * 40 / kOne * kSub;
    if (!b) {
        if (std::ranges::any_of(units_pending_, [&](const Unit& p) { return p.still == 4 && p.courier_of == u.id; })) return;
        Unit m;
        m.kind = UnitKind::Minion, m.team = u.team, m.still = 4, m.courier_of = u.id;  // (still 4: a hatchling; courier_of: its owner)
        m.name = lol::kPetNames[std::min<int>(u.pet, 3)];
        m.x = m.home_x = bx, m.y = m.home_y = by;
        m.body = &kMinionBody, m.stats.health.base = 10'000;
        m.hp = m.stats.health.total();
        m.untargetable_until = std::numeric_limits<std::int64_t>::max() / 4;
        m.collide = 0, m.sight = 0, m.attack_range = 0, m.as100 = 0, m.bounty = 0, m.auto_attack = false;
        units_pending_.push_back(std::move(m));
        return;
    }
    b->stats.model_size = u.smite_stage == 0 ? -4'000 : u.smite_stage == 1 ? -1'500 : 1'000;
    const std::int64_t dd = dist2(b->x / kSub, b->y / kSub, bx / kSub, by / kSub);
    b->moving = dd > 20 * 20;
    if (dd > 1'500LL * 1'500) b->x = bx, b->y = by;  // (a recall, a blink: it is there at once)
    else if (b->moving) b->x += (bx - b->x) / 6, b->y += (by - b->y) / 6, b->face = dir_of(bx - b->x, by - b->y), b->walk_phase += 9;
    b->home_x = b->x, b->home_y = b->y;
}

// ---------------------------------------------------------------- a monster died (on_kill)
void World::lol_monster_killed(Unit* kc, Unit& dead, Team kt, const std::vector<Unit*>& sharers, std::int32_t gold) {
    if (kc) kc->monster_gold += gold;
    if (epic(dead) && trials_on())  // an epic takedown: trial points
        for (Unit* c : sharers) trial_points(*c, lol::kTrials[std::min<int>(c->position, 4)].epic);
    if (const MonsterDef* m = monster_of(dead); m && m->crab && kt != Team::Neutral && allows(Mech::JungleRules)) {  // its shrine for the team
        Unit s;
        s.kind = UnitKind::Minion, s.team = kt, s.still = 5, s.name = "Riverstone Shrine";
        s.x = s.home_x = dead.x, s.y = s.home_y = dead.y;
        s.body = &kMinionBody, s.stats.health.base = 10'000, s.hp = s.stats.health.total();
        s.untargetable_until = std::numeric_limits<std::int64_t>::max() / 4;
        s.collide = 0, s.sight = lol::kShrineSight, s.attack_range = 0, s.as100 = 0, s.bounty = 0, s.auto_attack = false;
        s.still_until = now_ms + lol::kShrineMs, s.still_radius = lol::kShrineRadius, s.still_value = lol::kShrineHaste;
        units_pending_.push_back(std::move(s));
        add_feed(std::format("The river crab leaves a Riverstone Shrine to the {}", kt == Team::FireNation ? "Fire Nation" : "Earth Nation"));
    }
    if (!kc || !great(dead) || !allows(Mech::JungleRules) || !jungler(*kc)) return;
    const lol::JungleRules& j = lol::kJungle;
    // a great monster: XP (more the first time), health, mana / energy; the finished Spirit Hunter + 10 gold + 10 XP
    give_xp(*kc, (lol::era(RuleKey::LolJungleItemEra) == 0 ? j.great_xp : 60) + (kc->great_first ? 0 : j.great_first_xp));  // (the old items: 60, the first 210)
    kc->great_first = true;
    heal(*kc, std::min(j.heal_max, j.heal_base + j.heal_lvl * (std::min(kc->level, 9) - 1)) * 100, kc);
    if (kc->stats.resource == ResourceKind::Mana) kc->res = std::min(kc->res_max, kc->res + lol::by_level(j.mana_lo, j.mana_hi, kc->level) * 100);
    if (kc->stats.resource == ResourceKind::Energy) kc->res = std::min(kc->res_max, kc->res + j.energy * 100);
    if (trials_on() && kc->position == std::uint8_t(lol::Position::Jungle) && kc->trial_done) reward(*kc, dead, lol::kHuntGold, lol::kHuntXp);
    if (!kc->pet || !allows(Mech::JunglePets) || lol::era(RuleKey::LolJungleItemEra) != 0) return;
    // an offering (a stored one more, + gold; after the final growth a stored one costs 2)
    int eat = 1;
    const int cost = kc->smite_stage >= 2 ? 2 : 1;
    if (kc->stored >= cost) kc->stored = std::uint8_t(kc->stored - cost), ++eat, reward(*kc, dead, j.treat_gold, 0);
    kc->treats = std::uint8_t(std::min(kc->treats + eat, 200));
    const lol::SmiteEra& era = smite_era();
    const std::uint8_t g1 = era.grow1 ? era.grow1 : 15, g2 = era.grow2 ? era.grow2 : 35;
    const std::uint8_t stage = kc->treats >= g2 ? 2 : kc->treats >= g1 ? 1 : 0;
    if (stage > kc->smite_stage) {
        kc->smite_stage = stage;
        add_feed(std::format("{}'s {} grows: {}", kc->name, lol::kPetNames[std::min<int>(kc->pet, 3)], era.stage[stage].name ? era.stage[stage].name : ""));
        if (stage == 2) {  // the item is used up, its buff stays; the Spirit Hunter's trial is done
            for (std::size_t s = 0; s < kc->items.size(); ++s)
                if (kc->items[s] >= 0 && kItems[std::size_t(kc->items[s])].pet) put_in_bag(*kc, int(s), -1, 0);
            recompute_stats(*kc);
            add_feed(std::format("{} gains {}", kc->name, lol::kPetBuffNames[std::min<int>(kc->pet, 3)]));
            if (trials_on() && kc->position == std::uint8_t(lol::Position::Jungle)) kc->trial_done = true;
        }
    }
    if (kc->smite_stage >= 2) {
        if (kc->pet == std::uint8_t(Pet::Gale)) {
            kc->gale_pct = std::int16_t(j.gale_kill), kc->gale_until = now_ms + j.gale_fade_ms;  // (in a bush it stays until I leave it)
        }
        if (kc->pet == std::uint8_t(Pet::Mossback)) kc->moss_calm_ms = 0, kc->last_hurt_ms = std::min(kc->last_hurt_ms, now_ms - j.moss_calm_ms - 1);
        if (kc->pet == std::uint8_t(Pet::Cinderclaw)) kc->embers = std::int16_t(j.cinder_full);
    }
}

// ---------------------------------------------------------------- the river crab and its shrine
void World::spawn_river_crabs() {
    if (!allows(Mech::JungleRules)) return;
    for (const CellPt& p : cur_map().rune_power)
        for (const CellPt c : {p, mirror(p)}) {
            Unit m = make_monster("River Crab", (c.first * kCellUnits + kCellUnits / 2) * kSub, (c.second * kCellUnits + kCellUnits / 2 + 120) * kSub);
            place_on_walkable(m);
            m.home_x = m.x, m.home_y = m.y;
            spawn_unit(std::move(m));
        }
}

// the crab never fights back: hit, it runs away from who hit it (staying near its home); left alone, it walks home
void World::lol_crab(Unit& u) {
    const Unit* by = find(u.last_hitter);
    u.aggro = 0, u.order = {};
    if (by && by->alive && now_ms - u.last_hurt_ms < 2'000) {
        const Dir away = dir_of(std::int64_t(u.ux()) - by->ux(), std::int64_t(u.uy()) - by->uy());
        std::int64_t tx = u.ux() + std::int64_t(away.x) * 200 / kOne, ty = u.uy() + std::int64_t(away.y) * 200 / kOne;
        const MonsterDef* md = monster_of(u);
        const std::int64_t leash = md ? md->patience : 900;
        if (dist2(tx, ty, u.home_x / kSub, u.home_y / kSub) > leash * leash)  // (it turns along its leash)
            tx = u.ux() + std::int64_t(away.y) * 200 / kOne, ty = u.uy() - std::int64_t(away.x) * 200 / kOne;
        move_towards(u, std::int32_t(tx) * kSub, std::int32_t(ty) * kSub, move_speed_sub(u));
        return;
    }
    if (dist2(u.x / kSub, u.y / kSub, u.home_x / kSub, u.home_y / kSub) > 40LL * 40) move_towards(u, u.home_x, u.home_y, move_speed_sub(u));
    else u.hp = std::min(u.stats.health.total(), u.hp + std::max(1, u.stats.health.total() / 20 / std::int32_t(cfg.tick_hz)));
}

void World::lol_crabs_step() {
    for (Unit& s : units) {
        if (s.still != 5 || !s.alive) continue;
        if (now_ms >= s.still_until || !allows(Mech::JungleRules)) {
            s.alive = false, s.hp = 0, s.respawn_ms = now_ms;
            continue;
        }
        if (tick % 8 != 0) continue;
        for (Unit& o : units)  // its team's champions passing it: speed that fades over 2 s
            if (o.alive && o.kind == UnitKind::Champion && o.team == s.team && dist2(o.ux(), o.uy(), s.ux(), s.uy()) <= std::int64_t(s.still_radius) * s.still_radius)
                o.st.add(StatusKind::Haste, now_ms + lol::kShrineHasteMs, s.still_value, s.id);
    }
}

}  // namespace em
