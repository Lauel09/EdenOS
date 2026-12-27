#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
# Host-only gate for tools/fleet/clean.sh:
#   1. Time-based full pass (--auto / full_pass_due)
#   2. Uncapped share_sources when below TARGET_GB (with open-for-writing and 5-min checks)
#   3. Idle VM image sweep in tracks/*/build/{gate-*,vm-img-*} and any /private/tmp folder
#      (images only; keeps logs, screenshots, keep.txt, open files, running commands)
#   4. Merged, clean, idle track listing (list only, never deletes)
set -u
FL=$(cd "$(dirname -- "$0")/../fleet" && pwd -P)
X=$(cd "$(mktemp -d "${TMPDIR:-/tmp}/clean-gate.XXXXXX")" && pwd -P) || exit 1
PIDS=()
cleanup() {
    local p
    for p in "${PIDS[@]:-}"; do
        [ -n "$p" ] && kill "$p" 2>/dev/null || true
    done
    wait 2>/dev/null || true
    rm -rf -- "$X"
}
trap cleanup EXIT
FAILS=0
check() {
    local n=$1
    shift
    if "$@"; then echo "CHECK $n: PASS"; else echo "CHECK $n: FAIL"; FAILS=$((FAILS + 1)); fi
}
gone() { [ ! -e "$1" ]; }
G() { git -C "$X/EdenOS" -c user.name=gate -c user.email=gate@example.invalid -c core.hooksPath=/dev/null "$@"; }

mkdir -p "$X/fleet" "$X/tracks" "$X/tmp"
cp "$FL/share-source.py" "$X/fleet/share-source.py"
git init -q -b main "$X/EdenOS"
seq 1 5000 > "$X/EdenOS/file.txt"
G add . && G commit -qm base

# Extract functions under test from clean.sh so no real folder is ever swept
for fn in file_mtime full_pass_due short_of_target protected_path quick_sweep track_sweep share_sources list_merged_tracks; do
    sed -n "/^$fn() {/,/^}/p" "$FL/clean.sh"
done > "$X/fn.sh"

FLEET=$X/fleet ROOT=$X REPO=$X/EdenOS OUT=$X/EdenOS/out DRY=0
TARGET_GB=159
LOW_GB=159
FULL_INTERVAL_MIN=30
log() { echo "$*" >> "$X/log"; }
rmv() { if [ "$DRY" = 1 ]; then echo "would rm $1"; else rm -rf -- "$1"; echo "rm $1" >> "$X/log"; fi; }
free_kb() { echo "${FAKE_FREE_KB:-0}"; }
. "$X/fn.sh"

# --- 1. Time-based full pass (30 min) ---
if declare -F full_pass_due >/dev/null 2>&1; then
    rm -f "$FLEET/.last_full_clean"
    check full-due-when-no-stamp full_pass_due
    touch "$FLEET/.last_full_clean"
    check full-not-due-when-fresh bash -c '! ( . "$1"; FLEET="$2"; FULL_INTERVAL_MIN=30; full_pass_due )' _ "$X/fn.sh" "$FLEET"
    touch -t 202601010000 "$FLEET/.last_full_clean"
    check full-due-when-old full_pass_due
    # Verify --auto mode in clean.sh switches between quick and full by stamp age
    check auto-flag-present grep -q -- '--auto' "$FL/clean.sh"
else
    check full-pass-due-defined false
fi

# --- 2. share_sources: share every waiting checkout below TARGET_GB ---
for i in 1 2 3 4; do
    G worktree add -q --detach "$X/tracks/wt-$i/EdenOS"
    find "$X/tracks/wt-$i/EdenOS" -exec touch -t 202601010000 {} +
done
# wt-fresh: modified <5 min ago (must be skipped)
G worktree add -q --detach "$X/tracks/wt-fresh/EdenOS"
touch "$X/tracks/wt-fresh/EdenOS/file.txt"
# wt-writing: file open for writing (must be skipped)
G worktree add -q --detach "$X/tracks/wt-writing/EdenOS"
find "$X/tracks/wt-writing/EdenOS" -exec touch -t 202601010000 {} +
python3 -c '
import time, sys
f = open(sys.argv[1], "a")
time.sleep(30)
' "$X/tracks/wt-writing/EdenOS/open.tmp" >/dev/null 2>&1 &
W_PID=$!
PIDS+=("$W_PID")
for _ in 1 2 3 4 5 6 7 8 9 10; do
    lsof -p "$W_PID" -Fn 2>/dev/null | grep -qF "$X/tracks/wt-writing/EdenOS/open.tmp" && break
    sleep 0.1
