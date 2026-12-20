Public test server of Elemental MOBA (Hubert's PC).
Address: see SERVER.txt  (in the game: Multiplayer → Direct connect → paste it)
- Your game must have the same network protocol as the server: install the same version (the installers from the GitHub Actions run / release of the
  same commit, or git pull + cmake --build build). A mismatch is refused when you join. The version line is in VERSION.txt and in the installer.
  This source tree builds protocol 44 (2026-12-20). Check the running server's version before connecting.
- Online only while that PC is on (after a restart: bash install/run-server.sh).
- From outside the home network the router must forward to the PC:
    UDP 7777   the game
    UDP 7778   voice chat (the game port + 1; without it the game works, only voice does not)
