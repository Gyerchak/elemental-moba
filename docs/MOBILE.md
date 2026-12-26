# Phones (Android, iOS) and gamepads — [U-771]

The desktop, Android and iOS targets share the `elemental_moba` client. Use **Direct connect** to enter the server IP,
port and password. Choose **Join** to play, **Watch** to spectate or **Server replays** to browse recordings.
Live connections require matching protocols. For this build, use a protocol 44 server.

Get the [latest APK and unsigned IPA](https://github.com/Gyerchak/elemental-moba/releases/latest). The release workflow checks both archives before publication. Test the build on your device before relying on it for a match.

## 1. What stays, what changes

| | PC (as before) | Phone (Android / iOS) | Gamepad (any platform) |
|---|---|---|---|
| Game, network, replays | the same code | the same code | the same code |
| Graphics | SDL_gpu, Vulkan | Android: Vulkan · iOS: Metal (the MSL shaders, made by the CI) | as the platform |
| Menus | mouse | **phone layout** (Settings `phone_layout`, on by default on phones) + the normal screens scaled | focus moves between buttons |
| Size of the UI | 100 % | by the screen's density (`ui_scale` 0 = auto: SDL_GetWindowDisplayScale, never under 720 points high) | **TV / large**: `ui_scale` 150 % |
| In a match | keyboard + mouse | **touch layer** (joystick or tap to move, skill buttons, drag to aim) | sticks + buttons |
| Not there | — | voice chat (em_voice is its own program), face / hand / voice control, the makers, hosting a server | — |

Platform code is only behind `#ifdef SDL_PLATFORM_ANDROID / SDL_PLATFORM_IOS` (the start, where the data lives, the GPU driver)
or behind Settings; with the default settings the PC game is unchanged. A server sees an Android phone as **Linux** and an
iPhone as **macOS** (its platform list, `allowed_platforms`): no network change for that.

## 2. The phone screens (phone layout)

Settings `phone_layout` (Options → Window → *Phone layout of the menus*; on by default on phones): big buttons and letters,
a **Back** button top-left. A finger clicks when it is lifted where it went down; a finger dragged scrolls the list under it.

1. **Home**: Servers · Direct connect · [Tutorial](tutorial.md) · Practice · Watch bots · Match history · Options · All screens (the PC menu) · Quit
   (not on iOS).
2. **Servers**: the saved list with its live status (players, ping, version, lobby / in a match); each row has **Join**,
   **Watch**, **Replays** (the server's stored matches) and **Edit** (name, IP:port, password; Delete); top: Add server,
   Refresh.
3. **Direct connect**: IP:port, password and account password fields (the system keyboard opens), **Join**, **Watch**,
   **Server replays**.
4. **Server replays** (also on the PC, Multiplayer → *Server replays*): the server's stored matches — date, map, mode, each
   team's champions, length, winner — tap one → it is downloaded into `replays/` and plays in the normal replay player
   (speed, pause, ±10 s, the director). It then also stays in Match history. Bigger rows with the phone layout.
5. Everything else (Options, Match history, champion select, loading, the match, post-game): the normal screens, scaled to
   the screen (`ui_scale`).

### Bot difficulty in the lobby [U-752]

Tap a bot’s level to cycle through Intro, Beginner, Intermediate, Expert and Master. On a PC, right-click to go back one level.
The lobby owner can also use **All bots** to set the whole lobby. **Mixed** means the seats have different levels.
Practice remembers the last group choice. The server sets the initial difficulty with **Bot difficulty** or
`bot_level = Intermediate` in `server.cfg`. Queue matches keep the server setting.

## 3. Controls

### Touch (phones; also a PC touch screen; Options → Controls → Touch: `touch_controls` 0 auto, 1 on, 2 off)

```
 [Menu]                                                     (minimap)
                                               (G)
                                          (F)       (Y = ultimate)
    move:                            (T)     (E)
   ( joystick )   or tap the ground      (W)
   where the thumb               (R)
   lands                              (Q)    ( ATTACK )
 [ the panel: skills (+ = level up), items (tap = use), SHOP, HOME = recall, SCORE ]
```

- Auto = on on phones; on a PC once a finger touches the match (a touch screen, not a touchpad).
- **Move**: a floating joystick under the left thumb (`touch_move` 0), or **tap to move** (`touch_move` 1: a tap on the
  ground = the right click: move there / attack what is there).
- **Skills**: tap = cast at once (the nearest enemy champion in range, else the way the champion faces); **drag** from the
  button = aim (the way and the distance of the drag; the exact shape shows), lift = cast; back onto the button (it turns
  red) = cancel. Level up: the panel's `+` over the skill. The cooldown shows on the button. Aiming is for the classic camera.
- **Attack**: the nearest enemy in reach, champions first (the server checks it like any attack order).
- **Items**: tap one in the panel (on the nearest enemy when one is near, else ahead). **Recall, shop, scoreboard**: the
  panel's HOME, SHOP, SCORE. **Menu**: top left (a phone has no Esc).
- A tap anywhere else is a click; a finger dragged over a list (the shop) scrolls it.
- **Watching / replays**: one finger drags the camera, two fingers pinch to zoom (and drag).

### Gamepad (SDL gamepads: Xbox / PlayStation / Switch / Steam Deck; every button can be changed in Options → Controls)

| Button | Does | With LB held |
|---|---|---|
| Left stick | move (a point ahead of the champion; let go = stop) | |
| Right stick | aim (the skill's way; targeted skills: the nearest enemy in the aim cone) | |
| A / Cross | attack the nearest enemy in reach (the locked target first, then champions in the aim cone, then any) | |
| X / Square, Y / Triangle, B / Circle | skills Q, W, E (hold = aim, release = cast) | level that skill up |
| RB, RT, LT | skills R, T, Y (ultimate) | level that skill up |
| D-pad up / left / right / down | item 1, special F, special G, recall | items 2, 3, 4, 5 |
| L3 / R3 | camera follow on / off · target lock (the nearest enemy champion; again = off) | |
| View / Select · Menu / Start | shop · the game menu | scoreboard |

- **LB while a skill is aimed** = cancel it.
- The first touch of the pad in a match turns camera follow on (the classic camera). The right stick aims in the classic camera;
  in the turning / behind / first-person cameras it turns the camera (the skill goes the way the champion looks).
- No aim help beyond "the nearest enemy in the aim cone" (a skillshot without aim: the nearest enemy champion; without one,
  the way the champion faces).
- **Watching / replays**: the left stick moves the camera, the right stick zooms; A = follow the next champion, X = the
  other team's vision, Y = panels on / off, B = camera back to normal, View = scoreboard, Menu = the game menu; in a replay
  also RB = pause, LT / RT = slower / faster, D-pad left / right = 10 s back / forward.
- **Menus**: the D-pad or the left stick moves the focus (a yellow ring) between buttons, **A** clicks, **B** goes back, the
  right stick scrolls; at the end of a list the D-pad scrolls on. Options → Controls → *Gamepad*: click an action, then
  press a button (LB held = on the LB layer; Start = keep the old one); right click = none; *Gamepad: ON / OFF*.

## 4. Building and installing

### Android (APK)

- `cmake/mobile.cmake` (a phone build: `ANDROID` / `IOS`, or `-DEM_PHONE=ON` on a PC as a check of it): SDL3, SDL3_ttf and
  enet are built from their sources (`-DEM_DEPS_DIR=<folder with SDL, SDL_ttf, enet>`; the CI clones them at fixed tags)
  instead of pkg-config; only the game is built (no makers / server / voice / face programs). On Android the game is
  `libmain.so` (SDL's `SDL_main`) next to `libSDL3.so`, 64-bit ARM (`arm64-v8a`), the Vulkan GPU driver, NDK r28 or newer.
- `install/android/make_apk.sh <deps folder> <out folder>`: builds the two libraries with the NDK, puts `install/android/app`
  (`build.gradle`, the manifest, the name) over SDL's `android-project` template (its Gradle files and SDL's Java part,
  `org.libsdl.app.SDLActivity`), adds the icons and the data, runs Gradle. App id `io.github.gyerchak.elementalmoba`, landscape,
  min SDK 26 (Android 8), Vulkan.
- **Data**: `install/mobile_data.py` makes the **mobile subset** (494 MiB, 2,982 files at protocol 44,
  `--sizes` only counts): every file of `install/game-files.txt` that git has, but each 3D model that has a far model
  (`<id>_lod.glb`) comes only as that one under its own name, a skin's model without a far model stays out (the
  champion's model shows), no face / hand tracking models. It is the APK's assets with a `files.txt` list (the version
  line first). The first start (and the first start of a new version) copies it into the app's own storage (some seconds
  of black screen; `files.done` remembers the copy), where the game works as on the PC (settings.cfg, replays/).
- On the phone: the **Back** button = Esc; the settings are saved when the app goes to the background; Quality Medium.
- The **GitHub Actions job `android`** (ubuntu runner: the Android SDK / NDK are preinstalled) makes
  `elemental-moba-<version>-android.apk` as an artifact: debug-signed, or signed with the key in the repository secrets
  (`ANDROID_KEYSTORE_B64` = the keystore file in base64, `ANDROID_KEYSTORE_PASS`, `ANDROID_KEY_ALIAS`, `ANDROID_KEY_PASS`)
  when they are set. **Never commit a key.** A key of your own: `keytool -genkeypair -v -keystore release.jks -keyalg RSA
  -keysize 4096 -validity 10000 -alias elemental`, then `base64 -w0 release.jks` into the secret. (Keep the same key: an
  APK signed with another key does not install over the old one.) Not on a GitHub release yet: after its first green run.
- To install a local build, copy the APK to the phone and open it. Allow installation from the file manager if prompted.

### iOS (IPA)

- The **job `ios`** (macOS runner, Xcode) makes the MSL shaders (`tools/build_shaders.py --msl --ios`) and runs
  `install/ios/make_ipa.sh <deps folder> <out folder>`: `cmake/mobile.cmake` with `CMAKE_SYSTEM_NAME=iOS` (SDL3 / SDL3_ttf /
  enet built into the game, arm64, iOS 17 or newer, Metal), the app bundle with `install/ios/Info.plist` (id
  `io.github.gyerchak.elemental-moba`, landscape, full screen, the local-network question for LAN servers), the icons and
  the same mobile data inside (`install/mobile_data.py`). Artifact: an **unsigned** `elemental-moba-<version>-unsigned.ipa`.
- On the iPhone the game folder is the app's **Documents** (the Files app shows it: settings.cfg, replays/): links to the
  app's resourcepacks / lang / custom_emotes, made again at each start (an update moves the app); custom_champions and
  versions are copied there (the game writes into them; an update's newer files are copied over).
- An iPhone installs only signed apps. Ways:
  1. **Free Apple ID, Sideloadly** (Windows / macOS): connect the iPhone by cable, drag the IPA into Sideloadly, sign in
     with the Apple ID, Start. On the iPhone: Settings → General → VPN & Device Management → trust the developer;
     Settings → Privacy & Security → Developer Mode on (iOS 16+). **Runs 7 days**, then sign it again (3 apps at most).
  2. **Free Apple ID, AltStore**: AltServer on the computer, AltStore on the iPhone, open the IPA in AltStore; it re-signs
     every 7 days by itself over Wi-Fi while AltServer runs.
  3. **Apple developer account** (99 USD a year): sign with your certificate and a provisioning profile (Xcode → Organizer,
     or `codesign` + an ad-hoc profile with the phone's UDID), **valid one year**; or upload to **TestFlight** and invite
     testers by e-mail (builds last 90 days).

### Gamepads and TV

Nothing to install: plug a pad into the PC / TV box / Steam Deck. Options → Window → "UI size" 150 % (TV / large) for a TV
across the room: the menus and the match's HUD grow (SDL's logical size; the 3D world is then drawn at that size too and
stretched).

## 5. Limits

- This project packages Android as an APK and iOS as an unsigned IPA that requires signing before installation.
- The Android package builds locally with NDK r28, SDK 35 and Java 17. Both packaging scripts check the archive against the
  tracked mobile file list. To repeat that check, run `python3 install/mobile_data.py --verify <apk-or-ipa>` in the same checkout.
- The iOS shader conversion runs on Linux. Compiling and signing the iOS app still requires a Mac with Xcode.
  Phone CI jobs currently allow failures and publish their packages as workflow artifacts only.
- Gamepad support covers a PC connected to a TV, a Steam Deck or a Linux handheld. The project has no native
  PlayStation, Xbox or Switch target.
- Phones are slower: the far models only, Quality Medium by default on phones; long matches drain the battery.
- The phone needs the server's UDP port reachable (the same as the PC); a phone on mobile data behind CGNAT can still join a
  public server, but cannot host.
- Not on phones: voice chat, face / hand / voice control, the makers, hosting a server (practice against bots runs).
- The replay browser accepts protocols 42, 43 and 44. Older recordings lack the champion names needed to restore the match.
  The viewer needs the recorded champions and map. Changes in simulation rules can affect playback.
- To capture video on a phone, use the system screen recorder. The desktop director uses FFmpeg.
