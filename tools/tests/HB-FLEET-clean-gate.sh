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
for fn in file_mtime full_pass_due short_of_target protected_path holds_worktree has_persistent_vm is_staging_root dir_private_bytes notify_user alert_urgent track_free_drop quick_sweep track_sweep tmp_sweep full_tmp_sweep reclaim_to_target share_sources list_merged_tracks; do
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
    "$X/tmp/claude-501/session" \
    "$X/tmp/eden-desktop-persist/arm64" \
    "$X/tmp/eden-desktop-persist/amd64" \
    "$X/tmp/eden-ephemeral/arm64" \
    "$X/tmp/old-persist-dir" \
    "$X/tmp/old-unmarked-dir" \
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
    "$X/tmp/claude-501/session/claude.img" \
    "$X/tmp/eden-desktop-persist/arm64/.persistent-vm" \
    "$X/tmp/eden-desktop-persist/arm64/desktop.img" \
    "$X/tmp/eden-desktop-persist/amd64/ephemeral.img" \
    "$X/tmp/eden-ephemeral/arm64/desktop.img" \
    "$X/tmp/old-persist-dir/.persistent-vm" \
    "$X/tmp/old-persist-dir/saved.img" \
    "$X/tmp/old-unmarked-dir/stale.img" \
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

mkdir -p "$X/empty-tmp"
TMP_SWEEP_ROOT="$X/tmp" USER_TMP_SWEEP_ROOT="$X/empty-tmp" quick_sweep
check tmp-any-folder-img-removed gone "$X/tmp/random-shadow.ABC123/img/guest.img"
check tmp-claude-skipped [ -f "$X/tmp/claude-501/session/claude.img" ]
check tmp-persistent-quick-kept [ -f "$X/tmp/eden-desktop-persist/arm64/desktop.img" ]
check tmp-unmarked-sibling-quick-removed gone "$X/tmp/eden-desktop-persist/amd64/ephemeral.img"
check tmp-unmarked-eden-quick-removed gone "$X/tmp/eden-ephemeral/arm64/desktop.img"
check tmp-log-kept [ -f "$X/tmp/random-shadow.ABC123/run.log" ]
check tmp-png-kept [ -f "$X/tmp/random-shadow.ABC123/shot.png" ]
check tmp-open-img-kept [ -f "$X/tmp/open-tmp-dir/open.hfs" ]
check tmp-keep-txt-kept [ -f "$X/tmp/keep-tmp-dir/protected.img" ]
check tmp-cmd-kept [ -f "$X/tmp/cmd-tmp-dir/active.img" ]

# Full-pass /private/tmp sweeps must also skip persistent VMs while removing unmarked dirs
# (re-backdate after quick_sweep deleted images inside those dirs, updating dir mtime)
find "$X/tmp" -exec touch -t 202601010000 {} +
TMP_SWEEP_ROOT="$X/tmp" full_tmp_sweep
check full-eden-persistent-kept [ -f "$X/tmp/eden-desktop-persist/arm64/desktop.img" ]
check full-eden-ephemeral-removed gone "$X/tmp/eden-ephemeral"

find "$X/tmp" -exec touch -t 202601010000 {} +
TMP_SWEEP_ROOT="$X/tmp" tmp_sweep
check full-tmp-persistent-kept [ -f "$X/tmp/old-persist-dir/saved.img" ]
check full-tmp-unmarked-removed gone "$X/tmp/old-unmarked-dir"

check eden-desktop-writes-persistent-marker grep -q '\.persistent-vm' "$FL/../qemu/eden-desktop.sh"
check eden-desktop-clears-persistent-on-rebuild grep -q 'rm -f "\$PERSISTENT_MARK"' "$FL/../qemu/eden-desktop.sh"

