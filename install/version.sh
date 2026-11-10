#!/usr/bin/env bash
# [U-593] The version every installer shows, made from the commit (all programs of one commit play together:
# same network protocol).  bash install/version.sh          → VERSION= PROTOCOL= COMMIT= VERSION_LINE= (for CI)
#                          bash install/version.sh --line   → "Elemental MOBA 0.35.193 (protocol 35, commit b5bc0f3)"
# VERSION is numeric (Windows and macOS need that): a tag v1.2.3 gives 1.2.3, else 0.<protocol>.<number of commits>.
set -euo pipefail
cd "$(dirname "$0")/.."
PROTOCOL="$(grep -m1 -oE 'kProtocol = [0-9]+' src/net/protocol.hpp | grep -oE '[0-9]+$')"
if git rev-parse --git-dir >/dev/null 2>&1; then
    COMMIT="$(git rev-parse --short=7 HEAD)"
    TAG="$(git describe --tags --exact-match --match 'v[0-9]*' 2>/dev/null || true)"
    if [ -n "$TAG" ]; then VERSION="${TAG#v}"; else VERSION="0.$PROTOCOL.$(git rev-list --count HEAD)"; fi
    [ -z "$(git status --porcelain --untracked-files=no 2>/dev/null)" ] || COMMIT="$COMMIT+changes"
elif [ -f VERSION.txt ]; then  # a copy without git that knows its version (tools/make_bundle.sh puts it there)
    read -r _ _ VERSION _ _ _ COMMIT < VERSION.txt
    COMMIT="${COMMIT%)}"
else
    COMMIT="unknown"
    VERSION="0.$PROTOCOL.0"
fi
LINE="Elemental MOBA $VERSION (protocol $PROTOCOL, commit $COMMIT)"
if [ "${1:-}" = "--line" ]; then echo "$LINE"; exit 0; fi
echo "VERSION=$VERSION"
echo "PROTOCOL=$PROTOCOL"
echo "COMMIT=$COMMIT"
echo "VERSION_LINE=$LINE"
