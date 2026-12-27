#ifdef NDEBUG
#undef NDEBUG
#endif
#include <algorithm>
#include <cassert>
#include <cstdio>
#include "game/match/map_file.hpp"
#include "game/match/maps.hpp"
#include "game/match/pipeline.hpp"
#include "game/mobs/monsters.hpp"
#include "game/packs.hpp"
#include "game/world.hpp"
#include "net/protocol.hpp"

using namespace em;

int main() {
    static_assert(std::size(kMobNameList) == std::size(net::kMobNames));
    for (std::size_t i = 0; i < std::size(kMobNameList); ++i)
        assert(std::string_view(kMobNameList[i]) == net::kMobNames[i]);
    const auto packs = split_pack_list(default_lobby_packs());
    set_pack_data(pack_data_text(packs));
    int refused = 0;
    assert(join_pack_champions(packs, &refused) && !refused && champions().size() >= 2);
    auto doc = doc_of(map_at(map_index("crescent_hollow")));
    doc.camps = {{176,231},{151,213},{155,295}};
    // Deliberately put the smaller units first. They cannot steal the leader's spawn or split a pack.
    doc.spots = {{{173,238},"Cairn Shard"},{{145,208},"Briar Pup"},{{157,218},"Briar Pup"},
                 {{150,290},"Veil Wisp"},{{161,300},"Veil Wisp"},
                 {{176,231},"Cairn Golem"},{{151,213},"Briar Wolf"},{{155,295},"Veil Wraith"}};
    set_custom_maps({doc_to_blob(doc)});
    set_server_rules("epic.vilemaw.pit_range 900\n");
    MatchConfig cfg;
    cfg.map = std::uint8_t(map_index("crescent_hollow"));
    cfg.preset = std::uint8_t(mode_preset_index("hollow_altars"));
    cfg.ruleset = 1;
    World w(cfg);
    const auto a = w.add_champion(Team::FireNation, 0, 0, -1, -1, false, 0, "A");
    const auto b = w.add_champion(Team::EarthNation, 1, 0, -1, -1, false, 1, "B");
    w.now_ms = 65'000;
    w.step_match();
    int leaders = 0, followers = 0, gold = 0, xp = 0;
    for (const auto& g : w.camp_groups) {
        const auto& leader = *w.find(g.members.front());
        if (leader.kind != UnitKind::Monster) continue;
        assert(g.members.size() == (leader.name == "Cairn Golem" ? 2 : 3));
        for (auto id : g.members) {
            const auto& m = *w.find(id);
            assert(m.alive && World::mob_name_id(m));
            const auto& d = kMonsters[std::size_t(m.mob)];
            assert(m.hp == d.hp);
            assert((d.size == MonsterSize::Great) == (id == leader.id));
            if (id == leader.id) ++leaders;
            else ++followers;
            gold += d.gold;
            xp += d.xp;
        }
    }
    assert(leaders == 6 && followers == 10 && gold == 570 && xp == 940);
    w.find(a)->level = w.find(b)->level = 18;
    for (auto& m : w.units) if (m.kind == UnitKind::Monster) {
        w.apply_monster_growth(m);
        const auto& d = kMonsters[std::size_t(m.mob)];
        assert(m.stats.health.base == d.hp_at_18 && m.stats.attack.base == d.attack_at_18);
    }
    w.now_ms = 600'000;
    w.obj_step();
    auto it = std::ranges::find(w.units, "Web Mother", &Unit::name);
    assert(it != w.units.end() && it->alive && it->camp_group < 0);
    auto& boss = *it;
    auto& tank = *w.find(a);
    auto& back = *w.find(b);
    tank.x = boss.x + 200 * kSub;
    back.x = boss.x + 600 * kSub;
    tank.y = back.y = boss.y;
    w.step_monster(boss);
    assert(!boss.aggro);
    w.deal_damage(&back, boss, 10, SubElement::Physical, true, true);
    w.step_monster(boss);
    assert(boss.aggro == a && boss.obj_next_ms == 608'000);
    const auto stacks = [](const Unit& u) {
        for (const auto& st : u.tstats)
            if (st.key == StatKey::Defence && st.value == -50) return int(st.stacks);
        return 0;
    };
    w.obj_after_hit(&boss, tank, 100, true);
    w.obj_after_hit(&boss, back, 100, true);
    assert(stacks(tank) == 1 && stacks(back) == 4);
    boss.obj_count = 3;
    auto hp = back.hp;
    w.obj_after_hit(&boss, tank, 100, true);
    assert(stacks(tank) == 6 && stacks(back) == 9 && back.hp < hp);
    w.now_ms += 500;
    w.obj_step();
    assert(stacks(tank) == 16 && stacks(back) == 19);
    w.now_ms = 608'000;
    w.step_monster(boss);
    assert(boss.obj_form == 1 && boss.obj_next_ms == 609'000 && !tank.pulled);
    back.x = boss.x + 901 * kSub;
    w.now_ms = 609'000;
    w.step_monster(boss);
    assert(!boss.obj_form && tank.pulled && !back.pulled);
    assert(boss.x == boss.home_x && boss.y == boss.home_y);
    std::puts("PASS named camps, level scaling, wire names, pit targeting, corrosion, line slam and web dodge");
}
