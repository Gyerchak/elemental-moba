#pragma once
// [U-754] Standard skill definitions, in the order shown by the champion maker.
#include <vector>

namespace em {

struct SkillDef;
[[nodiscard]] const std::vector<SkillDef>& skill_templates();

}  // namespace em
