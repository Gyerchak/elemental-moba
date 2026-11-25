#pragma once
// [sec-dota] [U-692][U-693] the Dota-like map's items (our names; the mechanics follow Dota's): the drops of the Ancient Colossus
// (Roshan-like: the Spirit Cloak of Rebirth = Aegis, Moon Cake = Cheese, Lotus Shard = Refresher Shard, Nation Banner = Roshan's Banner;
// the Lion Turtle Blessing is items_dota.hpp's), the Spirit Lotuses of the ponds (Healing Lotus: 3 make a Great one, 2 Great ones a
// Greater one), the Avatar Shard (Aghanim's Shard) and the old team courier (Messenger Hawk). Included by core/items.hpp.
// Numbers: [F] research/dota-systems.md, [M] from memory.
namespace em {

inline constexpr std::array kItemsDotaMap = {
    ItemDef{.name = "Spirit Cloak of Rebirth (Dota)", .cost = 0, .limit = BuyLimit::One, .section = kItemSecDota,
            .info = "An extra life: dying, you rise where you fell after 5 s (Ancient Colossus).", .drop = 1, .dropped = true, .aegis = true},
    ItemDef{.name = "Moon Cake (Dota)", .cost = 1'000, .active = ItemActive::Drink, .active_cd_ms = 1'000, .consumed = true, .section = kItemSecDota,
            .info = "Use: 2 500 health and 1 500 mana at once.", .charges = 1, .pv = 2'500, .pv2 = 1'500, .dropped = true},  // Cheese [M]
    ItemDef{.name = "Lotus Shard (Dota)", .cost = 1'000, .active = ItemActive::Refresh, .active_cd_ms = 1'000, .consumed = true, .section = kItemSecDota,
            .info = "Use once: every skill and item ready again.", .charges = 1, .dropped = true},  // Refresher Shard [F 7.07]
    ItemDef{.name = "Nation Banner (Dota)", .cost = 0, .active = ItemActive::Banner, .active_cd_ms = 1'000, .consumed = true, .section = kItemSecDota,
            .info = "Use: plant it (range 1 200); your lane minions near it cannot be hurt.", .charges = 1, .dropped = true},  // [F 7.35 / 7.36]
    ItemDef{.name = "Spirit Lotus (Dota)", .cost = 0, .active = ItemActive::Drink, .active_cd_ms = 5'000, .consumed = true, .section = kItemSecDota,
            .info = "Use: 125 health and 125 mana. Three make a Great Spirit Lotus.", .charges = 1, .pv = 125, .pv2 = 125, .dropped = true},  // [F 7.33]
    ItemDef{.name = "Great Spirit Lotus (Dota)", .cost = 0, .active = ItemActive::Drink, .active_cd_ms = 5'000, .consumed = true, .section = kItemSecDota,
            .info = "Use: 400 health and 400 mana. Two make a Greater Spirit Lotus.", .charges = 1, .pv = 400, .pv2 = 400, .dropped = true},
    ItemDef{.name = "Greater Spirit Lotus (Dota)", .cost = 0, .active = ItemActive::Drink, .active_cd_ms = 5'000, .consumed = true, .section = kItemSecDota,
            .info = "Use: 900 health and 900 mana.", .charges = 1, .pv = 900, .pv2 = 900, .dropped = true},
    ItemDef{.name = "Avatar Shard (Dota)", .cost = 1'400, .active = ItemActive::Consume, .limit = BuyLimit::One, .section = kItemSecDota,
            .info = "Use: your Avatar Shard upgrade for good (a skill grows stronger; an ally clicked gets it).", .shard = true},  // [M]
    ItemDef{.name = "Messenger Hawk (Dota)", .cost = 200, .limit = BuyLimit::One, .section = kItemSecDota,
            .info = "The team's courier (the old shared courier).", .courier = true},  // [F 7.07]
};

}  // namespace em
