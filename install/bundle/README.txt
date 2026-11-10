ELEMENTAL MOBA — THE WHOLE GAME ON A PENDRIVE
=============================================
Version: see VERSION.txt. Every installer here is made from that one commit, so they all play together.

INSTALL (pick your system)
  Windows:  double-click  elemental-moba-setup-<version>.exe
            (or install-windows.cmd: the same, plus the local champions)
            "Windows protected your PC": More info -> Run anyway (the setup is not signed).
            Start menu: Elemental MOBA, the server, the makers, Uninstall. Desktop icon: a checkbox in the setup.
  Linux:    open a terminal in this folder:  bash install-linux.sh
            Menu entry (Games), a desktop shortcut (it asks), uninstall: ~/.local/share/elemental-moba/uninstall.sh
            For every user of the computer: bash install-linux.sh --system   (/opt/elemental-moba)
            Without installing: elemental-moba-<version>-x86_64.AppImage  (chmod +x, then double-click)
  macOS:    Apple Silicon (M1 or newer): open elemental-moba-<version>-macos.dmg, drag the app onto Applications,
            the first time: right-click the app -> Open (more in "How to open.txt" inside the .dmg).
            Or in a terminal in this folder:  bash install-macos.sh  (also the local champions; an Intel Mac builds
            the source there, needs Homebrew)

  Installing again updates the game: settings, replays and own champions stay.

PLAY ONLINE
  Multiplayer -> the public server is already in the list.
  Or Direct connect -> the address in SERVER.txt
  Your game and the server must be the same build. "Version / protocol" message = install the newer copy.

PLAY AT HOME (same Wi-Fi)
  One computer: Host match (port 7777).
  The other: Multiplayer -> Direct connect -> <address of the first computer>:7777

HOST YOUR OWN SERVER
  Start the server app from Multiplayer -> Server app, the Start menu / app menu entry, or the program em_server.
  Without a window, Linux:    ~/.local/share/elemental-moba/em_server --nogui --port 7777
  Without a window, Windows:  em_server.exe --nogui --port 7777   (in the game's folder)

THE MAKERS
  In the menu, column Create: champions, maps, items, loadouts, units. They open inside the game window.
  Each is also a program of its own: em_champion_maker, em_map_maker, em_item_maker, em_loadout_maker, em_unit_maker.
  F9 in the practice tool or a replay: the camera and what is shown. F10: record a video (needs ffmpeg).

WHAT IS HERE
  elemental-moba-setup-<version>.exe          the Windows setup
  elemental-moba-<version>-macos.dmg          the macOS app
  elemental-moba-<version>-linux-x86_64.tar.gz  the ready Linux game (install-linux.sh uses it)
  elemental-moba-<version>-x86_64.AppImage    the Linux game in one file
  elemental-moba-source.tar.gz                the game's source: code, pictures, sounds, languages
  elemental-moba-local.tar.gz                 Aatrox and Taliyah (private test copies, not on GitHub; do not share)
  windows-programs\                           the Windows programs without the setup
  SERVER.txt                                  address of the public server
  SHA256SUMS.txt                              check the copy on Linux:  sha256sum -c SHA256SUMS.txt
