#include "game/loadout/inspiration.hpp"
#include "game/loadout/insight.hpp"
#include "game/loadout/rune_page.hpp"
#include "game/world.hpp"
#include "game/skills/summoners.hpp"
#include <algorithm>
#include <bit>
#include <format>

namespace em::inspiration {
namespace {
bool has(const Unit& u,int id) {
    return u.kind==UnitKind::Champion && rune_page::reforged(u.loadout.league.era) && rune_page::has(u.loadout.league,id);
}
bool predator(const Unit& u) {
    return u.loadout.league.era==2 && has(u,8124);
}
int predator_cd(const Unit& u) {
    return 150'000-50'000*(std::clamp(u.level,1,18)-1)/17;
}
bool lane_minion(const Unit& u) {
    return u.kind==UnitKind::Minion && !u.master && !u.ward && !u.still && u.team!=Team::Neutral && std::size_t(u.mtype)<4;
}
bool grant(World& w,Unit& u,RuneGift gift,int count=1,std::int64_t wait=0) {
    const auto it=std::ranges::find(item_store(),gift,&ItemDef::gift);
    if (it==item_store().end()) return false;
    const int item=int(it-item_store().begin());
    if (w.stack_charges(u,item,count)) return true;
    const int slot=w.bag_slot(u.items,*it);
    if (slot<0) return false;
    w.put_in_bag(u,slot,std::int16_t(item),std::uint8_t(count));
    u.item_cd_ms[slot]=wait;
    return u.items[slot]==item;
}
bool can_flash(World& w,Unit& u,int slot) {
    if (slot<0 || !u.skill[slot] || u.skill[slot]->summoner!=std::uint8_t(Summoner::Flash) || u.casting ||
        u.channel_end_ms || !allows(Mech::SummonerSpells) || u.st.has(StatusKind::Root)) return false;
    auto& cd=u.ab[slot].cd_end_ms;
    const auto keep=cd;
    cd=0;
    const bool ready=w.can_cast_now(u,Slot(slot));
    cd=keep;
    return ready;
}
void swap(World& w,Unit& u,int slot,int spell) {
    auto& s=u.inspiration_state;
    if (!has(u,8360) || !allows(Mech::SummonerSpells) || u.channel_end_ms || spell<1 || spell>int(Summoner::Smite) || !u.alive || !u.st.can_cast() || u.casting ||
        (slot!=int(Slot::F) && slot!=int(Slot::G)) || u.champ<0 || u.champ>=int(champions().size())) return;
    if (s.swapped_slot>=0) return w.refuse(u,"Use the borrowed spell first.");
    if (w.now_ms<s.next_swap) return w.refuse(u,std::format("Spellbook: {} s",(s.next_swap-w.now_ms+999)/1000));
    if (w.now_ms-std::max(u.last_hurt_ms,u.last_victim_ms)<5'000) return w.refuse(u,"Leave combat to swap spells.");
    const auto next=summoner_special(std::uint8_t(spell));
    const auto old=slot==int(Slot::F) ? u.f_pick : u.g_pick;
    if (!is_summoner_special(old) || u.skill[slot]!=&specials()[old] || !is_summoner_special(next) || next==u.f_pick || next==u.g_pick ||
        !special_allowed(next,champions()[u.champ]) || std::ranges::contains(s.history,spell))
        return w.refuse(u,"Choose a different summoner spell.");
    auto& ab=u.ab[slot];
    s.saved_cd=ab.cd_end_ms;
    s.saved_charge=ab.charge_next_ms;
    s.charges_used=ab.charges_used;
    s.original=old;
    s.swapped_slot=slot;
    s.swaps_seen|=1u<<spell;
    ++s.swaps;
    s.history={std::uint8_t(spell),s.history[0],s.history[1]};
    const bool modern=u.loadout.league.era==3;
    s.next_swap=w.now_ms+std::max(60, (modern ? 300 : 240) - std::popcount(s.swaps_seen)*(modern ? 25 : 20))*1000;
    ab={};
    ab.rank=1;
    u.skill[slot]=&specials()[next];
}
} // namespace

int credit(const LeaguePage& p,std::int64_t now) {
    if (p.era!=2 || now<120'000 || !rune_page::has(p,8321)) return 0;
    return 145+int(now*5/60'000);
}
bool boots_locked(const Unit& u) { return !u.inspiration_state.footwear && has(u,8304); }
void bought(World& w,Unit& u,const ItemDef& d) {
    if (u.loadout.league.era==3 && has(u,8321) && item_tier(d)==ItemTier::Legendary)
        u.gold+=int(std::int64_t(d.cost)*75/1000);
    if (u.gold<0 && credit(u.loadout.league,w.now_ms)) u.inspiration_state.loan=true;
}
void stats(const Unit& u,Stats& stats) {
    const auto& s=u.inspiration_state;
    if (s.vision_stacks) {
        const int adaptive=200*s.vision_stacks+(s.vision_stacks==10 ? 1'000 : 0);
        const auto power=std::int64_t(stats.ability_power)+stats.elemental_power.bonus;
        if (power>stats.attack.bonus || (power==stats.attack.bonus && champions()[u.champ].mage))
            stats.ability_power+=adaptive;
        else stats.attack.bonus+=adaptive*60/100;
    }
    if (s.footwear && u.items[kBootsSlot]>=0) stats.move_speed.bonus+=1'000;
    if (u.loadout.league.era==2) stats.mana+=s.eaten*5'000;
    if (u.loadout.league.era==3) stats.health.bonus+=s.eaten*3'000;
}
void finish_swap(Unit& u,int slot,std::int64_t now) {
    auto& s=u.inspiration_state;
    if (s.swapped_slot!=slot) return;
    auto& ab=u.ab[slot];
    // Missed Smite and Teleport refund the cast. Keep the borrowed spell.
    if (ab.cd_end_ms<=now && !ab.charges_used) return;
    u.skill[slot]=&specials()[s.original];
    ab={};
    ab.rank=1;
    ab.cd_end_ms=s.saved_cd;
    ab.charges_used=s.charges_used;
    ab.charge_next_ms=s.saved_charge;
    s.swapped_slot=-1;
}
void interrupted(Unit& u,std::int64_t now) {
    auto& s=u.inspiration_state;
    s.flash_end=0;
    if (!s.predator_channel) return;
    s.predator_channel=0;
    s.predator_ready=now+predator_cd(u)/2;
    u.item_cd_ms[kBootsSlot]=s.predator_ready;
}
void tick(World& w,Unit& u) {
    if (!rune_page::reforged(u.loadout.league.era) || u.kind!=UnitKind::Champion) return;
    auto& s=u.inspiration_state;
    const auto now=w.now_ms;
    const bool old=u.loadout.league.era==2;
    if (s.loan && !(w.shop_places(u)&kShopAtSells)) {
        if (u.gold<0) u.gold-=50;
        s.loan=false;
    }
    if (s.predator_channel) {
        if (u.items[kBootsSlot]<0 || !u.st.can_cast() || u.casting || u.channel_end_ms ||
            s.start_x!=u.x || s.start_y!=u.y || now-std::max(u.last_hurt_ms,u.last_victim_ms)<5'000)
            interrupted(u,now);
        else if (now>=s.predator_channel) {
            s.predator_channel=0;
            s.predator_until=now+15'000;
            s.predator_ready=now+predator_cd(u);
        }
    }
    if (old && u.items[kBootsSlot]>=0 && predator(u)) {
        u.item_cd_ms[kBootsSlot]=std::max(s.predator_ready,s.predator_channel);
        u.item_state[kBootsSlot]=s.predator_until>now;
    } else s.predator_until=0;
    if (s.flash_end) {
        if (s.start_x!=u.x || s.start_y!=u.y || !can_flash(w,u,s.flash_slot)) s.flash_end=0;
        else if (now>=s.flash_end) {
            s.flash_end=0;
            w.item_blink(u,s.flash_x,s.flash_y,400);
            s.flash_ready=now+20'000;
        }
    }
    if (!s.footwear && now+45'000LL*(u.kills+u.assists)>=720'000 && has(u,8304)) {
        if (u.items[kBootsSlot]<0) {
            for (std::size_t i=0;i<kItems.size();++i) {
                const auto& d=kItems[i];
                if (d.group==ItemGroup::Boots && (d.league_id==1001 || d.name=="Sky Boots") &&
                    item_available(d,w.cfg.features,w.cfg.ruleset)) {
                    w.put_in_bag(u,kBootsSlot,std::int16_t(i),0);
                    break;
                }
            }
        }
        s.footwear=true;
        w.recompute_stats(u);
    }
    if (s.biscuits<3 && now>=(s.biscuits+1)*120'000 && has(u,8345) && grant(w,u,RuneGift::Biscuit)) ++s.biscuits;
    if (old && !s.watch && has(u,8313)) s.watch=grant(w,u,RuneGift::Watch,1,600'000);
    if (old && !s.dematerializer && has(u,8316)) s.dematerializer=grant(w,u,RuneGift::Absorb,3,s.absorb_ready);
    if (!old && s.tonics<3 && u.level>=(s.tonics+1)*3 && has(u,8313)) {
        constexpr RuneGift gifts[]{RuneGift::Avarice,RuneGift::Force,RuneGift::Skill};
        if (grant(w,u,gifts[s.tonics])) ++s.tonics;
    }
    if (s.avarice_until && now>=s.avarice_until) {
        s.avarice_until=0;
        w.earn_gold(u,40);
    }
}
bool command(World& w,Unit& u,const Cmd& c) {
    auto& s=u.inspiration_state;
    if ((s.flash_end || s.predator_channel) && (c.kind==CmdKind::Stop || c.kind==CmdKind::CancelCast || c.kind==CmdKind::Cast ||
        c.kind==CmdKind::Attack || c.kind==CmdKind::Move || c.kind==CmdKind::Recall || c.kind==CmdKind::AttackMove || c.kind==CmdKind::UseItem)) interrupted(u,w.now_ms);
    if (c.kind!=CmdKind::Cast) return false;
    if (c.item>=swap_order) { swap(w,u,c.slot,c.item-swap_order); return true; }
    if ((c.slot!=int(Slot::F) && c.slot!=int(Slot::G)) || !has(u,8306) || u.no_cooldowns ||
        u.ab[c.slot].cd_end_ms<=w.now_ms || !u.skill[c.slot] || u.skill[c.slot]->summoner!=std::uint8_t(Summoner::Flash)) return false;
    if (w.now_ms<s.flash_ready || !can_flash(w,u,c.slot)) return true;
    u.order={};
    s.start_x=u.x;
    s.start_y=u.y;
    s.flash_x=std::clamp(c.x,0,kMapUnits-1);
    s.flash_y=std::clamp(c.y,0,kMapUnits-1);
    s.flash_slot=c.slot;
    s.flash_end=w.now_ms+2'000;
    return true;
}
void drink(World& w,Unit& u,int hp,int mana,int ms,bool biscuit) {
    const bool old=u.loadout.league.era==2;
    const int pct=!has(u,8352) ? 0 : old ? 50 : biscuit ? 0 : 40;
    const int instant=hp*pct/100, quick_mana=old ? mana*pct/100 : 0;
    if (instant) w.heal(u,instant,&u);
    u.pot_left+=int(w.lol_given_heal(&u,u,hp-instant));
    u.pot_until=w.now_ms+ms;
    if (mana) {
        u.res=std::min(u.res_max,u.res+quick_mana);
        u.pot_res_left+=mana-quick_mana;
        u.pot_res_until=w.now_ms+ms;
    }
    if (old && pct) {
        u.inspiration_state.drink_ready=w.now_ms+ms;
        u.st.add(StatusKind::Haste,w.now_ms+ms,5,u.id);
    }
}
bool use(World& w,Unit& u,int slot,std::uint32_t target) {
    if (slot==kBootsSlot) {
        auto& s=u.inspiration_state;
        if (!predator(u) || s.predator_channel || s.predator_ready>w.now_ms || u.channel_end_ms || u.casting) return true;
        if (w.now_ms-std::max(u.last_hurt_ms,u.last_victim_ms)<5'000) {
            w.refuse(u,"Leave combat to channel Predator.");
            return true;
        }
        u.order={};
        s.start_x=u.x;
        s.start_y=u.y;
        s.predator_channel=w.now_ms+1'500;
        u.item_cd_ms[slot]=s.predator_channel;
        ++u.item_impact[slot];
        return true;
    }
    const auto gift=kItems[u.items[slot]].gift;
    if (gift==RuneGift::None) return false;
    auto& s=u.inspiration_state;
    const bool old=u.loadout.league.era==2;
    if (!rune_page::reforged(u.loadout.league.era) || !u.item_charges[slot]) return true;
    switch (gift) {
    case RuneGift::Biscuit: {
        if (!has(u,8345) || s.drink_ready>w.now_ms) return true;
        const int cap=std::max(1,u.stats.health.total()), missing=std::max(0,cap-u.hp);
        const bool mana=u.stats.resource==ResourceKind::Mana;
        const int hp=old ? missing*(mana ? 10 : 12)/100 : int((2'000LL+cap/50)*(cap+missing)/cap);
        drink(w,u,hp,old && mana ? std::max(0,u.res_max-u.res)/10 : 0,5'000,true);
        ++s.eaten;
        break;
    }
    case RuneGift::Watch:
        if (!old || !has(u,8313) || w.now_ms<600'000 || !allows(Mech::Stasis)) return true;
        w.apply_cc(u.stats,u.id,u,StatusKind::Stasis,2'500,0);
        break;
    case RuneGift::Absorb: {
        Unit* t=w.find(target);
        if (!old || !has(u,8316) || s.absorb_ready>w.now_ms || !t || !lane_minion(*t) || !t->alive ||
            t->team==u.team || !w.targetable(*t) || !w.visible_to(u.team,*t) || w.edge_gap(u,*t)>550) return true;
        const auto type=std::size_t(t->mtype);
        w.on_kill(&u,*t);
        if (t->alive) return true;
        ++s.absorbed[type];
        s.absorb_ready=w.now_ms+10'000;
        u.item_cd_ms[slot]=s.absorb_ready;
        break;
    }
    case RuneGift::Avarice:
    case RuneGift::Force:
    case RuneGift::Skill:
        if (old || !has(u,8313)) return true;
        if (gift==RuneGift::Avarice) s.avarice_until=w.now_ms+60'000;
        if (gift==RuneGift::Force) {
            const bool mage=champions()[u.champ].mage;
            w.add_timed_stat(u,mage ? StatKey::AbilityPower : StatKey::Attack,mage ? 3'000 : 1'800,false,60'000,1,u.id);
        }
        if (gift==RuneGift::Skill) ++u.skill_points;
        break;
    default: return true;
    }
    if (--u.item_charges[slot]==0) w.put_in_bag(u,slot,-1,0);
    else if (gift==RuneGift::Biscuit) u.item_cd_ms[slot]=s.drink_ready;
    w.recompute_stats(u);
    return true;
}
int damage(World& w,Unit& from,Unit& to,int amount,bool attack) {
    amount=insight::hit(w,from,to,amount,attack);
    if (from.kind==UnitKind::Champion && to.kind==UnitKind::Champion && from.team!=to.team) {
        for (auto* u : {&from,&to}) {
            auto& s=u->inspiration_state;
            if (w.now_ms-s.combat_at>=5'000) s.flash_ready=std::max(s.flash_ready,w.now_ms+10'000);
            s.combat_at=w.now_ms;
            interrupted(*u,w.now_ms);
        }
    }
    auto& hunt=from.inspiration_state;
    if (hunt.predator_until>w.now_ms && from.team!=to.team && !to.is_structure() && !to.ward &&
        (attack || w.dmg_tag_.from==DmgFrom::Skill)) {
        hunt.predator_until=0;
        const auto& stats=from.stats;
        const auto ap=std::int64_t(stats.ability_power)+stats.elemental_power.bonus;
        const bool magic=ap==stats.attack.bonus ? champions()[from.champ].mage : ap>stats.attack.bonus;
        const auto raw=6'000+12'000*(std::clamp(from.level,1,18)-1)/17+stats.attack.bonus*4LL/10+ap/4;
        auto def=std::int64_t(magic ? to.stats.elemental_defence.total() : to.stats.defence.total());
        if (magic && def>0) def=std::max<std::int64_t>(0,def*std::clamp(10'000-stats.magic_pen_pct,0,10'000)/10'000-stats.magic_pen);
        if (!magic && def>0) def=w.smite_pierce(stats,def);
        amount+=int(mitigate(raw,def));
    }
    if (!lane_minion(to)) return amount;
    const auto& s=from.inspiration_state;
    const int count=s.absorbed[std::size_t(to.mtype)];
    if (count) amount=int(std::int64_t(amount)*(103+count*3)/100);
    if (attack && w.now_ms<s.avarice_until) amount+=500;
    return amount;
}
} // namespace em::inspiration
