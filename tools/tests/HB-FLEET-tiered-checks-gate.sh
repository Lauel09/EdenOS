#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
#
# HB-FLEET-tiered-checks-gate.sh -- Gate for tiered PR checks, hooks, and batch-check.sh.
set -euo pipefail

ROOT=$(cd "$(dirname "$0")/../.." && pwd -P)
PASSES=0
FAILS=0

pass() { PASSES=$((PASSES + 1)); printf 'CHECK %s: PASS\n' "$1"; }
fail() { FAILS=$((FAILS + 1)); printf 'CHECK %s: FAIL (%s)\n' "$1" "$2"; }

TMP=$(mktemp -d "${TMPDIR:-/tmp}/hb-tiered-checks.XXXXXX")
trap 'rm -rf "$TMP"' EXIT

# ---------------------------------------------------------------------------
# 1. AGENTS.md wording checks
# ---------------------------------------------------------------------------
AGENTS="$ROOT/AGENTS.md"
if grep -q 'batch-check\.sh --verify' "$AGENTS" && grep -q 'once for the whole set' "$AGENTS"; then
    pass "agents_batch_verify_rule"
else
    fail "agents_batch_verify_rule" "AGENTS.md missing batch-check.sh --verify once-for-whole-set merge rule"
fi

if grep -qiE 'before.*after screenshot.*only if|screenshot.*only if something looks different' "$AGENTS"; then
    pass "agents_visual_screenshot_rule"
else
    fail "agents_visual_screenshot_rule" "AGENTS.md missing conditional screenshot rule"
fi

if grep -qE 'loginwindow.*SkyLightServer|SkyLightServer.*loginwindow' "$AGENTS" && grep -qi 'disk-writing' "$AGENTS"; then
    pass "agents_full_check_areas"
else
    fail "agents_full_check_areas" "AGENTS.md missing kernel/loginwindow/SkyLightServer/disk-writing full-check rule"
fi

if grep -q 'Real-desktop gate:' "$AGENTS" && grep -q 'track/\*' "$AGENTS"; then
    pass "agents_real_desktop_gate_aligned"
else
    fail "agents_real_desktop_gate_aligned" "Real-desktop gate rule not aligned with track/* tiered rule"
fi

# ---------------------------------------------------------------------------
# 2 & 3. gui-evidence.sh + pre-commit + pre-push in an isolated git repo
# ---------------------------------------------------------------------------
HOOK_WORK="$TMP/hook-test"
mkdir -p "$HOOK_WORK/origin.git" "$HOOK_WORK/repo" "$HOOK_WORK/build/gui-gate/passed"
git init --bare -q "$HOOK_WORK/origin.git"
git init -q -b main "$HOOK_WORK/repo"
git -C "$HOOK_WORK/repo" config user.name "Test User"
git -C "$HOOK_WORK/repo" config user.email "test@example.com"
git -C "$HOOK_WORK/repo" remote add origin "$HOOK_WORK/origin.git"

mkdir -p "$HOOK_WORK/repo/tools/fleet/hooks" \
         "$HOOK_WORK/repo/tools/tests" \
         "$HOOK_WORK/repo/Frameworks/AppKit" \
         "$HOOK_WORK/repo/CoreServices/SkyLightServer" \
         "$HOOK_WORK/repo/CoreServices/loginwindow" \
         "$HOOK_WORK/repo/Kernel/Extensions/IOHIDFamily" \
         "$HOOK_WORK/repo/Kernel/xnu/bsd"

cp "$ROOT/tools/fleet/gui-evidence.sh" "$HOOK_WORK/repo/tools/fleet/gui-evidence.sh"
cp "$ROOT/tools/fleet/hooks/pre-commit" "$HOOK_WORK/repo/tools/fleet/hooks/pre-commit"
cp "$ROOT/tools/fleet/hooks/pre-push" "$HOOK_WORK/repo/tools/fleet/hooks/pre-push"
chmod +x "$HOOK_WORK/repo/tools/fleet/gui-evidence.sh" \
         "$HOOK_WORK/repo/tools/fleet/hooks/pre-commit" \
         "$HOOK_WORK/repo/tools/fleet/hooks/pre-push"