# --- 5. User temp (DARWIN_USER_TEMP_DIR) including opencode/ image sweep ---
mkdir -p \
    "$X/usertmp/opencode/old-run/worktree" \
    "$X/usertmp/opencode/active-run" \
    "$X/usertmp/opencode/open-run" \
    "$X/usertmp/opencode/cmd-run" \
    "$X/usertmp/opencode/keep-usertmp" \
    "$X/usertmp/opencode/persist-vm"
printf 'keep-usertmp\n' >> "$X/fleet/keep.txt"
for f in \
    "$X/usertmp/opencode/old-run/guest.img" \
    "$X/usertmp/opencode/old-run/boot.qcow2" \
    "$X/usertmp/opencode/old-run/root.hfs" \
    "$X/usertmp/opencode/old-run/run.log" \
    "$X/usertmp/opencode/old-run/worktree/file.txt" \
    "$X/usertmp/opencode/active-run/busy.img" \
    "$X/usertmp/opencode/open-run/open.img" \
    "$X/usertmp/opencode/cmd-run/cmd.img" \
    "$X/usertmp/opencode/keep-usertmp/kept.img" \
    "$X/usertmp/opencode/persist-vm/.persistent-vm" \
    "$X/usertmp/opencode/persist-vm/saved.img"; do
    echo data > "$f"
done
find "$X/usertmp" -exec touch -t 202601010000 {} +
echo fresh > "$X/usertmp/opencode/active-run/run.log"
OPEN_TARGET="$X/usertmp/opencode/open-run/open.img" python3 -c 'import os, time; f=open(os.environ["OPEN_TARGET"],"rb"); time.sleep(30)' >/dev/null 2>&1 &
PIDS+=("$!")
python3 -c 'import time; time.sleep(30)' "$X/usertmp/opencode/cmd-run" >/dev/null 2>&1 &
PIDS+=("$!")
for _ in 1 2 3 4 5 6 7 8 9 10; do
    lsof -Fn 2>/dev/null | grep -qF "$X/usertmp/opencode/open-run/open.img" && break
    sleep 0.1
done
TMP_SWEEP_ROOT="$X/empty-tmp" USER_TMP_SWEEP_ROOT="$X/usertmp" quick_sweep
check usertmp-opencode-img-removed gone "$X/usertmp/opencode/old-run/guest.img"
check usertmp-opencode-qcow2-removed gone "$X/usertmp/opencode/old-run/boot.qcow2"
check usertmp-opencode-hfs-removed gone "$X/usertmp/opencode/old-run/root.hfs"
check usertmp-opencode-log-kept [ -f "$X/usertmp/opencode/old-run/run.log" ]
check usertmp-opencode-worktree-kept [ -f "$X/usertmp/opencode/old-run/worktree/file.txt" ]
check usertmp-opencode-active-sibling-kept [ -f "$X/usertmp/opencode/active-run/busy.img" ]
check usertmp-opencode-open-kept [ -f "$X/usertmp/opencode/open-run/open.img" ]
check usertmp-opencode-cmd-kept [ -f "$X/usertmp/opencode/cmd-run/cmd.img" ]
check usertmp-opencode-keep-txt-kept [ -f "$X/usertmp/opencode/keep-usertmp/kept.img" ]
check usertmp-opencode-persistent-kept [ -f "$X/usertmp/opencode/persist-vm/saved.img" ]

