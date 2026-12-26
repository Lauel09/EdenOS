#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# track.sh -- Create the separate folder of a track (AGENTS.md, "Tracks").
#
# Usage: track.sh new <name>     from the main checkout: branch track/<name> (new or existing) in ../tracks/<name>/EdenOS,
#                                with its own copy-on-write ../build (little extra disk space)
#        track.sh times <name>   only repeat the file time step below
#
# A new checkout gives every source file the current time, so gates would call each copied binary
# older than its source. Files that are the same as in the main checkout get that file's time.
set -eu
[ $# -eq 2 ] || { sed -n '5,7p' "$0" >&2; exit 2; }
CMD=$1 NAME=$2
case "$NAME" in ''|*[!a-z0-9-]*) echo "track: use a-z, 0-9 and - in the name" >&2; exit 2 ;; esac
MAIN=$(cd "$(git rev-parse --git-common-dir)/.." && pwd -P)
TOP=$(cd "$MAIN/.." && pwd -P)
T="$TOP/tracks/$NAME"

copy_times() {
    /usr/bin/python3 - "$MAIN" "$T/EdenOS" <<'PY'
import os, subprocess, sys
main, track = sys.argv[1:]
def git(repo, *args):
    return subprocess.run(["git", "-C", repo, *args], capture_output=True, text=True, check=True).stdout.split("\0")
def blobs(repo):
    changed = set(git(repo, "diff", "--name-only", "-z"))
    rows = (l.split("\t", 1) for l in git(repo, "ls-files", "-s", "-z") if l)
    return {path: meta for meta, path in rows if path not in changed}
a, b = blobs(main), blobs(track)
n = 0
for path in (p for p in b if a.get(p) == b[p]):
    try:
        st = os.lstat(os.path.join(main, path))
        os.utime(os.path.join(track, path), ns=(st.st_atime_ns, st.st_mtime_ns), follow_symlinks=False)
        n += 1
    except FileNotFoundError:
        pass
print(f"track: {n} of {len(b)} files have the main checkout's time")
PY
}

case "$CMD" in
    new)
        [ ! -e "$T" ] || { echo "track: $T exists" >&2; exit 1; }
        mkdir -p "$T/build/evidence" "$T/build/gui-gate" "$TOP/coord"
        git -C "$MAIN" fetch -q origin main
        if git -C "$MAIN" show-ref -q --verify "refs/heads/track/$NAME"; then
            git -C "$MAIN" worktree add -q "$T/EdenOS" "track/$NAME"
        else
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
        echo "Track branch: commits need --build-only and the ticket's own test (AGENTS.md, Tracks)." \
            > "$T/build/gui-gate/paused"
        copy_times
        # The checkout is a full second copy of the source; clean.sh tries again if this fails
        if /usr/bin/python3 "$(dirname "$0")/share-source.py" "$MAIN" "$T/EdenOS"; then
            touch "$(git -C "$T/EdenOS" rev-parse --absolute-git-dir)/source-shared"
        fi
        echo "track: ready in $T/EdenOS"
        ;;
    times) copy_times ;;
    *) sed -n '5,7p' "$0" >&2; exit 2 ;;
esac
