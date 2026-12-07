#!/usr/bin/env bash
set -euo pipefail
tag=${GITHUB_REF_NAME:?missing tag name}
if [[ ! "$tag" =~ ^v[0-9]+\.[0-9]+\.[0-9]+$ ]]; then
    echo "Expected a numeric vMAJOR.MINOR.PATCH tag" >&2
    exit 1
fi
commit=$(git rev-parse --verify "refs/tags/$tag^{commit}")
[[ "$commit" == "$(git rev-parse HEAD)" ]]
git merge-base --is-ancestor "$commit" refs/remotes/origin/main
