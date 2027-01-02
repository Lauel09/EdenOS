#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
# Host-only gate: merging main into a branch passes the hooks when the branch has no UI changes
# of its own, and UI code or scoreboard results that nobody tested are still refused. Works in
# small repositories of its own; no EdenOS toolchain, build folder or real hook is touched.
set -u
SRC=$(cd "$(dirname -- "$0")/../.." && pwd -P)
X=$(cd "$(mktemp -d "${TMPDIR:-/tmp}/main-merge.XXXXXX")" && pwd -P) || exit 1
trap 'rm -rf -- "$X"' EXIT
unset GIT_DIR GIT_INDEX_FILE GIT_WORK_TREE EDEN_GUI_EVIDENCE_DIR BUILD
FAILS=0
check() { # name, pass|block, command...
    local n=$1 want=$2 got=block
    shift 2
    if "$@" > "$X/log" 2>&1; then got=pass; fi
    if [ "$got" = "$want" ]; then echo "CHECK $n: PASS"; else
        echo "CHECK $n: FAIL (wanted $want, got $got)"; sed 's/^/    /' "$X/log" | tail -5; FAILS=$((FAILS + 1)); fi
}
git() { command git -c user.name=gate -c user.email=gate@example.invalid -c core.hooksPath=/dev/null "$@"; }
UI=Frameworks/AppKit/NSWindow.m OTHER=CoreServices/Dock/main.m HDR=Frameworks/Foundation/NSData.h
BOARD=Docs/APP-SCOREBOARD.md
put() { mkdir -p "$(dirname "$1")" && printf '%s\n' "$2" > "$1" && git add "$1"; }
board() { printf '**Score: 1 / 1**\n\n| # | App | Launch | Job | Soak | Render |\n|---|---|---|---|---|---|\n| 1 | `demo` %s | PASS | PASS | PASS | PASS |' "$1"; }
evidence() { sh tools/gui-evidence.sh "$@"; }
hook() { sh tools/hooks/pre-commit; }

git init -q -b main "$X/EdenOS" && cd "$X/EdenOS" || exit 1
for f in tools/gui-evidence.sh tools/hooks/pre-commit tools/tests/desktop-e2e/app_scoreboard.py \
    tools/tests/desktop-e2e/audit_real_apps.py tools/tests/desktop-e2e/stage_real_apps.py; do
    mkdir -p "$(dirname "$f")" && cp "$SRC/$f" "$f"
done
git add . && put "$UI" one && put "$OTHER" one && put "$HDR" one && put "$BOARD" old && put README base
git commit -qm base
mkdir -p "$X/build/gui-gate/passed/gui" "$X/build/evidence/app-score-demo"
echo '{"app_id":"demo","launch":"PASS","job":"PASS","soak":"PASS","soak_s":600,"render":"PASS"}' > "$X/build/evidence/app-score-demo/result.json"
git worktree add -q -b tools "$X/wt/tools"
git worktree add -q -b ui "$X/wt/ui"
git worktree add -q -b track/demo "$X/tracks/demo/EdenOS" && mkdir "$X/tracks/demo/build"
put "$UI" two; put "$HDR" two; put "$BOARD" "$(board main)"; git commit -qm 'main moves on'
git update-ref refs/remotes/origin/main HEAD
MAIN1=$(git rev-parse HEAD)

# a branch without UI changes merges main
cd "$X/wt/tools" || exit 1
put README tools && git commit -qm own
OLD=$(git rev-parse HEAD)
git merge -q --no-commit --no-ff origin/main
check merge-without-own-ui pass hook
put "$OTHER" sneaked
check ui-edit-inside-merge block evidence check-staged
git reset -q -- "$OTHER" && git checkout -q -- "$OTHER"
git commit -qm merge
check push-merge-without-own-ui pass evidence check-range "$OLD" HEAD
git -C "$X/EdenOS" commit -q --allow-empty -m 'main again'
put "$OTHER" mine
check own-ui-edit block evidence check-staged
git commit -qm ui
check push-own-ui block evidence check-range "$OLD" HEAD
git reset -q --hard HEAD~1
put "$HDR" mine
check own-header-edit block evidence check-staged
git reset -q --hard
put "$BOARD" "$(board edited)"
check worktree-finds-evidence pass hook
echo '{"app_id":"demo","launch":"PASS","job":"PASS","soak":"PASS","soak_s":600,"render":"AWAITING_USER_CHECK"}' > "$X/build/evidence/app-score-demo/result.json"
check scoreboard-without-evidence block hook
git reset -q --hard

# a branch with UI changes of its own: the merged result still needs a pass
cd "$X/wt/ui" || exit 1
put "$OTHER" mine && git commit -qm ui
OLD=$(git rev-parse HEAD)
git merge -q --no-commit --no-ff origin/main
check merge-with-own-ui block evidence check-staged
git commit -qm merge
check push-merge-with-own-ui block evidence check-range "$OLD" HEAD
sh tools/gui-evidence.sh snapshot > "$X/snap"
sh tools/gui-evidence.sh record gui "$X/snap"
check tested-merge pass evidence check-range "$OLD" HEAD

# a track has its own build folder without scores: main's scoreboard page is accepted as it is
cd "$X/tracks/demo/EdenOS" || exit 1
git merge -q --no-commit --no-ff "$MAIN1" 2>/dev/null
[ -f "$(git rev-parse --git-path MERGE_HEAD)" ] || echo "CHECK track-setup: FAIL"
check track-merges-main-scoreboard pass hook
put "$BOARD" "$(board edited)"
check track-edits-scoreboard block hook

# #402: pushing a track checkout to refs/heads/main must reject a build-only pass
git merge --abort 2>/dev/null || git reset -q --hard
OLD=$(git rev-parse HEAD)
put "$OTHER" track-ui && git commit -qm track-ui
sh tools/gui-evidence.sh snapshot > "$X/snap-track"
sh tools/gui-evidence.sh record build "$X/snap-track"
check track-push-to-main-rejects-build-only block evidence check-range --ref refs/heads/main "$OLD" HEAD
check track-push-to-track-accepts-build-only pass evidence check-range --ref refs/heads/track/demo "$OLD" HEAD

echo "FAILS=$FAILS"
[ "$FAILS" = 0 ]
