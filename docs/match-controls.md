# Match controls and server review

On Elemental World in base mode, Korg is the evil spirit at the main neutral camp. He attacks the nearest champion who comes within 950 units and can switch targets as players approach. Defeating him pays his usual bounty and an additional 150 gold to each allied champion on the first kill.

## Kiting and attack-move

Open **Options → Game → Autoattacks**. Enable **Tab attacks the nearest enemy in range** for the current keyboard layout. Hold **Caps Lock** to show scores. If either key belongs to a different action, rebind that action under **Controls** first. Mouse and WASD layouts have separate bindings. New installations keep **Tab** for scores until you change the layout.

Press **Tab** once while moving. The client looks among living enemies in the latest visible snapshot, including minions, monsters and structures. It checks attack range from body edge to body edge and picks the nearest centre, breaking ties by unit ID. The server validates that attack. No target in range leaves your movement alone. Right-click to resume movement between attacks. **Finish the attack before moving** lets the current swing release first. The gamepad attack button retains its champion priority.

The attack-move button cycles through four choices.

| Choice | Behavior |
|---|---|
| Click near a target | Press A and left-click. Prefer the enemy nearest the click, then search near your character. |
| Classic instant | The primary key attacks champions. The second key allows all eligible targets. The cursor preference applies here. |
| Click, nearest to me | Press A and left-click to attack-move toward a point. Look for an enemy closest to your character. |
| Closest in range | Press the key to attack immediately using the same in-range test as the kiting shortcut. |

In either click mode, disable **Show the attack-move prompt by the cursor** for a quiet cursor. The cursor still changes shape. The champions-only modifier remains available. Press Escape or right-click to cancel an armed click.

**Shift+Tab** still cycles a multi-unit selection, and **Ctrl+Tab** still switches shop tabs. The classic camera's angle is under **Options → Camera**. For 51.7°, choose 51° and a fine adjustment of 7. The default is 51°. Higher angles give a more overhead view.

## Pause and surrender

On the loading screen press **Pause start**. Press **Ready again** to release your own hold. Loading continues while you wait. The original maximum still applies. At the deadline the server starts if everyone loaded, or returns an incomplete group to champion selection. Time and votes on this screen never use the in-game allowance.

In a match type `/pause` or `/unpause` in chat. The requester contributes the first yes. Vote using the **Yes** and **No** buttons or type `/yes` and `/no`. For a surrender, use `/ff` or `/surrender`. By default every connected human teammate must agree and one opposing player must accept. A team made entirely of bots cannot accept. Set `surrender_enemy_yes=0` to skip this step. Surrender is for matches between two teams.

The server counts each eligible player's first vote once and excludes spectators and bots. A failed vote spends no pause time. A pending vote cannot delay the match on its own. The player requesting a loading break must release it after approval. In-game resume follows the existing countdown, disconnect grace and early unanimous resume rules.

Choose the settings under **Options → New practice and hosted games**, in the host form, or in the dedicated server. The following keys are available in `server.cfg`.

| Setting | Default | Meaning |
|---|---:|---|
| `load_min_s`, `load_max_s` | 10, 180 | Earliest start and absolute deadline in seconds |
| `load_pauses`, `pauses` | 1, 1 | Enable loading holds and in-game pauses separately |
| `load_pause_mode` | 0 | Individual loading hold |
| `pause_mode` | 1 | Team vote for an in-game pause |
| `pause_team_s`, `pause_cooldown_s` | 600, 300 | Team allowance and personal cooldown for match pauses |
| `vote_seconds` | 25 | Real seconds for each ballot, from 5 to 120 |
| `surrender` | 1 | Enable surrender offers |
| `surrender_pct` | 100 | Required team percentage rounded up to whole players |
| `surrender_enemy_yes` | 1 | Minimum yes votes from the opposing team |

For either pause mode, 0 means individual, 1 means a strict majority of your team, 2 means a strict majority of all players and 3 means everyone agrees.

## Multiple units

