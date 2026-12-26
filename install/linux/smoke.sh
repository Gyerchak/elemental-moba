#!/usr/bin/env bash
# Run inside a clean Linux container without external networking.
set -euo pipefail
game=${1:?game directory}
start=${2:?launcher}
cd "$game"
for binary in elemental_moba em_*; do
    [[ -x $binary ]]
    libs=$(ldd "./$binary")
    if grep -F 'not found' <<< "$libs"; then
        echo "$binary has unresolved libraries" >&2
        exit 1
    fi
done
[[ -f resourcepacks/avatar_legends/manifest.json && -x "$start" ]]
diff -u <(grep -E '^custom_(champions|maps)/' game-files.txt | LC_ALL=C sort) \
        <(find custom_champions custom_maps ! -type d | LC_ALL=C sort)
if [[ $start == /usr/bin/* ]]; then
    test -f /usr/share/applications/elemental-moba.desktop
    test -s /usr/share/icons/hicolor/256x256/apps/elemental-moba.png
fi

# Test the wrapper as a real non-root user. The server must read its packs
# from a writable user directory and bind UDP before it counts as started.
[[ $EUID -ne 0 ]]
"$start" --app=em_server --nogui --unranked --bind 127.0.0.1 --port 7777 &
pid=$!
trap 'kill -TERM "$pid" 2>/dev/null || true' EXIT
for ((i=0; i<120; ++i)); do
    kill -0 "$pid"
    if grep -q '0100007F:1E61 ' /proc/net/udp; then
        data="$XDG_DATA_HOME/elemental-moba-data"
        cmp VERSION.txt "$data/VERSION.txt"
        test -w "$data/resourcepacks"
        test -f "$data/tools/art/rig_transfer.py"
        while IFS= read -r path; do
            case "$path" in
                custom_champions/*.champ|custom_maps/*.emap) cmp "$path" "$data/$path" ;;
            esac
        done < game-files.txt
        echo "Server ready on loopback. $(cat VERSION.txt)"
        kill -TERM "$pid"
        wait "$pid"
        trap - EXIT
        exit 0
    fi
    sleep .25
done
echo "The installed server did not start" >&2
exit 1
