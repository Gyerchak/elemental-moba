# Playing Elemental MOBA

[First match](../README.md#first-match) · [Tutorial](tutorial.md) · [Touch and gamepad controls](MOBILE.md)

## Choose a match

**Play → Practice** starts a local lobby. In **Game loadout**, pick a preset to set up the match in one click. Use **Match settings** for individual choices such as the map and game mode. Open **Active values** to see which rule takes precedence or **Files** to see which pack supplies each asset.

In **Champions**, search by name or open **Filters** for roles and elements. Right-click a portrait to add or remove a favourite. If the roster is empty, the lobby owner can restore the default packs. To adjust practice difficulty, click **All bots** or the level beside a single bot. Right-click cycles backwards.

**Collection → Loadouts** stores your setups between matches. Link a setup to a champion to make it an initial choice. A champion’s last-used setup takes priority. In the lobby, **Loadout** edits a copy for this match.

## While the match loads

The name and readiness strip sits below each splash. Select a portrait to enlarge it, then select an ability, aspect, rune or item to inspect it. Use the wheel or swipe to scroll. Select the portrait again, press **Esc** or use **Close** to return. Hold the scoreboard key (default **Tab**) for a quick comparison of all loadouts.

Select **Pause start** for a break. Your assets continue loading. Everyone can see who is waiting and how much time remains. Select **Ready again** when you return. Each player controls their own break. Releasing yours leaves other players' breaks active. Spectators can see the countdown. The break controls are unavailable in replays.

The host sets the timing for the whole lobby. The default minimum is **10 seconds**. The **180-second** maximum starts when loading begins. Repeated breaks never reset it. At that deadline, a fully loaded lobby starts automatically. If anyone still needs to load, everyone returns to champion selection. The break has no effect on `/pause` during the match.

In **Options → Game → New practice and hosted games**, adjust **Minimum loading time (s)**, **Loading timeout (s)** and **Allow players to pause the start**. The hosting form saves the same preferences. Type a longer timeout in the number field. Dedicated servers use [server.cfg](en/creators/extra-tools.md). Set the minimum to zero to start as soon as everyone is ready and there are no active breaks.

## Follow the lane

On **Elemental World**, the outer lanes cross the frozen poles and the middle lane crosses a land bridge. Let your wave reach an enemy turret before you move in. Return to the gold ring at your fountain to shop. In the shop, **Ctrl+L** focuses the search field.

If a skill needs a source, click the water or rock first, then click where you want the attack to land. Check [element interactions](INTERACTIONS.md) for what happens when two attacks meet.

## Desktop controls

These are the default keyboard and mouse controls. Change bindings in **Options → Controls**. Some game modes change how movement, targeting, shopping and recall work.

| Action | Input |
| --- | --- |
| Move or attack a target | Right-click the ground or an enemy |
| Add a waypoint | Shift + right-click |
| Attack-move | Press A or D, then left-click. Hold the grave accent key during the click for champions only. |
| Toggle champion-only targeting | X |
| Toggle automatic attacks | J |
| Check attack range | Hold the grave accent key. Ctrl + grave accent toggles a persistent circle. |
| Stop movement and attacks | S |
| Cancel a cast or channel | Z |
| Aim and cast | Q, W, E, R, T or Y, then left-click. Right-click cancels aiming. |
| Use a special | G or H |
| Learn or rank up | Click **+** above the skill, or hold Ctrl and press its key. If a learned skill cannot rank up, that shortcut can quick-cast it. |
| Self-cast where supported | Alt + skill key |
| Toggle quick cast for all skills | N |
| Switch stance | Ctrl + Space |
| Recall or use a spirit portal | B to recall, V at a portal |
| Shop and use items | I opens the shop. Keys 1–9 activate items. Boots have no activation key. |
| Centre the camera | Hold Space to follow your champion. U toggles camera lock in a free camera view. |
| View a teammate | F1–F12, except keys assigned to another action |
| Zoom | Mouse wheel |
| Inspect a unit | Left-click it, then use C for detailed stats |
| See the scoreboard | Hold Tab |
| Open the game menu | Esc. Press again if the first press dismisses aiming or a panel. |

For a traditional immediate attack-move, switch to **Classic** in the game options. In that mode A targets champions and D can target any enemy.

With practice tools enabled, **Ctrl+Shift+N** toggles the no-cooldown setting, **Ctrl+Shift+G** grants gold and **Ctrl+Shift+L** grants a level.

## Play with friends

1. On a desktop, open **Play → Host a match**. Set a name and optional server password, then choose **Start hosting**.
2. In the lobby, choose **Invite** to copy a link. On the same network you can also share the host’s LAN address and port.
3. Friends open **Play → Multiplayer → Direct connect** and paste the link or enter `host:port`. Choose **Join server** to play or **Only watch** to spectate. Use **Add server** to save an address.

Use **Play → Host a server** to run a dedicated server. The default game port is UDP 7777. Voice chat normally uses the next port, UDP 7778. Players outside the host’s network need a reachable address. If the game reports a protocol mismatch, compare the protocol in each installation’s `VERSION.txt` or use builds from the same commit.

Press **Enter** for team chat. Use `/all message` for everyone, `/friend name` to add a friend and `/w name message` to whisper. Hold **K** for push-to-talk or **L** for team radio when voice is enabled. Ctrl + left-drag opens the ping wheel. Ctrl + right-click opens the emote wheel. Ctrl + 1–6 plays an emote directly.

## Watch a match

**Play → Watch bots** starts a spectator game. **Play → Match history** lists local records and available replays. In **Multiplayer**, select a server and choose **Server replays** to browse the matches it shares.

While watching, **F** follows the next champion, **O** switches team vision and **Home** resets the camera. During a replay, press **P** to pause, use the bracket keys to change speed, or press comma or period to jump ten seconds back or forward. **H** toggles the spectator panels and **F9** opens the camera director.
