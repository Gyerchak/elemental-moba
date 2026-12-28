#pragma once
#include "core/status.hpp"

namespace em {
class World;
struct Unit;
struct SkillDef;
namespace resolve_path {
void refresh(const World&, const Unit&, Stats&, StatPcts&);
void tick(World&, Unit&);
void cast(World&, Unit&, const SkillDef&, std::uint32_t target);
void landed(World&, Unit* from, Unit&, StatusKind);
int hit(World&, Unit* from, Unit&, int amount, bool attack);
void soaked(World&, Unit&, int damage);
void death(World&, Unit&);
int revitalize(const Unit* from, const Unit& to);
}
}
