// [sec-dota] [U-692][U-693] THE DOTA-LIKE ECONOMY (every number a dota.* rule, match/dota_rules.hpp; each part behind its Mech):
//   D6: ONE kill bounty and kill XP for every section (League / core: the shutdown bounty of rules.hpp; Dota-like: base + level + the
//   victim's kill streak, the streak XP, the net-worth assist gold), net worth, respawn times by patch, gold lost on death, buyback
//   (World::buyback_cost), gold per minute, hero denies, the backpack and the teleport scroll slot, neutral items picked from an offer
//   (tokens / Spirit Stones), the old Attribute Bonus.
#include <algorithm>
#include <format>

#include "game/match/dota_rules.hpp"
#include "game/world.hpp"

namespace em {

namespace {
using K = RuleKey;
std::int32_t R(K k) { return dota_rule(k); }
constexpr std::int64_t sq(std::int64_t v) { return v * v; }
std::int64_t item_worth(std::int16_t it, std::uint8_t charges) {
    if (it < 0) return 0;
    const ItemDef& d = kItems[std::size_t(it)];
    return d.charges ? std::int64_t(d.cost) * charges / d.charges : d.cost;
}
}  // namespace

std::int64_t World::net_worth(const Unit& u) const {
    std::int64_t w = std::max(0, u.gold);
    for (std::size_t s = 0; s < u.items.size(); ++s) w += item_worth(u.items[s], u.item_charges[s]);
    for (std::size_t s = 0; s < u.stash.size(); ++s) w += item_worth(u.stash[s], u.stash_charges[s]);
    for (const std::int16_t it : u.used_up) w += item_worth(it, 0);
    for (const Courier& c : couriers)
        if (c.owner == u.id)
            for (std::size_t k = 0; k < c.carry.size(); ++k) w += item_worth(c.carry[k], c.carry_charges[k]);
    return w;
}

// D6: the gold for killing this champion. League / core: 300, +100 per kill in a row, −50 per death in a row (100 … 1 000);
// Dota-like: base + gold per level + the victim's streak a·x² + b·x (x = 3 … 10 kills in a row) [F 7.31]
std::int32_t World::kill_bounty(const Unit& dead) const {
    if (!allows(Mech::DotaEconomy)) return rules::champion_bounty(dead.spree, dead.death_streak);
    const std::int64_t x = std::min(dead.spree, 10);
    const std::int64_t streak = x >= 3 ? R(K::DotaStreakGoldA) * x * x + R(K::DotaStreakGoldB) * x : 0;
    return std::int32_t(R(K::DotaKillGoldBase) + std::int64_t(R(K::DotaKillGoldLvl10)) * dead.level / 10 + streak);
}

// … and its XP (shared by the killer's team near): League / core 140 + 30 × level; Dota-like (40 + 14 % of the victim's XP) [F 7.20]
// and the streak's (x² − x + 10) × level [F 7.31]
std::int64_t World::kill_xp(const Unit& dead) const {
    if (!allows(Mech::DotaEconomy)) return rules::champion_kill_xp(dead.level);
    const std::int64_t x = std::min(dead.spree, 10);
    const std::int64_t streak = R(K::DotaStreakXp) && x >= 3 ? (x * x - x + 10) * dead.level : 0;
    return R(K::DotaKillXpBase) + dead.xp * R(K::DotaKillXpPct) / 100 + streak;
}

// the gold of the assists: League / core: the helpers share half of the bounty; Dota-like: every champion of the killing team within
// the assist range of the victim (the killer too) gets base + (shared base + ‰ of the victim's net worth) / their number [F 7.33]
void World::assist_gold(Unit* k, Unit& dead, const std::vector<Unit*>& helpers, std::int32_t bounty) {
    if (!allows(Mech::DotaEconomy)) {
        for (Unit* h : helpers) reward(*h, dead, bounty * rules::kAssistGoldPct / 100 / std::int32_t(std::max<std::size_t>(1, helpers.size())), 0);
        return;
    }
    if (!k || k->kind != UnitKind::Champion) return;
    std::vector<Unit*> area(helpers.begin(), helpers.end());
    for (Unit& o : units)
        if (o.alive && o.kind == UnitKind::Champion && o.team == k->team && !o.master && dist2(o.ux(), o.uy(), dead.ux(), dead.uy()) <= sq(R(K::DotaAssistRange)) &&
            std::ranges::find(area, &o) == area.end())
            area.push_back(&o);
    if (std::ranges::find(area, k) == area.end()) area.push_back(k);
    const std::int64_t shared = R(K::DotaAssistNwBase) + net_worth(dead) * R(K::DotaAssistNwPermille) / 1'000;
    for (Unit* h : area) reward(*h, dead, std::int32_t(R(K::DotaAssistGoldBase) + shared / std::int64_t(area.size())), 0);
}

// how long a champion is dead. The game's: 8 s + 2 s per level (60 s at most); the Dota-like tables [F 7.07 / 7.20; the rest M]
std::int64_t World::respawn_time_ms(const Unit& dead) const {
    static constexpr std::int16_t kNow[] = {12, 15, 18, 21, 24, 26, 28, 30, 32, 34, 36, 44, 46, 48, 50, 52, 54, 65, 70, 75, 80, 85, 90, 95, 100};  // [F]
    std::int64_t s = std::min<std::int64_t>(60, 8 + 2LL * dead.level);
    if (const std::int32_t set = R(K::DotaRespawnSet); allows(Mech::DotaEconomy) && set > 0) {
        const int l = std::clamp(dead.level, 1, 30);
        s = kNow[std::size_t(std::min(l, 25)) - 1];
        if (set == 3 && l <= 5) s = std::int64_t(l <= 3 ? 6 + 2 * (l - 1) : l == 4 ? 14 : 16);  // 6 / 8 / 10 / 14 / 16 (7.20)
        if (set == 2 && l <= 5) s = std::int64_t(l <= 3 ? 5 + 2 * (l - 1) : l == 4 ? 13 : 16);  // 5 / 7 / 9 / 13 / 16 (7.07)
        if (set == 1 && l <= 5) s = 8 + 2LL * (l - 1);                                         // 8 / 10 / 12 / 14 / 16 (before)
    }
    return std::max<std::int64_t>(1'000, s * 1'000 - 3'000);  // [U-495] (−3 s: the companion still fetches the body)
}

// D6 (buyback): the game's 200 + 40 × level; Dota-like base + net worth / n + level² × k + gold per minute of the match [F / M]
std::int32_t World::buyback_cost(const Unit& u) const {
    if (!allows(Mech::DotaEconomy)) return 200 + 40 * u.level;
    const std::int64_t div = R(K::DotaBuybackNwDiv);
    return std::int32_t(R(K::DotaBuybackBase) + (div > 0 ? net_worth(u) / div : 0) + std::int64_t(R(K::DotaBuybackLvlSq10)) * u.level * u.level / 10 +
                        std::int64_t(R(K::DotaBuybackPerMin)) * (now_ms / 60'000));
}

// gold for every champion from 0:00 (spread over the seconds: exact over time)
void World::dota_passive_gold() {
    if (tick % cfg.tick_hz != 0) return;
    const std::int64_t s = now_ms / 1'000, gpm = R(K::DotaGpm);
    for (Unit& u : units) {
        if (u.kind != UnitKind::Champion || u.master) continue;
        const int extra = u.neutral >= 0 && feature(kFeatNeutralItems) && neutral_items()[std::size_t(u.neutral)].mint ? R(K::DotaMintGpm) : 0;
        const auto rate = gpm + extra;
        earn_gold(u, std::int32_t(rate * s / 60 - rate * (s - 1) / 60));
    }
}

// a hero deny: an ally under the threshold with an enemy's damage over time on it may be killed by its own team (the enemy who put
// it gets the XP, nobody the gold) [F 7.36]
Unit* World::hero_deny_by(const Unit& u) {
    if (!allows(Mech::HeroDeny) || u.kind != UnitKind::Champion || !u.alive ||
        std::int64_t(u.hp) * 100 >= std::int64_t(u.stats.health.total()) * R(K::DotaHeroDenyHpPct))
        return nullptr;
    for (int i = 0; i < u.st.size(); ++i)
        if (is_dot(u.st[i].kind))
            if (Unit* by = find(u.st[i].source); by && by->team != u.team && by->kind == UnitKind::Champion) return by;
    return nullptr;
}

// [U-695] 7.31 [F]: a champion born in its fountain while an enemy champion stands in its base cannot be hurt until it gives an order
// or the enemies leave (rule dota.respawn_guard)
void World::dota_respawn_guard(Unit& u, bool born) {
    const auto enemy_in = [&] {
        return std::ranges::any_of(units, [&](const Unit& e) {
            const auto [fx, fy] = fountain(u.team);
            return e.alive && e.kind == UnitKind::Champion && e.team != u.team && e.team != Team::Neutral && dist2(e.ux(), e.uy(), fx, fy) <= sq(kShopRange);
        });
    };
    if (born) {
        if (!allows(Mech::DotaEconomy) || !R(K::DotaRespawnGuard) || u.kind != UnitKind::Champion || !enemy_in()) return;
        u.respawn_guard = true;
        u.st.add(StatusKind::Invulnerable, now_ms + 3'600'000, 0, u.id);
    } else if (u.respawn_guard && !enemy_in()) {
        u.respawn_guard = false;
        u.st.remove(StatusKind::Invulnerable);
    }
}

// [U-695] the shop's ward stock (7.23 [F]; dota.observer_stock / _start / _restock_s, the same for the sentry): a team starts with `start`,
// one more comes back every restock_s up to `stock`; a Dota-like ward bought takes one (the team charges of use_charge; take = false only
// asks, on copies)
bool World::take_ward_stock(Unit& u, const ItemDef& d, bool take) {
    if (!(d.section & kItemSecDota) || d.ward || (d.active != ItemActive::Ward && d.active != ItemActive::SentryWard) || !allowed().any_section(kSecDota)) return true;
    const bool obs = d.active == ItemActive::Ward;
    const std::size_t t = team_slot(u.team), k = obs ? 0 : 1;
    const std::int32_t most = R(obs ? K::DotaObserverStock : K::DotaSentryStock);
    const std::int64_t every = std::int64_t(R(obs ? K::DotaObserverRestockS : K::DotaSentryRestockS)) * 1'000;
    if (most <= 0) return true;  // (0: no stock rule)
    std::int8_t n = ward_stock[t][k];
    std::int64_t ready = ward_stock_ready[t][k];
    if (n < 0) n = std::int8_t(std::clamp(R(obs ? K::DotaObserverStart : K::DotaSentryStart), 0, most)), ready = n < most ? every : 0;  // (from 0:00)
    if (!use_charge(n, ready, most, every)) {
        refuse(u, std::format("none left in the shop: the next one in {} s", std::max<std::int64_t>(0, ready - now_ms + 999) / 1'000));
        return false;
    }
    if (take) ward_stock[t][k] = n, ward_stock_ready[t][k] = ready;
    return true;
}

// ---------------------------------------------------------------- the backpack and the teleport scroll slot [F 7.00 / 7.23]
int World::backpack_from() const {
    if (!allows(Mech::ItemBackpack)) return kItemSlots;
    return kBootsSlot - std::clamp(R(K::DotaBackpackSlots), 0, 3);
}

void World::move_item(Unit& u, int from, int to) {
    if (from < 0 || to < 0 || from >= kItemSlots || to >= kItemSlots || from == to || u.items[std::size_t(from)] < 0) return;
    const auto fits = [&](std::int16_t it, int slot) {  // the boots / special slots keep their kind; some items never go into the backpack
        if (it < 0) return true;
        const ItemDef& d = kItems[std::size_t(it)];
        if ((slot == kBootsSlot) != (d.group == ItemGroup::Boots)) return false;
        if (slot == kSpecialSlot && d.group != ItemGroup::Special && !(dota_tp_slot(d))) return false;
        if (slot != kSpecialSlot && d.group == ItemGroup::Special) return false;
        return !(in_backpack(slot) && (d.drop == 2 || d.aegis));  // (a gem, a rapier-like item, the cloak)
    };
    const std::size_t a = std::size_t(from), b = std::size_t(to);
    if (!fits(u.items[a], to) || !fits(u.items[b], from)) return refuse(u, "that item cannot go there");
    std::swap(u.items[a], u.items[b]), std::swap(u.item_charges[a], u.item_charges[b]), std::swap(u.item_state[a], u.item_state[b]);
    std::swap(u.item_cd_ms[a], u.item_cd_ms[b]), std::swap(u.item_stack[a], u.item_stack[b]), std::swap(u.item_impact[a], u.item_impact[b]);
    std::swap(u.bag_ready[a], u.bag_ready[b]);  // [U-692] the delay follows the item through swaps
    std::swap(u.bought_ms[a], u.bought_ms[b]);  // [U-745]
    const auto out = [&](std::size_t to_s, std::size_t from_s) {  // out of the backpack: it waits (not in a shop)
        if (u.items[to_s] >= 0 && in_backpack(int(from_s)) && !in_backpack(int(to_s)) && !in_shop(u)) u.bag_ready[to_s] = now_ms + R(K::DotaBackpackSwapMs);
    };
    out(b, a), out(a, b);
    recompute_stats(u);
}

// ---------------------------------------------------------------- neutral items from an offer (tokens, Spirit Stones)
bool World::neutral_available(std::size_t index) {
    return !neutral_items()[index].mint || (allows(Mech::DotaEconomy) && R(K::DotaMintGpm) > 0);
}

void World::neutral_offer(Unit& u, int tier) {
    const std::size_t t = team_slot(u.team);
    std::vector<int> pick;
    for (std::size_t i = kNeutralItems.size(); i < neutral_items().size(); ++i)
        if (neutral_items()[i].tier == tier && neutral_available(i) && !((neutral_got[t][i / 64] >> (i % 64)) & 1)) pick.push_back(int(i));
    u.offer.fill(-1);
    for (std::size_t k = 0; k < u.offer.size() && !pick.empty(); ++k) {
        const std::size_t r = random() % pick.size();
        u.offer[k] = std::int16_t(pick[r]);
        pick.erase(pick.begin() + std::ptrdiff_t(r));
    }
}

void World::neutral_pick(Unit& u, int choice) {
    if (choice < 0 || choice >= int(u.offer.size()) || u.offer[std::size_t(choice)] < 0) return;
    const std::int16_t it = u.offer[std::size_t(choice)];
    if (!neutral_available(std::size_t(it))) return;
    if (R(K::DotaNeutralEra) == 3) {  // (tier 1: 5 stones, the others 10 [F PN 7.38])
        const std::int32_t cost = R(K::DotaMadstoneCost) * (neutral_items()[std::size_t(it)].tier > 1 ? 2 : 1);
        if (u.stones < cost) return refuse(u, std::format("{} Spirit Stones needed", cost));
        u.stones = std::int16_t(u.stones - cost);
    }
    const std::size_t t = team_slot(u.team);
    neutral_got[t][std::size_t(it) / 64] |= 1ull << (std::size_t(it) % 64);
    if (u.neutral >= 0) drop_pickup(1, u.neutral, 0, u.ux(), u.uy());  // (the old one on the ground: an ally may take it)
    u.neutral = std::int8_t(it);
    u.offer.fill(-1);
    ++uses.neutral_items;  // [U-695]
    add_feed(std::format("{} takes a tier {} neutral item", u.name, neutral_items()[std::size_t(it)].tier));
    recompute_stats(u);
}

// the old Attribute Bonus (6.88): a skill point for +2 to every attribute, 10 times at most [F 7.00: removed]
void World::dota_attribute_bonus(Unit& u) {
    if (!R(K::DotaAttributeBonus) || !allows(StatKey::Strength)) return refuse(u, "there is no Attribute Bonus in this match");
    if (u.skill_points <= 0) return refuse(u, "no skill point to spend");
    if (u.attr_bonus >= 10) return refuse(u, "the Attribute Bonus is full");
    ++u.attr_bonus, --u.skill_points;
    recompute_stats(u);
}

// every tick, per champion: cooldowns run slower in the backpack; enough Spirit Stones: a neutral item of the newest tier to pick
void World::step_dota_economy(Unit& u) {
    bool equipped = false;
    for (auto& ready : u.bag_ready)
        if (ready && now_ms >= ready) ready = 0, equipped = true;
    if (equipped) recompute_stats(u);  // [U-692] enable the items' stats again
    if (u.respawn_guard && tick % 16 == 0) dota_respawn_guard(u, false);  // [U-695] the enemies left the base
    if (const int from = backpack_from(); from < kBootsSlot)
        for (int s = from; s < kBootsSlot; ++s)
            if (u.items[std::size_t(s)] >= 0 && u.item_cd_ms[std::size_t(s)] > now_ms)
                u.item_cd_ms[std::size_t(s)] += per_tick(10 * (100 - std::clamp(R(K::DotaBackpackCdPct), 0, 100)), tick, cfg.tick_hz);
    if (R(K::DotaNeutralEra) == 3 && feature(kFeatNeutralItems) && allows(Mech::ItemDropping) && u.offer[0] < 0 && u.stones >= R(K::DotaMadstoneCost) &&
        tick % cfg.tick_hz == 0 && R(K::DotaNeutralItems)) {
        if (const int tier = neutral_tier(true); tier > 0 && (u.neutral < 0 || neutral_items()[std::size_t(u.neutral)].tier < tier)) neutral_offer(u, tier);
    }
}

}  // namespace em
