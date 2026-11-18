#pragma once
// [fin-sections] [U-657] Dota-like scepter upgrades that change a skill (Mech::Scepter, the feature Scepter upgrades): while the champion
// carries a scepter item, its ultimate is REPLACED by another skill (add 0), or another skill is ADDED on a free key (add 1: Y, else T;
// none free: nothing is added). The skill is any skill by name (a champion's, a Q option, a special); it keeps the ultimate's rank. On
// top of the scepter's stat upgrade (World::resolved). A champion's own SkillDef scepter_skill / scepter_add (.champ keys, the champion
// maker) comes first; this table gives the built-in champions theirs (Claude idea pairs: the ultimate grows into a bigger one of its
// element). Add a row = one more champion.
#include <array>
#include <string_view>

namespace em::data {

struct ScepterSkill {
    std::string_view champion, skill;
    std::uint8_t add = 0;
};
inline constexpr std::array kScepterSkills = {
    ScepterSkill{"Ember Monk", "Zero Radiance"},          // Dragon's Breath → the blue fire of the Azure Pyre
    ScepterSkill{"Storm Daughter", "Thunderfall"},        // Lightning Storm → Thunderfall
    ScepterSkill{"Stone Warden", "Fortress Ring"},        // Mountain's Fist → a ring of stone walls
    ScepterSkill{"Iron Sentinel", "Gantry Drop"},         // Iron Prison → Gantry Drop
    ScepterSkill{"Magma Herald", "Meltdown"},             // Volcano → Meltdown
    ScepterSkill{"Tide Healer", "Flash Flood"},           // Tsunami → Flash Flood
    ScepterSkill{"Frost Hunter", "Ice Age"},              // Glacier Spike → Ice Age
    ScepterSkill{"Wind Nomad", "Season of Storms"},       // Hurricane → Season of Storms
    ScepterSkill{"Mist Dancer", "Typhoon"},               // Monsoon → Typhoon
    ScepterSkill{"Chi Blocker", "Fang of Stillness"},     // Paralysis Flurry → Fang of Stillness
};

}  // namespace em::data
