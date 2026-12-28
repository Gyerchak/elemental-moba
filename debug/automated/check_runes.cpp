// Static coverage of per-colour boundaries, tree prerequisites, cumulative
// stats and the landing/collision math for a targeted displacement.
#include "game/loadout/classic510.hpp"
#include "game/world.hpp"
using namespace em;
namespace {
using namespace em::classic510;
static_assert([] {
    for (auto r:runes) if (stone(r.section*9,r.index+1)->id!=r.id) return false;
    for (auto m:masteries) if (nodes[size_t(position(m.id))]->id!=m.id ||
        (m.prereq && nodes[size_t(position(m.prereq))]->tier>=m.tier)) return false;
    LeaguePage page{}; page.ranks.fill(255);page.stones.fill(255);
    validate(page);
    for (auto s:page.stones) if (s) return false;
    int total=0;
    for (auto v:page.ranks) total+=v;
    if (total!=30) return false;
    page={};
    page.ranks[1]=4;
    page.ranks[7]=1;
    validate(page);
    if (rank(page,4124)!=0) return false;
    page.ranks[3]=page.ranks[7]=1;
    validate(page);
    return rank(page,4124)==1;
}());
static_assert([] {
    LeaguePage page{};
    for (int i=0;i<30;++i) page.stones[size_t(i)]=i<9?1:i<18?8:i<27?9:3;
    Stats s{};
    StatPcts p{};
    apply(s,p,page,18);
    if (s.attack.bonus!=851 || s.defence.bonus!=900 || s.elemental_defence.bonus!=1206 || s.attack_speed.bonus!=1350) return false;
    page={};
    page.stones[0]=19;
    page.stones[9]=7;
    page.ranks[size_t(position(4122))]=3;
    page.ranks[size_t(position(4123))]=2;
    Stats t{};
    apply(t,p,page,18);
    return t.attack.bonus==1000 && t.ability_power==1100 && t.magic_pen==61 && t.physical_lethality==90 && t.health.bonus==2400;
}());
static_assert([] {
    LeaguePage page{},other{};
    for (auto id:{4131,4352,4151,4121,4224}) page.ranks[size_t(position(id))]=1;
    State a{},b{},c{};
    Hit h{}; h.source=1; h.target=2; h.src_champ=h.dst_champ=h.attack=h.crit=true;
    if (on_hit(page,a,other,b,h)!=3 || on_hit(page,a,other,b,h)!=0 || on_hit(page,a,other,c,h)!=3) return false;
    if (a.frenzy.active(2999)!=3 || a.frenzy.active(3000)!=0) return false;
    h.attack=h.crit=false;h.spell=true;
    if (damage(10000,page,a,other,b,h)!=10300) return false;
    on_hit(page,a,other,b,h);
    h.source=3;
    if (damage(10000,other,c,other,b,h)!=10100) return false;
    h.now=3000;
    if (damage(10000,other,c,other,b,h)!=10000) return false;
    h={};h.src_monster=h.dst_champ=h.attack=true;
    on_hit(other,b,page,a,h);
    return !bleed(b,999,10000) && bleed(b,1000,10000)==100 && bleed(b,2000,9900)==99 && !bleed(b,3000,9801);
}());

} // namespace
static_assert([] {
    for (int i=0;i<5;++i) {
        const auto ratio=ranked_max_hp(1000*100,600,50,i,0)/10000;
        if (ratio!=(60+5*i)*100) return false;
        if (ranked_max_hp(10000*100,600,50,i,300)/10000!=30000) return false;
        if (ranked_max_hp(10000*100,600,50,i,0)/10000!=(600+50*i)*100) return false;
    }
    return true;
}());
static_assert(flip_coordinate(125, -425, 100, 793, 693)==125);
static_assert(flip_coordinate(125, -425, 792, 793, 693)>-425);
static_assert(flip_coordinate(125, -425, 793, 793, 693)==-425);
static_assert(flip_coordinate(125, -425, 801, 793, 693)==-425);
static_assert(flip_coordinate(-125, 425, 793, 793, 693)==425);
static_assert(touches(Circle{0,0,265},Circle{200,0,35}));
static_assert(!touches(Circle{0,0,265},Circle{500,0,35}));
static_assert([] {
    SkillDef d{};
    d.pull_to=3;
    d.targeted=true;
    if (targeted_flip(d)) return false;
    d.flip_ms=693;
    if (!targeted_flip(d)) return false;
    d.targeted=false;
    if (targeted_flip(d)) return false;
    d.targeted=true;
    d.pull_to=1;
    return !targeted_flip(d);
}());
static_assert(touches(Circle{0,0,265},Circle{290,0,35}));
static_assert(!touches(Circle{0,0,265},Circle{301,0,35}));
