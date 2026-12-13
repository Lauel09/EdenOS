#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# Snapshot every lane worktree ../wt/<L> (tracked + untracked, ignored excluded) into a
# commit on refs/heads/wip/<L> and push it, without touching the lane's HEAD, index or files.
# Usage: wip-push.sh [LANE...]   (default: all worktrees). Env NOPUSH=1 to only commit locally.
set -u
REPO=$(cd "$(dirname "$0")/../.." && pwd)
WT=$(dirname "$REPO")/wt
EXCL=$(mktemp); IDX=$(mktemp -u)
trap 'rm -f "$EXCL" "$IDX"' EXIT
# main tree's ignore rules apply even if the worktree has an older .gitignore
cat "$REPO/.gitignore" > "$EXCL"; printf '/out\n/fleet\n/build\n/coord\n' >> "$EXCL"
lanes=("$@"); [ ${#lanes[@]} -eq 0 ] && lanes=($(ls "$WT"))
for L in "${lanes[@]}"; do
    d="$WT/$L"; [ -e "$d/.git" ] || continue
    rm -f "$IDX"
    export GIT_INDEX_FILE="$IDX"
    git -C "$d" read-tree HEAD
    git -C "$d" -c core.excludesFile="$EXCL" add -A . 2>/dev/null
    tree=$(git -C "$d" write-tree); unset GIT_INDEX_FILE
    head=$(git -C "$d" rev-parse HEAD)
    prev=$(git -C "$REPO" rev-parse -q --verify "refs/heads/wip/$L")
    if [ -n "$prev" ] && [ "$(git -C "$REPO" rev-parse "$prev^{tree}")" = "$tree" ]; then echo "$L: unchanged"; continue; fi
    big=$(git -C "$d" diff --stat "$head" "$tree" | tail -1)
    c=$(git -C "$d" commit-tree "$tree" -p "$head" -m "wip($L): worktree snapshot $(date '+%Y-%m-%d %H:%M')" -m "Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>")
    git -C "$REPO" update-ref "refs/heads/wip/$L" "$c"
    echo "$L: $c ($big)"
    [ "${NOPUSH:-0}" = 1 ] || git -C "$REPO" push -q -f origin "refs/heads/wip/$L:refs/heads/wip/$L"
done
