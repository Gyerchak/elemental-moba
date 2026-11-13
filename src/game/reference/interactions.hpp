#pragma once
// [U-397] every interaction of the systems as text lines ("## " = a heading), generated from the game's own tables
#include <string>
#include <vector>

#include "game/content.hpp"

namespace em {
[[nodiscard]] std::vector<std::string> interaction_lines();

// [U-640][U-641] the combined-ability rules a skill takes part in (tooltips, the wiki, the champion maker): its champion's own
// rules first (combo = index in c->combos), then the built-in table (combo = −1). `with` = the other parts.
struct MixMatch {
    const MixRule* rule = nullptr;
    int combo = -1;
    std::vector<MixPart> with;
};
[[nodiscard]] std::vector<MixMatch> mix_partners(const SkillDef& d, const ChampionDef* c, int slot);
[[nodiscard]] bool part_fits_skill(const MixPart& p, const SkillDef& d, int slot);  // slot: its key on the rule's champion (−1 none)
[[nodiscard]] std::string mix_part_english(const MixPart& p);                         // "Fire", "Lightning", "any Bolt", "key W", "Gale Push"
}  // namespace em
