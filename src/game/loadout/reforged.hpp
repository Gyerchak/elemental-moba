#pragma once
namespace em {
class World;
struct Unit;
struct Stats;
namespace reforged {
void refresh(const World&, const Unit&, Stats&);
void tick(World&, Unit&);
void excess(World&, Unit&, int amount);
int hit(World&, Unit*, Unit&, int amount, bool attack);
void takedown(World&, Unit&, const Unit&, bool kill);
int ability_ms(const Unit&, bool special, bool ultimate, int ms);
int item_ms(const Unit&, int ms);
}
}
