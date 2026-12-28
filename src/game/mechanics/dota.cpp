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
#include <limits>
#include <format>
#include <vector>

#include "game/content.hpp"
#include "game/champions/talents.hpp"  // [U-732]
#include "game/match/dota_rules.hpp"
#include "game/world.hpp"

namespace em {

// Attributes → stats (Dota 7.3x numbers): Strength +22 HP, +0.1 HP regen; Agility +1/6 armour (defence), +1 attack
// speed; Intelligence +12 mana, +0.05 mana regen, +0.1 % magic resistance; the primary attribute +1 attack per point
// (Universal: +0.7 per point of all three).
// [sec-dota] [U-693] the numbers per point are rules (dota.hp_per_str, agi_armour_div, int_mres1000: their patches' values), the old
// Attribute Bonus adds +2 to each per point (6.88), the 7.07 perks (dota.attr_perks), magic resistance of the points and of the items
// multiply (1 − (1 − a)(1 − b)), like every source of it in Dota
void World::dota_attributes(Stats& s, Unit& u, const ChampionDef& d) {
    using K = RuleKey;
    const std::int32_t lv = std::max(0, u.level - 1);
    const StatProfile b = stat_profile(d);  // [U-698] the attributes of the stat system on (ours: the champion's own written ones)
    s.strength += b.str + b.str_lvl * lv, s.agility += b.agi + b.agi_lvl * lv, s.intelligence += b.intel + b.int_lvl * lv;
    if (u.attr_bonus) s.strength += 200 * u.attr_bonus, s.agility += 200 * u.attr_bonus, s.intelligence += 200 * u.attr_bonus;  // [sec-dota]
    if (!allows(StatKey::Strength)) s.strength = 0;  // [U-591] a disallowed attribute gives nothing either
    if (!allows(StatKey::Agility)) s.agility = 0;
    if (!allows(StatKey::Intelligence)) s.intelligence = 0;
    if (s.strength + s.agility + s.intelligence == 0) return;
    s.health.bonus += s.strength * dota_rule(K::DotaHpPerStr);                  // 22 HP (2 200 hundredths) per point
    s.hp_regen += s.strength / 10;              // 0.1 / s per point
    s.defence.bonus += s.agility / std::max(1, dota_rule(K::DotaAgiArmourDiv));  // ≈ 1/6 armour per point
    s.attack_speed.bonus += s.agility;          // 1 attack speed (1 %) per point
    const bool perks = dota_rule(K::DotaAttrPerks) != 0;                        // 7.07: 0.15 % magic resistance per point
    const std::int64_t mres = std::int64_t(s.intelligence) * (perks ? 150 : dota_rule(K::DotaIntMres1000)) / 1'000;  // (hundredths of %)
    s.magic_resist = std::int32_t(10'000 - std::int64_t(10'000 - s.magic_resist) * (10'000 - std::min<std::int64_t>(mres, 10'000)) / 10'000);  // [sec-dota] multiply
    if (perks) {  // [sec-dota] [U-693] 7.07: strength 0.15 % status resistance and 0.7 % HP regeneration, agility 0.06 % move speed, intelligence 2 % mana regeneration
        s.tenacity += s.strength * 15 / 100;
        s.hp_regen += std::int32_t(std::int64_t(s.hp_regen) * s.strength * 7 / 1'000'000);
        s.move_speed.bonus += std::int32_t(std::int64_t(s.move_speed.base) * s.agility * 6 / 1'000'000);
        s.mana_regen += std::int32_t(std::int64_t(s.mana_regen) * s.intelligence * 2 / 10'000);
    }
    const std::int32_t primary = b.attr == 1 ? s.strength : b.attr == 2 ? s.agility : b.attr == 3 ? s.intelligence
                               : b.attr == 4 ? (s.strength + s.agility + s.intelligence) * 70 / 100 : 0;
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
                         StatusKind::Burn, StatusKind::Grievous, StatusKind::Break,
                         StatusKind::Cooling, StatusKind::Freezing, StatusKind::FreezingDamage, StatusKind::PlantRoot,  // [fin-bending] [U-59][U-614]
                         StatusKind::IceRoot, StatusKind::EarthRoot, StatusKind::MetalRoot, StatusKind::Bleed})
        u.st.remove(k);
    if (strong)
        for (StatusKind k : {StatusKind::Stun, StatusKind::Airborne, StatusKind::Frozen, StatusKind::Fear, StatusKind::Subdue, StatusKind::Hex, StatusKind::Polymorph, StatusKind::Bloodbound})
            u.st.remove(k);
}

}  // namespace em

