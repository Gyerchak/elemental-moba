#include "game/loadout/insight.hpp"
#include "game/loadout/rune_page.hpp"
#include "game/world.hpp"
#include <algorithm>

namespace em::insight {
namespace {
bool has(const Unit& u, int id) {
    const auto& p=u.loadout.league;
    return u.kind==UnitKind::Champion && (p.primary==4 || p.secondary==4) && rune_page::has(p,id);
}
constexpr int scale(int level,int lo,int hi) {
    return lo+(hi-lo)*(std::clamp(level,1,18)-1)/17;
}
bool held(StatusKind k) {
    return is_root(k) || (cc_group(k)&(kCcDriven|kCcHard));
}
std::int64_t expiry(const Unit& target, StatusKind kind, std::uint32_t source) {
    for (int i=0;i<target.st.size();++i)
        if (target.st[i].kind==kind && target.st[i].source==source) return target.st[i].until_ms;
    return 0;
}
constexpr int radius=145;
void freeze(World& w,Unit& u,const Unit& target,bool legacy,std::int64_t end) {
    auto& s=u.inspiration_state;
    const auto& stats=u.stats;
    const int slow=legacy ? 60 : std::clamp(20+stats.heal_shield_power*9/1000+
        (stats.ability_power+stats.elemental_power.bonus)*6/10'000+stats.attack.bonus*7/10'000,1,90);
    // Each ray is a row of overlapping frozen circles. The marks share their exact footprint.
    const auto point=[&](int x,int y) {
        if (x<0 || y<0 || x>=kMapUnits || y>=kMapUnits) return;
        s.frost.push_back({x,y,slow,end});
        if (w.ground_marks.size()<96)
            w.ground_marks.push_back({x,y,radius,end,0,u.team,0,SubElement::Ice,std::uint8_t(1u<<team_slot(u.team))});
    };
    const int x=target.ux(), y=target.uy();
    point(x,y);
    const auto ray=[&](Dir d) {
        for (int n=1;n<=4;++n) point(x+d.x*n*175/kOne,y+d.y*n*175/kOne);
    };
    const auto toward=dir_of(u.ux()-x,u.uy()-y);
    if (legacy) return ray({-toward.x,-toward.y});
    ray(toward);
    const Unit* previous=nullptr;
    for (int sign:{-1,1}) {
        const Unit* next=nullptr;
        auto best=1'200LL*1'200;
        for (const auto& other:w.units) {
            if (other.kind!=UnitKind::Champion || !other.alive || other.master || &other==&target ||
                &other==&u || &other==previous || !w.visible_to(u.team,other)) continue;
            const auto distance=dist2(x,y,other.ux(),other.uy());
            if (distance<best) best=distance,next=&other;
        }
        if (next) ray(dir_of(next->ux()-x,next->uy()-y));
        else ray({(-toward.x*500-sign*toward.y*866)/1000,(-toward.y*500+sign*toward.x*866)/1000});
        previous=next;
    }
}
void chill(World& w,Unit& u,Unit& target) {
    auto& list=u.inspiration_state.chills;
    if (std::ranges::any_of(list,[&](auto c){return c.target==target.id && c.ready>w.now_ms;})) return;
    const int peak=scale(u.level,30,40)+(u.stats.range==Range::Melee ? 15 : 0);
    w.apply_cc(u.stats,u.id,target,StatusKind::Slow,2'000,peak/2);
    const auto end=std::min(w.now_ms+2'000,expiry(target,StatusKind::Slow,u.id));
    const auto adjusted=peak*(10'000-std::clamp(target.stats.slow_resist,0,kMaxSlowResist))/10'000;
    list.push_back({target.id,w.now_ms,end,w.now_ms+scale(u.level,7'000,4'000),adjusted});
}
void combat(World& w,Unit& u) {
    auto& s=u.inspiration_state;
    if (w.now_ms-s.combat_at>=5'000) s.combat_start=w.now_ms;
}
}

void item_stats(const Unit& u,const Stats& base,const StatPcts& pct,Stats& stats) {
    if (u.loadout.league.era!=3 || !has(u,8316)) return;
    // Called after equipped items, before skills and runes. Both haste channels represent one stat.
    int count=0;
    for (std::size_t i=0;i<pct.size();++i) {
        const auto key=StatKey(i);
        if (key==StatKey::ElementalHaste || key==StatKey::NonElementalHaste) continue;
        if (!allowed().stat(key)) continue;
        if (pct[i]>0 || stat_value(stats,key)>stat_value(base,key)) ++count;
    }
    add_stat(stats,StatKey::Haste,100*count);
    const int force=count>=10 ? 2'000 : count>=5 ? 800 : 0;
    if (stats.ability_power+stats.elemental_power.bonus>stats.attack.bonus ||
        (stats.ability_power+stats.elemental_power.bonus==stats.attack.bonus && champions()[u.champ].mage))
        stats.ability_power+=force;
    else stats.attack.bonus+=force*6/10;
}

void cast(Unit& u,std::int64_t now) {
    if (u.loadout.league.era!=2 || !has(u,8359)) return;
    u.inspiration_state.loot_hits=2;
    u.inspiration_state.loot_until=now+10'000;
}

void landed(World& w,Unit* from,Unit& target,StatusKind kind) {
    if (!from || target.team==from->team || !has(*from,8351)) return;
    auto& s=from->inspiration_state;
    if (s.glacial_ready>w.now_ms) return;
    if (from->loadout.league.era==2) {
        if (kind!=StatusKind::Slow || w.dmg_tag_.from!=DmgFrom::Item) return;
        s.glacial_ready=w.now_ms+5'000;
        freeze(w,*from,target,true,w.now_ms+5'000);
    } else if (held(kind)) {
        s.glacial_ready=w.now_ms+25'000;
        freeze(w,*from,target,false,std::max(w.now_ms,expiry(target,kind,from->id))+3'000);
    }
}

int hit(World& w,Unit& from,Unit& target,int amount,bool attack) {
    if (amount<=0 || from.team==target.team) return amount;
    auto& s=from.inspiration_state;
    const auto now=w.now_ms;
    if (s.chilled_until>now && target.kind==UnitKind::Champion && target.id!=s.chilled_by) {
        if (const auto* owner=w.find(s.chilled_by); owner && owner->team==target.team)
            amount=int(std::int64_t(amount)*85/100);
    }
    if (from.kind!=UnitKind::Champion) return amount;
    attack=attack && (w.dmg_tag_.from==DmgFrom::Auto || w.dmg_tag_.from==DmgFrom::Other);
    if (attack && s.loot_hits && now<s.loot_until) {
        --s.loot_hits;
        // A larger gold drop substitutes for the historical random consumable pool.
        if (target.kind==UnitKind::Champion) w.earn_gold(from,w.random()%5 ? 5 : 20+int(w.random()%81));
    }
    if (target.kind!=UnitKind::Champion) return amount;
    combat(w,from);
    combat(w,target);
    if (attack && from.loadout.league.era==2 && has(from,8351)) chill(w,from,target);
    if (from.loadout.league.era!=3 || !has(from,8369)) return amount;
    if (now>=s.strike_ready && now-s.combat_start<=250 && (attack || w.dmg_tag_.from==DmgFrom::Skill)) {
        s.strike_until=now+3'000;
        s.strike_ready=now+scale(from.level,25'000,15'000);
        w.earn_gold(from,10);
    }
    if (s.strike_until<=now) return amount;
    const int extra=int(std::int64_t(amount)*7/100);
    const auto payout=std::int64_t(extra)*(from.stats.range==Range::Melee ? 50 : 35)+s.strike_fraction;
    w.earn_gold(from,int(payout/10'000));
    s.strike_fraction=int(payout%10'000);
    return amount+extra;
}

int approach(const World& w,const Unit& u,int tx,int ty,int speed) {
    if (!has(u,8410)) return speed;
    const bool old=u.loadout.league.era==2;
    int bonus=0;
    for (const auto& t:w.units) {
        if (t.kind!=UnitKind::Champion || !t.alive || t.master || &t==&u || (!old && t.team==u.team)) continue;
        if (std::int64_t(t.x-u.x)*(tx-u.x)+std::int64_t(t.y-u.y)*(ty-u.y)<=0) continue;
        for (int i=0;i<t.st.size();++i) {
            const auto& cc=t.st[i];
            if (cc.until_ms<=w.now_ms || !(held(cc.kind) || (cc_group(cc.kind)&kCcMove) || is_cold_slow(cc.kind))) continue;
            const bool mine=cc.source==u.id;
            if ((old || !mine) && dist2(t.ux(),t.uy(),u.ux(),u.uy())>1'000LL*1'000) continue;
            if (old && t.team!=u.team && !mine) continue;
            if (!old && !mine) {
                const auto* source=w.find(cc.source);
                if (!source || source->team!=u.team) continue;
            }
            if (!w.visible_to(u.team,t)) continue;
            bonus=std::max(bonus,old || mine ? 1500 : 750);
        }
    }
    return int(std::int64_t(speed)*(10'000+bonus)/10'000);
}

void tick(World& w,Unit& u) {
    auto& s=u.inspiration_state;
    const auto now=w.now_ms;
    if (!u.alive) s.strike_until=s.loot_until=0;
    if ((s.chills.empty() && s.frost.empty()) || now<s.frost_tick) return;
    s.frost_tick=now+100;
    std::erase_if(s.chills,[&](auto c){return c.ready<=now;});
    for (const auto& c:s.chills) {
        if (c.end<=now) continue;
        auto* t=w.find(c.target);
        if (!t || !t->alive || expiry(*t,StatusKind::Slow,u.id)<c.end) continue;
        const auto ramp=c.peak/2+(c.peak-c.peak/2)*std::min<std::int64_t>(1'500,now-c.start)/1'500;
        t->st.add(StatusKind::Slow,c.end,int(ramp),u.id);
    }
    std::erase_if(s.frost,[&](auto f){return f.end<=now;});
    if (s.frost.empty()) return;
    for (auto& target:w.units) {
        if (!target.alive || target.team==u.team || target.ward || target.is_structure() || !w.targetable(target)) continue;
        for (const auto& f:s.frost) {
            if (dist2(f.x,f.y,target.ux(),target.uy())>radius*radius) continue;
            const auto until=std::min(now+200,f.end);
            const int slow=f.slow*(10'000-std::clamp(target.stats.slow_resist,0,kMaxSlowResist))/10'000;
            if (target.st.has_from(StatusKind::Slow,u.id,slow) && expiry(target,StatusKind::Slow,u.id)>now)
                target.st.add(StatusKind::Slow,until,slow,u.id);
            else w.apply_cc(u.stats,u.id,target,StatusKind::Slow,int(until-now),f.slow);
            if (u.loadout.league.era==3) {
                target.inspiration_state.chilled_until=until;
                target.inspiration_state.chilled_by=u.id;
            }
            break;
        }
    }
}
}
