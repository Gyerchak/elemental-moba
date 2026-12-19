#!/usr/bin/env bash
# [U-771] The Android APK (docs/MOBILE.md; made by .github/workflows/build.yml, the job android):
#   bash install/android/make_apk.sh <deps folder> <out folder>   → <out>/elemental-moba-<version>-android.apk
# <deps folder>: the sources of SDL (its android-project template too), SDL_ttf (with its submodules) and enet.
# Needs the Android SDK (ANDROID_HOME) and NDK r28 or newer (ANDROID_NDK_HOME, or the CI's ANDROID_NDK_LATEST_HOME), Java 17,
# cmake, ninja, python3. A release key in EM_KEYSTORE (+ EM_KEYSTORE_PASS, EM_KEY_ALIAS, EM_KEY_PASS) signs the APK; without
# it Android's debug key does.
set -euo pipefail
SRC="$(cd "$(dirname "$0")/../.." && pwd)"
DEPS="$(cd "${1:?usage: make_apk.sh <deps folder> <out folder>}" && pwd)"
OUT="$(mkdir -p "${2:?usage: make_apk.sh <deps folder> <out folder>}" && cd "$2" && pwd)"
NDK="${ANDROID_NDK_HOME:-${ANDROID_NDK_LATEST_HOME:?no Android NDK: set ANDROID_NDK_HOME}}"
VERSION="$(bash "$SRC/install/version.sh" | sed -n 's/^VERSION=//p')"
WORK="$OUT/android"

# 1. the game (libmain.so) and SDL (libSDL3.so) for 64-bit ARM phones (16 KB pages too)
cmake -S "$SRC" -B "$WORK/build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE="$NDK/build/cmake/android.toolchain.cmake" \
    -DCMAKE_CXX_SCAN_FOR_MODULES=OFF -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-26 -DANDROID_STL=c++_static -DANDROID_SUPPORT_FLEXIBLE_PAGE_SIZES=ON \
    -DCMAKE_POLICY_VERSION_MINIMUM=3.5 -DEM_DEPS_DIR="$DEPS"
cmake --build "$WORK/build" --target elemental_moba
mkdir -p "$WORK/app/libs/arm64-v8a"
for l in libmain.so libSDL3.so; do
    "$NDK"/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-strip --strip-unneeded -o "$WORK/app/libs/arm64-v8a/$l" "$WORK/build/lib/$l"
done

# 2. the Gradle project: SDL's template (its Gradle files and wrapper, SDL's Java part) + install/android/app + the icons
T="$DEPS/SDL/android-project"
for f in build.gradle settings.gradle gradle.properties gradlew gradle; do
    if [ -e "$T/$f" ]; then cp -R "$T/$f" "$WORK/"; fi
done
mkdir -p "$WORK/app/src/main"
cp -R "$T/app/src/main/java" "$WORK/app/src/main/"
cp -R "$SRC/install/android/app/." "$WORK/app/"
for d in mdpi:48 hdpi:128 xhdpi:128 xxhdpi:256 xxxhdpi:256; do
    mkdir -p "$WORK/app/src/main/res/mipmap-${d%%:*}"
    cp "$SRC/install/icons/${d##*:}.png" "$WORK/app/src/main/res/mipmap-${d%%:*}/ic_launcher.png"
done
echo "sdk.dir=${ANDROID_HOME:-${ANDROID_SDK_ROOT:?no Android SDK: set ANDROID_HOME}}" > "$WORK/local.properties"

# 3. the game files (the APK's assets; the game copies them out at its first start)
python3 "$SRC/install/mobile_data.py" "$WORK/data"

# 4. the APK
chmod +x "$WORK/gradlew"
(cd "$WORK" && ./gradlew --no-daemon assembleRelease -PemData="$WORK/data" -PemVersionName="$VERSION" \
    -PemVersionCode="$(git -C "$SRC" rev-list --count HEAD)")
cp "$WORK/app/build/outputs/apk/release/app-release.apk" "$OUT/elemental-moba-$VERSION-android.apk"
python3 "$SRC/install/mobile_data.py" --verify "$OUT/elemental-moba-$VERSION-android.apk"
echo "made $OUT/elemental-moba-$VERSION-android.apk"
