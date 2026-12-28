#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# track.sh -- Create the separate folder of a track (AGENTS.md, "Tracks").
#
# Usage: track.sh new <name>     from the main checkout: branch track/<name> (new or existing) in ../tracks/<name>/EdenOS,
#                                with its own copy-on-write ../build (little extra disk space)
#        track.sh times <name>   only repeat the file time step below
#
# A new checkout gives every source file the current time, so gates would call each copied binary
# older than its source. Files that are the same as in the main checkout get that file's time,
# but only if the file was not touched after the checkout. A file restored after a build on the
# track keeps its newer time so a stale object cannot win.
set -eu
[ $# -eq 2 ] || { sed -n '5,7p' "$0" >&2; exit 2; }
CMD=$1 NAME=$2
case "$NAME" in ''|*[!a-z0-9-]*) echo "track: use a-z, 0-9 and - in the name" >&2; exit 2 ;; esac
MAIN=$(cd "$(git rev-parse --git-common-dir)/.." && pwd -P)
TOP=$(cd "$MAIN/.." && pwd -P)
T="$TOP/tracks/$NAME"
MARKER="$T/build/.track-times"

copy_times() {
    /usr/bin/python3 - "$MAIN" "$T/EdenOS" "$MARKER" <<'PY'
import os, subprocess, sys
main, track, marker = sys.argv[1:]
try:
    limit = os.stat(marker).st_mtime_ns
except FileNotFoundError:
    print("track: no checkout marker; leaving file times unchanged")
    sys.exit(0)
def git(repo, *args):
    return subprocess.run(["git", "-C", repo, *args], capture_output=True, text=True, check=True).stdout.split("\0")
def blobs(repo):
    changed = set(git(repo, "diff", "--name-only", "-z"))
    rows = (l.split("\t", 1) for l in git(repo, "ls-files", "-s", "-z") if l)
    return {path: meta for meta, path in rows if path not in changed}
a, b = blobs(main), blobs(track)
n = 0
for path in (p for p in b if a.get(p) == b[p]):
    dst = os.path.join(track, path)
    try:
        st = os.lstat(os.path.join(main, path))
        cur = os.lstat(dst)
        if cur.st_mtime_ns > limit:
            continue
        os.utime(dst, ns=(st.st_atime_ns, st.st_mtime_ns), follow_symlinks=False)
        n += 1
    except FileNotFoundError:
        pass
print(f"track: {n} of {len(b)} files have the main checkout's time")
PY
}

case "$CMD" in
    new)
        [ ! -e "$T" ] || { echo "track: $T exists" >&2; exit 1; }
        CREATED_T=0 CREATED_BRANCH=0 CREATED_COORD=0 DONE=0
        cleanup() {
            [ "$DONE" = 0 ] || return 0
            if [ -e "$T/EdenOS" ]; then
                git -C "$MAIN" worktree remove --force "$T/EdenOS" >/dev/null 2>&1 || true
            fi
            if [ "$CREATED_BRANCH" = 1 ]; then
                git -C "$MAIN" branch -D "track/$NAME" >/dev/null 2>&1 || true
            fi
            if [ "$CREATED_T" = 1 ]; then rm -rf "${T:?}"; fi
            if [ "$CREATED_COORD" = 1 ]; then rmdir "$TOP/coord" 2>/dev/null || true; fi
        }
        trap cleanup EXIT
        trap 'exit 130' INT TERM HUP
        CREATED_T=1
        mkdir -p "$T/build/evidence" "$T/build/gui-gate"
        if [ ! -e "$TOP/coord" ]; then
            mkdir -p "$TOP/coord"
            CREATED_COORD=1
        else
            mkdir -p "$TOP/coord"
        fi
        git -C "$MAIN" fetch -q origin main
        if git -C "$MAIN" show-ref -q --verify "refs/heads/track/$NAME"; then
            git -C "$MAIN" worktree add -q "$T/EdenOS" "track/$NAME"
        elif git -C "$MAIN" fetch -q origin "refs/heads/track/$NAME" 2>/dev/null; then
            CREATED_BRANCH=1
            git -C "$MAIN" worktree add -q -b "track/$NAME" "$T/EdenOS" FETCH_HEAD
        else
            CREATED_BRANCH=1
            git -C "$MAIN" worktree add -q -b "track/$NAME" "$T/EdenOS" origin/main
        fi
        ln -s ../../coord "$T/coord"    # VM slots are shared by the whole machine
        # Default.xctoolchain links into llvm-*, so those come along
        for d in Developer llvm-arm64 llvm-x86_64 sysroot-arm64 sysroot-amd64 sdk-edenos-arm64 \
                 sdk-edenos-amd64 tools denim-tools host-tools app-corpus; do
            [ ! -d "$TOP/build/$d" ] || cp -cR "$TOP/build/$d" "$T/build/"
        done
        # Running builds change the compiler cache during the copy; a missing entry only costs a rebuild
        cp -cR "$TOP/build/ccache" "$T/build/" 2>/dev/null || true
        : > "$MARKER"
        copy_times
        # The checkout is a full second copy of the source; clean.sh tries again if this fails
        if /usr/bin/python3 "$(dirname "$0")/share-source.py" "$MAIN" "$T/EdenOS"; then
            touch "$(git -C "$T/EdenOS" rev-parse --absolute-git-dir)/source-shared"
        fi
        DONE=1
        trap - EXIT INT TERM HUP
        echo "track: ready in $T/EdenOS"
        ;;
    times) copy_times ;;
    *) sed -n '5,7p' "$0" >&2; exit 2 ;;
esac