cat > "$HOOK_WORK/repo/Frameworks/AppKit/view.m" <<'EOF'
// base view
EOF
cat > "$HOOK_WORK/repo/CoreServices/SkyLightServer/server.c" <<'EOF'
// base server
EOF
cat > "$HOOK_WORK/repo/CoreServices/loginwindow/login.c" <<'EOF'
// base login
EOF
cat > "$HOOK_WORK/repo/Kernel/Extensions/IOHIDFamily/hid.cpp" <<'EOF'
// base hid
EOF
cat > "$HOOK_WORK/repo/tools/tests/HB-GUI-interact-gate.sh" <<'EOF'
#!/bin/sh
exit 0
EOF
cat > "$HOOK_WORK/repo/Kernel/xnu/bsd/kern.c" <<'EOF'
// base kern
EOF

git -C "$HOOK_WORK/repo" add -A
git -C "$HOOK_WORK/repo" commit -q -m "base"
git -C "$HOOK_WORK/repo" push -q -u origin main

export EDEN_GUI_EVIDENCE_DIR="$HOOK_WORK/build/gui-gate/passed"
# Keep pre-commit fast & focused (no clang-format/cppcheck needed for synthetic stubs)
record_pass() {
    local level="$1"
    local snap="$TMP/snap-$level-$$.txt"
    (cd "$HOOK_WORK/repo" && sh tools/fleet/gui-evidence.sh snapshot > "$snap" && sh tools/fleet/gui-evidence.sh record "$level" "$snap")
    rm -f "$snap"
}

run_pre_commit() {
    (cd "$HOOK_WORK/repo" && sh tools/fleet/hooks/pre-commit >/dev/null 2>&1)
}

run_pre_push() {
    local lref="$1" lsha="$2" rref="$3" rsha="$4"
    (cd "$HOOK_WORK/repo" && printf '%s %s %s %s\n' "$lref" "$lsha" "$rref" "$rsha" | sh tools/fleet/hooks/pre-push >/dev/null 2>&1)
}

# 2a. On track/ui: regular UI change with --build-only pass is allowed by pre-commit
git -C "$HOOK_WORK/repo" checkout -q -b track/ui
echo "// ui change 1" >> "$HOOK_WORK/repo/Frameworks/AppKit/view.m"
git -C "$HOOK_WORK/repo" add Frameworks/AppKit/view.m
record_pass build
if run_pre_commit; then
    pass "pre_commit_track_ui_build_only_allowed"
else
    fail "pre_commit_track_ui_build_only_allowed" "pre-commit blocked regular UI change on track/ui with --build-only pass"
fi
git -C "$HOOK_WORK/repo" commit -q -m "ui change 1"
UI_SHA=$(git -C "$HOOK_WORK/repo" rev-parse HEAD)
MAIN_SHA=$(git -C "$HOOK_WORK/repo" rev-parse origin/main)

# 2b. pre-push: pushing track/ui -> refs/heads/track/ui with --build-only pass is allowed
if run_pre_push "refs/heads/track/ui" "$UI_SHA" "refs/heads/track/ui" "$MAIN_SHA"; then
    pass "pre_push_to_track_build_only_allowed"
else
    fail "pre_push_to_track_build_only_allowed" "pre-push blocked track/ui -> refs/heads/track/ui with --build-only pass"
fi

# 2c. pre-push: pushing track/ui -> refs/heads/main WITHOUT full gui pass MUST be blocked
if run_pre_push "refs/heads/track/ui" "$UI_SHA" "refs/heads/main" "$MAIN_SHA"; then
    fail "pre_push_track_to_main_blocked" "pre-push allowed track/ui -> refs/heads/main with only --build-only pass"
