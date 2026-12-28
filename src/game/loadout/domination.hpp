#pragma once
#include <cstdint>

namespace em {
class World;
struct Unit;
namespace domination {
void mobility(World&, Unit&);
void tick(World&, Unit&);
void windup(World&, Unit&, const Unit&);
void fired(World&, Unit&, const Unit&);
void reset(World&, Unit&);
int speed(const World&, const Unit&);
int hit(World&, Unit*, Unit&, int amount, bool attack);
void takedown(World&, Unit&);
}
}
