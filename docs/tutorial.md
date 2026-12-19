# First Pass

Choose **Tutorial** on the main menu or phone home screen. The lesson starts a private practice server on this device. You can leave the lobby with **Leave tutorial**. In the match, open the game menu and choose **Leave the match**.

1. Choose any available champion. Use the page buttons to browse the roster. A tank or fighter is a forgiving first pick.
2. Select a saved loadout or start empty. A saved setup can include automatic purchases and a plan for levelling your skills.
3. Review the tabs and start the lesson. Edits apply to this match. The tutorial does not save over your setup or change your champion's preferred loadout.

Follow the guide above the lane. It checks your inventory, learned skills and actions during the match. The shop, skills and attack controls are the same ones you use in practice. For controller play, inspecting the shop is enough. A custom skill might need another champion as a target. Try a different skill or choose **Skip step**.

The shallow streams beside the road supply water and rock for skills that need a source. Follow friendly minions down the single road. They help you take down the two enemy turrets. Destroy the inhibitor to expose the Nation Shrine, then destroy the shrine to win. Your opponent has waves and defences, with no opposing champion. The tutorial returns you to the menu after the result.

## Developer checks

First Pass uses a reserved local map index outside the map registry. It has no replay or match history entry. Both desktop and mobile targets include the guide through the client source list.

For a lobby screenshot use `EM_TUTORIAL=1 ./build/elemental_moba --autotest 2 --manual --shot-select --shot build/lesson-lobby.bmp`. Use `EM_TUTORIAL=2` or `EM_TUTORIAL=3` for the setup list or editor. Omit `--shot-select` and use another filename for the opening mission. The automated match uses the champion at `--champ` in the sorted list.
