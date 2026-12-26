#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
# Host-only gate: share-source.py keeps a checkout as it is, and the worktree sweep and log
# compression of clean.sh lose nothing. Works in a small repository of its own and needs no EdenOS
# toolchain, so it does not use lib/gate-common.sh.
set -u
FL=$(cd "$(dirname -- "$0")/../fleet" && pwd -P)
X=$(cd "$(mktemp -d "${TMPDIR:-/tmp}/disk-sharing.XXXXXX")" && pwd -P) || exit 1
CWD_PID=""
trap '[ -z "$CWD_PID" ] || kill "$CWD_PID" 2>/dev/null || true; rm -rf -- "$X"' EXIT
FAILS=0
check() { # name, command...
    local n=$1
    shift
    if "$@"; then echo "CHECK $n: PASS"; else echo "CHECK $n: FAIL"; FAILS=$((FAILS + 1)); fi
}
gone() { [ ! -e "$1" ]; }
G() { git -C "$X/EdenOS" -c user.name=gate -c user.email=gate@example.invalid -c core.hooksPath=/dev/null "$@"; }

mkdir -p "$X/fleet" "$X/build/evidence" "$X/w"
git init -q -b main "$X/EdenOS"
for f in same edited removed run.sh; do seq 1 20000 > "$X/EdenOS/$f"; done
chmod 755 "$X/EdenOS/run.sh"
G add . && G commit -qm base

# 1. sharing
W=$X/w/share/EdenOS
G worktree add -q --detach "$W"
touch -t 202601020304 "$W/same"
echo mine >> "$W/edited"
echo new > "$W/untracked"
rm "$W/removed"
ino=$(stat -f %i "$W/same")
edited=$(stat -f %i "$W/edited")
snap() { (cd "$W" && stat -f '%N %p %z %m' same edited run.sh untracked && cat same edited run.sh untracked | md5 && git status --porcelain); }
touch -t 202601020305 "$W/same" "$W/run.sh" # after git last looked, as track.sh does
before=$(snap)
touch -t 202601020306 "$W/same" "$W/run.sh"
times=$(stat -f '%N %m' "$W/same" "$W/run.sh")
out=$(/usr/bin/python3 "$FL/share-source.py" "$X/EdenOS" "$W")
check share-runs [ $? = 0 ]
echo "$out"
check new-times-still-shared grep -q ': 2 of 2 files shared' <<< "$out"
check times-kept [ "$(stat -f '%N %m' "$W/same" "$W/run.sh")" = "$times" ]
touch -t 202601020305 "$W/same" "$W/run.sh"
check checkout-unchanged [ "$(snap)" = "$before" ]
check same-file-replaced [ "$(stat -f %i "$W/same")" != "$ino" ]
check edited-file-untouched [ "$(stat -f %i "$W/edited")" = "$edited" ]
check no-work-folder-left [ -z "$(find "$X/w/share" -name '.share-source*')" ]
echo later >> "$W/same"
check later-edit-stays-in-checkout [ "$(tail -1 "$X/EdenOS/same")" = 20000 ]

# 2. clean.sh functions, taken from the script so that no real folder is swept
for fn in holds_worktree worktree_sweep compress_logs protected_path; do
    sed -n "/^$fn() {/,/^}/p" "$FL/clean.sh"
done > "$X/fn.sh"
FLEET=$X/fleet ROOT=$X REPO=$X/EdenOS OUT=$X/EdenOS/out DRY=0
log() { echo "$*" >> "$X/log"; }
rmv() { rm -rf -- "$1"; }
. "$X/fn.sh"
for n in clean evidence dirty orphan linked keepme cwdexact unexp; do
    G worktree add -q --detach "$X/w/$n/EdenOS"
    mkdir "$X/w/$n/coord"
done
mkdir -p "$X/w/clean/build" "$X/w/evidence/build/evidence" "$X/live/evidence" "$X/tmproot/coord"
G worktree add -q --detach "$X/tmproot/EdenOS"
echo x >> "$X/w/dirty/EdenOS/same"
git -C "$X/w/orphan/EdenOS" -c user.name=gate -c user.email=gate@example.invalid -c core.hooksPath=/dev/null commit -q --allow-empty -m lost
echo keep > "$X/live/file"
ln -s "$X/live" "$X/w/linked/build"
ln -s "$X/live" "$X/w/unexp/build"
echo stay > "$X/w/unexp/notes.txt"
ln -s "$X/live" "$X/tmproot/build"
echo keepme > "$X/fleet/keep.txt"
# Spawn a process whose cwd is strictly $top (no open files beneath $top/) and whose cmdline omits $top
(cd "$X/w/cwdexact" && exec sleep 30) </dev/null >/dev/null 2>&1 &
CWD_PID=$!
for _ in 1 2 3 4 5 6 7 8 9 10; do
    lsof -p "$CWD_PID" -Fn 2>/dev/null | grep -qxF "n$X/w/cwdexact" && break
    sleep 0.1
done
worktree_sweep
check fresh-worktree-kept [ -d "$X/w/clean/EdenOS" ]
sleep 1
TMPDIR="$X/tmproot" WT_IDLE_MIN=0 worktree_sweep
kill "$CWD_PID" 2>/dev/null || true
wait "$CWD_PID" 2>/dev/null || true
CWD_PID=""
check idle-worktree-removed gone "$X/w/clean"
check evidence-kept [ -d "$X/w/evidence/build/evidence" ]
check uncommitted-work-kept [ -f "$X/w/dirty/EdenOS/same" ]
check commit-on-no-branch-kept [ -d "$X/w/orphan/EdenOS" ]
check keep-list-kept [ -d "$X/w/keepme/EdenOS" ]
check linked-build-not-followed [ -f "$X/live/file" ]
check linked-parent-removed gone "$X/w/linked"
check worktree-parent-recognized holds_worktree "$X/w/dirty"
check cwd-at-top-kept [ -d "$X/w/cwdexact/EdenOS" ]
check top-never-tmpdir-root sh -c '[ ! -e "$1/EdenOS" ] && [ -d "$1/coord" ] && [ -L "$1/build" ]' _ "$X/tmproot"
check unexpected-keeps-linked-build sh -c '[ ! -e "$1/EdenOS" ] && [ -f "$1/notes.txt" ] && [ -L "$1/build" ]' _ "$X/w/unexp"
(
    git() { printf 'worktree /private/tmp/EdenOS\n'; }
    protected_path() { printf '%s\n' "$1" > "$X/seen_top"; return 0; }
    [() { builtin test "$1" = -d && builtin test "$2" = /private/tmp/EdenOS && return 0; builtin test "${@:1:$#-1}"; }
    worktree_sweep
)
check top-never-private-tmp [ "$(cat "$X/seen_top" 2>/dev/null)" = /private/tmp/EdenOS ]

# 3. log compression
L=$X/build/evidence/big.log
seq 1 1500000 > "$L"
touch -t 202601020304 "$L"
sum=$(md5 -q "$L") mt=$(stat -f %m "$L") blocks=$(stat -f %b "$L")
compress_logs
check log-content-same [ "$(md5 -q "$L")" = "$sum" ]
check log-time-same [ "$(stat -f %m "$L")" = "$mt" ]
check log-smaller [ "$(stat -f %b "$L")" -lt "$((blocks / 2))" ]

echo "FAILS=$FAILS"
[ "$FAILS" = 0 ]
