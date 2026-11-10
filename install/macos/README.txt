ELEMENTAL MOBA FOR MACOS
========================

1. Drag "Elemental MOBA" onto "Applications".
2. Open it from Applications (or Launchpad). The app is not signed by Apple, so the first time macOS stops it:
   - Right-click (Control-click) the app -> Open -> Open.
   - macOS 15 and newer: try to open it once, then System Settings -> Privacy & Security -> "Open Anyway".
   - Or in Terminal:  xattr -dr com.apple.quarantine "/Applications/Elemental MOBA.app"
   After that it opens normally.
3. Needs a Mac with Apple Silicon (M1 or newer) and macOS @MIN_MACOS@ or newer.

The first start of each version prepares the game files (a few seconds).
Your settings, replays and own champions: ~/Library/Application Support/Elemental MOBA (they stay when you update).
The server and the makers open from the game's menu.
macOS runs on Metal: everything works, without the post effects (bloom, water shader).
All players need the same version (the game tells you when the protocol differs).
