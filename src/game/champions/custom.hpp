#pragma once
// [U-210][U-277] Parse one `.champ` text (format: client/custom_champions.hpp). Returns "" when fine, else the reason.
// The parsed champion is NOT registered — call register_champion() for that.
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "game/content.hpp"

namespace em {

[[nodiscard]] std::vector<std::pair<std::string_view, std::string_view>> skill_template_list();  // [U-510] @name, what it is
// [U-775] Test a shared Q against a draft before adding it to the pool.
[[nodiscard]] bool draft_accepts_q(const ChampionDef& draft, int q);
// A received roster can refer to an earlier file in the same message before registration.
std::string parse_champion_text(const std::string& text, ChampionDef& out, std::span<const ChampionDef> earlier = {});
// [U-680] [fin-aspects] skill lines ("w.radius = +60", one per line) on a champion as it is (an aspect); "" = fine, else the reason
std::string apply_skill_lines(const std::string& lines, ChampionDef& c);
// [U-602][U-607] a condition row / the scaling as the .champ writes them (w.if1 = …, w.scale = …); "" = none
[[nodiscard]] std::string cond_row_text(const SkillDef::Cond& c);
[[nodiscard]] std::string scale_text(const SkillDef& d);
// [U-734] own champion files: custom_champions/ (by hand, the practice tool) and custom_makers/champions/ (the champion maker) are one
// list; a file name in both folders: custom_champions/ counts (docs/champion-file.md 0b)
inline constexpr std::string_view kChampionDirs[] = {"custom_champions", "custom_makers/champions"};
[[nodiscard]] std::string champion_file_path(std::string_view file);  // where that own champion file is ("": in neither folder)
// [U-734] saved skills (custom_makers/skills/*.skill, resourcepacks/<pack>/skills_data/*.skill): a champion line naming one (w = Spark
// Bolt, when no skill of the game has that name) becomes that skill's own lines; parse_champion_text does it first
[[nodiscard]] std::string expand_saved_skills(const std::string& text);
void reload_saved_skills();  // read the skill files again (the champion maker saved one)
// [avl-b5] [U-719] the champion of a condition `ally <name>` that is not built in (value −1 − i: found by this name in the match); "" = none
[[nodiscard]] std::string_view late_ally_name(std::int32_t value);
// [U-739] a status by its .champ name (Stun, Slow, ChiBlock …; −1 = none), and a stacking table's effect by its name: a status, then
// stat / area / aura (kStackKindExtra)
[[nodiscard]] int status_by_name(std::string_view name);
[[nodiscard]] int stack_kind_by_name(std::string_view name);
[[nodiscard]] std::string_view stack_kind_name(int kind);
// [U-769] a champion as the lines of its file (champ_text.cpp): every setting, also the usual ones, key and value as the parser reads them
struct ChampLine { std::string key, value; };
[[nodiscard]] std::vector<ChampLine> skill_fields(const SkillDef& d);        // the keys without the slot ("cd_ms")
[[nodiscard]] std::vector<ChampLine> champion_fields(const ChampionDef& c);  // without its skills
[[nodiscard]] std::vector<std::pair<std::string, const SkillDef*>> champion_skill_slots(const ChampionDef& c);  // "w", "form.q", "combo1", "part2" …
[[nodiscard]] std::string skill_line_key(std::string_view slot, std::string_view field);  // "w.cd_ms"; a rank rule: "w_ultimate"
[[nodiscard]] std::vector<ChampLine> champ_file_lines(const ChampionDef& c);   // both, skills with their slot

}  // namespace em
