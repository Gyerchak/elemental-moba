# Rune pages

Choose an installed version in **OwnGames**. In an unrestricted lobby, open **Game loadout → Match settings → Setup parts** to select a rune format independently of other rules. A strict game's version fixes its page format. Choose **Loadout** during champion selection to edit the page for this match. The collection editor saves separate choices for each era.

| Version key | Controls | Coverage |
| --- | --- | --- |
| `runes.era = standard` | Existing loadout parts | Default for the main game |
| `runes.era = classic` | Runes and Masteries | 5.10, 98 ordinary tier-three choices and 57 mastery nodes |
| `runes.era = reforged` | Primary path and Secondary & shards | 9.22, 63 choices |
| `runes.era = modern` | Primary path and Secondary & shards | 26.24, 62 choices |

For classic pages, choose a group and use **Fill** for a full set. Mix individual runes with **−** and **+**. A page holds nine marks, nine seals, nine glyphs and three quintessences. Spend up to 30 points across the three mastery trees. Higher tiers require four points per preceding tier in that tree. A prerequisite carrying another selection cannot be removed until you refund the dependent points.

For the other two pages, select one keystone and three lesser runes in the primary path. Choose two separate rows from a different path, then one shard per row. Hover over each choice to read its effect. Selecting a rune from a third secondary row replaces a previous selection. Starter pages vary by champion role. The server validates choices against the active era and discards incompatible page data. Standard keystones, specialisations, aspects and extra shards cannot stack with these pages.

**Unsealed Spellbook** uses Ctrl and the bound summoner key, followed by the item key for the desired spell shown in the hint. **Predator** uses a click on the boots slot. Other item actions use their usual inventory keys. A custom game must enable the underlying system, such as summoners or wards, for related effects to apply.

## Data and scope

The historical layout and values come from the [5.10 rune data](https://ddragon.leagueoflegends.com/cdn/5.10.1/data/en_US/rune.json) and [mastery data](https://ddragon.leagueoflegends.com/cdn/5.10.1/data/en_US/mastery.json). Promotional duplicates and lower tiers are omitted. The path catalogues use [9.22.1](https://ddragon.leagueoflegends.com/cdn/9.22.1/data/en_US/runesReforged.json) and [16.24.1](https://ddragon.leagueoflegends.com/cdn/16.24.1/data/en_US/runesReforged.json). The latter corresponds to [patch 26.24](https://www.leagueoflegends.com/en-au/news/game-updates/league-of-legends-patch-26-24-notes/). The [shard history](https://wiki.leagueoflegends.com/en-us/Runes_Reforged) explains the armor, magic resistance, health, haste and speed changes. These are pinned choices. Updating a parent game does not silently fetch new data.

The engine implements its own combat events. Exact historical parity remains unverified. Examples of the differences that can affect play follow.

- Cooldown reduction converts to haste. Damage bonuses can share the triggering hit's combat record. Healing, range checks and repeated effects use simulation ticks. Some level curves use interpolation.
- Kleptomancy uses gold rewards. Glacial areas use overlapping circles. First Strike accounts for defenses before shields. Aery return time, Comet geometry, Nimbus speed, ward detection and jungle boundaries are approximations.
- An absent river, ward system or trinket limits the corresponding effects. Waterwalking checks water tiles. Deep Ward uses enemy-side camp proximity. Perfect Timing can only modify item effects supported by the game.
- The 2026 Spellbook timer starts at five minutes between swaps, with a six-minute initial unlock. Some catalogue values were placeholders. These defaults and several proximity thresholds need additional play verification.

Protocol 47 carries the page. Clients and servers must upgrade together. Earlier compatible replays and match summaries use the shorter loadout record.
