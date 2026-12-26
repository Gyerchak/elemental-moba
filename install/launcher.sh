#!/bin/sh
# [U-593] Starts Elemental MOBA, or one of its programs:  elemental-moba [--app=em_server|em_champion_maker|…] [options]
# The game works in its own folder (it writes settings, replays and own champions there).
#  - installed where you can write (~/.local/share/elemental-moba, a pendrive): it runs right there;
#  - installed read-only (/opt, the AppImage, the macOS app): its files are copied once per version into your own
#    folder (Linux: ~/.local/share/elemental-moba-data, macOS: ~/Library/Application Support/Elemental MOBA) and it
#    runs there. A new version copies its files over the old ones; your own files stay.
# Used as: <install folder>/elemental-moba (Linux), AppRun (AppImage), Contents/MacOS/elemental-moba (macOS app).
set -e
BIN="$(cd "$(dirname "$0")" && pwd -P)"
GAME="$BIN"
[ -f "$GAME/game-files.txt" ] || GAME="$(cd "$BIN/../Resources" && pwd -P)"  # macOS: programs in MacOS/, files in Resources/
APP=elemental_moba
case "${1:-}" in --app=*) APP="${1#--app=}"; shift ;; esac
case "$APP" in
    elemental_moba | em_server | em_champion_maker | em_map_maker | em_item_maker | em_loadout_maker | em_unit_maker | em_voice) ;;
    *) echo "Unknown program: $APP" >&2; exit 2 ;;
esac

if [ "$(uname -s)" = Darwin ]; then USER_DIR="$HOME/Library/Application Support/Elemental MOBA"
elif [ -n "${APPIMAGE:-}" ] || [ ! -w "$GAME" ]; then USER_DIR="${XDG_DATA_HOME:-$HOME/.local/share}/elemental-moba-data"
else USER_DIR=""; fi

if [ -n "$USER_DIR" ] && ! cmp -s "$GAME/VERSION.txt" "$USER_DIR/VERSION.txt"; then
    mkdir -p "$USER_DIR"
    MSG="Preparing $(cat "$GAME/VERSION.txt") (first start of this version)…"
    echo "$MSG"
    if command -v notify-send >/dev/null 2>&1; then notify-send -i elemental-moba "Elemental MOBA" "$MSG" 2>/dev/null || true
    elif command -v osascript >/dev/null 2>&1; then osascript -e "display notification \"$MSG\" with title \"Elemental MOBA\"" 2>/dev/null || true; fi
    while IFS= read -r f; do
        case "$f" in '' | '#'*) continue ;; esac
        [ -e "$GAME/$f" ] || continue
        case "$f" in
            custom_champions/*.champ|custom_maps/*.emap)
                [ -f "$GAME/$f" ] && [ ! -L "$GAME/$f" ] || exit 1
                if [ -e "$USER_DIR/$f" ] || [ -L "$USER_DIR/$f" ]; then continue; fi ;;
            custom_champions/README.txt)
                [ -f "$GAME/$f" ] && [ ! -L "$GAME/$f" ] || exit 1 ;;
        esac
        dest="$USER_DIR/$(dirname "$f")"
        mkdir -p "$dest"
        # macOS: -c makes copy-on-write clones (instant, no extra space) when both are on one disk
        if [ "$(uname -s)" = Darwin ] && cp -Rfc "$GAME/$f" "$dest/" 2>/dev/null; then continue; fi
        cp -Rf "$GAME/$f" "$dest/"
    done < "$GAME/game-files.txt"
    chmod -R u+w "$USER_DIR"
    cp -f "$GAME/VERSION.txt" "$USER_DIR/VERSION.txt"  # last: a broken copy is done again next time
fi
cd "${USER_DIR:-$GAME}"
exec "$BIN/$APP" "$@"