# --- 6. Cache trim: ATTR_CMNEXT_PRIVATESIZE + once-a-day throttle ---
if declare -F dir_private_bytes >/dev/null 2>&1; then
    mkdir -p "$X/build/ccache" "$X/tracks/t-clone/build/ccache" "$X/tracks/t-priv/build/ccache"
    dd if=/dev/zero of="$X/build/ccache/shared.o" bs=1048576 count=2 2>/dev/null
    cp -c "$X/build/ccache/shared.o" "$X/tracks/t-clone/build/ccache/shared.o"
    dd if=/dev/zero of="$X/tracks/t-priv/build/ccache/own.o" bs=1048576 count=2 2>/dev/null
    clone_priv=$(dir_private_bytes "$X/tracks/t-clone/build/ccache")
    own_priv=$(dir_private_bytes "$X/tracks/t-priv/build/ccache")
    check ccache-cloned-private-zero [ "${clone_priv:-999}" -eq 0 ]
    check ccache-own-private-nonzero [ "${own_priv:-0}" -ge 2097152 ]
    FAKE_FREE_KB=$((10 * 1048576))
    rm -f "$FLEET/.ccache_trim"
    DRY=1
    out_trim=$(CCACHE_MIN_PRIVATE_MB=1 reclaim_to_target)
    check ccache-trim-skips-cloned sh -c '! printf "%s\n" "$1" | grep -qF t-clone' _ "$out_trim"
    check ccache-trim-includes-private grep -qF t-priv <<< "$out_trim"
    # 2-hour-old stamp must still block trimming (once a day = 1440 min, not 10 min)
    touch -t "$(python3 -c 'import time; print(time.strftime("%Y%m%d%H%M", time.localtime(time.time()-7200)))')" "$FLEET/.ccache_trim"
    out_trim_2h=$(CCACHE_MIN_PRIVATE_MB=1 reclaim_to_target)
    check ccache-trim-throttled-daily sh -c '! printf "%s\n" "$1" | grep -qF "would trim"' _ "$out_trim_2h"
    DRY=0
else
    check dir-private-bytes-defined false
fi

# --- 7. Separate lock: image cleanup runs even while slow full lock is held ---
mkdir -p "$X/fleet/.clean_full_lock" "$X/tmp-lock/idle-gate"
python3 -c 'import time; time.sleep(30)' >/dev/null 2>&1 &
LOCK_PID=$!
PIDS+=("$LOCK_PID")
echo "$LOCK_PID" > "$X/fleet/.clean_full_lock/pid"
echo data > "$X/tmp-lock/idle-gate/stale.img"
find "$X/tmp-lock" -exec touch -t 202601010000 {} +
FLEET_DIR="$X/fleet" LANE_DIR="$X/EdenOS" TMP_SWEEP_ROOT="$X/tmp-lock" USER_TMP_SWEEP_ROOT="$X/empty-tmp" \
    bash "$FL/clean.sh" --quick >/dev/null 2>&1 || true
check full-lock-separate grep -q '\.clean_full_lock' "$FL/clean.sh"
check quick-not-blocked-by-full-lock gone "$X/tmp-lock/idle-gate/stale.img"
rm -rf "$X/fleet/.clean_full_lock"

# --- 8. Below 40 GiB free: 1-min idle sweep + urgent notification ---
mkdir -p "$X/tmp-urgent/recent-vm" "$X/tracks/t1/build/gate-urgent"
echo data > "$X/tmp-urgent/recent-vm/disk.img"
echo data > "$X/tracks/t1/build/gate-urgent/disk.img"
two_min_ago=$(python3 -c 'import time; print(time.strftime("%Y%m%d%H%M.%S", time.localtime(time.time()-130)))')
touch -t "$two_min_ago" "$X/tmp-urgent/recent-vm/disk.img" "$X/tmp-urgent/recent-vm" "$X/tracks/t1/build/gate-urgent/disk.img" "$X/tracks/t1/build/gate-urgent"
FAKE_FREE_KB=$((35 * 1048576))
START_KB=$FAKE_FREE_KB
TMP_SWEEP_ROOT="$X/tmp-urgent" USER_TMP_SWEEP_ROOT="$X/empty-tmp" quick_sweep
track_sweep
check urgent-tmp-1min-removed gone "$X/tmp-urgent/recent-vm/disk.img"
check urgent-track-1min-removed gone "$X/tracks/t1/build/gate-urgent/disk.img"
if declare -F alert_urgent >/dev/null 2>&1; then
    rm -f "$FLEET/.urgent_space_alert" "$X/urgent-notified"
    notify_user() { printf '%s: %s\n' "$1" "$2" > "$X/urgent-notified"; }
    alert_urgent
    check urgent-notification-sent [ -s "$X/urgent-notified" ]
