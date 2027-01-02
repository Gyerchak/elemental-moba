#include "game/match/pipeline.hpp"
#include "game/match/setup_parts.hpp"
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
void caster_scaling() {
    SkillDef skill{};
    skill.dmg = 15;
    skill.dmg_rank = 5;
    skill.ap = 50;
    skill.exact_ap_bp[1] = 6725;
    skill.caster.hp = 800;
    skill.caster.hp_rank = 100;
    skill.caster.bonus_hp = 700;
    skill.caster.bonus_armour = 4000;
    skill.caster.bonus_mr = 4000;
    Stats stats{};
    stats.ability_power = 40000;
    stats.health = {150000,50000};
    stats.defence = {5000,3000};
    stats.elemental_defence = {4000,2000};
    const auto hit = [&](unsigned rank) { return resolve(at_rank(skill,Slot::Q,int(rank)),{.stats=stats,.rank=rank}).damage; };
    check(hit(1)==15+200+160+35+20, "base caster scaling");
    check(hit(2)==20+269+180+35+20, "fractional rank and bonus defence scaling");
    check(hit(3)==25+200+200+35+20, "sparse rank falls back to original ratio");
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

void timed_slow() {
    StatusSet s{};
    check(s.add(StatusKind::Slow, 5100, 35, 7), "ramping slow applied");
    check(s.progress_slow(7, 100, 1000, 15, 35) == 5000, "configured ramp lifetime");
    for (int tick = 0; tick <= 4; ++tick) {
        s.expire(100 + tick * 1000);
        check(s.value(StatusKind::Slow) == 35 + tick * 15, "slow increased once per second");
    }
    s.expire(5100);
    check(!s.has(StatusKind::Slow), "ramping slow expired");
    s.add(StatusKind::Slow, 7100, 80, 7);
    s.progress_slow(7, 5100, 250, -10, 80);
    s.expire(6100);
    check(s.value(StatusKind::Slow) == 40, "decay tied to time");
    s.remove(StatusKind::Slow);
    s.expire(6350);
    check(!s.has(StatusKind::Slow), "cleansed slow stays cleared");
    s.add(StatusKind::Slow, 8000, 35, 12);
    check(!s.progress_slow(7, 6350, 250, 10, 35), "unrelated slow ignored");
    s.expire(7900);
    check(s.value(StatusKind::Slow) == 35, "ordinary slow stayed flat");
}

void projectile_delivery() {
    MatchConfig cfg;
    cfg.tick_hz = 32;
    cfg.ruleset = std::uint8_t(RuleSet::LeagueLike);
    auto world = std::make_unique<World>(cfg);
    auto& w = *world;
    const auto owner = w.add_champion(Team::FireNation, 0, 0, -1, -1, false, 0, "Caster");
    const auto rear = w.add_champion(Team::EarthNation, 0, 0, -1, -1, false, 1, "Rear");
    const auto front = w.add_champion(Team::EarthNation, 0, 0, -1, -1, false, 2, "Front");
    // Insert the distant unit first and cross both in a single step.
    for (auto id : {owner, rear, front}) {
        auto& u = *w.find(id);
        u.x = (u.id == front ? 2400 : u.id == rear ? 2750 : 2000) * kSub;
        u.y = 2000 * kSub;
    }
    SkillDef skill{};
    skill.kind = SkillKind::Bolt;
    skill.impact_radius = 300;
    skill.poly = {100,15, 15,15, 15,100, -15,100, -15,15, -100,15,
                  -100,-15, -15,-15, -15,-100, 15,-100, 15,-15, 100,-15};
    skill.npoly = 24;
    Effect flight{};
    flight.kind = FxKind::Bolt;
    flight.team = Team::FireNation;
    flight.owner = owner;
    flight.base_height = w.ground_height(2000, 2000);
    flight.def = &skill;
    flight.radius = 45;
    flight.x = 2900 * kSub;
    flight.y = 2000 * kSub;
    flight.dir = {kOne, 0};
    Effect contact = flight;
    check(w.projectile_contact(contact, 2000, 2000) && contact.impact_target == front &&
          contact.kind == FxKind::Burst && contact.ux() < 2400 && contact.ux() > 2000, "first swept impact");
    const auto shape = script_poly(w.script_of(contact));
    check(contains(shape, contact.ux() - 230, 2000) && contains(shape, contact.ux(), 2200) &&
          !contains(shape, contact.ux() + 120, 2120), "impact arms and open diagonal");
    flight.y = 3000 * kSub;
    contact = flight;
    w.projectile_contact(contact, 2000, 3000);
    check(!contact.dead && contact.ux() == 2900 && !contact.impact_target && contact.kind == FxKind::Burst, "end of range burst");
    skill.impact_hit_only = true;
    w.projectile_contact(flight, 2000, 3000);
    check(flight.dead && !flight.contact_area, "contact-only projectile expires on miss");

    FxScript wave{};
    wave.kind = FxKind::Wave;
    wave.width = 600;
    wave.zone = SweetZone::Centre;
    wave.sweet_size = 42;
    wave.dir = {0, kOne};
    check(script_sweet_at(wave, 126, 140) && !script_sweet_at(wave, 127, 0), "moving wave centre strip");
    // At 32 Hz the projectile moves 625 units per tick. Test the direction,
    // a target between samples, and the original width after the sweep.
    SkillDef fast{};
    fast.kind = SkillKind::Wave;
    fast.geo = Geo::Rect;
    fast.range = 2500;
    fast.width = 320;
    fast.radius = 40;
    fast.speed = 20000;
    fast.dmg = 100;
    fast.pierce = fast.through_walls = true;
    auto& caster = *w.find(owner);
    caster.skill[1] = &fast;
    caster.ab[1].rank = 1;
    w.now_ms = 300'000;
    const auto hp = w.find(front)->hp;
    w.cast_skill(caster, Slot::Q, 4000, 2000, 0);
    check(!w.fx.empty() && w.fx.back().vx == 625 * kSub && w.fx.back().vy == 0, "wide velocity multiplication");
    w.step_effects();
    check(w.find(front)->hp < hp && w.fx.back().radius == 40 && w.fx.back().width == 320, "swept wave and restored footprint");
    std::println("First contact, range, impact shape, miss and moving wave passed");
}

void attack_distance() {
    MatchConfig cfg;
    cfg.ruleset = std::uint8_t(RuleSet::LeagueLike);
    auto storage = std::make_unique<World>(cfg);
    auto& w = *storage;
    const auto roster = champions();
    const auto plain = std::ranges::find_if(roster, [](const ChampionDef& c) {
        return c.element == Element::None && c.auto_projectile && c.autos.hits == 1 && !c.autos.land_ms && !c.autos.pellets;
    });
    check(plain != roster.end(), "plain autoattack fixture");
    const auto a = w.add_champion(Team::FireNation, int(plain - roster.begin()), 0, -1, -1, false, 0, "Attacker");
    const auto b = w.add_champion(Team::EarthNation, 0, 0, -1, -1, false, 1, "Target");
    const auto c = w.add_champion(Team::FireNation, 0, 0, -1, -1, false, 2, "Observer");
    Unit& me = *w.find(a);
    Unit& enemy = *w.find(b);
    Unit& observer = *w.find(c);
    w.now_ms = 300'000;
    me.x = 2'048 * kSub;
    me.y = enemy.y = observer.y = 2'048 * kSub;
    observer.x = me.x + 600 * kSub;
    me.stats.range = Range::Melee;
    me.stats.true_strike = 1;
    me.attack_range = 150;
    w.step_vision();
    const auto start = [&] {
        enemy.x = me.x + 80 * kSub;
        w.command(a, {.kind = CmdKind::Attack, .target = b});
        w.update_attack(me);
        check(me.windup_end_ms > w.now_ms && me.windup_target == b, "windup starts in range");
        enemy.x = observer.x;
        check(w.visible_to(me.team, enemy) && w.edge_gap(me, enemy) > me.attack_range + 250, "visible target left attack range");
        w.now_ms = me.windup_end_ms;
    };
    const auto hp = enemy.hp;
    check(w.swing_hold(me) == 16, "finite base swing buffer");
    start();
    me.auto_acquired = true;
    w.update_attack(me);
    check(me.order.kind == OrderKind::None && !me.windup_end_ms && enemy.hp == hp, "idle attacker drops a distant target by default");

    const std::string prior = "turret league_s9; minions league_2019";
    const auto parts = lobby_parts_with(prior, Part::AttackDistance, "unlimited");
    check(lobby_parts_with(parts, Part::AttackDistance, "auto") == prior, "removing distance override preserves old setup parts");
    GameLoadout choice, saved;
    choice.name = "Distance";
    choice.parts = parts;
    check(parse_game_loadout(game_loadout_line(choice), saved) && saved.parts == parts,
          "preset round trip keeps the lobby distance setting");
    set_lobby_parts(saved.parts);
    check(w.swing_hold(me) == kUnlimitedSwingHold && rule_value(RuleKey::DotaSwingHold) == 100 * kUnlimitedSwingHold &&
          rule_value(RuleKey::SmiteSwingHold) == 100 * kUnlimitedSwingHold, "unlimited distance across hitbox systems");
    set_server_rules("rule.attack.swing_hold = 25");
    check(w.swing_hold(me) == 25, "explicit server range rule wins over a lobby default");
    set_server_rules("");
    check(w.swing_hold(me) == kUnlimitedSwingHold, "setup selects unlimited swing distance");
    start();
    enemy.vanish_until = w.now_ms + 1;
    w.update_attack(me);
    check(!me.windup_end_ms && enemy.hp == hp, "lost sight still cancels the windup");
    ++w.now_ms;
    start();
    w.command(a, {.kind = CmdKind::Stop});
    check(!me.windup_end_ms && enemy.hp == hp, "stop still cancels the windup");
    start();
    me.auto_acquired = true;
    w.update_attack(me);
    check(enemy.hp < hp && me.attack_ready_ms > w.now_ms, "committed melee hit lands beyond range");
    w.now_ms = me.attack_ready_ms;
    w.update_attack(me);
    check(me.order.kind == OrderKind::None && !me.windup_end_ms, "no second swing or idle chase out of range");

    me.stats.range = Range::Ranged;
    start();
    const auto before = enemy.hp;
    w.update_attack(me);
    check(enemy.hp == before && std::ranges::any_of(w.fx, [&](const Effect& e) {
        return e.kind == FxKind::Auto && e.owner == a && e.target == b;
    }), "committed ranged attack launches at the original target");
    enemy.x += 6'000 * kSub;
    w.command(a, {.kind = CmdKind::Stop});
    for (unsigned i = 0; i < 5 * cfg.tick_hz && enemy.hp == before; ++i) {
        w.now_ms += 1'000 / cfg.tick_hz;
        w.step_effects();
    }
    check(enemy.hp < before, "homing shot follows a long blink after launch");
    set_lobby_parts("");
    check(w.swing_hold(me) == 16, "old recording without the distance part retains the default");
    std::println("Attack distance, sight, stop, melee and projectile checks passed");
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
    caster_scaling();
    skill_shapes();
    timed_slow();
    projectile_delivery();
    combat();
    attack_distance();
    doubles();
} catch (const std::exception& e) {
    std::println(stderr, "Combat check failed at {}", e.what());
    return 1;
}