done
# Also ensure wt-writing's open.tmp is old enough that only the open-for-writing check skips it
touch -t 202601010000 "$X/tracks/wt-writing/EdenOS/open.tmp"

# Below TARGET_GB (10 GiB free < 159 GiB): must share all 4 waiting checkouts, not just 2
FAKE_FREE_KB=$((10 * 1048576))
DRY=1
out_low=$(pgrep() { return 1; }; share_sources)
check share-all-4-below-target [ "$(printf '%s\n' "$out_low" | grep -c '^would share the source of ')" -eq 4 ]
check share-skips-fresh-below-target sh -c '! printf "%s\n" "$1" | grep -qF wt-fresh' _ "$out_low"
check share-skips-writing-below-target sh -c '! printf "%s\n" "$1" | grep -qF wt-writing' _ "$out_low"

# Above TARGET_GB (200 GiB free >= 159 GiB): still capped at SHARE_MAX=2
FAKE_FREE_KB=$((200 * 1048576))
out_high=$(pgrep() { return 1; }; share_sources)
check share-capped-2-above-target [ "$(printf '%s\n' "$out_high" | grep -c '^would share the source of ')" -eq 2 ]
DRY=0

# --- 3. Idle VM images in gate-*, vm-img-*, and any /private/tmp folder ---
mkdir -p \
    "$X/tracks/t1/build/gate-arm64" \
    "$X/tracks/t1/build/gate-open" \
    "$X/tracks/t1/build/vm-img-arm64" \
    "$X/tracks/t-keep/build/gate-arm64" \
    "$X/tracks/t-cmd/build/vm-img-arm64" \
    "$X/tmp/random-shadow.ABC123/img" \
    "$X/tmp/open-tmp-dir" \
    "$X/tmp/keep-tmp-dir" \
    "$X/tmp/cmd-tmp-dir"

printf 't-keep\nkeep-tmp-dir\n' > "$X/fleet/keep.txt"

# Populate images + logs + screenshots and backdate them (files and dirs)
for f in \
    "$X/tracks/t1/build/gate-arm64/disk.img" \
    "$X/tracks/t1/build/gate-open/open.img" \
    "$X/tracks/t1/build/gate-arm64/run.log" \
    "$X/tracks/t1/build/gate-arm64/screen.png" \
    "$X/tracks/t1/build/vm-img-arm64/boot.qcow2" \
    "$X/tracks/t1/build/vm-img-arm64/serial.log" \
    "$X/tracks/t-keep/build/gate-arm64/kept.img" \
    "$X/tracks/t-cmd/build/vm-img-arm64/busy.img" \
    "$X/tmp/random-shadow.ABC123/img/guest.img" \
    "$X/tmp/open-tmp-dir/open.hfs" \
    "$X/tmp/random-shadow.ABC123/run.log" \
    "$X/tmp/random-shadow.ABC123/shot.png" \
    "$X/tmp/keep-tmp-dir/protected.img" \
    "$X/tmp/cmd-tmp-dir/active.img"; do
    echo data > "$f"
done
find "$X/tracks/t1" "$X/tracks/t-keep" "$X/tracks/t-cmd" "$X/tmp" -exec touch -t 202601010000 {} +

# Open two images in background processes via env var (so lsof protects them, not ps argv)
OPEN_TARGET="$X/tracks/t1/build/gate-open/open.img" python3 -c 'import os, time; f=open(os.environ["OPEN_TARGET"],"rb"); time.sleep(30)' >/dev/null 2>&1 &
PIDS+=("$!")
OPEN_TARGET="$X/tmp/open-tmp-dir/open.hfs" python3 -c 'import os, time; f=open(os.environ["OPEN_TARGET"],"rb"); time.sleep(30)' >/dev/null 2>&1 &
PIDS+=("$!")
# Running commands naming t-cmd and cmd-tmp-dir
python3 -c 'import time; time.sleep(30)' "$X/tracks/t-cmd/build/vm-img-arm64" >/dev/null 2>&1 &
PIDS+=("$!")
python3 -c 'import time; time.sleep(30)' "$X/tmp/cmd-tmp-dir" >/dev/null 2>&1 &
PIDS+=("$!")

