#pragma once
#include <cstdint>

namespace em {
class World;
struct Unit;
struct Stats;
struct Cmd;
struct ItemDef;
struct LeaguePage;
namespace inspiration {
inline constexpr int swap_order=0x4000;
int memento_haste(const Unit&);
int credit(const LeaguePage&,std::int64_t now);
bool boots_locked(const Unit&);
void bought(World&,Unit&,const ItemDef&);
void finish_swap(Unit&,int slot,std::int64_t now);
void interrupted(Unit&,std::int64_t now);
void tick(World&,Unit&);
void stats(const Unit&,Stats&);
bool command(World&,Unit&,const Cmd&);
void drink(World&,Unit&,int hp,int mana,int ms,bool biscuit=false);
bool use(World&,Unit&,int slot,std::uint32_t target);
int damage(World&,Unit&,Unit&,int amount,bool attack);
}
}
