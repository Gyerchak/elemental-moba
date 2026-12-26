#!/usr/bin/env bash
# A failed upload must leave the previous complete release as Latest.
set -euo pipefail
tag=$1
dir=$2
notes=$3
[[ $tag =~ ^v[0-9]+\.[0-9]+\.[0-9]+$ ]]
title="Elemental MOBA ${tag#v}"
cd "$dir"
bash -n elemental-moba-linux.sh
bash -n elemental-moba-container.sh
sha256sum --check SHA256SUMS
export GH_REPO="${GITHUB_REPOSITORY:?}"
if state=$(gh release view "$tag" --json isDraft --jq .isDraft 2>/dev/null); then
    [[ $state == true ]] || { echo "Release $tag is already public" >&2; exit 1; }
    gh release edit "$tag" --notes-file "$notes" --title "$title"
else
    gh release create "$tag" --verify-tag --draft --title "$title" --notes-file "$notes"
fi
# Resume a failed draft upload without overwriting an already published release.
gh release upload "$tag" --clobber ./*
gh release view "$tag" --json assets --jq '.assets[] | [.name, .size, .state] | @tsv' > "$RUNNER_TEMP/uploaded.tsv"
diff -u <(for file in *; do printf '%s\t%s\tuploaded\n' "$file" "$(stat -c %s "$file")"; done | LC_ALL=C sort) \
    <(LC_ALL=C sort "$RUNNER_TEMP/uploaded.tsv")
gh release edit "$tag" --draft=false --latest
