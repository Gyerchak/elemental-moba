#pragma once
#include "classic510.hpp"

namespace em {
enum class Role : std::uint8_t;
class World;
struct Unit;
namespace classic510 {
LeaguePage default_page(Role);
void refresh(World&,Unit&,Stats&,StatPcts&);
void resources(Unit&);
void regen_rates(const Unit&,std::int64_t& hp,std::int64_t& mana);
void spawn(World&,Unit&,bool initial);
void tick(World&,Unit&);
void slain(World&,Unit* killer,Unit& dead);
void assist(World&,Unit&);
int hit(World&,Unit* src,Unit& dst,int hundredths,bool physical,bool is_auto);
void consume(World&,Unit&);
int shortcut(int ms,int cdr);
int extend(int ms,int pct);
}
}
