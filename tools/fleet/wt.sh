#!/bin/bash
set -u
usage() {
    cat >&2 <<'EOF'
usage:
  wt.sh create <LANE> [--from REF] [--no-clone] [--clone-sdk] [--force]
               [--sparse auto|DIR]... [--sparse-exact DIR]... [--full]
  wt.sh sparse-add <LANE> <DIR>...
  wt.sh merge <LANE> [--onto REF] [--allow-dirty]
  wt.sh list
  wt.sh remove <LANE> [--force] [--purge-sysroot]
env: EDEN_PARENT EDEN_BUILD_DIR WT_BASE INTEGRATION_REF BUILDLOCK_TIMEOUT_S
     WT_SPARSE_DEFAULT (default: 1; set 0 for full 196k-file worktrees)
EOF
}
die() { echo "wt.sh: $*" >&2; exit 1; }
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P) || die "cannot find repo root"
EDEN_PARENT=${EDEN_PARENT:-$(dirname "$ROOT")}
EDEN_BUILD_DIR=${EDEN_BUILD_DIR:-$EDEN_PARENT/build}
WT_BASE=${WT_BASE:-$EDEN_PARENT/wt}
COORD_DIR=$EDEN_PARENT/coord
LOCK_TIMEOUT_S=${BUILDLOCK_TIMEOUT_S:-600}
WT_SPARSE_DEFAULT=${WT_SPARSE_DEFAULT:-1}

CMD=${1:-create}
case "$CMD" in
    -h|--help|help) usage; exit 0 ;;
    create|sparse-add|merge|list|remove) shift ;;
    *) if [ $# -ge 1 ]; then CMD=create; else usage; exit 2; fi ;;
esac
valid_lane() { case "$1" in ''|*[!A-Za-z0-9._-]*|.*) return 1 ;; *) return 0 ;; esac; }
integration_ref() {
    if [ -n "${INTEGRATION_REF:-}" ]; then echo "$INTEGRATION_REF"; return 0; fi
    if git -C "$ROOT" show-ref --verify --quiet refs/heads/integration/arm64; then echo integration/arm64; return 0; fi
    if git -C "$ROOT" show-ref --verify --quiet refs/remotes/origin/integration/arm64; then echo origin/integration/arm64; return 0; fi
    echo HEAD
}

# Shared build plumbing required by CMake, bmake, and fleet tools in any sparse lane.
SPARSE_PLUMBING="cmake tools BSD/share/mk"

# Map lane ID prefix to minimal owned directories (cuts 196k files / ~5.6 GiB
# down to ~9k-25k files / ~150-300 MiB by omitting 128k-file Developer/ etc.).
auto_sparse_dirs() {
    local lane="$1"
    case "$lane" in
        F[0-9]*|f[0-9]*)
            echo "Frameworks PrivateFrameworks CoreServices $SPARSE_PLUMBING" ;;
        B[0-9]*|b[0-9]*)
            echo "BSD cmake tools" ;;
        K[0-9]*|k[0-9]*)
            echo "Kernel $SPARSE_PLUMBING" ;;
        L[0-9]*|l[0-9]*)
            echo "Libraries $SPARSE_PLUMBING" ;;
        W[0-9]*|w[0-9]*)
            echo "CoreServices Frameworks SysApps $SPARSE_PLUMBING" ;;
        C[0-9]*|c[0-9]*)
            echo "Frameworks Libraries CoreServices $SPARSE_PLUMBING" ;;
        *)
            # Default profile: omit Developer (127,934 files / 1.6 GiB) & contrib/GNU
            echo "Frameworks Libraries CoreServices Kernel SysApps Docs $SPARSE_PLUMBING" ;;
    esac
}

LOCKED=0
lock_acquire() {
    [ -d "$COORD_DIR" ] || { echo "wt.sh: no coord dir at $COORD_DIR, cloning unlocked" >&2; return 0; }
    local deadline=$(( $(date +%s) + LOCK_TIMEOUT_S ))
    until mkdir "$COORD_DIR/buildlock" 2>/dev/null; do
        [ "$(date +%s)" -lt "$deadline" ] || die "buildlock busy >${LOCK_TIMEOUT_S}s"
        sleep 2
    done
    printf 'wt.sh %s %s\n' "$$" "$LANE" > "$COORD_DIR/buildlock/owner"
    LOCKED=1
    trap lock_release EXIT INT TERM
}
lock_release() { [ "$LOCKED" = 1 ] && rm -rf "$COORD_DIR/buildlock"; LOCKED=0; }

