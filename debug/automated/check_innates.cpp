#include "game/mechanics/growth.hpp"
#include "game/mechanics/form_state.hpp"
#include "game/mechanics/world_innates.hpp"
#include "net/protocol.hpp"

using namespace em;
using namespace em::growth;

static_assert(radius(0) == 275 && radius(0, true) == 137);
static_assert(radius(100) == 322 && radius(100, true) == 161);
static_assert(flight_bonus(1) == 7 && flight_bonus(2) == 15 && flight_bonus(100) == 750);
static_assert(burst(0, 0, 100'000, 0) == 60);
static_assert(burst(4, 10'000, 100'000, 100) == 161);
static_assert(!execute(5'000, 100'000, 0) && execute(4'999, 100'000, 0));
static_assert(execute(7'599, 100'000, 100) && !execute(7'600, 100'000, 100));
static_assert(dust_gain(Slot::R, true, true, true) == 5 && dust_gain(Slot::R, false, true, true) == 0);
static_assert(dust_gain(Slot::E, false, false, true) == 0 && dust_gain(Slot::E, false, true, false) == 1);
static_assert(dust_gain(Slot::Q, true, false, false) == 0 && dust_gain(Slot::Q, true, false, true) == 1);
static_assert(dust_gain(Slot::W, true, true, true) == 0);
static_assert([] {
    Effect::DustField d;
    for (int i = 1; i <= 16; ++i)
        if (contact(d, 1, 125) != (i % 8 == 0)) return false;
    contact(d, 1, 875);
    if (contact(d, 2, 125)) return false;
    contact(d, 0, 0);
    return !contact(d, 2, 875) && contact(d, 2, 125);
}());

static_assert(scales(UnitKind::Minion, MinionType::Melee, false, false) == 0);
static_assert(scales(UnitKind::Minion, MinionType::Ranged, false, false) == 0);
static_assert(scales(UnitKind::Minion, MinionType::Siege, false, false) == 1);
static_assert(scales(UnitKind::Minion, MinionType::Super, false, false) == 1);
static_assert(scales(UnitKind::Monster, {}, false, false) == 0);
static_assert(scales(UnitKind::Monster, {}, true, false) == 1);
static_assert(scales(UnitKind::Monster, {}, true, true) == 3);
static_assert(scales(UnitKind::Champion, {}, false, false) == 3);
static_assert(scales(UnitKind::Boss, {}, false, false) == 3);
static_assert(scales(UnitKind::Turret, {}, false, false) == 0);
static_assert(resistance(4) == 100);

static_assert(hop(0).range == 240 && hop(0).speed == 1025 && hop(1).range == 263 && hop(1).speed == 1100);
static_assert(hop(2).range == 280 && hop(3).range == 300 && hop(3).speed == 1160);
static_assert([] {
    for (auto k : {StatusKind::Root, StatusKind::Polymorph, StatusKind::Stun, StatusKind::Break, StatusKind::Leash}) {
        StatusSet state;
        if (!mobile(state)) return false;
        state.add(k, 100, 0, 1);
        if (mobile(state)) return false;
        state.expire(100);
        if (!mobile(state)) return false;
    }
    return true;
}());

static_assert(surf_pct(1) == 10 && surf_pct(6) == 15 && surf_pct(11) == 25 && surf_pct(16) == 40);
static_assert([] {
    Unit::Surf s;
    sample(s, 1'000, true);
    sample(s, 1'400, true);
    if (s.charge_ms != 0) return false;
    sample(s, 1'900, true);
    if (s.charge_ms != 500) return false;
    sample(s, 2'400, true);
    sample(s, 2'450, false);
    sample(s, 5'450, false);
    if (s.charge_ms != 1000) return false;
    sample(s, 5'650, false);
    if (s.charge_ms != 800) return false;
    sample(s, 5'700, true);
    sample(s, 6'200, true);
    if (s.charge_ms != 900) return false;
    sample(s, 6'300, false);
    sample(s, 10'300, false);
    return s.charge_ms == 0;
}());

static_assert(!execute(1, 100'000, 1'000, MonsterSize::Epic));
static_assert(execute(1, 100'000, 0, MonsterSize::Great));
static_assert(dust_skill(Slot::Q, SkillKind::Field) && !dust_skill(Slot::Q, SkillKind::Dash));
static_assert(!dust_skill(Slot::P, SkillKind::Field) && !dust_skill(Slot::R, SkillKind::Dash));
static_assert([] {
    Effect e;
    e.dust.slot = Slot::Q;
    e.owner = 1;
    e.end_ms = 3'250;
    if (!active_beam(e, 1, 3'249) || active_beam(e, 1, 3'250) || active_beam(e, 2, 1)) return false;
    e.dead = true;
    return !active_beam(e, 1, 10);
}());
static_assert(dust_gain(Slot::E, true, false, false) == 0 && dust_gain(Slot::E, true, false, true) == 1);
static_assert(dust_gain(Slot::R, true, false, false) + dust_gain(Slot::R, true, true, false) == 10);
static_assert(dust_gain(Slot::Q, false, true, false) == 0);




static_assert([] {
    Arsenal a;
    if (a.spend(8)) return false;
    a.cooldown[a.main] = 9911;
    a.swap_hands();
    if (a.main != Arsenal::Siphon || a.spend(49)) return false;
    a.swap_hands();
    if (a.cooldown[a.main] != 9911 || a.ammo[a.main] != 42 || a.ammo[a.off] != 1) return false;
    a.swap_hands();
    if (!a.spend(10) || a.main != Arsenal::Gravity || a.off != Arsenal::Rifle ||
        a.reserve[2] != Arsenal::Siphon || a.ammo[Arsenal::Siphon] != 50) return false;
    for (int shot=0; shot<1500; ++shot) {
        if (shot%31 == 0) a.swap_hands();
        a.spend(shot%17 ? 1 : 10);
        int mask = (1 << a.main) | (1 << a.off);
        for (auto v : a.reserve) mask |= 1 << v;
        if (mask != 31) return false;
        for (int rounds : a.ammo) if (rounds <= 0 || rounds > 50) return false;
    }
    return true;
}());
static_assert([] {
    DualPaths p;
    p.gain(true,48,100);
    p.gain(false,49,200);
    if (p.first || p.available(1,999999)) return false;
    p.gain(true,12,1000);
    if (!p.available(1,1000) || p.available(2,240999) || !p.available(2,241000)) return false;
    p.gain(false,12,2000);
    if (p.available(2,228999) || !p.available(2,229000)) return false;
    p.chosen = 2;
    p.gain(true,90,900000);
    return p.melee == 60 && !p.available(1,900000);
}());
static_assert([] {
    DualPaths p;
    p.gain(true,50,100);
    p.gain(false,50,200);
    return p.first == 2;
}());
static_assert([] {
    TimeReserve bank;
    bank.step(1,4999,true);
    if (bank.half_xp) return false;
    bank.step(1,5000,true);
    bank.step(6,10000,true);
    if (bank.half_xp != 11) return false;
    bank.step(11,15000,true);
    bank.step(16,20000,true);
    bank.step(18,25000,true);
    bank.step(18,120000,false);
    if (bank.half_xp != 57 || bank.transfer(1,119999) || bank.transfer(29,120000) || bank.transfer(0,120000)) return false;
    if (!bank.transfer(28,120000) || bank.half_xp != 1 || bank.ready_at != 240000) return false;
    bank.step(6,130000,true);
    return bank.half_xp == 15 && !bank.transfer(7,239999) && bank.transfer(7,240000) && bank.half_xp == 1;
}());

static_assert([] {
    SkillDef skill{};
    skill.rank_step = 1;
    skill.rank_limit = 7;
    skill.granted_first_rank = true;
    if (skill_max_rank(skill, 1) != 2 || skill_max_rank(skill, 6) != 7 || skill_max_rank(skill, 18) != 7) return false;
    skill.granted_first_rank = false;
    return skill_max_rank(skill, 1) == 1;
}());
static_assert([] {
    int active = 0;
    for (std::size_t n = 0; n < kInnateNames.size(); ++n) {
        if (kInnateNames[n].empty()) return false;
        for (std::size_t m = 0; m < n; ++m)
            if (kInnateNames[m] == kInnateNames[n]) return false;
        active += innate_action(Innate(n));
    }
    return active == 6;
}());