else
    pass "pre_push_track_to_main_blocked"
fi

# 2d. pre-push: pushing track/ui -> refs/heads/main WITH full gui pass is allowed
record_pass gui
if run_pre_push "refs/heads/track/ui" "$UI_SHA" "refs/heads/main" "$MAIN_SHA"; then
    pass "pre_push_track_to_main_with_full_allowed"
else
    fail "pre_push_track_to_main_with_full_allowed" "pre-push blocked track/ui -> refs/heads/main even with full gui pass"
fi

# 2e. On track/ui: SkyLightServer, loginwindow, IOHIDFamily, HB-GUI-interact-gate.sh MUST reject --build-only
for full_file in \
    CoreServices/SkyLightServer/server.c \
    CoreServices/loginwindow/login.c \
    Kernel/Extensions/IOHIDFamily/hid.cpp \
    tools/tests/HB-GUI-interact-gate.sh; do
    tag=$(printf '%s' "$full_file" | tr '/.' '__')
    git -C "$HOOK_WORK/repo" reset -q --hard "$MAIN_SHA"
    echo "// full change" >> "$HOOK_WORK/repo/$full_file"
    git -C "$HOOK_WORK/repo" add "$full_file"
    record_pass build
    if run_pre_commit; then
        fail "pre_commit_full_only_${tag}" "pre-commit allowed --build-only on $full_file"
    else
        pass "pre_commit_full_only_${tag}"
    fi
done

# 2f. pre-push: pushing SkyLightServer change to refs/heads/track/ui with only --build-only MUST be blocked
git -C "$HOOK_WORK/repo" reset -q --hard "$MAIN_SHA"
echo "// sls change" >> "$HOOK_WORK/repo/CoreServices/SkyLightServer/server.c"
git -C "$HOOK_WORK/repo" add CoreServices/SkyLightServer/server.c
record_pass build
git -C "$HOOK_WORK/repo" commit -q -m "sls change"
SLS_SHA=$(git -C "$HOOK_WORK/repo" rev-parse HEAD)
if run_pre_push "refs/heads/track/ui" "$SLS_SHA" "refs/heads/track/ui" "$MAIN_SHA"; then
    fail "pre_push_track_sls_blocked" "pre-push allowed SkyLightServer --build-only to refs/heads/track/ui"
else
    pass "pre_push_track_sls_blocked"
fi

# 2g. Non-GUI kernel path (Kernel/xnu/bsd/kern.c) is NOT in desktop gate
git -C "$HOOK_WORK/repo" reset -q --hard "$MAIN_SHA"
echo "// kern change" >> "$HOOK_WORK/repo/Kernel/xnu/bsd/kern.c"
git -C "$HOOK_WORK/repo" add Kernel/xnu/bsd/kern.c
if run_pre_commit; then
    pass "pre_commit_other_kernel_not_in_gui_gate"
else
    fail "pre_commit_other_kernel_not_in_gui_gate" "Kernel/xnu/bsd/kern.c unexpectedly triggered desktop gate"
fi

# 2h. pre-commit on detached HEAD MUST reject --build-only for regular UI code
git -C "$HOOK_WORK/repo" reset -q --hard "$MAIN_SHA"
git -C "$HOOK_WORK/repo" checkout -q --detach "$MAIN_SHA"
echo "// detached ui change" >> "$HOOK_WORK/repo/Frameworks/AppKit/view.m"
git -C "$HOOK_WORK/repo" add Frameworks/AppKit/view.m
record_pass build
if run_pre_commit; then
    fail "pre_commit_detached_head_blocked" "pre-commit allowed --build-only on detached HEAD"
else
    pass "pre_commit_detached_head_blocked"
fi

