#include "classic_hooks.hpp"
#include "game/mobs/rules.hpp"
#include "game/world.hpp"
#include <limits>

namespace em::classic510 {
// Convenience pages, not historical recommendations. All users can replace any pick.
static constexpr LeaguePage build_page(Role role) {
    LeaguePage page{};
    page.era=1;
    const bool mage=role==Role::Mage, support=role==Role::Support, tank=role==Role::Tank;
    const int ids[]{mage||support?5273:5245,5317,5289,mage?5357:support?5367:tank?5365:role==Role::Marksman?5337:5335};
    for (const Rune& rune:runes)
        if (ids[rune.section]==rune.id)
            std::fill_n(page.stones.begin()+9*rune.section,rune.section==3?3:9,std::uint8_t(rune.index+1));
    const auto set=[&](int id,int n=1){page.ranks[size_t(position(id))]=std::uint8_t(n);};
    if (!support) {
        set(mage?4113:4112,4); set(4114); set(mage?4123:4122,3); set(4124);
        if (!tank) {
            set(mage?4133:4132); set(4134,3); set(mage?4143:4142,3); set(4144); set(4152,3); set(4162);
        }
    }
    set(4211,2); set(4212,2); set(4221); set(4222,3); set(4232);
    if (tank) {
        set(4233,3); set(4234,3); set(4242); set(4243); set(4244); set(4252,2); set(4262);
    } else if (support) {
        set(4311); set(4312,3); set(4313,3); set(4322,3); set(4324); set(4331,3); set(4334);
        set(4341); set(4342); set(4352); set(4353,2); set(4362);
    }
    validate(page);
    return page;
}

static_assert([] {
    for (Role r : {Role::Mage,Role::Marksman,Role::Fighter,Role::Tank,Role::Assassin,Role::Support}) {
        const auto page=build_page(r);
        int n=0;
        for (auto v:page.ranks) n+=v;
        if (n!=30) return false;
        for (auto v:page.stones) if (!v) return false;
    }
    return true;
}());
LeaguePage default_page(Role role) { return build_page(role); }

namespace {
bool enabled(const Unit& u) {return u.kind==UnitKind::Champion && u.loadout.league.era==1;}
bool monster(const Unit& u) {return u.kind==UnitKind::Monster || u.kind==UnitKind::Boss;}
bool lane(const Unit& u) {return u.kind==UnitKind::Minion && !u.master && !u.ward;}
bool near(const Unit& a,const Unit& b,int radius=rules::kXpRange) {
    return dist2(a.ux(),a.uy(),b.ux(),b.uy())<=std::int64_t(radius)*radius;
}
int guardians(const World& w,const Unit& u) {
    if (!rank(u.loadout.league,4252)) return 0;
    int count=0;
    for (auto& o:w.units)
        if (o.kind==UnitKind::Champion && o.alive && !o.clone && o.team!=u.team && near(o,u)) ++count;
    return count;
}
bool wandering(const World& w,const Unit& u) {
    return rank(u.loadout.league,4362) && w.now_ms-std::max(u.last_hurt_ms,u.last_victim_ms)>kRageCombatMs;
}
bool wind(const Unit& u) {return rank(u.loadout.league,4251) && std::int64_t(u.hp)*4<u.stats.health.total();}
void pay(World& w,Unit& u,Restore value) {
    if (!u.alive) return;
    if (value.hp>0) w.heal(u,value.hp,&u);
    if (value.mana>0 && u.stats.resource==ResourceKind::Mana) u.res=std::min(u.res_max,u.res+value.mana);
}
void reward_kill(World& w,Unit& u,bool kill,bool takedown) {
    if (enabled(u)) pay(w,u,restore(u.loadout.league,kill,takedown,
        std::max(0,u.stats.health.total()-u.hp),std::max(0,u.res_max-u.res)));
}
}

int shortcut(int ms,int cdr) {return ms>0 ? ms-scale(ms,cdr) : ms;}
int extend(int ms,int pct) {return ms>0 ? ms+scale(ms,pct) : ms;}
void refresh(World& w,Unit& u,Stats& stats,StatPcts& pct) {
    if (!enabled(u)) return;
    State& st=u.classic_state;
    st.extras=apply(stats,pct,u.loadout.league,u.level);
    st.nearby=guardians(w,u);
    st.wandering=wandering(w,u);
    st.speed_stacks=st.frenzy.active(w.now_ms);
    st.second_wind=wind(u);
    // Missing-health/mana regeneration is evaluated by regen_rates on every tick.
    dynamic(stats,u.loadout.league,st,w.now_ms,u.hp,u.hp,0,0,st.nearby,st.wandering);
    if (st.second_wind) stats.self_heal+=1000;
}
void resources(Unit& u) {
    if (!enabled(u) || u.stats.resource!=ResourceKind::Energy) return;
    u.res_max+=u.classic_state.extras.energy;
    u.res_regen+=u.classic_state.extras.energy_regen;
}
void regen_rates(const Unit& u,std::int64_t& hp,std::int64_t& mana) {
    if (!enabled(u)) return;
    const bool has_mana=u.stats.resource==ResourceKind::Mana;
    Stats extra{};
    dynamic(extra,u.loadout.league,u.classic_state,0,u.hp,u.stats.health.total(),
            has_mana?u.res:0,has_mana?u.res_max:0,0,false);
    hp+=extra.hp_regen;
    if (extra.self_heal) hp+=hp/10;
    mana+=extra.mana_regen;
}
void spawn(World& w,Unit& u,bool initial) {
    if (!enabled(u)) return;
    auto& st=u.classic_state;
    if (initial) u.gold+=st.extras.start_gold;
    if (st.extras.shield)
        u.st.add(StatusKind::Shield,std::numeric_limits<std::int64_t>::max(),st.extras.shield,u.id);
    (void)w;
}
void consume(World& w,Unit& u) {
    if (enabled(u)) pay(w,u,biscuit(u.loadout.league));
}
void slain(World& w,Unit* killer,Unit& dead) {
    if (enabled(dead)) {
        auto& st=dead.classic_state;
        st.spell=st.blade=st.frenzy={};
        st.blade_ready=0;
    }
    if (!killer || killer->team==dead.team || dead.is_structure() || dead.ward) return;
    reward_kill(w,*killer,true,dead.kind==UnitKind::Champion);
    if (lane(dead) && killer->kind==UnitKind::Champion)
        for (auto& o:w.units)
            if (&o!=killer && o.team==killer->team && o.alive && enabled(o) && scavenger(o.loadout.league,near(o,dead,1100)))
                w.earn_gold(o,1);
}
void assist(World& w,Unit& u) {reward_kill(w,u,false,true);}
void tick(World& w,Unit& u) {
    State& st=u.classic_state;
    if (st.bleed_at && u.alive && monster(u)) {
        const int hund=bleed(st,w.now_ms,u.hp);
        if (hund>0) {
            auto* owner=w.find(st.bleed_owner);
            const auto tag=w.dmg_tag_;
            w.dmg_tag_={DmgFrom::Burn};
            w.deal_damage(owner,u,(hund+50)/100,SubElement::Physical,true,false);
            w.dmg_tag_=tag;
        }
    }
    if (!enabled(u)) return;
    const auto hz=std::int64_t(w.cfg.tick_hz);
    st.gold_credit+=st.extras.gold10;
    if (st.gold_credit>=1000*hz) {
        w.earn_gold(u,int(st.gold_credit/(1000*hz)));
        st.gold_credit%=1000*hz;
    }
    if (!u.alive) return;
    if (rank(u.loadout.league,4344)) {
        for (const auto& other:w.units)
            if (other.alive && other.kind==UnitKind::Champion && other.team==u.team &&
                other.level>u.level && !other.clone && near(other,u)) {
                st.xp_credit+=inspiration(u.loadout.league,true);
                break;
            }
        if (st.xp_credit>=10*hz) {
            const auto xp=st.xp_credit/(10*hz);
            st.xp_credit%=10*hz;
            w.give_xp(u,xp);
        }
    }
    if (st.speed_stacks!=st.frenzy.active(w.now_ms) || st.nearby!=guardians(w,u) ||
        st.wandering!=wandering(w,u) || st.second_wind!=wind(u)) w.recompute_stats(u);
}
int hit(World& w,Unit* src,Unit& dst,int hund,bool physical,bool is_auto) {
    if (!src || src->team==dst.team || dst.ward || dst.is_structure() || w.dmg_type_ ||
        (!enabled(*src) && !enabled(dst) && src->kind!=UnitKind::Champion)) return hund;
    constexpr LeaguePage empty{};
    const auto& a=enabled(*src)?src->loadout.league:empty;
    const auto& b=enabled(dst)?dst.loadout.league:empty;
    const auto tag=w.dmg_tag_;
    const bool dot=tag.from==DmgFrom::Burn || (w.hit_flags_&kHitDot);
    const bool spell=tag.from==DmgFrom::Skill || dot;
    const auto* skill=spell && tag.slot<src->skill.size()?src->skill[tag.slot]:nullptr;
    const bool area=skill && (skill->pierce || skill->radius>0 || skill->kind==SkillKind::Cone || skill->kind==SkillKind::Wave);
    const bool attack=is_auto && (tag.from==DmgFrom::Auto || tag.from==DmgFrom::Other);
    const bool impaired=!src->st.can_move() || src->st.has(StatusKind::Slow) || src->st.has(StatusKind::Cooling) ||
                        src->st.has(StatusKind::Freezing) || src->st.has(StatusKind::Drowsy);
    const Hit h{w.now_ms,src->id,dst.hp,dst.stats.health.total(),src->kind==UnitKind::Champion,dst.kind==UnitKind::Champion,
                src->stats.range==Range::Melee,dst.stats.range==Range::Melee,attack,spell,bool(w.hit_flags_&kHitCrit),
                area,dot,!physical,monster(*src),lane(dst)||monster(dst),impaired,dst.id};
    auto& sa=src->classic_state;
    auto& sb=dst.classic_state;
    hund=damage(hund,a,sa,b,sb,h);
    if (attack && rank(a,4154)) {
        const auto& s=src->stats;
        std::int64_t mr=dst.stats.elemental_defence.total();
        if (mr>0) mr=std::max<std::int64_t>(0,mr*std::clamp(10000-s.magic_pen_pct,0,10000)/10000-s.magic_pen);
        hund+=int(mitigate(arcane_blade(a,s.ability_power),mr));
    }
    if (hund>0)
        if (const int gold=on_hit(a,sa,b,sb,h)) w.earn_gold(*src,gold);
    return hund;
}
}
