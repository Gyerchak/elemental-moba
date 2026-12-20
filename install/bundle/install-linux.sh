#!/usr/bin/env bash
# Elemental MOBA — install from this folder (pendrive) on Linux, like any game: a menu entry with the icon, a desktop
# shortcut (it asks), an uninstaller. [U-593]
#     bash install-linux.sh [--desktop | --no-desktop] [--system]     (all options: bash install-linux.sh --help)
# Uses the ready package from this folder (nothing to build); without it (or not on x86-64) it builds the source.
# An older copy is updated in place: your settings, replays and own champions stay.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
WORK="${XDG_CACHE_HOME:-$HOME/.cache}/elemental-moba-install"
mkdir -p "$WORK"
shopt -s nullglob
packages=("$HERE"/elemental-moba-*-linux-x86_64.tar.gz)
PKG=""
if (("${#packages[@]}")); then
    IFS= read -r -d '' PKG < <(printf '%s\0' "${packages[@]}" | LC_ALL=C sort -zVr)
fi
if [ -n "$PKG" ] && [ "$(uname -m)" = x86_64 ]; then
    echo "== ready package: $(basename "$PKG")"
    tar xzf "$PKG" -C "$WORK"
    DIR="$WORK/$(basename "$PKG" -x86_64.tar.gz)"
    SCRIPT="$DIR/install.sh"
else
    echo "== no ready package for this computer here: building the source (a few minutes)"
    tar xzf "$HERE/elemental-moba-source.tar.gz" -C "$WORK"
    DIR="$WORK/elemental-moba/install"
    SCRIPT="$DIR/linux.sh"
fi
bash "$SCRIPT" "$@"
if [ "$SCRIPT" = "$DIR/install.sh" ]; then  # the unpacked package is not needed any more (a source copy stays: its build is reused)
    gio trash "$DIR" 2>/dev/null || rm -rf "$DIR"
fi
