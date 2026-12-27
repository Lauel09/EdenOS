#!/bin/bash
# Prunes stale EdenOS fleet images, claims, worktrees, objdirs, sysroots, and scratch outputs.
#   clean.sh           full pass
#   clean.sh --quick   only temporary VM images and leaked image staging
#   clean.sh --auto    full pass if FULL_INTERVAL_MIN (default 30) min have passed since the last one, else quick
# DRY=1 prints what would go. Every pass that frees something is recorded in fleet/space.log.
set -u
MODE="full"
case "${1:-}" in
    --quick) MODE="quick" ;;
    --auto)  MODE="auto" ;;
esac
QUICK=0
[ "$MODE" = "quick" ] && QUICK=1
FULL_DONE=0
FULL_INTERVAL_MIN=${FULL_INTERVAL_MIN:-30}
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
ROOT=$(cd "$FLEET/.." && pwd)
REPO=$(cd "$REPO" && pwd)
OUT="$REPO/out"
BUILD="$ROOT/build"
WT="$ROOT/wt"
KEEP_LADDERS=${KEEP_LADDERS:-6}
KEEP_SMALL=${KEEP_SMALL:-20}
DRY=${DRY:-0}
log() { echo "[clean $(date +%H:%M:%S)] $*" >> "$FLEET/clean.log"; }
rmv() { if [ "$DRY" = 1 ]; then echo "would rm $1"; else rm -rf -- "$1"; log "rm $1"; fi; }
free_kb() { df -k "$FLEET" 2>/dev/null | awk 'NR==2 {print $4}'; }
# GiB, as df counts: 159 GiB is the 170 GB that Finder shows
TARGET_GB=${TARGET_GB:-159}
LOW_GB=${LOW_GB:-$TARGET_GB}
URGENT_GB=${URGENT_GB:-40}
CCACHE_CAP_GB=${CCACHE_CAP_GB:-4}
START_KB=$(free_kb)

file_mtime() { stat -f %m "$1" 2>/dev/null || stat -c %Y "$1" 2>/dev/null || echo 0; }
full_pass_due() {
    local stamp="$FLEET/.last_full_clean" last now
    [ -f "$stamp" ] || return 0
    last=$(file_mtime "$stamp")
    now=$(date +%s)
    [ $((now - last)) -ge $(( ${FULL_INTERVAL_MIN:-30} * 60 )) ]
}
if [ "$MODE" = "auto" ]; then
    if full_pass_due; then QUICK=0; else QUICK=1; fi
fi

# Two locks: QUICK_LOCK covers fast image cleanup (runs every minute, never waits for
# source sharing or other slow steps), while FULL_LOCK covers slow work.
QUICK_LOCK="$FLEET/.clean_quick_lock"
FULL_LOCK="$FLEET/.clean_full_lock"
HELD_QUICK_LOCK=0
HELD_FULL_LOCK=0

acquire_lock() {
    local lock="$1" lpid
    [ "$DRY" != 1 ] || return 0
    if ! mkdir "$lock" 2>/dev/null; then
        lpid=$(cat "$lock/pid" 2>/dev/null || true)
        [ -n "$lpid" ] && kill -0 "$lpid" 2>/dev/null && return 1
        [ -n "$lpid" ] || [ -n "$(find "$lock" -maxdepth 0 -mmin +2 2>/dev/null)" ] || return 1
        rm -rf "$lock"; mkdir "$lock" 2>/dev/null || return 1
    fi
    echo $$ > "$lock/pid"
    return 0
}
release_lock() {
    local lock="$1"
    [ "$DRY" != 1 ] || return 0
    rm -rf "$lock"
}
finish() {
    [ "$DRY" != 1 ] || return 0
    local end_kb got
    end_kb=$(free_kb)
    got=$(( (${end_kb:-0} - ${START_KB:-0}) / 1048576 ))
    # free space is shared with running builds, so "change" is net, not the exact size removed
    if [ "$QUICK" = 0 ] || [ "$got" -ge 1 ] || [ "${end_kb:-0}" -lt $((LOW_GB * 1048576)) ]; then
        echo "$(date '+%F %H:%M:%S') mode=$([ "$QUICK" = 1 ] && echo quick || echo full) free_gb=$((${end_kb:-0} / 1048576)) change_gb=$got" >> "$FLEET/space.log"
    fi
    if [ "$QUICK" = 0 ] && [ "${FULL_DONE:-0}" = 1 ]; then
        touch "$FLEET/.last_full_clean" 2>/dev/null || true
    fi
    [ "$HELD_QUICK_LOCK" = 1 ] && release_lock "$QUICK_LOCK"
    [ "$HELD_FULL_LOCK" = 1 ] && release_lock "$FULL_LOCK"
}
trap finish EXIT
trap 'exit 1' INT TERM

notify_user() {
    local title="$1" msg="$2"
    osascript -e "display notification \"$msg\" with title \"$title\"" >/dev/null 2>&1 || true
}