sparse_checkout() {
    # $WT_BASE/.metadata_never_index already blocks Spotlight for all worktrees
    # without creating an untracked file inside $WT.
    git -C "$WT" sparse-checkout init --cone || die "sparse-checkout init failed"
    # shellcheck disable=SC2086
    git -C "$WT" sparse-checkout set $SPARSE || die "sparse-checkout set failed: $SPARSE"
    # Populate working tree in a single pass for the sparse cone only
    git -C "$WT" read-tree -mu HEAD || die "sparse checkout failed"
    echo "WORKTREE sparse dirs=$SPARSE"
}

clone_sysroot() {
    local src=$1 dst=$2 label=$3
    [ -d "$src" ] || die "source missing: $src"
    if [ -e "$dst" ] && [ -n "$(ls -A "$dst" 2>/dev/null)" ]; then
        [ "${FORCE:-0}" = 1 ] || die "$label exists and is not empty: $dst (use --force)"
        rm -rf "$dst" || die "cannot remove $dst"
    elif [ -e "$dst" ]; then
        rmdir "$dst" 2>/dev/null || rm -rf "$dst"
    fi
    local before_kb after_kb src_kb dst_kb extra_kb nsrc ndst mode
    before_kb=$(df -k "$EDEN_BUILD_DIR" 2>/dev/null | awk 'NR==2 {print $3}')
    mode=clone
    if ! cp -cR "$src" "$dst" 2>/tmp/wt-cp.$$.log; then
        mode=copy
        rm -rf "$dst"
        cp -R "$src" "$dst" || die "clone/copy failed: $src -> $dst ($(cat /tmp/wt-cp.$$.log 2>/dev/null | head -1))"
    fi
    rm -f /tmp/wt-cp.$$.log
    after_kb=$(df -k "$EDEN_BUILD_DIR" 2>/dev/null | awk 'NR==2 {print $3}')
    src_kb=$(du -sk "$src" 2>/dev/null | cut -f1)
    dst_kb=$(du -sk "$dst" 2>/dev/null | cut -f1)
    extra_kb=$(( ${after_kb:-0} - ${before_kb:-0} ))
    nsrc=$(find "$src" | wc -l | tr -d ' ')
    ndst=$(find "$dst" | wc -l | tr -d ' ')
    echo "CLONE label=$label mode=$mode src=$src dst=$dst srcKiB=$src_kb dstKiB=$dst_kb filesSrc=$nsrc filesDst=$ndst dfExtraKiB=$extra_kb"
    [ "$nsrc" = "$ndst" ] || die "clone file count mismatch: $src=$nsrc $dst=$ndst"
    if [ "$src_kb" -gt 10240 ] && [ "$extra_kb" -gt $(( src_kb / 20 )) ]; then
        echo "wt.sh: WARNING extra disk ${extra_kb}KiB exceeds 5% of src ${src_kb}KiB (not an APFS clone?)" >&2
    fi
    local spot
    for spot in usr/lib/libSystem.B.dylib usr/lib/dyld System/Library/Kernels/kernel; do
        if [ -f "$src/$spot" ]; then
            local a b
            a=$(shasum -a 256 "$src/$spot" 2>/dev/null | cut -d' ' -f1)
            b=$(shasum -a 256 "$dst/$spot" 2>/dev/null | cut -d' ' -f1)
            [ "$a" = "$b" ] || die "clone content mismatch: $spot"
            echo "CLONE-VERIFY $spot sha256=$a"
            break
        fi
    done
}

if [ "$CMD" = list ]; then
    git -C "$ROOT" worktree list
    for d in "$EDEN_BUILD_DIR"/sysroot-*; do
        [ -d "$d" ] || continue
        [ "$d" = "$EDEN_BUILD_DIR/sysroot-arm64" ] && continue
        echo "sysroot $d $(du -sk "$d" 2>/dev/null | cut -f1)KiB"
    done
    exit 0
fi

LANE=${1:-}
valid_lane "$LANE" || die "usage: wt.sh $CMD <LANE>"
shift

