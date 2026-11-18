#pragma once
// [fin-sections] [U-657] Dota-like scepter upgrades that change a skill (Mech::Scepter, the feature Scepter upgrades): while the champion
// carries a scepter item, its ultimate is REPLACED by another skill (add 0), or another skill is ADDED on a free key (add 1: Y, else T;
// none free: nothing is added). The skill is any skill by name (a champion's, a Q option, a special); it keeps the ultimate's rank. On
// top of the scepter's stat upgrade (World::resolved). A champion's own SkillDef scepter_skill / scepter_add (.champ keys, the champion
// maker) comes first; this table gives the built-in champions theirs, by the ultimate's name (Claude idea pairs: the ultimate grows into a
// bigger one of its element). Add a row = one more ultimate.
#include <array>
#include <string_view>
#include <utility>

#include "game/content.hpp"

namespace em::data {

struct ScepterSkill {
    std::string_view ultimate, skill;
    std::uint8_t add = 0;
};
inline constexpr std::array kScepterSkills = {  // (the ultimate of the 10 first champions; the skills of other champions)
    ScepterSkill{"Dragon's Breath", "Zero Radiance"},
    ScepterSkill{"Lightning Storm", "Thunderfall"},
    ScepterSkill{"Mountain's Fist", "Fortress Ring"},
    ScepterSkill{"Iron Prison", "Gantry Drop"},
    ScepterSkill{"Volcano", "Meltdown"},
    ScepterSkill{"Tsunami", "Flash Flood"},
    ScepterSkill{"Glacier Spike", "Ice Age"},
    ScepterSkill{"Hurricane", "Season of Storms"},
    ScepterSkill{"Monsoon", "Typhoon"},
    ScepterSkill{"Paralysis Flurry", "Fang of Stillness"},
};
// the skill a scepter brings to this ultimate (its own data first, then the table) and whether it is added (true) or replaces it
[[nodiscard]] constexpr std::pair<std::string_view, bool> scepter_of(const SkillDef& d) {
    if (!d.scepter_skill.empty()) return {d.scepter_skill, d.scepter_add != 0};
    for (const ScepterSkill& t : kScepterSkills)
        if (t.ultimate == d.name) return {t.skill, t.add != 0};
    return {};
}

}  // namespace em::data