# Urgent low-space alert: when free space drops below URGENT_GB (40 GiB), sweep idle images
# after 1 minute and notify (at most once per URGENT_ALERT_MIN, default 30 min).
alert_urgent() {
    local free
    free=$(($(free_kb) / 1048576))
    [ "$DRY" != 1 ] && [ "$free" -lt "${URGENT_GB:-40}" ] || return 0
    [ -z "$(find "$FLEET/.urgent_space_alert" -mmin -"${URGENT_ALERT_MIN:-30}" 2>/dev/null)" ] || return 0
    touch "$FLEET/.urgent_space_alert"
    log "URGENT: $free GiB free (< ${URGENT_GB:-40} GiB); sweeping idle images after 1 min"
    notify_user "EdenOS disk space urgent" "$free GiB free (< ${URGENT_GB:-40} GiB). Sweeping idle VM images after 1 min."
}

# Total private (unshared) bytes owned solely by files under $1 via APFS ATTR_CMNEXT_PRIVATESIZE.
# Tracks clone build/ccache via APFS CoW, so du/st_blocks overcount shared blocks.
dir_private_bytes() {
    [ -d "$1" ] || { echo 0; return 0; }
    /usr/bin/python3 - "$1" <<'PY' 2>/dev/null || echo 0
import ctypes, os, struct, sys

libc = ctypes.CDLL("/usr/lib/libSystem.B.dylib", use_errno=True)
ATTR_BIT_MAP_COUNT = 5
ATTR_CMNEXT_PRIVATESIZE = 0x00000008
FSOPT_NOFOLLOW = 0x00000001
FSOPT_ATTR_CMN_EXTENDED = 0x00000020

class AttrList(ctypes.Structure):
    _fields_ = [
        ("bitmapcount", ctypes.c_uint16),
        ("reserved", ctypes.c_uint16),
        ("commonattr", ctypes.c_uint32),
        ("volattr", ctypes.c_uint32),
        ("dirattr", ctypes.c_uint32),
        ("fileattr", ctypes.c_uint32),
        ("forkattr", ctypes.c_uint32),
    ]

al = AttrList(ATTR_BIT_MAP_COUNT, 0, 0, 0, 0, 0, ATTR_CMNEXT_PRIVATESIZE)
buf = ctypes.create_string_buffer(16)
total = 0
for root, dirs, files in os.walk(sys.argv[1], followlinks=False):
    for name in files:
        p = os.path.join(root, name)
        try:
            if libc.getattrlist(os.fsencode(p), ctypes.byref(al), buf, 16, FSOPT_NOFOLLOW | FSOPT_ATTR_CMN_EXTENDED) == 0:
                total += struct.unpack("<IQ", buf.raw[:12])[1]
        except Exception:
            pass
print(total)
PY
}

# True when a directory (or its immediate subtree) holds a persistent VM marker (.persistent-vm),
# or when a file sits inside a folder marked persistent.
has_persistent_vm() {
    local p="$1"
    if [ -d "$p" ]; then
        [ -n "$(find "$p" -maxdepth 3 -name '.persistent-vm' -print -quit 2>/dev/null)" ]
    else
        local dir="${p%/*}"
        [ -f "$dir/.persistent-vm" ] || [ -f "${dir%/*}/.persistent-vm" ]
    fi
}