else
    check alert-urgent-defined false
fi

# --- 9. mkimage.sh uses cp -cR with fallback; eden-desktop.sh skips desktop.img ---
check mkimage-uses-cp-cR grep -q 'cp -cR' "$FL/../mkimage.sh"
check eden-desktop-uses-low-disk-sidecars grep -q -- '--low-disk-sidecars' "$FL/../qemu/eden-desktop.sh"

# --- 10. .persistent-vm respected by track_sweep, reclaim_to_target, and out/evidence loop ---
mkdir -p "$X/tracks/t1/build/gate-persist" "$X/tracks/t1/build/live/img" "$X/build/evidence/persist-ev"
touch "$X/tracks/t1/build/gate-persist/.persistent-vm" \
      "$X/tracks/t1/build/live/img/.persistent-vm" \
      "$X/build/evidence/persist-ev/.persistent-vm"
echo data > "$X/tracks/t1/build/gate-persist/disk.img"
echo data > "$X/tracks/t1/build/live/img/disk.img"
echo data > "$X/build/evidence/persist-ev/disk.img"
find "$X/tracks/t1/build/gate-persist" "$X/tracks/t1/build/live/img" "$X/build/evidence/persist-ev" \
    -exec touch -t 202601010000 {} +
FAKE_FREE_KB=$((10 * 1048576))
START_KB=$FAKE_FREE_KB
DRY=0
track_sweep
check track-sweep-persistent-kept [ -f "$X/tracks/t1/build/gate-persist/disk.img" ]
reclaim_to_target
check reclaim-persistent-kept [ -f "$X/tracks/t1/build/live/img/disk.img" ]
FLEET_DIR="$X/fleet" LANE_DIR="$X/EdenOS" TMP_SWEEP_ROOT="$X/empty-tmp" USER_TMP_SWEEP_ROOT="$X/empty-tmp" \
    IMG_AGE_MIN=10 bash "$FL/clean.sh" >/dev/null 2>&1 || true
check evidence-loop-persistent-kept [ -f "$X/build/evidence/persist-ev/disk.img" ]

# --- 11. Staging root fixture .img files with old mtime are never deleted ---
mkdir -p "$X/tmp-stage/run/.stage-root.123/usr/local/share/p8-fs-2-fixtures" \
         "$X/tracks/t1/build/evidence/.stage-root.456/usr/local/share/p8-fs-2-fixtures" \
         "$X/build/evidence/.stage-root.789/usr/local/share/p8-fs-2-fixtures"
echo fixture > "$X/tmp-stage/run/.stage-root.123/usr/local/share/p8-fs-2-fixtures/test_apfs.img"
echo fixture > "$X/tracks/t1/build/evidence/.stage-root.456/usr/local/share/p8-fs-2-fixtures/test_apfs.img"
echo fixture > "$X/build/evidence/.stage-root.789/usr/local/share/p8-fs-2-fixtures/test_apfs.img"
find "$X/tmp-stage" "$X/tracks/t1/build/evidence/.stage-root.456" "$X/build/evidence/.stage-root.789" \
    -exec touch -t 202601010000 {} +
TMP_SWEEP_ROOT="$X/tmp-stage" USER_TMP_SWEEP_ROOT="$X/empty-tmp" quick_sweep
track_sweep
FLEET_DIR="$X/fleet" LANE_DIR="$X/EdenOS" TMP_SWEEP_ROOT="$X/empty-tmp" USER_TMP_SWEEP_ROOT="$X/empty-tmp" \
    IMG_AGE_MIN=10 bash "$FL/clean.sh" >/dev/null 2>&1 || true
check quick-stage-root-img-kept [ -f "$X/tmp-stage/run/.stage-root.123/usr/local/share/p8-fs-2-fixtures/test_apfs.img" ]
check track-stage-root-img-kept [ -f "$X/tracks/t1/build/evidence/.stage-root.456/usr/local/share/p8-fs-2-fixtures/test_apfs.img" ]
check evidence-stage-root-img-kept [ -f "$X/build/evidence/.stage-root.789/usr/local/share/p8-fs-2-fixtures/test_apfs.img" ]

