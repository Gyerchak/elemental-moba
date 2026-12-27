// [U-779] Focused decision checks. Run in a separate process from the game directory.
#include "game/ai/bot_goal.hpp"
#include "game/match/pipeline.hpp"
#include "game/packs.hpp"
#include "game/world.hpp"

#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <source_location>
#include <stdexcept>
#include <string>

namespace {
using namespace em;

void require(bool ok, std::source_location at = std::source_location::current()) {
    if (!ok) throw std::runtime_error(std::string(at.function_name()) + " failed at line " + std::to_string(at.line()));
}

void four_slot_training() {
    World w(MatchConfig{});
    Unit u;
    u.botm.level = BotLevel::Intermediate;
    SkillDef basic, ultimate, empty;
    basic.kind = SkillKind::Bolt;
    basic.rank_step = 2;
    basic.rank_limit = 5;
    ultimate.kind = SkillKind::Burst;
    ultimate.ultimate = true;
    ultimate.rank_step = 5;
    ultimate.rank_limit = 3;
    for (Slot s : {Slot::Q, Slot::W, Slot::E}) u.skill[std::size_t(s)] = &basic;
    u.skill[std::size_t(Slot::R)] = &ultimate;
    u.skill[std::size_t(Slot::Y)] = &empty;
    for (int level = 1; level <= 18; ++level) {
        u.level = level;
        u.skill_points = 1;
        w.bot_level_up(u);
        require(u.skill_points == 0 && u.ab[std::size_t(Slot::Y)].rank == 0);
        require(u.ab[std::size_t(Slot::R)].rank == skill_max_rank(ultimate, level));
        if (level == 3 || level == 18)
            for (Slot s : {Slot::Q, Slot::W, Slot::E}) require(u.ab[std::size_t(s)].rank == (level == 3 ? 1 : 5));
    }
}

void retreat(bool frost, bool assault, bool classic, bool rich) {
    MatchConfig cfg;
    cfg.classic_recall = classic;
    if (frost) {
        cfg.map = map_index("howling_gorge");
        cfg.preset = mode_preset_index("frostbridge");
        cfg.ruleset = std::uint8_t(RuleSet::LeagueLike);
    } else if (assault) {
        cfg.map = map_index("smite_assault");
        cfg.ruleset = std::uint8_t(RuleSet::SmiteLike);
    }
    auto world = std::make_unique<World>(cfg);
    auto &w = *world;
    auto id = w.add_champion(Team::FireNation, 0, 0, -1, -1, true, -1, "Probe");
    if (frost && !w.modes.made) w.mode_setup();
    auto &u = *w.find(id);
    w.now_ms = 166000;
    u.x = u.y = (kMapUnits / 2) * kSub;
    u.botm.level = BotLevel::Beginner;
    u.botm.next_think_ms = u.botm.next_plan_ms = 1;
    u.skill_points = 0;
    u.hp = u.stats.health.total() / (rich ? 1 : 5);
    u.gold = rich ? 3600 : 0;
    u.shop_open = false;
    const ModeObj *bloom = nullptr;
    if (frost) {
        for (auto &o : w.modes.objs) {
            if (o.kind == ModeObjKind::Heal) {
                bloom = &o;
                w.find(o.unit)->alive = true;
                u.x = (o.x - 400) * kSub;
                u.y = (o.y + 400) * kSub;
                break;
            }
        }
        require(bloom && !w.mode_fountain_heals());
    }
    require(!w.in_base(u) && !w.in_shop(u));
    if (assault || frost) {
        w.command(id, {.kind = CmdKind::Recall});
        require(u.fail == (frost ? "no recall in this mode" : "no going home in this mode"));
        u.fail.clear();
        u.fail_ms = 0;
    }
    w.step_vision();
    w.step_bot(u);
    if (assault || frost) {
        require(u.fail != "no recall in this mode" && u.fail != "no going home in this mode");
        require(!u.botm.recall_to_shop && w.companions.empty() && !u.channel_end_ms);
        if (frost && !rich) {
            require(u.order.kind == OrderKind::Move && u.order.x == bloom->x && u.order.y == bloom->y);
            w.find(bloom->unit)->alive = false;
            w.now_ms += 2000;
            w.step_bot(u);
            require(u.botm.mode != 1 && u.fail != "no recall in this mode");
        }
    } else if (classic) {
        require(u.order.kind == OrderKind::Recall && u.channel_end_ms > w.now_ms);
    } else {
        require(!w.classic_recall() && !w.companions.empty() && w.companions.front().owner == id);
    }
    std::cout << (frost     ? "Frostbridge"
                  : assault ? "Assault"
                  : classic ? "Classic"
                            : "Companion")
              << (rich ? " shop" : " low HP") << " OK" << '\n';
}
void pickups() {
    auto world = std::make_unique<World>();
    auto &w = *world;
    auto id = w.add_champion(Team::FireNation, 0, 0, -1, -1, true, -1, "Collector");
    auto &u = *w.find(id);
    w.now_ms = 3000;
    w.obj_.on = true;
    w.rebuild_collision_maps();
    u.botm.level = BotLevel::Beginner;
    u.botm.next_think_ms = 1;
    u.botm.next_plan_ms = 10000;
    u.skill_points = 0;
    u.order = {};
    const int x = u.ux() + 400, y = u.uy();
    // An epic rally point 400 units away is already close enough.
    u.botm.goal = kGoalEpic;
    u.botm.goal_x = x;
    u.botm.goal_y = y;
    w.step_bot(u);
    require(u.order.kind == OrderKind::None);
    // The same Eye, rose and cinder IDs used in lol_objectives.cpp.
    for (auto k : {20, 21, 22}) {
        w.pickups.clear();
        w.drop_pickup(k, 0, 2, x, y);
        require(w.obj_bot(u) && u.botm.goal == kGoalPickup);
    }
    w.now_ms += 300;
    w.step_bot(u);
    require(u.order.kind == OrderKind::AttackMove && u.order.x == x && u.order.y == y);
    const auto n = u.cinders;
    u.x = (x - kPickupReach - 1) * kSub;
    w.obj_rift_step();
    require(u.cinders == n);
    u.x = (x - kPickupReach) * kSub;
    w.obj_rift_step();
    require(u.cinders == n + 1);
    std::cout << "Epic rally, Eye, Rose, Cinder and pickup range OK" << '\n';
}

void sight() {
    MatchConfig cfg;
    cfg.ruleset = std::uint8_t(RuleSet::DotaLike);
    cfg.features = kFeatGlyph | kFeatBuyback;
    auto world = std::make_unique<World>(cfg);
    auto &w = *world;
    require(w.feature(kFeatGlyph) && w.feature(kFeatBuyback));
    auto a = w.add_champion(Team::FireNation, 0, 0, -1, -1, true, -1, "Guard");
    auto b = w.add_champion(Team::EarthNation, 0, 0, -1, -1, false, -1, "Attacker");
    auto &u = *w.find(a);
    auto &e = *w.find(b);
    auto tower = std::ranges::find_if(w.units, [&](const Unit &m) { return m.team == u.team && m.kind == UnitKind::Turret && m.alive; });
    require(tower != w.units.end());
    tower->hp = tower->stats.health.total() / 5;
    u.x = tower->x;
    u.y = tower->y;
    e.x = u.x + 120 * kSub;
    e.y = u.y;
    w.now_ms = 1000000;
    w.step_vision();
    require(w.visible_to(u.team, e));
    auto t = team_slot(u.team);
    w.glyph_n[t] = 1;
    u.order.kind = OrderKind::Interact;
    e.vanish_until = w.now_ms + 100;
    require(!w.visible_to(u.team, e));
    require(w.dota_bot(u) && w.glyph_until[t] == 0);
    e.vanish_until = 0;
    require(!w.dota_bot(u) && w.glyph_until[t] > w.now_ms);
    u.alive = false;
    u.gold = 50000;
    u.respawn_ms = w.now_ms + 60000;
    e.vanish_until = w.now_ms + 100;
    require(!w.dota_bot(u) && !u.alive);
    e.vanish_until = 0;
    require(w.visible_to(u.team, e));
    require(w.dota_bot(u) && u.alive);
    std::cout << "Hidden and visible threats, interaction, glyph and buyback OK" << '\n';
}

} // namespace

int main() {
    using namespace em;
    try {
        const auto packs = split_pack_list(default_lobby_packs());
        set_pack_data(pack_data_text(packs));
        int refused = 0;
        if (!join_pack_champions(packs, &refused) || refused)
            throw std::runtime_error("Run from the game folder with a complete default roster.");
        for (bool shopping : {false, true}) {
            retreat(true, false, false, shopping);
            retreat(false, true, false, shopping);
            retreat(false, false, true, shopping);
            retreat(false, false, false, shopping);
        }
        four_slot_training();
        pickups();
        sight();
    } catch (const std::exception &e) {
        std::cerr << "Bot check failed. " << e.what() << '\n';
        return EXIT_FAILURE;
    }
}
