# Hollow Altars

Open **Play → 3v3 · Hollow Altars**. Pick a champion, choose two different spells for **G** and **H**, then press
**Lock in / ready** and **Start**. Bots fill the vacant seats. To swap the spells, click either selected spell.
Spirit Strike belongs to the Spirit Hunter when positions are enabled.

For a game with friends, choose **Play → Host a match → Game loadout**. Choose an era before inviting the other players.
Each side has three seats. Spectators can join a full match. In a larger lobby, move players to free seats or have
them spectate before changing modes. The server keeps everyone's picks if it refuses the change.

## Choose an era

For the optional lineup, enable any of the [12 custom champions](own-champions.md) under **Collection → Own champions** before opening the lobby.
Open **Collection → Own maps → Crescent Hollow** to edit the map or start a practice game. **Save as new** keeps your original layout.
The map file is `custom_maps/crescent_hollow.emap`. A built-in fallback preserves its slot in older saves.

| Game loadout | One altar | Both altars | Spells |
|---|---|---|---|
| **3v3: two lanes** | Move 10% faster | Also heal 1% of max health per unit kill | Standard Hollow selection |
| **3v3: early altars** | Earn 3 extra gold per unit kill | Also deal 10% more damage | Adds Far Glimpse and Moon Calm |

The kill bonuses apply to non-champion units such as lane minions and jungle monsters.
Both presets use classic runes, quintessences and masteries. A saved setup keeps its other pages for games that use them.
You start at level 1 with 850 gold and can reach level 18.

## Play the map

**Opening.** The lanes curve around the central forest. Try one player on each road and one in the jungle.
The first camps appear at **1:05**. Keep the **Crescent Lamp** handy to check a bush or the pit before entering.
It lights a target area for five seconds and recharges in a minute. The shop has no ordinary wards.
Look for **Wisp-Witch Hood** for stasis, **Moonpetal Spellblade** for shorter disables or **Hollow Reaver** for physical attacks.

**2:30.** Both Spirit Altars open. Stand inside a circle for about nine seconds alone. Allies speed up the capture.
An opponent inside pauses it. Each teammate earns 80 gold on capture, the altar grants sight, and its seal lasts 90 seconds.
The strip above the action shows each owner, progress and remaining seal time. The west lock makes a low thud.
The east lock clicks twice. The banner names the winning team.

The **Wisp Bloom** appears south of the altars at the same time. It restores health and mana and gives a fading speed boost.
It returns 90 seconds after use. If opponents commit all three players to one altar, take the other and use the Bloom
to get back to lane.

**10:00.** The **Web Mother** rises in the northern pit. Push a lane before committing to the fight.
Bring the Lamp and watch for her pull. A credited kill gives your team the **Crest of Wrath** for three minutes.
Escort your wave to strengthen nearby minions. They lose the bonus when no living allied champion is within 1,600 units.
The first enemy wave they meet can be frightened. The Web Mother returns six minutes after death.

**Finish.** Push through a lane's turrets and inhibitor to reach the enemy shrine. Taking the altars helps you push.
Destroying the shrine wins the match.

## Make a variation

Use the [game setup](game-setup.md) and [pack guide](making-a-pack.md) to change individual rules.
The standard preset is `hollow_altars`. The early one is `hollow_altars_2015`. For the early altar rewards with the
standard spell selection, choose `hollow_altars_classic`. All three use `crescent_hollow`.
The separate `twin_altars` and `old_altars` presets use Foggy Swamp and its Swamp Monster.

The [map pack](../resourcepacks/map_crescent_hollow) contains the terrain, ambience and lock sounds.
The [preset table](../src/game/match/modes.cpp) defines the default rules. The two reward patterns draw on the
[historical patch 5.11 changes](https://wiki.leagueoflegends.com/en-us/V5.11).

## Run the regression checks

From the project directory with a configured desktop build, run

```sh
cmake --build build --target check_hollow check_audio check_trios -j4
./build/check_hollow
./build/check_audio
python3 debug/automated/check_trios.py build/check_trios
```

The network check uses two temporary profiles and a loopback server. It first fills a larger lobby to exercise
rejected mode changes, then checks the 3v3 limit, switching sides, rejoining, spectating and starting with a bot.
