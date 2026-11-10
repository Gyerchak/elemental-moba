#pragma once
// [U-168][U-187] Every number of a skill / champion as readable lines — used by the HUD tooltips
// and the champion wiki screen, so both always show the same.
#include <string>
#include <vector>

#include "game/content.hpp"
#include "game/loadout/loadout.hpp"

namespace em {

std::vector<std::string> skill_lines(const SkillDef& s);      // all fields that are not default, + the damage formula
std::string cond_line(const SkillDef::Cond& c);               // [U-602] one "if … then …" row in words ("" = none)
std::string scale_line(const SkillDef& s);                    // [U-607] its scaling in words ("" = none)
std::vector<std::string> champion_lines(const ChampionDef& c); // base stats, growth per level, autoattack, body
// [U-483][U-586] one stat bonus as text ("+12 Attack", "+5% of Health"); mult = how many pieces / ranks
std::string fmt_mod(const StatMod& m, int mult = 1);
// [U-586] what a whole loadout gives, summed per stat (setup editor, loading screen, the match)
std::vector<std::string> loadout_stat_lines(const Loadout& lo);

}  // namespace em