# --- 12. mkimage.sh resolves symlinked --root so staging writes never mutate caller dir ---
mkdir -p "$X/mk-real-root"
echo hello > "$X/mk-real-root/a.txt"
ln -s a.txt "$X/mk-real-root/rel.txt"
ln -s "$X/mk-real-root" "$X/mk-link-root"
sh "$FL/../mkimage.sh" --arch x86_64 --format iso --root "$X/mk-link-root" \
    -o "$X/mk-link.iso" --backend python --no-checksum >/dev/null 2>&1 || true
check mkimage-symlink-root-iso-built [ -s "$X/mk-link.iso" ]
check mkimage-symlink-root-caller-unmodified [ -L "$X/mk-real-root/rel.txt" ]

# --- 13. user_tmp sweep reaches depth 6 (opencode/evidence-appfix/...) and depth 8 ---
mkdir -p "$X/utmp-deep/opencode/evidence-appfix/89/after-gate-out/arm64" \
         "$X/utmp-deep/opencode/d2/d3/d4/d5/d6/d7"
echo img6 > "$X/utmp-deep/opencode/evidence-appfix/89/after-gate-out/arm64/gate.img"
echo log6 > "$X/utmp-deep/opencode/evidence-appfix/89/after-gate-out/arm64/gate.log"
echo img8 > "$X/utmp-deep/opencode/d2/d3/d4/d5/d6/d7/deep.img"
echo log8 > "$X/utmp-deep/opencode/d2/d3/d4/d5/d6/d7/deep.log"
find "$X/utmp-deep" -exec touch -t 202601010000 {} +
DRY=0
TMP_SWEEP_ROOT="$X/empty-tmp" USER_TMP_SWEEP_ROOT="$X/utmp-deep" quick_sweep
check utmp-depth6-img-removed gone "$X/utmp-deep/opencode/evidence-appfix/89/after-gate-out/arm64/gate.img"
check utmp-depth6-log-kept [ -f "$X/utmp-deep/opencode/evidence-appfix/89/after-gate-out/arm64/gate.log" ]
check utmp-depth8-img-removed gone "$X/utmp-deep/opencode/d2/d3/d4/d5/d6/d7/deep.img"
check utmp-depth8-log-kept [ -f "$X/utmp-deep/opencode/d2/d3/d4/d5/d6/d7/deep.log" ]

# --- 14. Sweep idle images in /private/tmp/claude-*/s/*/scratchpad after 6 hours (images only) ---
mkdir -p "$X/tmp-claude/claude-501/s/sess1/scratchpad/sub" \
         "$X/tmp-claude/claude-501/s/sess2/scratchpad" \
         "$X/tmp-claude/claude-501/other"
echo oldimg > "$X/tmp-claude/claude-501/s/sess1/scratchpad/sub/stale.img"
echo notes  > "$X/tmp-claude/claude-501/s/sess1/scratchpad/sub/notes.txt"
echo fresh  > "$X/tmp-claude/claude-501/s/sess2/scratchpad/recent.img"
echo other  > "$X/tmp-claude/claude-501/other/outside.img"
touch -t 202601010000 \
    "$X/tmp-claude/claude-501/s/sess1/scratchpad/sub/stale.img" \
    "$X/tmp-claude/claude-501/s/sess1/scratchpad/sub/notes.txt" \
    "$X/tmp-claude/claude-501/other/outside.img"
