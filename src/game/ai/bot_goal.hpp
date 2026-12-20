#pragma once
#include <cstdint>

namespace em {

// [U-752] Internal plan codes shared by the decision and objective systems.
// A pickup must be reached on foot, unlike the rally point for an epic monster.
enum BotGoal : std::uint8_t { kGoalLane, kGoalDefend, kGoalJoin, kGoalEpic, kGoalPush, kGoalJungle, kGoalMode, kGoalPickup };

}  // namespace em
