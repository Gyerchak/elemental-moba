#pragma once
// [fin-sections] items of the sections worker (rule 17: its own header; item_store() appends kItemsFin after kItemsSmite):
//   [U-317] items with the new stats: adaptive resource / damage / speed / penetration / lethality, ultimate and basic ability haste,
//           physical penetration and lethality (core: sold in every rule set)
//   [U-321] more starting items and potions in the core shop (each set already has its own: League draughts, Smite elixirs, the
//           Dota drinks and their core versions)
// Our own names and wording; League items they follow are named in the comments. Numbers on the scale of the basic items
// (1 attack = 35 gold, 1 elemental power ~ 22, 1 health ~ 2.7). Claude idea numbers (placeholders).
#include <array>

namespace em {

inline constexpr std::array kItemsFin = {
    // [U-317] adaptive stats (League: the adaptive force of runes and items)
    ItemDef{.name = "Wellspring Talisman", .cost = 1'000, .health = 15'000, .from = {"Ruby Heart"},
            .more = {{{StatKey::AdaptiveResource, 2'000}}}},
    ItemDef{.name = "Twin Path Charm", .cost = 1'100, .more = {{{StatKey::AdaptiveDamage, 2'500}, {StatKey::AdaptiveSpeed, 1'000}}}},
    ItemDef{.name = "Shapeshifter's Fang", .cost = 2'900, .health = 15'000, .from = {"Twin Path Charm", "Ruby Heart"},
            .more = {{{StatKey::AdaptiveDamage, 5'000}, {StatKey::AdaptivePen, 1'200}, {StatKey::AdaptiveLethality, 800}}}},
    // ultimate haste (League: Malignance), basic ability haste
    ItemDef{.name = "Crown of the Last Light", .cost = 2'900, .elemental_power = 7'000, .from = {"Spirit Pearl", "Spirit Pearl"},
            .more = {{{StatKey::UltimateHaste, 3'000}}}},
    ItemDef{.name = "Novice's Prayer Beads", .cost = 850, .health = 10'000, .more = {{{StatKey::BasicHaste, 1'500}}}},
    // physical penetration (League: Lord Dominik's Regards) and physical lethality (League: Serrated Dirk, Youmuu's Ghostblade)
    ItemDef{.name = "Sandstorm Pike", .cost = 3'000, .attack = 3'500, .from = {"Long Spear", "Long Spear"},
            .more = {{{StatKey::PhysicalPen, 3'000}}}},
    ItemDef{.name = "Shadow Knife", .cost = 1'100, .attack = 2'000, .from = {"Long Spear"}, .more = {{{StatKey::PhysicalLethality, 1'000}}}},
    ItemDef{.name = "Moon-Edge Kris", .cost = 2'900, .attack = 5'500, .from = {"Shadow Knife", "Long Spear"},
            .more = {{{StatKey::PhysicalLethality, 1'800}, {StatKey::BasicHaste, 1'500}}}},
    // [U-321] starting items (League: Doran's Blade / Ring / Shield) — cheap, for the first trip to the lane
    ItemDef{.name = "Novice's Blade", .cost = 450, .health = 8'000, .attack = 800, .limit = BuyLimit::One},
    ItemDef{.name = "Apprentice's Scroll", .cost = 400, .health = 7'000, .elemental_power = 1'500, .limit = BuyLimit::One},
    ItemDef{.name = "Warden's Buckler", .cost = 450, .health = 11'000, .limit = BuyLimit::One, .more = {{{StatKey::HpRegen, 300}}}},
    // [U-321] core potions (a heal over time, the resource over time, both at once)
    ItemDef{.name = "Jasmine Tea", .cost = 50, .active = ItemActive::Use, .active_cd_ms = 1'000, .consumed = true,
            .info = "Use: heals 120 over 12 s. Used up.", .use_ms = 12'000, .use_heal = 12'000},
    ItemDef{.name = "Spirit Water Vial", .cost = 60, .active = ItemActive::Use, .active_cd_ms = 1'000, .consumed = true,
            .info = "Use: gives back 80 of your resource over 10 s. Used up.", .use_ms = 10'000, .use_mana = 8'000},
    ItemDef{.name = "Lotus Broth", .cost = 120, .active = ItemActive::Use, .active_cd_ms = 1'000, .consumed = true,
            .info = "Use: heals 80 and gives back 60 of your resource over 10 s. Used up.", .use_ms = 10'000, .use_heal = 8'000, .use_mana = 6'000},
    // [U-614] Smite-like deployables (Mech::Deployables, the Smite section; smite.cpp place_deployable): placed within 600 of you
    ItemDef{.name = "Mending Totem", .cost = 125, .active = ItemActive::Deploy, .active_cd_ms = 1'000, .consumed = true, .mech = kItemMechDeployables,
            .info = "Use: a totem within 600 heals allied champions within 450 for 40 a second for 15 s. Used up.", .charges = 1,
            .pv = 40, .pv2 = 1, .pms = 15'000, .prange = 450},
    ItemDef{.name = "Binding Stone", .cost = 150, .active = ItemActive::Deploy, .active_cd_ms = 1'000, .consumed = true, .mech = kItemMechDeployables,
            .info = "Use: a stone within 600 slows enemy champions within 400 by 25 % for 10 s. Used up.", .charges = 1,
            .pv = 25, .pv2 = 2, .pms = 10'000, .prange = 400},
    ItemDef{.name = "Watchful Totem", .cost = 100, .active = ItemActive::Deploy, .active_cd_ms = 1'000, .consumed = true, .mech = kItemMechDeployables,
            .info = "Use: a totem within 600 sees 700 around for 2 min, invisible enemies too. Used up.", .charges = 1,
            .pv2 = 3, .pms = 120'000, .prange = 700},
};

}  // namespace em