WT=$WT_BASE/$LANE
BRANCH=lane/$LANE
SYSROOT=$EDEN_BUILD_DIR/sysroot-$LANE

if [ "$CMD" = sparse-add ]; then
    [ -d "$WT" ] || die "worktree not found: $WT"
    [ $# -ge 1 ] || die "usage: wt.sh sparse-add <LANE> <DIR>..."
    git -C "$WT" sparse-checkout add "$@" || die "sparse-checkout add failed: $*"
    echo "WORKTREE sparse-added wt=$WT dirs=$*"
    exit 0
fi

FROM_REF=""; ONTO_REF=""; NO_CLONE=0; CLONE_SDK=0; FORCE=0; ALLOW_DIRTY=0; PURGE=0
SPARSE=""; SPARSE_EXACT=0; FULL=0
while [ $# -gt 0 ]; do
    case "$1" in
        --from) shift; FROM_REF=${1:-} ;;
        --onto) shift; ONTO_REF=${1:-} ;;
        --no-clone) NO_CLONE=1 ;;
        --clone-sdk) CLONE_SDK=1 ;;
        --force) FORCE=1 ;;
        --allow-dirty) ALLOW_DIRTY=1 ;;
        --purge-sysroot) PURGE=1 ;;
        --full) FULL=1; SPARSE="" ;;
        --sparse)
            shift
            if [ "${1:-}" = "auto" ]; then
                SPARSE="$SPARSE $(auto_sparse_dirs "$LANE")"
            else
                SPARSE="$SPARSE ${1:-}"
            fi
            ;;
        --sparse-exact)
            shift; SPARSE_EXACT=1; SPARSE="$SPARSE ${1:-}" ;;
        *) die "unknown option: $1" ;;
    esac
    shift
done

if [ "$CMD" = create ]; then
    # Default to lane-aware sparse checkout unless --full or WT_SPARSE_DEFAULT=0
    if [ "$FULL" = 0 ] && [ -z "$SPARSE" ] && [ "$WT_SPARSE_DEFAULT" = 1 ]; then
        SPARSE="$(auto_sparse_dirs "$LANE")"
    elif [ -n "$SPARSE" ] && [ "$SPARSE_EXACT" = 0 ]; then
        # Always include minimal build plumbing unless --sparse-exact was specified
        SPARSE="$SPARSE $SPARSE_PLUMBING"
    fi
    # Deduplicate sparse dir list while preserving order
    if [ -n "$SPARSE" ]; then
        SPARSE=$(printf '%s\n' $SPARSE | awk '!seen[$0]++' | tr '\n' ' ' | sed 's/ *$//')
    fi

    BASE=${FROM_REF:-$(integration_ref)}
    git -C "$ROOT" rev-parse --verify --quiet "$BASE" >/dev/null || die "base ref not found: $BASE"
    mkdir -p "$WT_BASE"
    touch "$WT_BASE/.metadata_never_index" 2>/dev/null || true

    _created=0
    if [ -d "$WT" ]; then
        cur=$(git -C "$WT" symbolic-ref --short HEAD 2>/dev/null || true)
        [ "$cur" = "$BRANCH" ] || die "$WT exists but is not worktree on $BRANCH (branch: ${cur:-none})"
        echo "WORKTREE exists wt=$WT branch=$BRANCH"
    elif git -C "$ROOT" show-ref --verify --quiet "refs/heads/$BRANCH"; then
        if [ -n "$SPARSE" ]; then git -C "$ROOT" worktree add --no-checkout "$WT" "$BRANCH" || die "worktree add failed"
        else git -C "$ROOT" worktree add "$WT" "$BRANCH" || die "worktree add failed"; fi
        _created=1
        echo "WORKTREE created wt=$WT branch=$BRANCH base=existing-branch"
    else
        if [ -n "$SPARSE" ]; then git -C "$ROOT" worktree add --no-checkout -b "$BRANCH" "$WT" "$BASE" || die "worktree add failed"
        else git -C "$ROOT" worktree add -b "$BRANCH" "$WT" "$BASE" || die "worktree add failed"; fi
        _created=1
        echo "WORKTREE created wt=$WT branch=$BRANCH base=$BASE baseSha=$(git -C "$WT" rev-parse --short HEAD)"
    fi
    [ "$_created" = 1 ] && [ -n "$SPARSE" ] && sparse_checkout
    if [ "$NO_CLONE" = 1 ]; then
        echo "SYSROOT skipped (no-clone) sysroot=$SYSROOT"
    else
        lock_acquire
        clone_sysroot "$EDEN_BUILD_DIR/sysroot-arm64" "$SYSROOT" sysroot
        if [ "$CLONE_SDK" = 1 ]; then
            SDK_REL=Developer/Platforms/ravynOS.platform/Developer/SDKs
            clone_sysroot "$EDEN_BUILD_DIR/$SDK_REL/ravynOS-arm64.sdk" "$EDEN_BUILD_DIR/$SDK_REL/ravynOS-arm64-$LANE.sdk" sdk
            echo "SDK $EDEN_BUILD_DIR/$SDK_REL/ravynOS-arm64-$LANE.sdk"
        fi
        lock_release
    fi
    echo "LANE_ENV LANE_WORKTREE=1 LANE=$LANE SYSROOT=$SYSROOT SYSROOT_DIR=$SYSROOT EDEN_BUILD_DIR=$EDEN_BUILD_DIR MAKEOBJDIRPREFIX=$EDEN_BUILD_DIR/out/arm64-obj-$LANE CCACHE_BASEDIR=$EDEN_PARENT CCACHE_NOHASHDIR=1"
    exit 0
