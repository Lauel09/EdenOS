#!/bin/bash
# Prunes stale EdenOS fleet images, claims, worktrees, objdirs, sysroots, and scratch outputs.
set -u
SCRIPT_DIR=$(cd "$(dirname "$0")" && pwd)
if [ -n "${FLEET_DIR:-}" ] && [ -d "$FLEET_DIR" ]; then
    FLEET="$FLEET_DIR"
elif [ ! -d "$SCRIPT_DIR/running" ] && [ -d "$SCRIPT_DIR/../../.git" ] && [ -d "$SCRIPT_DIR/../../../fleet" ]; then
    FLEET=$(cd "$SCRIPT_DIR/../../../fleet" && pwd)
else
    FLEET="$SCRIPT_DIR"
fi
if [ -n "${LANE_DIR:-}" ] && [ -d "$LANE_DIR" ]; then
    REPO="$LANE_DIR"
elif [ -d "$SCRIPT_DIR/../../.git" ]; then
    REPO=$(cd "$SCRIPT_DIR/../.." && pwd)
elif [ -d "$FLEET/../EdenOS" ]; then
    REPO="$FLEET/../EdenOS"
else
    REPO="$FLEET/../eden-os"
fi
OUT="$REPO/out"
BUILD="$FLEET/../build"
WT="$FLEET/../wt"
KEEP_LADDERS=${KEEP_LADDERS:-6}
KEEP_SMALL=${KEEP_SMALL:-20}
DRY=${DRY:-0}
log() { echo "[clean $(date +%H:%M:%S)] $*" >> "$FLEET/clean.log"; }
rmv() { if [ "$DRY" = 1 ]; then echo "would rm $1"; else rm -rf -- "$1"; log "rm $1"; fi; }
file_mtime() { [ -e "$1" ] || { echo 0; return; }; python3 -c 'import os,sys; print(int(os.path.getmtime(sys.argv[1])))' "$1" 2>/dev/null || echo 0; }

if [ -d "$FLEET/claims" ]; then
    now_s=$(date +%s)
    for c in "$FLEET"/claims/*; do
        [ -d "$c" ] || continue
        cb=$(basename "$c")
        cmt=${cb##*-}
        cl=${cb%-"$cmt"}
        [ -n "$cl" ] && [ "$cl" != "$cb" ] || continue
        if [ -f "$c/done" ] || { [ -f "$FLEET/test-results/$cl.md" ] && grep -qE "mtime=$cmt([[:space:]]|\$)" "$FLEET/test-results/$cl.md" 2>/dev/null; }; then
            [ -f "$c/done" ] || printf 'DONE historical\n' > "$c/done" 2>/dev/null || true
            req_f="$FLEET/test-requests/$cl.md"
            cur_mt=$([ -f "$req_f" ] && file_mtime "$req_f" || echo 0)
            if [ "$cur_mt" != "$cmt" ] && [ -n "$(find "$c" -maxdepth 0 -mmin +60 2>/dev/null)" ]; then
                rmv "$c"
            fi
            continue
        fi
        opid=$(awk '{print $2; exit}' "$c/owner" 2>/dev/null || true)
        if [ -n "$opid" ]; then
            kill -0 "$opid" 2>/dev/null || rmv "$c"
        elif [ $((now_s - $(file_mtime "$c"))) -gt 15 ]; then
            rmv "$c"
        fi
    done
fi

active=$(
    {
        for f in "$FLEET"/running/*.pid; do [ -f "$f" ] && basename "$f" .pid; done
        for f in "$FLEET"/running/*.txt; do [ -f "$f" ] && basename "$f" .txt; done
        for f in "$FLEET"/running/*.env; do [ -f "$f" ] && basename "$f" .env; done
        for f in "$FLEET"/queue/*.txt; do [ -f "$f" ] && basename "$f" .txt; done
        for f in "$FLEET"/queue/*.env; do [ -f "$f" ] && basename "$f" .env; done
        for c in "$FLEET"/claims/*; do
            [ -d "$c" ] && [ ! -f "$c/done" ] || continue
            cb=$(basename "$c"); cmt=${cb##*-}; cl=${cb%-"$cmt"}
            opid=$(awk '{print $2; exit}' "$c/owner" 2>/dev/null || true)
            [ -n "$opid" ] && kill -0 "$opid" 2>/dev/null && printf '%s\n' "$cl"
        done
        ps -axo command= 2>/dev/null | sed -n \
            -e 's/.*eden-lane-\([A-Za-z0-9._-]*\).*/\1/p' \
            -e 's|.*/lane\.sh[[:space:]]\{1,\}\([A-Za-z0-9._-]*\)[[:space:]].*|\1|p'
    } | grep -v '^\.' | sed 's/\.tmp$//' | sort -u
)
keep_globs=$(grep -v -E '^\s*(#|$)' "$FLEET/keep.txt" 2>/dev/null || true)