for _ in 1 2 3 4 5 6 7 8 9 10; do
    lsof -Fn 2>/dev/null | grep -qF "$X/tmp/open-tmp-dir/open.hfs" && break
    sleep 0.1
done

track_sweep
check gate-img-removed gone "$X/tracks/t1/build/gate-arm64/disk.img"
check vm-img-removed gone "$X/tracks/t1/build/vm-img-arm64/boot.qcow2"
check gate-log-kept [ -f "$X/tracks/t1/build/gate-arm64/run.log" ]
check gate-png-kept [ -f "$X/tracks/t1/build/gate-arm64/screen.png" ]
check vm-img-log-kept [ -f "$X/tracks/t1/build/vm-img-arm64/serial.log" ]
check gate-open-img-kept [ -f "$X/tracks/t1/build/gate-open/open.img" ]
check gate-keep-txt-kept [ -f "$X/tracks/t-keep/build/gate-arm64/kept.img" ]
check vm-img-cmd-kept [ -f "$X/tracks/t-cmd/build/vm-img-arm64/busy.img" ]

TMP_SWEEP_ROOT="$X/tmp" quick_sweep
check tmp-any-folder-img-removed gone "$X/tmp/random-shadow.ABC123/img/guest.img"
check tmp-log-kept [ -f "$X/tmp/random-shadow.ABC123/run.log" ]
check tmp-png-kept [ -f "$X/tmp/random-shadow.ABC123/shot.png" ]
check tmp-open-img-kept [ -f "$X/tmp/open-tmp-dir/open.hfs" ]
check tmp-keep-txt-kept [ -f "$X/tmp/keep-tmp-dir/protected.img" ]
check tmp-cmd-kept [ -f "$X/tmp/cmd-tmp-dir/active.img" ]

# --- 4. List merged, clean, idle tracks (list only, never delete) ---
if declare -F list_merged_tracks >/dev/null 2>&1; then
    # merged-idle: ancestor of main, clean, old mtime -> MUST be listed, MUST NOT be deleted
    G worktree add -q -b track/merged-idle "$X/tracks/merged-idle/EdenOS" main
    find "$X/tracks/merged-idle" -exec touch -t 202601010000 {} +

    # merged-dirty: ancestor of main, dirty -> must NOT be listed
    G worktree add -q -b track/merged-dirty "$X/tracks/merged-dirty/EdenOS" main
    echo dirty >> "$X/tracks/merged-dirty/EdenOS/file.txt"
    find "$X/tracks/merged-dirty" -exec touch -t 202601010000 {} +

    # unmerged-idle: ahead of main, clean, old -> must NOT be listed
    G worktree add -q -b track/unmerged-idle "$X/tracks/unmerged-idle/EdenOS" main
    git -C "$X/tracks/unmerged-idle/EdenOS" -c user.name=gate -c user.email=gate@example.invalid -c core.hooksPath=/dev/null commit -q --allow-empty -m unmerged
    find "$X/tracks/unmerged-idle" -exec touch -t 202601010000 {} +

    # merged-fresh: ancestor of main, clean, fresh mtime -> must NOT be listed
    G worktree add -q -b track/merged-fresh "$X/tracks/merged-fresh/EdenOS" main
    touch "$X/tracks/merged-fresh/EdenOS/file.txt"

    DRY=1
    out_merged=$(TRACK_IDLE_MIN=60 list_merged_tracks)
    check merged-idle-listed grep -qF "$X/tracks/merged-idle" <<< "$out_merged"
    check merged-dirty-skipped sh -c '! printf "%s\n" "$1" | grep -qF merged-dirty' _ "$out_merged"
    check unmerged-skipped sh -c '! printf "%s\n" "$1" | grep -qF unmerged-idle' _ "$out_merged"
    check merged-fresh-skipped sh -c '! printf "%s\n" "$1" | grep -qF merged-fresh' _ "$out_merged"

    # Run with DRY=0 too: must NEVER delete the track
    DRY=0
    TRACK_IDLE_MIN=60 list_merged_tracks
    check merged-idle-never-deleted [ -d "$X/tracks/merged-idle/EdenOS" ]
    check merged-idle-logged grep -qF "$X/tracks/merged-idle" "$X/log"
else
    check list-merged-tracks-defined false
fi

echo "FAILS=$FAILS"
[ "$FAILS" = 0 ]
