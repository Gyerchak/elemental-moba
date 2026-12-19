#!/usr/bin/env bash
# [U-771] The iPhone / iPad app, unsigned (docs/MOBILE.md says how to sign and install it; made by .github/workflows/build.yml,
# the job ios):   bash install/ios/make_ipa.sh <deps folder> <out folder>   → <out>/elemental-moba-<version>-unsigned.ipa
# <deps folder>: the sources of SDL, SDL_ttf (with its submodules) and enet. Needs a Mac with Xcode, cmake, ninja, python3,
# and the Metal shaders made first (python3 tools/build_shaders.py --msl --ios; without them the 3D view is off).
set -euo pipefail
SRC="$(cd "$(dirname "$0")/../.." && pwd)"
DEPS="$(cd "${1:?usage: make_ipa.sh <deps folder> <out folder>}" && pwd)"
OUT="$(mkdir -p "${2:?usage: make_ipa.sh <deps folder> <out folder>}" && cd "$2" && pwd)"
VERSION="$(bash "$SRC/install/version.sh" | sed -n 's/^VERSION=//p')"
VERSION_LINE="$(bash "$SRC/install/version.sh" --line)"
MIN_IOS=17.0

# 1. the game for 64-bit iPhones and iPads (SDL, SDL_ttf and enet built into it)
cmake -S "$SRC" -B "$OUT/ios-build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_ARCHITECTURES=arm64 \
    -DCMAKE_OSX_DEPLOYMENT_TARGET="$MIN_IOS" -DCMAKE_POLICY_VERSION_MINIMUM=3.5 -DEM_DEPS_DIR="$DEPS"
cmake --build "$OUT/ios-build" --target elemental_moba

# 2. the app: the program, Info.plist, the icons, the game files (install/mobile_data.py)
APP="$OUT/Payload/elemental_moba.app"
mkdir -p "$OUT/Payload"
cp -R "$OUT/ios-build/elemental_moba.app" "$OUT/Payload/"
sed -e "s|@VERSION@|$VERSION|g" -e "s|@VERSION_LINE@|$VERSION_LINE|g" -e "s|@MIN_IOS@|$MIN_IOS|g" "$SRC/install/ios/Info.plist" > "$APP/Info.plist"
plutil -lint "$APP/Info.plist"
for i in AppIcon60x60@2x:120 AppIcon60x60@3x:180 AppIcon76x76@2x:152; do
    sips -z "${i##*:}" "${i##*:}" "$SRC/install/icons/256.png" --out "$APP/${i%%:*}.png" >/dev/null
done
python3 "$SRC/install/mobile_data.py" "$APP"

# 3. the .ipa (a zip of Payload/): Sideloadly, AltStore or your own certificate signs it
(cd "$OUT" && zip -qry "elemental-moba-$VERSION-unsigned.ipa" Payload)
python3 "$SRC/install/mobile_data.py" --verify "$OUT/elemental-moba-$VERSION-unsigned.ipa"
echo "made $OUT/elemental-moba-$VERSION-unsigned.ipa"