# True when a file sits inside a staging root tree (e.g. .stage-root.*, ravynos-stage.*,
# sysroot-stage). Copies there keep old source mtimes (such as test_apfs.img fixtures)
# and must not be deleted by image sweeps while a build may still need them.
is_staging_root() {
    case "$1" in
        *stage-root*/*|*/ravynos-stage.*/*|*/sysroot-stage/*) return 0 ;;
    esac
    return 1
}

# Temporary VM images and leaked image staging. Gates build ~4 GB per run in /tmp, up to one a
# minute, and mkimage.sh cannot remove its staging folder when it is killed with SIGKILL.
# Only images go here: logs, builds, worktrees and screenshots stay.
quick_sweep() {
    local age open_all cmds tmp tmp_root user_tmp f d top parent
    age=${QUICK_AGE_MIN:-5}
    [ "${START_KB:-0}" -lt $((LOW_GB * 1048576)) ] && [ "$age" -gt 3 ] && age=3
    [ "${START_KB:-0}" -lt $((${URGENT_GB:-40} * 1048576)) ] && [ "$age" -gt 1 ] && age=1
    # without a list of open files nothing can be judged unused
    open_all=$(lsof -Fn 2>/dev/null | sed -n 's/^n//p' | sort -u)
    [ -n "$open_all" ] || { log "quick: no lsof output, skipped"; return 0; }
    cmds=$(ps -axww -o command= 2>/dev/null)
    tmp_root=${TMP_SWEEP_ROOT:-/private/tmp}
    if [ -d "$tmp_root" ]; then
        while IFS= read -r d; do
            [ -d "$d" ] && [ ! -L "$d" ] || continue
            protected_path "$d" && continue
            [ -f "$d/.persistent-vm" ] && continue
            top=${d#/private}
            # still being written (a gate logs while it runs), or named by a running command: leave it alone
            [ -z "$(find "$d" -mmin -"$age" -print -quit 2>/dev/null)" ] || continue
            grep -qE -- "$top(/|[[:space:]]|\$)" <<< "$cmds" && continue
            find "$d" -type f \( -name '*.img' -o -name '*.qcow2' -o -name '*.hfs' \) 2>/dev/null |
            while IFS= read -r f; do
                is_staging_root "$f" && continue
                has_persistent_vm "$f" && continue
                grep -qxF -- "$f" <<< "$open_all" && continue
                grep -qF -- "${f%/*}" <<< "$cmds" && continue
                protected_path "$f" || rmv "$f"
            done
        done < <(find "$tmp_root" -mindepth 1 -maxdepth 1 -type d -user "$(id -u)" ! -name 'com.apple.*' ! -name 'claude-*' 2>/dev/null)
        # Idle VM images in Claude session scratchpads after 6 hours (images only, never other files).
        local claude_age=${CLAUDE_SCRATCH_AGE_MIN:-360}
        for d in "$tmp_root"/claude-*/s/*/scratchpad; do
            [ -d "$d" ] && [ ! -L "$d" ] || continue
            protected_path "$d" && continue
            [ -f "$d/.persistent-vm" ] && continue
            find "$d" -type f -user "$(id -u)" \( -name '*.img' -o -name '*.qcow2' -o -name '*.hfs' \) -mmin +"$claude_age" 2>/dev/null |
            while IFS= read -r f; do
                is_staging_root "$f" && continue
                has_persistent_vm "$f" && continue
                grep -qxF -- "$f" <<< "$open_all" && continue
                grep -qF -- "${f%/*}" <<< "$cmds" && continue
                protected_path "$f" || rmv "$f"
            done
        done
    fi
    tmp=${USER_TMP_SWEEP_ROOT:-$(getconf DARWIN_USER_TEMP_DIR 2>/dev/null || true)}
    tmp=${tmp%/}
    [ -n "$tmp" ] && [ -d "$tmp" ] || return 0
    # Canonicalize (/var/folders -> /private/var/folders) so lsof paths match exactly.
    user_tmp=$(cd "$tmp" 2>/dev/null && pwd -P) || user_tmp="$tmp"
    # Sweep idle VM images anywhere in user temp (including opencode/). Images only:
    # keep logs, builds, worktrees, open files, running commands, keep.txt, .persistent-vm.
    find "$user_tmp" -maxdepth 10 \( -path "$user_tmp/com.apple.*" -o -path "$user_tmp/claude-*" -o -name '.git' -o -name 'node_modules' -o -name 'EdenOS' \) -prune -o \
        -type f -user "$(id -u)" \( -name '*.img' -o -name '*.qcow2' -o -name '*.hfs' \) -print 2>/dev/null |
    while IFS= read -r f; do
        is_staging_root "$f" && continue
        has_persistent_vm "$f" && continue
        protected_path "$f" && continue
        grep -qxF -- "$f" <<< "$open_all" && continue
        parent=${f%/*}
        if [ "$parent" != "$user_tmp" ]; then
            [ -z "$(find "$parent" -maxdepth 1 -type f -mmin -"$age" -print -quit 2>/dev/null)" ] || continue
            grep -qF -- "${parent#/private}" <<< "$cmds" && continue
        else
            [ -z "$(find "$f" -mmin -"$age" -print -quit 2>/dev/null)" ] || continue
            grep -qF -- "${f#/private}" <<< "$cmds" && continue
        fi
        rmv "$f"
    done
    # ctime, not mtime: staging copies keep the old mtime of their sources
    for d in "$user_tmp"/ravynos-stage.* "$user_tmp"/hb-* "$user_tmp"/HB-*; do
        [ -d "$d" ] && [ ! -L "$d" ] || continue
        has_persistent_vm "$d" && continue
        [ -z "$(find "$d" -cmin -"${STAGE_AGE_MIN:-30}" -print -quit 2>/dev/null)" ] || continue
        grep -qF -- "${d##*/}" <<< "$cmds" && continue
        grep -qF -- "/${d##*/}" <<< "$open_all" && continue
        protected_path "$d" || rmv "$d"
    done
}
# Track workspaces (tracks/*/build, tracks/*/out, tracks/*/EdenOS/out) keep their own
# evidence/gate/vm-img/out images. Only images go; logs, artifacts, .A4-image-cache and
# screenshots stay.
track_sweep() {
    local root age open_all cmds f d dirs=()
    root=$(cd "$FLEET/.." && pwd) || return 0
    [ -d "$root/tracks" ] || return 0
    age=${EVIDENCE_AGE_MIN:-10}
    [ "${START_KB:-0}" -lt $((${URGENT_GB:-40} * 1048576)) ] && [ "$age" -gt 1 ] && age=1
    open_all=$(lsof -Fn 2>/dev/null | sed -n 's/^n//p' | sort -u)
    [ -n "$open_all" ] || return 0
    cmds=$(ps -axww -o command= 2>/dev/null)
    for d in "$root"/tracks/*/build/evidence "$root"/tracks/*/build/out \
             "$root"/tracks/*/build/gate-* "$root"/tracks/*/build/vm-img-* \
             "$root"/tracks/*/build/*-img "$root"/tracks/*/build/*-img-* \
             "$root"/tracks/*/build/images "$root"/tracks/*/build/image-work \
             "$root"/tracks/*/build/*-out "$root"/tracks/*/build/*-out[0-9]* \
             "$root"/tracks/*/build/manual-check-* \
             "$root"/tracks/*/out "$root"/tracks/*/EdenOS/out; do
        [ -d "$d" ] && dirs+=("$d")
    done
    if [ "${#dirs[@]}" -gt 0 ]; then
        find "${dirs[@]}" \( -name artifacts -o -name '.A4-image-cache' \) -prune -o -type f \
            \( -name '*.img' -o -name '*.qcow2' -o -name '*.hfs' \) -mmin +"$age" -print 2>/dev/null |
        while IFS= read -r f; do
            is_staging_root "$f" && continue
            has_persistent_vm "$f" && continue
            grep -qxF -- "$f" <<< "$open_all" && continue
            # a run that is between steps still names its image folder
            grep -qF -- "${f%/*}" <<< "$cmds" && continue
            protected_path "$f" || rmv "$f"
        done
    fi
    # staging trees a run leaves behind. ctime: copies keep the old mtime of their sources
    find "$root"/tracks/*/build/evidence -type d \( -name '.stage-root.*' -o -name sysroot-stage \) -prune -print 2>/dev/null |
    while IFS= read -r f; do
        [ -z "$(find "$f" -cmin -30 -print -quit 2>/dev/null)" ] || continue
        grep -qF -- "${f%/*}" <<< "$cmds" && continue
        grep -qF -- "$f/" <<< "$open_all" && continue
        protected_path "$f" || rmv "$f"
    done
}

# Keep TARGET_GB free. Below it, give up things a build can make again, cheapest first,
# and stop as soon as the target is met.
short_of_target() { [ "$(free_kb)" -lt $((TARGET_GB * 1048576)) ]; }
reclaim_to_target() {
    short_of_target || return 0
    local open_all cmds f d cap
    open_all=$(lsof -Fn 2>/dev/null | sed -n 's/^n//p' | sort -u)
    [ -n "$open_all" ] || return 0
    cmds=$(ps -axww -o command= 2>/dev/null)

    # 1. idle disk images anywhere in a build folder (gate and live-check images)
    find "$ROOT"/build "$ROOT"/tracks/*/build \
        \( -name app-corpus -o -name third_party -o -name last-good -o -name ccache \
           -o -name Developer -o -name 'llvm-*' -o -name 'obj*' -o -name 'ninja-*' -o -name 'sysroot*' \) -prune -o \
        -type f \( -name '*.img' -o -name '*.qcow2' -o -name '*.hfs' \) \
        \( -path '*/img/*' -o -path '*/img[0-9]*/*' -o -path '*/img-*/*' -o -path '*/*-img/*' -o -path '*/images/*' \) \
        -mmin +30 -print 2>/dev/null |
    while IFS= read -r f; do
        is_staging_root "$f" && continue
        has_persistent_vm "$f" && continue
        grep -qxF -- "$f" <<< "$open_all" && continue
        grep -qF -- "${f%/*}" <<< "$cmds" && continue
        protected_path "$f" || rmv "$f"
    done

    # 2. shrink compiler caches only when they hold real private space of their own
    # (ATTR_CMNEXT_PRIVATESIZE), and at most once a day
    local caps="" priv min_priv ccap=${CCACHE_CAP_GB:-4}
    if [ -z "$(find "$FLEET/.ccache_trim" -mmin -1440 2>/dev/null)" ]; then
        caps="$ccap $((ccap / 2))"
        [ "$DRY" = 1 ] || touch "$FLEET/.ccache_trim"
    fi
    for cap in $caps; do
        short_of_target || return 0
        command -v ccache >/dev/null 2>&1 || PATH="$PATH:/opt/homebrew/bin:/usr/local/bin"
        command -v ccache >/dev/null 2>&1 || break
        min_priv=$(( ${CCACHE_MIN_PRIVATE_MB:-$((cap * 1024))} * 1048576 ))
        for d in "$ROOT"/build/ccache "$ROOT"/tracks/*/build/ccache; do
            [ -d "$d" ] && [ ! -L "$d" ] || continue
            priv=$(dir_private_bytes "$d")
            [ "${priv:-0}" -ge "$min_priv" ] || continue
            if [ "$DRY" = 1 ]; then echo "would trim $d to ${cap}G (private=$((priv / 1048576))M)"; continue; fi
            CCACHE_DIR="$d" ccache -M "${cap}G" >/dev/null 2>&1 && CCACHE_DIR="$d" ccache -c >/dev/null 2>&1 &&
                log "ccache $d capped at ${cap}G (private=$((priv / 1048576))M)"
        done
    done

    # 3. gate builds nothing has used for an hour. Only what the gate makes again by itself:
    # passed/ (read by the commit hooks), paused and anything else in the folder stay.
    for d in "$ROOT"/build/gui-gate "$ROOT"/tracks/*/build/gui-gate; do
        short_of_target || return 0
        [ -d "$d" ] && [ ! -L "$d" ] || continue
        [ -z "$(find "$d" -mmin -60 -print -quit 2>/dev/null)" ] || continue
        grep -qF -- "$d" <<< "$cmds" && continue
        grep -qF -- "$d/" <<< "$open_all" && continue
        protected_path "$d" && continue
        # sync.ref goes first: without it the gate starts from a clean copy
        for f in sync.ref img.ref img2 obj-arm64 sdk-arm64 sysroot-arm64; do
            [ ! -e "$d/$f" ] || rmv "$d/$f"
        done
    done

    [ "$DRY" = 1 ] || { short_of_target && log "SHORT: $(($(free_kb) / 1048576)) GiB free, target $TARGET_GB; nothing else is safe to delete automatically"; }
    return 0
}
protected_path() {
    local c g hit=1
    set -f
    for g in $(grep -vE '^[[:space:]]*(#|$)' "$FLEET/keep.txt" 2>/dev/null); do
        for c in $(printf %s "${1#"$ROOT"/}" | tr / ' '); do
            case "$c" in $g) hit=0 ;; esac
        done
    done
    set +f
    return "$hit"
}

