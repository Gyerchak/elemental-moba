// [sec-roles] [U-687][U-693] LEAGUE SECTION — positions and path trials (League's role quests, 26.1), the support quest (Shared Bounty,
// League's World Atlas) and their older eras. Numbers: mechanics/lol_roles.hpp. Every part works only where its League mechanic is allowed
// (Mech::Positions, RoleQuests, SupportQuest, MinionItemEffects); the jungle (Spirit Strike, hatchlings): lol_jungle.cpp.
#include <algorithm>
#include <format>

#include "game/skills/summoners.hpp"
#include "game/world.hpp"

namespace em {

using lol::Position;

namespace {
[[nodiscard]] bool is(const Unit& u, Position p) { return u.position == std::uint8_t(p); }
[[nodiscard]] bool laner(const Unit& u) { return is(u, Position::Top) || is(u, Position::Mid) || is(u, Position::Bot); }
template <class F> void each_item(const Unit& u, F&& f) {
    for (std::size_t s = 0; s < u.items.size(); ++s)
        if (u.items[s] >= 0 && league_inventory_item(u.items[s])) f(s, kItems[std::size_t(u.items[s])]);
}
// the support quest item I carry (its bag slot; −1: none)
[[nodiscard]] int bounty_slot(const Unit& u) {
    for (std::size_t s = 0; s < u.items.size(); ++s)
        if (u.items[s] >= 0 && league_inventory_item(u.items[s]) && kItems[std::size_t(u.items[s])].riches) return int(s);
    return -1;
}
}  // namespace

// [U-693] an item of an older era: where the era rule of its kind has its mechanic on, it is sold only in its eras (economy.cpp
// item_available); elsewhere it is an ordinary item (or hidden by its own mech)
bool lol_item_era_ok(const ItemDef& d) {
    static constexpr Mech kMechOf[] = {Mech::Count, Mech::SupportQuest, Mech::JungleRules, Mech::Positions};
    static constexpr RuleKey kRuleOf[] = {RuleKey::Count, RuleKey::LolSupportEra, RuleKey::LolJungleItemEra, RuleKey::LolPositionEra};
    if (d.era_kind == 0 || d.era_kind > 3 || !allows(kMechOf[d.era_kind])) return true;
    const int e = lol::era(kRuleOf[d.era_kind]);
    return e >= d.era_min && e <= d.era_max;
}

bool World::positions_on() const { return positions_allowed(); }
bool World::trials_on() const { return positions_on() && allows(Mech::RoleQuests) && lol::era(RuleKey::LolPositionEra) == 0; }

// ---------------------------------------------------------------- positions
// the position decides the lane (bots walk it; the trials count it), the jungler alone takes Spirit Strike (it cannot be swapped out: a
// jungler always has it), a Lotus Keeper starts with the support quest item (bought with the starting gold, like League's queues)
void World::lol_set_position(Unit& u, std::uint8_t pos) {
    if (!positions_on() || u.kind != UnitKind::Champion) return;
    if (pos >= std::uint8_t(Position::Fill)) pos = std::uint8_t(Position::Top);
    if (is(u, Position::Support) && pos != u.position && now_ms == 0)  // (set again at the start, the server's pick after the fill order: the atlas goes back)
        for (std::size_t s = 0; s < u.items.size(); ++s)
            if (u.items[s] >= 0 && league_inventory_item(u.items[s]) && kItems[std::size_t(u.items[s])].riches && kItems[std::size_t(u.items[s])].role)
                u.gold += kItems[std::size_t(u.items[s])].cost, put_in_bag(u, int(s), -1, 0), recompute_stats(u);
    u.position = pos;
    if (const int lane = lol::position_lane(pos); lane >= 0) u.botm.lane = std::uint8_t(std::min(lane, std::max(1, lane_count()) - 1));
    if (allows(Mech::SummonerSpells)) {
        const int smite = summoner_special(std::uint8_t(Summoner::Smite)), flash = summoner_special(std::uint8_t(Summoner::Flash));
        const bool jungle = is(u, Position::Jungle);
        const auto put = [&](Slot s, int special) {
            (s == Slot::F ? u.f_pick : u.g_pick) = PickId(special);
            u.skill[std::size_t(s)] = special >= 0 ? &specials()[std::size_t(special)] : nullptr;
            u.ab[std::size_t(s)] = {};
            u.ab[std::size_t(s)].rank = 1;
        };
        const bool has = u.f_pick == smite || u.g_pick == smite;
        if (jungle && !has && smite >= 0) put(u.g_pick == flash ? Slot::F : Slot::G, smite);
        if (!jungle && has) {
            const int other = bot_summoner_picks(champions()[std::size_t(u.champ)]).second;
            put(u.f_pick == smite ? Slot::F : Slot::G, other != (u.f_pick == smite ? u.g_pick : u.f_pick) ? other : -1);
        }
        for (Slot s : {Slot::F, Slot::G})
            if (u.skill[std::size_t(s)] && u.skill[std::size_t(s)]->summoner == std::uint8_t(Summoner::Smite)) lol_smite_charges(u, s);
    }
    if (is(u, Position::Support) && allows(Mech::SupportQuest) && lol::era(RuleKey::LolSupportEra) == 0 && bounty_slot(u) < 0)
        if (const int atlas = item_index("Wanderer's Atlas"); atlas >= 0 && league_inventory_item(kItems[std::size_t(atlas)]) && u.gold >= kItems[std::size_t(atlas)].cost)
            for (std::size_t s = 1; s <= 8; ++s)
                if (u.items[s] < 0) {
                    put_in_bag(u, int(s), std::int16_t(atlas), 0);
                    u.gold -= kItems[std::size_t(atlas)].cost;
                    recompute_stats(u);
                    break;
                }
}

int World::own_lane(const Unit& u) const {
    if (u.position == lol::kNoPosition || !positions_on()) return -1;
    const int lane = lol::position_lane(u.position);
    return lane < 0 ? -1 : std::min(lane, std::max(1, lane_count()) - 1);
}

bool World::in_own_lane(const Unit& u) const {
    const int lane = own_lane(u);
    if (lane < 0 || in_base(u)) return false;
    for (const CellPt& p : lane_path(lane))
        if (dist2(u.ux(), u.uy(), p.first * kCellUnits, p.second * kCellUnits) <= std::int64_t(lol::kTrialLaneReach) * lol::kTrialLaneReach) return true;
    return false;
}

// ---------------------------------------------------------------- every tick
void World::lol_roles_step() {
    const bool trials = trials_on(), bounty = allows(Mech::SupportQuest);
    const bool hunt_reward = trials && allows(Mech::JunglePets);
    for (Unit& u : units) {
        if (!u.alive || u.kind != UnitKind::Champion) continue;
        lol_jungle_step(u);
        if (trials && laner(u) && !u.trial_done && now_ms >= lol::kTrialPassiveFromMs) {  // passive points: anywhere, more in the own lane
            if (u.trial_next_ms == 0) u.trial_next_ms = now_ms + lol::kTrialPassiveMs, u.trial_lane_next_ms = now_ms + lol::kTrialLaneMs;
            if (now_ms >= u.trial_next_ms) u.trial_next_ms = now_ms + lol::kTrialPassiveMs, trial_points(u, lol::kTrialPassive);
            if (now_ms >= u.trial_lane_next_ms) {
                u.trial_lane_next_ms = now_ms + lol::kTrialLaneMs;
                if (in_own_lane(u)) trial_points(u, lol::kTrialLane);
            }
        }
        // the Spirit Hunter's finished trial: faster in the jungle and the river (twice out of combat)
        if (hunt_reward && is(u, Position::Jungle) && u.trial_done && !in_base(u) && tick % 16 == 0) {
            bool lane = false;
            for (int l = 0; l < lane_count() && !lane; ++l)
                for (const CellPt& p : lane_path(l))
                    if (dist2(u.ux(), u.uy(), p.first * kCellUnits, p.second * kCellUnits) <= 900LL * 900) lane = true;
            if (!lane)
                u.st.add(StatusKind::Haste, now_ms + 200, now_ms - u.last_hurt_ms > 5'000 && now_ms - u.last_victim_ms > 5'000 ? lol::kHuntSpeedCalmPct : lol::kHuntSpeedPct, u.id);
        }
        // ([U-693] the old sight stone fills up in the shop: World::trinket_step, lol_vision.cpp)
        // Shared Bounty: a charge every charge_ms (the first at first_ms), up to max
        if (bounty) {
            const int bs = bounty_slot(u);
            if (bs < 0) {
                u.riches = 0, u.riches_next_ms = 0;
                continue;
            }
            const lol::Bounty& b = lol::kBounty[std::min<std::size_t>(kItems[std::size_t(u.items[std::size_t(bs)])].riches - 1, 1)];
            if (u.riches_next_ms == 0) u.riches_next_ms = std::max(now_ms + b.charge_ms, b.first_ms);
            if (u.riches >= b.max) u.riches_next_ms = now_ms + b.charge_ms;
            else if (now_ms >= u.riches_next_ms) ++u.riches, u.riches_next_ms = now_ms + b.charge_ms;
        }
    }
}

// ---------------------------------------------------------------- the trials
void World::trial_points(Unit& u, std::int32_t pts) {
    if (pts <= 0 || u.trial_done || !trials_on() || !laner(u)) return;
    u.trial += pts;
    if (u.trial >= lol::kTrials[u.position].need) trial_done(u);
}

void World::trial_done(Unit& u) {
    if (u.trial_done || u.position >= std::uint8_t(Position::Fill)) return;
    u.trial_done = true;
    add_feed(std::format("{} finished the {}", u.name, lol::kTrials[u.position].name));
    switch (Position(u.position)) {
        case Position::Top: {  // the level cap +2, 600 XP, +12.5 % XP; the Unbound Spirit Gate on a free key (or a shield on arrival)
            u.cap_add += lol::kRidgeCapAdd, u.xp_more += lol::kRidgeXpPct;
            give_xp(u, lol::kRidgeXp);
            const int gate = summoner_special(std::uint8_t(Summoner::Teleport));
            if (gate >= 0 && u.f_pick != gate && u.g_pick != gate) {
                for (Slot s : {Slot::Y, Slot::T})
                    if (!u.skill[std::size_t(s)] || u.skill[std::size_t(s)]->kind == SkillKind::None) {
                        u.skill[std::size_t(s)] = &specials()[std::size_t(gate)];
                        u.ab[std::size_t(s)] = {};
                        u.ab[std::size_t(s)].rank = 1;
                        u.gate_slot = std::uint8_t(s);
                        break;
                    }
                // [cmp-lol] no free key (every built-in champion has T and Y): the gate comes as an item in the role quest slot
                if (const int it = item_index("Unbound Spirit Gate"); u.gate_slot == 255 && it >= 0 && u.items[kRoleSlot] < 0 && league_inventory_item(kItems[std::size_t(it)]))
                    put_in_bag(u, kRoleSlot, std::int16_t(it), 0), u.gate_slot = kGateInSlot;
            }
            break;
        }
        case Position::Mid:  // the boots become tier 3 (lol_bought does it for a pair bought later); the empowered recall is ready
            for (std::size_t s = 0; s < u.items.size(); ++s) lol_bought(u, int(s));
            u.recall_ready_ms = now_ms;
            break;
        case Position::Bot:  // gold now, more per minion and takedown (lol_minion_killed, lol_role_takedown); the role quest slot opens
            earn_gold(u, lol::kFarGold);
            break;
        default: break;  // (the Spirit Hunter: lol_jungle.cpp; the Lotus Keeper: bounty_gold)
    }
}

// what one champion gets for a minion (on_kill): the anti lane-swap rule, the jungler's penalties, the support's minion gold cut
void World::lol_minion_reward(const Unit& c, const Unit& dead, std::int32_t& gold, std::int64_t& xp) const {
    if (c.kind != UnitKind::Champion) return;
    if (trials_on() && (laner(c) || is(c, Position::Support)) && c.level < lol::kOffLaneUntilLevel && own_lane(c) >= 0 && dead.lane != own_lane(c))
        gold = gold * lol::kOffLanePct / 100, xp = xp * lol::kOffLanePct / 100;
    if (allows(Mech::JungleRules) && jungler(c)) {
        const lol::JungleRules& j = lol::kJungle;
        std::int64_t avg = 0, n = 0;  // (1.5 levels under the average: no XP cut)
        for (const Unit& o : units)
            if (o.kind == UnitKind::Champion) avg += o.level, ++n;
        const bool behind = n > 0 && std::int64_t(c.level) * 100 + j.behind_levels <= avg * 100 / n;
        if (!behind && now_ms < j.minion_xp_cut_until_ms)
            xp -= xp * j.minion_xp_cut_start * (j.minion_xp_cut_until_ms - now_ms) / j.minion_xp_cut_until_ms / 100;
        const std::int64_t until = lol::era(RuleKey::LolJungleItemEra) == 0 ? j.hunter_until_ms : 1'200'000;  // (20 min with the old items)
        const bool enchanted = std::ranges::any_of(c.items, [](std::int16_t i) { return i >= 0 && kItems[std::size_t(i)].enchant; });  // (an enchantment ends it)
        if (now_ms < until && !enchanted && std::int64_t(c.minion_gold) * 100 > std::int64_t(c.monster_gold) * j.hunter_share_pct && gold > 0)
            gold = std::max(0, gold - j.hunter_gold), xp = xp * (100 - j.hunter_xp_pct) / 100;  // Beast Hunter's Toll
    }
    if (const int bs = bounty_slot(c); bs >= 0 && allows(Mech::SupportQuest) && gold > 0) {
        const lol::Bounty& b = lol::kBounty[std::min<std::size_t>(kItems[std::size_t(c.items[std::size_t(bs)])].riches - 1, 1)];
        int supports = 0;
        for (const Unit& o : units) supports += o.kind == UnitKind::Champion && o.team == c.team && bounty_slot(o) >= 0;
        supports = std::max(1, supports);
        if (now_ms < 300'000 ? c.early_kills >= b.kills_early / supports : c.min_kills > b.kills_min / supports)
            gold = gold * (100 - (now_ms < 300'000 ? b.cut_early : b.cut_late)) / 100;
    }
}

// my last hit on a lane minion: trial points (×2 in my lane), Gleaning, the Far Strider's +2 gold, the counts of the penalties
void World::lol_minion_killed(Unit& k, const Unit& dead, std::int32_t gold) {
    if (k.kind != UnitKind::Champion) return;
    if (trials_on() && laner(k)) trial_points(k, lol::kTrials[k.position].minion * (dead.lane == own_lane(k) ? 2 : 1));
    std::int32_t more = 0;
    if (trials_on() && is(k, Position::Bot) && k.trial_done) more += lol::kFarMinionGold;
    if (allows(Mech::MinionItemEffects) && k.alive)
        each_item(k, [&](std::size_t, const ItemDef& d) {
            if (d.glean_kills <= 0 || k.gleaned > d.glean_kills) return;
            if (++k.gleaned <= d.glean_kills) more += d.glean_gold;
            if (k.gleaned == d.glean_kills) more += d.glean_bonus, add_feed(std::format("{} finished gleaning", k.name));
        });
    if (more > 0) reward(k, dead, more, 0);
    k.minion_gold += gold + more;
    if (now_ms < 300'000) ++k.early_kills;
    if (now_ms - k.kill_min_ms > 60'000) k.kill_min_ms = now_ms, k.min_kills = 0;
    ++k.min_kills;
}

// a turret falls: the trial points go to the champions of the team that took it, near it (×2 in their lane)
void World::lol_structure_killed(Unit* k, const Unit& dead, Team kt) {
    if (!trials_on() || dead.kind != UnitKind::Turret || kt == Team::Neutral) return;
    for (Unit& c : units)
        if (c.alive && c.kind == UnitKind::Champion && c.team == kt && laner(c) &&
            (&c == k || dist2(c.ux(), c.uy(), dead.ux(), dead.uy()) <= std::int64_t(rules::kXpRange) * rules::kXpRange))
            trial_points(c, lol::kTrials[c.position].turret * (dead.lane == own_lane(c) ? 2 : 1));
}

// a champion takedown of mine (lol.cpp lol_takedown)
void World::lol_role_takedown(Unit& x, const Unit& dead) {
    if (dead.kind != UnitKind::Champion) return;
    if (allows(Mech::MinionItemEffects) && std::ranges::any_of(x.items, [](std::int16_t i) { return i >= 0 && kItems[std::size_t(i)].crack > 0; }))
        x.crack_armed_until = now_ms + 10'000;  // Citadel Cracker's Sabotage: my next hit on a turret or epic monster
    if (!trials_on()) return;
    if (laner(x)) trial_points(x, lol::kTrials[x.position].champ);
    if (!x.trial_done) return;
    if (is(x, Position::Bot)) earn_gold(x, lol::kFarTakedownGold);
    if (is(x, Position::Mid)) x.recall_ready_ms -= lol::kHeartRecallCutMs;
}

// my damage landed on an enemy (hundredths, lol_after_damage): the Heart Bender's points from champions, life steal on monsters
void World::lol_role_damage(Unit& src, Unit& dst, std::int32_t hund) {
    if (dst.kind == UnitKind::Champion && is(src, Position::Mid) && !src.trial_done && trials_on()) {
        const lol::TrialDef& t = lol::kTrials[src.position];
        trial_points(src, std::int32_t(std::int64_t(hund) * (src.stats.range == Range::Melee ? t.dmg_melee : t.dmg_ranged) / 10'000));
    }
    if ((dst.kind == UnitKind::Monster || dst.kind == UnitKind::Boss) && allows(Mech::MinionItemEffects) && src.alive) {
        std::int64_t vamp = 0;
        each_item(src, [&](std::size_t, const ItemDef& d) { vamp += d.monster_vamp; });
        if (vamp > 0) heal(src, std::int32_t(std::int64_t(hund) * vamp / 10'000), &src);
    }
}

// ---------------------------------------------------------------- items tied to positions
const char* World::lol_buy_refuses(const Unit& u, const ItemDef& d) const {
    static std::string why;
    if (d.role && positions_on() && u.position != d.role - 1)
        return (why = std::format("only a {} may buy this", lol::kPositionNames[std::min<int>(d.role - 1, 4)])).c_str();
    if ((d.jungle || d.pet) && !d.enchant) {
        const bool smite = std::ranges::any_of(std::array{Slot::F, Slot::G}, [&](Slot s) {
            return u.skill[std::size_t(s)] && u.skill[std::size_t(s)]->summoner == std::uint8_t(Summoner::Smite);
        });
        if (allows(Mech::SummonerSpells) && !smite) return "a jungle item needs Spirit Strike";
        if (d.pet && std::ranges::any_of(u.items, [](std::int16_t i) { return i >= 0 && (kItems[std::size_t(i)].jungle || kItems[std::size_t(i)].pet); }))
            return "you can carry only one jungle item";
    }
    if (d.enchant && !std::ranges::any_of(u.items, [](std::int16_t i) { return i >= 0 && kItems[std::size_t(i)].jungle && !kItems[std::size_t(i)].enchant && has_parts(kItems[std::size_t(i)]); }))
        return "an enchantment needs a tier 2 jungle item";
    if (d.riches && bounty_slot(u) >= 0 && !has_parts(d)) return "you can carry only one support quest item";
    return nullptr;
}

std::int32_t World::lol_price(const Unit& u, const ItemDef& d, std::int32_t price) const {
    // (a control ward: a used-up ward item with true sight; [merge] sec-vision made the Spirit Beacon a Ward item with its ward id)
    const bool control = d.consumed && (d.active == ItemActive::SentryWard || (d.active == ItemActive::Ward && d.ward && kWards[std::size_t(d.ward - 1)].true_sight > 0));
    if (trials_on() && is(u, Position::Support) && u.trial_done && control) return std::min(price, lol::kLotusWardCost);
    return price;
}

// after a buy into `slot`: a finished Heart Bender's boots become tier 3; an enchantment takes the tier 2 jungle item it is put on
void World::lol_bought(Unit& u, int slot) {
    if (slot < 0 || slot >= kItemSlots || u.items[std::size_t(slot)] < 0) return;
    const ItemDef& d = kItems[std::size_t(u.items[std::size_t(slot)])];
    if (!d.quest_up.empty() && trials_on() && is(u, Position::Mid) && u.trial_done)
        if (const int up = item_index(d.quest_up); up >= 0 && league_inventory_item(kItems[std::size_t(up)])) {
            put_in_bag(u, slot, std::int16_t(up), 0);
            recompute_stats(u);
        }
    if (d.enchant)
        for (std::size_t s = 0; s < u.items.size(); ++s)
            if (int(s) != slot && u.items[s] >= 0 && kItems[std::size_t(u.items[s])].jungle && !kItems[std::size_t(u.items[s])].enchant && has_parts(kItems[std::size_t(u.items[s])])) {
                u.smite_keep = kItems[std::size_t(u.items[s])].smite_variant;
                put_in_bag(u, int(s), -1, 0);
                recompute_stats(u);
                break;
            }
}

// the role quest slot: a finished Far Strider puts any item there, a finished Lotus Keeper one more ward item ([cmp-lol] Control Wards
// too: League's "2 Control Wards in the role quest slot"; it took Special-group items only, and the beacons are not), a finished Ridge
// Guard holds the Unbound Spirit Gate there
bool World::lol_role_slot_takes(const Unit& u, const ItemDef& d) const {
    if (!trials_on() || !u.trial_done) return false;
    if (is(u, Position::Bot)) return d.group != ItemGroup::Boots;
    if (is(u, Position::Top)) return d.active == ItemActive::Gate;
    const bool beacon = d.ward == std::uint8_t(WardId::SpiritBeacon) + 1 || d.ward == std::uint8_t(WardId::Beacon) + 1 || d.ward == std::uint8_t(WardId::BeaconV622) + 1;
    return is(u, Position::Support) && (d.group == ItemGroup::Special || beacon);
}

// [cmp-lol] [U-687] the Unbound Spirit Gate used from the role quest slot (the item's cooldown: 7 min)
void World::lol_use_gate(Unit& u, int slot, std::int32_t tx, std::int32_t ty) {
    const int gate = summoner_special(std::uint8_t(Summoner::Teleport));
    if (gate < 0 || !trials_on() || !spirit_gate(u, specials()[std::size_t(gate)], tx, ty)) return;
    ++u.item_impact[std::size_t(slot)];
    u.item_cd_ms[std::size_t(slot)] = now_ms + kItems[std::size_t(u.items[std::size_t(slot)])].active_cd_ms;
}

// ---------------------------------------------------------------- the support quest: Shared Bounty
// a charge is spent only with an allied champion within ally_range: my autoattack on a minion under 50 % (melee) / 30 % (ranged) health
// executes it (the nearest ally gets its kill and gold, I get `gold`); my hit on an enemy champion or structure gives `gold` (one charge
// per autoattack or skill)
bool World::lol_bounty_hit(Unit& u, Unit& target, bool is_auto) {
    if (u.riches == 0 || !allows(Mech::SupportQuest) || target.team == u.team || target.team == Team::Neutral) return false;
    const int bs = bounty_slot(u);
    if (bs < 0) return false;
    const lol::Bounty& b = lol::kBounty[std::min<std::size_t>(kItems[std::size_t(u.items[std::size_t(bs)])].riches - 1, 1)];
    Unit* ally = nullptr;
    for (Unit& o : units)
        if (o.alive && o.id != u.id && o.team == u.team && o.kind == UnitKind::Champion && !o.master &&
            dist2(o.ux(), o.uy(), u.ux(), u.uy()) <= std::int64_t(b.ally_range) * b.ally_range && (!ally || dist2(o.ux(), o.uy(), u.ux(), u.uy()) < dist2(ally->ux(), ally->uy(), u.ux(), u.uy())))
            ally = &o;
    if (!ally) return false;
    // (the V25.09 lane-swap checks: out of the bottom lane before 14:00 the quest item earns nothing)
    const bool checked = lol::era(RuleKey::LolPositionEra) == 1 && positions_on() && now_ms < lol::kSwapCheckUntilMs && !in_own_lane(u);
    if (is_auto && target.kind == UnitKind::Minion && !target.master && !target.still && target.alive &&
        std::int64_t(target.hp) * 100 < std::int64_t(target.stats.health.total()) * (u.stats.range == Range::Melee ? b.exec_melee : b.exec_ranged)) {
        --u.riches;
        target.last_hitter = ally->id;
        static constexpr std::int32_t kGold[] = {21, 14, 60, 60};
        if (b.gold == 0 && !checked) bounty_gold(u, kGold[std::min<int>(int(target.mtype), 3)]);  // (the old Spoils of War: the kill gold for me too)
        else if (!checked) bounty_gold(u, b.gold);
        target.hp = 0;
        on_kill(ally, target);
        return true;
    }
    if ((target.kind == UnitKind::Champion || target.is_structure()) && b.gold > 0) {
        --u.riches;
        if (!checked) bounty_gold(u, b.gold);
    }
    return false;
}

// the quest's gold (Shared Bounty and the item's gold per 10 s): enough of it turns the item into the next one (the Lotus Keeper's trial)
void World::bounty_gold(Unit& u, std::int32_t gold) {
    earn_gold(u, gold);
    u.trials_gold += gold;
    const int bs = bounty_slot(u);
    if (bs < 0 || !allows(Mech::SupportQuest)) return;
    const ItemDef& d = kItems[std::size_t(u.items[std::size_t(bs)])];
    if (d.quest_gold <= 0 || u.trials_gold < d.quest_gold) return;
    if (const int to = item_index(d.quest_to); to >= 0 && league_inventory_item(kItems[std::size_t(to)])) {
        put_in_bag(u, bs, std::int16_t(to), kItems[std::size_t(to)].charges);
        recompute_stats(u);
        add_feed(std::format("{}'s {} became {}", u.name, d.name, kItems[std::size_t(to)].name));
        if (is(u, Position::Support) && trials_on() && !u.trial_done) u.trial_done = true, add_feed(std::format("{} finished the {}", u.name, lol::kTrials[u.position].name));
    }
}

// ---------------------------------------------------------------- the Heart Bender's recall, the Ridge Guard's gate
void World::lol_recalled(Unit& u) {
    if (!trials_on() || !is(u, Position::Mid) || !u.trial_done || now_ms < u.recall_ready_ms) return;
    u.recall_ready_ms = now_ms + lol::kHeartRecallCdMs;
    if (classic_recall()) {
        if (u.channel_end_ms) u.channel_end_ms = now_ms + (u.channel_end_ms - now_ms) / 2, u.st.add(StatusKind::Channel, u.channel_end_ms, 0, u.id);
        return;
    }
    for (Companion& c : companions)  // the travel companion starts half way
        if (c.owner == u.id && !c.carrying) c.x = (c.x + u.ux()) / 2, c.y = (c.y + u.uy()) / 2;
}

void World::lol_gate_arrival(Unit& u) {
    if (!trials_on() || !is(u, Position::Top) || !u.trial_done || u.gate_slot != 255) return;
    u.st.add(StatusKind::Shield, now_ms + lol::kRidgeShieldMs, lol_given_shield(&u, u.stats.health.total() * lol::kRidgeShieldPct / 100), u.id);
}

}  // namespace em
