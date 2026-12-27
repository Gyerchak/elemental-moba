#include "game/match/pipeline.hpp"
#include "game/mobs/monsters.hpp"
#include "game/packs.hpp"
#include "game/world.hpp"
#include "game/sweet_region.hpp"

#include <algorithm>
#include <memory>
#include <print>
#include <stdexcept>

namespace {
using namespace em;
void check(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}
void skill_shapes() {
    SkillDef basic;
    basic.rank_limit = 5;
    basic.rank_step = 2;
    check(skill_max_rank(basic, 1) == 1 && skill_max_rank(basic, 2) == 1 && skill_max_rank(basic, 3) == 2 &&
          skill_max_rank(basic, 9) == 5 && skill_max_rank(basic, 30) == 5, "finite basic ranks");
    basic.ultimate = true;
    basic.rank_limit = 3;
    basic.rank_step = 5;
    check(!skill_max_rank(basic, 5) && skill_max_rank(basic, 6) == 1 && skill_max_rank(basic, 11) == 2 &&
          skill_max_rank(basic, 16) == 3 && skill_max_rank(basic, 30) == 3, "finite ultimate ranks");
    FxScript sc;
    sc.kind = FxKind::Cone;
    sc.geo = Geo::Line;
    sc.length = 1800;
    sc.width = 40;
    const auto hit = [&](int x, int y, int r = 1) { return touches(script_poly(sc), Circle{x, y, r}); };
    check(hit(75, 20) && !hit(75, 22), "no gaps along a long narrow beam");
    check(hit(1801, 0) && !hit(1802, 0) && !hit(-2, 0), "flat ends of beam");
    sc.sweet_pct = 75;
    sc.zone = SweetZone::Edge;
    check(uses_sweet_polygon(sc), "beam bonus uses the beam outline");
    const auto edge = script_sweet_poly(sc);
    check(edge.n == 4 && contains(edge, 1351, 0) && !contains(edge, 1349, 0) && !contains(edge, 1801, 0) &&
          !contains(edge, 1780, 21), "beam bonus stops at the end and both sides");
    sc.dir = {0, kOne};
    sc.zone = SweetZone::Band;
    sc.sweet_from = 30;
    sc.sweet_size = 20;
    const auto band = script_sweet_poly(sc);
    check(band.n == 4 && contains(band, -19, 541) && !contains(band, -19, 539) && !contains(band, 1, 901), "rotated bonus band");
    sc.zone = SweetZone::Auto;
    sc.sweet_size = sc.sweet_from = 0;
    sc.geo = Geo::Rect;
    sc.radius = 150;
    sc.dir = {0, kOne};
    check(hit(19, -149) && !hit(22, 0) && !hit(0, 152), "rotated rectangle");
    sc.dir = {};
    sc.geo = Geo::Cone;
    sc.length = 400;
    sc.width = 300;
    check(hit(50, 0) && !hit(50, 100) && hit(365, 140) && !hit(395, 140), "curved fan");
    const auto tip = script_sweet_poly(sc);
    for (int x : {90, 285, 315, 365, 395, 430})
        for (int y : {-140, -40, 0, 60, 130})
            check(contains(tip, x, y) == (contains(script_poly(sc), x, y) && script_sweet_at(sc, x, y)), "fan edge agrees with server");
    sc.sweet_pct = 0;
    sc.geo = Geo::Arc;
    sc.inner = 200;
    check(!hit(100, 0) && hit(199, 0) && hit(300, 90), "safe area inside an arc");
    const std::int8_t chevron[] = {-85,-100, 100,0, -85,100, -85,50, 5,0, -85,-50};
    sc.geo = Geo::Custom;
    sc.radius = cast_shape(SkillKind::Cone, 400, 300, 100).radius;
    sc.poly = chevron;
    sc.npoly = int(std::size(chevron));
    check(hit(50, 0) && !hit(-50, 0) && hit(-50, 60), "concave custom shape on a swing");
    sc.geo = Geo::Circle;
    sc.flow = Flow::Fire;
    const Shape disc = script_shape(sc, 270);
    check(disc.n == 1 && disc.c[0].r == 100, "explicit circle keeps its radius");
    std::println("Beam, rotated rectangle, fan, arc, custom and circle passed");
}

void doubles() {
    MatchConfig cfg;
    cfg.ruleset = std::uint8_t(RuleSet::DotaLike);
    auto storage = std::make_unique<World>(cfg);
    auto& w = *storage;
    check(allows(Mech::UnitControl), "Dota control flag");
    const auto id = w.add_champion(Team::FireNation, 0, 0, -1, -1, false, 0, "Owner");
    auto* player = w.find(id);
    SkillDef spell, pet;
    spell.name = "Test bolt";
    spell.kind = SkillKind::Bolt;
    spell.range = 750;
    spell.speed = 1200;
    spell.cast_ms = 80;
    pet.summon = 1;
    pet.clone = true;
    pet.summon_pct = 100;
    player->skill[1] = &spell;
    player->skill[2] = &pet;
    player->ab[1].rank = 1;
    w.summon(*player, pet, player->ux(), player->uy(), 8000);
    check(!w.units_pending_.empty(), "summon created");
    auto& copy = w.spawn_unit(std::move(w.units_pending_.back()));
    w.units_pending_.clear();
    check(copy.clone && copy.master == id && copy.skill[1] == &spell && !copy.skill[2], "double has spells without recursion");
    w.command(copy.id, {.kind = CmdKind::Move, .x = copy.ux()+100, .y = copy.uy()});
    w.step_summon(copy);
    check(copy.order.kind == OrderKind::Move, "pet AI cannot replace manual orders");
    w.command(copy.id, {.kind = CmdKind::Stop});
    w.command(copy.id, {.kind = CmdKind::Cast, .slot = 1, .x = copy.ux()+250, .y = copy.uy()});
    check(copy.casting || copy.ab[1].cd_end_ms > w.now_ms, "double starts casting");
    check(!w.find(id)->casting && !w.find(id)->ab[1].cd_end_ms, "independent double cooldown");
    w.now_ms = copy.expire_ms;
    w.step_summon(copy);
    check(!copy.alive, "controlled double still expires");
    std::println("Dota double has independent movement, spells and expiry");
}
void combat() {
    {
        const auto old = std::make_unique<World>(MatchConfig{}, true);
        check(std::ranges::find(old->units, "Face Stealer", &Unit::name) != old->units.end() &&
              std::ranges::find(old->units, "Korg", &Unit::name) == old->units.end(), "legacy replay objective");
    }
    auto storage = std::make_unique<World>();
    auto& w = *storage;
    check(!allows(Mech::UnitControl), "base mode keeps single-unit control");
    int champ = -1;
    for (const auto& c : champions()) if (c.name == "Azula") champ = int(&c - champions().data());
    check(champ >= 0, "missing passive fixture");
    const auto a = w.add_champion(Team::FireNation, champ, 0, -1, -1, false, 0, "A");
    const auto b = w.add_champion(Team::EarthNation, 0, 0, -1, -1, false, 1, "B");
    Unit& me = *w.find(a);
    Unit& enemy = *w.find(b);
    const auto boss = std::ranges::find(w.units, "Korg", &Unit::name);
    check(boss != w.units.end() && boss->kind == UnitKind::Boss && boss->aggressive && !boss->aggro, "main objective");
    w.now_ms = 300'000;
    w.tick = 1;
    boss->alive = true;
    me.x = boss->x + 250 * kSub;
    enemy.x = boss->x + 400 * kSub;
    me.y = enemy.y = boss->y;
    w.step_monster(*boss);
    check(boss->aggro == me.id, "unprovoked attack");
    enemy.x = boss->x + 160 * kSub;
    w.now_ms += 300;
    w.step_monster(*boss);
    check(boss->aggro == enemy.id, "nearest opponent");
    const auto* p = me.skill[std::size_t(Slot::P)];
    check(p && p->proc == 3 && p->mark_sides == 1 && p->mark_pop_hp == 300, "loaded passive");
    enemy.x = me.x + 150 * kSub;
    w.step_vision();
    check(w.visible_to(me.team, enemy), "target visibility");
    w.regen(me);
    w.step_ground_marks();
    check(w.ground_marks.size() == 1 && w.ground_marks.front().on == enemy.id, "side mark");
    const GroundMark mark = w.ground_marks.front();
    me.x = (2 * enemy.ux() - mark.x) * kSub;
    me.y = (2 * enemy.uy() - mark.y) * kSub;
    w.deal_damage(&me, enemy, 10, SubElement::Physical, true, true);
    check(w.ground_marks.size() == 1, "wrong side");
    me.x = mark.x * kSub;
    me.y = mark.y * kSub;
    me.hp /= 2;
    const auto hp = me.hp, ehp = enemy.hp;
    w.deal_damage(&me, enemy, 10, SubElement::Physical, true, true);
    check(w.ground_marks.empty() && enemy.hp < ehp && me.hp > hp, "weak point payment");
    check(me.proc_ready_ms == w.now_ms + 12'000, "passive timer");
    w.regen(me);
    check(w.ground_marks.empty(), "cooldown");
    w.now_ms = me.proc_ready_ms;
    enemy.vanish_until = w.now_ms + 400;
    w.regen(me);
    check(w.ground_marks.empty() && me.proc_ready_ms == w.now_ms + 500, "hidden target retry");
    w.now_ms += 500;
    w.step_vision();
    w.regen(me);
    check(w.ground_marks.size() == 1, "second passive cycle");
    auto& next = w.ground_marks.front();
    next.side = std::uint8_t(w.side_of(enemy, me));
    next.until_ms = w.now_ms;
    w.mark_set_off(&me, enemy, false, DmgFrom::Skill);
    check(!w.ground_marks.empty(), "expired mark cannot pay on the expiry tick");
    w.step_ground_marks();
    check(w.ground_marks.empty(), "expired mark removal");
    std::println("Nearest champion, side mark, wrong side, damage, healing and timer passed");
}
}
int main() try {
    using namespace em;
    const auto packs = split_pack_list(default_lobby_packs());
    set_pack_data(pack_data_text(packs));
    check(join_pack_champions(packs) > 0, "default champion pack");
    skill_shapes();
    combat();
    doubles();
} catch (const std::exception& e) {
    std::println(stderr, "Combat check failed at {}", e.what());
    return 1;
}
