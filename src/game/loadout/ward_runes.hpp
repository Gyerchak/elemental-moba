#pragma once
namespace em {
class World;
struct Unit;
namespace ward_runes {
void placed(World&, const Unit& owner, Unit& ward);
void killed(World&, Unit& killer, const Unit& ward);
void expired(World&, Unit& owner, const Unit& ward);
void observe(World&, Unit&);
void takedown(World&, Unit&);
}
}
