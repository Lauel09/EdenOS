#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# Snapshot fleet runtime state (prompts, progress, reports, test requests/results, questions,
# coord baseline) to branch fleet-runtime (its own history) and push. Restore on another Mac:
#   git fetch origin fleet-runtime && git --work-tree=../fleet checkout origin/fleet-runtime -- . (then git reset)
set -eu
REPO=$(cd "$(dirname "$0")/../.." && pwd); F=$(dirname "$REPO")/fleet; C=$(dirname "$REPO")/coord
T=$(mktemp -d); export GIT_INDEX_FILE=$(mktemp -u)
trap 'rm -rf "$T" "$GIT_INDEX_FILE"' EXIT
for d in progress reports running queue done test-requests test-results parked; do [ -d "$F/$d" ] && cp -R "$F/$d" "$T/"; done
cp "$F"/QUESTIONS.md "$F"/max "$T/" 2>/dev/null || true
mkdir -p "$T/coord"; cp "$C"/*.txt "$T/coord/" 2>/dev/null || true
find "$T" -name '*.pid' -delete
git -C "$REPO" --work-tree="$T" add -A -f .
tree=$(git -C "$REPO" write-tree)
prev=$(git -C "$REPO" rev-parse -q --verify refs/heads/fleet-runtime || true)
c=$(git -C "$REPO" commit-tree "$tree" ${prev:+-p $prev} -m "fleet runtime snapshot $(date '+%Y-%m-%d %H:%M')")
git -C "$REPO" update-ref refs/heads/fleet-runtime "$c"
git -C "$REPO" push -q origin fleet-runtime
echo "fleet-runtime $c"
