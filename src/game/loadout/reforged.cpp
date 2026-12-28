#include "game/loadout/reforged.hpp"
#include "game/loadout/rune_page.hpp"
#include "game/loadout/inspiration.hpp"
#include "game/world.hpp"
#include <algorithm>
#include <utility>

namespace em::reforged {
namespace {
constexpr int scale(int lvl,int low,int high) {
    return low+(std::clamp(lvl,1,18)-1)*(high-low)/17;
}
constexpr int percent(int value,int basis_points) {
    return int(std::int64_t(value)*basis_points/10000);
}
constexpr int with_haste(int ms,int points) {
    return int(std::int64_t(ms)*100/(100+points));
}
static_assert(scale(1,1000,20000)==1000 && scale(18,1000,20000)==20000);
static_assert(with_haste(120000,20)==100000 && percent(900,6000)==540);
bool old(const Unit& u) { return u.loadout.league.era==2; }
bool ranged(const Unit& u) { return u.stats.range==Range::Ranged; }
bool has(const Unit& u,int id) { return rune_page::has(u.loadout.league,id); }
bool magical(const Unit& u,const Stats& s) {
    if (s.ability_power!=s.attack.bonus) return s.ability_power>s.attack.bonus;
    return u.champ>=0 && u.champ<int(champions().size()) && champions()[u.champ].mage;
}
int adaptive_damage(World& w,const Unit& u,const Unit& dst,int amount) {
    const auto& s=u.stats;
    const bool magic=magical(u,s);
    std::int64_t defence=magic ? dst.stats.elemental_defence.total() : dst.stats.defence.total();
    if (magic && defence>0) defence=std::max<std::int64_t>(0,defence*std::clamp(10000-s.magic_pen_pct,0,10000)/10000-s.magic_pen);
    if (!magic && defence>0) defence=w.smite_pierce(s,defence);
    return int(mitigate(amount,defence));
}
void restore(Unit& u,int amount) {
    if (u.stats.resource==ResourceKind::Energy || u.stats.resource==ResourceKind::Mana)
        u.res=std::min(u.res_max,u.res+amount);
}
bool pursuit(const World& w,const Unit& u) {
    return w.now_ms-std::max(u.last_hurt_ms,u.last_victim_ms)>kRageCombatMs;
}
int legend(const Unit& u) { return u.rune_state.legend_points/100; }
}

int ability_ms(const Unit& u,bool special,bool ultimate,int ms) {
    if (ms<=0 || u.loadout.league.era<2) return ms;
    if (special) {
        const bool cosmic=has(u,8347);
        if (old(u)) return cosmic?percent(ms,9500):ms;
        return with_haste(ms,(cosmic?18:0)+inspiration::memento_haste(u));
    }
    if (ultimate && old(u) && has(u,8106)) return percent(ms,9500-400*u.rune_state.hunters);
    return ms;
}
int item_ms(const Unit& u,int ms) {
    if (ms<=0 || u.loadout.league.era<2) return ms;
    if (!old(u)) return has(u,8347)?with_haste(ms,10):ms;
    const int cdr=(has(u,8347)?500:0)+(has(u,8134)?1500+500*u.rune_state.hunters:0);
    return percent(ms,10000-cdr);
}

void refresh(const World& w,const Unit& u,Stats& s) {
    const auto& p=u.loadout.league;
    const auto& r=u.rune_state;
    const auto& sh=p.shards;
    const bool legacy=old(u);
    int force=(sh[0]==0?900:0)+(sh[1]==0?900:0);
    if (sh[0]==1) s.attack_speed.bonus+=1000;
    if (legacy) {
        const int cdr=(sh[0]==2 ? scale(u.level,100,1000):0)+(has(u,8347)?500:0);
        if (cdr) {
            const int haste=std::max(0,s.non_elemental_haste);
            const int cap=has(u,8347)?4500:4000;
            const int total=std::min(cap,cdr+int(10000LL*haste/(10000LL+haste)));
            add_stat(s,StatKey::Haste,10000*total/(10000-total)-haste);
        }
        for (int i:{1,2}) {
            if (sh[i]==1) s.defence.bonus+=600;
            if (sh[i]==2) s.elemental_defence.bonus+=800;
        }
        if (sh[2]==0) s.health.bonus+=scale(u.level,1500,9000);
    } else {
        if (sh[0]==2) add_stat(s,StatKey::Haste,800);
        if (sh[1]==1) s.move_speed_pct+=250;
        for (int i:{1,2}) if (sh[i]==2) s.health.bonus+=scale(u.level,1000,20000);
        if (sh[2]==0) s.health.bonus+=6500;
        if (sh[2]==1) { s.tenacity+=1500; s.slow_resist+=1500; }
    }
    const int stacks=legend(u);
    if (has(u,9104)) s.attack_speed.bonus+=300+150*std::min(10,stacks);
    if (has(u,9105)) {
        if (legacy) s.tenacity+=500+250*std::min(10,stacks);
        else s.basic_haste+=150*std::min(10,stacks);
    }
    if (has(u,9103)) {
        s.lifesteal+=legacy ? 60*std::min(20,stacks) : 45*std::min(15,stacks);
        if (!legacy && stacks>=15) s.health.bonus+=8500;
    }
    if (has(u,8105) && pursuit(w,u)) s.move_speed.bonus+=legacy ? 1000+900*r.hunters : 800*r.hunters;
    if (has(u,8106) && !legacy) s.ultimate_haste+=600+500*r.hunters;
    if (r.stacks_end>w.now_ms) {
        if (has(u,8008)) s.attack_speed.bonus+=legacy ? scale(u.level,4000,11000) : r.stacks*(ranged(u)?400:600);
        if (has(u,8010)) force+=r.stacks*(legacy ? scale(u.level,200,600) : scale(u.level,180,400));
    }
    if (magical(u,s)) s.ability_power+=force;
    else s.attack.bonus+=percent(force,6000);
}

void tick(World& w,Unit& u) {
    auto& r=u.rune_state;
    const auto now=w.now_ms;
    if (!u.alive) {
        r.stacks_end=r.combat_end=r.exposure_end=r.tempo_start=0;
        r.stacks=r.hits=0;
        r.positioned=false;
        return;
    }
    bool changed=false;
    if (r.stacks_end && r.stacks_end<=now) {
        r.stacks_end=0; r.stacks=0; r.hits=0;
        changed=true;
    }
    if (r.tempo_start && now>=r.tempo_start) {
        r.tempo_start=0; r.stacks_end=now+3000;
        changed=true;
    }
    if (has(u,8105) && r.pursuit!=pursuit(w,u)) { r.pursuit=!r.pursuit; changed=true; }
    if (has(u,8021)) {
        if (r.positioned && u.moving && r.energy<100) {
            const auto travel=isqrt(dist2(u.ux(),u.uy(),r.last_x,r.last_y));
            // One charge per 24 world units. Keep sub-charge remainder across ticks.
            r.remainder+=int(std::min<std::int64_t>(travel,2400));
            r.energy=std::min(100,r.energy+r.remainder/24);
            r.remainder%=24;
        }
        r.last_x=u.ux(); r.last_y=u.uy(); r.positioned=true;
    }
    if (changed) w.recompute_stats(u);
}

void excess(World& w,Unit& u,int amount) {
    if (amount<=0 || !old(u) || !has(u,9101)) return;
    constexpr int tag=9101;
    int shield=0;
    for (int i=0;i<u.st.size();++i)
        if (u.st[i].kind==StatusKind::Shield && u.st[i].tag==tag) shield=u.st[i].value;
    const int cap=1000+u.stats.health.total()/10;
    const int result=std::min(cap,shield+percent(amount,scale(u.level,2000,10000)));
    if (result>shield)
        u.st.add(StatusKind::Shield,w.now_ms+6000,result,u.id,{.same=Stack::Newest,.by=kStackByThing,.tag=tag});
}

int hit(World& w,Unit* src,Unit& dst,int amount,bool auto_hit) {
    if (!src || src->team==dst.team || amount<=0 || w.dmg_tag_.from==DmgFrom::Keystone) return amount;
    Unit& u=*src;
    auto& r=u.rune_state;
    const auto now=w.now_ms;
    const bool champion=dst.kind==UnitKind::Champion;
    const bool legacy=old(u);
    const bool spell=w.dmg_tag_.from==DmgFrom::Skill;
    const bool attack=auto_hit && (w.dmg_tag_.from==DmgFrom::Auto || w.dmg_tag_.from==DmgFrom::Other);
    if (champion && dst.rune_state.exposure_end>now && !w.dmg_type_)
        amount=percent(amount,10000+dst.rune_state.exposure);
    if (u.loadout.league.era<2 || u.kind!=UnitKind::Champion) return amount;
    if (legacy && has(u,8135) && (spell || w.dmg_tag_.from==DmgFrom::Burn)) {
        const auto* d=w.dmg_tag_.slot<u.skill.size()?u.skill[w.dmg_tag_.slot]:nullptr;
        const int share=percent(amount,150+250*r.hunters);
        w.heal(u,d && (d->radius>0 || d->pierce) ? share/3 : share,&u);
    }
    if (attack && has(u,8021)) {
        if (r.energy>=100) {
            const auto& s=u.stats;
            int heal=legacy ? scale(u.level,300,6000)+percent(s.attack.bonus+s.ability_power,3000)
                            : scale(u.level,1500,16000)+s.attack.bonus/10+s.ability_power/20;
            if (!legacy && ranged(u)) heal=percent(heal,6000);
            if (dst.kind==UnitKind::Minion) heal=percent(heal,legacy ? (ranged(u)?2000:10000) : 1500);
            w.heal(u,heal,&u);
            u.st.add(StatusKind::Haste,now+1000,(!legacy && ranged(u))?15:20,u.id);
            r.energy=r.remainder=0;
        } else r.energy=std::min(100,r.energy+6);
    }
    if (!champion) return amount;
    const int maximum=std::max(1,dst.stats.health.total());
    const int own=std::max(1,u.stats.health.total());
    if (!w.dmg_type_) {
        if (has(u,8014) && dst.hp*5LL<maximum*2LL) amount=percent(amount,10800);
        if (has(u,8017)) {
            if (legacy && maximum*10LL>=own*11LL)
                amount=percent(amount,10500+int(std::min(1000LL,(maximum*10LL-own*11LL)*1000/(own*9LL))));
            if (!legacy && dst.hp*5LL>maximum*3LL) amount=percent(amount,10800);
        }
        if (has(u,8299) && u.hp*5LL<own*3LL)
            amount=percent(amount,10500+int(std::min(600LL,(own*6LL-u.hp*10LL)*200/own)));
    }
    if (has(u,8009) && !legacy && now>=r.mana_ready) {
        r.mana_ready=now+8000;
        restore(u,u.stats.resource==ResourceKind::Energy?600:percent(scale(u.level,600,5000),ranged(u)?8000:10000));
    }
    bool changed=false;
    if (has(u,8005)) {
        if (!legacy && r.combat_end>now && !w.dmg_type_) amount=percent(amount,10800);
        if (!legacy && r.combat_end>now) r.combat_end=now+5000;
        else if (attack && (!legacy || dst.rune_state.exposure_end<=now)) {
            if (r.attack_target!=dst.id || r.stacks_end<=now) r.hits=0;
            r.attack_target=dst.id;
            r.stacks_end=now+4000;
            if (++r.hits==3) {
                amount+=adaptive_damage(w,u,dst,scale(u.level,4000,legacy?18000:16000));
                r.hits=0;
                if (legacy) {
                    dst.rune_state.exposure_end=now+6000;
                    dst.rune_state.exposure=scale(u.level,800,1200);
                } else r.combat_end=now+5000;
            }
        }
    }
    if (has(u,8008)) {
        if (legacy) {
            if (r.stacks_end>now && attack) r.stacks_end=std::max(r.stacks_end,r.tempo_ready+std::int64_t(1500));
            if (r.stacks_end<=now && now>=r.tempo_ready) { r.tempo_start=now+1500; r.tempo_ready=now+6000; }
        } else if (attack) {
            if (r.stacks>=6 && r.stacks_end>now) {
                const int raw=ranged(u) ? scale(u.level,600,2400):scale(u.level,900,3000);
                amount+=adaptive_damage(w,u,dst,percent(raw,10000+std::max(0,u.stats.attack_speed.bonus)));
            }
            r.stacks=std::min(6,r.stacks+1); r.stacks_end=now+6000; changed=true;
        }
    }
    if (has(u,8010)) {
        if (r.stacks>=(legacy?5:12) && r.stacks_end>now) {
            if (legacy && !w.dmg_type_) {
                const int converted=int(std::clamp<std::int64_t>(8LL*w.last_pre_,0,160000000));  // 8% of raw whole points, in hundredths
                amount=percent(amount,9200)+converted;
                w.heal(u,converted,&u);
            } else if (!legacy) w.heal(u,percent(amount,ranged(u)?500:800),&u);
        }
        const bool periodic=w.hit_flags_&kHitDot;
        if (attack || (spell && (!periodic || now>=r.next_conqueror))) {
            r.stacks=std::min(legacy?5:12,r.stacks+(legacy || (attack && ranged(u))?1:2));
            r.stacks_end=now+(legacy?(ranged(u)?2000:8000):5000);
            if (periodic) r.next_conqueror=now+5000;
            changed=true;
        }
    }
    if (changed) w.recompute_stats(u);
    return amount;
}

void takedown(World& w,Unit& u,const Unit& victim,bool kill) {
    if (u.kind!=UnitKind::Champion || u.team==victim.team || u.loadout.league.era<2 || victim.clone || victim.ward) return;
    const bool champion=victim.kind==UnitKind::Champion, legacy=old(u);
    const int before=legend(u);
    int points=0;
    if (champion || victim.kind==UnitKind::Boss) points=100;
    else if (kill && victim.kind==UnitKind::Monster) points=25;
    else if (kill && victim.kind==UnitKind::Minion) points=4;
    auto& r=u.rune_state;
    r.legend_points=std::min(2000,r.legend_points+points);
    if (kill && !legacy && has(u,9101)) w.heal(u,scale(u.level,100,2300),&u);
    bool changed=before!=legend(u);
    if (champion) {
        if (has(u,9111)) {
            const int total=u.stats.health.total();
            const int missing=std::max(0,total-u.hp);
            w.heal(u,legacy ? percent(missing,1200) : missing/20+total/40,&u);
            u.gold+=20;
        }
        if (has(u,8009)) {
            if (!legacy || u.stats.resource==ResourceKind::Mana) restore(u,percent(u.res_max,legacy?2000:1500));
            if (legacy) for (std::size_t i=1;i<u.skill.size();++i)
                if (u.skill[i] && u.skill[i]->ultimate && u.ab[i].cd_end_ms>w.now_ms)
                    u.ab[i].cd_end_ms=std::max(w.now_ms,u.ab[i].cd_end_ms-w.resolved(u,Slot(i)).cooldown_ms/10);
        }
        if (r.hunters<int(r.unique.size()) && std::ranges::find(r.unique,victim.id)==r.unique.end()) {
            r.unique[r.hunters++]=victim.id;
            if (!legacy && has(u,8135)) u.gold+=50+20*(r.hunters-1);
            changed=true;
        }
    }
    if (changed && u.alive) w.recompute_stats(u);
}
} // namespace em::reforged
