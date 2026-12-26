#!/usr/bin/env bash
# Elemental MOBA — install on Linux, like any game: an app in the menu with its icon, a desktop shortcut if you want
# one, an uninstaller. [U-593]
#   bash install.sh                  inside the ready Linux package (elemental-moba-linux-x86_64.tar.gz): nothing to build
#   bash install/linux.sh            inside a copy of the source: builds it first (installs the build tools if missing)
#   curl -fsSL https://raw.githubusercontent.com/Gyerchak/elemental-moba/main/install/linux.sh | bash
#                                    gets the source into ~/elemental-moba, builds it, installs it
# Options:
#   --desktop / --no-desktop   put a shortcut on the desktop, or not (without either: asks; no terminal: yes)
#   --system                   for every user: /opt/elemental-moba (asks for your password); default: only you,
#                              ~/.local/share/elemental-moba
#   --prefix DIR               install into DIR instead
#   --no-deps                  do not install build tools (source copies only)
# Installing again updates the game: your settings, replays and own champions stay.
# Uninstall: <install folder>/uninstall.sh   (or: bash install/linux.sh --uninstall [--system])
set -euo pipefail

DESKTOP_LINK="" SYSTEM=0 PREFIX="" DEPS=1 UNINSTALL=0
while [ $# -gt 0 ]; do
    case "$1" in
        --desktop) DESKTOP_LINK=1 ;;
        --no-desktop) DESKTOP_LINK=0 ;;
        --system) SYSTEM=1 ;;
        --prefix) PREFIX="${2:?--prefix needs a folder}"; shift ;;
        --no-deps) DEPS=0 ;;
        --uninstall) UNINSTALL=1 ;;
        -h | --help) sed -n '2,15p' "$0"; exit 0 ;;
        *) echo "Unknown option: $1 (see --help)"; exit 1 ;;
    esac
    shift
done

SUDO=""
if [ "$SYSTEM" = 1 ]; then
    PREFIX="${PREFIX:-/opt/elemental-moba}" SHARE=/usr/share BINDIR=/usr/local/bin
    [ "$(id -u)" = 0 ] || SUDO=sudo
else
    PREFIX="${PREFIX:-${XDG_DATA_HOME:-$HOME/.local/share}/elemental-moba}" SHARE="${XDG_DATA_HOME:-$HOME/.local/share}" BINDIR="$HOME/.local/bin"
fi
if [ "$UNINSTALL" = 1 ]; then
    [ -x "$PREFIX/uninstall.sh" ] || { echo "Not installed in $PREFIX"; exit 1; }
    exec $SUDO "$PREFIX/uninstall.sh"
fi
PROGRAMS=(elemental_moba em_server em_champion_maker em_map_maker em_item_maker em_loadout_maker em_unit_maker em_voice)

# ---- 1. what to install: a ready package (programs next to this script) or a source copy (build it) ----
SELF_DIR="$(cd "$(dirname "${BASH_SOURCE[0]:-$0}")" 2>/dev/null && pwd || echo .)"
if [ -x "$SELF_DIR/elemental_moba" ] && [ -f "$SELF_DIR/game-files.txt" ]; then
    FROM="$SELF_DIR" BUILT="$SELF_DIR"
    echo "== 1/4 ready package: nothing to build"
else
    if [ -f "$SELF_DIR/../CMakeLists.txt" ] && grep -q elemental "$SELF_DIR/../CMakeLists.txt"; then FROM="$(cd "$SELF_DIR/.." && pwd)"
    else  # started alone (curl | bash): get the source
        FROM="$HOME/elemental-moba"
        command -v git >/dev/null || { echo "Install git first."; exit 1; }
        if [ -d "$FROM/.git" ]; then git -C "$FROM" pull --ff-only; else git clone https://github.com/Gyerchak/elemental-moba.git "$FROM"; fi
    fi
    echo "== 1/4 build tools and build ($FROM)"
    if [ "$DEPS" = 1 ] && ! { command -v cmake && command -v ninja && command -v c++ && pkg-config --exists sdl3 sdl3-ttf libenet; } >/dev/null 2>&1; then
        if command -v pacman >/dev/null; then sudo pacman -S --needed cmake ninja clang pkgconf sdl3 sdl3_ttf enet
        elif command -v apt-get >/dev/null; then sudo apt-get update && sudo apt-get install -y cmake ninja-build clang pkg-config libsdl3-dev libsdl3-ttf-dev libenet-dev
        elif command -v dnf >/dev/null; then sudo dnf install -y cmake ninja-build clang pkgconf SDL3-devel SDL3_ttf-devel enet-devel
        elif command -v zypper >/dev/null; then sudo zypper install -y cmake ninja clang pkgconf SDL3-devel SDL3_ttf-devel enet-devel
        else echo "Unknown package manager: install cmake, ninja, a C++23 compiler, SDL3, SDL3_ttf and enet yourself."; fi
    fi
    cmake -S "$FROM" -B "$FROM/build" -G Ninja -DCMAKE_BUILD_TYPE=Release
    cmake --build "$FROM/build" --target "${PROGRAMS[@]}"
    BUILT="$FROM/build"
