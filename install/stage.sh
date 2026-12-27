#!/usr/bin/env bash
# [U-593] Puts one ready game folder together (for the installers made in .github/workflows/build.yml):
#   bash install/stage.sh <build folder> <out folder> [--linux]   programs + game files + VERSION.txt
#                                                                  --linux: + install.sh, the launcher, icons, menu entry
#   bash install/stage.sh --programs                                the programs every installer carries
set -euo pipefail
PROGRAMS=(elemental_moba em_server em_champion_maker em_map_maker em_item_maker em_loadout_maker em_unit_maker em_voice)
OPTIONAL=(em_face)  # [U-635] built only where ONNX Runtime is found: carried when it is there (the game says when it is not)
if [ "${1:-}" = "--programs" ]; then echo "${PROGRAMS[@]}"; exit 0; fi
if [ "${1:-}" = "--optional" ]; then echo "${OPTIONAL[@]}"; exit 0; fi
SRC="$(cd "$(dirname "$0")/.." && pwd)"
BUILD="$(cd "${1:?usage: stage.sh <build folder> <out folder> [--linux]}" && pwd)"
OUT="${2:?usage: stage.sh <build folder> <out folder> [--linux]}"
mkdir -p "$OUT"
if [ -e "$OUT/versions/own_games" ]; then
    echo "Choose a clean package destination. Private games exist in $OUT." >&2
    exit 1
fi
# [U-785] Later steps archive the whole stage. Never mix it with an old
# installation, even when staging Windows or macOS into a reused directory.
for dir in custom_champions custom_maps resourcepacks; do
    if [ -e "$OUT/$dir" ] || [ -L "$OUT/$dir" ]; then
        echo "Use a fresh staging directory ($OUT/$dir already exists)" >&2
        exit 1
    fi
done
for p in "${PROGRAMS[@]}"; do
    if [ -f "$BUILD/$p.exe" ]; then cp "$BUILD/$p.exe" "$OUT/"; else cp "$BUILD/$p" "$OUT/"; fi
done
for p in "${OPTIONAL[@]}"; do
    if [ -f "$BUILD/$p.exe" ]; then cp "$BUILD/$p.exe" "$OUT/"; elif [ -f "$BUILD/$p" ]; then cp "$BUILD/$p" "$OUT/"; else echo "(no $p in this build)"; fi
done
payload=()
while IFS= read -r f; do
    case "$f" in '' | '#'*) continue ;; esac
    case "$f" in
        custom_champions/*|custom_maps/*)
            if [ ! -f "$SRC/$f" ] || [ -L "$SRC/$f" ] || [ -L "$SRC/${f%%/*}" ]; then
                echo "Missing or non-regular default: $f" >&2
                exit 1
            fi ;;
    esac
    payload+=("$f")
done < "$SRC/install/game-files.txt"
# A local checkout may also have private models inside an otherwise public
# resource pack. Use tracked paths only, including for the map and champion
# seeds. A distribution source tarball already contains its exported files.
if [ -e "$SRC/.git" ]; then
    git -C "$SRC" ls-files -z --error-unmatch -- "${payload[@]}" ':(exclude)versions/own_games/**' |
        tar -C "$SRC" -cf - --null -T - | tar -C "$OUT" -xf -
else
    for f in "${payload[@]}"; do
        if [ "$f" = versions ]; then
            mkdir -p "$OUT/versions"
            for item in "$SRC"/versions/*; do
                [ -e "$item" ] || continue
                [ "$(basename "$item")" = own_games ] || cp -R "$item" "$OUT/versions/"
            done
            continue
        fi
        dest="$OUT/$(dirname "$f")"
        mkdir -p "$dest"
        cp -R "$SRC/$f" "$dest/"
    done
fi
cp "$SRC/install/game-files.txt" "$OUT/"
bash "$SRC/install/version.sh" --line > "$OUT/VERSION.txt"
if [ "${3:-}" = "--linux" ]; then
    cp "$SRC/install/linux.sh" "$OUT/install.sh"
    mkdir -p "$OUT/install/icons" "$OUT/install/linux"
    cp "$SRC/install/launcher.sh" "$OUT/install/"
    cp "$SRC/install/launcher.sh" "$OUT/elemental-moba"  # also runs straight from the unpacked folder
    cp "$SRC"/install/icons/*.png "$OUT/install/icons/"
    cp "$SRC/install/linux/elemental-moba.desktop" "$OUT/install/linux/"
fi
echo "staged $(cat "$OUT/VERSION.txt") in $OUT"