# 2i. pre-commit on non-track/* branch (feature/ui) MUST reject --build-only for regular UI code
git -C "$HOOK_WORK/repo" reset -q --hard "$MAIN_SHA"
git -C "$HOOK_WORK/repo" checkout -q -b feature/ui
echo "// feature ui change" >> "$HOOK_WORK/repo/Frameworks/AppKit/view.m"
git -C "$HOOK_WORK/repo" add Frameworks/AppKit/view.m
record_pass build
if run_pre_commit; then
    fail "pre_commit_non_track_branch_blocked" "pre-commit allowed --build-only on feature/ui"
else
    pass "pre_commit_non_track_branch_blocked"
fi

# ---------------------------------------------------------------------------
# 4. tools/fleet/batch-check.sh + --verify
# ---------------------------------------------------------------------------
BATCH_SCRIPT="$ROOT/tools/fleet/batch-check.sh"
if [ ! -x "$BATCH_SCRIPT" ]; then
    fail "batch_script_exists" "tools/fleet/batch-check.sh missing or not executable"
else
    pass "batch_script_exists"

    BWORK="$TMP/batch-test"
    mkdir -p "$BWORK/origin.git" "$BWORK/repo" "$BWORK/build/evidence/batch"
    git init --bare -q "$BWORK/origin.git"
    git init -q -b main "$BWORK/repo"
    git -C "$BWORK/repo" config user.name "Test User"
    git -C "$BWORK/repo" config user.email "test@example.com"
    git -C "$BWORK/repo" remote add origin "$BWORK/origin.git"
    mkdir -p "$BWORK/repo/tools/fleet"
    cp "$BATCH_SCRIPT" "$BWORK/repo/tools/fleet/batch-check.sh"
    chmod +x "$BWORK/repo/tools/fleet/batch-check.sh"
    printf 'base line\n' > "$BWORK/repo/shared.txt"
    git -C "$BWORK/repo" add -A
    git -C "$BWORK/repo" commit -q -m "base"
    git -C "$BWORK/repo" push -q -u origin main

    # Advance main with a conflicting line on shared.txt for PR #102
    BASE_SHA=$(git -C "$BWORK/repo" rev-parse HEAD)
    printf 'main line\n' > "$BWORK/repo/shared.txt"
    git -C "$BWORK/repo" add shared.txt
    git -C "$BWORK/repo" commit -q -m "main change"
    git -C "$BWORK/repo" push -q origin main
    BMAIN_SHA=$(git -C "$BWORK/repo" rev-parse origin/main)

    # Helper to create a PR ref (refs/pull/<N>/head)
    make_pr() {
        local pr="$1" parent="$2" file="$3" content="$4"
        git -C "$BWORK/repo" checkout -q --detach "$parent"
        printf '%s\n' "$content" > "$BWORK/repo/$file"
        git -C "$BWORK/repo" add "$file"
        git -C "$BWORK/repo" commit -q -m "PR #$pr"
        local sha
        sha=$(git -C "$BWORK/repo" rev-parse HEAD)
        git -C "$BWORK/repo" update-ref "refs/pull/$pr/head" "$sha"
        git -C "$BWORK/repo" checkout -q main
    }

    # PR 101: good
    make_pr 101 "$BMAIN_SHA" "pr101.txt" "good 101"
    # PR 102: merge conflict against origin/main
    make_pr 102 "$BASE_SHA" "shared.txt" "conflict 102"
    # PR 103: fails build
    make_pr 103 "$BMAIN_SHA" "FAIL_BUILD" "bad build 103"
    # PR 104: fails own tests
    make_pr 104 "$BMAIN_SHA" "FAIL_TEST" "bad test 104"
    # PR 105: good
    make_pr 105 "$BMAIN_SHA" "pr105.txt" "good 105"

    # Stacked PRs: 113 -> 120, plus 130 (fails desktop gate)
    make_pr 113 "$BMAIN_SHA" "stack113.txt" "base stack 113"
    PR113_SHA=$(git -C "$BWORK/repo" rev-parse refs/pull/113/head)
    make_pr 120 "$PR113_SHA" "stack120.txt" "top stack 120"
    make_pr 130 "$BMAIN_SHA" "FAIL_DESKTOP" "bad desktop 130"

    GATE_LOG="$BWORK/gate-runs.log"
    BUILD_CMD='test ! -f FAIL_BUILD'
    TEST_CMD='test ! -f FAIL_TEST'
    DESKTOP_CMD="printf 'GATE:' >> '$GATE_LOG'; ls -1 | tr '\n' ',' >> '$GATE_LOG'; printf '\n' >> '$GATE_LOG'; test ! -f FAIL_DESKTOP"

    # 4a. Batch with pre-gate drops (101..105)
    : > "$GATE_LOG"
    WT_BEFORE=$(git -C "$BWORK/repo" worktree list | wc -l | tr -d ' ')
    OUT_4A=$(cd "$BWORK/repo" && \
        EDEN_BATCH_NO_FETCH=1 \
        EDEN_BATCH_EVIDENCE_DIR="$BWORK/build/evidence/batch" \
        EDEN_BATCH_BUILD_CMD="$BUILD_CMD" \
        EDEN_BATCH_TEST_CMD="$TEST_CMD" \
        EDEN_BATCH_DESKTOP_GATE_CMD="$DESKTOP_CMD" \
        sh tools/fleet/batch-check.sh 101 102 103 104 105 2>&1 || true)

    GATE_COUNT=$(wc -l < "$GATE_LOG" | tr -d ' ')
    if [ "$GATE_COUNT" -eq 1 ]; then
        pass "batch_pregate_drops_before_desktop_gate"
    else
        fail "batch_pregate_drops_before_desktop_gate" "expected 1 desktop gate run, got $GATE_COUNT"
    fi

    if printf '%s\n' "$OUT_4A" | grep -q 'PR #101: PASS' && \
       printf '%s\n' "$OUT_4A" | grep -q 'PR #102: FAIL' && \
       printf '%s\n' "$OUT_4A" | grep -q 'PR #103: FAIL' && \
       printf '%s\n' "$OUT_4A" | grep -q 'PR #104: FAIL' && \
       printf '%s\n' "$OUT_4A" | grep -q 'PR #105: PASS'; then
        pass "batch_per_pr_results"
    else
        fail "batch_per_pr_results" "unexpected output: $OUT_4A"
    fi

    WT_AFTER=$(git -C "$BWORK/repo" worktree list | wc -l | tr -d ' ')
    if [ "$WT_BEFORE" = "$WT_AFTER" ]; then
        pass "batch_cleans_temp_worktree"
    else
        fail "batch_cleans_temp_worktree" "worktree count changed $WT_BEFORE -> $WT_AFTER"
    fi

    if [ "$(git -C "$BWORK/repo" rev-parse origin/main)" = "$BMAIN_SHA" ]; then
        pass "batch_never_pushes_or_merges"
    else
        fail "batch_never_pushes_or_merges" "origin/main changed!"
    fi

    # --verify tests
    if (cd "$BWORK/repo" && EDEN_BATCH_NO_FETCH=1 EDEN_BATCH_EVIDENCE_DIR="$BWORK/build/evidence/batch" \
        sh tools/fleet/batch-check.sh --verify 101 105 >/dev/null 2>&1); then
        pass "batch_verify_passing_set"
    else
        fail "batch_verify_passing_set" "--verify 101 105 failed on matching SHAs"
    fi

    if (cd "$BWORK/repo" && EDEN_BATCH_NO_FETCH=1 EDEN_BATCH_EVIDENCE_DIR="$BWORK/build/evidence/batch" \
        sh tools/fleet/batch-check.sh --verify 101 102 105 >/dev/null 2>&1); then
        fail "batch_verify_rejects_failed_pr" "--verify 101 102 105 should fail"
    else
        pass "batch_verify_rejects_failed_pr"
    fi

    # Mutate PR #105 head SHA -> --verify must fail
    OLD105=$(git -C "$BWORK/repo" rev-parse refs/pull/105/head)
    make_pr 105 "$OLD105" "pr105_v2.txt" "updated 105"
    if (cd "$BWORK/repo" && EDEN_BATCH_NO_FETCH=1 EDEN_BATCH_EVIDENCE_DIR="$BWORK/build/evidence/batch" \
        sh tools/fleet/batch-check.sh --verify 101 105 >/dev/null 2>&1); then
        fail "batch_verify_fails_on_pr_head_change" "--verify passed after PR #105 head changed"
    else
        pass "batch_verify_fails_on_pr_head_change"
    fi
    git -C "$BWORK/repo" update-ref refs/pull/105/head "$OLD105"

    # Mutate origin/main SHA -> --verify must fail
    printf 'main v2\n' > "$BWORK/repo/main_v2.txt"
    git -C "$BWORK/repo" add main_v2.txt
    git -C "$BWORK/repo" commit -q -m "main v2"
    git -C "$BWORK/repo" push -q origin main
    if (cd "$BWORK/repo" && EDEN_BATCH_NO_FETCH=1 EDEN_BATCH_EVIDENCE_DIR="$BWORK/build/evidence/batch" \
        sh tools/fleet/batch-check.sh --verify 101 105 >/dev/null 2>&1); then
        fail "batch_verify_fails_on_main_change" "--verify passed after origin/main changed"
    else
        pass "batch_verify_fails_on_main_change"
    fi
    # Restore origin/main for 4b
    git -C "$BWORK/repo" reset -q --hard "$BMAIN_SHA"
    git -C "$BWORK/repo" push -q --force origin main

    # 4b. Stacked PRs (120 contains 113) + desktop gate binary split with bad PR 130
    : > "$GATE_LOG"
    OUT_4B=$(cd "$BWORK/repo" && \
        EDEN_BATCH_NO_FETCH=1 \
        EDEN_BATCH_EVIDENCE_DIR="$BWORK/build/evidence/batch" \
        EDEN_BATCH_BUILD_CMD="$BUILD_CMD" \
        EDEN_BATCH_TEST_CMD="$TEST_CMD" \
        EDEN_BATCH_DESKTOP_GATE_CMD="$DESKTOP_CMD" \
        sh tools/fleet/batch-check.sh 120 113 130 2>&1 || true)

    if printf '%s\n' "$OUT_4B" | grep -q 'PR #113: PASS' && \
       printf '%s\n' "$OUT_4B" | grep -q 'PR #120: PASS' && \
       printf '%s\n' "$OUT_4B" | grep -q 'PR #130: FAIL'; then
        pass "batch_split_isolates_bad_desktop_pr"
    else
        fail "batch_split_isolates_bad_desktop_pr" "unexpected output: $OUT_4B"
    fi

    # Verify 113 and 120 were always tested together (never 113 without 120 or 120 without 113)
    if grep -q 'stack113.txt' "$GATE_LOG" && ! grep 'stack113.txt' "$GATE_LOG" | grep -vq 'stack120.txt'; then
        pass "batch_stacked_prs_kept_together"
    else
        fail "batch_stacked_prs_kept_together" "stacked PRs 113 and 120 were split: $(cat "$GATE_LOG")"
    fi

    if (cd "$BWORK/repo" && EDEN_BATCH_NO_FETCH=1 EDEN_BATCH_EVIDENCE_DIR="$BWORK/build/evidence/batch" \
        sh tools/fleet/batch-check.sh --verify 113 120 >/dev/null 2>&1); then
        pass "batch_verify_stacked_after_split"
    else
        fail "batch_verify_stacked_after_split" "--verify 113 120 failed after split"
    fi

    # 4c. Real test discovery (NO EDEN_BATCH_TEST_CMD): NO TEST FOUND, gate-runner-tests.list, regress-manifest.txt, step logs
    mkdir -p "$BWORK/repo/tools/tests/lib"
    cat > "$BWORK/repo/tools/tests/lib/gate-runner.sh" <<'EOF'
