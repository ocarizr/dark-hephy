#!/usr/bin/env bash
set -euo pipefail
gate="$(pwd)/.github/scripts/check-release.sh"
temp_root=$(cd "${TMPDIR:-/tmp}" && pwd -P)
fixture=$(mktemp -d "$temp_root/darkhephy-release.XXXXXXXX")
[[ "$(cd "$fixture" && pwd -P)" == "$temp_root"/darkhephy-release.* ]]
trap 'cd "$temp_root" && rm -rf -- "$fixture"' EXIT
cd "$fixture"
git init -q -b main
git config user.name Fixture
git config user.email fixture@example.invalid
git commit -q --allow-empty -m base
git tag -a v1.2.3 -m release
git commit -q --allow-empty -m next
git update-ref refs/remotes/origin/main HEAD
git switch -q --detach v1.2.3
GITHUB_REF_NAME=v1.2.3 bash "$gate"
for tag in v1.2 v1x2x3 v1.2.3-rc1; do
    git tag "$tag"
    if GITHUB_REF_NAME="$tag" bash "$gate"; then exit 1; fi
done
git switch -q -c side
git commit -q --allow-empty -m side
git tag v2.0.0
if GITHUB_REF_NAME=v2.0.0 bash "$gate"; then exit 1; fi
if GITHUB_REF_NAME=v1.2.3 bash "$gate"; then exit 1; fi
