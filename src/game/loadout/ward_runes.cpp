#include "game/loadout/ward_runes.hpp"
#include "game/loadout/inspiration.hpp"
#include "game/loadout/rune_page.hpp"
#include "game/world.hpp"
#include <algorithm>

namespace em {
namespace {
bool rune(const Unit& u,int era,int id) {
    return u.kind==UnitKind::Champion && u.loadout.league.era==era && rune_page::has(u.loadout.league,id);
}
void stack(World& w,Unit& u) {
    auto& count=u.inspiration_state.vision_stacks;
    if (count<10) {
        ++count;
        w.recompute_stats(u);
    }
}
bool deep(const World& w,const Unit& owner,const Unit& ward) {
    const int x=ward.ux(), y=ward.uy();
    const auto surface=w.grid.at(x/kCellUnits,y/kCellUnits).surface();
    if (surface==Surface::Water || surface==Surface::DeepWater) return owner.level>=9;
    // Custom maps have no jungle polygons. Use enemy-side neutral camp homes.
    const auto [fx,fy]=w.fountain(owner.team);
    const auto [ex,ey]=w.fountain(owner.team==Team::FireNation ? Team::EarthNation : Team::FireNation);
    if (dist2(x,y,ex,ey)>=dist2(x,y,fx,fy)) return false;
    return std::ranges::any_of(w.units,[&](const Unit& m) {
        return m.kind==UnitKind::Monster && m.team==Team::Neutral && !m.master &&
               dist2(x,y,m.home_x/kSub,m.home_y/kSub)<=1'800LL*1'800;
    });
}
}
int inspiration::memento_haste(const Unit& u) {
    if (!u.inspiration_state.mementos) return 0;
    const bool trinkets=allows(Mech::Wards) && current_ward_era()!=WardEra::S1 &&
                        !(mode_on(MB::Economy) && mode_rules()[MK::NoWards]);
    return trinkets ? 0 : 3*u.inspiration_state.mementos;
}
namespace ward_runes {
void takedown(World& w,Unit& u) {
    if (rune(u,2,8138)) stack(w,u);
    if (!rune(u,3,8140)) return;
    auto& n=u.inspiration_state.mementos;
    if (n>=18) return;
    ++n;
    if (inspiration::memento_haste(u)) return;
    auto& ready=u.item_recharge[kSpecialSlot];
    if (ready>w.now_ms) ready=w.now_ms+(ready-w.now_ms)*(100+6*(n-1))/(100+6*n);
}
void placed(World& w,const Unit& owner,Unit& ward) {
    const auto id=WardId(ward.ward_id-1);
    if (id<WardId::EmberTotem || id>WardId::HollowLantern || !rune(owner,3,8141) || !deep(w,owner,ward)) return;
    ward.stats.health.base+=100;
    ward.hp+=100;
    if (!ward_def(id).life_ms) return;
    const bool trinket=id==WardId::EmberTotem || id==WardId::WatchTotem || id==WardId::WatchTotem2 || id==WardId::GreaterWatchTotem;
    ward.expire_ms+=(trinket ? 45'000 : 30'000)+(trinket ? 105'000 : 15'000)*(std::clamp(owner.level,1,18)-1)/17;
}
void killed(World& w,Unit& killer,const Unit& ward) {
    if (ward.ward_id==1+int(WardId::Zombie)) return;
    const auto spawn=[&](Unit& hero) {
        if (hero.team!=killer.team || !rune(hero,2,8136)) return;
        w.place_ward(hero,ward.ux(),ward.uy(),WardId::Zombie);
        stack(w,hero);
    };
    spawn(killer);
    if (ward.revealed_by!=killer.id)
        if (auto* helper=w.find(ward.revealed_by)) spawn(*helper);
    for (const auto& [id,ms]:ward.assist_by)
        if (id && id!=killer.id && id!=ward.revealed_by && w.now_ms-ms<=10'000)
            if (auto* helper=w.find(id)) spawn(*helper);
}
void expired(World& w,Unit& owner,const Unit& ward) {
    const auto* def=ward_def_of(ward.ward_id);
    if (!def || def->spot_only || !rune(owner,2,8120)) return;
    w.place_ward(owner,ward.ux(),ward.uy(),WardId::Poro);
    stack(w,owner);
}
void observe(World& w,Unit& u) {
    if (u.ward_id==1+int(WardId::Poro)) {
        for (const auto& foe:w.units) {
            if (foe.kind!=UnitKind::Champion || !foe.alive || foe.team==u.team || foe.master ||
                dist2(u.ux(),u.uy(),foe.ux(),foe.uy())>std::int64_t(u.sight)*u.sight || !w.visible_to(u.team,foe)) continue;
            if (auto* owner=w.find(u.master)) stack(w,*owner);
            u.expire_ms=w.now_ms;
            break;
        }
        return;
    }
    auto& sense=u.inspiration_state.sense_ready;
    if (sense>w.now_ms || !rune(u,3,8137) || u.team==Team::Neutral) return;
    const auto team=team_slot(u.team);
    Unit* nearest=nullptr;
    auto best=900LL*900;
    for (auto& ward:w.units) {
        if (!ward.alive || !ward.ward_id || ward.team==u.team || ward_def_of(ward.ward_id)->spot_only ||
            (ward.inspiration_state.tracked_by & (1u<<team))) continue;
        const auto distance=dist2(u.ux(),u.uy(),ward.ux(),ward.uy());
        if (distance>best || w.visible_to(u.team,ward)) continue;
        best=distance;
        nearest=&ward;
    }
    if (!nearest) return;
    nearest->inspiration_state.tracked_by|=1u<<team;
    w.pings.push_back({u.team,PingKind::Danger,nearest->ux(),nearest->uy(),u.id,w.now_ms});
    if (u.level>=11) {
        nearest->shown_until[team]=std::max(nearest->shown_until[team],w.now_ms+10'000);
        nearest->revealed_by=u.id;
    }
    sense=w.now_ms+250'000;
}
}
}
