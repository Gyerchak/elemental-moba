#!/usr/bin/env bash
# Elemental MOBA — install from this folder (pendrive) on macOS. [U-593]
#     bash install-macos.sh            the app into Applications (asks about a desktop shortcut)
# A Mac with Apple Silicon uses the ready app from the .dmg here; another Mac builds the source (needs Homebrew).
# Your settings, replays and own champions stay (~/Library/Application Support/Elemental MOBA).
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
DMG="$(ls "$HERE"/elemental-moba-*-macos.dmg 2>/dev/null | tail -n 1 || true)"
USER_DIR="$HOME/Library/Application Support/Elemental MOBA"

if [ -n "$DMG" ] && [ "$(uname -m)" = arm64 ]; then
    echo "== 1/3 the app from $(basename "$DMG")"
    DEST=/Applications
    [ -w "$DEST" ] || { DEST="$HOME/Applications"; mkdir -p "$DEST"; }
    MNT="$(mktemp -d)"
    hdiutil attach -nobrowse -readonly -mountpoint "$MNT" "$DMG" > /dev/null
    rm -rf "$DEST/Elemental MOBA.app"
    ditto "$MNT/Elemental MOBA.app" "$DEST/Elemental MOBA.app"
    hdiutil detach "$MNT" > /dev/null
    xattr -dr com.apple.quarantine "$DEST/Elemental MOBA.app" 2>/dev/null || true  # from a pendrive: no "unknown developer" stop
    echo "   $DEST/Elemental MOBA.app — $(cat "$DEST/Elemental MOBA.app/Contents/Resources/VERSION.txt")"

    echo "== 2/3 local champions (not on GitHub)"
    if [ -f "$HERE/elemental-moba-local.tar.gz" ]; then mkdir -p "$USER_DIR"; tar xzf "$HERE/elemental-moba-local.tar.gz" -C "$USER_DIR"
    else echo "   none here, skipped"; fi

    echo "== 3/3 desktop shortcut"
    read -r -p "   Put a shortcut on the desktop? [Y/n] " a || a=""
    case "$a" in
        [nN]*) ;;
        *) osascript -e "tell application \"Finder\" to make alias file to POSIX file \"$DEST/Elemental MOBA.app\" at desktop" > /dev/null ;;
    esac
    echo
    echo "Done. Start: Launchpad or Applications -> Elemental MOBA"
    echo "Public server: Multiplayer -> Direct connect -> $(cat "$HERE/SERVER.txt")"
    exit 0
fi

# another Mac (Intel), or no .dmg here: build the source with Homebrew
GAME="${1:-$HOME}/elemental-moba"
command -v brew >/dev/null || { echo "Install Homebrew first: https://brew.sh"; exit 1; }
echo "== 1/4 build tools"
brew install cmake ninja llvm sdl3 sdl3_ttf enet pkgconf
echo "== 2/4 game files -> $GAME"
mkdir -p "$(dirname "$GAME")"
tar xzf "$HERE/elemental-moba-source.tar.gz" -C "$(dirname "$GAME")"
echo "== 3/4 local champions (not on GitHub)"
if [ -f "$HERE/elemental-moba-local.tar.gz" ]; then tar xzf "$HERE/elemental-moba-local.tar.gz" -C "$GAME"; else echo "   none here, skipped"; fi
echo "== 4/4 build (a few minutes)"
cd "$GAME"
export CXX="$(brew --prefix llvm)/bin/clang++"
export LDFLAGS="-L$(brew --prefix llvm)/lib/c++ -Wl,-rpath,$(brew --prefix llvm)/lib/c++"
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
echo
echo "Done: $(bash install/version.sh --line). Start: $GAME/build/elemental_moba"
echo "Public server: Multiplayer -> Direct connect -> $(cat "$GAME/SERVER.txt")"
