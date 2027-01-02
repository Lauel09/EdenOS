#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
#
# Moves Kernel/xnu to another Apple release, keeping the EdenOS changes.
#
# Usage: tools/xnu/update.sh <tag> [--apply]
#
# Merges three trees in ../build/xnu-merge: Apple's release that Kernel/xnu is
# based on (base.txt), Kernel/xnu, and Apple's release <tag>. Conflicts are left
# in ../build/xnu-merge/tree and listed. --apply copies a merge without conflicts
# (resolve them there and commit first) to Kernel/xnu and updates base.txt.
set -eu
ROOT=$(cd "$(dirname "$0")/../.." && pwd -P)
BUILD=$(cd "${XNU_BUILD_DIR:-$ROOT/../build}" && pwd -P)
URL=https://github.com/apple-oss-distributions/xnu
TAG=${1:?usage: update.sh <tag> [--apply]}
APPLY=${2:-}
case "$APPLY" in '' | --apply) ;; *) echo "update.sh: unknown option: $APPLY" >&2; exit 2 ;; esac
read -r BASE BASE_SHA < "$ROOT/tools/xnu/base.txt"
M=$BUILD/xnu-merge
TREE=$M/tree

vendor() { # vendor TAG: Apple's tree in $M/src-TAG
    [ -d "$M/src-$1/.git" ] || git clone -q --depth 1 --branch "$1" "$URL" "$M/src-$1"
}
fill() { # fill SOURCE: replace the contents of the merge tree; tests and doc are not imported
    rsync -a --delete --exclude=/.git --exclude=/tests --exclude=/doc "$1/" "$TREE/"
    git -C "$TREE" add -A -f
}
record() {
    git -C "$TREE" -c user.name=update -c user.email=update@localhost \
        -c commit.gpgsign=false commit -q --no-verify --allow-empty -m "$1"
}

if [ "$APPLY" = --apply ]; then
    [ "$(cat "$M/tag" 2>/dev/null)" = "$TAG" ] || { echo "update.sh: merge $TAG first" >&2; exit 1; }
    [ -z "$(git -C "$TREE" status --porcelain)" ] || {
        echo "update.sh: resolve the conflicts in $TREE and commit them there" >&2; exit 1; }
    rsync -a --delete --exclude=/.git "$TREE/" "$ROOT/Kernel/xnu/"
    printf '%s %s\n' "$TAG" "$(git -C "$M/src-$TAG" rev-parse HEAD)" > "$ROOT/tools/xnu/base.txt"
    echo "Kernel/xnu is now $TAG with the EdenOS changes"
    exit 0
fi

mkdir -p "$M"
vendor "$BASE"
vendor "$TAG"
[ "$(git -C "$M/src-$BASE" rev-parse HEAD)" = "$BASE_SHA" ] || {
    echo "update.sh: $BASE is not commit $BASE_SHA" >&2; exit 1; }
[ -d "$TREE/.git" ] || git init -q "$TREE"
printf '%s\n' "$TAG" > "$M/tag"
git -C "$TREE" symbolic-ref HEAD "refs/heads/merge-$$"
git -C "$TREE" config merge.renameLimit 20000
fill "$M/src-$BASE"
record "$BASE"
base=$(git -C "$TREE" rev-parse HEAD)
fill "$M/src-$TAG"
record "$TAG"
apple=$(git -C "$TREE" rev-parse HEAD)
git -C "$TREE" checkout -q -f --detach "$base"
fill "$ROOT/Kernel/xnu"
record "EdenOS"
if git -C "$TREE" -c user.name=update -c user.email=update@localhost \
    merge -q --no-verify -m "merge $TAG" "$apple"; then
    echo "merged without conflicts: $TREE"
else
    echo "conflicts in $TREE:"
    git -C "$TREE" diff --name-only --diff-filter=U
    exit 1
fi
