// [U-323][U-324] Auto-buy (build creator) and auto-levelling. See auto_play.hpp.
#include "client/auto_play.hpp"

#include <algorithm>

#include "client/net_client.hpp"
#include "client/settings.hpp"
#include "core/items.hpp"
#include "game/match/dota_rules.hpp"
#include "core/modifiers.hpp"
#include "game/content.hpp"
#include "game/loadout/aspects.hpp"  // [U-680] [fin-aspects]
#include "game/world.hpp"  // [U-745] buy_slot

namespace em {

const SavedSetup* my_setup(const NetClient& net, const Settings& set, const ChampionDef*& champ, const SavedSetup* match, int match_champ) {
    const auto it = net.roster.find(net.my_unit);
    if (it == net.roster.end()) return nullptr;
    champ = &champions()[std::size_t(std::clamp<int>(it->second.champ, 0, int(champions().size()) - 1))];
    if (match && it->second.champ == match_champ) return match;  // [U-636]
    for (const ChampPrefs& p : set.champs)  // (prefs() would create an entry; this is read-only)
        if (p.champ == champ->name) return p.setup >= 0 && p.setup < int(set.setups.size()) ? &set.setups[std::size_t(p.setup)] : nullptr;
    return nullptr;
}

namespace {

// the skill in a slot (Q … Y) — the same rules as GameView::skill_of
const SkillDef* skill_in(const NetClient& net, const ChampionDef& d, int slot) {
    const RosterEntry& e = net.roster.at(net.my_unit);
    if (slot >= 0 && slot < kSkillSlots && net.cur.me.lent[slot] > 0)  // [U-614] a stolen or borrowed skill on this key
        if (const SkillDef* s = skill_by_ref(net.cur.me.lent[slot] - 1)) return s;
    if (slot >= 1 && slot <= 4)  // [U-296] awakened non-benders
        for (const LocalAnnounce& la : net.announces)
            if (la.a.kind == std::uint8_t(AnnounceKind::Awakened) && la.a.a == net.my_unit)
                if (const SkillDef* s = awakened_skill(d, Element(std::min<std::uint32_t>(la.a.b, 4)), slot)) return s;
    if (const SkillDef* a = aspect_skill(e.champ, slot, e.loadout.aspects)) return a;  // [U-680] [fin-aspects]
    switch (Slot(slot)) {
        case Slot::Q: return e.q >= 0 && e.q < int(q_options().size()) ? &q_options()[std::size_t(e.q)] : nullptr;
        case Slot::W: return &d.w;
        case Slot::E: return &d.e;
        case Slot::R: return &d.r;
        case Slot::T: return &d.t;
        case Slot::Y: return &d.y;
        default: return nullptr;
    }
}

bool carries(const Bag& bag, int item) {
    return std::ranges::find(bag, std::int16_t(item)) != bag.end();
}

}  // namespace

void run_auto_play(NetClient& net, const Settings& set, double now_s, const SavedSetup* match, int match_champ) {
    if (net.state != NetClient::State::Match || !net.have_snapshot) return;
    const ChampionDef* champ = nullptr;
    const SavedSetup* setup = my_setup(net, set, champ, match, match_champ);
    if (!setup || !champ) return;
    const net::NetMe& me = net.cur.me;
    static double last_level = -1, last_buy = -1;
    static std::int64_t match_start = -1;
    static std::size_t step = 0;
    if (match_start != net.start_ms) match_start = net.start_ms, step = 0, last_level = last_buy = -1;  // a new match

    // ---- [U-324] auto-levelling: one rank per call (the server answers with the next snapshot)
    if ((set.auto_level || (set.face_on && set.hands_on && set.hands_mode == 2)) && me.skill_points > 0 && now_s - last_level >= 0.25) {
        int level = 1;
        for (const net::NetUnit& u : net.cur.units)
            if (u.id == net.my_unit) level = u.level;
        auto can = [&](int slot) {
            if (slot < int(Slot::Q) || slot > int(Slot::Y)) return false;
            const SkillDef* d = skill_in(net, *champ, slot);
            return d && skill_rankable(*d) && me.rank[slot] < skill_max_rank(*d, level);
        };
        int pick = -1;
        if (setup->level_mode == 1) {  // an exact order: the step = ranks spent so far
            int spent = 0;
            for (int s = int(Slot::Q); s <= int(Slot::Y); ++s) spent += me.rank[s];
            if (spent < 18 && setup->level_exact[std::size_t(spent)] >= 1 && can(setup->level_exact[std::size_t(spent)]))
                pick = setup->level_exact[std::size_t(spent)];
        }
        if (pick < 0)  // the ultimate whenever it is allowed …
            for (int s = int(Slot::Q); s <= int(Slot::Y) && pick < 0; ++s) {
                const SkillDef* d = skill_in(net, *champ, s);
                if (d && d->ultimate && can(s)) pick = s;
            }
        if (pick < 0)  // … then the priority list (a skill is filled up before the next one)
            for (std::int8_t s : setup->level_prio)
                if (s >= 1 && s <= 6 && can(s)) {
                    pick = s;
                    break;
                }
        if (pick >= 0) {
            net.send_cmd({.kind = CmdKind::LevelUp, .slot = std::uint8_t(pick)});
            last_level = now_s;
        }
    }

    // ---- [U-323] auto-buy: only while I stand in the shop
    if (setup->auto_buy && me.can_shop && now_s - last_buy >= 0.5) {
        Bag bag{};
        for (int i = 0; i < kItemSlots; ++i) bag[std::size_t(i)] = me.items[i];
        const auto available = [&](int item) {
            return std::size_t(item) < kItems.size() && item_available(kItems[std::size_t(item)], net.features, net.ruleset);
        };
        while (step < setup->build.size() && (!available(setup->build[step].item) || carries(bag, setup->build[step].item))) ++step;
        if (step >= setup->build.size()) return;
        const int goal = setup->build[step].item;
        const int price = dota_item_price(kItems[std::size_t(goal)], plan_buy(bag, goal).price);
        const int buy = me.gold >= price ? goal : next_buy(bag, me.gold, goal);
        if (!available(buy) || dota_item_price(kItems[std::size_t(buy)], plan_buy(bag, buy).price) > me.gold) return;
        if (buy_slot(bag, kItems[std::size_t(buy)], plan_buy(bag, buy).used) < 0) return;  // [U-745] the same slot rules as World::buy
        net.send_cmd({.kind = CmdKind::Buy, .item = std::int16_t(buy)});
        last_buy = now_s;
    }
}

}  // namespace em
