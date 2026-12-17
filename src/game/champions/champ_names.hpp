#pragma once
// [U-769] The words of a .champ file for every enum value (index = the value): the parser (custom.cpp) and the writer (champ_text.cpp)
// share them, so a file that is written always reads back as the same champion.
#include <string_view>

#include "game/content.hpp"

namespace em::champ_names {

// [U-415] full own champions: any skill field by name. Enum values by their names (the order of the enums).
inline constexpr const auto& kKinds = kSkillKindNames;  // ([U-640] shared with the combined abilities' text)
inline constexpr std::string_view kGeos[] = {"Auto", "Circle", "Ring", "Line", "Rect", "Cone", "Arc", "Square", "Triangle", "Ellipse", "Diamond", "Hexagon", "Star", "Custom"};  // [U-462][U-510]
inline constexpr std::string_view kZones[] = {"Auto", "Centre", "Edge", "Tip", "Band"};               // [U-461][U-510]
inline constexpr std::string_view kSubs[] = {"Water", "Ice", "Wood", "Blood", "Mud", "Steam", "Air", "Earth", "Lava", "Metal", "EarthArmor",
                                      "MetalArmor", "Fire", "BlueFire", "Lightning", "Combustion", "Physical"};
inline constexpr std::string_view kStatuses[] = {"Stun", "Root", "Slow", "Silence", "Mute", "Airborne", "Frozen", "Blind", "Burn", "Shield",
                                          "Haste", "Flying", "Bloodbound", "Channel", "Swimming", "WaterRide", "Redirect", "Wet", "Grievous", "Fear", "Disarm", "Subdue", "Hex", "Break", "DebuffImmune", "Polymorph", "Invisible", "Sleep", "Drowsy", "Charm", "Taunt", "Terrify",
                                          "RegenCut", "ShieldBreak", "Mark", "SpellShield", "DamageReduction", "Invulnerable", "Undying", "Frenzy", "Unsensed", "Revealed", "Guard", "Reflect", "Nearsight", "Stasis",
                                          "Cooling", "Freezing", "FreezingDamage", "PlantRoot", "IceRoot", "EarthRoot", "MetalRoot", "Bleed", "Ethereal", "Leash", "None"};  // ([fin-bending] [U-59][U-614]; [sec-dota] Ethereal, Leash)
static_assert(std::size(kStatuses) == std::size_t(StatusKind::Count) + 1);  // every status by name, then "None"
inline constexpr std::string_view kPassives[] = {"None", "InnerFlame", "Static", "Rooted", "MetalSkin", "Molten", "Tide", "Frostbite", "LightFeet", "MistForm",
                                          "ChiFlow", "SeismicSense", "HeatSense", "FireInHand", "Lantern", "WindSense", "ElementalCycle", "KeenHearing"};
inline constexpr std::string_view kElements[] = {"Water", "Earth", "Fire", "Air", "None"};
inline constexpr std::string_view kResources[] = {"Water", "Fuel", "None", "Ammo", "Energy", "Rage", "Mana"};
inline constexpr std::string_view kRoles[] = {"Mage", "Marksman", "Fighter", "Tank", "Assassin", "Support"};
inline constexpr std::string_view kShapes[] = {"Single", "Splash", "Line", "Chain"};
inline constexpr std::string_view kUnitCats[] = {"Champion", "Minion", "SiegeMinion", "SuperMinion", "Monster", "EpicMonster", "Turret", "Inhibitor", "Shrine"};  // UnitCategory
inline constexpr std::string_view kKeyLetters = "PQWERTYFG";  // Slot numbers (P 0, Q 1 … G 8)
inline constexpr std::string_view kBodies[] = {"Humanoid", "Slim", "Broad", "Beast"};                      // [U-510] the base hitboxes of body = …
inline constexpr const BodyDef* kBodyDefs[] = {&kHumanoidBody, &kSlimBody, &kBroadBody, &kBeastBody};  // … in the same order
inline constexpr std::string_view kAttrs[] = {"None", "Strength", "Agility", "Intelligence", "Universal"};  // [U-476] attr
inline constexpr std::string_view kDmgTypes[] = {"Normal", "True", "Absolute"};                             // [U-492]
inline constexpr std::string_view kCollLayers[] = {"Cliffs", "Trees", "Walls"};                             // [U-618] kCollTerrain, kCollTree, kCollWall

}  // namespace em::champ_names