# True when a worktree, or a folder it stands in, is at this path. Those may hold uncommitted
# work, so only worktree_sweep may remove them.
holds_worktree() {
    git -C "$REPO" worktree list --porcelain 2>/dev/null | sed -n 's/^worktree //p' |
        awk -v p="$1" '$0 == p || index($0, p "/") == 1 {f=1} END {exit !f}'
}

# Review and comparison worktrees left in temporary folders: a full source copy each.
# Removed when idle for WT_IDLE_MIN, with nothing uncommitted, and the commit is on a branch.
worktree_sweep() {
    local open_all cmds tmp_root w top cand head rest
    open_all=$(lsof -Fn 2>/dev/null | sed -n 's/^n//p' | sort -u)
    [ -n "$open_all" ] || return 0
    cmds=$(ps -axww -o command= 2>/dev/null)
    tmp_root=$(cd "${TMPDIR:-/tmp}" 2>/dev/null && pwd -P) || tmp_root=""
    tmp_root=${tmp_root%/}
    git -C "$REPO" worktree list --porcelain 2>/dev/null | sed -n 's/^worktree //p' |
    while IFS= read -r w; do
        case "$w" in /private/tmp/*|/private/var/folders/*) ;; *) continue ;; esac
        [ -d "$w" ] || continue
        # tracks and reviews use <folder>/EdenOS beside <folder>/build and <folder>/coord;
        # never promote top to /private/tmp or a TMPDIR root
        top=$w
        if [ "${w##*/}" = EdenOS ]; then
            cand=${w%/*}
            case "$cand" in
                ""|/|/tmp|/private/tmp) ;;
                *)
                    if [ "$cand" != "$tmp_root" ] &&
                        [[ ! "$cand" =~ ^(/private)?/var/folders/[^/]+/[^/]+/T$ ]]; then
                        top=$cand
                    fi
                    ;;
            esac
        fi
        protected_path "$top" && continue
        grep -qF -- "${top#/private}" <<< "$cmds" && continue
        awk -v p="$top" '$0 == p || index($0, p "/") == 1 {f=1; exit} END {exit !f}' <<< "$open_all" && continue
        # ctime: a checkout or copy can carry old mtimes
        [ -z "$(find "$top" -cmin -"${WT_IDLE_MIN:-360}" -print -quit 2>/dev/null)" ] || continue
        rest=$(git -C "$w" status --porcelain 2>&1) || continue
        [ -z "$rest" ] || { log "worktree $w is idle but has uncommitted changes, kept"; continue; }
        head=$(git -C "$w" rev-parse HEAD 2>/dev/null) || continue
        [ -n "$(git -C "$REPO" for-each-ref --contains "$head" --count=1 refs/heads refs/remotes 2>/dev/null)" ] ||
            { log "worktree $w has commits on no branch, kept"; continue; }
        if [ "$DRY" = 1 ]; then echo "would remove worktree $w"; continue; fi
        git -C "$REPO" worktree remove "$w" 2>/dev/null || continue
        log "worktree remove $w"
        [ "$top" != "$w" ] || continue
        # own evidence (real build dir, not a shared symlink) or anything unexpected stays
        if [ ! -L "$top/build" ] && [ -d "$top/build/evidence" ]; then
            continue
        fi
        [ -z "$(ls -A "$top" 2>/dev/null | grep -vxE 'build|coord')" ] || continue
        [ ! -L "$top/build" ] || rm -f -- "$top/build"
        rmv "$top"
    done
}

# git writes a full 5.8 GB source copy for every new worktree (tracks, wt, temporary folders). Share
# what is the same as in the main checkout, once each. Files are swapped atomically after a byte
# compare, so readers are safe; a checkout with a file open for writing waits for a later pass.
# Two checkouts a pass, about a minute each. The mark is in git's worktree folder and goes with it.
share_sources() {
    local writing d g n=0
    [ -f "$FLEET/share-source.py" ] || return 0
    # one at a time: two runs on one checkout would share a work folder
    ! pgrep -qf '[Pp]ython.* .*share-source\.py' || return 0
    writing=$(lsof -Fatn 2>/dev/null | awk '/^f/{a="";t=""} /^a/{a=$0} /^t/{t=$0} /^n/ && t=="tREG" && (a=="aw"||a=="au"){print substr($0,2)}')
    [ -n "$writing" ] || return 0
    while IFS= read -r d; do
        if ! short_of_target && [ "$n" -ge "${SHARE_MAX:-2}" ]; then return 0; fi
        [ "$d" != "$REPO" ] && [ -d "$d" ] || continue
        g=$(git -C "$d" rev-parse --absolute-git-dir 2>/dev/null) || continue
        [ ! -e "$g/source-shared" ] && [ ! -e "$g/index.lock" ] || continue
        grep -qF -- "$d/" <<< "$writing" && continue
        # still being checked out or edited right now
        [ -z "$(find "$d" -type f -mmin -5 -print -quit 2>/dev/null)" ] || continue
        n=$((n + 1))
        if [ "$DRY" = 1 ]; then echo "would share the source of $d"; continue; fi
        /usr/bin/python3 "$FLEET/share-source.py" "$REPO" "$d" >> "$FLEET/clean.log" 2>&1 && touch "$g/source-shared"
    done < <(git -C "$REPO" worktree list --porcelain 2>/dev/null | sed -n 's/^worktree //p')
}

# Build and evidence logs reach 350 MB each. APFS compresses them in place, about 14 to 1: same path,
# content and time, and every program still reads them as before.
compress_logs() {
    local open_all f t before
    [ -x /usr/bin/ditto ] || return 0
    open_all=$(lsof -Fn 2>/dev/null | sed -n 's/^n//p' | sort -u)
    [ -n "$open_all" ] || return 0
    find "$ROOT" "$ROOT"/build/evidence "$ROOT"/build/out "$ROOT"/tracks/*/build/evidence "$ROOT"/tracks/*/build/out \
        "$OUT" "$FLEET" -maxdepth 3 -type f -name '*.log' -size +5M -mmin +120 ! -flags +compressed \
        ! -path "$ROOT/tracks/*/EdenOS/*" 2>/dev/null | sort -u |
    while IFS= read -r f; do
        grep -qxF -- "$f" <<< "$open_all" && continue
        if [ "$DRY" = 1 ]; then echo "would compress $f"; continue; fi
        t="$f.compress-tmp"
        before=$(stat -f '%i %z %Fm %Fc' "$f")
        if ditto --hfsCompression "$f" "$t" 2>/dev/null && cmp -s "$f" "$t" &&
            [ "$(stat -f '%i %z %Fm %Fc' "$f")" = "$before" ]; then
            mv -f -- "$t" "$f" && log "compressed $f"
        else
            rm -f -- "$t"
        fi
    done
}

# List tracks whose checkout is merged into origin/main, clean, and idle.
# Report only: tracks are never deleted automatically.
list_merged_tracks() {
    local base_ref open_all cmds t wt head rest
    [ -d "$ROOT/tracks" ] && [ -d "$REPO/.git" ] || return 0
    if git -C "$REPO" rev-parse --verify -q refs/remotes/origin/main >/dev/null 2>&1; then
        base_ref=refs/remotes/origin/main
    else
        base_ref=HEAD
    fi
    open_all=$(lsof -Fn 2>/dev/null | sed -n 's/^n//p' | sort -u)
    [ -n "$open_all" ] || return 0
    cmds=$(ps -axww -o command= 2>/dev/null)
    for t in "$ROOT"/tracks/*; do
        [ -d "$t" ] || continue
        wt="$t/EdenOS"
        [ -e "$wt/.git" ] || continue
        head=$(git -C "$wt" rev-parse HEAD 2>/dev/null) || continue
        git -C "$REPO" merge-base --is-ancestor "$head" "$base_ref" 2>/dev/null || continue
        rest=$(git -C "$wt" status --porcelain 2>/dev/null) || continue
        [ -z "$rest" ] || continue
        [ -z "$(find "$t" -mmin -"${TRACK_IDLE_MIN:-60}" -print -quit 2>/dev/null)" ] || continue
        grep -qF -- "$t" <<< "$cmds" && continue
        awk -v p="$t" '$0 == p || index($0, p "/") == 1 {f=1; exit} END {exit !f}' <<< "$open_all" && continue
        if [ "$DRY" = 1 ]; then
            echo "merged idle track: $t"
        else
            log "merged idle track: $t"
        fi
    done
}

# One notification every 6 hours while free space stays under ALERT_GB after a full pass.
alert_low() {
    local free
    free=$(($(free_kb) / 1048576))
    [ "$DRY" != 1 ] && [ "$free" -lt "${ALERT_GB:-60}" ] || return 0
    [ -z "$(find "$FLEET/.low_space_alert" -mmin -360 2>/dev/null)" ] || return 0
    touch "$FLEET/.low_space_alert"
    log "ALERT: $free GiB free after a full pass"
    notify_user "EdenOS disk space" "$free GiB free, and clean.sh has nothing more it may delete. See fleet/clean.log."
}

# When free space drops more than DROP_ALERT_GB (default 10 GiB) within DROP_WINDOW_MIN
# (default 15 min), log the five folders that grew most during that window.
track_free_drop() {
    [ "$DRY" != 1 ] || return 0
    local now_s cur_kb win_min win_s thresh_gb thresh_kb hist stamp peak_kb drop_kb
    local tmp_root user_tmp raw_ut roots line
    now_s=$(date +%s)
    cur_kb=$(free_kb)
    win_min=${DROP_WINDOW_MIN:-15}
    win_s=$((win_min * 60))
    thresh_gb=${DROP_ALERT_GB:-10}
    thresh_kb=$((thresh_gb * 1048576))
    hist="$FLEET/.free_history"
    stamp="$FLEET/.drop_alert_stamp"

    peak_kb=$cur_kb
    if [ -f "$hist" ]; then
        local cutoff=$((now_s - win_s)) keep_cutoff=$((now_s - win_s - 300))
        local tmp_hist="$hist.tmp.$$"
        awk -v cut="$keep_cutoff" '$1 >= cut { print $1, $2 }' "$hist" > "$tmp_hist" 2>/dev/null || true
        mv -f "$tmp_hist" "$hist" 2>/dev/null || true
        peak_kb=$(awk -v cut="$cutoff" -v cur="$cur_kb" 'BEGIN { m = cur } $1 >= cut && $2 > m { m = $2 } END { print m }' "$hist" 2>/dev/null || echo "$cur_kb")
    fi
    printf '%s %s\n' "$now_s" "$cur_kb" >> "$hist"

    drop_kb=$((peak_kb - cur_kb))
    [ "$drop_kb" -gt "$thresh_kb" ] || return 0
    [ -z "$(find "$stamp" -mmin -"$win_min" 2>/dev/null)" ] || return 0
    touch "$stamp"

    log "DROP: free space fell $((drop_kb / 1048576)) GiB in ${win_min}m (from $((peak_kb / 1048576)) GiB to $((cur_kb / 1048576)) GiB); top growing folders:"
    if [ -n "${DROP_WATCH_ROOTS:-}" ]; then
        roots="$DROP_WATCH_ROOTS"
    else
        tmp_root=${TMP_SWEEP_ROOT:-/private/tmp}
        raw_ut=${USER_TMP_SWEEP_ROOT:-$(getconf DARWIN_USER_TEMP_DIR 2>/dev/null || true)}
        raw_ut=${raw_ut%/}
        user_tmp=$(cd "$raw_ut" 2>/dev/null && pwd -P) || user_tmp="$raw_ut"
        roots="$tmp_root:$user_tmp:$ROOT/build:$ROOT/tracks"
    fi
    while IFS= read -r line; do
        [ -n "$line" ] && log "$line"
    done < <(python3 -c '
import os, sys, time
roots = [r for r in sys.argv[1].split(":") if r and os.path.isdir(r)]
cutoff = float(sys.argv[2])
deadline = time.monotonic() + float(sys.argv[3])
skip = {".git", "node_modules", "EdenOS", "ccache", "third_party", "Developer", "app-corpus", "llvm-arm64", "llvm-x86_64"}
totals = {}
timed_out = False
for root in roots:
    if time.monotonic() > deadline:
        timed_out = True
        break
    root = os.path.realpath(root)
    for dp, dns, fns in os.walk(root):
        if time.monotonic() > deadline:
            timed_out = True
            break
        dns[:] = [d for d in dns if d not in skip and not d.startswith("com.apple.")]
        rel = os.path.relpath(dp, root)
        bucket = root if rel == "." else os.path.join(root, *rel.split(os.sep)[:2])
        for fn in fns:
            p = os.path.join(dp, fn)
            try:
                st = os.lstat(p)
            except OSError:
                continue
            if st.st_mtime >= cutoff:
                sz = st.st_blocks * 512 if st.st_blocks > 0 else st.st_size
                if sz > 0:
                    totals[bucket] = totals.get(bucket, 0) + sz
for idx, (folder, b) in enumerate(sorted(totals.items(), key=lambda kv: kv[1], reverse=True)[:5], 1):
    print(f"DROP top #{idx}: +{b / 1048576.0:.1f} MiB {folder}")
if timed_out:
    print("DROP scan reached time budget; top folders above are partial")
' "$roots" "$((now_s - win_s))" "${DROP_SCAN_TIMEOUT_S:-20}")
}

# Everything else of ours left in /private/tmp (and idle opencode/ scratch in user temp):
# anything idle for a day, large files idle for 2 hours, and agent session scratch folders idle for a day.
tmp_sweep() {
    local open_all cmds tmp_root raw_ut user_tmp d
    open_all=$(lsof -Fn 2>/dev/null | sed -n 's/^n//p' | sort -u)
    [ -n "$open_all" ] || return 0
    cmds=$(ps -axww -o command= 2>/dev/null)
    tmp_root=${TMP_SWEEP_ROOT:-/private/tmp}
    user_tmp=""
    if [ -n "${USER_TMP_SWEEP_ROOT:-}" ]; then
        raw_ut=${USER_TMP_SWEEP_ROOT%/}
        [ -d "$raw_ut" ] && user_tmp=$(cd "$raw_ut" 2>/dev/null && pwd -P || echo "$raw_ut")
    elif [ -z "${TMP_SWEEP_ROOT:-}" ]; then
        raw_ut=$(getconf DARWIN_USER_TEMP_DIR 2>/dev/null || true)
        raw_ut=${raw_ut%/}
        [ -n "$raw_ut" ] && [ -d "$raw_ut" ] && user_tmp=$(cd "$raw_ut" 2>/dev/null && pwd -P || echo "$raw_ut")
    fi
    {
        if [ -d "$tmp_root" ]; then
            find "$tmp_root" -mindepth 1 -maxdepth 1 -user "$(id -u)" \( -type f -o -type d \) ! -name 'claude-*' ! -name 'com.apple.*' -mmin +1440 2>/dev/null
            find "$tmp_root"/claude-*/*/* -mindepth 0 -maxdepth 0 -type d -user "$(id -u)" 2>/dev/null
            find "$tmp_root" -mindepth 1 -maxdepth 1 -user "$(id -u)" -type f -size +20M -mmin +120 2>/dev/null
        fi
        if [ -n "$user_tmp" ] && [ -d "$user_tmp/opencode" ]; then
            find "$user_tmp/opencode" -mindepth 1 -maxdepth 1 -user "$(id -u)" \( -type f -o -type d \) -mmin +1440 2>/dev/null
        fi
    } | sort -u |
    while IFS= read -r d; do
        if [ -d "$d" ]; then
            [ -z "$(find "$d" \( -mmin -1440 -o -type s \) -print -quit 2>/dev/null)" ] || continue
            has_persistent_vm "$d" && continue
        fi
        grep -qF -- "${d#/private}" <<< "$cmds" && continue
        awk -v p="$d" '$0 == p || index($0, p "/") == 1 {f=1; exit} END {exit !f}' <<< "$open_all" && continue
        holds_worktree "$d" && continue
        protected_path "$d" || rmv "$d"
    done
}

# Sweep stale EdenOS gate directories in /private/tmp (gates often write 5-12 GB images there)
full_tmp_sweep() {
    local tmp_root age open_tmp d
    tmp_root=${TMP_SWEEP_ROOT:-/private/tmp}
    [ -d "$tmp_root" ] || return 0
    age=${TMP_AGE_MIN:-5}
    open_tmp=$(lsof -Fn 2>/dev/null | sed -n 's/^n//p' | grep "^$tmp_root/" | sort -u || true)
    for d in "$tmp_root"/hb-* "$tmp_root"/HB-* "$tmp_root"/p[0-9]-* "$tmp_root"/P[0-9]-* "$tmp_root"/eden-* "$tmp_root"/app-* "$tmp_root"/APP-* "$tmp_root"/*-gate "$tmp_root"/*-gate-* "$tmp_root"/qa-* "$tmp_root"/slot*; do
        [ -e "$d" ] || continue
        [ -z "$(find "$d" -mmin -"$age" -print -quit 2>/dev/null)" ] || continue
        if [ -n "$open_tmp" ] && printf '%s\n' "$open_tmp" | grep -q "^$d/"; then
            continue
        fi
        has_persistent_vm "$d" && continue
        holds_worktree "$d" && continue
        protected_path "$d" && continue
        rmv "$d"
    done
}
# Fast image cleanup runs under QUICK_LOCK so it never waits for source sharing or slow steps.
if acquire_lock "$QUICK_LOCK"; then
    HELD_QUICK_LOCK=1
    quick_sweep
    track_sweep
    alert_urgent
    [ "$DRY" = 1 ] || [ "$QUICK" != 1 ] || log "quick pass done (free=$(( $(free_kb) / 1048576 )) GiB)"
    release_lock "$QUICK_LOCK"
    HELD_QUICK_LOCK=0
    track_free_drop
fi
[ "$QUICK" = 0 ] || exit 0

# Slow work (reclaim, source sharing, log compression, worktree sweeps) uses its own lock.
acquire_lock "$FULL_LOCK" || exit 0
HELD_FULL_LOCK=1
[ "$DRY" = 1 ] || log "full pass start (free=$(( $(free_kb) / 1048576 )) GiB)"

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
for s in "$ROOT"/coord/bootslot.*; do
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
[ -n "${avail_kb:-}" ] && [ "$avail_kb" -lt $((TARGET_GB * 1048576)) ] && IMG_AGE=10
openimg=$(lsof -Fn 2>/dev/null | sed -n 's/^n//p' | grep -E '\.(img|qcow2)$' | sort -u || true)
for _out in "$OUT" "$ROOT/out" "$BUILD/out" "$BUILD/evidence"; do
    [ -d "$_out" ] || continue
    find "$_out" -type f \( -name '*.img' -o -name '*.qcow2' \) -mmin +"$IMG_AGE" 2>/dev/null |
    while read -r f; do
        is_staging_root "$f" && continue
        has_persistent_vm "$f" && continue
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
         "$ROOT/out"/arm64-bulktest* "$ROOT/out"/amd64-bulktest* "$ROOT/out"/x86_64-bulktest*; do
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

for _out in "$OUT" "$ROOT/out"; do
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

full_tmp_sweep
worktree_sweep
share_sources
compress_logs
tmp_sweep
reclaim_to_target
list_merged_tracks
alert_low
FULL_DONE=1
[ "$DRY" = 1 ] || log "full pass done (free=$(( $(free_kb) / 1048576 )) GiB)"
exit 0