fi
if [ -f "$FROM/VERSION.txt" ]; then VERSION_LINE="$(cat "$FROM/VERSION.txt")"; else VERSION_LINE="$(bash "$FROM/install/version.sh" --line)"; fi
LIST="$FROM/game-files.txt"
[ -f "$LIST" ] || LIST="$FROM/install/game-files.txt"
ASSETS="$FROM/install"  # launcher, icons, .desktop (a ready package has them under install/ too)

# ---- 2. where, and the desktop shortcut ----
echo
echo "   $VERSION_LINE"
echo "   into: $PREFIX"
DESKTOP_DIR="$(xdg-user-dir DESKTOP 2>/dev/null || echo "$HOME/Desktop")"
[ "$DESKTOP_DIR" != "$HOME" ] || DESKTOP_DIR="$HOME/Desktop"  # xdg-user-dir answers $HOME when there is no desktop folder
if [ -z "$DESKTOP_LINK" ]; then
    if [ -t 0 ] || { [ -r /dev/tty ] && : < /dev/tty; } 2>/dev/null; then
        read -r -p "   Put a shortcut on the desktop? [Y/n] " a < /dev/tty || a=""
        case "$a" in [nN]*) DESKTOP_LINK=0 ;; *) DESKTOP_LINK=1 ;; esac
    else DESKTOP_LINK=1; fi
fi

# ---- 3. copy (an older copy is updated in place; files the game made itself stay) ----
echo "== 2/4 game files"
$SUDO mkdir -p "$PREFIX"
MANIFEST=()  # what the installer put there: the uninstaller removes exactly that
for p in "${PROGRAMS[@]}" em_face; do
    [ -x "$BUILT/$p" ] || continue
    $SUDO install -m 755 "$BUILT/$p" "$PREFIX/$p"
    MANIFEST+=("$p")
