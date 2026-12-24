#!/bin/bash
# Prunes stale EdenOS fleet images, claims, worktrees, objdirs, sysroots, and scratch outputs.
#   clean.sh           full pass (every 30 min)
#   clean.sh --quick   only temporary VM images and leaked image staging (every minute, and after each regression gate)
# DRY=1 prints what would go. Every pass that frees something is recorded in fleet/space.log.
set -u
QUICK=0
[ "${1:-}" = "--quick" ] && QUICK=1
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
free_kb() { df -k "$FLEET" 2>/dev/null | awk 'NR==2 {print $4}'; }
LOW_GB=${LOW_GB:-60}
START_KB=$(free_kb)

# One pass at a time. The lock names its owner, so a killed pass does not block the next one.
LOCK="$FLEET/.clean_lock"
if [ "$DRY" != 1 ]; then
    if ! mkdir "$LOCK" 2>/dev/null; then
        lpid=$(cat "$LOCK/pid" 2>/dev/null || true)
        [ -n "$lpid" ] && kill -0 "$lpid" 2>/dev/null && exit 0
        [ -n "$lpid" ] || [ -n "$(find "$LOCK" -maxdepth 0 -mmin +2 2>/dev/null)" ] || exit 0
        rm -rf "$LOCK"; mkdir "$LOCK" 2>/dev/null || exit 0
    fi
    echo $$ > "$LOCK/pid"
fi
finish() {
    [ "$DRY" != 1 ] || return 0
    local end_kb got
    end_kb=$(free_kb)
    got=$(( (${end_kb:-0} - ${START_KB:-0}) / 1048576 ))
    # free space is shared with running builds, so "change" is net, not the exact size removed
    if [ "$QUICK" = 0 ] || [ "$got" -ge 1 ] || [ "${end_kb:-0}" -lt $((LOW_GB * 1048576)) ]; then
        echo "$(date '+%F %H:%M:%S') mode=$([ "$QUICK" = 1 ] && echo quick || echo full) free_gb=$((${end_kb:-0} / 1048576)) change_gb=$got" >> "$FLEET/space.log"
    fi
    rm -rf "$LOCK"
}
trap finish EXIT
trap 'exit 1' INT TERM

file_mtime() { python3 -c 'import os, sys; print(int(os.path.getmtime(sys.argv[1])))' "$1" 2>/dev/null || echo 0; }

# Temporary VM images and leaked image staging. Gates build ~4 GB per run in /tmp, up to one a
# minute, and mkimage.sh cannot remove its staging folder when it is killed with SIGKILL.
# Only images go here: logs and screenshots stay until the full pass.
quick_sweep() {
    local age open_all cmds tmp f d top
    age=${QUICK_AGE_MIN:-5}
    [ "${START_KB:-0}" -lt $((LOW_GB * 1048576)) ] && [ "$age" -gt 3 ] && age=3
    # without a list of open files nothing can be judged unused
    open_all=$(lsof -Fn 2>/dev/null | sed -n 's/^n//p' | sort -u)
    [ -n "$open_all" ] || { log "quick: no lsof output, skipped"; return 0; }
    cmds=$(ps -axww -o command= 2>/dev/null)
    for d in /private/tmp/hb-* /private/tmp/HB-* /private/tmp/p[0-9]-* /private/tmp/P[0-9]-* /private/tmp/eden-* /private/tmp/app-* /private/tmp/APP-* /private/tmp/*-gate /private/tmp/*-gate-* /private/tmp/slot*; do
        [ -d "$d" ] || continue
        top=${d#/private}
        # still being written (a gate logs while it runs), or named by a running command: leave it alone
        [ -z "$(find "$d" -mmin -"$age" -print -quit 2>/dev/null)" ] || continue
        grep -qE -- "$top(/|[[:space:]]|\$)" <<< "$cmds" && continue
        find "$d" -type f \( -name '*.img' -o -name '*.qcow2' -o -name '*.hfs' \) 2>/dev/null |
        while IFS= read -r f; do
            grep -qxF -- "$f" <<< "$open_all" || rmv "$f"
        done
    done
    tmp=$(getconf DARWIN_USER_TEMP_DIR 2>/dev/null) || return 0
    tmp=${tmp%/}
    [ -d "$tmp" ] || return 0
    # ctime, not mtime: staging copies keep the old mtime of their sources
    for d in "$tmp"/ravynos-stage.* "$tmp"/hb-* "$tmp"/HB-*; do
        [ -d "$d" ] && [ ! -L "$d" ] || continue
        [ -z "$(find "$d" -cmin -"${STAGE_AGE_MIN:-30}" -print -quit 2>/dev/null)" ] || continue
        grep -qF -- "${d##*/}" <<< "$cmds" && continue
        grep -qF -- "/${d##*/}" <<< "$open_all" && continue
        rmv "$d"
    done
}
quick_sweep
[ "$QUICK" = 0 ] || exit 0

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
            if [ "$cur_mt" != "$cmt" ] && [ -n "$(find "$c" -maxdepth 0 -mtime +2 2>/dev/null)" ]; then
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

