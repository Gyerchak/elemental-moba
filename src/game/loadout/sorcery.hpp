#pragma once
#include <cstdint>

namespace em {
class World;
struct Unit;
struct Stats;
struct SkillDef;
namespace sorcery {
void refresh(const World&, const Unit&, Stats&);
void tick(World&, Unit&);
void cast(World&, Unit&, const SkillDef&);
int support(World&, Unit&, Unit&, const SkillDef&, int amount);
int hit(World&, Unit*, Unit&, int amount, bool physical, bool attack);
void takedown(World&, Unit&);
std::int64_t speed(const World&, const Unit&, std::int64_t);
}
}
