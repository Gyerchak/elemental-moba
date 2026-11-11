#!/usr/bin/env bash
# [U-593] The ready Linux packages (made by .github/workflows/build.yml on Ubuntu):
#   bash install/linux/make_packages.sh <build folder> <out folder>
#   → elemental-moba-<version>-linux-x86_64.tar.gz   unpack, then: bash install.sh   (or run ./elemental-moba as it is)
#   → elemental-moba-<version>-x86_64.AppImage         one file, runs anywhere (only when APPIMAGETOOL=<appimagetool> is set)
# SDL3, SDL3_ttf, enet (and ONNX Runtime for em_face) go inside (lib/, found through the programs' rpath $ORIGIN/lib; needs patchelf).
set -euo pipefail
SRC="$(cd "$(dirname "$0")/../.." && pwd)"
BUILD="${1:?usage: make_packages.sh <build folder> <out folder>}"
OUT="$(mkdir -p "${2:?usage: make_packages.sh <build folder> <out folder>}" && cd "$2" && pwd)"
VERSION="$(bash "$SRC/install/version.sh" | sed -n 's/^VERSION=//p')"
NAME="elemental-moba-$VERSION-linux"
PKG="$OUT/$NAME"
bash "$SRC/install/stage.sh" "$BUILD" "$PKG" --linux
read -ra PROGRAMS <<< "$(bash "$SRC/install/stage.sh" --programs)"
for p in $(bash "$SRC/install/stage.sh" --optional); do [ -f "$PKG/$p" ] && PROGRAMS+=("$p"); done  # [U-635] em_face when built

mkdir -p "$PKG/lib"
for p in "${PROGRAMS[@]}"; do ldd "$PKG/$p"; done | awk '$1 ~ /^lib(SDL3|SDL3_ttf|enet|onnxruntime)\.so/ && $3 ~ /^\// {print $3}' | sort -u \
    | while read -r l; do cp -L "$l" "$PKG/lib/"; done
if command -v patchelf >/dev/null; then
    for p in "${PROGRAMS[@]}"; do patchelf --set-rpath '$ORIGIN/lib' "$PKG/$p"; done
    for l in "$PKG"/lib/*; do patchelf --set-rpath '$ORIGIN' "$l"; done
    for p in "${PROGRAMS[@]}"; do  # every library it needs is in lib/ or on any Linux
        if LD_LIBRARY_PATH= ldd "$PKG/$p" | grep -E '^\s*lib(SDL3|SDL3_ttf|enet|onnxruntime)\.so' | grep -v "$PKG/lib/"; then echo "$p: library not taken from lib/"; exit 1; fi
    done
else echo "WARNING: no patchelf: the programs use the system's SDL3 / enet, not lib/"; fi
ls "$PKG/lib"

tar czf "$OUT/$NAME-x86_64.tar.gz" -C "$OUT" "$NAME"
echo "made $OUT/$NAME-x86_64.tar.gz"

# the AppImage: the same folder + AppRun (the launcher), the menu entry and the icon at its top
APPDIR="$OUT/AppDir"
cp -al "$PKG" "$APPDIR"
cp "$SRC/install/launcher.sh" "$APPDIR/AppRun"
cp "$SRC/install/linux/elemental-moba.desktop" "$APPDIR/"
cp "$SRC/install/icons/256.png" "$APPDIR/elemental-moba.png"
ln -s elemental-moba.png "$APPDIR/.DirIcon"
for n in 16 32 48 64 128 256 512; do
    mkdir -p "$APPDIR/usr/share/icons/hicolor/${n}x${n}/apps"
    cp "$SRC/install/icons/$n.png" "$APPDIR/usr/share/icons/hicolor/${n}x${n}/apps/elemental-moba.png"
done
if [ -n "${APPIMAGETOOL:-}" ]; then
    ARCH=x86_64 VERSION="$VERSION" APPIMAGE_EXTRACT_AND_RUN=1 "$APPIMAGETOOL" --no-appstream "$APPDIR" "$OUT/elemental-moba-$VERSION-x86_64.AppImage"
    echo "made $OUT/elemental-moba-$VERSION-x86_64.AppImage"
else echo "no APPIMAGETOOL: AppDir only ($APPDIR)"; fi