#!/bin/sh
echo "GATE_RUNNER_CALLED: $*"
exit 0
EOF
    cat > "$BWORK/repo/tools/tests/eden-regress.sh" <<'EOF'
#!/bin/sh
echo "EDEN_REGRESS_CALLED: $*"
exit 0
EOF
    chmod +x "$BWORK/repo/tools/tests/lib/gate-runner.sh" "$BWORK/repo/tools/tests/eden-regress.sh"
    : > "$BWORK/repo/tools/tests/lib/gate-runner-tests.list"
    : > "$BWORK/repo/tools/tests/regress-manifest.txt"
    git -C "$BWORK/repo" add tools/tests/lib/gate-runner.sh tools/tests/eden-regress.sh tools/tests/lib/gate-runner-tests.list tools/tests/regress-manifest.txt
    git -C "$BWORK/repo" commit -q -m "add test runner harnesses"
    git -C "$BWORK/repo" push -q origin main
    BMAIN2_SHA=$(git -C "$BWORK/repo" rev-parse origin/main)

    # PR 201: code change with NO test -> MUST fail with NO TEST FOUND and print log path
    make_pr 201 "$BMAIN2_SHA" "code_only.c" "int x = 1;"
    # PR 202: adds entry to gate-runner-tests.list -> MUST invoke gate-runner.sh --arch arm64 DEMO-id
    make_pr 202 "$BMAIN2_SHA" "tools/tests/lib/gate-runner-tests.list" "DEMO-id | tools/tests/demo.m | Foundation | 120"
    # PR 203: adds entry to regress-manifest.txt -> MUST invoke eden-regress.sh --tier all --arch arm64 --only REG-id
    make_pr 203 "$BMAIN2_SHA" "tools/tests/regress-manifest.txt" "tier1 | REG-id | arm64 | sh tools/tests/demo-gate.sh --arch {ARCH}"

    OUT_4C=$(cd "$BWORK/repo" && \
        EDEN_BATCH_NO_FETCH=1 \
        EDEN_BATCH_EVIDENCE_DIR="$BWORK/build/evidence/batch" \
        EDEN_BATCH_BUILD_CMD="$BUILD_CMD" \
        EDEN_BATCH_DESKTOP_GATE_CMD="$DESKTOP_CMD" \
        sh tools/fleet/batch-check.sh 201 202 203 2>&1 || true)

    if printf '%s\n' "$OUT_4C" | grep -q 'PR #201: FAIL (NO TEST FOUND)' && \
       printf '%s\n' "$OUT_4C" | grep -q '\[log: .*/unit-201-tests\.log\]'; then
        pass "batch_no_test_found_fails_with_log"
    else
        fail "batch_no_test_found_fails_with_log" "unexpected output: $OUT_4C"
    fi

    if printf '%s\n' "$OUT_4C" | grep -q 'PR #202: PASS' && \
       grep -rq 'GATE_RUNNER_CALLED: --arch arm64 DEMO-id' "$BWORK/build/evidence/batch"; then
        pass "batch_runs_gate_runner_list"
    else
        fail "batch_runs_gate_runner_list" "gate-runner.sh not invoked properly: $OUT_4C"
    fi

    if printf '%s\n' "$OUT_4C" | grep -q 'PR #203: PASS' && \
       grep -rq 'EDEN_REGRESS_CALLED: --tier all --arch arm64 --only REG-id' "$BWORK/build/evidence/batch"; then
        pass "batch_runs_regress_manifest"
    else
        fail "batch_runs_regress_manifest" "eden-regress.sh not invoked properly: $OUT_4C"
    fi
fi

printf 'SUMMARY: PASSES=%d FAILS=%d\n' "$PASSES" "$FAILS"
[ "$FAILS" -eq 0 ]