done
[ -x "$PREFIX/elemental_moba" ] || { echo "The game program is missing (did the build work?)"; exit 1; }
FILES=()
while IFS= read -r f; do
    case "$f" in '' | '#'*) continue ;; esac
    case "$f" in
        custom_champions/*|custom_maps/*)
            if [ ! -f "$FROM/$f" ] || [ -L "$FROM/$f" ] || [ -L "$FROM/${f%%/*}" ]; then
                echo "Missing or non-regular default: $f" >&2
                exit 1
            fi ;;
    esac
    [ -e "$FROM/$f" ] && FILES+=("$f")
done < "$LIST"
[ -d "$FROM/lib" ] && [ "$BUILT" = "$FROM" ] && FILES+=(lib)  # the libraries of a ready package
for f in "${FILES[@]}"; do
    dest="$PREFIX/$(dirname "$f")"
    $SUDO mkdir -p "$dest"
    case "$f" in
        custom_champions/*.champ|custom_maps/*.emap)
            # The first copy belongs to the player, also on ordinary uninstall.
            if [ ! -e "$PREFIX/$f" ] && [ ! -L "$PREFIX/$f" ]; then
                $SUDO cp "$FROM/$f" "$PREFIX/$f"
            fi
            continue ;;
    esac
    $SUDO cp -Rf "$FROM/$f" "$dest/"
    mapfile -t -O "${#MANIFEST[@]}" MANIFEST < <(cd "$FROM" && find "$f" -type f -o -type l)
done
echo "$VERSION_LINE" | $SUDO tee "$PREFIX/VERSION.txt" > /dev/null
$SUDO cp -f "$LIST" "$PREFIX/game-files.txt"
$SUDO install -m 755 "$ASSETS/launcher.sh" "$PREFIX/elemental-moba"
OLD="$HOME/elemental-moba"  # the game used to run from its source folder: bring its settings and replays along once
if [ "$SYSTEM" = 0 ] && [ "$OLD" != "$PREFIX" ] && [ -f "$OLD/settings.cfg" ] && [ ! -f "$PREFIX/settings.cfg" ]; then
    cp "$OLD/settings.cfg" "$PREFIX/"
    [ -d "$OLD/replays" ] && cp -Rn "$OLD/replays" "$PREFIX/"
    echo "   settings and replays brought over from $OLD"
fi

# ---- 4. menu entry, icon, desktop shortcut, command, uninstaller ----
echo "== 3/4 menu entry and icon"
ICONS=()
for n in 16 22 24 32 48 64 128 256 512; do
    d="$SHARE/icons/hicolor/${n}x${n}/apps"
    $SUDO mkdir -p "$d"
    $SUDO cp -f "$ASSETS/icons/$n.png" "$d/elemental-moba.png"
    ICONS+=("$d/elemental-moba.png")
done
APPS="$SHARE/applications"
$SUDO mkdir -p "$APPS"
sed "s|^Exec=elemental-moba|Exec=\"$PREFIX/elemental-moba\"|" "$ASSETS/linux/elemental-moba.desktop" | $SUDO tee "$APPS/elemental-moba.desktop" > /dev/null
$SUDO mkdir -p "$BINDIR"
$SUDO ln -sfn "$PREFIX/elemental-moba" "$BINDIR/elemental-moba"
SHORTCUT=""
if [ "$DESKTOP_LINK" = 1 ]; then
    mkdir -p "$DESKTOP_DIR"
    SHORTCUT="$DESKTOP_DIR/elemental-moba.desktop"
    cp -f "$APPS/elemental-moba.desktop" "$SHORTCUT"
    chmod +x "$SHORTCUT"
    command -v gio >/dev/null && gio set "$SHORTCUT" metadata::trusted true 2>/dev/null || true  # GNOME: start it without asking
elif grep -qs "^Exec=\"$PREFIX/elemental-moba\"" "$DESKTOP_DIR/elemental-moba.desktop"; then  # no shortcut now: remove ours
    gio trash -f "$DESKTOP_DIR/elemental-moba.desktop" 2>/dev/null || rm -f "$DESKTOP_DIR/elemental-moba.desktop"
fi
command -v update-desktop-database >/dev/null && $SUDO update-desktop-database -q "$APPS" 2>/dev/null || true
# the system icon cache only: a cache in your home folder would hide icons of apps installed later
[ "$SYSTEM" = 0 ] || ! command -v gtk-update-icon-cache >/dev/null || $SUDO gtk-update-icon-cache -q "$SHARE/icons/hicolor" 2>/dev/null || true

echo "== 4/4 uninstaller"
# with what an older version put there: the uninstaller removes that too
{ printf '%s\n' "${MANIFEST[@]}"; cat "$PREFIX/.installed-files" 2>/dev/null || true; } |
    sed -E '/^custom_champions\/.*\.champ$/d; /^custom_maps\/.*\.emap$/d' |
    sort -u | $SUDO tee "$PREFIX/.installed-files.new" > /dev/null
$SUDO mv -f "$PREFIX/.installed-files.new" "$PREFIX/.installed-files"
{
    echo '#!/usr/bin/env bash'
    echo "# Elemental MOBA — uninstall. Removes the programs, the game's own files, the menu entry, the icons and the"
    echo "# shortcut. What the game made itself (settings, replays, own champions) stays in $PREFIX; --all removes it too."
    echo "#   $PREFIX/uninstall.sh [--all] [--dry-run]"
    echo 'set -euo pipefail'
    echo 'ALL=0 DRY=0; for a in "$@"; do case "$a" in --all) ALL=1 ;; --dry-run) DRY=1 ;; esac; done'
    echo 'del() { if [ "$DRY" = 1 ]; then printf "would remove: %s\n" "$@"; else gio trash -f "$@" 2>/dev/null || rm -rf "$@"; fi; }'
    printf 'PREFIX=%q\n' "$PREFIX"
    printf 'del %q %q' "$APPS/elemental-moba.desktop" "$BINDIR/elemental-moba"
    for i in "${ICONS[@]}"; do printf ' %q' "$i"; done
    [ -n "$SHORTCUT" ] && printf ' %q' "$SHORTCUT"
    echo
    echo 'if [ "$ALL" = 1 ]; then del "$PREFIX"; echo "Elemental MOBA removed, with your own files."; exit 0; fi'
    echo 'files=(); while IFS= read -r f; do [ -n "$f" ] && files+=("$PREFIX/$f"); done < "$PREFIX/.installed-files"'
    echo '[ ${#files[@]} -eq 0 ] || del "${files[@]}"'
    echo 'del "$PREFIX/elemental-moba" "$PREFIX/VERSION.txt" "$PREFIX/game-files.txt" "$PREFIX/.installed-files" "$PREFIX/uninstall.sh"'
    echo '[ "$DRY" = 1 ] || find "$PREFIX" -depth -type d -empty -delete 2>/dev/null || true'
    echo 'if [ -d "$PREFIX" ]; then echo "Elemental MOBA removed. Your own files (settings, replays, own champions) stay in $PREFIX"; else echo "Elemental MOBA removed."; fi'
} | $SUDO tee "$PREFIX/uninstall.sh" > /dev/null
$SUDO chmod 755 "$PREFIX/uninstall.sh"

echo
echo "Done: $VERSION_LINE"
echo "Start: the application menu (Games → Elemental MOBA)$([ -n "$SHORTCUT" ] && echo ", the desktop icon"), or: $PREFIX/elemental-moba"
echo "The server and the makers: right-click the menu entry, or: elemental-moba --app=em_server"
echo "Public server: Multiplayer → Direct connect → $(cat "$PREFIX/SERVER.txt" 2>/dev/null || echo '(see SERVER.txt)')"
echo "All players need the same version (protocol); the game tells you when it differs."
echo "Uninstall: $PREFIX/uninstall.sh"
