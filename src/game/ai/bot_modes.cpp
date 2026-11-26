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
    // ([tune-3v3] the team's altars call the jungler from its camps and the team from a push too)
    const bool team_play = mode_on(MB::Capture) && m[MK::CapTeamPlay] && !(mode_on(MB::Match) && !m[MK::Minions]);
    const bool jungling = u.botm.goal == 5 && team_play, pushing = u.botm.goal == 4 && team_play;  // (BotGoal kGoalJungle, kGoalPush)
    if (!u.alive || (u.botm.goal != 0 && u.botm.goal != kGoalMode && !jungling && !pushing)) return false;  // (defending, joining a fight: the plan of bots.cpp first)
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
    // [tune-3v3] the old 3v3 mode's altars (study T02, [DIG-ALT][DIG-DUM]), one altar at a time: defend ours first, help a capture of
    // ours, else the free altar nearest our base. The opening (2:30): the whole team, from 12 s before; later one of us takes one, two when
    // they are seen near it (the Spirit Hunter first, then the nearest laner whose wave is cleared: altar trips cost half the farm), the whole team after the time
    // it groups (match.group_ms; a push only for an altar on its way); a defence or a capture of ours: those near. Not with fewer of us
    // alive than of them, not the second
    // altar while one of us is dead, not into more of them than we are. In the circle the capture speed counts every one of us.
    if (team_play) {
        int team = 0, alive = 0, foes_alive = 0, held = 0;
        for (const Unit& a : units)
            if (a.kind != UnitKind::Champion || a.master || a.clone || a.team == Team::Neutral) continue;
            else if (a.team == u.team) ++team, alive += a.alive;
            else foes_alive += a.alive;
        for (const ModeObj& o : modes.objs)
            if (const Unit* p = o.kind == ModeObjKind::Altar ? find(o.unit) : nullptr; p && p->team == u.team) ++held;
        bool wave = false;  // an enemy lane wave in front of me
        for (const Unit& e : units)
            wave |= e.alive && e.kind == UnitKind::Minion && !e.still && !e.master && e.team != u.team && e.team != Team::Neutral &&
                    dist2(e.ux(), e.uy(), u.ux(), u.uy()) < 1'100LL * 1'100;
        const bool opening = now_ms < m[MK::CapUnlockMs] + 30'000;
        const bool grouped = now_ms >= (mode_on(MB::Match) ? m[MK::GroupMs] : 20 * 60'000);
        const bool hunter = u.position == std::uint8_t(lol::Position::Jungle) && positions_on();
        const auto [hx, hy] = fountain(u.team);
        const ModeObj* best = nullptr;
        std::int64_t bs = INT64_MAX;
        for (const ModeObj& o : modes.objs) {
            const Unit* p = o.kind == ModeObjKind::Altar ? find(o.unit) : nullptr;
            if (!p || o.sealed_until > now_ms + (opening ? 12'000 : 3'000)) continue;
            const bool mine = p->team == u.team, open = o.sealed_until <= now_ms;
            const bool attacked = mine && open && o.progress > 0 && o.toward != u.team, taking = !mine && open && o.progress > 0 && o.toward == u.team;
            if (mine && !attacked) continue;
            const std::int64_t far = isqrt(dist2(o.x, o.y, u.ux(), u.uy()));
            int foes = 0, ahead = 0;
            for (const Unit& e : units) {
                foes += champ_alive(e) && e.team != u.team && visible_to(u.team, e) && dist2(e.ux(), e.uy(), o.x, o.y) < 1'500LL * 1'500;
                if (champ_alive(e) && e.team == u.team && e.id != u.id && e.bot) {  // (allies before me: the hunter, then the nearer ones)
                    const bool h = e.position == std::uint8_t(lol::Position::Jungle) && positions_on();
                    ahead += h != hunter ? h : isqrt(dist2(o.x, o.y, e.ux(), e.uy())) < far;
                }
            }
            if (attacked && !opening && !grouped && far > 5'000) continue;
            if (taking && !grouped && far > 3'500) continue;
            if (pushing && far > 4'000) continue;  // (a push goes on: only an altar on its way; the team ran across the map for each one)
            if (!attacked && !taking) {
                if (alive < foes_alive || (held >= 1 && alive < team) || foes > alive) continue;
                // (one of us, two when they are seen near it; a laner finishes its wave first)
                if (!opening && !grouped && (ahead >= (foes > 0 ? 2 : 1) || (wave && !hunter))) continue;
            }
            const std::int64_t score = isqrt(dist2(o.x, o.y, hx, hy)) - (attacked ? 20'000 : 0) - (taking ? 10'000 : 0);
            if (score < bs) bs = score, best = &o;
        }
        if (best) return go(best->unit, best->x, best->y);
        if (jungling || pushing) return false;  // (back to the camps / the push: bots.cpp's goal stays)
    }
    // hurt: a ready Life Bloom / Wisp Bloom near ([tune-3v3] the old 3v3 mode's players took the relic before a fight: below 70 %)
    if (hp < (team_play ? 70 : 55) && mode_on(MB::Pads))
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
    if (mode_on(MB::Capture) && !team_play) {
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
