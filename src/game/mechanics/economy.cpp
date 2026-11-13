// Gold, XP, levels, skill points, shop, item actives [X-11][U-80][U-81][U-111][U-120][U-122][X-46][X-100].
#include <algorithm>
#include <format>
#include "game/match/layout.hpp"
#include "game/world.hpp"
#include "game/versions.hpp"

namespace em {

std::int64_t World::give_xp(Unit& u, std::int64_t xp) {
    if (u.kind != UnitKind::Champion || xp <= 0) return 0;
    const Element el = champions()[std::size_t(u.champ)].element;
    xp = xp * sky_boost(el, sky).xp_pct / 100;  // [U-122] full moon / comet benders level faster
    xp = xp * (100 + champions()[std::size_t(u.champ)].xp_pct) / 100;  // [U-614] its own XP rule
    u.xp += xp;
    const std::int32_t lvl = std::int32_t(level_at_xp(u.xp));  // [U-111] no cap
    if (lvl > u.level) {
        u.skill_points += lvl - u.level;
        u.level = lvl;
        recompute_stats(u);
        if (u.bot)  // bots spend points at once, spread over the kit
            for (int k = 0; k < kSkillSlots && u.skill_points > 0; ++k)
                for (Slot s : {Slot::Y, Slot::Q, Slot::W, Slot::E, Slot::R, Slot::T})  // the ultimate first [U-291]
                    if (s == Slot::Y || u.ab[std::size_t(s)].rank <= u.ab[std::size_t(Slot::Q)].rank) level_up(u, s);
    }
    return xp;
}

// [U-587] the keystone worked: its total (KeystoneDef::impact), its best single value, how often; the unit it worked on remembers it
void World::keystone_used(Unit& u, std::int64_t value, Unit* on) {
    u.stat_keystone += value;
    u.stat_ks_best = std::max(u.stat_ks_best, value);
    ++u.stat_ks_uses;
    if (on) on->ks_hit_by = u.id, on->ks_hit_ms = now_ms;
}

// [U-159][X-109] gold + XP for a kill; the client shows "+21g +60xp" where it died
void World::reward(Unit& c, const Unit& dead, std::int32_t gold, std::int64_t xp) {
    c.gold += gold;
    c.stat_gold += gold;
    const std::int64_t got = give_xp(c, xp);
    if (dead.ks_hit_by == c.id && now_ms - dead.ks_hit_ms <= 10'000) c.stat_ks_gold += gold, c.stat_ks_xp += got;  // [U-587] thanks to the keystone
    if (gold > 0 || got > 0) rewards.push_back({c.id, dead.ux(), dead.uy(), gold, std::int32_t(got), now_ms});
}

// [U-614] the champion's own currency buys skill upgrades in the shop (SkillDef upgrade_…)
void World::upgrade_skill(Unit& u, std::size_t slot) {
    if (slot >= u.skill.size() || !u.skill[slot]) return;
    const SkillDef& d = *u.skill[slot];
    if (d.upgrade_max == 0) return refuse(u, "this skill has no upgrades");
    if (!in_shop(u) && u.alive) return refuse(u, "upgrades are bought in the shop");
    if (u.upgrades[slot] >= d.upgrade_max) return refuse(u, "fully upgraded");
    if (u.coins < d.upgrade_cost) return refuse(u, "not enough coins");
    u.coins -= d.upgrade_cost;
    ++u.upgrades[slot];
}

// [U-614] how much XP a sharer gets: its share, plus xp_keep_pct % of what the sharing took away
std::int64_t World::kept_xp(const Unit& u, std::int64_t shared, std::int64_t solo) const {
    if (u.kind != UnitKind::Champion || solo <= shared) return shared;
    return shared + (solo - shared) * std::clamp<int>(champions()[std::size_t(u.champ)].xp_keep_pct, 0, 100) / 100;
}

void World::level_up(Unit& u, Slot s) {
    if (s == Slot::P || s == Slot::F || s == Slot::G) return refuse(u, "P and the specials need no points");  // specials come ready [U-71]
    if (u.skill_points <= 0) return refuse(u, "no skill points (1 per level)");
    AbilityRt& a = u.ab[std::size_t(s)];
    // [U-291] every skill's own rule (ultimates: 6 / 12 / 18 …; others: 2 before 6, 3 before 12 …)
    const SkillDef* d = u.skill[std::size_t(s)];
    if (!d) return refuse(u, "no skill here");
    if (a.rank >= skill_max_rank(*d, u.level)) {
        const int step = d->rank_step ? d->rank_step : 6;
        const int next = d->ultimate ? (a.rank == 0 ? (d->unlock_level ? d->unlock_level : 6) : (d->unlock_level ? d->unlock_level : 6) + a.rank * step)
                                     : (u.level / step + 1) * step;
        return refuse(u, std::format("{}: next rank at level {}", d->name, next));
    }
    ++a.rank;
    --u.skill_points;
}

static_assert(kItemMechSpellImmunity == std::uint8_t(Mech::SpellImmunity) && kItemMechAuras == std::uint8_t(Mech::Auras) &&
              kItemMechWards == std::uint8_t(Mech::Wards) && kItemMechRelics == std::uint8_t(Mech::Relics) &&
              kItemMechStasis == std::uint8_t(Mech::Stasis));  // [U-614]
static_assert(kItemSecCore == kSecCore && kItemSecLeague == kSecLeague && kItemSecDota == kSecDota && kItemSecSmite == kSecSmite);  // [U-656]

namespace {
// [U-656] one of these sections is on in this match (bits kSec…)
bool any_section_on(std::uint8_t bits) {
    for (std::size_t i = 0; i < std::size_t(Section::Count); ++i)
        if ((bits >> i) & 1 && allowed().section[i]) return true;
    return false;
}
}  // namespace

bool item_allowed(const ItemDef& d) {  // [U-591] (an active, a scepter or true sight is something of its own: it stays)
    if (d.masterwork && !allows(Mech::Forging)) return false;  // [U-614] only forged (stasis items: ItemDef::mech)
    if (d.active != ItemActive::None || d.scepter || d.true_sight) return true;
    Stats z;
    add_item(z, d);
    bool gives = false;
    for (int k = 0; k < int(StatKey::Count); ++k)
        if (stat_value(z, StatKey(k)) != stat_value(Stats{}, StatKey(k))) {
            if (allows(StatKey(k))) return true;
            gives = true;
        }
    for (const ItemDef::More& m : d.more)
        if (m.key != StatKey::Count && m.pct) {
            if (allows(m.key)) return true;
            gives = true;
        }
    return !gives;
}

bool item_available(const ItemDef& d, std::uint16_t features, std::uint8_t ruleset) {
    if (d.classic_only && !classic_rules(ruleset)) return false;
    if (!item_allowed(d)) return false;  // [U-591] everything it gives is disallowed here
    if (d.mech < std::uint8_t(Mech::Count) && !allows(Mech(d.mech))) return false;  // [U-614] its mechanic is not allowed here
    if ((d.section && !any_section_on(d.section)) || any_section_on(d.replaced_in)) return false;  // [U-656] a section version / its core version
    features &= allowed_features();     // [U-591]
    if ((d.feature & features) != d.feature) return false;
    return d.mod.empty() || mod_enabled(d.mod);
}

void World::buy(Unit& u, int item) {
    if (item < 0 || item >= int(kItems.size())) return;
    const ItemDef& d = kItems[std::size_t(item)];
    // [U-657] Dota-like: secret shop items only at a secret shop (where nothing else is sold)
    const bool secret = d.secret && allows(Mech::SecretShop), at_secret = u.alive && in_secret_shop(u);
    if (secret && !at_secret) return refuse(u, "sold only at a secret shop (a gold circle in the jungle)");
    const bool in_range = secret ? at_secret : in_shop(u);
    const bool by_courier = !in_range && u.alive && feature(kFeatCourier) && !lol_forge_here(u);  // [U-478] ([U-614] forging: no courier needed)
    if (!in_range && u.alive && !by_courier && !lol_forge_here(u))
        return refuse(u, at_secret ? "the secret shop sells only its own items" : "stand inside the shop ring at your shop");  // [X-100][U-617]
    if (!item_available(d, cfg.features, cfg.ruleset)) return refuse(u, "this item is switched off in this match / version");  // [U-416][U-478]
    if (d.masterwork) return refuse(u, "a masterwork is only forged, never sold");  // [U-614]
    // [U-261] parts I carry are used up; I pay only the rest
    const BuyPlan plan = plan_buy(u.items, item);
    if (u.gold < plan.price) return refuse(u, "not enough gold");
    // [U-245] buy limits (items used up as parts do not count)
    for (std::size_t s = 0; s < u.items.size(); ++s) {
        const std::int16_t it = u.items[s];
        if (it < 0 || plan.used[s]) continue;
        if ((d.unique || d.limit == BuyLimit::One) && it == item) return refuse(u, "you can carry only one of this item");
        if (d.limit == BuyLimit::OnePerGroup && kItems[std::size_t(it)].group == d.group)
            return refuse(u, "you can carry only one item of this kind (e.g. one pair of boots)");
    }
    // [U-508] what the courier is bringing counts too: two "only one" items could be ordered on the way ([U-657] the stash and
    // what the courier carries)
    std::vector<std::int16_t> coming(u.stash.begin(), u.stash.end());
    for (const Courier& c : couriers)
        if (c.owner == u.id) coming.insert(coming.end(), c.carry.begin(), c.carry.end());
    for (const std::int16_t it : coming) {
        if (it < 0) continue;
        if ((d.unique || d.limit == BuyLimit::One) && it == item) return refuse(u, "you can carry only one of this item");
        if (d.limit == BuyLimit::OnePerGroup && kItems[std::size_t(it)].group == d.group)
            return refuse(u, "you can carry only one item of this kind (e.g. one pair of boots)");
    }
    if (by_courier) {  // [U-478] paid now; the parts go with the courier ([U-657] the item waits in the stash, the courier brings it)
        if (!to_stash(u, item)) return refuse(u, "the stash is full");
        for (std::size_t s = 0; s < u.items.size(); ++s)
            if (plan.used[s]) put_in_bag(u, int(s), -1, 0);
        u.gold -= plan.price;
        recompute_stats(u);
        return;
    }
    if (!has_parts(d) && stack_charges(u, item)) {  // [U-657] more charges of an item I carry: no new slot
        u.gold -= plan.price;
        return;
    }
    // [U-322] where it goes: boots → the boots slot, special items → the special slot, the rest → slots 1…8
    auto open_slot = [&](std::size_t s) { return u.items[s] < 0 || plan.used[s]; };
    int free_slot = -1;
    if (d.group == ItemGroup::Boots) free_slot = open_slot(kBootsSlot) ? kBootsSlot : -1;
    else if (d.group == ItemGroup::Special) free_slot = open_slot(kSpecialSlot) ? kSpecialSlot : -1;
    else
        for (std::size_t s = 1; s <= 8 && free_slot < 0; ++s)
            if (open_slot(s)) free_slot = int(s);
    if (free_slot < 0)
        return refuse(u, d.group == ItemGroup::Boots ? "the boots slot is taken" : d.group == ItemGroup::Special ? "the special slot is taken"
                                                                                  : "inventory full (8 items)");
    for (std::size_t s = 0; s < u.items.size(); ++s)
        if (plan.used[s]) put_in_bag(u, int(s), -1, 0);
    put_in_bag(u, free_slot, std::int16_t(item), d.charges);  // [U-657] with its charges
    u.gold -= plan.price;
    recompute_stats(u);  // (it adds the new max HP to the current HP, like LoL)
}

// [U-619] a buy / sell inside the shop range is remembered, so it can be undone (a courier order is not)
void World::shop_step(Unit& u, const std::function<void()>& act) {
    const auto before = u.items;
    const std::int32_t gold = u.gold;
    const bool here = in_shop(u) && u.alive;
    act();
    if (!here || before == u.items) return;
    u.shop_log.push_back({before, u.items, gold - u.gold});
    if (u.shop_log.size() > 20) u.shop_log.erase(u.shop_log.begin());
}

void World::undo_shop(Unit& u) {
    if (!in_shop(u) || !u.alive || u.shop_log.empty()) return;
    const Unit::ShopStep st = u.shop_log.back();
    u.shop_log.pop_back();
    if (st.after != u.items) return u.shop_log.clear();  // something else changed my items (a used consumable, a courier delivery): the history is stale
    for (std::size_t s = 0; s < u.items.size(); ++s)
        if (u.items[s] != st.before[s]) put_in_bag(u, int(s), st.before[s], st.before[s] >= 0 ? kItems[std::size_t(st.before[s])].charges : 0);  // ([U-657] its charges)
    u.gold += st.gold_cost;
    recompute_stats(u);
}

void World::use_item(Unit& u, int slot, std::int32_t target_x, std::int32_t target_y, std::uint32_t target) {
    if (slot < 0 || slot >= kItemSlots || slot == kBootsSlot) return;  // [U-322] boots never have an active
    // [U-508] the rider cannot act, a stunned / hexed champion cannot drink or throw anything (only the cast path checked this)
    if (u.riding || !u.alive || !u.st.can_cast()) return refuse(u, "you can't use items now");  // ([U-614] not when dead)
    if (u.items[std::size_t(slot)] < 0 || u.item_cd_ms[std::size_t(slot)] > now_ms) return;
    const ItemDef& d = kItems[std::size_t(u.items[std::size_t(slot)])];
    if (d.active >= ItemActive::Skill) {  // [U-657] the Dota-like actives (dota.cpp): false = refused, nothing used
        if (d.charges && d.consumed && !u.item_charges[std::size_t(slot)]) return;
        const std::int16_t was = u.items[std::size_t(slot)];
        if (!dota_use_item(u, slot, d, target_x, target_y, target)) return;
        ++u.item_impact[std::size_t(slot)];  // [U-209] times used
        if (u.items[std::size_t(slot)] != was) return;  // (used up for good / given away)
        u.item_cd_ms[std::size_t(slot)] = now_ms + d.active_cd_ms;
        if (d.consumed && (!d.charges || --u.item_charges[std::size_t(slot)] == 0)) put_in_bag(u, slot, -1, 0), recompute_stats(u);
        return;
    }
    switch (d.active) {
        case ItemActive::LotusTile:  // [U-114][X-46]
            ++u.item_impact[std::size_t(slot)];  // [U-209] times used
            u.lotus_until = now_ms + kLotusMs;
            recompute_stats(u);
            break;
        case ItemActive::SpiritFlask:  // [U-81] 60 s intense heal + immortal
            u.flask_until = now_ms + 60'000;
            break;
        case ItemActive::Falcon: {  // [U-235] the falcon flies to the cursor
            FalconRun f;
            f.owner = u.id;
            f.team = u.team;
            f.x = u.ux();
            f.y = u.uy();
            f.tx = std::clamp(target_x, 0, kMapUnits - 1);
            f.ty = std::clamp(target_y, 0, kMapUnits - 1);
            falcons.push_back(std::move(f));
            ++u.item_impact[std::size_t(slot)];
            break;
        }
        case ItemActive::Shadow:  // [U-478] invisible for 10 s, +20 % speed (feature Invisibility)
            if (!feature(kFeatInvisibility)) return;
            u.st.add(StatusKind::Invisible, now_ms + 10'000, 0, u.id);
            u.st.add(StatusKind::Haste, now_ms + 10'000, lol_buff(&u, 20), u.id);  // [U-484]
            break;
        // [U-614] worker dota: spell immunity (Dota), wards and dust (Dota / Smite), relics (Smite)
        case ItemActive::SpellImmunity:  // the old way: 10 s, 1 s shorter each use, at least 5 s
            if (!allows(Mech::SpellImmunity)) return;
            dota_spell_immunity(u, 10'000, 1'000, 5'000);
            break;
        case ItemActive::Ward:
        case ItemActive::SentryWard: {  // placed within 600 of me
            if (!allows(Mech::Wards)) return;
            const std::int64_t dd = isqrt(dist2(target_x, target_y, u.ux(), u.uy()));
            const std::int32_t wx = dd > 600 ? u.ux() + std::int32_t((target_x - u.ux()) * 600 / dd) : target_x;
            const std::int32_t wy = dd > 600 ? u.uy() + std::int32_t((target_y - u.uy()) * 600 / dd) : target_y;
            if (d.active == ItemActive::Ward) place_ward(u, wx, wy, 1'400, 0, 360'000);
            else place_ward(u, wx, wy, 600, 900, 420'000);
            break;
        }
        case ItemActive::Reveal:  // dust: invisible enemies around me are shown 12 s, and I see them there
            if (!allows(Mech::Wards)) return;
            for (Unit& o : units)
                if (o.alive && o.team != u.team && o.st.has(StatusKind::Invisible) && dist2(o.ux(), o.uy(), u.ux(), u.uy()) <= 1'050LL * 1'050)
                    o.st.add(StatusKind::Revealed, now_ms + 12'000, 0, u.id);
            u.tsight = 1'050, u.tsight_until = now_ms + 12'000;
            break;
        case ItemActive::Cleanse:  // beads: every crowd control off, then 2 s without any
            if (!allows(Mech::Relics)) return;
            dota_dispel(u, true, true);
            u.st.add(StatusKind::DebuffImmune, now_ms + 2'000, 0, u.id);
            break;
        case ItemActive::Sprint:  // +40 % move speed for 5 s
            if (!allows(Mech::Relics)) return;
            u.st.add(StatusKind::Haste, now_ms + 5'000, lol_buff(&u, 40), u.id);
            break;
        case ItemActive::Stasis:  // [U-589] a golden statue for 2.5 s (League section)
            if (!allows(Mech::Stasis)) return;
            apply_cc(u.stats, u.id, u, StatusKind::Stasis, 2'500, 0);
            ++u.item_impact[std::size_t(slot)];  // [U-209] times used
            break;
        case ItemActive::None: return;
        default: return;  // ([U-657] the Dota-like ones above)
    }
    u.item_cd_ms[std::size_t(slot)] = now_ms + d.active_cd_ms;
    if (d.consumed && (!d.charges || --u.item_charges[std::size_t(slot)] == 0)) put_in_bag(u, slot, -1, 0), recompute_stats(u);  // [U-614] used up (wards, dust; [U-657] the last charge)
}

}  // namespace em
