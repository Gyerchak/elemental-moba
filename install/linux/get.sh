#!/usr/bin/env bash
# The published copy contains the version, repository URL and SHA-256 values.
# Fetch release files only. No compiler, source checkout or GitHub login needed.
set -euo pipefail
version='@VERSION@'
base='@BASE@'
cache="${XDG_CACHE_HOME:-$HOME/.cache}/elemental-moba/$version"
case ${1:-} in
    arch|ubuntu|debian|fedora|container|server|appimage|portable) mode=$1; shift ;;
    *) echo "Usage: bash elemental-moba-linux.sh arch|ubuntu|debian|fedora|container|server|appimage|portable" >&2; exit 2 ;;
esac
[[ $version =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] || { echo "Use the helper from GitHub Releases." >&2; exit 1; }
(( EUID != 0 )) || { echo "Run without sudo. Only the package manager needs administrator access." >&2; exit 1; }
mkdir -p "$cache"
cd "$cache"
fetch() {
    local file=$1 digest
    case $file in
        # @HASHES@
        *) echo "Unknown release file: $file" >&2; exit 1 ;;
    esac
    if [[ -f $file ]] && sha256sum --check --status <<< "$digest  $file"; then return; fi
    echo "Downloading $file"
    curl --proto '=https' --proto-redir '=https' -fL --retry 3 "$base/$file" -o "$file.part"
    sha256sum --check <<< "$digest  $file.part"
    mv -f "$file.part" "$file"
}
case $mode in
    arch) file=elemental-moba-$version-1-x86_64.pkg.tar.zst; manager=(pacman -U) ;;
    ubuntu|debian) file=elemental-moba_${version}-1_amd64.deb; manager=(apt install) ;;
    fedora) file=elemental-moba-$version-1.x86_64.rpm; manager=(dnf install) ;;
    container|server)
        runner=elemental-moba-container.sh
        image=elemental-moba-$version-container-linux-x86_64.tar.gz
        fetch "$runner"
        fetch "$image"
        mode=${mode/container/client}
        exec bash "./$runner" "$image" "$mode" "$@" ;;
    appimage)
        file=elemental-moba-$version-x86_64.AppImage
        fetch "$file"
        chmod u+x "$file"
        exec "./$file" "$@" ;;
    portable)
        file=elemental-moba-$version-linux-x86_64.tar.gz
        fetch "$file"
        tar -xzf "$file"
        exec bash "elemental-moba-$version-linux/install.sh" "$@" ;;
esac
fetch "$file"
sudo "${manager[@]}" "./$file"
echo "Start the game from your applications menu or run elemental-moba."