# Reap orphaned (ppid=1) processes left behind by dead/finished lanes.
reap_lane_orphans() {
    local pid ppid cmd lane cwd
    ps -eo pid=,ppid=,command= 2>/dev/null | while read -r pid ppid cmd; do
        [ "${ppid:-0}" = "1" ] || continue
        [ "$pid" = "$$" ] && continue
        case "$cmd" in
            *fleet.sh*|*clean.sh*|*caffeinate*|*opencode*|*agy*|*Gemini*|*VSCodium*|*iTerm*|*Terminal*|*BULKTEST*|*COORD*)
                continue ;;
        esac
        lane=$(printf '%s\n' "$cmd" | sed -En \
            -e 's#.*/wt/([A-Za-z0-9._-]+)(/|[[:space:]]|$).*#\1#p' \
            -e 's#.*out/([A-Za-z0-9._-]+)(/|[[:space:]]|$).*#\1#p' \
            -e 's#.*sysroot-([A-Za-z0-9._-]+)(/|[[:space:]]|$).*#\1#p' | head -n 1)
        if [ -z "$lane" ]; then
            cwd=$(lsof -a -d cwd -Fn -p "$pid" 2>/dev/null | sed -n 's/^n//p' | head -n 1)
            lane=$(printf '%s\n' "$cwd" | sed -En \
                -e 's#.*/wt/([A-Za-z0-9._-]+)(/|$).*#\1#p' \
                -e 's#.*/out/([A-Za-z0-9._-]+)(/|$).*#\1#p' | head -n 1)
        fi
        [ -n "$lane" ] || continue
        case "$lane" in arm64*|amd64*|x86_64*|COORD*|BULKTEST*|fleet|warmvm*) continue ;; esac
        is_active "$lane" && continue
        if [ "$DRY" = 1 ]; then
            echo "would reap orphan pid=$pid lane=$lane cmd=$cmd"
        else
            log "reap orphan pid=$pid lane=$lane cmd=$cmd"
            kill -TERM "$pid" 2>/dev/null || true
            sleep 1
            kill -0 "$pid" 2>/dev/null && kill -KILL "$pid" 2>/dev/null || true
        fi
    done
}
reap_lane_orphans