fi

if [ "$CMD" = merge ]; then
    [ -d "$WT" ] || die "worktree not found: $WT (create it first)"
    cur=$(git -C "$WT" symbolic-ref --short HEAD 2>/dev/null || true)
    [ "$cur" = "$BRANCH" ] || die "$WT is on ${cur:-no branch}, expected $BRANCH"
    BASE=${ONTO_REF:-$(integration_ref)}
    [ "$BASE" != HEAD ] || die "no integration/arm64 branch; pass --onto <ref> (COORD creates integration/arm64)"
    git -C "$ROOT" rev-parse --verify --quiet "$BASE" >/dev/null || die "onto ref not found: $BASE"
    _dirty=$(git -C "$WT" status --porcelain | grep -v '^??' || true)
    if [ "$ALLOW_DIRTY" != 1 ] && [ -n "$_dirty" ]; then
        die "worktree dirty; commit/stash first or pass --allow-dirty"
    fi
    if git -C "$WT" merge-base --is-ancestor "$BASE" "$BRANCH" 2>/dev/null; then
        echo "MERGE already-up-to-date lane=$LANE onto=$BASE head=$(git -C "$WT" rev-parse HEAD)"
        exit 0
    fi
    if [ "$ALLOW_DIRTY" = 1 ] && [ -n "$_dirty" ]; then
        echo "wt.sh: warning --allow-dirty set; git rebase still requires a clean tree" >&2
    fi
    if git -C "$WT" rebase "$BASE"; then
        echo "MERGE rebased lane=$LANE onto=$BASE newHead=$(git -C "$WT" rev-parse HEAD)"
        exit 0
    fi
    _gd=$(git -C "$WT" rev-parse --git-dir 2>/dev/null || echo "$WT/.git")
    case "$_gd" in /*) ;; *) _gd="$WT/$_gd" ;; esac
    if [ -d "$_gd/rebase-merge" ] || [ -d "$_gd/rebase-apply" ]; then
        git -C "$WT" rebase --abort 2>/dev/null || true
        die "rebase conflict onto $BASE; aborted, $BRANCH unchanged at $(git -C "$WT" rev-parse --short HEAD)"
    fi
    die "rebase refused onto $BASE (dirty tree?); $BRANCH unchanged at $(git -C "$WT" rev-parse --short HEAD)"
fi

if [ "$CMD" = remove ]; then
    [ -d "$WT" ] || die "worktree not found: $WT"
    if [ "$FORCE" = 1 ]; then git -C "$ROOT" worktree remove --force "$WT"
    else git -C "$ROOT" worktree remove "$WT"; fi || die "worktree remove failed"
    echo "WORKTREE removed wt=$WT branch-kept=$BRANCH"
    if [ "$PURGE" = 1 ]; then
        lock_acquire
        rm -rf "$SYSROOT"
        lock_release
        echo "SYSROOT purged sysroot=$SYSROOT"
    fi
    exit 0
fi
usage; exit 2
