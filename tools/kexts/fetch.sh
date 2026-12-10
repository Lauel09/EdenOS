#!/bin/sh
# E4: fetch the exact Apple OSS kext sources named in kexts.conf into
# $RT/wt/E4/kexts-src/ (outside the repo).  Apple source is never committed;
# this script records the repo URL, tag and resolved commit instead.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
RT=$(CDPATH= cd -- "$ROOT/../../.." && pwd)
SRC=$RT/wt/E4/kexts-src
CONF=$ROOT/tools/kexts/kexts.conf
mkdir -p "$SRC"

while IFS='|' read -r name repo tag rest || [ -n "$name" ]; do
    case "$name" in ''|\#*) continue ;; esac
    dir=$SRC/$repo
    if [ ! -d "$dir/.git" ]; then
        git clone -q "https://github.com/apple-oss-distributions/$repo.git" "$dir"
    fi
    git -C "$dir" checkout -q "$tag"
    sha=$(git -C "$dir" rev-parse HEAD)
    echo "E4-FETCH $repo $tag $sha https://github.com/apple-oss-distributions/$repo.git"
done < "$CONF"
