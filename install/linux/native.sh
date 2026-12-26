#!/usr/bin/env bash
# Package the fresh Linux staging directory published by make_packages.sh.
# Ubuntu runner: dpkg, rpm, libarchive-tools, zstd. No root or target distro needed.
set -euo pipefail
umask 022
here=$(cd "$(dirname "$0")" && pwd)
stage=$(cd "${1:?usage: native.sh <staged-folder> <output-dir>}" && pwd -P)
out=$(mkdir -p "${2:?missing output directory}" && cd "$2" && pwd -P)
read -r _ _ version _ < "$stage/VERSION.txt"
[[ $version =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] || { echo "Invalid VERSION.txt" >&2; exit 1; }

# Keep all build intermediates in the runner's temporary directory.
work=$(mktemp -d "${RUNNER_TEMP:-$out}/.native.XXXXXXXX")
root=$work/payload
game=$root/usr/lib/elemental-moba
share=$root/usr/share
mkdir -p "$game" "$root/usr/bin"
url=https://github.com/Gyerchak/elemental-moba
description="Elemental MOBA game, server and editors"
license="PolyForm-Noncommercial-1.0.0 AND CC-BY-NC-SA-4.0"

# Use the staged manifest, never the player's working directory or a whole
# portable installation. Only the shipped examples belong in user folders.
(
    cd "$stage"
    cmp game-files.txt "$here/../game-files.txt"
    read -ra programs <<< "$(bash "$here/../stage.sh" --programs)"
    for p in $(bash "$here/../stage.sh" --optional); do
        if [[ -f $p ]]; then programs+=("$p"); fi
    done
    install -m755 elemental-moba "${programs[@]}" "$game/"
    install -m644 game-files.txt VERSION.txt "$game/"
    install -Dm644 -t "$game/lib" lib/*.so*
    while IFS= read -r path; do
        case "$path" in
            ''|'#'*) continue ;;
            custom_champions/*|custom_maps/*)
                [[ -f $path && ! -L $path && ! -L ${path%%/*} ]]
                cp --parents "$path" "$game/" ;;
            custom_emotes) cp --parents custom_emotes/{README.txt,example_wave/{emote.png,sound.wav}} "$game/" ;;
            *) cp -R --parents "$path" "$game/" ;;
        esac
    done < game-files.txt
    install -Dm644 install/linux/elemental-moba.desktop "$share/applications/elemental-moba.desktop"
    for n in 16 32 48 64 128 256 512; do
        install -Dm644 "install/icons/$n.png" "$share/icons/hicolor/${n}x${n}/apps/elemental-moba.png"
    done
)
if [[ -n $(find "$game" ! -type d ! -type f -print -quit) ]]; then
    echo "Unexpected symlink or special file in staged data" >&2
    exit 1
fi
chmod -R u+rwX,go+rX,go-w "$game"
# The launcher resolves resources relative to $0, so a symlink would break it.
cat > "$root/usr/bin/elemental-moba" <<'LAUNCHER'
#!/bin/sh
umask 077
exec /usr/lib/elemental-moba/elemental-moba "$@"
LAUNCHER
chmod 755 "$root/usr/bin/elemental-moba"

arch=elemental-moba-$version-1-x86_64.pkg.tar.zst
deb=elemental-moba_${version}-1_amd64.deb
rpm=elemental-moba-$version-1.x86_64.rpm
(
    cd "$root"
    cat > .PKGINFO <<EOF
pkgname = elemental-moba
pkgbase = elemental-moba
pkgver = $version-1
pkgdesc = $description
url = $url
builddate = $(date +%s)
packager = Gyerchak <Gyerchak@users.noreply.github.com>
size = $(du -sb usr | cut -f1)
arch = x86_64
license = $license
depend = glibc>=2.39
depend = gcc-libs
depend = coreutils
depend = diffutils
depend = sh
depend = vulkan-icd-loader
depend = libx11
depend = libxkbcommon
depend = wayland
depend = liburing
EOF
    owner=(--uid 0 --gid 0 --uname root --gname root)
    bsdtar -cf - "${owner[@]}" --format=mtree \
        --options='!all,use-set,type,uid,gid,mode,time,size,sha256,link' .PKGINFO usr |
        gzip -n > .MTREE
    bsdtar -cf - "${owner[@]}" .PKGINFO .MTREE usr | zstd -q -T2 -3 > "$work/$arch"
)

# Only usr/ enters the RPM. Do not run automatic ELF processing on the
# already-patched private libraries or publish them as global provides.
rpmbuild -bb --define "_topdir $work" --define "_tmppath $work" \
    --define "game_version $version" "$here/elemental-moba.spec"

# Give dpkg a separate directory so no Arch metadata enters the package.
mkdir -p "$work/deb/DEBIAN"
mv "$root/usr" "$work/deb/"
(
    cd "$work/deb"
    mkdir -p usr/share/doc/elemental-moba
    cat usr/lib/elemental-moba/{LICENSE,LICENSE-ASSETS.txt,NOTICE.md} > usr/share/doc/elemental-moba/copyright
    cat > DEBIAN/control <<EOF
Package: elemental-moba
Version: $version-1
Section: non-free/games
Priority: optional
Architecture: amd64
Maintainer: Gyerchak <Gyerchak@users.noreply.github.com>
Installed-Size: $(du -sk usr | cut -f1)
Depends: libc6 (>= 2.39), libstdc++6, libgcc-s1, libvulkan1, libx11-6, libxkbcommon0, libwayland-client0, liburing2
Homepage: $url
Description: $description
 Includes the desktop client, dedicated server and content creation tools.
EOF
    dpkg-deb --root-owner-group --threads-max=2 -Zzstd -z3 --build . "$work/$deb"
)
mv "$work/$arch" "$work/$deb" "$work/RPMS/x86_64/$rpm" "$out/"
