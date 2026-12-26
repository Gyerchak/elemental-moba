#!/usr/bin/env bash
# Elemental MOBA — install from this folder (pendrive) on macOS. [U-593]
#     bash install-macos.sh            the app into Applications (asks about a desktop shortcut)
# A Mac with Apple Silicon uses the ready app from the .dmg here; another Mac builds the source (needs Homebrew).
# Your settings, replays and own champions stay (~/Library/Application Support/Elemental MOBA).
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
DMG="$(ls "$HERE"/elemental-moba-*-macos.dmg 2>/dev/null | tail -n 1 || true)"

if [ -n "$DMG" ] && [ "$(uname -m)" = arm64 ]; then
    echo "== 1/2 the app from $(basename "$DMG")"
    DEST=/Applications
    [ -w "$DEST" ] || { DEST="$HOME/Applications"; mkdir -p "$DEST"; }
    MNT="$(mktemp -d)"
    hdiutil attach -nobrowse -readonly -mountpoint "$MNT" "$DMG" > /dev/null
    rm -rf "$DEST/Elemental MOBA.app"
    ditto "$MNT/Elemental MOBA.app" "$DEST/Elemental MOBA.app"
    hdiutil detach "$MNT" > /dev/null
    xattr -dr com.apple.quarantine "$DEST/Elemental MOBA.app" 2>/dev/null || true  # from a pendrive: no "unknown developer" stop
    echo "   $DEST/Elemental MOBA.app — $(cat "$DEST/Elemental MOBA.app/Contents/Resources/VERSION.txt")"

    echo "== 2/2 desktop shortcut"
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
echo "== 1/3 build tools"
brew install cmake ninja llvm sdl3 sdl3_ttf enet pkgconf
echo "== 2/3 game files -> $GAME"
mkdir -p "$(dirname "$GAME")"
archive="$HERE/elemental-moba-source.tar.gz"
manifest=$(tar -xOzf "$archive" elemental-moba/install/game-files.txt)
args=(-xzf "$archive" -C "$(dirname "$GAME")")
while IFS= read -r path; do
    case "$path" in
        custom_champions/*.champ|custom_maps/*.emap)
            if [ -e "$GAME/$path" ] || [ -L "$GAME/$path" ]; then args+=("--exclude=elemental-moba/$path"); fi ;;
    esac
done <<< "$manifest"
tar "${args[@]}"
echo "== 3/3 build (a few minutes)"
cd "$GAME"
export CXX="$(brew --prefix llvm)/bin/clang++"
export LDFLAGS="-L$(brew --prefix llvm)/lib/c++ -Wl,-rpath,$(brew --prefix llvm)/lib/c++"
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
echo
echo "Done: $(bash install/version.sh --line). Start: $GAME/build/elemental_moba"
echo "Public server: Multiplayer -> Direct connect -> $(cat "$GAME/SERVER.txt")"