touch "$X/tmp-claude/claude-501/s/sess2/scratchpad/recent.img"
DRY=0
TMP_SWEEP_ROOT="$X/tmp-claude" USER_TMP_SWEEP_ROOT="$X/empty-tmp" quick_sweep
check claude-scratchpad-old-img-removed gone "$X/tmp-claude/claude-501/s/sess1/scratchpad/sub/stale.img"
check claude-scratchpad-other-file-kept [ -f "$X/tmp-claude/claude-501/s/sess1/scratchpad/sub/notes.txt" ]
check claude-scratchpad-fresh-img-kept [ -f "$X/tmp-claude/claude-501/s/sess2/scratchpad/recent.img" ]
check claude-outside-scratchpad-kept [ -f "$X/tmp-claude/claude-501/other/outside.img" ]

# --- 15. Log top 5 growing folders when free space drops >10 GiB in 15 minutes ---
if declare -F track_free_drop >/dev/null 2>&1; then
    rm -f "$FLEET/.free_history" "$FLEET/.drop_alert_stamp" "$X/drop.log"
    mkdir -p "$X/drop-root/f1" "$X/drop-root/f2" "$X/drop-root/f3" \
             "$X/drop-root/f4" "$X/drop-root/f5" "$X/drop-root/f6"
    dd if=/dev/zero of="$X/drop-root/f1/a.bin" bs=1024 count=600 2>/dev/null
    dd if=/dev/zero of="$X/drop-root/f2/a.bin" bs=1024 count=500 2>/dev/null
    dd if=/dev/zero of="$X/drop-root/f3/a.bin" bs=1024 count=400 2>/dev/null
    dd if=/dev/zero of="$X/drop-root/f4/a.bin" bs=1024 count=300 2>/dev/null
    dd if=/dev/zero of="$X/drop-root/f5/a.bin" bs=1024 count=200 2>/dev/null
    dd if=/dev/zero of="$X/drop-root/f6/a.bin" bs=1024 count=100 2>/dev/null
    : > "$X/log"
    # Seed a 100 GiB sample 5 min ago, then drop to 85 GiB (>10 GiB drop in <=15 min)
    printf '%s %s\n' "$(( $(date +%s) - 300 ))" "$((100 * 1048576))" > "$FLEET/.free_history"
    FAKE_FREE_KB=$((85 * 1048576)) DROP_WATCH_ROOTS="$X/drop-root" track_free_drop
    check drop-alert-logged grep -qF "DROP:" "$X/log"
    check drop-top5-includes-f1 grep -qF "$X/drop-root/f1" "$X/log"
    check drop-top5-includes-f5 grep -qF "$X/drop-root/f5" "$X/log"
    check drop-top5-excludes-f6 sh -c '! grep -qF "$1" "$2"' _ "$X/drop-root/f6" "$X/log"
else
    check track-free-drop-defined false
fi

# --- 16. track_sweep sweeps tracks/*/out and tracks/*/EdenOS/out idle images only ---
# Keeps logs/screenshots, open files, running commands, keep.txt, .persistent-vm,
# tracks/*/artifacts, and .A4-image-cache.
mkdir -p \
    "$X/tracks/t-out/out/nested/deep" \
    "$X/tracks/t-out/out/persist" \
    "$X/tracks/t-out/out/.A4-image-cache" \
    "$X/tracks/t-out/EdenOS/out" \
    "$X/tracks/t-out2/out" \
    "$X/tracks/t-out2/EdenOS/out/nested" \
    "$X/tracks/t-out2/EdenOS/out/persist/child" \
    "$X/tracks/t-out2/EdenOS/out/.A4-image-cache/cache" \
    "$X/tracks/t-out-open/out" \
    "$X/tracks/t-out-cmd/out/busy-dir" \
    "$X/tracks/t-out-keep/out" \
    "$X/tracks/t-out-art/artifacts/nested"
