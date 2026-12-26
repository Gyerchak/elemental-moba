#!/usr/bin/env bash
# Exercise distro package managers in disposable images on GitHub runners.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
cd "${2:?path to downloaded native packages}"
case "${1:?distribution}" in
    ubuntu|debian)
        if [[ $1 == ubuntu ]]; then base=ubuntu:24.04; else base=debian:13-slim; fi
        packages=(*.deb)
        command='apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends /tmp/game.deb'
        name=game.deb ;;
    fedora)
        base=fedora:43
        packages=(*.rpm)
        command='dnf -y --setopt=install_weak_deps=False install /tmp/game.rpm'
        name=game.rpm ;;
    arch)
        base=archlinux:base
        packages=(*.pkg.tar.zst)
        command='pacman -Syu --noconfirm && pacman -U --noconfirm /tmp/game.pkg.tar.zst'
        name=game.pkg.tar.zst ;;
    *) echo "Unsupported test platform: $1" >&2; exit 2 ;;
esac
[[ ${#packages[@]} == 1 && -s ${packages[0]} ]]
image="elemental-moba-check-$1"
docker build -t "$image" -f - . <<EOF
FROM $base
RUN --mount=type=bind,source=${packages[0]},target=/tmp/$name $command
ENV HOME=/tmp XDG_DATA_HOME=/tmp
USER 65534:65534
EOF
docker run -i --rm --network none "$image" bash -s -- /usr/lib/elemental-moba /usr/bin/elemental-moba < "$here/smoke.sh"