// ================================================================ [U-478] switchable features (all OFF by default;
// a map / the lobby owner switches them on: MatchConfig::features)
namespace em {

// Buyback: dead → pay and come back at once at the fountain; 5 min cooldown ([sec-dota] Dota-like: rule dota.buyback_cd_s; the cost:
// buyback_cost in dota_economy.cpp).
void World::dota_buyback(Unit& u) {
    if (!feature(kFeatBuyback)) return refuse(u, "buyback is off in this match");
    if (u.alive) return refuse(u, "you are alive");
    if (now_ms < u.buyback_ready_ms) return refuse(u, std::format("buyback ready in {} s", (u.buyback_ready_ms - now_ms + 999) / 1000));
    const std::int32_t cost = buyback_cost(u);
    if (u.gold < cost) return refuse(u, std::format("buyback costs {} gold", cost));
    u.gold -= cost;
    ++uses.buybacks;  // [U-695]
    u.buyback_ready_ms = now_ms + (allows(Mech::DotaEconomy) ? std::int64_t(dota_rule(RuleKey::DotaBuybackCdS)) * 1'000 : 300'000);
    std::erase_if(companions, [&](const Companion& c) { return c.owner == u.id; });  // (no body fetching)
    respawn(u);  // [U-495] at once
}

// Glyph: the team's structures cannot be damaged for 5 s; 5 min cooldown (shared by the team). [sec-dota] the numbers: rules dota.glyph_*
// (7 s since 7.23); it is refreshed once (dota_world.cpp); turrets hit several targets meanwhile (structures.cpp)
void World::dota_glyph(Unit& u) {
    if (!feature(kFeatGlyph)) return refuse(u, "the glyph is off in this match");
    const std::size_t t = team_slot(u.team);
    if (now_ms < glyph_until[t]) return refuse(u, "the glyph is already up");  // ([sec-dota] two charges since 7.42: not both at once)
    if (!use_charge(glyph_n[t], glyph_ready[t], dota_rule(RuleKey::DotaGlyphCharges), std::int64_t(dota_rule(RuleKey::DotaGlyphCdS)) * 1'000))
        return refuse(u, std::format("glyph ready in {} s", (glyph_ready[t] - now_ms + 999) / 1000));
    glyph_until[t] = now_ms + dota_rule(RuleKey::DotaGlyphMs);
    ++uses.glyphs;  // [U-695]
}

// Talents: one of two at levels 10 / 15 / 20 / 25 (the champion's own or the made ones). [U-732] the full tree (champions/talents.hpp):
// the levels and the price in skill points are rules, from talent.late_level the other side of a tier too; a talent that changes a skill
// puts the changed skill on its key (where the key holds its own skill, or where that waits: a scepter, a form, a stolen / lent skill)
void World::dota_talent(Unit& u, int tier, int side) {
    if (!feature(kFeatTalents)) return refuse(u, "talents are off in this match");
    if (u.kind != UnitKind::Champion) return;
    if (const std::string why = talent_refusal(u.talents, u.level, u.skill_points, tier, side, u.champ); !why.empty()) return refuse(u, why);
    std::array<const SkillDef*, kSkillSlots> was{};
    for (std::size_t sl = 0; sl < was.size(); ++sl) was[sl] = own_skill(u, sl);
    u.talents[std::size_t(tier)] = std::uint8_t(u.talents[std::size_t(tier)] | (1u << side));
    u.skill_points -= talent_cost(u.champ);
    ++uses.talents;  // [U-695]
    recompute_stats(u);
    for (std::size_t sl = 0; sl < was.size(); ++sl) {
        const SkillDef* now = own_skill(u, sl);
        if (!was[sl] || now == was[sl]) continue;
        for (const SkillDef** p : {&u.skill[sl], &u.scepter_keep, &u.steal_keep, &u.lent[sl].keep})
            if (*p == was[sl] && (p != &u.scepter_keep || u.scepter_slot == sl) && (p != &u.steal_keep || u.steal_slot == sl)) *p = now;
        if (sl >= std::size_t(Slot::Q) && sl <= std::size_t(Slot::R) && u.form_keep[sl - std::size_t(Slot::Q)] == was[sl]) u.form_keep[sl - std::size_t(Slot::Q)] = now;
    }
}

std::uint8_t World::talent_picks(const Unit& u) const { return feature(kFeatTalents) ? talent_bits(u.talents) : 0; }

// [U-732] a bot takes every talent it may now: the side that fits its class (bot_talent_side), from the late level the other sides too
void World::bot_talents(Unit& u) {
    if (!u.bot || u.kind != UnitKind::Champion || !feature(kFeatTalents)) return;
    for (int tier = 0; tier < kTalentTiers; ++tier) {
        const std::uint8_t have = u.talents[std::size_t(tier)];
        const int side = have == 1 ? 1 : have == 2 ? 0 : bot_talent_side(u.champ, tier);
        if (have != 3 && talent_refusal(u.talents, u.level, u.skill_points, tier, side, u.champ).empty()) dota_talent(u, tier, side);
    }
}

// Neutral items: a jungle monster may drop one for its killer (tier by match time; a better tier replaces).
// [U-657] Dota-like (item dropping allowed): the Dota-like neutral items, 5 tiers (from 5, 15, 25, 35, 60 min), each tier at most
// 4 drops per team; it falls on the ground where the monster died — anyone may take it (the neutral slot: the old one drops)
// [sec-dota] D5: ONE drop for both: rule dota.neutral_mode says where it goes (the slot or the ground; 0 = the ground where item
// dropping is allowed), dota.neutral_era how it is earned: 0 a flat 25 % chance, 1 the 7.23 drops (10 % halved after every drop of the
// tier, each item once per team) [F 7.23], 2 tokens (a 7.23 drop is an offer of up to 4 items of the tier to pick from), 3 Spirit
// Stones (no drops: monsters give stones, enough of them buy an offer, dota_economy.cpp) [M]; dota.neutral_items 0: none (before 7.23)
// [U-695] D5: the neutral item tier now — Dota-like: from 5 / 15 / 25 / 35 / 60 min (7.23 [F]); the core set: one more every 10 min, 1 … 4
int World::neutral_tier(bool dota) const {
    if (!dota) return int(std::min<std::int64_t>(4, 1 + now_ms / 600'000));
    static constexpr std::int64_t kTierFrom[] = {300'000, 900'000, 1'500'000, 2'100'000, 3'600'000};
    int tier = 0;
    while (tier < 5 && now_ms >= kTierFrom[tier]) ++tier;
    return tier;
}

void World::dota_neutral_drop(Unit& killer, const Unit& monster) {
    if (!feature(kFeatNeutralItems) || killer.kind != UnitKind::Champion || !dota_rule(RuleKey::DotaNeutralItems)) return;
    const bool dota = allows(Mech::ItemDropping);  // (the item list: the Dota-like set where its section is on)
    const std::int32_t era = dota ? dota_rule(RuleKey::DotaNeutralEra) : 0, mode = dota_rule(RuleKey::DotaNeutralMode);
    const bool ground = mode == 2 || (mode == 0 && dota);
    if (era == 3) return;
    const int tier = neutral_tier(dota);
    if (tier == 0) return;
    const std::size_t t = team_slot(killer.team), ti = std::size_t(tier - 1);
    if (dota && neutral_drops[t][ti] >= 4) return;
    if (!chance(era == 0 ? 2'500 : std::int64_t(1'000) >> neutral_drops[t][ti])) return;
    const std::size_t first = dota ? kNeutralItems.size() : 0, last = dota ? neutral_items().size() : kNeutralItems.size();
    std::vector<int> pick;
    for (std::size_t i = first; i < last; ++i)
        if (neutral_items()[i].tier == tier && neutral_available(i) && (era == 0 || !((neutral_got[t][i / 64] >> (i % 64)) & 1))) pick.push_back(int(i));
    if (pick.empty()) return;
    if (dota) ++neutral_drops[t][ti];
    if (era != 2) ++uses.neutral_items;  // [U-695] (an offer counts when it is taken: neutral_pick)
    if (era == 2) {  // a token: the killer picks one of up to 4 (CmdKind::NeutralPick)
        neutral_offer(killer, tier);
        add_feed(std::format("A tier {} neutral item drops for {}", tier, killer.name));
        return;
    }
    const int it = pick[random() % pick.size()];
    if (era >= 1) neutral_got[t][std::size_t(it) / 64] |= 1ull << (std::size_t(it) % 64);
    if (ground) {
        drop_pickup(1, std::int16_t(it), 0, monster.ux(), monster.uy());
        pickups.back().owner = killer.id;  // [sec-dota] (its team sees it through the fog until taken)
        add_feed(std::format("A tier {} neutral item drops for {}", tier, killer.name));
        return;
    }
    if (killer.neutral >= 0 && neutral_items()[std::size_t(killer.neutral)].tier >= tier) return;
    killer.neutral = std::int8_t(it);
    recompute_stats(killer);
}

// ([sec-vision] true sight (true_sight_of, true_sighted) is every section's: mechanics/stealth.cpp)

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
        for (const SkillDef* s : {&c.p, &c.w, &c.e, &c.r, &c.t, &c.y, &c.q_own, &c.f_own, &c.g_own, &c.form[0], &c.form[1], &c.form[2], &c.form[3],
                                  &c.evolved[0], &c.evolved[1], &c.evolved[2], &c.evolved[3]})  // ([fin-kits] evolved skills)
            if (f(s, i++)) return;
        for (const ChampionDef::Combo& k : c.combos)  // ([U-641] every combination and combined ability's skill)
            if (f(&k.skill, i++)) return;
    }
    for (const ChampionDef& c : champions())  // [U-734] the parts of skills: after all the others (the numbers above stay)
        for (const SkillDef& s : c.parts)
            if (f(&s, i++)) return;
    for (const ChampionDef& c : champions())  // [U-734] the 2nd and 3rd evolutions
        for (const SkillDef& s : c.evolved_more)
            if (f(&s, i++)) return;
}
}  // namespace
int skill_ref(const SkillDef* d) {
    int ref = -1;
    each_skill([&](const SkillDef* s, int i) { return s == d ? (ref = i, true) : false; });
    if (ref < 0 && d && !d->name.empty())  // [U-680] [fin-aspects] a skill changed by aspects (a kept copy): the skill it came from
        each_skill([&](const SkillDef* s, int i) { return s->name == d->name ? (ref = i, true) : false; });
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
    if (d.borrow != 3 && d.borrow != 4) u.last_cast = &d;  // ([U-614] a mimic is not "my last skill" itself; [avl-b4] nor one of what I saw)
    if (u.kind == UnitKind::Champion && allows(Mech::ItemRules))  // [U-657] wands of the enemies around fill up
        for (Unit& o : units)
            if (o.alive && o.kind == UnitKind::Champion && o.team != u.team && dist2(o.ux(), o.uy(), u.ux(), u.uy()) <= 1'200LL * 1'200)
                if (const int s = item_with_passive(o, ItemPassive::WandCharges); s >= 0)
                    o.item_charges[std::size_t(s)] = std::uint8_t(std::min<std::int32_t>(kItems[std::size_t(o.items[std::size_t(s)])].pv, o.item_charges[std::size_t(s)] + 1));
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
    dead.revive_mode = 2, dead.revive_hp = 100, dead.respawn_ms = now_ms + dota_rule(RuleKey::DotaAegisReviveMs);  // ([sec-dota] 5 s)
    dead.revive_x = dead.ux(), dead.revive_y = dead.uy();
    add_feed(std::format("{} uses the extra life", dead.name));
    return true;
}

// ([sec-vision] wards (place_ward) are every section's, with one definition: mechanics/stealth.cpp, core/ward_rules.hpp)

// ---------------------------------------------------------------- every tick
void World::step_dota() {
    const bool aura_tick = now_ms % 500 < std::int64_t(1'000 / cfg.tick_hz);
    for (Unit& u : units) {
        if (u.kind != UnitKind::Champion) continue;
        step_dota_economy(u);  // [sec-dota] the backpack's cooldowns, Spirit Stones (dota_economy.cpp)
        if (u.st.has(StatusKind::Leash) && dist2(u.ux(), u.uy(), u.leash_x, u.leash_y) > std::int64_t(u.st.value(StatusKind::Leash)) * u.st.value(StatusKind::Leash)) {
            const std::int64_t r = std::max(1, u.st.value(StatusKind::Leash)), d = std::max<std::int64_t>(1, isqrt(dist2(u.ux(), u.uy(), u.leash_x, u.leash_y)));
            u.x = (u.leash_x + std::int32_t((u.ux() - u.leash_x) * r / d)) * kSub, u.y = (u.leash_y + std::int32_t((u.uy() - u.leash_y) * r / d)) * kSub;  // [sec-dota] held on the leash
        }
        if (const bool b = u.alive && u.st.has(StatusKind::Break); b != u.broken) {  // Break began / ended: count the passives again
            u.broken = b;
            recompute_stats(u);
        }
        if (u.pick_id) {  // [U-657] walking to a thing on the ground: taken when near (another order cancels it)
            const auto it = std::ranges::find(pickups, u.pick_id, &Pickup::id);
            if (it == pickups.end() || u.order.kind != OrderKind::Move || u.order.x != it->x || u.order.y != it->y) u.pick_id = 0;
            else if (dist2(it->x, it->y, u.ux(), u.uy()) <= 1LL * (kPickupReach + 40) * (kPickupReach + 40)) dota_pick_up(u, u.pick_id);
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
            // ([U-739] by the skill's / item's stacking rule, table kStackAura: the usual — every unit's aura adds up)
            auto give = [&](std::int32_t range, StatKey key, std::int32_t value, bool pct, const StackRule& rule) {
                if (key == StatKey::Count || value == 0 || range <= 0) return;
                for (Unit& a : units)
                    if (a.alive && &a != &u && a.team == u.team && a.kind == UnitKind::Champion &&
                        dist2(a.ux(), a.uy(), u.ux(), u.uy()) <= std::int64_t(range) * range) {
                        const auto it = std::ranges::find_if(a.tstats, [&](const Unit::TimedStat& t) { return t.source == u.id && t.key == key && t.pct == pct && (t.value > 0) == (value > 0); });
                        if (it != a.tstats.end() && it->value != value) it->until = 0, step_timed_stats(a);  // (another rank: the old one goes)
                        add_timed_stat(a, key, value, pct, 1'000, 1, u.id, rule, kStackAura);
                    }
            };
            for (std::size_t sl = 0; sl < u.skill.size(); ++sl)
                if (const SkillDef* k = u.skill[sl]; k && k->aura > 0 && (sl == std::size_t(Slot::P) || u.ab[sl].rank > 0))
                    for (const SkillDef::Learned& l : k->learned)
                        give(k->aura, l.key, l.base + l.per_rank * (std::max<std::int32_t>(1, u.ab[sl].rank) - 1), l.pct, status_rule(*k));
            for (std::size_t slot = 0; slot < u.items.size(); ++slot)
                if (const auto it = u.items[slot]; item_equipped(u, slot) && kItems[std::size_t(it)].aura > 0)
                    for (const ItemDef::More& m : kItems[std::size_t(it)].more) give(kItems[std::size_t(it)].aura, m.key, m.value, m.pct, item_rule(kItems[std::size_t(it)]));
        }
    }
}

}  // namespace em

// ================================================================ [U-656][U-657] worker items-dota: the Dota-like shop (secret shops,
// the stash and couriers, charged and stacked items), things on the ground (dropped items, neutral items, runes) and the Dota-like
// item actives / passives / stacking rules. Each part behind its Mech; the items themselves: core/items_dota.hpp.
#include "game/skills/item_skills.hpp"

namespace em {

const SkillDef* item_skill(std::string_view name) {
    if (name.empty()) return nullptr;
    for (const SkillDef& s : data::kItemSkills)
        if (s.name == name) return &s;
    return nullptr;
}

namespace {
constexpr std::int64_t sq(std::int64_t v) { return v * v; }
std::pair<std::int32_t, std::int32_t> mid(CellPt c) { return {c.first * kCellUnits + kCellUnits / 2, c.second * kCellUnits + kCellUnits / 2}; }
// every spot of a map list and its mirror (the other team's side)
std::vector<CellPt> both_sides(const std::vector<CellPt>& v) {
    std::vector<CellPt> out;
    for (const CellPt& c : v) out.push_back(c), out.push_back(mirror(c));
    return out;
}
constexpr bool power_rune(RuneKind k) { return k <= RuneKind::Shield; }
}  // namespace

bool World::in_secret_shop(const Unit& u) const {
    if (!allows(Mech::SecretShop)) return false;
    for (const CellPt& c : both_sides(cur_map().secret_shops))
        if (const auto [x, y] = mid(c); dist2(u.ux(), u.uy(), x, y) <= sq(kSecretShopRange)) return true;
    return false;
}

// ---------------------------------------------------------------- the bag, charges, the stash
int World::bag_slot(const Bag& bag, const ItemDef& d) {
    if (d.group == ItemGroup::Boots) return bag[kBootsSlot] < 0 ? kBootsSlot : -1;
    if (d.group == ItemGroup::Special) return bag[kSpecialSlot] < 0 ? kSpecialSlot : -1;
    if (dota_tp_slot(d) && bag[kSpecialSlot] < 0) return kSpecialSlot;
    for (int s = 1; s < dota_bag_end(d); ++s)
        if (bag[std::size_t(s)] < 0) return s;
    return -1;
}

void World::put_in_bag(Unit& u, int slot, std::int16_t item, std::uint8_t charges) {
    if (item >= 0 && (std::size_t(item) >= kItems.size() || !league_inventory_item(kItems[std::size_t(item)]))) return;
    const std::size_t s = std::size_t(slot);
    u.bag_ready[s] = 0;
    u.items[s] = item, u.item_charges[s] = charges, u.item_state[s] = 0, u.item_impact[s] = 0, u.bought_ms[s] = 0;  // ([U-745] buy() sets it)
}

bool World::stack_charges(Unit& u, int item, int count) {
    const ItemDef& d = kItems[std::size_t(item)];
    if (!d.charges || count == 0) return false;
    // [U-692] Only purchases add a bundle. Ground stacks and gifts carry the actual count.
    if (count < 0) count = d.charges;
    for (std::size_t s = 0; s < u.items.size(); ++s)
        if (u.items[s] == item && count <= 255 - u.item_charges[s]) {
            u.item_charges[s] = std::uint8_t(u.item_charges[s] + count);
            return true;
        }
    return false;
}

bool World::to_stash(Unit& u, int item) {
    const ItemDef& d = kItems[std::size_t(item)];
    for (std::size_t s = 0; s < u.stash.size(); ++s)
        if (d.charges && u.stash[s] == item && d.charges <= 255 - u.stash_charges[s])
            return u.stash_charges[s] = std::uint8_t(u.stash_charges[s] + d.charges), true;
    for (std::size_t s = 0; s < u.stash.size(); ++s)
        if (u.stash[s] < 0) {
            u.stash[s] = std::int16_t(item), u.stash_charges[s] = d.charges;  // (a courier waiting at home brings it: step_couriers)
            return true;
        }
    return false;
}

// ---------------------------------------------------------------- couriers: one per champion, flying from the stash to its owner
void World::dota_courier_cmd(Unit& u, std::uint8_t what) {
    if (!feature(kFeatCourier)) return refuse(u, "the courier is off in this match");
    Courier* c = nullptr;
    for (Courier& k : couriers)  // ([sec-dota] [U-693] the old team courier serves any teammate: the last one who asked)
        if (k.owner == u.id || (team_courier() && find(k.owner) && find(k.owner)->team == u.team)) c = &k;
    if (!c) return refuse(u, team_courier() ? "your team has no courier yet (buy the Messenger Hawk)" : "you have no courier");
    if (team_courier() && what == 0) c->to = u.id;
    if (c->dead_until > now_ms) return refuse(u, std::format("your courier was killed: back in {} s", (c->dead_until - now_ms + 999) / 1000));  // [fin-sections]
    if (what == 0) {  // bring the stash (and what it carries) to me
        const bool stash = std::ranges::any_of(u.stash, [](std::int16_t i) { return i >= 0; });
        if (!stash && std::ranges::all_of(c->carry, [](std::int16_t i) { return i < 0; })) return refuse(u, "the courier has nothing to bring");
        c->state = stash ? 3 : 1;
        ++uses.courier_calls;  // [U-695]
    } else if (what == 1) {
        c->state = 2;
    } else if (what == 2) {
        const bool lv = allows(Mech::CourierLevels);  // [sec-dota] [U-692] from its level, its own numbers (rules dota.courier_burst_*)
        if (lv && courier_level(*c) < dota_rule(RuleKey::DotaCourierBurstLevel))
            return refuse(u, std::format("the courier's speed burst comes at level {}", dota_rule(RuleKey::DotaCourierBurstLevel)));
        if (now_ms < c->burst_ready) return refuse(u, std::format("courier burst ready in {} s", (c->burst_ready - now_ms + 999) / 1000));
        c->burst_until = now_ms + (lv ? dota_rule(RuleKey::DotaCourierBurstMs) : 5'000);
        c->burst_ready = now_ms + (lv ? std::int64_t(dota_rule(RuleKey::DotaCourierBurstCdS)) * 1'000 : 60'000);
    } else if (what == 3 && allows(Mech::CourierLevels)) {  // [sec-dota] its shield: nothing hurts it for a moment
        if (courier_level(*c) < dota_rule(RuleKey::DotaCourierShieldLevel))
            return refuse(u, std::format("the courier's shield comes at level {}", dota_rule(RuleKey::DotaCourierShieldLevel)));
        if (now_ms < c->shield_ready) return refuse(u, std::format("courier shield ready in {} s", (c->shield_ready - now_ms + 999) / 1000));
        c->shield_until = now_ms + dota_rule(RuleKey::DotaCourierShieldMs);
        c->shield_ready = now_ms + std::int64_t(dota_rule(RuleKey::DotaCourierShieldCdS)) * 1'000;
    }
}

// [sec-dota] [U-692][U-693] the courier's level: its owner's (the old team courier: the best of its team's levels)
int World::courier_level(const Courier& c) const {
    const Unit* o = find(c.owner);
    if (!o) return 1;
    int lv = o->level;
    if (team_courier())
        for (const Unit& u : units)
            if (u.kind == UnitKind::Champion && u.team == o->team) lv = std::max(lv, int(u.level));
    return lv;
}
bool World::team_courier() const { return allows(Mech::CourierLevels) && dota_rule(RuleKey::DotaCourierMode) == 1; }

void World::step_couriers() {
    if (!feature(kFeatCourier)) return couriers.clear();
    const bool team = team_courier();  // ([sec-dota] [U-693] the old team courier: one per team, bought (or there from the start when free))
    for (const Unit& u : units)
        if (u.kind == UnitKind::Champion && !u.master && std::ranges::none_of(couriers, [&](const Courier& c) { return c.owner == u.id; }) &&
            (!team || (dota_rule(RuleKey::DotaCourierCost) == 0 && std::ranges::none_of(couriers, [&](const Courier& c) { const Unit* o = find(c.owner); return o && o->team == u.team; })))) {
            const auto [fx_, fy_] = fountain(u.team);
            couriers.push_back({u.id, fx_, fy_});
        }
    for (Courier& c : couriers) {
        Unit* o = find(team && c.to ? c.to : c.owner);  // ([sec-dota] the team courier: whom it serves now)
        if (!o) continue;
        courier_body(c, *o);  // [fin-sections] its body (a unit that can be killed): made, followed, killed
        if (c.dead_until > now_ms) continue;
        const auto [fx_, fy_] = fountain(o->team);
        const bool home = dist2(c.x, c.y, fx_, fy_) <= sq(250);
        // waiting at home: it brings the stash ([final-sim] and what it still carries: items it took home when I died stayed in it for good)
        if (home && c.state == 0 && o->alive &&
            (std::ranges::any_of(o->stash, [](std::int16_t i) { return i >= 0; }) || std::ranges::any_of(c.carry, [](std::int16_t i) { return i >= 0; })))
            c.state = 3;
        if (home && (c.state == 2 || c.state == 3)) {  // at the fountain: it takes the stash
            for (std::size_t s = 0; s < o->stash.size(); ++s)
                for (std::size_t k = 0; k < c.carry.size() && o->stash[s] >= 0; ++k)
                    if (c.carry[k] < 0) c.carry[k] = o->stash[s], c.carry_charges[k] = o->stash_charges[s], o->stash[s] = -1;
            c.state = c.state == 3 ? 1 : 0;
        }
        if (c.state == 1 && !o->alive) c.state = 2;
        if (c.state == 0) continue;
        std::int32_t tx = fx_, ty = fy_;
        if (c.state == 1) tx = o->ux(), ty = o->uy();
        std::int64_t speed = kCourierSpeed * (c.burst_until > now_ms ? 2 : 1);
        if (allows(Mech::CourierLevels)) {  // [sec-dota] [U-692][U-693] walking, then flying (by level / from a time), a burst of +50 % [F 7.23]
            using K = RuleKey;
            const bool fly = dota_rule(K::DotaCourierFlyS) > 0 ? now_ms >= std::int64_t(dota_rule(K::DotaCourierFlyS)) * 1'000
                                                              : dota_rule(K::DotaCourierFlyLevel) > 0 && courier_level(c) >= dota_rule(K::DotaCourierFlyLevel);
            speed = dota_rule(fly ? K::DotaCourierFlySpeed : K::DotaCourierSpeed) * (c.burst_until > now_ms ? 3 : 2) / 2;
        }
        const std::int64_t step = std::max<std::int64_t>(1, speed / std::int64_t(cfg.tick_hz));
        const std::int64_t d = isqrt(dist2(c.x, c.y, tx, ty));
        if (d <= step) c.x = tx, c.y = ty;
        else c.x += std::int32_t((tx - c.x) * step / d), c.y += std::int32_t((ty - c.y) * step / d);
        if (c.state == 1 && dist2(c.x, c.y, o->ux(), o->uy()) <= sq(250)) {  // next to its owner: what fits goes into the bag
            bool left = false;
            for (std::size_t k = 0; k < c.carry.size(); ++k) {
                if (c.carry[k] < 0) continue;
                const int item = c.carry[k];
                if (stack_charges(*o, item, c.carry_charges[k])) {
                    c.carry[k] = -1;
                    continue;
                }
                const int slot = bag_slot(o->items, kItems[std::size_t(item)]);
                if (slot < 0) {
                    left = true;
                    continue;
                }
                put_in_bag(*o, slot, std::int16_t(item), c.carry_charges[k]);
                c.carry[k] = -1;
            }
            recompute_stats(*o);
            if (!left) c.state = 2;  // (a full bag: it waits beside me)
        }
    }
}

// ---------------------------------------------------------------- things on the ground: dropped items, neutral items, runes
void World::drop_pickup(std::uint8_t kind, std::int16_t what, std::uint8_t charges, std::int32_t x, std::int32_t y) {
    pickups.push_back({next_pickup_id++, kind, what, charges, 0, std::clamp(x, 0, kMapUnits - 1), std::clamp(y, 0, kMapUnits - 1), now_ms});
}

void World::dota_drop_item(Unit& u, int slot, std::int32_t x, std::int32_t y, std::uint32_t ally) {
    if (!allows(Mech::ItemDropping)) return refuse(u, "items cannot be dropped in this match");
    if (const std::int64_t d = isqrt(dist2(x, y, u.ux(), u.uy())); d > kPickupReach)  // at most this far from me
        x = u.ux() + std::int32_t((x - u.ux()) * kPickupReach / d), y = u.uy() + std::int32_t((y - u.uy()) * kPickupReach / d);
    if (slot == kItemSlots) {  // the neutral item
        if (u.neutral < 0) return;
        drop_pickup(1, u.neutral, 0, x, y);
        u.neutral = -1;
        return recompute_stats(u);
    }
    if (slot < 0 || slot >= kItemSlots || u.items[std::size_t(slot)] < 0) return;
    const ItemDef& d = kItems[std::size_t(u.items[std::size_t(slot)])];
    if (d.drop == 1) return refuse(u, "this item cannot be dropped");
    // [U-692] Alt + item on a teammate hands over one supply. A refused gift stays with the giver.
    if (ally) {
        Unit* a = find(ally);
        const auto s = std::size_t(slot);
        if (!dota_shareable(d) || !u.alive || !a || a == &u || a->kind != UnitKind::Champion || !a->alive || a->master || a->team != u.team ||
            dist2(u.ux(), u.uy(), a->ux(), a->uy()) > sq(400) || !u.item_charges[s] || u.item_cd_ms[s] > now_ms || u.bag_ready[s] > now_ms)
            return refuse(u, "cannot give that item to this ally");
        if (const auto why = carry_limit(*a, u.items[s], {}); !why.empty()) return refuse(u, why);
        if (!stack_charges(*a, u.items[s], 1)) {
            const int dest = bag_slot(a->items, d);
            if (dest < 0) return refuse(u, "their bag is full");
            put_in_bag(*a, dest, u.items[s], 1);
        }
        u.shop_log.clear(), a->shop_log.clear();
        u.bought_ms[s] = 0;
        if (--u.item_charges[s] == 0) put_in_bag(u, slot, -1, 0);
        recompute_stats(*a);
        return recompute_stats(u);
    }
    drop_pickup(0, u.items[std::size_t(slot)], u.item_charges[std::size_t(slot)], x, y);
    put_in_bag(u, slot, -1, 0);
    recompute_stats(u);
}

void World::dota_pick_up(Unit& u, std::uint32_t id) {
    const auto it = std::ranges::find(pickups, id, &Pickup::id);
    if (it == pickups.end() || !u.alive || u.kind != UnitKind::Champion || it->kind > 2) return;  // ([U-695] items, neutral items, runes only)
    if (league_combat() && (it->kind != 0 || it->what < 0 || std::size_t(it->what) >= kItems.size() ||
                            !league_inventory_item(kItems[std::size_t(it->what)]))) return;
    if (dist2(it->x, it->y, u.ux(), u.uy()) > sq(kPickupReach + 40)) {  // walk there first
        u.order = {OrderKind::Move, 0, it->x, it->y};
        path_to(u, it->x, it->y);
        u.pick_id = id;
        return;
    }
    const Pickup p = *it;
    u.pick_id = 0;
    if (p.kind == 2) {
        pickups.erase(it);
        return take_rune(u, RuneKind(p.what));
    }
    if (p.kind == 1) {  // a neutral item: mine (if any) drops in its place
        pickups.erase(it);
        if (u.neutral >= 0) drop_pickup(1, u.neutral, 0, u.ux(), u.uy());
        u.neutral = std::int8_t(p.what);
        return recompute_stats(u);
    }
    if (kItems[std::size_t(p.what)].aegis) {  // [sec-dota] [U-692] the Spirit Cloak of Rebirth: an extra life (anyone may snatch it)
        pickups.erase(it);
        const std::int32_t s = dota_rule(RuleKey::DotaAegisS);
        u.aegis_until = s > 0 ? now_ms + std::int64_t(s) * 1'000 : std::numeric_limits<std::int64_t>::max() / 4;
        add_feed(std::format("{} takes the {}", u.name, kItems[std::size_t(p.what)].name));
        return;
    }
    if (const std::string why = carry_limit(u, p.what, {}); !why.empty()) return refuse(u, why);  // [final-sim] (one mythic, one of a kind)
    if (!stack_charges(u, p.what, p.charges)) {
        const int slot = bag_slot(u.items, kItems[std::size_t(p.what)]);
        if (slot < 0) return refuse(u, "no room in your bag");
        put_in_bag(u, slot, p.what, p.charges);
    }
    pickups.erase(std::ranges::find(pickups, id, &Pickup::id));
    recompute_stats(u);
}

// [sec-dota] [U-692] the next power rune: from 7.33 none comes again before every kind came once (and a new cycle never starts with the
// last one) [F 7.33]; a finished cycle counts (the haste / invisibility runes grow with it, 7.35); a kind whose rule is 0 never comes
RuneKind World::next_power_rune() {
    const auto kinds = [&](unsigned skip) {  // the kinds not in `skip` (bits); the shield rune only where its rule allows it
        std::vector<RuneKind> v;
        for (int k = 0; k <= int(RuneKind::Shield); ++k)
            if (!((skip >> k) & 1) && (RuneKind(k) != RuneKind::Shield || dota_rule(RuleKey::DotaRuneShieldPct))) v.push_back(RuneKind(k));
        return v;
    };
    if (!dota_rule(RuleKey::DotaRuneBag)) {
        const auto all = kinds(0);
        return all[random() % all.size()];
    }
    unsigned drawn = rune_bag_ & 0xFF;
    const unsigned last = rune_bag_ >> 8;  // (1 + the last kind drawn; 0 = none yet)
    auto left = kinds(drawn);
    if (left.empty()) {  // a new cycle, not starting with the last one
        ++rune_cycle, drawn = 0;
        left = kinds(last ? 1u << (last - 1) : 0u);
    }
    const RuneKind r = left[random() % left.size()];
    rune_bag_ = std::uint16_t((drawn | 1u << int(r)) | (unsigned(r) + 1) << 8);
    return r;
}

void World::step_runes() {
    if (!allows(Mech::Runes)) return void(std::erase_if(pickups, [](const Pickup& p) { return p.kind == 2; }));
    if (tick % std::max<std::uint32_t>(1, cfg.tick_hz / 4) != 0) return;
    const MapDef& m = cur_map();
    const MapRules r = cur_rules();
    const std::int64_t every[3] = {r.rune_power_s * 1'000LL, r.rune_bounty_s * 1'000LL, r.rune_wisdom_s * 1'000LL};
    const std::vector<CellPt> spots[3] = {both_sides(m.rune_power), both_sides(m.rune_bounty), both_sides(m.rune_wisdom)};
    for (std::size_t k = 0; k < 3; ++k) {
        if (every[k] <= 0 || spots[k].empty()) continue;
        if (rune_next_ms[k] == 0) rune_next_ms[k] = k == 1 ? 1 : every[k];  // bounty runes at the start, the others after one period
        if (now_ms < rune_next_ms[k]) continue;
        // the first two: water runes at every power spot (then power runes); [sec-dota] [U-693] the rules: water / wisdom runes (from 7.31 /
        // 7.33), power runes at one spot or at every spot, bounty runes at the power spots too (before 7.00)
        const bool water = k == 0 && now_ms < every[0] * 3 && dota_rule(RuleKey::DotaWaterRunes);
        if (k == 2 && !dota_rule(RuleKey::DotaWisdomRunes)) continue;
        std::erase_if(pickups, [&](const Pickup& p) { return p.kind == 2 && p.spot == k; });  // a new one replaces the old
        auto put = [&](CellPt c, RuneKind kind) {
            for (int r = 0, found = 0; r <= 12 && !found; ++r)  // on the nearest walkable ground (not water, not a tree)
                for (int cy = c.second - r; cy <= c.second + r && !found; ++cy)
                    for (int cx = c.first - r; cx <= c.first + r && !found; ++cx)
                        if (Grid::in_bounds(cx, cy) && grid.at(cx, cy).walk() == Walk::Walk && grid.at(cx, cy).surface() != Surface::DeepWater &&
                            !grid.at(cx, cy).tree_stands())  // [fin-world] ([U-679])
                            c = {cx, cy}, found = 1;
            const auto [x, y] = mid(c);
            drop_pickup(2, std::int16_t(kind), 0, x, y);
            pickups.back().spot = std::uint8_t(k);
        };
        if (k == 0 && !water) {
            const std::size_t n = dota_rule(RuleKey::DotaRunePowerSpots) >= 2 ? spots[0].size() : 1, first = random() % spots[0].size();
            for (std::size_t i = 0; i < n; ++i) put(spots[0][(first + i) % spots[0].size()], next_power_rune());
        } else if (k != 0 || now_ms >= every[0] || dota_rule(RuleKey::DotaWaterRunes)) {
            for (const CellPt& c : spots[k]) put(c, k == 0 ? RuneKind::Water : k == 1 ? RuneKind::Bounty : RuneKind::Wisdom);
            if (k == 1 && dota_rule(RuleKey::DotaBountyRiver))
                for (const CellPt& c : spots[0]) put(c, RuneKind::Bounty);
        }
        rune_next_ms[k] = (k == 1 && rune_next_ms[k] == 1 ? 0 : rune_next_ms[k]) + every[k];
    }
}

// [sec-dota] [U-692][U-693] every number a rule of its patch (dota.rune_*): Amplify Damage +80 % attack +15 % skill power (7.35; Double
// Damage +100 % before), haste 22 s (+3 s a rune cycle from 7.35; 25 s before 7.00), invisibility with less damage taken (7.35),
// regeneration % a second (damage ends it before 7.35), arcane 25 % shorter cooldowns as ability haste (30 % before 7.35), the shield
// (7.33), bounty gold to the team, wisdom XP per 7 minutes [F]; water 40 health + 80 mana [M]
void World::take_rune(Unit& u, RuneKind k) {
    ++uses.runes;  // [U-695]
    using K = RuleKey;
    const std::int32_t max_hp = u.stats.health.total(), minutes = std::int32_t(now_ms / 60'000);
    switch (k) {
        case RuneKind::DoubleDamage:
            add_timed_stat(u, StatKey::Attack, dota_rule(K::DotaRuneDdPct) * 100, true, 45'000, 1, 0);
            if (dota_rule(K::DotaRuneDdAmp)) add_timed_stat(u, StatKey::SkillAmp, dota_rule(K::DotaRuneDdAmp) * 100, false, 45'000, 1, 0);
            break;
        case RuneKind::Haste: u.st.add(StatusKind::Haste, now_ms + (dota_rule(K::DotaRuneHasteS) + dota_rule(K::DotaRuneHasteCycleS) * rune_cycle) * 1'000LL, 60, u.id); break;
        case RuneKind::Illusion:
            if (const SkillDef* s = item_skill("Mirror Rune")) summon(u, *s, u.ux(), u.uy(), s->summon_ms);
            break;
        case RuneKind::Invisibility:
            u.st.add(StatusKind::Invisible, now_ms + 45'000, 0, u.id);
            u.rune_dr_until = now_ms + 45'000, u.rune_dr = std::int16_t(dota_rule(K::DotaRuneInvisDr) + (dota_rule(K::DotaRuneInvisDr) ? 5 * rune_cycle : 0));
            break;
        case RuneKind::Regeneration:
            u.regen_until = now_ms + 30'000, u.regen_hp = max_hp * dota_rule(K::DotaRuneRegenPct) / 100, u.regen_res = u.res_max * dota_rule(K::DotaRuneRegenPct) / 100;
            u.regen_keep = !dota_rule(K::DotaRuneRegenBreak);
            break;
        case RuneKind::Arcane: {  // D14: shorter cooldowns are ability haste: p % shorter = 100 · p / (100 − p) haste
            const std::int32_t p = std::clamp(dota_rule(K::DotaRuneArcanePct), 0, 90);
            add_timed_stat(u, StatKey::Haste, 10'000 * p / (100 - p), false, 50'000, 1, 0);
            break;
        }
        case RuneKind::Shield: u.st.add(StatusKind::Shield, now_ms + 75'000, max_hp * dota_rule(K::DotaRuneShieldPct) / 100, u.id); break;
        case RuneKind::Bounty:
            for (Unit& o : units)
                if (o.kind == UnitKind::Champion && o.team == u.team && !o.master) reward(o, u, dota_rule(K::DotaRuneBountyGold) + dota_rule(K::DotaRuneBountyMin) * minutes / 10, 0);
            break;
        case RuneKind::Water:
            heal(u, dota_rule(K::DotaRuneWaterHp) * 100, &u);
            u.res = std::min(u.res_max, u.res + dota_rule(K::DotaRuneWaterMana) * 100);
            break;
        case RuneKind::Wisdom: reward(u, u, 0, std::int64_t(dota_rule(K::DotaRuneWisdomXp)) * std::max<std::int64_t>(1, now_ms / std::max<std::int64_t>(1'000, cur_rules().rune_wisdom_s * 1'000LL))); break;
        case RuneKind::Count: return;
    }
    add_feed(std::format("{} takes the {} rune", u.name, kRuneNames[std::size_t(k)]));
}

// ---------------------------------------------------------------- deaths: urns count, some items fall to the ground
void World::dota_champion_died(Unit& dead) {
    if (allows(Mech::DotaEconomy)) {  // [sec-dota] [U-693] gold lost on death (30 × level before 7.00; 100 + net worth / 50 in 7.00) [F; now M]
        const std::int64_t div = dota_rule(RuleKey::DotaDeathGoldNwDiv);
        const std::int64_t lost = dota_rule(RuleKey::DotaDeathGoldBase) + std::int64_t(dota_rule(RuleKey::DotaDeathGoldLvl)) * dead.level + (div > 0 ? net_worth(dead) / div : 0);
        dead.gold -= std::int32_t(std::clamp<std::int64_t>(lost, 0, std::max(0, dead.gold)));
    }
    if (allows(Mech::ItemRules))
        for (Unit& o : units)
            if (o.alive && o.kind == UnitKind::Champion && o.team != dead.team && dist2(o.ux(), o.uy(), dead.ux(), dead.uy()) <= sq(1'400))
                if (const int s = item_with_passive(o, ItemPassive::KillCharges); s >= 0)
                    o.item_charges[std::size_t(s)] = std::uint8_t(std::min<std::int32_t>(kItems[std::size_t(o.items[std::size_t(s)])].pv, o.item_charges[std::size_t(s)] + 1));
    if (!allows(Mech::ItemDropping)) return;
    for (std::size_t s = 0; s < dead.items.size(); ++s)
        if (dead.items[s] >= 0 && kItems[std::size_t(dead.items[s])].drop == 2) {
            drop_pickup(0, dead.items[s], dead.item_charges[s], dead.ux() + std::int32_t(random() % 61) - 30, dead.uy() + std::int32_t(random() % 61) - 30);
            add_feed(std::format("{} drops the {}", dead.name, kItems[std::size_t(dead.items[s])].name));
            put_in_bag(dead, int(s), -1, 0);
        }
    recompute_stats(dead);
}

// ---------------------------------------------------------------- item passives
int World::item_with_passive(const Unit& u, ItemPassive p) const {
    int best = -1;
    for (std::size_t s = 0; s < u.items.size(); ++s)
        if (u.items[s] >= 0 && kItems[std::size_t(u.items[s])].passive == p && item_equipped(u, s) &&
            (best < 0 || kItems[std::size_t(u.items[s])].pv > kItems[std::size_t(u.items[std::size_t(best)])].pv))
            best = int(s);
    return best;
}

void World::dota_item_on_hit(Unit& u, Unit& target, std::int32_t dmg) {
    if (!allows(Mech::ItemRules) || u.kind != UnitKind::Champion || u.st.has(StatusKind::Break)) return;
    const bool melee = u.stats.range == Range::Melee;
    auto item = [&](ItemPassive p) -> const ItemDef* {
        const int s = item_with_passive(u, p);
        return s >= 0 ? &kItems[std::size_t(u.items[std::size_t(s)])] : nullptr;
    };
    // [U-695] [U-693] dota.uam 1 (before 7.07 [F]): the old unique attack modifiers — only the first orb effect (armour cut, frost slow,
    // poison, in this order) lands on one autoattack
    bool orb = false;
    const auto orb_ok = [&] { return !(dota_rule(RuleKey::DotaUam) && std::exchange(orb, true)); };
    const DmgTag keep = dmg_tag_;
    dmg_tag_ = {DmgFrom::Item};
    if (const ItemDef* d = item(ItemPassive::MinionDamage); d && target.alive && target.kind != UnitKind::Champion && !target.is_structure())
        deal_damage(&u, target, dmg * (melee ? d->pv : d->pv2) / 100, SubElement::Physical, true, false);
    if (const ItemDef* d = item(ItemPassive::ProcDamage); d && target.alive && chance(std::int64_t(d->pv2) * 100))
        deal_damage(&u, target, d->pv, SubElement::Physical, false, false);  // magic: defended by elemental defence and magic resistance
    if (const ItemDef* d = item(ItemPassive::ArmorCut); d && target.alive && orb_ok())
        add_timed_stat(target, StatKey::Defence, -d->pv * 100, false, d->pms, 1, u.id);
    if (const ItemDef* d = item(ItemPassive::SlowOnHit); d && target.alive && orb_ok()) {
        apply_cc(u.stats, u.id, target, StatusKind::Slow, d->pms, melee ? d->pv : d->pv / 2);
        if (d->pv2 > 0 && target.alive) apply_cc(u.stats, u.id, target, StatusKind::Burn, d->pms, d->pv2 * 100);
    }
    if (const ItemDef* d = item(ItemPassive::PoisonMaxHp); d && target.alive && orb_ok())
        apply_cc(u.stats, u.id, target, StatusKind::Burn, d->pms, std::int32_t(std::int64_t(target.stats.health.total()) * d->pv / 10'000));
    if (const ItemDef* d = item(ItemPassive::Cleave); d && melee)  // around the target (not the target itself)
        for (Unit& o : units)
            if (&o != &target && o.alive && o.team != u.team && o.team != Team::Neutral && !o.is_structure() && targetable(o) &&
                dist2(o.ux(), o.uy(), target.ux(), target.uy()) <= sq(d->prange))
                deal_damage(&u, o, dmg * d->pv / 100, SubElement::Physical, true, false);
    if (const ItemDef* d = item(ItemPassive::ExtraShots); d && !melee && chance(std::int64_t(d->pv2) * 100)) {
        int n = 0;
        for (Unit& o : units)
            if (n < 2 && &o != &target && o.alive && o.team != u.team && targetable(o) && visible_to(u.team, o) &&
                dist2(o.ux(), o.uy(), target.ux(), target.uy()) <= sq(d->prange))
                deal_damage(&u, o, dmg * d->pv / 100, SubElement::Physical, true, false), ++n;
    }
    dmg_tag_ = keep;
}

std::int32_t World::dota_item_hurt(Unit& dst, Unit* src, std::int32_t hund, bool physical) {
    hund = dota_hurt(dst, src, hund, physical);  // [sec-dota] [U-692] ethereal, the roar, the Nation Shield, banners, couriers, Spirit Idols (dota_world.cpp)
    if (dst.kind != UnitKind::Champion || !src || src->team == dst.team || hund <= 0) return hund;
    Unit* from = src->master ? find(src->master) : src;  // (a summon's master)
    const bool champ = from && from->kind == UnitKind::Champion;
    if ((champ || src->kind == UnitKind::Turret) && !dst.regen_keep) dst.regen_until = 0;  // regeneration items stop
    if (champ && dst.regen_keep) dst.regen_hp = dst.stats.health.total() / 100, dst.regen_res = dst.res_max / 100;  // ([sec-dota] the rune: 1 % from 7.35 [F])
    if (dst.smoke_until > now_ms) dst.smoke_until = 0, reveal(dst);
    if (!champ || !allows(Mech::ItemRules) || dst.st.has(StatusKind::Break)) return hund;
    dst.hit_by_champ_ms = now_ms;
    const std::int32_t max_hp = dst.stats.health.total();
    if (const int s = item_with_passive(dst, ItemPassive::AutoShield); s >= 0 && dst.item_cd_ms[std::size_t(s)] <= now_ms) {
        const ItemDef& d = kItems[std::size_t(dst.items[std::size_t(s)])];
        if ((std::int64_t(dst.hp) - hund) * 100 < std::int64_t(max_hp) * d.pv2) {  // falling low: no damage for a moment
            dota_dispel(dst, true, true);
            dst.st.add(StatusKind::Invulnerable, now_ms + d.pms, 0, dst.id);
            dst.item_cd_ms[std::size_t(s)] = now_ms + 90'000;
            return 0;
        }
    }
    if (const int s = item_with_passive(dst, ItemPassive::BarrierCharges); s >= 0 && dst.item_charges[std::size_t(s)] > 0) {
        const std::int32_t shield = dst.item_charges[std::size_t(s)] * kItems[std::size_t(dst.items[std::size_t(s)])].pv2 * 100;
        dst.item_charges[std::size_t(s)] = 0;
        hund = std::max(0, hund - shield);
    }
    static bool returning = false;  // (two returning champions: once)
    if (const int s = item_with_passive(dst, ItemPassive::DamageReturn); s >= 0 && !returning && from->alive) {
        const ItemDef& d = kItems[std::size_t(dst.items[std::size_t(s)])];
        const std::int32_t pct = dst.return_until > now_ms ? d.pv2 : d.pv;
        returning = true;
        const DmgTag keep = dmg_tag_;
        dmg_tag_ = {DmgFrom::Item, 0, dst.items[std::size_t(s)]};
        deal_damage(&dst, *from, hund / 100 * pct / 100, SubElement::Physical, false, false);
        dmg_tag_ = keep;
        returning = false;
    }
    return hund;
}

void World::step_dota_items(Unit& u) {
    if (!u.alive) return;
    const std::int32_t max_hp = u.stats.health.total();
    if (u.regen_until <= now_ms) u.regen_keep = false;  // [sec-dota]
    if (u.regen_until > now_ms) {  // a regeneration item / rune
        u.hp = std::min(max_hp, u.hp + std::int32_t(per_tick(u.regen_hp, tick, cfg.tick_hz)));
        u.res = std::min(u.res_max, u.res + std::int32_t(per_tick(u.regen_res, tick, cfg.tick_hz)));
    }
    if (u.smoke_until > now_ms && tick % 8 == 0)  // smoke: gone when an enemy champion or building comes near
        for (const Unit& o : units)
            if (o.alive && o.team != u.team && o.team != Team::Neutral && (o.kind == UnitKind::Champion || o.kind == UnitKind::Turret) &&
                dist2(o.ux(), o.uy(), u.ux(), u.uy()) <= sq(1'025)) {
                u.smoke_until = 0, reveal(u);
                break;
            }
    const auto [fx_, fy_] = fountain(u.team);
    const bool at_fountain = dist2(u.ux(), u.uy(), fx_, fy_) < sq(700);
    for (std::size_t s = 0; s < u.items.size(); ++s) {  // switched items' drain, bottles refill at the fountain
        if (!item_equipped(u, s)) continue;
        const ItemDef& d = kItems[std::size_t(u.items[s])];
        if (d.active == ItemActive::Toggle && d.pv < 2 && u.item_state[s] && d.pv2 > 0)
            u.hp = std::max(1, u.hp - std::int32_t(per_tick(d.pv2 * 100, tick, cfg.tick_hz)));
        if (d.active == ItemActive::Bottle && at_fountain) u.item_charges[s] = d.charges;
    }
    if (!allows(Mech::ItemRules) || u.st.has(StatusKind::Break)) return;
    auto item = [&](ItemPassive p) -> const ItemDef* {
        const int s = item_with_passive(u, p);
        return s >= 0 ? &kItems[std::size_t(u.items[std::size_t(s)])] : nullptr;
    };
    if (const ItemDef* d = item(ItemPassive::MaxHpRegen); d && now_ms - u.hit_by_champ_ms >= d->pms)
        u.hp = std::min(max_hp, u.hp + std::int32_t(per_tick(std::int64_t(max_hp) * d->pv / 10'000, tick, cfg.tick_hz)));
    if (const int s = item_with_passive(u, ItemPassive::SpellBlock); s >= 0) {  // a spell shield, again pms after it worked
        std::uint8_t& on = u.item_state[std::size_t(s)];
        if (on && !u.st.has(StatusKind::SpellShield)) on = 0, u.item_cd_ms[std::size_t(s)] = now_ms + kItems[std::size_t(u.items[std::size_t(s)])].pms;
        if (!on && u.item_cd_ms[std::size_t(s)] <= now_ms) on = 1;
        // [final-sim] kept up a moment at a time while the item is carried (it was put on for an hour: a sold item, or Break, left the
        // shield on for that hour — the template fuzzer's "endless status 35")
        if (on) u.st.add(StatusKind::SpellShield, now_ms + 250, 0, u.id);
    }
    if (const int s = item_with_passive(u, ItemPassive::BarrierCharges); s >= 0 && u.item_cd_ms[std::size_t(s)] <= now_ms) {
        const ItemDef& d = kItems[std::size_t(u.items[std::size_t(s)])];
        u.item_charges[std::size_t(s)] = std::uint8_t(std::min<std::int32_t>(d.pv, u.item_charges[std::size_t(s)] + 1));
        u.item_cd_ms[std::size_t(s)] = now_ms + std::max(1'000, d.pms);
    }
    if (tick % cfg.tick_hz != 0) return;  // once a second: the auras on enemies
    for (const ItemPassive p : {ItemPassive::BurnAura, ItemPassive::EnemyArmorAura, ItemPassive::RegenCutAura}) {
        const ItemDef* d = item(p);
        if (!d) continue;
        for (Unit& o : units) {
            if (!o.alive || o.team == u.team || (o.team == Team::Neutral && p != ItemPassive::BurnAura) || o.is_structure() ||
                dist2(o.ux(), o.uy(), u.ux(), u.uy()) > sq(d->prange))
                continue;
            if (p == ItemPassive::BurnAura) {
                const DmgTag keep = dmg_tag_;
                dmg_tag_ = {DmgFrom::Item};
                deal_damage(&u, o, d->pv, SubElement::Fire, false, false);
                dmg_tag_ = keep;
            } else if (p == ItemPassive::EnemyArmorAura) {
                add_timed_stat(o, StatKey::Defence, -d->pv * 100, false, 1'100, 1, u.id, item_rule(*d), kStackAura);  // ([U-739])
            } else {
                apply_cc(u.stats, u.id, o, StatusKind::RegenCut, 1'100, d->pv, SubElement::Physical, item_rule(*d));
            }
        }
    }
}

// ---------------------------------------------------------------- item stats: switched items, used-up items, Dota's stacking rules
void World::dota_item_stats(Unit& u, Stats& s, StatPcts& pcts) {
    for (std::size_t sl = 0; sl < u.items.size(); ++sl) {  // a switched item gives its `more` only while on (several states: one each)
        if (!item_equipped(u, sl)) continue;
        const ItemDef& d = kItems[std::size_t(u.items[sl])];
        if (d.active != ItemActive::Toggle) continue;
        for (std::size_t m = 0; m < d.more.size(); ++m) {  // (switched: the first pv rows, one per state; on / off: the first row)
            const ItemDef::More& mo = d.more[m];
            if (mo.key == StatKey::Count || m >= (d.pv >= 2 ? std::size_t(d.pv) : 1)) continue;
            const bool on = d.pv >= 2 ? m == u.item_state[sl] : u.item_state[sl] != 0;
            if (on) continue;
            if (mo.pct) pcts[std::size_t(mo.key)] -= mo.value;
            else add_stat(s, mo.key, -mo.value);
        }
    }
    for (const std::int16_t it : u.used_up) {  // used up for good: pv % of its stats stay (0 = all)
        const ItemDef& d = kItems[std::size_t(it)];
        const std::int32_t pct = d.pv > 0 ? d.pv : 100;
        Stats full;
        add_item(full, d);
        for (int k = 0; k < int(StatKey::Count); ++k)
            if (const std::int32_t v = stat_value(full, StatKey(k)) - stat_value(Stats{}, StatKey(k)); v) add_stat(s, StatKey(k), v * pct / 100);
    }
    if (!allows(Mech::ItemRules)) return;
    // Dota's stacking rules: bash, damage block and mana break come from ONE item (the strongest); evasion, magic resistance and
    // crit chance of several items multiply (1 − (1 − a)(1 − b)); the biggest crit damage counts
    const auto bag = [&](auto f) {
        for (std::size_t slot = 0; slot < u.items.size(); ++slot)
            if (item_equipped(u, slot)) f(kItems[std::size_t(u.items[slot])]);
    };
    const auto strongest = [&](StatKey lead, std::initializer_list<StatKey> with) {
        const ItemDef* best = nullptr;
        bag([&](const ItemDef& d) { if (item_more(d, lead) > 0 && (!best || item_more(d, lead) > item_more(*best, lead))) best = &d; });
        if (!best) return;
        for (const StatKey k : with) {
            std::int32_t sum = 0;
            bag([&](const ItemDef& d) { sum += item_more(d, k); });
            add_stat(s, k, item_more(*best, k) - sum);
        }
    };
    strongest(StatKey::BashChance, {StatKey::BashChance, StatKey::BashMs, StatKey::BashDamage});
    strongest(StatKey::DamageBlock, {StatKey::DamageBlock, StatKey::BlockChance});
    strongest(StatKey::ManaBreak, {StatKey::ManaBreak});
    for (const StatKey k : {StatKey::AutoEvasion, StatKey::MagicResist}) {
        std::int32_t sum = 0, n = 0;
        std::int64_t keep = 10'000;  // what gets through, of 10 000
        bag([&](const ItemDef& d) { if (const std::int32_t v = item_more(d, k); v > 0) sum += v, ++n, keep = keep * (10'000 - std::min(v, 10'000)) / 10'000; });
        if (n > 1) add_stat(s, k, std::int32_t(10'000 - keep) - sum);
    }
    std::int32_t csum = 0, cn = 0, cbest = 0, dsum = 0;
    std::int64_t ckeep = 10'000;
    bag([&](const ItemDef& d) {
        if (d.crit_chance > 0) csum += d.crit_chance, ++cn, ckeep = ckeep * (10'000 - std::min(d.crit_chance, 10'000)) / 10'000;
        dsum += d.crit_damage, cbest = std::max(cbest, d.crit_damage);
    });
    if (cn > 1) s.crit_chance += std::int32_t(10'000 - ckeep) - csum;
    s.crit_damage += cbest - dsum;
    if (!dota_rule(RuleKey::DotaLifestealAdd)) {  // [U-695] [U-693] dota.lifesteal_add 0 (before 7.07 [F]): only the biggest item lifesteal counts
        std::int32_t lsum = 0, lbest = 0;
        bag([&](const ItemDef& d) { lsum += d.lifesteal, lbest = std::max(lbest, d.lifesteal); });
        s.lifesteal += lbest - lsum;
    }
}

// ---------------------------------------------------------------- item actives
bool World::cast_item_skill(Unit& u, const SkillDef& k, std::int32_t x, std::int32_t y, std::uint32_t target) {
    const std::int64_t range = k.range;
    if (k.targeted) {  // a unit: the one clicked, else the one nearest the point (an enemy; an ally / myself for ally skills)
        const Unit* t = find(target);
        const auto fits = [&](const Unit& o) {
            return o.alive && (k.ally ? o.team == u.team && o.kind == UnitKind::Champion : o.team != u.team && targetable(o) && visible_to(u.team, o));
        };
        if (t && !fits(*t)) t = nullptr;
        if (!t)
            for (const Unit& o : units)
                if (fits(o) && dist2(o.ux(), o.uy(), x, y) <= sq(250) && (!t || dist2(o.ux(), o.uy(), x, y) < dist2(t->ux(), t->uy(), x, y))) t = &o;
        if (!t && k.ally) t = &u;
        if (!t) return refuse(u, std::format("{}: click on {}", k.name, k.ally ? "an ally" : "an enemy")), false;
        if (dist2(t->ux(), t->uy(), u.ux(), u.uy()) > sq(range + 150)) return refuse(u, std::format("{}: out of range", k.name)), false;
        x = t->ux(), y = t->uy(), target = t->id;
    } else if (range > 0 && k.kind != SkillKind::Blink) {  // a point: at most its range away (a blink clamps itself)
        if (const std::int64_t d = isqrt(dist2(x, y, u.ux(), u.uy())); d > range)
            x = u.ux() + std::int32_t((x - u.ux()) * range / d), y = u.uy() + std::int32_t((y - u.uy()) * range / d);
    }
    // cast on a borrowed key: its own rank 1, no upgrades; the key gets its skill, rank and cooldown back afterwards
    const std::size_t s = std::size_t(Slot::G);
    const SkillDef* keep = u.skill[s];
    const AbilityRt keep_ab = u.ab[s];
    const std::uint8_t keep_up = u.upgrades[s];
    const std::int16_t keep_size = u.practice_size[s];
    const Order keep_cast = u.cast;
    u.skill[s] = &k, u.ab[s] = {}, u.ab[s].rank = 1, u.upgrades[s] = 0, u.practice_size[s] = 0;
    u.cast = {OrderKind::Cast, target, x, y, std::uint8_t(s)};
    cast_skill(u, Slot::G, x, y, target);
    u.skill[s] = keep, u.ab[s] = keep_ab, u.upgrades[s] = keep_up, u.practice_size[s] = keep_size, u.cast = keep_cast;
    return true;
}

bool World::dota_use_item(Unit& u, int slot, const ItemDef& d, std::int32_t x, std::int32_t y, std::uint32_t target) {
    const std::size_t sl = std::size_t(slot);
    auto ally_near = [&](std::int32_t reach) -> Unit* {  // the allied champion nearest the point (within reach of me), else me
        Unit* best = &u;
        std::int64_t bd = dist2(u.ux(), u.uy(), x, y);
        for (Unit& o : units)
            if (o.alive && o.team == u.team && o.kind == UnitKind::Champion && !o.master && dist2(o.ux(), o.uy(), u.ux(), u.uy()) <= sq(reach))
                if (const std::int64_t dd = dist2(o.ux(), o.uy(), x, y); dd < bd && dd <= sq(250)) bd = dd, best = &o;
        if (Unit* t = find(target); t && t->alive && t->team == u.team && t->kind == UnitKind::Champion && dist2(t->ux(), t->uy(), u.ux(), u.uy()) <= sq(reach)) best = t;
        return best;
    };
    auto tree_or_ward = [&](std::int32_t reach, bool wards) -> bool {  // a tree near the point (it breaks), or an enemy / own ward
        if (wards)
            for (Unit& o : units)
                if (o.alive && o.ward && dist2(o.ux(), o.uy(), x, y) <= sq(120) && dist2(o.ux(), o.uy(), u.ux(), u.uy()) <= sq(reach + 100)) {
                    deal_damage(&u, o, 1'000'000, SubElement::Physical, true, false);
                    return true;
                }
        if (dist2(x, y, u.ux(), u.uy()) > sq(reach + 32)) return false;
        for (int r = 0; r <= 2; ++r)  // the cell clicked, else the nearest one around it
            for (int cy = y / kCellUnits - r; cy <= y / kCellUnits + r; ++cy)
                for (int cx = x / kCellUnits - r; cx <= x / kCellUnits + r; ++cx)
                    if (Grid::in_bounds(cx, cy) && grid.at(cx, cy).tree() == Tree::Alive) return break_cell(cx, cy), true;
        return false;
    };
    switch (d.active) {
        case ItemActive::Skill: {
            if (d.skill == "Inhibit Bolt" && dota_rule(RuleKey::DotaPurge)) {  // [sec-dota] [U-693] the old purge (6.8x … 7.06) [F 7.07; numbers M]
                Unit* t = find(target);
                if (!t || !t->alive || dist2(t->ux(), t->uy(), u.ux(), u.uy()) > sq(600 + 150)) return refuse(u, "use it on a unit near you"), false;
                if (t->team == u.team) return dota_dispel(*t, false, true), true;   // an ally: its debuffs off
                if ((t->master || t->clone) && !t->spirit_body) return deal_damage(&u, *t, 1'000'000, SubElement::Physical, false, false), true;  // a summon / illusion dies
                dota_dispel(*t, false, false);                                     // an enemy: its buffs off, slowed hard, less and less (4 s)
                for (int i = 0; i < 4; ++i) apply_cc(u.stats, u.id, *t, StatusKind::Slow, 1'000 * (i + 1), 100 - 25 * i);
                return true;
            }
            const SkillDef* k = item_skill(d.skill);
            const bool charged = d.passive == ItemPassive::KillCharges;  // (an urn: each use takes a charge)
            if (charged && !u.item_charges[sl]) return refuse(u, "no charges (an enemy champion dying near you gives one)"), false;
            if (k && k->kind == SkillKind::Blink && now_ms - u.hit_by_champ_ms < 3'000) return refuse(u, "you cannot blink: a champion hurt you"), false;
            if (!k || !cast_item_skill(u, *k, x, y, target)) return false;
            if (charged) --u.item_charges[sl];
            return true;
        }
        case ItemActive::Teleport: {  // to the own building (pv 1: or ally) nearest the point, after a channel of pms
            const Unit* best = nullptr;  // ([sec-dota] or an own Watchtower Camp: then its own channel, rule dota.outpost_tp_ms)
            for (const Unit& o : units)
                if (o.alive && o.team == u.team && (o.is_structure() || o.kind == UnitKind::Inhibitor || (o.still == 5 && allows(Mech::Outposts)) ||
                                                    (d.pv && o.kind != UnitKind::Champion && !o.still) || (d.pv && o.kind == UnitKind::Champion && &o != &u)))
                    if (!best || dist2(o.ux(), o.uy(), x, y) < dist2(best->ux(), best->uy(), x, y)) best = &o;
            auto [tx, ty] = fountain(u.team);
            std::int64_t ms = std::max(500, d.pms);
            if (best && dist2(best->ux(), best->uy(), x, y) < dist2(tx, ty, x, y)) {
                tx = best->ux(), ty = best->uy();
                if (best->still == 5) ms = std::max(500, dota_rule(RuleKey::DotaOutpostTpMs));
            }
            start_teleport(u, tx, ty, ms, kIntRecall);  // [sec-dota] D1
            return true;
        }
        case ItemActive::EatTree: {  // a tree: regeneration for pms; an ally clicked: one charge for them
            if (Unit* a = ally_near(400); a != &u && d.charges) {
                if ((d.section & kItemSecDota) && !dota_rule(RuleKey::DotaItemSharing)) return refuse(u, "item sharing is off"), false;
                if (!stack_charges(*a, u.items[sl], 1)) {
                    const int as = bag_slot(a->items, d);
                    if (as < 0) return refuse(u, "their bag is full"), false;
                    put_in_bag(*a, as, u.items[sl], 1);
                }
                a->shop_log.clear();
                return true;
            }
            if (!tree_or_ward(165, false)) return refuse(u, "use it on a tree next to you"), false;
            u.regen_until = now_ms + d.pms, u.regen_hp = d.pv * 100, u.regen_res = 0;
            return true;
        }
        case ItemActive::CutTree:
            if (!tree_or_ward(d.prange > 0 ? d.prange : 350, true)) return refuse(u, "use it on a tree or a ward"), false;
            return true;
        case ItemActive::Refresh:  // every skill and every other item ready again
            for (AbilityRt& a : u.ab) a.cd_end_ms = std::min(a.cd_end_ms, now_ms), a.charges_used = 0;
            for (std::size_t s = 0; s < u.item_cd_ms.size(); ++s)
                if (s != sl && u.items[s] >= 0 && kItems[std::size_t(u.items[s])].active != ItemActive::Refresh) u.item_cd_ms[s] = now_ms;
            return true;
        case ItemActive::Midas: {  // a minion / monster (not a boss) near the point: it dies, I get pv gold and pv2 XP
            Unit* t = find(target);
            if (!t || !t->alive || t->team == u.team || (t->kind != UnitKind::Minion && t->kind != UnitKind::Monster) || t->master)
                for (Unit& o : units)
                    if (o.alive && o.team != u.team && (o.kind == UnitKind::Minion || o.kind == UnitKind::Monster) && !o.master && !o.ward &&
                        dist2(o.ux(), o.uy(), x, y) <= sq(250))
                        t = &o;
            if (!t || !t->alive || t->team == u.team || dist2(t->ux(), t->uy(), u.ux(), u.uy()) > sq(750)) return refuse(u, "use it on a minion or a monster near you"), false;
            reward(u, *t, d.pv, d.pv2);
            dmg_type_ = 2;
            deal_damage(&u, *t, 1'000'000, SubElement::Physical, false, false);
            dmg_type_ = 0;
            return true;
        }
        case ItemActive::Bottle: {
            for (auto it = pickups.begin(); it != pickups.end(); ++it)  // a rune near the point and me: kept in the bottle
                if (it->kind == 2 && power_rune(RuneKind(it->what)) && !u.item_state[sl] && dist2(it->x, it->y, x, y) <= sq(250) &&
                    dist2(it->x, it->y, u.ux(), u.uy()) <= sq(kPickupReach + 100)) {
                    u.item_state[sl] = std::uint8_t(1 + it->what);
                    add_feed(std::format("{} bottles the {} rune", u.name, kRuneNames[std::size_t(it->what)]));
                    pickups.erase(it);
                    u.item_charges[sl] = std::uint8_t(d.charges);  // (a rune fills it too)
                    return true;
                }
            if (u.item_state[sl]) {  // the kept rune
                take_rune(u, RuneKind(u.item_state[sl] - 1));
                u.item_state[sl] = 0;
                return true;
            }
            if (!u.item_charges[sl]) return refuse(u, "the bottle is empty (it fills at the fountain)"), false;
            Unit* a = ally_near(350);
            a->regen_until = now_ms + d.pms, a->regen_hp = d.pv * 100 * 1'000 / std::max(1, d.pms), a->regen_res = d.pv2 * 100 * 1'000 / std::max(1, d.pms);
            --u.item_charges[sl];
            return true;
        }
        case ItemActive::Wand: {
            if (!u.item_charges[sl]) return refuse(u, "no charges yet (enemy skills cast near you fill it)"), false;
            heal(u, u.item_charges[sl] * d.pv * 100, &u);
            u.res = std::min(u.res_max, u.res + u.item_charges[sl] * d.pv2 * 100);
            u.item_charges[sl] = 0;
            return true;
        }
        case ItemActive::Toggle:
            u.item_state[sl] = std::uint8_t((u.item_state[sl] + 1) % (d.pv >= 2 ? d.pv : 2));
            recompute_stats(u);
            return true;
        case ItemActive::Consume: {  // used up for good — by me or by the ally clicked
            Unit* a = ally_near(400);
            if (d.shard) {  // [sec-dota] [U-692] the Avatar Shard: its upgrade, for good
                if (a->shard) return refuse(u, std::format("{} already has the Avatar Shard", a->name)), false;
                a->shard = true;
                add_feed(std::format("{} uses up the {}", a->name, d.name));
                put_in_bag(u, slot, -1, 0);
                recompute_stats(u);
                if (a != &u) recompute_stats(*a);
                return true;
            }
            a->used_up.push_back(u.items[sl]);
            add_feed(std::format("{} uses up the {}", a->name, d.name));
            put_in_bag(u, slot, -1, 0);
            recompute_stats(u);
            if (a != &u) recompute_stats(*a);
            return true;
        }
        case ItemActive::Drink: {  // healing (pv HP, pv2 mana) at once (pms 0) or over pms, for me or the ally nearest the point
            Unit* a = ally_near(350);
            if (d.pv < 0) {  // paid with health (a bone ring)
                u.hp = std::max(1, u.hp + d.pv * 100);
                u.res = std::min(u.res_max, u.res + d.pv2 * 100);
            } else if (d.pms <= 0) {
                heal(*a, d.pv * 100, &u);
                a->res = std::min(a->res_max, a->res + d.pv2 * 100);
            } else {
                a->regen_until = now_ms + d.pms, a->regen_hp = d.pv * 100 * 1'000 / d.pms, a->regen_res = d.pv2 * 100 * 1'000 / d.pms;
            }
            return true;
        }
        case ItemActive::Smoke:  // allies around me: hidden, a little faster, until an enemy comes near
            for (Unit& o : units)
                if (o.alive && o.team == u.team && o.kind == UnitKind::Champion && dist2(o.ux(), o.uy(), u.ux(), u.uy()) <= sq(d.prange > 0 ? d.prange : 1'200)) {
                    o.smoke_until = now_ms + d.pms;
                    o.st.add(StatusKind::Invisible, o.smoke_until, 0, u.id);
                    o.st.add(StatusKind::Haste, o.smoke_until, 15, u.id);
                }
            return true;
        case ItemActive::Reflect:
            u.return_until = now_ms + d.pms;
            return true;
        case ItemActive::Banner:  // [sec-dota] [U-692] the Nation Banner (dota_world.cpp)
            plant_banner(u, x, y);
            return true;
        default: return false;
    }
}

}  // namespace em

// ================================================================ [fin-sections] sections worker: couriers that can be killed, shrines
namespace em {

namespace {
constexpr std::int64_t kCourierRespawnMs = 60'000;  // a killed courier is back at the fountain this much later (Claude idea)
constexpr std::int32_t kShrineRadius = 500;          // shrines: allies this near are healed ([sec-dota] how long, how often: the dota.shrine_* rules)
}  // namespace

// [U-657] a courier has a body: a minion-kind still unit of its owner's team (net::kMobNames "Courier": drawn by its model, courier) that
// enemies can attack. Killed: what it carries goes back to the stash (a full stash: onto the ground), it is back at the fountain later.
void World::courier_body(Courier& c, Unit& o) {
    Unit* b = c.body ? find(c.body) : nullptr;
    if (c.body && (!b || !b->alive)) {
        for (std::size_t k = 0; k < c.carry.size(); ++k)
            if (c.carry[k] >= 0) {
                const auto free = std::ranges::find(o.stash, std::int16_t(-1));
                if (free != o.stash.end()) *free = c.carry[k], o.stash_charges[std::size_t(free - o.stash.begin())] = c.carry_charges[k];
                else drop_pickup(0, c.carry[k], c.carry_charges[k], c.x, c.y);
                c.carry[k] = -1;
            }
        std::tie(c.x, c.y) = fountain(o.team);
        c.body = 0, c.state = 0;
        c.dead_until = now_ms + (allows(Mech::CourierLevels)  // [sec-dota] [U-692] 50 s + 7 s per level [F 7.23]
                                     ? std::int64_t(dota_rule(RuleKey::DotaCourierRespawnS) + dota_rule(RuleKey::DotaCourierRespawnLvl) * courier_level(c)) * 1'000
                                     : kCourierRespawnMs);
        return;
    }
    if (c.dead_until > now_ms) return;
    if (!b) {
        for (Unit& u : units)
            if (u.courier_of == c.owner && u.alive) b = &u, c.body = u.id;
        if (!b) {
            if (std::ranges::none_of(units_pending_, [&](const Unit& p) { return p.courier_of == c.owner; })) {
                Unit m;
                m.kind = UnitKind::Minion, m.team = o.team, m.still = 2, m.courier_of = c.owner, m.name = "Courier";
                m.x = m.home_x = c.x * kSub, m.y = m.home_y = c.y * kSub;
                m.body = &kMinionBody, m.stats.health.base = 25'000, m.stats.model_size = -3'000;
                m.hp = m.stats.health.total();
                m.attack_range = 0, m.as100 = 0, m.sight = 500, m.bounty = 0, m.auto_attack = false;
                m.collide = 0;  // (it flies over everything)
                units_pending_.push_back(std::move(m));
            }
            return;
        }
    }
    b->courier_level = std::uint8_t(courier_level(c));  // [sec-dota] (its bounty)
    if (c.shield_until > now_ms) b->untargetable_until = std::max(b->untargetable_until, c.shield_until);  // [sec-dota] its shield
    if (const std::int64_t dx = std::int64_t(c.x) * kSub - b->x, dy = std::int64_t(c.y) * kSub - b->y; dx || dy) b->face = dir_of(dx, dy);
    b->moving = b->x != c.x * kSub || b->y != c.y * kSub;
    b->x = c.x * kSub, b->y = c.y * kSub;
}

// [U-657] Dota-like shrines (Mech::Shrines): one of each team at every shrine spot of the map (MapDef shrines, mirrored for the other
// team): a still unit that cannot be hurt (net::kMobNames "Shrine": its model, shrine). Ready (from 5:00), an ally champion inside its
// radius missing a fifth of its health or two fifths of its resource wakes it: for 5 s every ally champion inside heals 60 + 2.5 % of its
// max health and gets 30 + 2 % of its resource back a second; then it rests 5 min (its resource bar shows how far).
// [sec-dota] [U-693] every number a rule of its patch (dota.shrine_*): before 7.00 none; 7.00 … 7.32 120 HP + 40 mana a second (+2 HP per
// minute), attackable once the team's tier 2 turrets fell, 150 gold to each enemy when broken [F 7.00]; the radius stays 500
void World::step_shrines() {
    using K = RuleKey;
    if (!allows(Mech::Shrines) || (dota_rule(K::DotaShrineHeal) <= 0 && dota_rule(K::DotaShrineHealPct10) <= 0)) return;
    if (!shrines_made_) {
        shrines_made_ = true;
        for (int side = 0; side < 2; ++side)
            for (const CellPt& p : cur_map().shrines) {
                const CellPt c = side == 0 ? p : mirror(p);
                Unit m;
                m.kind = UnitKind::Minion, m.team = side == 0 ? Team::FireNation : Team::EarthNation, m.still = 1, m.name = "Shrine";
                m.x = (c.first * kCellUnits + kCellUnits / 2) * kSub, m.y = (c.second * kCellUnits + kCellUnits / 2) * kSub;
                m.body = &kMinionBody, m.stats.health.base = 100'000;
                m.hp = m.stats.health.total();
                m.untargetable_until = std::numeric_limits<std::int64_t>::max() / 4;  // (nothing hits it)
                m.attack_range = 0, m.as100 = 0, m.sight = 400, m.bounty = 0, m.auto_attack = false;
                m.res_max = 10'000, m.still_ready = std::int64_t(dota_rule(K::DotaShrineFirstS)) * 1'000;
                m.stats.health.base = 150'000, m.stats.defence.base = dota_armour_to_defence(20), m.bounty = dota_rule(K::DotaShrineBounty);  // (when attackable: 7.00)
                place_on_walkable(m);
                m.home_x = m.x, m.home_y = m.y;
                units_pending_.push_back(std::move(m));
            }
    }
    const std::int64_t cd = std::int64_t(std::max(1, dota_rule(K::DotaShrineCdS))) * 1'000;
    const std::int64_t hp_s = (dota_rule(K::DotaShrineHeal) + dota_rule(K::DotaShrineGrow) * (now_ms / 60'000)) * 100;
    for (Unit& s : units) {
        if (s.still != 1 || !s.alive) continue;
        if (s.untargetable_until > now_ms && dota_rule(K::DotaShrineVulnerable) &&  // [sec-dota] attackable once the tier 2 turrets fell
            std::ranges::none_of(units, [&](const Unit& t) { return t.alive && t.team == s.team && t.kind == UnitKind::Turret && t.tier == 2; }))
            s.untargetable_until = 0, s.hp = s.stats.health.total();
        const bool active = s.still_until > now_ms;
        s.res = active || now_ms >= s.still_ready ? s.res_max
                                                  : std::int32_t(s.res_max - (s.still_ready - now_ms) * s.res_max / cd);
        const auto inside = [&](const Unit& o) {
            return o.alive && o.team == s.team && o.kind == UnitKind::Champion && !o.master &&
                   dist2(o.ux(), o.uy(), s.ux(), s.uy()) <= std::int64_t(kShrineRadius) * kShrineRadius;
        };
        if (!active && now_ms >= s.still_ready)
            for (const Unit& o : units)
                if (inside(o) && (o.hp * 5 < o.stats.health.total() * 4 || (o.res_max > 0 && o.res * 5 < o.res_max * 3))) {
                    s.still_until = now_ms + dota_rule(K::DotaShrineMs), s.still_ready = now_ms + cd;
                    add_feed(std::format("{} wakes the shrine", o.name));
                    break;
                }
        if (s.still_until <= now_ms) continue;
        for (Unit& o : units)
            if (inside(o)) {
                const std::int64_t pct = dota_rule(K::DotaShrineHealPct10);  // (tenths of % a second; the resource: 2 % with it)
                heal(o, std::int32_t(per_tick(hp_s + std::int64_t(o.stats.health.total()) * pct / 1'000, tick, cfg.tick_hz)), &s);
                if (o.res_max > 0)
                    o.res = std::min(o.res_max, o.res + std::int32_t(per_tick(dota_rule(K::DotaShrineMana) * 100LL + (pct ? std::int64_t(o.res_max) * 2 / 100 : 0), tick, cfg.tick_hz)));
            }
    }
}

// ================================================================ [U-710] the Dota-like fountain (Mech::DotaFountain; the audit's open item 59)
// It attacks the nearest enemy within dota.fountain_range every dota.fountain_bat_ms: dota.fountain_damage physical (armour counts) +
// dota.fountain_stack for each of its hits on the same target in the last 12 s, and dota.fountain_splash_pct of that on the other enemies
// within dota.fountain_splash_r of the target. Its Rejuvenation Aura gives the allies within dota.fountain_aura_r dota.fountain_hp_pct of
// the max health and dota.fountain_mana_pct of the max mana a second [S liquipedia.net/dota2/Fountain, 7.42].
void World::dota_fountain() {
    using K = RuleKey;
    std::erase_if(dota_fountain_stacks_, [&](const auto& s) { return s.second.second <= now_ms; });
    for (int i = 0; i < modes.teams; ++i) {
        const Team t = team_of_index(i);
        std::int64_t& next = fountain_next_ms_[team_slot(t)];
        if (now_ms < next) continue;
        Unit* o = fountain_nearest(t, fountain_reach(t, dota_rule(K::DotaFountainRange)));
        if (!o) continue;
        next = now_ms + dota_rule(K::DotaFountainBatMs);
        auto it = std::ranges::find(dota_fountain_stacks_, o->id, &std::pair<std::uint32_t, std::pair<std::int32_t, std::int64_t>>::first);
        if (it == dota_fountain_stacks_.end()) it = dota_fountain_stacks_.insert(it, {o->id, {0, 0}});
        const std::int32_t dmg = dota_rule(K::DotaFountainDamage) + dota_rule(K::DotaFountainStack) * it->second.first;
        ++it->second.first, it->second.second = now_ms + 12'000;
        const std::int64_t sr = dota_rule(K::DotaFountainSplashR);
        std::vector<std::uint32_t> splash;
        for (const Unit& s : units)
            if (s.id != o->id && fountain_foe(s, t) && targetable(s) && dist2(s.ux(), s.uy(), o->ux(), o->uy()) <= sr * sr) splash.push_back(s.id);
        fountain_hit(nullptr, *o, dmg, SubElement::Physical, true, 0, true);
        for (const std::uint32_t id : splash)
            if (Unit* s = find(id); s && s->alive) fountain_hit(nullptr, *s, dmg * dota_rule(K::DotaFountainSplashPct) / 100, SubElement::Physical, true, 0);
    }
}

bool World::dota_fountain_regen(const Unit& u, std::int64_t& hp, std::int64_t& res) const {
    using K = RuleKey;
    const auto [fx_, fy_] = fountain(u.team);
    const std::int64_t r = dota_rule(K::DotaFountainAuraR);
    if (dist2(u.ux(), u.uy(), fx_, fy_) < r * r) {
        hp = std::int64_t(u.stats.health.total()) * rule_value(K::DotaFountainHpPct) / 10'000;
        res = std::int64_t(u.res_max) * rule_value(K::DotaFountainManaPct) / 10'000;
    }
    return true;
}

}  // namespace em