printf 't-out-keep\n' >> "$X/fleet/keep.txt"
for f in \
    "$X/tracks/t-out/out/gate.img" \
    "$X/tracks/t-out/out/nested/disk.qcow2" \
    "$X/tracks/t-out/out/nested/deep/fixture.hfs" \
    "$X/tracks/t-out/out/run.log" \
    "$X/tracks/t-out/out/screen.png" \
    "$X/tracks/t-out/out/persist/.persistent-vm" \
    "$X/tracks/t-out/out/persist/disk.img" \
    "$X/tracks/t-out/out/.A4-image-cache/keep-cache.img" \
    "$X/tracks/t-out/EdenOS/out/old.hfs" \
    "$X/tracks/t-out2/out/gate2.img" \
    "$X/tracks/t-out2/EdenOS/out/gate3.img" \
    "$X/tracks/t-out2/EdenOS/out/nested/boot.qcow2" \
    "$X/tracks/t-out2/EdenOS/out/serial.log" \
    "$X/tracks/t-out2/EdenOS/out/persist/.persistent-vm" \
    "$X/tracks/t-out2/EdenOS/out/persist/child/nested.img" \
    "$X/tracks/t-out2/EdenOS/out/.A4-image-cache/cache/keep-cache2.qcow2" \
    "$X/tracks/t-out-open/out/open.img" \
    "$X/tracks/t-out-cmd/out/busy-dir/busy.img" \
    "$X/tracks/t-out-keep/out/kept.img" \
    "$X/tracks/t-out-art/artifacts/keep-art.img" \
    "$X/tracks/t-out-art/artifacts/nested/keep-art.hfs"; do
    echo data > "$f"
done
find "$X/tracks"/t-out* -exec touch -t 202601010000 {} +
OPEN_TARGET="$X/tracks/t-out-open/out/open.img" python3 -c 'import os, time; f=open(os.environ["OPEN_TARGET"],"rb"); time.sleep(30)' >/dev/null 2>&1 &
PIDS+=("$!")
python3 -c 'import time; time.sleep(30)' "$X/tracks/t-out-cmd/out/busy-dir" >/dev/null 2>&1 &
PIDS+=("$!")
for _ in 1 2 3 4 5 6 7 8 9 10; do
    lsof -Fn 2>/dev/null | grep -qF "$X/tracks/t-out-open/out/open.img" && break
    sleep 0.1
done
DRY=0
track_sweep
check out-img-removed gone "$X/tracks/t-out/out/gate.img"
check out-qcow2-removed gone "$X/tracks/t-out/out/nested/disk.qcow2"
check out-hfs-removed gone "$X/tracks/t-out/out/nested/deep/fixture.hfs"
check out-edenos-out-img-removed gone "$X/tracks/t-out/EdenOS/out/old.hfs"
check out-second-img-removed gone "$X/tracks/t-out2/out/gate2.img"
check edenos-out-img-removed gone "$X/tracks/t-out2/EdenOS/out/gate3.img"
check edenos-out-qcow2-removed gone "$X/tracks/t-out2/EdenOS/out/nested/boot.qcow2"
check out-log-kept [ -f "$X/tracks/t-out/out/run.log" ]
check out-png-kept [ -f "$X/tracks/t-out/out/screen.png" ]
check edenos-out-log-kept [ -f "$X/tracks/t-out2/EdenOS/out/serial.log" ]
check out-persistent-kept [ -f "$X/tracks/t-out/out/persist/disk.img" ]
check edenos-out-persistent-child-kept [ -f "$X/tracks/t-out2/EdenOS/out/persist/child/nested.img" ]
check out-open-img-kept [ -f "$X/tracks/t-out-open/out/open.img" ]
check out-cmd-img-kept [ -f "$X/tracks/t-out-cmd/out/busy-dir/busy.img" ]
check out-keep-txt-img-kept [ -f "$X/tracks/t-out-keep/out/kept.img" ]
check artifacts-img-kept [ -f "$X/tracks/t-out-art/artifacts/keep-art.img" ]
check artifacts-hfs-kept [ -f "$X/tracks/t-out-art/artifacts/nested/keep-art.hfs" ]
check a4-cache-img-kept [ -f "$X/tracks/t-out/out/.A4-image-cache/keep-cache.img" ]
check edenos-a4-cache-img-kept [ -f "$X/tracks/t-out2/EdenOS/out/.A4-image-cache/cache/keep-cache2.qcow2" ]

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