# Reap QEMU guests whose launcher died (ppid=1) once older than QEMU_ORPHAN_MIN
# minutes.  Gates start QEMU in its own session, so a killed gate leaves the
# guest burning CPU forever.  Only EdenOS paths; warm VMs detach on purpose.
# A headless eden-desktop.sh wrapper stays QEMU's parent when its gate dies, so
# an orphaned wrapper counts too; it exits by itself once QEMU is gone.
QEMU_ORPHAN_MIN=${QEMU_ORPHAN_MIN:-25}
is_orphan_qemu() {
    local pp cmd
    pp=$(ps -o ppid= -p "$1" 2>/dev/null | tr -d ' ')
    [ -n "$pp" ] || return 1
    if [ "$pp" != 1 ]; then
        case "$(ps -ww -o command= -p "$pp" 2>/dev/null)" in
            *eden-desktop.sh*--headless*) ;;
            *) return 1 ;;
        esac
        [ "$(ps -o ppid= -p "$pp" 2>/dev/null | tr -d ' ')" = 1 ] || return 1
    fi
    cmd=$(ps -ww -o command= -p "$1" 2>/dev/null)
    case "${cmd%% *}" in qemu-system-*|*/qemu-system-*) ;; *) return 1 ;; esac
    case "$cmd" in *warmvm*) return 1 ;; esac
    case "$cmd" in
        */eden-os/*|*/tmp/eden-*|*/tmp/[Hh][Bb]-*|*/tmp/[Pp]8-*|*/tmp/*-gate/*) return 0 ;;
    esac
    return 1
}
reap_orphan_qemus() {
    local pid mins i
    ps -axo pid=,ppid=,etime=,comm= 2>/dev/null | awk '/qemu-system-/ {
        d = 0; t = $3
        if (split(t, a, "-") == 2) { d = a[1]; t = a[2] }
        n = split(t, h, ":")
        print $1, d * 1440 + (n == 3 ? h[1] * 60 + h[2] : h[1] + 0)
    }' | while read -r pid mins; do
        [ "$mins" -ge "$QEMU_ORPHAN_MIN" ] || continue
        is_orphan_qemu "$pid" || continue
        if [ "$DRY" = 1 ]; then echo "would reap orphan qemu pid=$pid age=${mins}m"; continue; fi
        log "reap orphan qemu pid=$pid age=${mins}m cmd=$(ps -ww -o command= -p "$pid" | cut -c1-300)"
        kill -TERM "$pid" 2>/dev/null || true
        i=0
        while [ "$i" -lt 5 ] && kill -0 "$pid" 2>/dev/null; do sleep 1; i=$((i + 1)); done
        is_orphan_qemu "$pid" && kill -KILL "$pid" 2>/dev/null
    done
}
reap_orphan_qemus

# Free boot slots whose recorded owner is dead.
for s in "$FLEET"/../coord/bootslot.*; do
    [ -f "$s/owner" ] || continue
    opid=$(awk '{print $2; exit}' "$s/owner" 2>/dev/null || true)
    case "$opid" in ''|*[!0-9]*) continue ;; esac
    kill -0 "$opid" 2>/dev/null || rmv "$s"
done

is_old_dir() {
    [ -n "$(find "$1" -maxdepth 0 -mmin +30 2>/dev/null)" ]
}

is_committed_lane() {
    [ -n "$(git -C "$REPO" log --grep="^$1:" -n 1 --format='%h' 2>/dev/null || true)" ]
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
openimg=$(lsof -Fn 2>/dev/null | sed -n 's/^n//p' | grep -E '\.(img|qcow2)$' | sort -u || true)
for _out in "$OUT" "$FLEET/../out" "$BUILD/out" "$BUILD/evidence"; do
    [ -d "$_out" ] || continue
    find "$_out" -type f \( -name '*.img' -o -name '*.qcow2' \) -mmin +"$IMG_AGE" 2>/dev/null |
    while read -r f; do
        printf '%s\n' "$openimg" | grep -qxF "$f" && continue
        rel=${f#"$_out"/}
        top=${rel%%/*}
        case "$top" in warmvm*) continue ;; esac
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
        [ -d "$WT/$n" ] && ! is_committed_lane "$n" && [ -n "$(git -C "$WT/$n" status --porcelain 2>/dev/null | grep -v '^??')" ] && continue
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
        elif [ -z "$(git -C "$d" status --porcelain 2>/dev/null)" ]; then
            wt_head=$(git -C "$d" rev-parse HEAD 2>/dev/null || true)
            [ -n "$wt_head" ] && git -C "$REPO" merge-base --is-ancestor "$wt_head" HEAD 2>/dev/null && can_rm=1
        fi
        if [ "$can_rm" = 1 ]; then
            if [ "$DRY" = 1 ]; then
                echo "would worktree remove $d"
            else
                git -C "$REPO" worktree remove --force "$d" 2>/dev/null || rm -rf -- "$d"
                git -C "$REPO" branch -D "lane/$L" 2>/dev/null || true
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

# Old per-lane and per-ticket build folders that nothing has written to for 3 days.
if [ -d "$BUILD" ]; then
    for d in "$BUILD"/ninja-arm64-F[0-9]* "$BUILD"/sdk-C[0-9]* "$BUILD"/sdk-K[0-9]* "$BUILD"/obj-app-* "$BUILD"/obj-p[0-9]* \
             "$BUILD"/obj-slot[0-9]* "$BUILD"/obj-*-slot[0-9]* "$BUILD"/obj-vf[0-9]*; do
        [ -d "$d" ] && [ ! -L "$d" ] || continue
        n=$(basename "$d")
        is_active "${n##*-}" && continue
        protected_keep "$n" && continue
        [ -z "$(find "$d" -mtime -"${BUILD_AGE_DAYS:-3}" -print -quit 2>/dev/null)" ] || continue
        ps -axww -o command= | grep -v grep | grep -qF -- "/$n" && continue
        rmv "$d"
    done
fi

# Antigravity saves every large command output twice. Compress them in chats idle for 3 days; nothing is lost.
BRAIN="$HOME/.gemini/antigravity-cli/brain"
if [ -d "$BRAIN" ]; then
    for c in "$BRAIN"/*/; do
        [ -d "$c.system_generated" ] || continue
        [ -z "$(find "$c" -type f ! -name '*.gz' -mtime -3 -print -quit 2>/dev/null)" ] || continue
        find "$c.system_generated" -type f \( -path '*/steps/*/output.txt' -o -path '*/tasks/*.log' \) -size +1M 2>/dev/null |
        while IFS= read -r f; do
            if [ "$DRY" = 1 ]; then echo "would gzip $f"; else gzip -f -- "$f" && log "gzip $f"; fi
        done
    done
fi

find "$FLEET/logs" -maxdepth 1 -type f -mtime +2 2>/dev/null | while read -r f; do
    protected "$(basename "$f")" || rmv "$f"
done

# Sweep stale EdenOS gate directories in /private/tmp (gates often write 5-12 GB images there)
TMP_AGE=${TMP_AGE_MIN:-5}
open_tmp=$(lsof -Fn 2>/dev/null | sed -n 's/^n//p' | grep '^/private/tmp/' | sort -u || true)
for d in /private/tmp/hb-* /private/tmp/HB-* /private/tmp/p[0-9]-* /private/tmp/P[0-9]-* /private/tmp/eden-* /private/tmp/app-* /private/tmp/APP-* /private/tmp/*-gate /private/tmp/*-gate-* /private/tmp/qa-* /private/tmp/slot*; do
    [ -e "$d" ] || continue
    [ -z "$(find "$d" -mmin -"$TMP_AGE" -print -quit 2>/dev/null)" ] || continue
    if [ -n "$open_tmp" ] && printf '%s\n' "$open_tmp" | grep -q "^$d/"; then
        continue
    fi
    rmv "$d"
done
exit 0
