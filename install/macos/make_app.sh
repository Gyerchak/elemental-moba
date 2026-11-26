#!/usr/bin/env bash
# [U-593] "Elemental MOBA.app" and its .dmg (made by .github/workflows/build.yml on a Mac with Homebrew + dylibbundler):
#   bash install/macos/make_app.sh <build folder> <out folder>   → <out>/elemental-moba-<version>-macos.dmg
# Inside the app: Contents/MacOS = the launcher (install/launcher.sh) + the programs, Contents/Frameworks = the
# Homebrew libraries (relinked), Contents/Resources = the game files and the icon. Not signed by Apple: ad-hoc only.
set -euo pipefail
SRC="$(cd "$(dirname "$0")/../.." && pwd)"
BUILD="${1:?usage: make_app.sh <build folder> <out folder>}"
OUT="$(mkdir -p "${2:?usage: make_app.sh <build folder> <out folder>}" && cd "$2" && pwd)"
VERSION="$(bash "$SRC/install/version.sh" | sed -n 's/^VERSION=//p')"
VERSION_LINE="$(bash "$SRC/install/version.sh" --line)"
MIN_MACOS="$(sw_vers -productVersion | cut -d. -f1).0"  # Homebrew's libraries are built for this Mac's system
read -ra PROGRAMS <<< "$(bash "$SRC/install/stage.sh" --programs)"
for p in $(bash "$SRC/install/stage.sh" --optional); do [ -f "$BUILD/$p" ] && PROGRAMS+=("$p"); done  # [U-635] em_face when built

DMG_DIR="$OUT/dmg"
APP="$DMG_DIR/Elemental MOBA.app"
C="$APP/Contents"
bash "$SRC/install/stage.sh" "$BUILD" "$C/Resources"
mkdir -p "$C/MacOS" "$C/Frameworks"
for p in "${PROGRAMS[@]}"; do
    mv "$C/Resources/$p" "$C/MacOS/"
    ln -s "../MacOS/$p" "$C/Resources/$p"  # the game looks for its other programs in its base folder (= Resources)
done
cp "$SRC/install/launcher.sh" "$C/MacOS/elemental-moba"
chmod 755 "$C/MacOS/elemental-moba"
cp "$SRC/install/icons/elemental-moba.icns" "$C/Resources/"
sed -e "s|@VERSION@|$VERSION|g" -e "s|@VERSION_LINE@|$VERSION_LINE|g" -e "s|@MIN_MACOS@|$MIN_MACOS|g" "$SRC/install/macos/Info.plist" > "$C/Info.plist"
plutil -lint "$C/Info.plist"

# the Homebrew libraries go inside the app; nothing may still point into Homebrew
args=()
for p in "${PROGRAMS[@]}"; do args+=(-x "$C/MacOS/$p"); done
dylibbundler -od -b "${args[@]}" -d "$C/Frameworks/" -p "@executable_path/../Frameworks/" \
    -s "$(brew --prefix llvm)/lib/c++" -s "$(brew --prefix llvm)/lib" -s "$(brew --prefix)/lib"
for p in "${PROGRAMS[@]}"; do
    # (no Homebrew path left is fine: grep finding nothing must not stop the script under set -e / pipefail)
    otool -l "$C/MacOS/$p" | awk '/cmd LC_RPATH/ {getline; getline; print $2}' | { grep -E '^/(opt/homebrew|usr/local)' || true; } \
        | while read -r r; do install_name_tool -delete_rpath "$r" "$C/MacOS/$p"; done
done
if for f in "${PROGRAMS[@]/#/$C/MacOS/}" "$C"/Frameworks/*; do otool -L "$f"; done | grep -E '/(opt/homebrew|usr/local)/'; then
    echo "Still linked to Homebrew (above)"; exit 1
fi

# Apple Silicon runs only signed code: an ad-hoc signature (no Apple account) for every part, then the app
xattr -cr "$APP"
codesign --force --sign - "$C"/Frameworks/*
for p in "${PROGRAMS[@]}"; do codesign --force --sign - "$C/MacOS/$p"; done
codesign --force --sign - "$APP"
codesign --verify --verbose "$APP"

# the .dmg: the app, a link to Applications (drag it there) and how to open it the first time
ln -s /Applications "$DMG_DIR/Applications"
sed "s|@MIN_MACOS@|$MIN_MACOS|g" "$SRC/install/macos/README.txt" > "$DMG_DIR/How to open.txt"
DMG="$OUT/elemental-moba-$VERSION-macos.dmg"
for try in 1 2 3; do  # hdiutil sometimes finds the disk busy on CI machines
    hdiutil create -volname "Elemental MOBA" -srcfolder "$DMG_DIR" -ov -format UDZO "$DMG" && break
    [ "$try" = 3 ] && exit 1
    sleep 10
done
echo "made $DMG ($VERSION_LINE)"