# --- 17. Extended track_sweep / reclaim_to_target / user_tmp opencode full sweep / drop outside lock ---
mkdir -p \
    "$X/tracks/t-ext/build/debug-img" \
    "$X/tracks/t-ext/build/test148-out2/img" \
    "$X/tracks/t-ext/build/images/amd64" \
    "$X/tracks/t-ext/build/manual-check-after/img" \
    "$X/tracks/t-ext/build/persist-img" \
    "$X/build/manual-check-1227/main-img" \
    "$X/utmp-full/opencode/stale-cache" \
    "$X/utmp-full/opencode/fresh-cache" \
    "$X/utmp-full/opencode/persist-cache"
for f in \
    "$X/tracks/t-ext/build/debug-img/desktop.hfs.img" \
    "$X/tracks/t-ext/build/debug-img/run.log" \
    "$X/tracks/t-ext/build/test148-out2/img/desktop.hfs.img" \
    "$X/tracks/t-ext/build/images/amd64/edenos-amd64.img" \
    "$X/tracks/t-ext/build/manual-check-after/img/desktop.hfs.img" \
    "$X/tracks/t-ext/build/persist-img/.persistent-vm" \
    "$X/tracks/t-ext/build/persist-img/saved.img" \
    "$X/build/manual-check-1227/main-img/desktop.hfs.img" \
    "$X/utmp-full/opencode/stale-cache/blob.o" \
    "$X/utmp-full/opencode/fresh-cache/blob.o" \
    "$X/utmp-full/opencode/persist-cache/.persistent-vm" \
    "$X/utmp-full/opencode/persist-cache/saved.img"; do
    echo data > "$f"
done
find "$X/tracks/t-ext" "$X/build/manual-check-1227" "$X/utmp-full" -exec touch -t 202601010000 {} +
touch "$X/utmp-full/opencode/fresh-cache/blob.o" "$X/utmp-full/opencode/fresh-cache"
DRY=0
track_sweep
check ext-debug-img-removed gone "$X/tracks/t-ext/build/debug-img/desktop.hfs.img"
check ext-debug-img-log-kept [ -f "$X/tracks/t-ext/build/debug-img/run.log" ]
check ext-out-img-removed gone "$X/tracks/t-ext/build/test148-out2/img/desktop.hfs.img"
check ext-images-deliverable-kept [ -f "$X/tracks/t-ext/build/images/amd64/edenos-amd64.img" ]
check ext-manual-check-removed gone "$X/tracks/t-ext/build/manual-check-after/img/desktop.hfs.img"
check ext-persist-img-kept [ -f "$X/tracks/t-ext/build/persist-img/saved.img" ]

FAKE_FREE_KB=$((10 * 1048576))
START_KB=$FAKE_FREE_KB
reclaim_to_target
check reclaim-manual-check-img-removed gone "$X/build/manual-check-1227/main-img/desktop.hfs.img"
check reclaim-images-deliverable-kept [ -f "$X/tracks/t-ext/build/images/amd64/edenos-amd64.img" ]

TMP_SWEEP_ROOT="$X/empty-tmp" USER_TMP_SWEEP_ROOT="$X/utmp-full" tmp_sweep
check tmp-sweep-opencode-stale-removed gone "$X/utmp-full/opencode/stale-cache"
check tmp-sweep-opencode-fresh-kept [ -d "$X/utmp-full/opencode/fresh-cache" ]
check tmp-sweep-opencode-persist-kept [ -f "$X/utmp-full/opencode/persist-cache/saved.img" ]

check drop-outside-quick-lock python3 -c '
s = open(r"'"$FL"'/clean.sh").read()
i_rel = s.index("release_lock \"$QUICK_LOCK\"")
i_drop = s.rindex("track_free_drop")
assert i_drop > i_rel
'

echo "FAILS=$FAILS"
[ "$FAILS" = 0 ]
