// Gold, XP, levels, skill points, shop, item actives [X-11][U-80][U-81][U-111][U-120][U-122][X-46][X-100].
#include <algorithm>
#include <format>
#include "game/match/layout.hpp"
#include "game/match/dota_rules.hpp"
#include "game/world.hpp"
#include "game/loadout/domination.hpp"
#include "game/loadout/classic_hooks.hpp"
#include "game/loadout/reforged.hpp"
#include "game/loadout/inspiration.hpp"
#include "game/loadout/rune_page.hpp"
#include "game/versions.hpp"

#include "game/mechanics/item_actives.hpp"

namespace em {

std::int64_t World::give_xp(Unit& u, std::int64_t xp) {
    if (u.kind != UnitKind::Champion || xp <= 0) return 0;
    const Element el = champions()[std::size_t(u.champ)].element;
    xp = xp * sky_boost(el, sky).xp_pct / 100;  // [U-122] full moon / comet benders level faster
    xp = xp * (100 + champions()[std::size_t(u.champ)].xp_pct) / 100;  // [U-614] its own XP rule
    xp = xp * (10'000 + u.xp_more) / 10'000;  // [sec-roles] [U-687] a Ridge Guard's finished trial
    if (u.loadout.league.era == 1) xp += xp * u.classic_state.extras.xp_pct / 10'000;
    xp = mode_xp(u, xp);  // [U-691] [sec-modes] the mode's XP %, its level cap, bouts
    if (xp <= 0) return 0;
    return credit_xp(u, xp);
}

// Explicit grants are already measured in earned XP. Never multiply a bank transfer twice.
std::int64_t World::credit_xp(Unit& u, std::int64_t xp) {
    u.xp += xp;
    std::int32_t lvl = std::int32_t(level_at_xp(u.xp));  // [U-111] no cap …
    const std::int32_t rule_cap = rule_value(RuleKey::LevelCap) / 100;
    if (const std::int32_t cap = rule_cap > 0 ? rule_cap : trials_on() ? lol::kTrialLevelCap : 0; cap > 0) lvl = std::min(lvl, cap + u.cap_add);  // [sec-roles] … unless the rule sets one ([cmp-lol] or the trials: 18)
    if (lvl > u.level) {
        u.skill_points += lvl - u.level;
        const int old_mana = u.res_max;
        u.level = lvl;
        recompute_stats(u);
        // Only a level grant fills the new capacity. Equipment swaps also recompute stats.
        if (u.stats.resource == ResourceKind::Mana && champions()[std::size_t(u.champ)].res_max_lvl > 0 && u.res_max > old_mana)
            u.res = std::int32_t(std::min<std::int64_t>(u.res_max, std::int64_t(u.res) + u.res_max - old_mana));
        smite_evolve(u);  // [U-657]
        bot_talents(u);   // [U-732] a bot's due talent first (it costs a skill point)
        if (u.bot) bot_level_up(u);  // bots spend points at once ([U-752] in their level's order: bots.cpp)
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

// [leftovers] the one door for gold that is EARNED (income, bounties, plates, rewards): purse and statistic together, so the post-game
// graph and table count every source. Not for what only moves gold around: a sale, an undo, a refund, a gift taken from the giver's purse
void World::earn_gold(Unit& u, std::int32_t gold) {
    u.gold += gold;
    u.stat_gold += gold;
}

// [U-159][X-109] gold + XP for a kill; the client shows "+21g +60xp" where it died
void World::reward(Unit& c, const Unit& dead, std::int32_t gold, std::int64_t xp) {
    earn_gold(c, gold);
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
    if (s < Slot::Q || s > Slot::Y) return refuse(u, "P and the specials need no points");  // specials come ready [U-71]
    if (u.skill_points <= 0) return refuse(u, "no skill points (1 per level)");
    if (u.innate() == Innate::Arsenal && s == Slot::R) return refuse(u, "ultimate ranks are automatic");
    if (u.possession_until && s <= Slot::R) return refuse(u, "spend points after the form ends");
    AbilityRt& a = u.ab[std::size_t(s)];
    // [U-291] every skill's own rule (ultimates: 6 / 12 / 18 …; others: 2 before 6, 3 before 12 …)
    // A collected active only lends its cast. Spend points on the original
    // passive's rank curve and keep the new rank when the loan ends.
    auto& loan = u.lent[std::size_t(s)];
    const bool collected = loan.on && loan.once && loan.keep && loan.keep->kind == SkillKind::Passive &&
                           loan.keep->steal_to == 9 && loan.keep->grant_ms > 0;
    const SkillDef* d = collected ? loan.keep : u.skill[std::size_t(s)];
    if (!d || !skill_rankable(*d)) return refuse(u, "no skill here");
    if (d->rank_limit && a.rank >= d->rank_limit) return refuse(u, "Max rank");
    if (a.rank >= skill_max_rank(*d, u.level)) {
        const int step = d->rank_step ? d->rank_step : 6;
        const int unlock = d->unlock_level ? d->unlock_level : d->ultimate ? 6 : 1;
        const int next = d->ultimate || d->rank_limit ? unlock + a.rank * step : std::max(unlock, (u.level / step + 1) * step);
        return refuse(u, std::format("{}: next rank at level {}", d->name, next));
    }
    const int old_stock = skill_charges(*d,a.rank);
    ++a.rank;
    if (collected) loan.keep_rank = a.rank;
    // A new charge slot is available immediately, even during recharge.
    // Preserve the shorter inter-cast lock and the existing recharge clock.
    if (old_stock && a.charges_used>=old_stock && skill_charges(*d,a.rank)>old_stock)
        a.cd_end_ms = std::min(a.cd_end_ms,a.last_cast_ms+d->charge_gap_ms);
    --u.skill_points;
    if (u.innate() == Innate::Arsenal) recompute_stats(u);
}

static_assert(kItemMechSpellImmunity == std::uint8_t(Mech::SpellImmunity) && kItemMechAuras == std::uint8_t(Mech::Auras) &&
              kItemMechWards == std::uint8_t(Mech::Wards) && kItemMechRelics == std::uint8_t(Mech::Relics) &&
              kItemMechStasis == std::uint8_t(Mech::Stasis) && kItemMechSmiteItems == std::uint8_t(Mech::SmiteItems) &&
              kItemMechConsumables == std::uint8_t(Mech::Consumables) && kItemMechEffects == std::uint8_t(Mech::ItemEffects) &&  // [U-614][U-656][U-657]
              kItemMechDeployables == std::uint8_t(Mech::Deployables) &&  // [fin-sections]
              kItemMechJunglePets == std::uint8_t(Mech::JunglePets) && kItemMechJungleRules == std::uint8_t(Mech::JungleRules) &&  // [sec-roles]
              kItemMechSupportQuest == std::uint8_t(Mech::SupportQuest) && kItemMechMinionFx == std::uint8_t(Mech::MinionItemEffects) &&
              kItemMechSoloObjective == std::uint8_t(Mech::SoloObjective));  // [U-690] (sec-smite)
static_assert(kItemSecCore == kSecCore && kItemSecLeague == kSecLeague && kItemSecDota == kSecDota && kItemSecSmite == kSecSmite);  // [U-656]

bool item_allowed(const ItemDef& d) {  // [U-591] (an active, a scepter or true sight is something of its own: it stays)
    if (d.masterwork && !allows(Mech::Forging)) return false;  // [U-614] only forged (stasis items: ItemDef::mech)
    if (league_combat()) {
        // Check every grant, including timed effects and stacks. An active never authorizes foreign stats.
        if (d.section != kItemSecLeague || d.scepter || d.shard || d.courier || d.dropped || d.evolution) return false;
        if (d.passive != ItemPassive::None || d.elemental_lethality || d.elemental_penetration || d.secret || d.aegis) return false;
        const auto legal = [](const ItemDef::More& m) { return m.key == StatKey::Count || allows(m.key); };
        if (!std::ranges::all_of(d.more, legal) || !std::ranges::all_of(d.use_stats, legal) ||
            (d.stack_key != StatKey::Count && !allows(d.stack_key))) return false;
        Stats bonus;
        add_item(bonus, d);
        // Haste is a single stat backed by both cooldown fields. Reject direct legacy grants.
        if (d.elemental_haste || d.non_elemental_haste) return false;
        const auto& permitted = allowed();
        for (int i = 0; i < int(StatKey::Count); ++i) {
            const auto key = StatKey(i);
            if (key == StatKey::ElementalHaste || key == StatKey::NonElementalHaste) continue;
            if (!permitted.stat(key) && stat_value(bonus, key) != stat_value(Stats{}, key)) return false;
        }
        return true;
    }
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

namespace {
bool available(const ItemDef& d, std::uint16_t features, std::uint8_t ruleset, int depth, bool held) {
    if (d.gift!=RuneGift::None) return held;  // earned, never sold in the shop
    const bool strict = league_combat();
    if (strict && (depth >= 8 || d.section != kItemSecLeague || (d.masterwork && !held))) return false;
    if (d.classic_only && !classic_rules(ruleset)) return false;
    if (d.evolution) return false;  // [U-657] only reached by evolving
    if (d.dropped) return false;    // [sec-dota] only dropped (the Colossus, the Lotus Ponds)
    if (d.shard && (!allows(Mech::Shard) || !dota_rule(RuleKey::DotaShard))) return false;  // [sec-dota] (before 7.28: none)
    if (d.courier && (!allows(Mech::CourierLevels) || dota_rule(RuleKey::DotaCourierMode) != 1 || !dota_rule(RuleKey::DotaCourierCost))) return false;  // [sec-dota] the old team courier
    // [U-656][U-657] a core version and its section version are never sold together (two switches, see ItemDef):
    if (d.section && !allowed().any_section(d.section)) return false;     // a League / Dota version: only where its section is on
    if (d.replaced_in && allowed().any_section(d.replaced_in)) return false;  // a League / Dota core version: not where its section takes over
    if (d.not_with < std::uint8_t(Mech::Count) && allows(Mech(d.not_with))) return false;  // a Smite core version: not where its Smite version is sold
    if (!item_allowed(d)) return false;  // [U-591] everything it gives is disallowed here
    if (d.era_kind == 4) {  // [U-693] Smite-like legacy equipment
        const auto era = World::smite_era();
        if (!allows(Mech::SmiteLegacy) || era < d.era_min || era > d.era_max) return false;
    }
    if (!lol_item_era_ok(d)) return false;  // [sec-roles] [U-693] an item of another era
    const bool starter = strict && held && mode_on(MB::Economy) && name_listed(mode_rules().shop_start, d.name) &&
                         !name_listed(mode_rules().shop_deny, d.name);
    if (!starter && !mode_item_allowed(d)) return false;
    if (d.mech < std::uint8_t(Mech::Count) && !allows(Mech(d.mech))) return false;  // [U-614] its mechanic is not allowed here
    if (d.eras && !(d.eras & era_bit(current_ward_era()))) return false;  // [sec-vision] [U-693] a ward item of another League era
    if (d.start_with && d.consumed) return false;                          // [sec-vision] a gift at the start only (Explorer's ward)
    features &= allowed_features();     // [U-591]
    if ((d.feature & features) != d.feature) return false;
    if (!d.mod.empty() && !mod_enabled(d.mod)) return false;
    if (strict) {
        // A missing, cyclic or out-of-catalogue component invalidates the entire purchase, even with full gold.
        for (const auto part : d.from) {
            if (part.empty()) continue;
            const int index = item_index(part);
            if (index < 0 || !available(kItems[std::size_t(index)], features, ruleset, depth + 1, false)) return false;
        }
    }
    return true;
}
}  // namespace

bool item_available(const ItemDef& d, std::uint16_t features, std::uint8_t ruleset) {
    return available(d, features, ruleset, 0, false);
}

bool league_inventory_item(const ItemDef& d) {
    return !league_combat() || available(d, allowed_features(), std::uint8_t(RuleSet::LeagueLike), 0, true);
}

bool league_inventory_item(int index) {
    if (index < 0 || std::size_t(index) >= kItems.size()) return false;
    if (!league_combat()) return true;
    // The full check visits component recipes. Never call back into equipment or look up a temporary ItemDef.
    struct Cache {
        const MapDef* map = nullptr;
        std::uint64_t revision = 0;
        unsigned gen = 0;
        std::vector<std::int8_t> permitted;
    };
    thread_local Cache cache;
    if (cache.revision != item_revision || cache.gen != rules_gen() || cache.map != &cur_map() || cache.permitted.size() != kItems.size()) {
        cache.map = &cur_map();
        cache.revision = item_revision;
        cache.gen = rules_gen();
        cache.permitted.assign(kItems.size(), -1);
    }
    auto& ok = cache.permitted[std::size_t(index)];
    if (ok < 0) ok = league_inventory_item(kItems[std::size_t(index)]);
    return ok != 0;
}

// [U-245][U-508][U-321] the carry limits of a new item: one of it, one of its group, one mythic ("" = fine; `used`: bag places that go as
// its parts and do not count). [final-sim] one place for buying and picking up from the ground (a pick-up skipped them: two mythics,
// and both counted for the item sets). [U-745] the rule itself is bag_limit: the shop window marks what the sim would refuse
std::string bag_limit(const Bag& bag, std::span<const std::int16_t> coming, int item, const std::array<bool, kItemSlots>& used, bool second) {
    const ItemDef& d = kItems[std::size_t(item)];
    // [U-745] League-like: one of each legendary item [S wiki.leagueoflegends.com/en-us/Item_group]
    const bool one = d.unique || d.limit == BuyLimit::One || (allowed().any_section(kSecLeague) && item_tier(d) == ItemTier::Legendary);
    int relics = 0;  // [U-693] A recipe replaces its components. Only the resulting relic counts.
    // [U-245] buy limits (items used up as parts do not count)
    for (std::size_t s = 0; s < bag.size(); ++s) {
        const std::int16_t it = bag[s];
        if (it < 0 || used[s]) continue;
        if (d.mech == kItemMechRelics && kItems[std::size_t(it)].mech == kItemMechRelics && ++relics >= 2)
            return "you can carry only two relics";
        if (one && it == item && !second) return "you can carry only one of this item";
        if (d.limit == BuyLimit::OnePerGroup && kItems[std::size_t(it)].group == d.group)
            return "you can carry only one item of this kind (e.g. one pair of boots)";
    }
    // [U-508] what the courier is bringing counts too: two "only one" items could be ordered on the way ([U-657] the stash and
    // what the courier carries)
    for (const std::int16_t it : coming) {
        if (it < 0) continue;
        if (d.mech == kItemMechRelics && kItems[std::size_t(it)].mech == kItemMechRelics && ++relics >= 2)
            return "you can carry only two relics";
        if (one && it == item) return "you can carry only one of this item";
        if (d.limit == BuyLimit::OnePerGroup && kItems[std::size_t(it)].group == d.group)
            return "you can carry only one item of this kind (e.g. one pair of boots)";
    }
    if (d.mythic) {  // [fin-sections] [U-321] one mythic item per champion (carried, in the stash or on the courier; parts used up do not count)
        for (std::size_t s = 0; s < bag.size(); ++s)
            if (bag[s] >= 0 && !used[s] && kItems[std::size_t(bag[s])].mythic) return "you can carry only one mythic item";
        for (const std::int16_t it : coming)
            if (it >= 0 && kItems[std::size_t(it)].mythic) return "you can carry only one mythic item";
    }
    return {};
}

std::string World::carry_limit(const Unit& u, int item, const std::array<bool, kItemSlots>& used, bool second) const {
    std::vector<std::int16_t> coming(u.stash.begin(), u.stash.end());
    for (const Courier& c : couriers)
        if (c.owner == u.id) coming.insert(coming.end(), c.carry.begin(), c.carry.end());
    return bag_limit(u.items, coming, item, used, second);
}

// [U-322] where a bought item goes: boots → the boots slot, special items → the special slot, the rest → slots 1…8
int buy_slot(const Bag& bag, const ItemDef& d, const std::array<bool, kItemSlots>& used) {
    const auto open = [&](std::size_t s) { return bag[s] < 0 || used[s]; };
    if (d.group == ItemGroup::Boots) return open(kBootsSlot) ? kBootsSlot : -1;
    if (d.group == ItemGroup::Special) {
        // [sec-vision] [U-688] a trinket replaces another trinket in the special slot (one trinket: the level-9 swap)
        const std::int16_t cur = bag[kSpecialSlot];
        if (open(kSpecialSlot) || (d.recharge_ms > 0 && kItems[std::size_t(cur)].recharge_ms > 0 && kItems[std::size_t(cur)].name != d.name)) return kSpecialSlot;
        if (d.mech != std::uint8_t(Mech::Relics)) return -1;  // ([U-657] the second relic goes into an item slot: Smite carries two)
    }
    if (dota_tp_slot(d) && open(kSpecialSlot)) return kSpecialSlot;
    for (std::size_t s = 1; s < std::size_t(dota_bag_end(d)); ++s)
        if (open(s)) return int(s);
    return -1;
}

// [X-100][U-617][U-657][U-745] where `d` may be bought from the places `at` (World::shop_places): the bag, the stash, or nowhere
int buy_place(const ItemDef& d, std::uint8_t at, std::string_view* why) {
    const bool secret = d.secret && allows(Mech::SecretShop);  // [U-657] Dota-like: secret shop items only at a secret shop
    if (secret && !(at & kShopAtSecret)) {
        if (why) *why = "sold only at a secret shop (a gold circle in the jungle)";
        return -1;
    }
    // ([sec-dota] [U-693] the old side shops: the basic items; [sec-modes] a mode's shop phase, [U-614] forging: anywhere)
    if (secret || (at & (kShopAtMain | kShopAtDead | kShopAtAnywhere | kShopAtForge)) || (!has_parts(d) && (at & kShopAtSide))) return 0;
    if (at & kShopAtCourier) return 1;  // [U-478] paid now, the courier brings it
    if (why) *why = at & kShopAtSecret ? "the secret shop sells only its own items" : "stand inside the shop ring at your shop";
    return -1;
}

std::uint8_t World::shop_places(const Unit& u) const {
    std::uint8_t at = 0;
    if (in_shop(u)) at |= kShopAtMain;
    if (!u.alive) at |= kShopAtDead;
    if (u.alive && in_secret_shop(u)) at |= kShopAtSecret;
    if (u.alive && in_side_shop(u)) at |= kShopAtSide;
    if (mode_buy_anywhere()) at |= kShopAtAnywhere;
    if (lol_forge_here(u)) at |= kShopAtForge;
    else if (u.alive && feature(kFeatCourier)) at |= kShopAtCourier;
    if (!mode_buy_refused(u).empty()) at |= kShopAtClosed;  // ([sec-modes] shop.buy: buy() says why)
    return at;
}

void World::buy(Unit& u, int item) {
    if (item < 0 || item >= int(kItems.size())) return;
    const ItemDef& d = kItems[std::size_t(item)];
    if (d.group == ItemGroup::Special && u.innate() == Innate::Effigy) return refuse(u, "Your passive occupies this slot.");
    std::string_view why;
    const int place = buy_place(d, shop_places(u), &why);  // [U-745] (one rule with the shop window)
    if (place < 0 && d.secret && allows(Mech::SecretShop)) return refuse(u, std::string(why));  // (the secret items' own reason first)
    if (const std::string_view mode_why = mode_buy_refused(u); !mode_why.empty()) return refuse(u, std::string(mode_why));  // [U-691] [sec-modes] shop.buy
    if (place < 0) return refuse(u, std::string(why));
    const bool by_courier = place == 1;
    if (!item_available(d, cfg.features, cfg.ruleset)) return refuse(u, "this item is switched off in this match / version");  // [U-416][U-478]
    if (d.masterwork) return refuse(u, "a masterwork is only forged, never sold");  // [U-614]
    if (d.level_req && u.level < d.level_req) return refuse(u, std::format("sold from champion level {}", d.level_req));  // [sec-vision] [U-688] level-9 trinkets
    if (d.carry_max)  // [sec-vision] [U-688] at most this many carried (control wards: 2)
        for (std::size_t s = 0; s < u.items.size(); ++s)
            if (u.items[s] == item && u.item_charges[s] + std::max<int>(1, d.charges) > d.carry_max) return refuse(u, std::format("you may carry only {} of these", d.carry_max));
    if (d.group==ItemGroup::Boots && inspiration::boots_locked(u)) return refuse(u,"Wait for Magical Footwear.");
    if (const char* why = lol_buy_refuses(u, d)) return refuse(u, why);  // [sec-roles] [U-687] positions, jungle items, support items
    if (d.courier) {  // [sec-dota] [U-693] the old team courier: bought once for the team, no item in the bag
        if (std::ranges::any_of(couriers, [&](const Courier& c) { const Unit* o = find(c.owner); return o && o->team == u.team; }))
            return refuse(u, "your team already has its courier");
        if (u.gold < d.cost) return refuse(u, "not enough gold");
        u.gold -= d.cost;
        const auto [fx_, fy_] = fountain(u.team);
        couriers.push_back({u.id, fx_, fy_});
        add_feed(std::format("{} buys the team's courier", u.name));
        return;
    }
    // [U-261] parts I carry are used up; I pay only the rest
    BuyPlan plan = plan_buy(u.items, item);
    plan.price = dota_item_price(d, lol_price(u, d, plan.price));  // [sec-roles] a cheaper ward after the Lotus Keeper's trial ([U-695] Dota-like ward prices)
    if (u.gold+inspiration::credit(u.loadout.league,now_ms) < plan.price) return refuse(u, "not enough gold");
    // [sec-roles] [U-687] a finished Lotus Keeper carries a second ward item in the role quest slot
    const bool second = u.items[kRoleSlot] < 0 && lol_role_slot_takes(u, d) && std::ranges::count(u.items, std::int16_t(item)) == 1;
    if (const std::string why = carry_limit(u, item, plan.used, second); !why.empty()) return refuse(u, why);  // [final-sim] (one place: buying, picking up)
    if (!take_ward_stock(u, d, false)) return;  // [U-695] the Dota-like ward stock (dota_economy.cpp; taken below when it is bought)
    if (by_courier) {  // [U-478] paid now; the parts go with the courier ([U-657] the item waits in the stash, the courier brings it)
        if (!to_stash(u, item)) return refuse(u, "the stash is full");
        for (std::size_t s = 0; s < u.items.size(); ++s)
            if (plan.used[s]) put_in_bag(u, int(s), -1, 0);
        u.gold -= plan.price;
        inspiration::bought(*this,u,d);
        take_ward_stock(u, d, true);
        recompute_stats(u);
        return;
    }
    if (!has_parts(d) && stack_charges(u, item)) {  // [U-657] more charges of an item I carry: no new slot
        u.gold -= plan.price;
        inspiration::bought(*this,u,d);
        take_ward_stock(u, d, true);
        return;
    }
    // [U-322][U-745] where it goes (buy_slot: one rule with the shop window); [sec-vision] [U-688] a trinket swaps the trinket there
    int free_slot = buy_slot(u.items, d, plan.used);
    if (free_slot < 0 && (u.items[kRoleSlot] < 0 || plan.used[kRoleSlot]) && lol_role_slot_takes(u, d)) free_slot = kRoleSlot;  // [sec-roles] [U-687] the role quest slot
    if (free_slot < 0)
        return refuse(u, d.group == ItemGroup::Boots ? "the boots slot is taken" : d.group == ItemGroup::Special ? "the special slot is taken"
                                                                                  : "inventory full (8 items)");
    for (std::size_t s = 0; s < u.items.size(); ++s)
        if (plan.used[s] || (int(s) == free_slot && u.items[s] >= 0)) put_in_bag(u, int(s), -1, 0);
    put_in_bag(u, free_slot, std::int16_t(item), d.charges);  // [U-657] with its charges
    u.bought_ms[std::size_t(free_slot)] = now_ms;             // [U-745] (the Dota-like full sell-back)
    u.gold -= plan.price;
    inspiration::bought(*this,u,d);
    take_ward_stock(u, d, true);
    lol_bought(u, free_slot);  // [sec-roles] [U-687] tier 3 boots for a Heart Bender, an enchantment
    recompute_stats(u);  // (it adds the new max HP to the current HP, like LoL)
}

// [U-745] League's "Purchase Components" [S wiki.leagueoflegends.com/en-us/Shop]: the whole item when I can pay for it, else the parts I
// lack that I can pay for, the dearest first (then left to right), a part's own parts when it is too dear; parts I carry are never bought
// again. (One order, one undo step: command() runs it in shop_step.)
void World::buy_parts(Unit& u, int item) {
    if (item < 0 || item >= int(kItems.size())) return;
    if (!item_available(kItems[std::size_t(item)], cfg.features, cfg.ruleset)) return buy(u, item);
    const auto affordable = [&](int id) {
        const auto& def = kItems[std::size_t(id)];
        const int price = dota_item_price(def, lol_price(u, def, plan_buy(u.items, id).price));
        return u.gold + inspiration::credit(u.loadout.league, now_ms) >= price;
    };
    if (!has_parts(kItems[std::size_t(item)]) || affordable(item)) return buy(u, item);
    bool tried = false;
    std::array<bool, kItemSlots> mine{};  // bag places already counted as parts of the item
    const auto have = [&](int it) {
        for (std::size_t s = 0; s < u.items.size(); ++s)
            if (!mine[s] && u.items[s] == it) return mine[s] = true;
        return false;
    };
    const auto lacking = [&](const auto& self, int it) -> void {
        std::array<int, kRecipeSlots> parts;
        parts.fill(-1);
        for (std::size_t k = 0; k < parts.size(); ++k)
            if (!kItems[std::size_t(it)].from[k].empty()) parts[k] = item_index(kItems[std::size_t(it)].from[k]);
        std::ranges::stable_sort(parts, std::greater<>{}, [](int p) { return p < 0 ? -1 : kItems[std::size_t(p)].cost; });
        for (const int p : parts) {
            if (p < 0 || have(p)) continue;
            if (const std::int32_t before = u.gold; affordable(p)) {
                tried = true;
                buy(u, p);
                if (u.gold != before) {
                    have(p);
                    continue;
                }
            }
            self(self, p);
        }
    };
    lacking(lacking, item);
    if (!tried) refuse(u, "not enough gold for any of its parts");  // (a part tried and refused: buy() said why)
}

// [U-745] the starters (League: Doran's items, the Cull, Dark Seal) and consumables sell for less ([S wiki.leagueoflegends.com Gold]);
// the Dota-like section: 50 %, the full price for a while after buying (not after using it or dying; [S liquipedia.net/dota2/Item_Selling]);
// the Smite-like section: 66 % ([S smite.fandom.com/wiki/Items]). A charged item sells for what is left of it ([U-657]).
std::int32_t World::sell_value(const Unit& u, int slot, std::string_view* why) const {
    const auto no = [&](std::string_view w) {
        if (why) *why = w;
        return -1;
    };
    if (slot < 0 || slot >= kItemSlots || u.items[std::size_t(slot)] < 0) return no({});
    if (!(shop_places(u) & kShopAtSells)) return no("stand inside the shop ring to sell");  // [X-100][U-617] ([sec-dota] any shop of the map)
    const ItemDef& d = kItems[std::size_t(u.items[std::size_t(slot)])];
    if (d.gift==RuneGift::Biscuit) return 5*u.item_charges[slot];
    if (d.gift!=RuneGift::None) return no("this item cannot be sold");
    // [U-784] A mode-only starter such as the Crescent Lamp has no replacement in the shop.
    if (d.mode_only && mode_on(MB::Economy) && name_listed(mode_rules().shop_start, d.name) && !mode_item_allowed(d)) return no("this item cannot be sold");
    if (d.unsellable && (allows(Mech::SupportQuest) || allows(Mech::JunglePets))) return no("this item cannot be sold");  // [sec-roles] [U-687]
    const std::int64_t worth = d.charges ? std::int64_t(d.cost) * u.item_charges[std::size_t(slot)] / d.charges : d.cost;
    std::int64_t pct = rule_value(item_starter(d) || d.consumed ? RuleKey::SellStarterPct : RuleKey::SellPct);  // (hundredths of %)
    if (allowed().any_section(kSecSmite)) pct = rule_value(RuleKey::SmiteSellPct);
    if (allowed().any_section(kSecDota)) {
        const std::int64_t at = u.bought_ms[std::size_t(slot)];
        pct = at > 0 && now_ms - at < std::int64_t(dota_rule(RuleKey::DotaSellFullS)) * 1'000 ? 10'000 : rule_value(RuleKey::DotaSellPct);
    }
    return std::int32_t(worth * pct / 10'000);
}

void World::sell(Unit& u, int slot) {
    std::string_view why;
    const std::int32_t gold = sell_value(u, slot, &why);
    if (gold < 0) {
        if (!why.empty()) refuse(u, std::string(why));
        return;
    }
    u.gold += gold;
    if (kItems[u.items[slot]].gift==RuneGift::Biscuit && rune_page::has(u.loadout.league,8345))
        u.inspiration_state.eaten+=u.item_charges[slot];
    put_in_bag(u, slot, -1, 0);
    recompute_stats(u);
}

// [U-619] a buy / sell at a shop (or while dead) is remembered, so it can be undone (a courier order and forging are not)
void World::shop_step(Unit& u, const std::function<void()>& act) {
    const auto before = u.items;
    const auto charges = u.item_charges;
    const std::int32_t gold = u.gold;
    const bool here = shop_places(u) & kShopAtSells;
    if (!u.shop_log.empty() && !shop_log_ok(u)) u.shop_log.clear();  // ([U-745] a stale history goes before the new step)
    const auto eaten=u.inspiration_state.eaten;
    act();
    if (eaten!=u.inspiration_state.eaten) { u.shop_log.clear(); return; }
    if (!here || (before == u.items && charges == u.item_charges)) return;  // ([U-745] more charges of a carried potion: a step too)
    u.shop_log.push_back({before, u.items, charges, u.item_charges, gold - u.gold});
    if (u.shop_log.size() > 50) u.shop_log.erase(u.shop_log.begin());
}

// [U-745] League's undo [S wiki.leagueoflegends.com/en-us/Shop]: free, newest first, until I leave the shop, fight (deal or take damage
// from an enemy: deal_damage), use an item (use_item), or my bag changes some other way (an item given, used up, transformed, moved)
bool World::shop_log_ok(const Unit& u) const {
    return !u.shop_log.empty() && u.shop_log.back().after == u.items && (shop_places(u) & kShopAtSells);
}

void World::undo_shop(Unit& u) {
    if (!shop_log_ok(u)) {
        u.shop_log.clear();
        return refuse(u, "nothing to undo");
    }
    const Unit::ShopStep st = u.shop_log.back();
    u.shop_log.pop_back();
    for (std::size_t s = 0; s < u.items.size(); ++s) {
        if (u.items[s] != st.before[s]) put_in_bag(u, int(s), st.before[s], st.ch_before[s]);  // ([U-657][U-745] with the charges it had)
        else if (st.after[s] == st.before[s] && st.ch_after[s] != st.ch_before[s])         // (a stacked buy: what it added goes)
            u.item_charges[s] = std::uint8_t(std::clamp(int(u.item_charges[s]) - int(st.ch_after[s]) + int(st.ch_before[s]), 0, 255));
    }
    u.gold += st.gold_cost;
    recompute_stats(u);
}

std::int32_t World::item_range(const Unit& u, int slot) const {
    if (slot < 0 || slot >= kItemSlots || u.items[std::size_t(slot)] < 0) return 0;
    const ItemActive a = kItems[std::size_t(u.items[std::size_t(slot)])].active;
    if (a == ItemActive::Deploy) return kWardRange;  // [fin-sections] a deployable: placed this near me
    const ItemDef& d = kItems[std::size_t(u.items[std::size_t(slot)])];  // [sec-vision] a ward's own reach (a Farsight-like one: 4 000), a sweep at a point
    if (d.gift==RuneGift::Absorb) return 550;
    if (gear::links_ally(d)) return d.prange;
    if (a == ItemActive::Use && d.use_enemy_range > 0) return d.use_enemy_range;
    if (a == ItemActive::Banner) return 1'200;       // [sec-dota] the Nation Banner
    if ((a == ItemActive::Ward || a == ItemActive::SentryWard || (a == ItemActive::Sweep && d.sweep_point)) && allows(Mech::Wards))
        return classic510::extend(d.prange > 0 ? d.prange : kWardRange, d.group == ItemGroup::Special ? u.classic_state.extras.trinket_pct : 0);
    return 0;
}

// Validate the real target both for owned items and one-use copies.
static bool active_target(const World& world, const Unit& u, const Unit* enemy, int reach) {
    return enemy && enemy->kind == UnitKind::Champion && world.hostile(u, *enemy) &&
           world.targetable(*enemy) && world.visible_to(u.team, *enemy) &&
           dist2(u.ux(), u.uy(), enemy->ux(), enemy->uy()) <= std::int64_t(reach) * reach;
}

void World::use_item(Unit& u, int slot, std::int32_t target_x, std::int32_t target_y, std::uint32_t target) {
    if (slot < 0 || slot >= kItemSlots) return;
    const bool phase_boots = slot == kBootsSlot && u.items[slot] >= 0 &&
                             kItems[std::size_t(u.items[slot])].league_id == 223005;
    if (slot==kBootsSlot && !phase_boots && (u.loadout.league.era!=2 || !rune_page::has(u.loadout.league,8124))) return;
    if (phase_boots && u.phase_until > now_ms) return;
    struct Used {  // [U-740] the item was used (its cooldown, charges or the item itself changed): last_item_ms
        Unit& u;
        std::size_t s;
        std::int64_t now, cd = u.item_cd_ms[s];
        std::int32_t item = u.items[s], charges = u.item_charges[s];
        ~Used() {
            if (u.item_cd_ms[s] != cd || u.items[s] != item || u.item_charges[s] != charges) u.last_item_ms = now;
        }
    } used{u, std::size_t(slot), now_ms};
    // [U-508] the rider cannot act, a stunned / hexed champion cannot drink or throw anything (only the cast path checked this)
    if (u.riding || !u.alive || !u.st.can_cast()) return refuse(u, "you can't use items now");  // ([U-614] not when dead)
    if (u.items[std::size_t(slot)] < 0 || u.item_cd_ms[std::size_t(slot)] > now_ms) return;
    if (in_backpack(slot)) return refuse(u, "items in the backpack cannot be used");  // [sec-dota] [U-692]
    const ItemDef& d = kItems[std::size_t(u.items[std::size_t(slot)])];
    if (gear::links_ally(d)) {
        const auto* ally = find(target);
        if (!ally || ally == &u || ally->team != u.team || ally->kind != UnitKind::Champion ||
            ally->master || !ally->alive || dist2(u.ux(), u.uy(), ally->ux(), ally->uy()) > std::int64_t(d.prange) * d.prange)
            return refuse(u, "target another allied champion in range");
    }
    Unit* enemy = nullptr;
    if (d.active == ItemActive::Use && (d.use_enemy_range > 0 || gear::nemesis(d))) {
        enemy = find(target);
        // The click coordinates are only a walk-in destination. Recheck the
        // actual unit at activation, before spending cooldown, charges or undo.
        if (!active_target(*this, u, enemy, gear::nemesis(d) ? 2*kMapUnits : d.use_enemy_range))
            return refuse(u, "target a visible enemy champion in range");
    }
    u.shop_log.clear(), u.bought_ms[std::size_t(slot)] = 0;  // [U-745] using an item ends the shop's undo (League) and its full sell-back (Dota)
    if (u.bag_ready[std::size_t(slot)] > now_ms) return refuse(u, std::format("out of the backpack: ready in {} s", (u.bag_ready[std::size_t(slot)] - now_ms + 999) / 1000));
    if (!league_inventory_item(d)) return;
    if (((slot==kBootsSlot && !phase_boots) || d.gift!=RuneGift::None) && inspiration::use(*this,u,slot,target)) return;
    if (u.inspiration_state.drink_ready>now_ms && (d.consumed || d.refill) && (d.use_heal>0 || d.use_mana>0)) return;
    if (d.active == ItemActive::SpiritEye) return obj_use_eye(u, slot);  // [U-689] [sec-epic] (lol_objectives.cpp)
    if (d.active == ItemActive::Gate) return lol_use_gate(u, slot, target_x, target_y);  // [cmp-lol] [U-687] (lol_roles.cpp)
    if (d.active == ItemActive::Deploy) {  // [fin-sections] [U-614] a Smite-like deployable (smite.cpp)
        if (d.mech < std::uint8_t(Mech::Count) && !allows(Mech(d.mech))) return;
        place_deployable(u, d, target_x, target_y);
        ++u.item_impact[std::size_t(slot)];
        u.item_cd_ms[std::size_t(slot)] = now_ms + reforged::item_ms(u,classic510::shortcut(d.active_cd_ms, u.classic_state.extras.item_cdr));
        if (d.consumed && (!d.charges || --u.item_charges[std::size_t(slot)] == 0)) put_in_bag(u, slot, -1, 0), recompute_stats(u);
        return;
    }
    if ((d.recharge_ms > 0 || d.refill) && d.charges && !u.item_charges[std::size_t(slot)])  // [sec-vision] a trinket / a refilling item
        return refuse(u, d.refill ? "no charges: they come back in the shop" : "no charges: one comes back soon");
    if (d.active == ItemActive::Sweep) {  // [sec-vision] [U-688] a sweeper / an elixir of sight (lol_vision.cpp)
        if (!sweep(u, d, target_x, target_y)) return;
        ++u.item_impact[std::size_t(slot)];
        u.item_cd_ms[std::size_t(slot)] = now_ms + reforged::item_ms(u,classic510::shortcut(d.active_cd_ms, u.classic_state.extras.item_cdr));
        if ((d.recharge_ms > 0 || d.refill) && d.charges) --u.item_charges[std::size_t(slot)];
        else if (d.consumed && (!d.charges || --u.item_charges[std::size_t(slot)] == 0)) put_in_bag(u, slot, -1, 0), recompute_stats(u);
        return;
    }
    if (d.active >= ItemActive::Skill) {  // [U-657] the Dota-like actives (dota.cpp): false = refused, nothing used
        if (d.charges && d.consumed && !u.item_charges[std::size_t(slot)]) return;
        const std::int16_t was = u.items[std::size_t(slot)];
        if (d.active == ItemActive::BossStrike) {
            if (!smite_boss_strike(u, d, target, target_x, target_y)) return;
        } else if (!dota_use_item(u, slot, d, target_x, target_y, target)) return;
        ++u.item_impact[std::size_t(slot)];  // [U-209] times used
        if (u.items[std::size_t(slot)] != was) return;  // (used up for good / given away)
        u.item_cd_ms[std::size_t(slot)] = now_ms + reforged::item_ms(u,classic510::shortcut(d.active_cd_ms, u.classic_state.extras.item_cdr));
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
        case ItemActive::SentryWard: {  // placed within kWardRange of me ([sec-vision] or its own reach)
            if (!allows(Mech::Wards)) return;
            const std::int64_t reach = item_range(u, slot), dd = isqrt(dist2(target_x, target_y, u.ux(), u.uy()));
            const std::int32_t wx = dd > reach ? u.ux() + std::int32_t((target_x - u.ux()) * reach / dd) : target_x;
            const std::int32_t wy = dd > reach ? u.uy() + std::int32_t((target_y - u.uy()) * reach / dd) : target_y;
            // [sec-vision] [U-688] one ward definition (core/ward_rules.hpp): the item's own, else a section's rows: [U-695] the Smite-like
            // idols (their life and per-champion limit: the rules ward_ms / ward_max), else a watcher / a sentry; [merge] where the Dota-like
            // section is on, the watcher's sight and the sentry's true sight and both lives are sec-dota's numbers of the patch
            // (dota.observer_sight, dota.sentry_truesight, dota.observer_s, dota.sentry_s) and dota.ward_limit counts the team's of each kind
            const bool watcher = d.active == ItemActive::Ward, dota_ward = !d.ward && allowed().any_section(kSecDota);
            if (!d.ward && !dota_ward && allows(Mech::SmiteWards))
                place_ward(u, wx, wy, watcher ? WardId::SkyIdol : WardId::TruthIdol, -1, -1, rule_value(RuleKey::WardMs) / 100, rule_value(RuleKey::WardMax) / 100);
            else
                place_ward(u, wx, wy, d.ward ? WardId(d.ward - 1) : watcher ? WardId::Watcher : WardId::Sentry,
                           dota_ward && watcher ? dota_rule(RuleKey::DotaObserverSight) : -1, dota_ward && !watcher ? dota_rule(RuleKey::DotaSentryTrueSight) : -1,
                           dota_ward ? dota_rule(watcher ? RuleKey::DotaObserverS : RuleKey::DotaSentryS) * 1'000 : -1,
                           dota_ward ? dota_rule(RuleKey::DotaWardLimit) : -1, dota_ward);
            break;
        }
        case ItemActive::Reveal:  // dust: invisible enemies around me are shown 12 s, and I see them there
            if (!allows(Mech::Wards)) return;
            for (Unit& o : units)
                if (o.alive && o.team != u.team && o.st.has(StatusKind::Invisible) && dist2(o.ux(), o.uy(), u.ux(), u.uy()) <= 1'050LL * 1'050)
                    o.st.add(StatusKind::Revealed, now_ms + 12'000, 0, u.id);
            u.tsight = 1'050, u.tsight_until = now_ms + 12'000, u.tsight_sees = 0, u.tsight_disables = false;  // ([sec-vision] it shows everything)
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
        case ItemActive::Blink:  // [U-657] a relic: 550 units toward the cursor
            if (!allows(Mech::Relics)) return;
            item_blink(u, target_x, target_y, 550);
            break;
        case ItemActive::Bulwark:  // [U-657] a relic: untouchable for 1.5 s
            if (!allows(Mech::Relics)) return;
            u.st.add(StatusKind::Invulnerable, now_ms + 1'500, 0, u.id);
            break;
        case ItemActive::Barrier:  // [U-657] a relic: a shield for 4 s
            if (!allows(Mech::Relics)) return;
            u.st.add(StatusKind::Shield, now_ms + 4'000, lol_given_shield(&u, 12'000), u.id);
            break;
        case ItemActive::Use:  // [U-656][U-657] the data active (League items: Mech::ItemEffects, Smite potions: Mech::Consumables)
            if (d.mech < std::uint8_t(Mech::Count) && !allows(Mech(d.mech))) return;
            if (gear::stores_state(d)) {
                auto& state = u.item_stack[slot];
                if (d.skill == "Soul Anchor") {
                    if (state.item == u.items[slot] && state.next_ms > 0) {
                        item_blink(u,state.n >> 16,state.n & 0xffff,2*kMapUnits);
                        state = {};
                    } else {
                        state = {u.items[slot], (u.ux()<<16) | u.uy(), now_ms + d.use_ms};
                        ++u.item_impact[slot];
                        return; // recast is ready until the timed return
                    }
                } else {
                    if (d.skill == "Sandswipe" && enemy) {
                        const auto dir = dir_of(std::int64_t(enemy->x)-u.x, std::int64_t(enemy->y)-u.y);
                        item_blink(u, enemy->ux()+dir.x*100/kOne, enemy->uy()+dir.y*100/kOne, d.use_enemy_range+100);
                        const DmgTag keep = dmg_tag_;
                        dmg_tag_ = {DmgFrom::Item, 0, u.items[slot]};
                        deal_damage(&u, *enemy, int(std::int64_t(enemy->stats.health.total()) * d.pv / 10000),
                                    SubElement::Physical, true, false);
                        dmg_tag_ = keep;
                    }
                    // One state per equipped slot. n holds the selected unit
                    // for links, or the last cooldown update for mana haste.
                    const int value = d.skill == "Mana Made Real" ? int(now_ms) : int(target);
                    state = {u.items[slot], value, d.use_ms > 0 ? now_ms + d.use_ms : 0};
                }
            } else activate_item_effect(u, u.items[slot], std::size_t(slot), enemy, target_x, target_y);
            ++u.item_impact[std::size_t(slot)];
            break;
        case ItemActive::None: return;
        default: return;  // ([U-657] the Dota-like ones above)
    }
    if ((d.active == ItemActive::Use || d.active == ItemActive::Stasis) && slot != kBootsSlot &&
        !gear::stores_state(d) && !d.consumed && !d.refill && d.gift == RuneGift::None && d.active_cd_ms > 0)
        lol_drop_active(u, 256u + std::uint32_t(u.items[slot]));
    u.item_cd_ms[std::size_t(slot)] = now_ms + reforged::item_ms(u,classic510::shortcut(d.active_cd_ms, u.classic_state.extras.item_cdr));
    if (u.loadout.league.era==2 && (d.league_id==3157 || d.league_id==3026 || d.league_id==3193 || d.name=="Hourglass of Ages" || d.name=="Masterforged Hourglass of Ages") &&
        rune_page::has(u.loadout.league,8313)) u.item_cd_ms[slot]=now_ms+(u.item_cd_ms[slot]-now_ms)*85/100;
    if ((d.recharge_ms > 0 || d.refill) && d.charges) --u.item_charges[std::size_t(slot)];  // [sec-vision] a trinket / refilling: a charge used, it comes back (trinket_step)
    else if (d.consumed && (!d.charges || --u.item_charges[std::size_t(slot)] == 0)) put_in_bag(u, slot, -1, 0), recompute_stats(u);  // [U-614] used up (wards, dust; [U-657] the last charge)
}

// ---------------------------------------------------------------- [U-656][U-657] item effects of every item set
// One way for the item stacks and for the data active (ItemActive::Use); the League-only passives stay in lol.cpp, evolving in
// smite.cpp. Each item works only where its own section allows it (ItemDef: stacks, use_*).

namespace {
// the League items' stacks are part of their effects; every other item's stacks are the Smite section's
[[nodiscard]] Mech stack_mech(const ItemDef& d) { return d.mech == kItemMechEffects ? Mech::ItemEffects : Mech::ItemStacks; }
// the stacks of a slot belong to its item: a new item there starts again (its first time stack after stack_ms)
Unit::ItemStack& slot_stacks(Unit& u, std::size_t sl, std::int64_t now_ms) {
    Unit::ItemStack& st = u.item_stack[sl];
    if (st.item != u.items[sl]) {
        const auto& d = kItems[std::size_t(u.items[sl])];
        // An equipped active starts idle. Only using it arms a deadline.
        st = {u.items[sl], 0, gear::stores_state(d) ? 0 : now_ms + d.stack_ms};
    }
    return st;
}
}  // namespace

// a hit (1), a kill (2), a champion takedown (4) or [U-694] an autoattack that leaves (5): +1 stack on my items that stack on it
void World::item_stack_event(Unit& u, std::uint8_t on) {
    if (u.kind != UnitKind::Champion || !u.alive) return;
    bool changed = false;
    for (std::size_t sl = 0; sl < u.items.size(); ++sl) {
        if (!item_equipped(u, sl)) continue;
        const ItemDef& d = kItems[std::size_t(u.items[sl])];
        if (d.stack_on != on || d.stack_max <= 0 || !allows(stack_mech(d))) continue;
        Unit::ItemStack& st = slot_stacks(u, sl, now_ms);
        if (on == 5) st.next_ms = now_ms + d.stack_ms;  // [U-694] on-attack stacks: all gone stack_ms after the last attack
        if (st.n < d.stack_max) ++st.n, changed = true;
    }
    if (!changed) return;
    recompute_stats(u);
    smite_evolve(u);  // (enough stacks evolve an item)
}

// recompute_stats: + stack_value of stack_key per stack (flat)
void World::item_stack_stats(Stats& s, const Unit& u) const {
    for (std::size_t sl = 0; sl < u.items.size(); ++sl)
        if (u.item_stack[sl].n > 0 && u.item_stack[sl].item == u.items[sl] && item_equipped(u, sl))
            if (const ItemDef& d = kItems[std::size_t(u.items[sl])]; d.stack_key != StatKey::Count && allows(stack_mech(d)))
                add_stat(s, d.stack_key, d.stack_value * u.item_stack[sl].n);
}

// every tick (living champions): a potion's heal / mana spread over its time, the stacks that come with time (stack_on 3)
void World::items_step(Unit& u) {
    if (u.loadout.league.era>=2) inspiration::tick(*this,u);
    // [U-745] the shop's undo ends when I leave the shop or my bag changed some other way (League)
    if (!u.shop_log.empty() && !shop_log_ok(u)) u.shop_log.clear();
    const auto spread = [&](std::int32_t& left, std::int64_t until) {  // this tick's part of what is still to come until then
        const std::int64_t dt = 1'000 / std::max<std::int64_t>(1, cfg.tick_hz), rest = std::max<std::int64_t>(dt, until - now_ms);
        const std::int32_t part = std::int32_t(std::min<std::int64_t>(left, std::int64_t(left) * dt / rest));
        left -= part;
        return part;
    };
    if (u.pot_left > 0)
        if (const std::int32_t part = spread(u.pot_left, u.pot_until); part > 0) heal(u, part);  // (the giver's power is already in it)
    if (u.pot_res_left > 0) u.res = std::min(u.res_max, u.res + spread(u.pot_res_left, u.pot_res_until));  // [U-657]
    bool stacked = false;
    for (std::size_t sl = 0; sl < u.items.size(); ++sl) {
        if (u.items[sl] < 0) {
            auto& previous = u.item_stack[sl];
            if (previous.item >= 0 && std::size_t(previous.item) < kItems.size() &&
                gear::stores_state(kItems[std::size_t(previous.item)])) previous = {};
            continue;
        }
        const ItemDef& d = kItems[std::size_t(u.items[sl])];
        Unit::ItemStack& st = slot_stacks(u, sl, now_ms);
        if (d.stack_on == 5 && st.n > 0 && d.stack_ms > 0 && now_ms >= st.next_ms) {  // [U-694] the on-attack stacks run out
            st.n = 0, u.phantom_n = 0, stacked = true;
            continue;
        }
        if (d.stack_on != 3 || !item_equipped(u, sl) || d.stack_ms <= 0 || st.n >= d.stack_max || now_ms < st.next_ms || !allows(stack_mech(d))) continue;
        ++st.n, st.next_ms = now_ms + d.stack_ms, stacked = true;
    }
    if (!stacked) return;
    recompute_stats(u);
    smite_evolve(u);
}

// died: a potion's heal / mana ends, the stacks of stack_reset items are lost
void World::items_on_death(Unit& dead) {
    inspiration::interrupted(dead,now_ms);
    dead.inspiration_state.predator_until=0;
    dead.pot_left = dead.pot_res_left = 0;
    for (std::size_t s = 0; s < dead.items.size(); ++s) {
        if (dead.items[s] < 0 || dead.item_stack[s].item != dead.items[s]) continue;
        const auto& d = kItems[std::size_t(dead.items[s])];
        if (!gear::stores_state(d) || d.use_ms <= 0) continue;
        if (d.skill == "Soul Anchor") dead.item_cd_ms[s] = now_ms + d.active_cd_ms;
        dead.item_stack[s] = {};
    }
    dead.bought_ms.fill(0);  // [U-745] (the Dota-like full sell-back ends with a death)
    for (std::size_t sl = 0; sl < dead.items.size(); ++sl)
        if (dead.items[sl] >= 0 && kItems[std::size_t(dead.items[sl])].stack_reset) dead.item_stack[sl].n = 0;
}

// Resolve an active independently of spending inventory charges. A loan has
// no bag slot. It can only activate a gear effect, never a consumable or gift.
bool World::lol_use_active(Unit& u, std::int16_t item, std::int32_t x, std::int32_t y, std::uint32_t target) {
    if (!league_inventory_item(item)) return false;
    const auto& d = kItems[std::size_t(item)];
    if (gear::stores_state(d) || d.consumed || d.refill || d.gift != RuneGift::None) return false;
    if (d.active == ItemActive::Stasis && allows(Mech::Stasis)) {
        apply_cc(u.stats, u.id, u, StatusKind::Stasis, 2'500, 0);
        return true;
    }
    if (d.active != ItemActive::Use) return false;
    Unit* enemy = nullptr;
    if (d.use_enemy_range > 0) {
        enemy = find(target);
        if (!active_target(*this, u, enemy, d.use_enemy_range))
            return false;
    }
    activate_item_effect(u, item, u.items.size(), enemy, x, y);
    return true;
}

void World::activate_item_effect(Unit& u, std::int16_t item, std::size_t slot, Unit* enemy,
                                 std::int32_t target_x, std::int32_t target_y) {
    const auto& d = kItems[std::size_t(item)];
    if (enemy) {
        const int before = enemy->hp;
        const int drain = int(std::int64_t(enemy->stats.health.total()) * std::clamp(d.use_drain_pct, 0, 100) / 10'000);
        const int damage = std::max(d.use_damage / 100, drain);
        const DmgTag keep = dmg_tag_;
        dmg_tag_ = {DmgFrom::Item, 0, item};
        if (damage > 0) deal_damage(&u, *enemy, damage, SubElement::Physical, !d.use_magic, false);
        dmg_tag_ = keep;
        if (d.use_drain_pct > 0 && enemy->hp < before) heal(u, before - std::max(0, enemy->hp), &u);
        if (enemy->alive && d.use_slow > 0) apply_cc(u.stats, u.id, *enemy, StatusKind::Slow, d.use_ms, d.use_slow, SubElement::Physical, item_rule(d));
        if (u.alive && d.use_haste > 0) u.st.add(StatusKind::Haste, now_ms + d.use_ms, d.use_haste, u.id, item_rule(d));
        return;
    }
    const DmgTag keep = dmg_tag_;
    dmg_tag_ = {DmgFrom::Item, 0, item};
    use_item_data(u, d, slot, target_x, target_y);
    dmg_tag_ = keep;
}

// ItemActive::Use on the caster and nearby units. A copied effect has no inventory slot.
void World::use_item_data(Unit& u, const ItemDef& d, std::size_t slot, std::int32_t tx, std::int32_t ty) {
    if (slot == kBootsSlot && d.league_id == 223005) {
        // The per-slot timer identifies this phase even if another ability overwrites it.
        u.phase_until = now_ms + 6'000;
        u.phase_layers = kCollTerrain | kCollWall;
        u.item_stack[slot] = {u.items[slot], 0, u.phase_until};
        u.item_state[slot] = 1;
        return;
    }
    const std::int64_t r2 = std::int64_t(d.use_radius) * d.use_radius;
    if (d.use_blink > 0) item_blink(u, tx, ty, d.use_blink);
    const bool drink = d.use_ms > 0 && (d.consumed || d.refill) && !d.use_radius;
    const int alchemist = drink ? u.classic_state.extras.potion_pct : 0;
    const std::int32_t ms = d.use_ms > 0 ? classic510::extend(d.use_ms, alchemist) : 2'500;
    const bool tonic=drink && (d.use_heal>0 || d.use_mana>0) && rune_page::has(u.loadout.league,8352);
    if (tonic) inspiration::drink(*this,u,d.use_heal,d.use_mana,ms);
    if (u.loadout.league.era == 1 && d.league_id == 2003) classic510::consume(*this, u);
    int champions_hit = 0;
    for (Unit& o : units) {
        if (!o.alive) continue;
        if (o.team == u.team) {  // me and the allied champions around
            if (o.kind != UnitKind::Champion || !(&o == &u || (d.use_radius > 0 && dist2(o.ux(), o.uy(), u.ux(), u.uy()) <= r2))) continue;
            if (!tonic && d.use_heal > 0) {
                if (d.use_ms > 0) o.pot_left += std::int32_t(lol_given_heal(&u, o, classic510::extend(d.use_heal, alchemist))), o.pot_until = now_ms + ms;  // spread over use_ms (items_step)
                else heal(o, d.use_heal, &u);
            }
            if (!tonic && d.use_mana > 0) {  // [U-657]
                if (d.use_ms > 0) o.pot_res_left += classic510::extend(d.use_mana, alchemist), o.pot_res_until = now_ms + ms;
                else o.res = std::min(o.res_max, o.res + d.use_mana);
            }
            if (d.use_shield > 0) o.st.add(StatusKind::Shield, now_ms + ms, lol_given_shield(&u, d.use_shield, &o), u.id, item_rule(d));  // ([U-739])
            if (d.use_haste > 0) o.st.add(StatusKind::Haste, now_ms + ms, lol_buff(&u, d.use_haste), u.id, item_rule(d));
            if (d.use_cleanse) dota_dispel(o, true, true);
            for (const ItemDef::More& m : d.use_stats)  // (the same drink again renews it, it does not stack)
                add_timed_stat(o, m.key, m.value, m.pct, ms, 1, u.id, item_rule(d));
        } else if (d.use_radius > 0 && targetable(o) && dist2(o.ux(), o.uy(), u.ux(), u.uy()) <= r2) {  // the enemies around
            if (d.skill == "Thirsting Slash") {
                if (!hostile(u,o) || o.is_structure() || o.ward) continue;
                if (o.kind == UnitKind::Champion && !o.master) ++champions_hit;
            }
            if (const std::int64_t pts = d.use_damage / 100 + std::int64_t(u.stats.attack.total()) / 100 * d.use_dmg_atk / 10'000; pts > 0)
                deal_damage(&u, o, std::int32_t(pts), SubElement::Physical, true, false);
            if (d.use_slow > 0 && o.alive) apply_cc(u.stats, u.id, o, StatusKind::Slow, ms, d.use_slow, SubElement::Physical, item_rule(d));
        }
    }
    if (champions_hit > 0 && u.alive) {
        const auto missing = std::max(0, u.stats.health.total() - u.hp);
        heal(u, int(std::int64_t(missing) * std::min(100, d.pv * champions_hit) / 100), &u);
    }
}

// an item blink: to the farthest free spot toward the cursor, up to `range` units
void World::item_blink(Unit& u, std::int32_t tx, std::int32_t ty, std::int32_t range) {
    const std::int64_t dd = isqrt(dist2(tx, ty, u.ux(), u.uy()));
    if (dd <= 0) return;
    for (std::int64_t s = std::min<std::int64_t>(dd, range); s >= 0; s -= 16) {
        const std::int32_t nx = std::int32_t(u.ux() + (tx - u.ux()) * s / dd) * kSub, ny = std::int32_t(u.uy() + (ty - u.uy()) * s / dd) * kSub;
        if (nx >= 0 && ny >= 0 && nx / kSub < kMapUnits && ny / kSub < kMapUnits && body_violations(u, nx, ny) == 0) {
            if (s > 0) domination::mobility(*this, u);
            u.x = nx, u.y = ny, u.order = {}, u.path.clear();
            return;
        }
    }
}

}  // namespace em
