#include "game/match/pipeline.hpp"
#include "game/mobs/monsters.hpp"
#include "game/packs.hpp"
#include "game/world.hpp"

#include <algorithm>
#include <memory>
#include <print>
#include <stdexcept>

namespace {
using namespace em;
void check(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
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
    combat();
    doubles();
} catch (const std::exception& e) {
    std::println(stderr, "Combat check failed at {}", e.what());
    return 1;
}
