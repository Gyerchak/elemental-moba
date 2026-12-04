#pragma once
// [U-309] Turret rules in one place. [U-742] Their numbers are rule values now (turret.*, game_rules.hpp): the turret part of the setup
// (match/setup_parts.hpp) picks a version's (Elemental-Moba, League by era …); the defaults are the game's own as before.
#include <algorithm>
#include <cstddef>
#include <cstdint>

#include "game/match/game_rules.hpp"

namespace em::turrets {

// [U-742] a turret shot on a minion takes this % of the minion's MAX health (by MinionType: melee, ranged, siege, super; 0 = the
// turret's plain attack)
[[nodiscard]] inline std::int32_t minion_hit_pct(std::size_t type) {
    static constexpr RuleKey kKeys[] = {RuleKey::TurretMinionMeleePct, RuleKey::TurretMinionRangedPct, RuleKey::TurretMinionSiegePct,
                                        RuleKey::TurretMinionSuperPct};
    return rule_value(kKeys[std::min<std::size_t>(type, 3)]) / 100;
}
// a minion's call for help: a champion that damages an allied champion near the minions becomes their target (the turrets: turret.help*)
inline constexpr std::int32_t kCallForHelpRange = 900;
inline constexpr std::int64_t kCallForHelpMs = 2'500;

}  // namespace em::turrets
