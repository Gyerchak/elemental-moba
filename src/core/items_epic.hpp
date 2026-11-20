#pragma once
// [U-689] [sec-epic] items of the League-like objectives (rule 17: its own header; item_store() appends kItemsEpic after kItemsFin).
// The Spirit Eye (League: the Eye of the Herald): the Spirit Herald drops it, a champion of her killers takes it into the special
// slot (what was there waits); its active calls the Spirit Charger (mechanics/lol_objectives.cpp obj_use_eye). Never sold.
#include <array>

namespace em {

inline constexpr std::array kItemsEpic = {
    ItemDef{.name = "Spirit Eye", .active = ItemActive::SpiritEye, .active_cd_ms = 3'000, .evolution = true,
            .info = "Use: call the Spirit Charger here (a short channel); she charges the enemy turrets. Held too long, she comes by herself"},
};

}  // namespace em
