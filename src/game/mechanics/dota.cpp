// [U-476] DOTA 2 MECHANICS — one place for the Dota-style rules of the unified engine:
//   attributes (Strength / Agility / Intelligence, a primary attribute), mana, HP / mana regeneration, magic
//   resistance %, damage block, bash, mana break, hex, break, debuff immunity, dispels.
// [U-614] the Dota-like section (behind its Mech in game_rules): skill stealing, random damage / effects, multicast, spell
//   immunity, attaching to an ally (also League-like), auras, mana burn, an extra life from a boss, wards — see the end.
//   Break switches off EVERY passive: champion / skill passives and procs, learned stats, keystones (keystone_on), the
//   triggered effects of items (bash, mana break, damage block, on-hit damage and cuts, a revive, walking through units), auras.
// Champions / items / skills only hold the NUMBERS (Stats fields, StatKey names, ChampionDef::attr, SkillDef::dispel).
// Units: attribute points in hundredths (1 point = 100); % stats 100 = 1 %.
// [U-588] Evasion (auto_evasion) and true strike live in the one evasion system: World::auto_evaded (chances.cpp).
#include <algorithm>
#include <format>
#include <vector>

#include "game/content.hpp"
#include "game/world.hpp"

namespace em {

// Attributes → stats (Dota 7.3x numbers): Strength +22 HP, +0.1 HP regen; Agility +1/6 armour (defence), +1 attack
// speed; Intelligence +12 mana, +0.05 mana regen, +0.1 % magic resistance; the primary attribute +1 attack per point
// (Universal: +0.7 per point of all three).
void World::dota_attributes(Stats& s, Unit& u, const ChampionDef& d) {
    const std::int32_t lv = std::max(0, u.level - 1);
    s.strength += d.str + d.str_lvl * lv, s.agility += d.agi + d.agi_lvl * lv, s.intelligence += d.intel + d.int_lvl * lv;
    if (!allows(StatKey::Strength)) s.strength = 0;  // [U-591] a disallowed attribute gives nothing either
    if (!allows(StatKey::Agility)) s.agility = 0;
    if (!allows(StatKey::Intelligence)) s.intelligence = 0;
    if (s.strength + s.agility + s.intelligence == 0) return;
    s.health.bonus += s.strength * 22;          // 22 HP (2 200 hundredths) per point
    s.hp_regen += s.strength / 10;              // 0.1 / s per point
    s.defence.bonus += s.agility * 17 / 100;    // ≈ 1/6 armour per point
    s.attack_speed.bonus += s.agility;          // 1 attack speed (1 %) per point
    s.magic_resist += s.intelligence / 10;      // 0.1 % per point
    const std::int32_t primary = d.attr == 1 ? s.strength : d.attr == 2 ? s.agility : d.attr == 3 ? s.intelligence
                               : d.attr == 4 ? (s.strength + s.agility + s.intelligence) * 70 / 100 : 0;
    s.attack.bonus += primary;                  // 1 attack per point
}

// Magic resistance: non-physical damage × (1 − resistance), after the elemental defence; max 90 %.
std::int64_t World::dota_magic_resist(std::int64_t dmg, const Unit& dst) const {
    return dmg * (10'000 - std::clamp(dst.stats.magic_resist, -10'000, 9'000)) / 10'000;
}

// Damage block: physical autoattacks taken lose a flat amount (with block_chance; 0 = always).
std::int64_t World::dota_block(const Unit& dst, std::int64_t dmg) {
    if (dst.stats.damage_block <= 0 || dst.st.has(StatusKind::Break)) return dmg;  // ([U-614] Break: an item passive)
    if (dst.stats.block_chance > 0 && std::int32_t(random() % 10'000) >= dst.stats.block_chance) return dmg;
    return std::max<std::int64_t>(0, dmg - dst.stats.damage_block / 100);
}

// On-hit (Dota): bash (chance → stun + damage), mana break (burns the target's mana, half of it as damage).
void World::dota_on_hit(Unit& u, Unit& target) {
    if (!target.alive || u.st.has(StatusKind::Break)) return;  // [U-614] Break: bash and mana break are passives too
    if (u.stats.bash_chance > 0 && std::int32_t(random() % 10'000) < u.stats.bash_chance) {
        if (u.stats.bash_dmg > 0) deal_damage(&u, target, u.stats.bash_dmg / 100, SubElement::Physical, true, true);  // ([U-508] part of the autoattack)
        if (target.alive && u.stats.bash_ms > 0) apply_cc(u.stats, u.id, target, StatusKind::Stun, u.stats.bash_ms, 0);
    }
    if (u.stats.mana_break > 0 && target.alive && target.stats.resource == ResourceKind::Mana && target.res > 0) {
        const std::int32_t burned = std::min(target.res, u.stats.mana_break);
        target.res -= burned;
        deal_damage(&u, target, burned / 200, SubElement::Physical, true, true);  // 50 % of the burned mana
    }
}

// Dispel: basic = slows, silences, chi block, disarm, roots, blinds, burns, grievous wounds; strong = also stuns,
// knock-ups, freezes, fear, subdue, hex, polymorph, bloodbending. `debuffs` = clean a friend; else strip an enemy's buffs (haste, shields).
void World::dota_dispel(Unit& u, bool strong, bool debuffs) {
    if (!debuffs) {
        for (StatusKind k : {StatusKind::Haste, StatusKind::Shield, StatusKind::DebuffImmune}) u.st.remove(k);
        return;
    }
    for (StatusKind k : {StatusKind::Slow, StatusKind::Silence, StatusKind::Mute, StatusKind::Disarm, StatusKind::Root, StatusKind::Blind,
                         StatusKind::Burn, StatusKind::Grievous, StatusKind::Break})
        u.st.remove(k);
    if (strong)
        for (StatusKind k : {StatusKind::Stun, StatusKind::Airborne, StatusKind::Frozen, StatusKind::Fear, StatusKind::Subdue, StatusKind::Hex, StatusKind::Polymorph, StatusKind::Bloodbound})
            u.st.remove(k);
}

}  // namespace em

// ================================================================ [U-478] switchable features (all OFF by default;
// a map / the lobby owner switches them on: MatchConfig::features)
namespace em {

std::int32_t World::buyback_cost(const Unit& u) const { return 200 + 40 * u.level; }

// Buyback: dead → pay and come back at once at the fountain; 5 min cooldown.
void World::dota_buyback(Unit& u) {
    if (!feature(kFeatBuyback)) return refuse(u, "buyback is off in this match");
    if (u.alive) return refuse(u, "you are alive");
    if (now_ms < u.buyback_ready_ms) return refuse(u, std::format("buyback ready in {} s", (u.buyback_ready_ms - now_ms + 999) / 1000));
    const std::int32_t cost = buyback_cost(u);
    if (u.gold < cost) return refuse(u, std::format("buyback costs {} gold", cost));
    u.gold -= cost;
    u.buyback_ready_ms = now_ms + 300'000;
    std::erase_if(companions, [&](const Companion& c) { return c.owner == u.id; });  // (no body fetching)
    respawn(u);  // [U-495] at once
}

// Glyph: the team's structures cannot be damaged for 5 s; 5 min cooldown (shared by the team).
void World::dota_glyph(Unit& u) {
    if (!feature(kFeatGlyph)) return refuse(u, "the glyph is off in this match");
    const std::size_t t = std::size_t(u.team) & 1;
    if (now_ms < glyph_ready[t]) return refuse(u, std::format("glyph ready in {} s", (glyph_ready[t] - now_ms + 999) / 1000));
    glyph_until[t] = now_ms + 5'000;
    glyph_ready[t] = now_ms + 300'000;
}

// Talents: one of two bonuses at levels 10 / 15 / 20 / 25 (kDefaultTalents or the champion's own).
void World::dota_talent(Unit& u, int tier, int side) {
    if (!feature(kFeatTalents) || tier < 0 || tier > 3 || side < 0 || side > 1) return;
    if (u.level < 10 + 5 * tier) return refuse(u, std::format("talent at level {}", 10 + 5 * tier));
    if (u.talents[std::size_t(tier)]) return;
    u.talents[std::size_t(tier)] = std::uint8_t(side + 1);
    recompute_stats(u);
}

// Courier: bought away from the shop → it arrives after the courier's trip (it waits while the bag is full).
void World::dota_courier_step(Unit& u) {
    for (std::size_t i = 0; i < u.courier.size();) {
        Unit::Delivery& dv = u.courier[i];
        if (dv.at_ms > now_ms || !u.alive) {
            ++i;
            continue;
        }
        const ItemDef& d = kItems[std::size_t(dv.item)];
        int slot = -1;
        if (d.group == ItemGroup::Boots) slot = u.items[kBootsSlot] < 0 ? kBootsSlot : -1;
        else if (d.group == ItemGroup::Special) slot = u.items[kSpecialSlot] < 0 ? kSpecialSlot : -1;
        else
            for (std::size_t s = 1; s <= 8 && slot < 0; ++s)
                if (u.items[s] < 0) slot = int(s);
        if (slot < 0) {  // full: try again in a second
            dv.at_ms = now_ms + 1'000;
            ++i;
            continue;
        }
        u.items[std::size_t(slot)] = dv.item;
        u.courier.erase(u.courier.begin() + std::ptrdiff_t(i));
        recompute_stats(u);
    }
}

// Neutral items: a jungle monster may drop one for its killer (tier by match time; a better tier replaces).
void World::dota_neutral_drop(Unit& killer, const Unit&) {
    if (!feature(kFeatNeutralItems) || killer.kind != UnitKind::Champion || random() % 100 >= 25) return;
    const int tier = int(std::min<std::int64_t>(4, 1 + now_ms / 600'000));
    std::vector<int> pick;
    for (std::size_t i = 0; i < kNeutralItems.size(); ++i)
        if (kNeutralItems[i].tier == tier) pick.push_back(int(i));
    if (pick.empty()) return;
    if (killer.neutral >= 0 && kNeutralItems[std::size_t(killer.neutral)].tier >= tier) return;
    killer.neutral = std::int8_t(pick[random() % pick.size()]);
    recompute_stats(killer);
}

std::int32_t World::true_sight_of(const Unit& u) const {
    if (u.kind == UnitKind::Turret) return 700;
    return std::max(u.stats.true_sight, u.tsight_until > now_ms ? u.tsight : 0);  // [U-614] a detection skill
}

// True sight: turrets (700) and units with true sight (wards / lanterns) of team t see invisible enemies near them.
bool World::true_sighted(Team t, const Unit& u) const {
    for (const Unit& o : units) {
        if (!o.alive || o.team != t) continue;
        const std::int64_t r = true_sight_of(o);
        if (r > 0 && dist2(o.ux(), o.uy(), u.ux(), u.uy()) <= r * r) return true;
    }
    return false;
}

}  // namespace em

// ================================================================ [U-614] the Dota-like section (each part behind its Mech)
namespace em {

bool World::keystone_on(const Unit& u, KeystoneId k) const { return has_keystone(u.loadout, k) && !u.st.has(StatusKind::Break); }

namespace {
// every skill a champion can have, in one fixed order (f returns true to stop)
template <class F> void each_skill(F&& f) {
    int i = 0;
    for (const SkillDef& s : q_options())
        if (f(&s, i++)) return;
    for (const SkillDef& s : specials())
        if (f(&s, i++)) return;
    for (const ChampionDef& c : champions()) {
        for (const SkillDef* s : {&c.p, &c.w, &c.e, &c.r, &c.t, &c.y, &c.q_own, &c.f_own, &c.g_own, &c.form[0], &c.form[1], &c.form[2], &c.form[3]})
            if (f(s, i++)) return;
        for (const ChampionDef::Combo& k : c.combos)  // ([U-641] every combination and combined ability's skill)
            if (f(&k.skill, i++)) return;
    }
}
}  // namespace
int skill_ref(const SkillDef* d) {
    int ref = -1;
    each_skill([&](const SkillDef* s, int i) { return s == d ? (ref = i, true) : false; });
    return ref;
}
const SkillDef* skill_by_ref(int ref) {
    const SkillDef* out = nullptr;
    each_skill([&](const SkillDef* s, int i) { return i == ref ? (out = s, true) : false; });
    return out;
}

// ---------------------------------------------------------------- skill stealing (Rubick-like; a Sylas-like ultimate steal
// is the same with steal 3 on the ultimate)
namespace {
constexpr std::int32_t kStealPickMs = 3'000;  // steal 2 / 3: the key pressed within this long picks the skill
constexpr std::int32_t kMulticastGapMs = 300;
// the key a stolen skill goes to: steal_to, else T, else Y (a key without its own skill), else the stealing skill's own key
std::size_t steal_key(const Unit& u, const SkillDef& by, std::size_t own) {
    if (by.steal_to == 9) return own;  // [U-614] this skill's own key (Sylas-like)
    if (by.steal_to >= 1 && by.steal_to < u.skill.size()) return by.steal_to;
    for (const Slot k : {Slot::T, Slot::Y}) {
        const SkillDef* mine = u.steal_slot == std::uint8_t(k) ? u.steal_keep : u.skill[std::size_t(k)];
        if (!mine || mine->kind == SkillKind::None) return std::size_t(k);
    }
    return own;
}
bool stealable(const SkillDef* s, const SkillDef& by) {
    return s && s->kind != SkillKind::None && s->kind != SkillKind::Passive && s->steal == 0 && (by.steal != 2 || !s->ultimate);
}
}  // namespace

void World::dota_steal(Unit& u, Unit& from, const SkillDef* skill, const SkillDef& by) {
    if (!stealable(skill, by)) return;
    dota_steal_end(u);  // the last stolen one goes back first (until replaced)
    const std::size_t own = slot_of(u, &by);
    if (own >= u.skill.size()) return;
    const std::size_t k = steal_key(u, by, own);
    u.steal_keep = u.skill[k], u.steal_keep_rank = u.ab[k].rank, u.steal_keep_cd = u.ab[k].cd_end_ms;
    u.skill[k] = skill;
    u.ab[k].rank = std::max<std::uint8_t>(1, u.ab[own].rank);  // the stealer's rank; ready at once, then the key's cooldown rules
    u.ab[k].mc = {}, u.ab[k].charges_used = 0, u.ab[k].cd_end_ms = now_ms;
    u.steal_slot = std::uint8_t(k), u.steal_until = by.steal_ms > 0 ? now_ms + by.steal_ms : 0, u.steal_once = by.steal_once;
    u.steal_pick_until = 0, u.steal_from = 0;
    add_feed(std::format("{} steals {} from {}", u.name, skill->name, from.name));
    recompute_stats(u);  // (the stolen skill's own passive stats)
}

void World::dota_steal_end(Unit& u) {
    if (!u.steal_slot) return;
    const std::size_t k = u.steal_slot;
    if (u.casting && u.cast.slot == k) u.casting = false, u.windup_end_ms = 0;
    if (u.mc_left && u.mc_slot == k) u.mc_left = 0;
    u.skill[k] = u.steal_keep, u.ab[k].rank = u.steal_keep_rank, u.ab[k].mc = {}, u.ab[k].cd_end_ms = u.steal_keep_cd;  // (its own cooldown ran on)
    u.steal_slot = 0, u.steal_until = 0, u.steal_once = false, u.steal_keep = nullptr;
    recompute_stats(u);
}

bool World::dota_steal_key(Unit& u, std::uint8_t slot) {
    if (u.steal_pick_until <= now_ms || !u.steal_def) return false;
    Unit* from = find(u.steal_from);
    if (!from || !from->alive || slot == 0 || slot >= from->skill.size()) return u.steal_pick_until = 0, false;
    const SkillDef* s = from->skill[slot];
    if (!stealable(s, *u.steal_def)) {
        refuse(u, s && s->ultimate ? "an ultimate cannot be taken with this skill" : "nothing to take on that key");
        return true;
    }
    dota_steal(u, *from, s, *u.steal_def);
    return true;
}

// ---------------------------------------------------------------- casts: what the stealers remember, multicast, immunity, attaching
bool World::dota_on_cast(Unit& u, const SkillDef& d, Slot slot, std::int32_t x, std::int32_t y, std::uint32_t target) {
    if (d.borrow != 3) u.last_cast = &d;  // ([U-614] a mimic is not "my last skill" itself)
    if (d.attach && allows(Mech::Attaching)) {
        AbilityRt& a = u.ab[std::size_t(slot)];
        if (u.attached_to) {  // cast again: off (then its cooldown runs)
            dota_attach_end(u);
            a.cd_end_ms = now_ms + resolved(u, slot).cooldown_ms;
            return true;
        }
        const std::int32_t range = std::int32_t(std::max<std::int64_t>(200, resolved(u, slot).range));
        const Unit* best = find(target);
        if (best && (best->team != u.team || best->kind != UnitKind::Champion || best == &u || !best->alive)) best = nullptr;
        const bool clicked = best != nullptr;  // a click on an ally: that one
        std::int64_t bd = std::int64_t(range) * range + 1;  // else the allied champion nearest the point, within reach
        for (const Unit& o : units)
            if (o.alive && o.id != u.id && o.team == u.team && o.kind == UnitKind::Champion && !o.attached_to &&
                dist2(o.ux(), o.uy(), u.ux(), u.uy()) <= std::int64_t(range + 100) * (range + 100))
                if (const std::int64_t dd = dist2(o.ux(), o.uy(), x, y); !clicked && dd < bd) bd = dd, best = &o;
        if (!best) {
            refuse(u, "no ally to attach to there");
            a.cd_end_ms = now_ms + 1'000;
            return true;
        }
        u.attached_to = best->id, u.attach_def = &d;
        u.attach_until = d.dur_ms > 0 ? now_ms + d.dur_ms : 0;
        a.cd_end_ms = now_ms + 1'000;  // (it can be cast again soon: that ends it)
        x = best->ux(), y = best->uy();  // the skill's own effect (a heal, a shield …) lands on them
        cast_skill(u, slot, x, y, best->id);
        return true;
    }
    if (d.immune_ms > 0 && allows(Mech::SpellImmunity)) dota_spell_immunity(u, d.immune_ms, d.immune_less_ms, d.immune_min_ms);
    if (allows(Mech::Multicast) && !u.mc_left) {  // the cast may come again (the skill's own chance + a passive's for all)
        std::int32_t pct = d.multicast_pct, most = d.multicast_max ? d.multicast_max : 3;
        if (const SkillDef* p = u.skill[std::size_t(Slot::P)]; p && p != &d && p->multicast_pct && !u.st.has(StatusKind::Break))
            pct += p->multicast_pct, most = std::max<std::int32_t>(most, p->multicast_max ? p->multicast_max : 3);
        int n = 0;
        while (pct > 0 && n < most && chance(std::int64_t(pct) * 100)) ++n;
        if (n > 0) {
            u.mc_left = std::uint8_t(n), u.mc_slot = std::uint8_t(slot), u.mc_def = &d, u.mc_next_ms = now_ms + kMulticastGapMs;
            u.mc_x = x, u.mc_y = y, u.mc_target = target;
            add_feed(std::format("{}: multicast x{}", u.name, n + 1));
        }
    }
    return false;
}

void World::dota_spell_immunity(Unit& u, std::int32_t ms, std::int32_t less_ms, std::int32_t min_ms) {
    ms = std::max(min_ms > 0 ? min_ms : 1, ms - less_ms * u.immune_uses);
    u.immune_uses = std::uint8_t(std::min(255, u.immune_uses + 1));
    u.immune_until = now_ms + ms;
    dota_dispel(u, false, true);                                       // a basic dispel as it starts
    u.st.add(StatusKind::DebuffImmune, u.immune_until, 0, u.id);     // no enemy debuffs (every group)
}

// ---------------------------------------------------------------- random damage and random effects
void World::dota_roll(const SkillDef& d, std::int32_t& dmg, std::int32_t& cc_ms) {
    if ((d.roll_lo <= 0 && d.roll_hi <= 0) || !allows(Mech::RandomRolls)) return;
    const std::int32_t lo = std::max<std::int32_t>(0, d.roll_lo), hi = std::max<std::int32_t>(lo, d.roll_hi);
    const std::int32_t pct = lo + std::int32_t(random() % std::uint32_t(hi - lo + 1));
    dmg = std::int32_t(std::int64_t(dmg) * pct / 100);
    if (d.roll_cc == 1) cc_ms = std::int32_t(std::int64_t(cc_ms) * pct / 100);
    if (d.roll_cc == 2) cc_ms = std::int32_t(std::int64_t(cc_ms) * (lo + hi - pct) / 100);
}

const SkillDef::Cond* World::dota_roll_row(const SkillDef& d) {
    std::int64_t total = 0;
    for (const SkillDef::Cond& c : d.conds)
        if (CondIf(c.what) == CondIf::Random) total += std::max(1, c.value);
    if (total == 0 || !allows(Mech::RandomRolls)) return nullptr;
    std::int64_t r = std::int64_t(random() % std::uint64_t(total));
    for (const SkillDef::Cond& c : d.conds)
        if (CondIf(c.what) == CondIf::Random && (r -= std::max(1, c.value)) < 0) return &c;
    return nullptr;
}

// ---------------------------------------------------------------- a skill hit on an enemy: stealing, mana burn
void World::dota_skill_hit(Unit& owner, Unit& o, const SkillDef& d) {
    if (d.steal && o.kind == UnitKind::Champion && owner.kind == UnitKind::Champion && allows(Mech::SkillStealing)) {
        if (d.steal == 1) dota_steal(owner, o, o.last_cast, d);
        else if (d.steal == 4) dota_steal(owner, o, o.skill[std::size_t(Slot::R)], d);  // [U-614] its ultimate at once
        else owner.steal_from = o.id, owner.steal_def = &d, owner.steal_pick_until = now_ms + kStealPickMs;
    }
    if (d.mana_burn > 0 && o.stats.resource == ResourceKind::Mana && o.res > 0 && allows(Mech::ManaBurn)) {
        const std::int32_t burned = std::min(o.res, d.mana_burn * 100);
        o.res -= burned;
        if (d.mana_burn_pct > 0) {
            const DmgTag keep = dmg_tag_;
            if (dmg_tag_.from == DmgFrom::Other) dmg_tag_ = {DmgFrom::Skill};
            deal_damage(&owner, o, std::int32_t(std::int64_t(burned) * d.mana_burn_pct / 10'000), d.sub, d.sub == SubElement::Physical, false);
            dmg_tag_ = keep;
        }
    }
}

// ---------------------------------------------------------------- attaching (also League-like: Yuumi / Io)
void World::dota_attach_end(Unit& u) {
    if (!u.attached_to) return;
    const SkillDef* d = u.attach_def;
    u.attached_to = 0, u.attach_def = nullptr, u.attach_until = 0;
    if (d && d->attach == 1) u.untargetable_until = now_ms, place_on_walkable(u);
}

void World::dota_share_heal(Unit& u, std::int64_t hundredths) {
    static bool sharing = false;  // (two units attached to each other share once)
    Unit* host = find(u.attached_to);
    if (sharing || !host || !host->alive || !u.attach_def || u.attach_def->attach_share <= 0 || hundredths <= 0) return;
    sharing = true;
    heal(*host, std::int32_t(hundredths * u.attach_def->attach_share / 100), &u);
    sharing = false;
}

// ---------------------------------------------------------------- an extra life (a Roshan-like aegis)
bool World::dota_aegis(Unit& dead) {
    if (dead.aegis_until <= now_ms || !allows(Mech::Aegis)) return false;
    dead.aegis_until = 0;
    dead.revive_mode = 2, dead.revive_hp = 100, dead.respawn_ms = now_ms + 5'000;
    dead.revive_x = dead.ux(), dead.revive_y = dead.uy();
    add_feed(std::format("{} uses the extra life", dead.name));
    return true;
}

// ---------------------------------------------------------------- wards: still, hidden units that see (skills with `ward`, ward items)
void World::place_ward(Unit& u, std::int32_t x, std::int32_t y, std::int32_t sight, std::int32_t true_sight, std::int32_t ms) {
    Unit m;
    m.kind = UnitKind::Minion, m.team = u.team, m.mtype = MinionType::Melee;
    m.master = u.id, m.expire_ms = now_ms + ms, m.ward = true;
    m.x = std::clamp(x, 0, kMapUnits - 1) * kSub, m.y = std::clamp(y, 0, kMapUnits - 1) * kSub;
    m.body = &kMinionBody, m.name = true_sight > 0 ? "Sentry Ward" : "Ward";
    m.stats.health.base = 20'000, m.stats.model_size = -5'000;
    m.stats.true_sight = true_sight;
    m.hp = m.stats.health.total();
    m.attack_range = 0, m.as100 = 0, m.sight = sight > 0 ? sight : 1'400, m.bounty = 50;
    m.auto_attack = false;
    m.st.add(StatusKind::Invisible, m.expire_ms, 0, u.id);  // hidden: true sight shows it
    place_on_walkable(m);
    units_pending_.push_back(std::move(m));
}

// ---------------------------------------------------------------- every tick
void World::step_dota() {
    const bool aura_tick = now_ms % 500 < std::int64_t(1'000 / cfg.tick_hz);
    for (Unit& u : units) {
        if (u.kind != UnitKind::Champion) continue;
        if (const bool b = u.alive && u.st.has(StatusKind::Break); b != u.broken) {  // Break began / ended: count the passives again
            u.broken = b;
            recompute_stats(u);
        }
        if (u.steal_slot && u.steal_until && u.steal_until <= now_ms) dota_steal_end(u);
        if (u.steal_pick_until && u.steal_pick_until <= now_ms) {  // nothing picked: its last cast skill
            u.steal_pick_until = 0;
            if (Unit* from = find(u.steal_from); from && from->alive && u.steal_def && u.alive) dota_steal(u, *from, from->last_cast, *u.steal_def);
        }
        if (u.mc_left && now_ms >= u.mc_next_ms) {  // multicast: the same cast again (no cost, no cooldown)
            if (u.alive && u.skill[u.mc_slot] == u.mc_def && u.st.can_cast() && !u.riding) {
                --u.mc_left;
                u.mc_next_ms = now_ms + kMulticastGapMs;
                cast_skill(u, Slot(u.mc_slot), u.mc_x, u.mc_y, u.mc_target);
            } else {
                u.mc_left = 0;
            }
        }
        if (u.attached_to) {
            Unit* h = find(u.attached_to);
            const SkillDef* d = u.attach_def;
            if (!u.alive || !h || !h->alive || !d || (u.attach_until && u.attach_until <= now_ms) || !allows(Mech::Attaching) ||
                (d->attach == 2 && dist2(h->ux(), h->uy(), u.ux(), u.uy()) > 4LL * d->attach_range * d->attach_range)) {
                dota_attach_end(u);
            } else if (d->attach == 1) {  // riding inside: carried, cannot be hit, only casts
                u.x = h->x, u.y = h->y;
                u.untargetable_until = std::max(u.untargetable_until, now_ms + 100), u.ghost_until = now_ms + 100;
                if (u.order.kind != OrderKind::Cast) u.order = {}, u.path.clear();
            } else if (dist2(h->ux(), h->uy(), u.ux(), u.uy()) > std::int64_t(d->attach_range) * d->attach_range) {  // the tether pulls me after them
                move_towards(u, h->x, h->y, move_speed_sub(u) * 3 / 2);
            }
        }
        if (aura_tick && u.alive && !u.broken && allows(Mech::Auras)) {  // auras: my stats for the allies around me
            auto give = [&](std::int32_t range, StatKey key, std::int32_t value, bool pct) {
                if (key == StatKey::Count || value == 0 || range <= 0) return;
                for (Unit& a : units)
                    if (a.alive && &a != &u && a.team == u.team && a.kind == UnitKind::Champion &&
                        dist2(a.ux(), a.uy(), u.ux(), u.uy()) <= std::int64_t(range) * range) {
                        const auto it = std::ranges::find_if(a.tstats, [&](const Unit::TimedStat& t) { return t.source == u.id && t.key == key && t.pct == pct && (t.value > 0) == (value > 0); });
                        if (it != a.tstats.end() && it->value != value) it->until = 0, step_timed_stats(a);  // (another rank: the old one goes)
                        add_timed_stat(a, key, value, pct, 1'000, 1, u.id);
                    }
            };
            for (std::size_t sl = 0; sl < u.skill.size(); ++sl)
                if (const SkillDef* k = u.skill[sl]; k && k->aura > 0 && (sl == std::size_t(Slot::P) || u.ab[sl].rank > 0))
                    for (const SkillDef::Learned& l : k->learned)
                        give(k->aura, l.key, l.base + l.per_rank * (std::max<std::int32_t>(1, u.ab[sl].rank) - 1), l.pct);
            for (const std::int16_t it : u.items)
                if (it >= 0 && kItems[std::size_t(it)].aura > 0)
                    for (const ItemDef::More& m : kItems[std::size_t(it)].more) give(kItems[std::size_t(it)].aura, m.key, m.value, m.pct);
        }
    }
}

}  // namespace em
