#pragma once
// [U-210][U-277] Parse one `.champ` text (format: client/custom_champions.hpp). Returns "" when fine, else the reason.
// The parsed champion is NOT registered — call register_champion() for that.
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "game/content.hpp"

namespace em {

[[nodiscard]] std::vector<std::pair<std::string_view, std::string_view>> skill_template_list();  // [U-510] @name, what it is
std::string parse_champion_text(const std::string& text, ChampionDef& out);
// [U-680] [fin-aspects] skill lines ("w.radius = +60", one per line) on a champion as it is (an aspect); "" = fine, else the reason
std::string apply_skill_lines(const std::string& lines, ChampionDef& c);
// [U-602][U-607] a condition row / the scaling as the .champ writes them (w.if1 = …, w.scale = …); "" = none
[[nodiscard]] std::string cond_row_text(const SkillDef::Cond& c);
[[nodiscard]] std::string scale_text(const SkillDef& d);
// [avl-b5] [U-719] the champion of a condition `ally <name>` that is not built in (value −1 − i: found by this name in the match); "" = none
[[nodiscard]] std::string_view late_ally_name(std::int32_t value);

}  // namespace em
