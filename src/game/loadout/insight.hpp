#pragma once
#include "core/status.hpp"

namespace em {
class World;
struct Unit;
namespace insight {
void item_stats(const Unit&, const Stats& base, const StatPcts&, Stats&);
void cast(Unit&, std::int64_t now);
void landed(World&, Unit* from, Unit& target, StatusKind);
int hit(World&, Unit& from, Unit& target, int amount, bool attack);
int approach(const World&, const Unit&, int tx, int ty, int speed);
void tick(World&, Unit&);
}
}
