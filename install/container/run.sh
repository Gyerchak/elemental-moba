#!/usr/bin/env bash
# Start the local Linux release image. No registry or host networking required.
set -euo pipefail

usage() {
    cat <<'HELP'
Usage: bash elemental-moba-container.sh VERSION_OR_ARCHIVE [client [--audio] | server [--voice]] [-- GAME_ARGS...]
Pass a numeric version for an already loaded elemental-moba:VERSION image,
or the original elemental-moba-VERSION-container-linux-x86_64.tar.gz to load it.
ENGINE=podman (preferred) or ENGINE=docker. Run as your desktop user.
Client uses local Wayland or X11 and Mesa DRI. --audio shares the PulseAudio socket.
Server publishes UDP 7777 on all interfaces. --voice also publishes UDP 7778.
Data: ${XDG_DATA_HOME:-$HOME/.local/share}/elemental-moba-container/{client,server}
HELP
}
fail() { echo "$*" >&2; exit 1; }

case ${1:-} in
    -h|--help) usage; exit 0 ;;
    '') usage >&2; exit 2 ;;
esac
archive=
version=$1
if [[ $1 == *.tar.gz ]]; then
    archive=$1
    [[ -f $archive && -r $archive ]] || fail "Cannot read $archive"
    [[ ${archive##*/} =~ ^elemental-moba-(.+)-container-linux-x86_64\.tar\.gz$ ]] || fail "Keep the original archive name."
    version=${BASH_REMATCH[1]}
fi
[[ $version =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] || fail "Expected a release version or the original archive name."
image=elemental-moba:$version
shift
mode=client
case ${1:-} in
    client|server) mode=$1; shift ;;
esac
audio=false
voice=false
case $mode:${1:-} in
    client:--audio) audio=true; shift ;;
    server:--voice) voice=true; shift ;;
esac
case ${1:-} in
    --) shift ;;
    '') ;;
    *) usage >&2; exit 2 ;;
esac

(( EUID != 0 )) || fail "Run as your regular user without sudo."
if [[ -z ${ENGINE:-} ]]; then
    if command -v podman >/dev/null; then ENGINE=podman; else ENGINE=docker; fi
fi
[[ $ENGINE == podman || $ENGINE == docker ]] || fail "Choose ENGINE=podman or ENGINE=docker."
command -v "$ENGINE" >/dev/null || fail "Install Podman or Docker first."
args=(run --rm --pull=never --cap-drop=ALL --security-opt=no-new-privileges)
if [[ $ENGINE == podman ]]; then
    args+=(--userns=keep-id)
else
    security=$(docker info --format '{{json .SecurityOptions}}')
    if [[ $security == *rootless* || $security == *userns* ]]; then
        fail "Use rootless Podman or a local Docker Engine without UID remapping for writable bind mounts."
    fi
fi
args+=(--user "$EUID:$(id -g)")

data=${XDG_DATA_HOME:-$HOME/.local/share}/elemental-moba-container/$mode
[[ $data == /* ]] || fail "Use an absolute XDG_DATA_HOME."
mkdir -p -m 700 "$data"
if [[ $mode == server ]]; then
    args+=(-v "$data:/data:Z" -p 7777:7777/udp)
    if $voice; then args+=(-p 7778:7778/udp); fi
    set -- --app=em_server --nogui --unranked "$@" --port 7777
else
    # Never relabel the desktop's sockets. SELinux clients need access to them.
    if [[ -e /sys/fs/selinux/enforce ]]; then args+=(--security-opt=label=disable); fi
    mkdir -p -m 700 "$data/runtime"
    args+=(-v "$data:/data" -e XDG_RUNTIME_DIR=/data/runtime)
    runtime=${XDG_RUNTIME_DIR:-/run/user/$EUID}
    socket=${WAYLAND_DISPLAY:-wayland-0}
    [[ $socket == /* ]] || socket=$runtime/$socket
    if [[ -S $socket && ${SDL_VIDEO_DRIVER:-} != x11 ]]; then
        args+=(-v "$socket:/tmp/wayland:ro" -e WAYLAND_DISPLAY=/tmp/wayland -e SDL_VIDEO_DRIVER=wayland)
    elif [[ ${DISPLAY:-} =~ ^:([0-9]+)(\.[0-9]+)?$ ]]; then
        socket=/tmp/.X11-unix/X${BASH_REMATCH[1]}
        auth=${XAUTHORITY:-$HOME/.Xauthority}
        [[ -S $socket && -f $auth ]] || fail "Local X11 socket or Xauthority file missing."
        args+=(-v "$socket:$socket:ro" -v "$auth:/tmp/Xauthority:ro" -e DISPLAY
               -e XAUTHORITY=/tmp/Xauthority -e "XAUTHLOCALHOSTNAME=$(uname -n)" -e SDL_VIDEO_DRIVER=x11)
    else
        fail "No local Wayland or X11 display found."
    fi
    keep_groups=false
    for node in /dev/dri/renderD*; do
        [[ -c $node && -r $node && -w $node ]] || continue
        args+=(--device "$node:$node:rw")
        if [[ $ENGINE == docker ]]; then
            args+=(--group-add "$(stat -c %g "$node")")
        else
            keep_groups=true  # Podman uses crun to preserve render group access.
        fi
    done
    if $keep_groups; then args+=(--group-add keep-groups); fi
    if $audio; then
        [[ -S $runtime/pulse/native ]] || fail "No PulseAudio or pipewire-pulse socket found."
        args+=(-v "$runtime/pulse/native:/tmp/pulse:ro" -e PULSE_SERVER=unix:/tmp/pulse -e SDL_AUDIO_DRIVER=pulseaudio)
    fi
fi

if [[ -n $archive ]]; then "$ENGINE" load -i "$archive"; fi
exec "$ENGINE" "${args[@]}" "$image" "$@"
