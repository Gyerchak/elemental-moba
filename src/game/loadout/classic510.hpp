#pragma once
#include "game/loadout/loadout.hpp"
#include "classic510_state.hpp"
#include "classic510_data.hpp"
#include <algorithm>
#include <cstddef>

namespace em::classic510 {
using std::size_t;
constexpr std::array<int,5> offsets{0,19,43,65,98};
constexpr const Rune* stone(int slot, int choice) {
    if (slot < 0 || slot >= 30 || choice <= 0) return nullptr;
    const auto section = size_t(slot / 9);
    const int pos = offsets[section] + choice - 1;
    return pos < offsets[section+1] ? &runes[size_t(pos)] : nullptr;
}
// The four digits encode season, tree, tier and column.
constexpr int position(int id) {
    if (id < 4111 || id > 4364 || id%10 < 1 || id%10 > 4 || id/10%10 < 1 || id/10%10 > 6) return -1;
    return (id/100 - 41)*24 + (id/10%10 - 1)*4 + id%10 - 1;
}
constexpr auto nodes = [] {
    std::array<const Mastery*,72> table{};
    for (const auto& m : masteries) table[size_t(position(m.id))] = &m;
    return table;
}();
constexpr int rank(const LeaguePage& p, int id) {
    const int i = position(id);
    return i < 0 || !nodes[size_t(i)] ? 0 : std::min(int(p.ranks[size_t(i)]),nodes[size_t(i)]->max_rank);
}
constexpr bool unlocked(const LeaguePage& p, const Mastery& m) {
    int spent = 0;
    for (int j=0; j<m.tier*4; ++j) spent += p.ranks[size_t(24*m.tree+j)];
    return spent >= m.tier*4 && (!m.prereq || rank(p,m.prereq)==nodes[size_t(position(m.prereq))]->max_rank);
}
constexpr void validate(LeaguePage& p) {
    for (size_t i=0; i<p.stones.size(); ++i)
        if (!stone(int(i),p.stones[i])) p.stones[i]=0;
    int left=30;
    for (size_t i=0; i<nodes.size(); ++i) {
        const auto* m=nodes[i];
        p.ranks[i]=std::uint8_t(m && unlocked(p,*m) ? std::min(left,rank(p,m->id)) : 0);
        left-=p.ranks[i];
    }
}
constexpr int scale(int value,int pct) { return int(std::int64_t(value)*pct/10000); }
constexpr int graded(int r) { return r ? 50+150*r : 0; } // 2, 3.5, 5
constexpr Extras apply(Stats& s,StatPcts& pct,const LeaguePage& p,int level) {
    Extras e;
    level=std::clamp(level,1,18);
    std::array<std::int64_t,size_t(Key::Count)> values{};
    for (size_t i=0; i<p.stones.size(); ++i) {
        const auto* rune=stone(int(i),p.stones[i]);
        if (!rune) continue;
        for (auto t : {rune->first,rune->second})
            values[size_t(t.key)]+=std::int64_t(t.amount)*(t.scaling?level:1);
    }
    const auto v=[&](Key k){return int((values[size_t(k)]+5000)/10000);};
    const auto r=[&](int id){return rank(p,id);};
    const auto growth=[&](int n,int step){return n ? ((1+n*step)*100*level+9)/18 : 0;};
    s.attack.bonus+=v(Key::AD)+growth(r(4122),3)+400*r(4132);
    s.attack.bonus+=scale(s.attack.bonus,graded(r(4142)));
    s.ability_power+=v(Key::AP)+growth(r(4123),5)+600*r(4133);
    pct[size_t(StatKey::AbilityPower)]+=graded(r(4143));
    s.attack_speed.bonus+=v(Key::AS)+125*r(4112);
    s.crit_chance+=v(Key::Crit);
    s.crit_damage+=v(Key::CritDmg);
    s.physical_lethality+=v(Key::ArPen);
    s.magic_pen+=v(Key::MPen);
    s.physical_pen+=200*r(4152);
    s.magic_pen_pct+=200*r(4152);
    s.health.bonus+=v(Key::HP)+1200*r(4222);
    pct[size_t(StatKey::Health)]+=v(Key::HealthPct)+300*r(4232);
    s.defence.bonus+=v(Key::Armor)+graded(r(4233));
    s.elemental_defence.bonus+=v(Key::MR)+graded(r(4234));
    s.defence.bonus+=scale(s.defence.bonus,250*r(4213));
    s.elemental_defence.bonus+=scale(s.elemental_defence.bonus,250*r(4213));
    s.hp_regen+=v(Key::HPRegen)+20*r(4212);
    s.tenacity+=1500*r(4262);
    s.slow_resist+=1000*r(4242);
    s.mana+=v(Key::Mana)+2500*r(4313);
    s.mana_regen+=v(Key::MPRegen);
    s.move_speed_pct+=v(Key::MS)+50*r(4312);
    s.lifesteal+=v(Key::LifeSteal)+100*r(4333);
    s.spellvamp+=v(Key::SpellVamp)+100*r(4333);
    e.cdr=std::min(4000,v(Key::CDR)+125*r(4113)+graded(r(4353)));
    const int haste=(10000*e.cdr+(10000-e.cdr)/2)/(10000-e.cdr);
    s.elemental_haste+=haste;
    s.non_elemental_haste+=haste;
    e.energy=v(Key::Energy);
    e.energy_regen=v(Key::EnergyRegen);
    e.gold10=v(Key::Gold)+50*r(4331);
    e.xp_pct=v(Key::XP);
    e.respawn_pct=v(Key::Revival);
    e.start_gold=40*r(4342);
    e.summon_cdr=graded(r(4322))*2;
    e.item_cdr=graded(r(4353))*4;
    e.recall_ms=1000*r(4311);
    e.shield=5000*r(4253);
    e.trinket_pct=1500*r(4314);
    e.potion_pct=1000*r(4324);
    e.buff_pct=2000*r(4332);
    return e;
}
constexpr void dynamic(Stats& s,const LeaguePage& p,const State& st,std::int64_t now,
                       int hp,int max_hp,int mana,int max_mana,int nearby,bool out_of_combat) {
    const int guard=nearby*rank(p,4252);
    s.defence.bonus+=guard*100+scale(guard*100,250*rank(p,4213));
    s.elemental_defence.bonus+=guard*50+scale(guard*50,250*rank(p,4213));
    if (out_of_combat) s.move_speed.bonus+=2000*rank(p,4362);
    s.attack_speed.bonus+=st.frenzy.active(now)*500;
    constexpr int regen[]{0,350,675,1000};
    s.hp_regen+=int(std::int64_t(std::max(0,max_hp-hp))*regen[rank(p,4241)]/500000);
    s.mana_regen+=scale(std::max(0,max_mana-mana),10*rank(p,4343));
    if (rank(p,4323)) s.hp_regen+=max_mana/1500;
    if (std::int64_t(hp)*4<max_hp && rank(p,4251)) s.self_heal+=1000;
}
struct Hit {
    std::int64_t now=0;
    std::uint32_t source=0;
    int hp=0,max_hp=0;
    bool src_champ=false,dst_champ=false,src_melee=false,dst_melee=false,attack=false,spell=false;
    bool crit=false,aoe=false,dot=false,magic=false,src_monster=false,dst_farm=false,src_impaired=false;
    std::uint32_t target=0;
    bool allied_exposure=true;
};
constexpr int damage(int raw,const LeaguePage& src,const State& a,const LeaguePage& dst,const State& b,const Hit& h) {
    std::int64_t d=raw;
    const auto adjust=[&](int pct){d=d*(10000+pct)/10000;};
    if (h.src_champ) {
        if (rank(src,4114) && h.dst_farm && (h.attack||h.spell) && !h.aoe && !h.dot) d+=200;
        if (rank(src,4111)) adjust(h.src_melee?200:150);
        if (rank(src,4162)) adjust(300);
        if (const int n=rank(src,4134); n && h.dst_champ && std::int64_t(h.hp)*100<std::int64_t(h.max_hp)*(5+15*n)) adjust(500);
        if (h.attack) adjust(100*a.blade.active(h.now));
        if (h.spell) adjust(100*a.spell.active(h.now));
        if (h.allied_exposure)
            for (const auto& m:b.marks) if (m.source!=h.source && h.now<m.exposed_until) {adjust(100);break;}
    }
    if (h.dst_champ) {
        if (rank(dst,4111)) adjust(h.dst_melee?100:150);
        if (h.crit && rank(dst,4243)) adjust(-1000);
        if (h.aoe && h.magic && rank(dst,4244)) adjust(-400);
        if (h.src_impaired && rank(dst,4231)) adjust(-300);
        if (h.src_champ) {
            if (h.attack) d-=100*rank(dst,4211);
            d-=(h.dst_melee?200:100)*rank(dst,4221);
        }
        if (h.src_monster) d-=100*rank(dst,4214);
    }
    return int(std::clamp<std::int64_t>(d,0,2147483647));
}
constexpr int on_hit(const LeaguePage& src,State& a,const LeaguePage& dst,State& b,const Hit& h) {
    if (h.src_monster && h.dst_champ && h.attack && rank(dst,4224)) {
        if (!a.bleed_at) a.bleed_at=h.now+1000;
        a.bleed_owner=h.target;
        a.bleed_until=h.now+2000;
    }
    if (!h.src_champ) return 0;
    if (h.crit && rank(src,4151)) a.frenzy.add(h.now,3000);
    if (h.dst_champ) {
        if (h.attack && rank(src,4131)) a.spell.add(h.now,5000);
        if (h.spell && rank(src,4141) && h.now>=a.blade_ready) {
            a.blade.add(h.now,5000);
            a.blade_ready=h.now+1000;
        }
    }
    const bool expose=h.spell && rank(src,4121);
    const bool bandit=h.attack && h.dst_champ && rank(src,4352);
    if (!expose && !bandit) return 0;
    Mark* m=nullptr;
    for (auto& entry:b.marks) {
        if (entry.source==h.source) {m=&entry;break;}
        if (h.now>=entry.exposed_until && h.now>=entry.bandit_until) m=&entry;
    }
    if (!m) return 0;
    m->source=h.source;
    if (expose) m->exposed_until=h.now+3000;
    if (!bandit || h.now<m->bandit_until) return 0;
    m->bandit_until=h.now+5000;
    return h.src_melee?8:3;
}
constexpr int bleed(State& monster,std::int64_t now,int hp) {
    if (!monster.bleed_at || now<monster.bleed_at) return 0;
    monster.bleed_at=monster.bleed_at+1000<=monster.bleed_until ? monster.bleed_at+1000 : 0;
    return hp/100;
}
struct Restore { int hp=0,mana=0; };
constexpr Restore restore(const LeaguePage& p,bool kill,bool takedown,int missing_hp,int missing_mana) {
    const int feast=kill && rank(p,4124);
    const int game=takedown && rank(p,4144);
    return {300*feast+game*missing_hp/20,100*feast+game*missing_mana/20};
}
constexpr Restore biscuit(const LeaguePage& p) { return rank(p,4334)?Restore{2000,1000}:Restore{}; }
constexpr int arcane_blade(const LeaguePage& p,int ap) {return rank(p,4154)?ap/20:0;}
constexpr int scavenger(const LeaguePage& p,bool nearby) {return nearby?rank(p,4341):0;}
constexpr int inspiration(const LeaguePage& p,bool nearby) {return nearby?10*rank(p,4344):0;}
}
