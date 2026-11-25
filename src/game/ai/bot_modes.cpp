// [U-691][U-693] [sec-modes] how the bots play the League mode blocks (the rest of their play: bots.cpp, which calls these three):
//   bot_mode_plan   once a second: offers (charms, forges, ultimates) by their role, the shop phase's "ready", brawlers, pup treats,
//                   and a goal on the map (botm.goal kGoalMode): a capture point to take or defend, a bloom when hurt, the team's core,
//                   the Mantle's circle, an omen, the pit of my fight
//   bot_mode_urgent before everything else: out of the Circle of Flame, away from the Star Well, a lotus within reach
//   bot_mode_goal   walking to the goal and holding it (standing still: a capture channel)
#include <algorithm>

#include "game/content.hpp"
#include "game/world.hpp"

namespace em {

namespace {
constexpr std::uint8_t kGoalMode = 6;  // (BotGoal in bots.cpp: 0 … 5 are its own; [merge] 5 is the roles' kGoalJungle)
bool champ_alive(const Unit& u) { return u.kind == UnitKind::Champion && u.alive && !u.master && !u.clone; }
}  // namespace

bool World::bot_mode_plan(Unit& u) {
    const ModeRules& m = mode_rules();
    const ChampionDef& def = champions()[std::size_t(u.champ)];
    // the offers: the one whose tags fit my role (charms), else the first
    if (u.offer_kind) {
        int pick = 0;
        if (u.offer_kind == 1) {
            const std::uint8_t want = def.mage ? 2 : u.stats.health.total() > 300'000 ? 4 : 1;
            for (int i = 0; i < u.offer_n; ++i)
                if (augments()[std::size_t(u.mode_offer[std::size_t(i)])].tags & want) {
                    pick = i;
                    break;
                }
        }
        command(u.id, {.kind = CmdKind::ModeAct, .slot = std::uint8_t(ModeAct::Pick), .item = std::int16_t(pick)});
    }
    if (mode_on(MB::Rounds) && modes.phase == 1 && !u.ready) command(u.id, {.kind = CmdKind::ModeAct, .slot = std::uint8_t(ModeAct::Ready)});
    if (mode_on(MB::Brawlers) && m[MK::ShellMs] > 0 && u.shells >= m[MK::BrawlerCost])
        for (std::int16_t area : {std::int16_t(0), std::int16_t(1), std::int16_t(2)}) command(u.id, {.kind = CmdKind::ModeAct, .slot = std::uint8_t(ModeAct::Hire), .item = area});
    if (!u.alive || (u.botm.goal != 0 && u.botm.goal != kGoalMode)) return false;  // (defending, joining a fight: the plan of bots.cpp first)
    if (u.botm.goal == kGoalMode) u.botm.goal = 0, u.botm.goal_unit = 0;
    const auto go = [&](std::uint32_t unit, std::int32_t x, std::int32_t y) {
        u.botm.goal = kGoalMode, u.botm.goal_unit = unit, u.botm.goal_x = x, u.botm.goal_y = y;
        return true;
    };
    const int hp = int(std::int64_t(u.hp) * 100 / std::max(1, u.stats.health.total()));
    // a frost pup near and a treat to give: feed it (cosmetic: it grows, hearts)
    if (mode_on(MB::Pups) && u.pup_treats > 0 && random() % 8 == 0)
        for (const ModeObj& o : modes.objs)
            if (o.kind == ModeObjKind::Pup && dist2(o.x, o.y, u.ux(), u.uy()) < 450LL * 450) {
                command(u.id, {.kind = CmdKind::ModeAct, .slot = std::uint8_t(ModeAct::Feed), .target = o.unit});
                break;
            }
    // bouts: the shop phase waits at the spawn; a fight goes to the middle of its pit
    if (mode_on(MB::Rounds) && modes.phase) {
        if (modes.phase == 2 && u.round_team >= 0 && std::size_t(u.round_team) < modes.rings.size())
            return go(0, modes.rings[std::size_t(u.round_team)].x, modes.rings[std::size_t(u.round_team)].y);
        const auto [fx_, fy_] = fountain(u.team);
        return go(0, fx_, fy_);
    }
    // hurt: a ready Life Bloom / Wisp Bloom near
    if (hp < 55 && mode_on(MB::Pads))
        for (const ModeObj& o : modes.objs)
            if ((o.kind == ModeObjKind::Heal || o.kind == ModeObjKind::Wisp) && dist2(o.x, o.y, u.ux(), u.uy()) < 2'500LL * 2'500)
                if (const Unit* p = find(o.unit); p && p->alive) return go(o.unit, o.x, o.y);
    // the Mantle's circle is open: claim it
    if (mode_on(MB::Ascension) && modes.claim_open_until > now_ms && dist2(modes.claim_x, modes.claim_y, u.ux(), u.uy()) < 5'000LL * 5'000)
        return go(0, modes.claim_x, modes.claim_y);
    // an omen: the hill, the boat, the dummy
    if (mode_on(MB::Events) && modes.event >= 2)
        if (const Unit* e = find(modes.event_unit); e && e->alive) return go(e->id, e->ux(), e->uy());
    // the team's Great Spirit Core, when nobody of us has its strike
    if (mode_on(MB::Pads))
        for (const ModeObj& o : modes.objs)
            if (o.kind == ModeObjKind::Core && dist2(o.x, o.y, u.ux(), u.uy()) < 3'000LL * 3'000)
                if (const Unit* p = find(o.unit); p && p->alive && p->team == u.team &&
                                                  std::ranges::none_of(units, [&](const Unit& a) { return a.team == u.team && a.core_until > now_ms; }))
                    return go(o.unit, o.x, o.y);
    // capture points: defend one being taken, else the nearest one we do not own (not all of us to the same one)
    if (mode_on(MB::Capture)) {
        const bool lanes_too = !(mode_on(MB::Match) && !m[MK::Minions]);  // (a map with lanes: only the bot nearest a point goes)
        const ModeObj* best = nullptr;
        std::int64_t bs = INT64_MAX;
        for (const ModeObj& o : modes.objs) {
            if (o.kind != ModeObjKind::Point && o.kind != ModeObjKind::Altar) continue;
            const Unit* p = find(o.unit);
            if (!p || o.sealed_until > now_ms) continue;
            const bool mine = p->team == u.team;
            const bool attacked = mine && o.progress > 0 && o.toward != u.team;
            if (mine && !attacked) continue;
            std::int64_t score = isqrt(dist2(o.x, o.y, u.ux(), u.uy())) - (attacked ? 2'500 : 0);
            int allies = 0, foes = 0;
            for (const Unit& a : units) {
                if (!champ_alive(a) || a.id == u.id) continue;
                if (a.team == u.team && a.bot && a.botm.goal == kGoalMode && a.botm.goal_unit == o.unit) ++allies;
                if (a.team != u.team && visible_to(u.team, a) && dist2(a.ux(), a.uy(), o.x, o.y) < 1'200LL * 1'200) ++foes;
            }
            score += 1'200 * std::max(0, allies - 1) + 900 * foes;
            if (lanes_too) {  // only the nearest of my team goes for it
                bool nearest = true;
                for (const Unit& a : units)
                    if (champ_alive(a) && a.team == u.team && a.id != u.id && dist2(a.ux(), a.uy(), o.x, o.y) < dist2(u.ux(), u.uy(), o.x, o.y)) nearest = false;
                if (!nearest) continue;
            }
            if (score < bs) bs = score, best = &o;
        }
        if (best) return go(best->unit, best->x, best->y);
    }
    return false;
}

bool World::bot_mode_urgent(Unit& u) {
    if (!u.alive || u.channel_end_ms) return false;
    const auto move = [&](std::int64_t x, std::int64_t y) {
        x = std::clamp<std::int64_t>(x, 0, kMapUnits - 1), y = std::clamp<std::int64_t>(y, 0, kMapUnits - 1);
        if (u.order.kind != OrderKind::Move || dist2(u.order.x, u.order.y, x, y) > 150LL * 150)
            command(u.id, {.kind = CmdKind::Move, .x = std::int32_t(x), .y = std::int32_t(y)});
        return true;
    };
    // the Circle of Flame: back inside (my fight's ring, or a ring over the whole map)
    if (mode_on(MB::Ring))
        for (std::size_t i = 0; i < modes.rings.size(); ++i) {
            const auto& r = modes.rings[i];
            if (now_ms < r.start || (modes.phase && std::int8_t(i) != u.round_team) || (mode_on(MB::Rounds) && modes.phase && modes.phase != 2)) continue;
            const std::int64_t d = isqrt(dist2(u.ux(), u.uy(), r.x, r.y));
            if (d > r.r - 120) return move(r.x, r.y);
        }
    // the Star Well: never close to its core
    if (mode_on(MB::Star))
        for (const ModeObj& o : modes.objs)
            if (o.kind == ModeObjKind::Well) {
                const std::int64_t d = isqrt(dist2(u.ux(), u.uy(), o.x, o.y));
                if (d < mode_rules()[MK::StarRadius] * 4) {
                    const Dir a = d > 0 ? dir_of(std::int64_t(u.ux()) - o.x, std::int64_t(u.uy()) - o.y) : Dir{kOne, 0};
                    return move(u.ux() + std::int64_t(a.x) * 600 / kOne, u.uy() + std::int64_t(a.y) * 600 / kOne);
                }
            }
    // a Spirit Lotus in reach and my skills waiting (or hurt): hit it
    if (mode_on(MB::Battle) && (!mode_on(MB::Rounds) || modes.phase == 2) && u.hp * 10 < u.stats.health.total() * 8)
        for (const ModeObj& o : modes.objs)
            if (o.kind == ModeObjKind::Lotus && dist2(o.x, o.y, u.ux(), u.uy()) < 500LL * 500)
                if (const Unit* p = find(o.unit); p && p->alive) {
                    if (u.order.kind != OrderKind::Attack || u.order.target != p->id) command(u.id, {.kind = CmdKind::Attack, .target = p->id});
                    return true;
                }
    return false;
}

bool World::bot_mode_goal(Unit& u) {
    if (u.botm.goal != kGoalMode || !u.alive) return false;
    const std::int64_t gx = u.botm.goal_x, gy = u.botm.goal_y;
    const Unit* g = u.botm.goal_unit ? find(u.botm.goal_unit) : nullptr;
    if (g && g->name == "Training Dummy") {  // an omen's dummy: hit it
        if (u.order.kind != OrderKind::Attack || u.order.target != g->id) command(u.id, {.kind = CmdKind::Attack, .target = g->id});
        return true;
    }
    const std::int64_t arrive = g && (g->name == "Spirit Seal" || g->name == "Spirit Altar") ? mode_rules()[MK::CapRadius] / 2 : 120;
    if (dist2(gx, gy, u.ux(), u.uy()) > arrive * arrive) {
        if (u.order.kind != OrderKind::Move || dist2(u.order.x, u.order.y, gx, gy) > 100LL * 100)
            command(u.id, {.kind = CmdKind::Move, .x = std::int32_t(gx), .y = std::int32_t(gy)});
        return true;
    }
    if (u.order.kind != OrderKind::None) command(u.id, {.kind = CmdKind::Stop});  // there: stand still (a capture channel)
    return true;
}

}  // namespace em
