# Menu routes

The full menu groups the old three columns into **Play**, **Collection** and **Create**. On a phone, choose **Full menu** (Pełne menu) to use every route below. Restore the large buttons in **Options → Window → Phone layout of the menus**. The layout choice persists.

| Feature | Full menu route and controls |
| --- | --- |
| Local play | Play → Practice, Tutorial or Watch bots. The 3v3 · Hollow Altars shortcut starts a separate preset. |
| Saved servers | Play → Multiplayer → Add server or Refresh. Select a row for Join server, Edit, Delete with confirmation, Server replays, friends and ranking. Select the same row again to join. Watch and Copy are on the row. |
| Direct connection and accounts | Multiplayer → Direct connect → Join server, Only watch or Server replays. The list and direct form offer account login, registration and Remember my login. |
| Hosting | Play → Host a match (also in Multiplayer) or Host a server. Scroll for map, rules, platforms and address copy controls. Match hosting offers spectator mode. Dedicated hosting offers registration, queue, timers and a separate server app on supported desktops. After Esc, Play → Server running reopens the monitor and Stop server. |
| Custom maps | Collection → Own maps → Edit or Test in practice. Create → Map maker opens the editor for new maps. To play installed `custom_maps/*.emap` files, use the host form’s Map control or Play → Practice → Game loadout → Match settings → 2 Map. |
| Loading | Select a portrait to inspect it. Close, Esc or selecting the enlarged portrait returns to the teams. Hold the scoreboard key for all loadouts. Use Pause start and Ready again for a break. Hosts adjust both limits and break permission in Options → Game → New practice and hosted games or on the hosting form. |
| Stable FPS | Options → Window. Automatic pacing follows the active display when no manual FPS limit is selected. V-sync has its own switch. |
| Match history | Play → Match history → All matches, Replays or Results. Replay needs a recording. Details needs a record and opens statistics, damage (hold Alt), loadouts and keystones, and graphs where available. Back or Esc returns to the list. Server replays remain separate. |
| Champions (all numbers) | Collection → Champions. Search the roster, select skins and favourites, rotate or zoom the model and scroll the statistics outside the preview. |
| Own champions | Collection → Own champions → Enable, Disable, Enable and test or Test in practice. Stop the local server before changing the roster. In Polish, use **Kolekcja → Własni bohaterowie → Włącz i testuj**. |
| Builds and loadout setups | Collection → Items and builds for the shop and saved builds. Collection → Loadouts for champion links, runes, masteries, specialisation and keystone, build, levelling and aspects. |
| Interactions | Collection → Game rules → Combined abilities or Every rule. |
| Makers | Create → Champion maker, Map maker, Item maker, Loadout maker or Unit maker. Own champions also links to Champion maker. |
| Versions | Open Game version at bottom right to inspect descriptions, build (when available), protocol and version ID. The picker replaces the old cycling button. A server version offer still asks before downloading. |
| Options and exit | The footer keeps Options and Quit across tabs. Options has Game, Window, Graphics, Sound, Controls (including gamepad and touch), Quick cast, Language, Effects, Camera and Voice. Esc during play opens the game menu with live options, Resume and Leave the match. |
| Lobby setup | Game loadout → Presets, Match settings, Active values or Files. Wide screens show presets alongside the other tabs. Owners can configure version, map, packs, game mode, rules and setup parts subject to server restrictions. Use Champion select or Champions to return. |
| Draft and social controls | Champions → search, Favourites, Filters, pick or ban, skills, skin and match loadout. Side panels hold teams, bot levels, chat, companion, Invite, Friends, Lock in, Start and Leave. Owner, role swap, reroll, Blocks, Features, Shared data and queue actions depend on permissions and mode. |

The large phone home offers Servers, Direct connect, Tutorial, Practice, Watch bots, Match history, Options and Full menu. Quit is hidden there on iOS. In Servers, use Add server, Refresh or the row’s Join, Watch, Replays and Edit controls. Delete is inside Edit. Drag lists to scroll.

On full home, Tab and Shift+Tab cycle groups. Esc closes a dialog or returns to Play. Use arrows then Enter for focusable controls, or the gamepad D-pad and south button. Esc, gamepad east or Start releases an active text field first. In the lobby and live results, use the explicit leave or continue controls.

Source comparison for U-787 covers `a2b563c3` (December 18), `27a91712` (parent of the `fbc868ee` home redesign) and `90e69df9`, plus the return-path changes here. Entry points are in `src/client/app.cpp` and `src/client/screens/`.
