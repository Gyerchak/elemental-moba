#pragma once
// [sec-vision] [U-693] the League section's OLD vision items, each sold only in its ward era (ItemDef eras; the rule value ward_era picks
// the era: core/ward_rules.hpp WardEra). Our own names; the League item each one follows is in its comment, its numbers from the League
// wiki pages (research/lol-vision-stealth.md L1, L2). The wards they place: core/ward_rules.hpp; what they do: mechanics/stealth.cpp,
// mechanics/lol_vision.cpp. The pictures reuse the icons of the ward items of the other sets (ItemDef icon).
// The current League items (Spirit Beacon, Ember Watch Totem, Skyglass Eye, Spirit Sweeper) are in core/items_lol.hpp.
#include <array>

#include "core/ward_rules.hpp"

namespace em {

namespace vision_items {
inline constexpr std::uint8_t kNow = era_bit(WardEra::Current), kS6 = era_bit(WardEra::S6), kS5 = era_bit(WardEra::S5), kS4 = era_bit(WardEra::S4),
                              kS1 = era_bit(WardEra::S1);
[[nodiscard]] constexpr std::uint8_t ward(WardId w) { return std::uint8_t(int(w) + 1); }
}  // namespace vision_items

inline constexpr std::array kItemsVision = {
    // ---- V6.22 … V8.x: Control Ward (3 carried, 40 XP + 30 g, disables traps until V7.4); Warding Totem 2 charges; Sweeping Lens; Oracle Alteration
    ItemDef{.name = "Spirit Beacon (V6.22)", .cost = 75, .active = ItemActive::Ward, .active_cd_ms = 500, .consumed = true, .mech = kItemMechWards, .section = kItemSecLeague,
            .info = "Use: a seen beacon (stays): sees 900, shows camouflaged units, hidden wards and traps there and disables them. 1 on the map, 3 carried.",
            .icon = "Truth Lantern", .charges = 1, .ward = vision_items::ward(WardId::BeaconV622), .eras = vision_items::kS6, .carry_max = 3},
    // Warding Totem V5.22 … V9.x: 2 charges, 60-120 s wards, recharge 180-120 s
    ItemDef{.name = "Watch Totem (2 charges)", .cost = 0, .active = ItemActive::Ward, .active_cd_ms = 1'000, .limit = BuyLimit::One, .group = ItemGroup::Special,
            .mech = kItemMechWards, .section = kItemSecLeague, .info = "Trinket: a hidden watch totem (60-120 s, sees 1100). 2 charges, one back every 180-120 s.",
            .icon = "Warding Totem", .charges = 2, .ward = vision_items::ward(WardId::WatchTotem2), .eras = vision_items::kS6 | vision_items::kS5,
            .start_with = vision_items::kS6 | vision_items::kS5, .recharge_ms = 180'000, .recharge_lv18_ms = 120'000},
    // Sweeping Lens V5.22 … V8.7: a sweep at a point (range 500-2000 by level: here 1 250), radius 450-575, 6 s; wards disabled; recharge 90-60 s
    ItemDef{.name = "Sweeping Glass", .cost = 0, .active = ItemActive::Sweep, .active_cd_ms = 1'000, .limit = BuyLimit::One, .group = ItemGroup::Special, .mech = kItemMechWards,
            .section = kItemSecLeague, .info = "Trinket: sweeps a circle up to 1250 away for 6 s: hidden wards (disabled) and traps there are shown. Back every 90-60 s.",
            .icon = "Seer's Lens", .charges = 1, .prange = 1'250, .eras = vision_items::kS6 | vision_items::kS5, .recharge_ms = 90'000, .recharge_lv18_ms = 60'000,
            .sweep_ms = 6'000, .sweep_r = 450, .sweep_r18 = 575, .sweep_sees = kSeeWards | kSeeTraps, .sweep_point = true, .sweep_disables = true},
    // Oracle Alteration (V5.22, level 9): a drone 10 s, radius 660-750, recharge 76-60 s
    ItemDef{.name = "Spirit Sweeper (V5.22)", .cost = 0, .active = ItemActive::Sweep, .active_cd_ms = 1'000, .limit = BuyLimit::One, .group = ItemGroup::Special,
            .mech = kItemMechWards, .section = kItemSecLeague, .info = "Trinket from level 9: a seeker wisp follows you 10 s (660-750): hidden wards (disabled) and traps are shown.",
            .icon = "Seer's Lens", .charges = 1, .eras = vision_items::kS6 | vision_items::kS5, .recharge_ms = 76'000, .recharge_lv18_ms = 60'000, .level_req = 9,
            .sweep_ms = 10'000, .sweep_r = 660, .sweep_r18 = 750, .sweep_sees = kSeeWards | kSeeTraps, .sweep_disables = true},
    // Sightstone V5.22 … V8.1: 800 g, 150 health, Warding 3 charges (150 s wards), refills in the shop
    ItemDef{.name = "Watcher's Stone", .cost = 800, .health = 15'000, .active = ItemActive::Ward, .active_cd_ms = 500, .limit = BuyLimit::One, .from = {"Ruby Heart"},
            .mech = kItemMechWards, .section = kItemSecLeague, .info = "Use: a hidden ward for 150 s (sees 1100). 3 charges, refilled in the shop.",
            .icon = "Wardstone Pendant", .charges = 3, .ward = vision_items::ward(WardId::StoneWarding), .eras = vision_items::kS6 | vision_items::kS5, .refill = true},
    // Ruby Sightstone: +500 health, 4 charges (1600 g)
    ItemDef{.name = "Ember Watcher's Stone", .cost = 1'600, .health = 50'000, .active = ItemActive::Ward, .active_cd_ms = 500, .limit = BuyLimit::One,
            .from = {"Watcher's Stone", "Ruby Heart"}, .mech = kItemMechWards, .section = kItemSecLeague,
            .info = "Use: a hidden ward for 150 s (sees 1100). 4 charges, refilled in the shop.", .icon = "Wardstone Pendant", .charges = 4,
            .ward = vision_items::ward(WardId::StoneWarding), .eras = vision_items::kS6 | vision_items::kS5, .refill = true},
    // ---- V5.22 … V6.21: the Vision Ward seen (75 g, 1 on the map); V3.14 … V5.21 the same at 100 g
    ItemDef{.name = "Beacon", .cost = 75, .active = ItemActive::Ward, .active_cd_ms = 500, .consumed = true, .mech = kItemMechWards, .section = kItemSecLeague,
            .info = "Use: a seen beacon (stays): sees 1100 and shows hidden units, wards and traps within 1000. 1 on the map.",
            .icon = "Truth Lantern", .charges = 1, .ward = vision_items::ward(WardId::Beacon), .eras = vision_items::kS5, .carry_max = 2},
    ItemDef{.name = "Beacon (V3.14)", .cost = 100, .active = ItemActive::Ward, .active_cd_ms = 500, .consumed = true, .mech = kItemMechWards, .section = kItemSecLeague,
            .info = "Use: a seen beacon (stays): sees 1100 and shows hidden units, wards and traps within 1000. 1 on the map.",
            .icon = "Truth Lantern", .charges = 1, .ward = vision_items::ward(WardId::Beacon), .eras = vision_items::kS4, .carry_max = 2},
    // ---- V3.14 … V5.21: Warding Totem 1 charge (120 s), the level-9 Greater Totems (250 g), Sweeping Lens, Scrying Orb / Farsight Orb
    ItemDef{.name = "Watch Totem", .cost = 0, .active = ItemActive::Ward, .active_cd_ms = 1'000, .limit = BuyLimit::One, .group = ItemGroup::Special, .mech = kItemMechWards,
            .section = kItemSecLeague, .info = "Trinket: a hidden watch totem (60-120 s, sees 1100). Back every 120 s.",
            .icon = "Warding Totem", .charges = 1, .ward = vision_items::ward(WardId::WatchTotem), .eras = vision_items::kS4, .start_with = vision_items::kS4,
            .recharge_ms = 120'000},
    ItemDef{.name = "Greater Watch Totem", .cost = 250, .active = ItemActive::Ward, .active_cd_ms = 1'000, .limit = BuyLimit::One, .group = ItemGroup::Special,
            .mech = kItemMechWards, .section = kItemSecLeague, .info = "Trinket from level 9: a hidden watch totem for 180 s. 2 charges, one back every 60 s.",
            .icon = "Warding Totem", .charges = 2, .ward = vision_items::ward(WardId::GreaterWatchTotem), .eras = vision_items::kS4, .recharge_ms = 60'000, .level_req = 9},
    ItemDef{.name = "Greater Beacon Totem", .cost = 250, .active = ItemActive::Ward, .active_cd_ms = 1'000, .limit = BuyLimit::One, .group = ItemGroup::Special,
            .mech = kItemMechWards, .section = kItemSecLeague, .info = "Trinket from level 9: a seen beacon that stays (sees 1100, true sight 1000). Back every 120 s.",
            .icon = "Truth Lantern", .charges = 1, .ward = vision_items::ward(WardId::Beacon), .eras = vision_items::kS4, .recharge_ms = 120'000, .level_req = 9},
    ItemDef{.name = "Sweeping Glass (V3.14)", .cost = 0, .active = ItemActive::Sweep, .active_cd_ms = 1'000, .limit = BuyLimit::One, .group = ItemGroup::Special,
            .mech = kItemMechWards, .section = kItemSecLeague, .info = "Trinket: sweeps a circle up to 1250 away for 6 s: hidden wards (disabled) and traps there are shown. Back every 120 s.",
            .icon = "Seer's Lens", .charges = 1, .prange = 1'250, .eras = vision_items::kS4, .recharge_ms = 120'000, .sweep_ms = 6'000, .sweep_r = 450,
            .sweep_sees = kSeeWards | kSeeTraps, .sweep_point = true, .sweep_disables = true},
    ItemDef{.name = "Greater Spirit Sweeper", .cost = 250, .active = ItemActive::Sweep, .active_cd_ms = 1'000, .limit = BuyLimit::One, .group = ItemGroup::Special,
            .mech = kItemMechWards, .section = kItemSecLeague, .info = "Trinket from level 9: a seeker wisp follows you 6 s (600): hidden wards (disabled) and traps are shown. Back every 75 s.",
            .icon = "Seer's Lens", .charges = 1, .eras = vision_items::kS4, .recharge_ms = 75'000, .level_req = 9, .sweep_ms = 6'000, .sweep_r = 600,
            .sweep_sees = kSeeWards | kSeeTraps, .sweep_disables = true},
    ItemDef{.name = "Scrying Glass", .cost = 0, .active = ItemActive::Ward, .active_cd_ms = 1'000, .limit = BuyLimit::One, .group = ItemGroup::Special, .mech = kItemMechWards,
            .section = kItemSecLeague, .info = "Trinket: a 2 s look at a spot up to 2500 away. Back every 120 s.",
            .icon = "Farseer Lens", .charges = 1, .prange = 2'500, .ward = vision_items::ward(WardId::ScryingSpot), .eras = vision_items::kS4, .recharge_ms = 120'000},
    ItemDef{.name = "Far-Eye Orb", .cost = 250, .active = ItemActive::Ward, .active_cd_ms = 1'000, .limit = BuyLimit::One, .group = ItemGroup::Special, .mech = kItemMechWards,
            .section = kItemSecLeague, .info = "Trinket from level 9: a seen orb up to 4000 away for 60 s (1 hit). Back every 90 s.",
            .icon = "Farseer Lens", .charges = 1, .prange = 4'000, .ward = vision_items::ward(WardId::FarOrb), .eras = vision_items::kS4, .recharge_ms = 90'000, .level_req = 9},
    // Hextech Sweeper / Arcane Sweeper (Twisted Treeline): a 5 s mist up to 800 away, radius 375, 90 s
    ItemDef{.name = "Mist Sweeper", .cost = 0, .active = ItemActive::Sweep, .active_cd_ms = 1'000, .limit = BuyLimit::One, .group = ItemGroup::Special, .mech = kItemMechWards,
            .section = kItemSecLeague, .info = "Trinket: a mist up to 800 away for 5 s: every hidden thing in it (375) is shown. Back every 90 s.",
            .icon = "Revealing Dust", .charges = 1, .prange = 800, .eras = vision_items::kS6 | vision_items::kS5 | vision_items::kS4, .recharge_ms = 90'000, .sweep_ms = 5'000,
            .sweep_r = 375, .sweep_point = true},
    // ---- V1.0 … V5.21: the Sight Ward item (75 g, 3 min, 3 on the map)
    ItemDef{.name = "Old Watch Stone", .cost = 75, .active = ItemActive::Ward, .active_cd_ms = 500, .consumed = true, .mech = kItemMechWards, .section = kItemSecLeague,
            .info = "Use: a hidden ward for 3 min (sees 1100, 3 on the map).", .icon = "Watcher Stone", .charges = 1, .ward = vision_items::ward(WardId::OldWatchStone),
            .eras = vision_items::kS4 | vision_items::kS1, .carry_max = 5},
    // Sightstone before V5.22: Ghost Ward, 4 charges (Ruby: 5), refilled in the shop
    ItemDef{.name = "Ghost Watcher's Stone", .cost = 800, .health = 15'000, .active = ItemActive::Ward, .active_cd_ms = 500, .limit = BuyLimit::One, .from = {"Ruby Heart"},
            .mech = kItemMechWards, .section = kItemSecLeague, .info = "Use: a hidden ghost ward for 3 min (sees 1100). 4 charges, refilled in the shop.",
            .icon = "Wardstone Pendant", .charges = 4, .ward = vision_items::ward(WardId::GhostStone), .eras = vision_items::kS4 | vision_items::kS1, .refill = true},
    ItemDef{.name = "Ember Ghost Watcher's Stone", .cost = 1'600, .health = 50'000, .active = ItemActive::Ward, .active_cd_ms = 500, .limit = BuyLimit::One,
            .from = {"Ghost Watcher's Stone", "Ruby Heart"}, .mech = kItemMechWards, .section = kItemSecLeague,
            .info = "Use: a hidden ghost ward for 3 min (sees 1100). 5 charges, refilled in the shop.", .icon = "Wardstone Pendant", .charges = 5,
            .ward = vision_items::ward(WardId::GhostStone), .eras = vision_items::kS4 | vision_items::kS1, .refill = true},
    // Wriggle's Lantern (1650 g; V1.0.0.96 … V4.20): attack, attack speed, life steal; a hidden ward every 180 s
    ItemDef{.name = "Hollow Lantern", .cost = 1'650, .attack = 2'500, .attack_speed = 2'000, .active = ItemActive::Ward, .active_cd_ms = 180'000, .limit = BuyLimit::One,
            .from = {"Long Spear"}, .lifesteal = 1'200, .mech = kItemMechWards, .section = kItemSecLeague, .info = "Use: a hidden ward for 3 min (sees 1100). Cooldown 180 s.",
            .icon = "Wisp Lantern", .ward = vision_items::ward(WardId::HollowLantern), .eras = vision_items::kS4 | vision_items::kS1},
    // ---- before V3.14: the hidden Vision Ward, Oracle's Elixir / Extract, Explorer's Ward (the Explorer mastery: one at the start)
    ItemDef{.name = "Old Beacon", .cost = 125, .active = ItemActive::Ward, .active_cd_ms = 500, .consumed = true, .mech = kItemMechWards, .section = kItemSecLeague,
            .info = "Use: a beacon hidden 2 s after placing: sees 1100 and shows hidden units, wards and traps within 1000 for 3 min.",
            .icon = "Truth Lantern", .charges = 1, .ward = vision_items::ward(WardId::OldBeacon), .eras = vision_items::kS1, .carry_max = 5},
    ItemDef{.name = "Elixir of Sight", .cost = 400, .active = ItemActive::Sweep, .active_cd_ms = 1'000, .consumed = true, .mech = kItemMechWards, .section = kItemSecLeague,
            .info = "Use: for 4 min you see hidden units, wards and traps within 600 (death does not end it).", .icon = "Elixir of Insight",
            .eras = vision_items::kS1, .sweep_ms = 240'000, .sweep_r = 600},
    ItemDef{.name = "Extract of Sight", .cost = 250, .active = ItemActive::Sweep, .active_cd_ms = 1'000, .consumed = true, .mech = kItemMechWards, .section = kItemSecLeague,
            .info = "Use: for 5 min you see hidden units, wards and traps within 600.", .icon = "Elixir of Insight", .eras = vision_items::kS1, .sweep_ms = 300'000, .sweep_r = 600},
    ItemDef{.name = "Pathfinder Totem", .cost = 0, .active = ItemActive::Ward, .active_cd_ms = 500, .consumed = true, .mech = kItemMechWards, .section = kItemSecLeague,
            .info = "Use: a hidden ward for 60 s (sees 1100). Given once at the start.", .icon = "Watcher Stone", .charges = 1,
            .ward = vision_items::ward(WardId::Pathfinder), .eras = vision_items::kS1, .start_with = vision_items::kS1},
};

}  // namespace em