Enable the Dota section and the `unit_control` mechanic. The Dota-like preset includes it. Select a mobile summon or an allied champion whose player disconnected. A teammate can give the disconnected champion orders and cast its skills. Control returns when the owner reconnects. A bot can take over again after 15 seconds without a manual order. The server verifies ownership, team, life and connection on every order. Economy and character progression stay with the owner.

| Action | Input |
|---|---|
| Select | Click a unit, drag a box or Shift-click to toggle a member |
| Select your hero or all available units | F1 or F2 |
| Store or recall a group | Ctrl+1 through Ctrl+6, then Alt+the same number |
| Focus the next unit in the selection | Shift+Tab |
| Move, attack, attack-move, stop | Send the normal order to the selection |
| Cast | Use the focused unit's spell keys |

The first member has a gold selection mark. Group orders support up to 32 units. In this mode the group shortcuts take precedence over emotes. Mobile doubles made by a skill with `clone = 1` have their own resources, cooldowns and active spell ranks. They retain summon lifetimes and rewards. Summoning skills are omitted to avoid recursive copies. Static traps, wards and empty spirit bodies are excluded.

## Review a match

The dedicated server and host both start with **moderation off**. Set `moderation=1` in the server configuration or enable **Reports, match chat log and manual bans**. Tell players that match chat is recorded. Keep `record_replays=1` for playback.

1. Click **!** beside a player on the scoreboard for a quick timestamp. After the match, click **!** on the results table, enter details and choose **Send**. The report goes to the server operator. Players can mark multiple moments for the same person or different people.
2. Run the following in the game directory. Use your actual server port. The list groups reports by match and target. The detailed view interleaves them with team and all-chat messages. The server keeps timestamps in UTC and match time in milliseconds. Private whispers and voice are excluded.
3. Open the corresponding recording. In **F9 → Time**, select a red marker to jump five seconds before the incident. **Next** cycles through reports, including multiple reports at the same time. For a separate local viewer, open [replay.html](../debug/manual/replay.html) and choose the matching recording and TSV.

```sh
python3 debug/manual/moderation.py --port 7777 list
python3 debug/manual/moderation.py --port 7777 show MATCH_STEM
python3 debug/manual/moderation.py --port 7777 show MATCH_STEM --player PLAYER_ID
```

Only an operator can impose a ban. Use the ID from the log. Ban changes take effect on the next connection. The rejected player sees the reason and time remaining or a permanent ban notice. A registered player uses the account identity. An unregistered installation uses its local player secret, so a new installation can have a different identity.

```sh
python3 debug/manual/moderation.py --port 7777 ban PLAYER_ID --minutes 120 --reason "Reviewed match chat"
python3 debug/manual/moderation.py --port 7777 ban PLAYER_ID --permanent --reason "Reviewed repeated incidents"
python3 debug/manual/moderation.py --port 7777 bans
python3 debug/manual/moderation.py --port 7777 unban PLAYER_ID
```

Keep `server_data/moderation/PORT/` private. It holds the manual ban list and an eight-column TSV per match. Reports and chat stay here. Public downloads contain no review log. An operator can run the Python tool from a source checkout with `--root PATH` before the subcommand.

## Replay retention and compatibility

Use `replay_max_count` and `replay_max_hours` to set independent limits. Each defaults to 0 for unlimited storage. The server checks at startup, each minute and after saves. Either limit can remove an old recording. Only recordings marked with this server's port are managed. Keep the .owner file beside each recording. Older unmarked files, downloaded matches, local practice, final scores and moderation logs are outside this cleanup.

New recordings include the version's parsed rules, pack overrides, roster definitions, custom map, bot levels, commands and match outcome. The engine reads the archived data in memory. It still needs compatible engine logic and local graphics. It checks simulated state every ten seconds. The independent track in [the offline viewer](../debug/manual/replay.html) shows the recorded terrain overview, unit identities, positions and health at four samples a second without the original executable, map or installed packs. It cannot show every animation or effect. Older recordings lack this track and may still need the old version and content.
