#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# install-hooks.sh -- Install version-controlled EdenOS git hooks into .git/hooks/.
set -eu

REPO_ROOT=$(git rev-parse --show-toplevel)
HOOKS_SRC="$REPO_ROOT/tools/fleet/hooks"
HOOKS_DST="$(git rev-parse --path-format=absolute --git-common-dir)/hooks"   # shared by all worktrees

mkdir -p "$HOOKS_DST"
for h in pre-commit commit-msg post-commit post-merge pre-push; do
    cp -f "$HOOKS_SRC/$h" "$HOOKS_DST/$h"
    chmod +x "$HOOKS_DST/$h"
    echo "Installed $HOOKS_DST/$h"
done
