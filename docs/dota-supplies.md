# Lane standards and supplies in the Dota-like section

## Playing

An enemy **Standard Bearer** has a gold pennant beside its health bar. It takes the place of one ordinary melee minion per lane starting with wave five, then every other wave. It has 40% elemental mitigation on the ordinary defence curve. Once a second it restores 3 HP to nearby allies within 700 units. Multiple standards do not stack. A champion landing the last hit earns an extra melee bounty. Each living allied champion within 1,200 units of the bearer also earns that bonus once. A deny pays no standard bonus.

To **hand over one charge**, point at a teammate within 400 units and hold Alt while pressing the item's key. Eligible Dota-like consumables show the shortcut when hovered. A full bag can still receive a charge if it fits an existing stack. A refused handoff leaves the charge with you. Alt and the item key over empty ground drops the stack. A neutral item can change hands through a ground pickup.

A teleport scroll uses the special slot when available. Ctrl-click an ordinary item to move it between the active slots and backpack. Outside a shop, items just taken out wait for their backpack timer before granting stats, passives and active effects. Moving the item to another active slot leaves its timer running.

The **Old Mint Seal** is a tier-two neutral item in the 7.23 preset. Equipping it trades 35 attack for 200 mana and 75 gold per minute. Income accrues each second and stops when the seal leaves the neutral slot.

## Version settings

Select the Dota-like rule set, or enable its section in a game version. The existing `dota-7.23` and `dota-7.33` versions use their era defaults. Change any of these lines in a version's `version.txt` to override those defaults.

| Key | Effect |
| --- | --- |
| `rule.dota.standard_first = 5` | First eligible wave |
| `rule.dota.standard_every = 2` | Wave interval. Zero disables standards. Presets before 7.32 use zero. |
| `rule.dota.item_sharing = 1` | Allow direct supply gifts. Zero leaves ground drops available. |
| `rule.dota.mint_gpm = 75` | Set the seal's income. Zero removes it from drops and offers. Only the 7.23 preset enables it by default. |

The seal uses the existing neutral item system and Dota-like economy. The wave timing follows this game's first wave and wave period. The current Dota-like fountain and the second talent choices at levels 27 through 30 already use the fountain and talent rules.

## Design references

The standard follows the [7.32 lane changes](https://navi.gg/en/publications/d2-patch-7-32). The seal adapts the [7.23 neutral item tradeoff](https://liquipedia.net/dota2/Version_7.23). Direct gifts use the [single-charge sharing mechanic](https://liquipedia.net/dota2/Tango) across eligible supplies in this game.