is_active() {
    local l
    for l in $active; do [ "$l" = "$1" ] && return 0; done
    return 1
}

is_old_dir() {
    [ -n "$(find "$1" -maxdepth 0 -mmin +30 2>/dev/null)" ]
}

is_committed_lane() {
    [ -n "$(git -C "$REPO" log --grep="^$1:" --grep="Merge branch 'lane/$1'" -n 1 --format='%h' 2>/dev/null || true)" ]
}

protected() {
    local n=$1 l g
    for l in $active; do
        case "$l" in BULKTEST*) continue ;; esac
        case "$n" in "$l"|*"$l"*) return 0 ;; esac
    done
    for g in $keep_globs; do case "$n" in $g) return 0 ;; esac; done
    return 1
}

protected_keep() {
    local n=$1 g
    for g in $keep_globs; do case "$n" in $g) return 0 ;; esac; done
    return 1
}

IMG_AGE=${IMG_AGE_MIN:-30}
avail_kb=$(df -k "$FLEET" 2>/dev/null | awk 'NR==2 {print $4}')
[ -n "${avail_kb:-}" ] && [ "$avail_kb" -lt 31457280 ] && IMG_AGE=10
openimg=$(lsof -Fn 2>/dev/null | sed -n 's/^n//p' | grep -E '\.img$' | sort -u || true)
for _out in "$OUT" "$FLEET/../out"; do
    [ -d "$_out" ] || continue
    find "$_out" -type f \( -name 'gate*.img' -o -name 'ladder*.img' \) -mmin +"$IMG_AGE" 2>/dev/null |
    while read -r f; do
        printf '%s\n' "$openimg" | grep -qxF "$f" && continue
        rel=${f#"$_out"/}
        top=${rel%%/*}
        is_active "$top" && continue
        hit=0
        for c in $(printf %s "$rel" | tr / " "); do
            if protected_keep "$c"; then hit=1; fi
        done
        [ "$hit" = 1 ] || rmv "$f"
    done
done

for B in "$OUT"/arm64-bulktest* "$OUT"/amd64-bulktest* "$OUT"/x86_64-bulktest* \
         "$FLEET/../out"/arm64-bulktest* "$FLEET/../out"/amd64-bulktest* "$FLEET/../out"/x86_64-bulktest*; do
    [ -d "$B" ] || continue
    (
        cd "$B" || exit 0
        ls -td -- */ 2>/dev/null | sed 's:/$::' | tail -n +$((KEEP_LADDERS + 1)) | while read -r d; do
            protected "$d" || rmv "$B/$d"
        done
        for pat in 'idle-poll*.log' 'cycle*.log' 'cycle*-runner.py'; do
            ls -t -- $pat 2>/dev/null | tail -n +$((KEEP_SMALL + 1)) | while read -r f; do
                protected "$f" || rmv "$B/$f"
            done
        done
    )
done

for _out in "$OUT" "$FLEET/../out"; do
    [ -d "$_out" ] || continue
    find "$_out" -maxdepth 1 -mindepth 1 \( -name 'arm64-*' -o -name 'amd64-*' -o -name 'x86_64-*' \) -mmin +720 2>/dev/null |
    while read -r p; do
        n=$(basename "$p")
        case "$n" in *-bulktest*) continue ;; esac
        case "$n" in *-A*|*-X*|*-*.log|*-*.asm) ;; *) continue ;; esac
        is_active "$n" && continue
        protected "$n" || rmv "$p"
    done
    for p in "$_out"/*; do
        [ -d "$p" ] || continue
        n=$(basename "$p")
        case "$n" in .*|arm64*|amd64*|x86_64*|warmvm*|*bulktest*|COORD|BULKTEST*) continue ;; esac
        case "$n" in [A-Za-z]*[0-9]*) ;; *) continue ;; esac
        is_active "$n" && continue
        protected "$n" && continue
        protected_keep "$n" && continue
        [ -d "$WT/$n" ] && [ -n "$(git -C "$WT/$n" status --porcelain 2>/dev/null | grep -v '^??')" ] && continue
        [ -z "$(find "$p" -mmin -1440 -print -quit 2>/dev/null)" ] || continue
        rmv "$p"
    done
done

if [ -d "$WT" ] && [ -d "$REPO/.git" ]; then
    for d in "$WT"/*; do
        [ -d "$d" ] || continue
        L=$(basename "$d")
        [ -e "$d/.git" ] || continue
        is_active "$L" && continue
        protected_keep "$L" && continue
        is_old_dir "$d" || continue
        can_rm=0
        if is_committed_lane "$L"; then
            can_rm=1
        elif [ -n "$(find "$d" -maxdepth 0 -mmin +720 2>/dev/null)" ]; then
            can_rm=1
        elif [ -z "$(git -C "$d" status --porcelain 2>/dev/null)" ]; then
            wt_head=$(git -C "$d" rev-parse HEAD 2>/dev/null || true)
            [ -n "$wt_head" ] && git -C "$REPO" merge-base --is-ancestor "$wt_head" HEAD 2>/dev/null && can_rm=1
        fi
        if [ "$can_rm" = 1 ]; then
            if [ "$DRY" = 1 ]; then
                echo "would worktree remove $d"
            else
                git -C "$REPO" worktree remove --force "$d" 2>/dev/null || rm -rf -- "$d"
                log "worktree remove $d"
            fi
        fi
    done
    [ "$DRY" = 1 ] || git -C "$REPO" worktree prune 2>/dev/null || true
fi

if [ -d "$BUILD/out" ]; then
    for d in "$BUILD"/out/arm64-obj-* "$BUILD"/out/amd64-obj-* "$BUILD"/out/x86_64-obj-*; do
        [ -d "$d" ] || continue
        L=${d##*-obj-}
        is_active "$L" && continue
        protected_keep "$L" && continue
        is_old_dir "$d" || continue
        [ -d "$WT/$L" ] && ! is_committed_lane "$L" && [ -n "$(git -C "$WT/$L" status --porcelain 2>/dev/null)" ] && continue
        rmv "$d"
    done
fi

if [ -d "$BUILD" ]; then
    for d in "$BUILD"/sysroot-*; do
        [ -d "$d" ] || continue
        L=${d##*sysroot-}
        case "$L" in arm64|arm64-good|amd64|amd64-good|x86_64|x86_64-good|*.new) continue ;; esac
        is_active "$L" && continue
        protected_keep "$L" && continue
        is_old_dir "$d" || continue
        [ -d "$WT/$L" ] && ! is_committed_lane "$L" && [ -n "$(git -C "$WT/$L" status --porcelain 2>/dev/null)" ] && continue
        rmv "$d"
    done
fi

committed_set=$(git -C "$REPO" log --format='%s' 2>/dev/null | sed -n 's/^\([A-Za-z][A-Za-z0-9._-]*\):.*/\1/p' | sort -u)
in_committed_set() { printf '%s\n' "$committed_set" | grep -qxF "$1"; }

find "$FLEET/logs" -maxdepth 1 -type f -mmin +360 2>/dev/null | while read -r f; do
    bn=$(basename "$f")
    case "$bn" in BULKTEST*|COORD*) continue ;; esac
    ln=${bn%%.*}
    is_active "$ln" && continue
    protected "$bn" || rmv "$f"
done

find "$FLEET/done" -maxdepth 1 -type f -mmin +720 2>/dev/null | while read -r f; do
    bn=$(basename "$f")
    case "$bn" in BULKTEST*|COORD*) continue ;; esac
    ln=${bn%%.*}
    is_active "$ln" && continue
    protected "$bn" || rmv "$f"
done

for _dir in "$FLEET/test-requests" "$FLEET/progress"; do
    [ -d "$_dir" ] || continue
    find "$_dir" -maxdepth 1 -type f -mmin +720 2>/dev/null | while read -r f; do
        bn=$(basename "$f")
        case "$bn" in BULKTEST*|COORD*|SUMMARY.md) continue ;; esac
        ln=${bn%%.*}
        is_active "$ln" && continue
        protected "$bn" && continue
        in_committed_set "$ln" && rmv "$f"
    done
done

for _dir in "$FLEET/test-results" "$FLEET/reports"; do
    [ -d "$_dir" ] || continue
    find "$_dir" -maxdepth 1 -type f -mmin +1440 2>/dev/null | while read -r f; do
        bn=$(basename "$f")
        case "$bn" in BULKTEST*|COORD*|SUMMARY.md) continue ;; esac
        ln=${bn%-report.md}
        ln=${ln%%.*}
        is_active "$ln" && continue
        protected "$bn" && continue
        in_committed_set "$ln" && rmv "$f"
    done
done

if [ -d "$FLEET/claims" ]; then
    for c in "$FLEET"/claims/*; do
        [ -d "$c" ] && [ -f "$c/done" ] || continue
        cb=$(basename "$c"); cmt=${cb##*-}; cl=${cb%-"$cmt"}
        is_active "$cl" && continue
        protected "$cl" && continue
        in_committed_set "$cl" || continue
        [ -n "$(find "$c" -maxdepth 0 -mmin +360 2>/dev/null)" ] && rmv "$c"
    done
fi
exit 0
