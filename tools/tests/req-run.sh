#!/bin/sh
# EdenOS test-request runner (warm persistent VM or cold baseline-clone boot).
set -u

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
FLEET=${REQ_FLEET:-$ROOT/../fleet}
BUILD=${REQ_BUILD:-$ROOT/../build}
OUTBASE=${REQ_OUT:-$ROOT/out/arm64-bulktest}
TESTER=${REQ_TESTER:-BULKTEST}
BASE=${REQ_BASELINE:-$BUILD/sysroot-arm64-good}
SYS=${REQ_SYSROOT:-$BUILD/sysroot-arm64}
WT_BASE=${WT_BASE:-$ROOT/../wt}
COORD=${REQ_COORD:-$ROOT/../coord}
REQ_WARM=${REQ_WARM:-1}
WARM_STATE=${REQ_WARM_STATE:-$ROOT/out/warmvm-req}
WARM_IDLE_S=${REQ_WARM_IDLE_S:-1800}

LANE=
ROUND=1
DRY=0
KEEP=0
NEXT=0
FORCE=0
_claim=
_mt=

usage() {
    echo "usage: req-run.sh <LANE> [--round N] [--dry] [--keep] [--force]" >&2
    echo "       req-run.sh --next [--dry]" >&2
    exit 5
}

while [ $# -gt 0 ]; do
    case "$1" in
        --next) NEXT=1 ;;
        --dry) DRY=1 ;;
        --keep) KEEP=1 ;;
        --force) FORCE=1 ;;
        --round) shift; [ $# -gt 0 ] || usage; ROUND=$1 ;;
        --round=*) ROUND=${1#--round=} ;;
        -*) usage ;;
        *) [ -z "$LANE" ] || usage; LANE=$1 ;;
    esac
    shift
done
[ "$NEXT" = 1 ] || [ -n "$LANE" ] || usage
case "$ROUND" in ''|*[!0-9]*) usage ;; esac

note() { echo "REQ-RUN: $*" >&2; }
die() {
    _rc=$1; shift
    echo "REQ-RUN: $*" >&2
    if [ "${DRY:-0}" != 1 ] && [ -n "${_claim:-}" ] && [ -d "$_claim" ] && [ ! -f "$_claim/done" ]; then
        _dnow=$(date '+%Y-%m-%d %H:%M:%S %Z')
        mkdir -p "$FLEET/test-results"
        {
            printf '\n## REQ-RUN %s r%s FAIL %s\n' "$LANE" "$ROUND" "$_dnow"
            printf -- '- req: ../fleet/test-requests/%s.md mtime=%s tester=%s\n' "$LANE" "$_mt" "$TESTER"
            printf -- '- error: %s\n' "$*"
        } >> "$FLEET/test-results/$LANE.md"
        printf 'DIE %s %s\n' "$_rc" "$_dnow" > "$_claim/done" 2>/dev/null || true
    fi
    exit "$_rc"
}

file_mtime() {
    stat -f %m "$1" 2>/dev/null || stat -c %Y "$1" 2>/dev/null || echo 0
}

file_perm() {
    stat -f %Lp "$1" 2>/dev/null || stat -c %a "$1" 2>/dev/null || echo 755
}

file_size() {
    stat -f %z "$1" 2>/dev/null || stat -c %s "$1" 2>/dev/null || echo 0
}

sha256_file() {
    if command -v shasum >/dev/null 2>&1; then
        shasum -a 256 "$1" 2>/dev/null | cut -d' ' -f1
    else
        sha256sum "$1" 2>/dev/null | cut -d' ' -f1
    fi
}

sha256_stdin16() {
    if command -v shasum >/dev/null 2>&1; then
        shasum -a 256 | cut -c1-16
    else
        sha256sum | cut -c1-16
    fi
}

extract_block() {
    awk '/^[ \t]*```req[ \t]*$/{f=1;next} f&&/^[ \t]*```[ \t]*$/{exit} f' "$1"
}

trim() { printf '%s' "$1" | sed 's/^[[:space:]]*//;s/[[:space:]]*$//'; }

parse_req() {
    _req=$1; _dir=$2
    rm -rf "$_dir"; mkdir -p "$_dir"
    extract_block "$_req" > "$_dir/block"
    [ -s "$_dir/block" ] || return 1
    _cur=
    while IFS= read -r _line || [ -n "$_line" ]; do
        case "$_line" in
            ''|'#'*) continue ;;
            ' '*|"	"*)
                _v=$(trim "$_line")
                [ -n "$_cur" ] && [ -n "$_v" ] && printf '%s\n' "$_v" >> "$_dir/$_cur"
                ;;
            *:*)
                _k=$(trim "${_line%%:*}")
                _v=$(trim "${_line#*:}")
                _cur=$_k
                [ -n "$_k" ] || return 1
                [ -n "$_v" ] && printf '%s\n' "$_v" > "$_dir/$_k"
                ;;
            *) return 1 ;;
        esac
    done < "$_dir/block"
    return 0
}

val() {
    if [ -f "$1/$2" ]; then sed -n 1p "$1/$2"; else printf '%s' "${3:-}"; fi
}

claim_is_done() {
    _cd=$1; _cl=$2; _cmt=$3
    [ -f "$_cd/done" ] && return 0
    if [ -f "$FLEET/test-results/$_cl.md" ] && grep -qE "mtime=$_cmt([[:space:]]|\$)" "$FLEET/test-results/$_cl.md" 2>/dev/null; then
        printf 'DONE historical\n' > "$_cd/done" 2>/dev/null || true
        return 0
    fi
    return 1
}

reap_stale_claim() {
    _rc_dir=$1; _rc_lane=$2; _rc_mt=$3
    [ -d "$_rc_dir" ] || return 0
    claim_is_done "$_rc_dir" "$_rc_lane" "$_rc_mt" && return 1
    _opid=$(awk '{print $2; exit}' "$_rc_dir/owner" 2>/dev/null || true)
    if [ -n "$_opid" ]; then
        kill -0 "$_opid" 2>/dev/null && return 1
        _otester=$(awk '{print $1; exit}' "$_rc_dir/owner" 2>/dev/null || echo unknown)
        note "reaping stale claim $(basename "$_rc_dir") (dead $_otester pid $_opid)"
        rm -rf "$_rc_dir"
        return 0
    fi
    _cage=$(( $(date +%s) - $(file_mtime "$_rc_dir") ))
    if [ "$_cage" -gt 15 ]; then
        note "reaping orphan claim $(basename "$_rc_dir") (missing owner, age ${_cage}s)"
        rm -rf "$_rc_dir"
        return 0
    fi
    return 1
}

claim_dir() {
    _lane=$1; _mt=$2; _root=$3; _force=$4
    mkdir -p "$_root"
    _c="$_root/$_lane-$_mt"
    reap_stale_claim "$_c" "$_lane" "$_mt" || true
    if [ -d "$_c" ]; then
        [ "$_force" = 1 ] || return 1
        rm -rf "$_c"
    fi
    mkdir "$_c" 2>/dev/null || return 1
    printf '%s %s %s %s\n' "$TESTER" "$$" "$(date)" "$_lane" > "$_c/owner"
    printf '%s\n' "$_c"
}

pick_next() {
    for _f in "$FLEET"/test-requests/*.md; do
        [ -f "$_f" ] || continue
        _l=$(basename "$_f" .md)
        _blk=$(extract_block "$_f")
        [ -n "$_blk" ] || continue
        printf '%s\n' "$_blk" | grep -Eq '^ready:[[:space:]]*no[[:space:]]*$' && continue
        _mt=$(file_mtime "$_f")
        if [ -d "$FLEET/claims/$_l-$_mt" ]; then
            reap_stale_claim "$FLEET/claims/$_l-$_mt" "$_l" "$_mt" || continue
        fi
        _pri=2
        case "$_l" in
            HB-*|HB_*) _pri=0 ;;
            K[0-9]*|H[0-9]*) _pri=1 ;;
        esac
        printf '%s %s %s\n' "$_pri" "$_mt" "$_f"
    done | sort -k1,1n -k2,2n | head -1 | sed 's/^[0-9]* //'
}

if [ "$NEXT" = 1 ]; then
    _pick=$(pick_next)
    [ -n "$_pick" ] || die 3 "--next: no READY unclaimed request"
    _mt=${_pick%% *}
    _req=${_pick#* }
    LANE=$(basename "$_req" .md)
    ROUND=1
else
    _req="$FLEET/test-requests/$LANE.md"
    [ -f "$_req" ] || die 4 "no request file: $_req"
    _mt=$(file_mtime "$_req")
fi

LROOT=$ROOT
[ -d "$WT_BASE/$LANE" ] && LROOT="$WT_BASE/$LANE"
if [ -z "${REQ_SYSROOT:-}" ] && [ -d "$BUILD/sysroot-$LANE" ]; then SYS="$BUILD/sysroot-$LANE"; fi

WORK="$ROOT/out/$LANE/req-run-${TESTER}-$$"
rm -rf "$WORK"; mkdir -p "$WORK"
parse_req "$_req" "$WORK/parsed" || die 4 "$LANE request has no usable req block (free-form; testers handle those by hand)"

if [ "$(val "$WORK/parsed" shots no)" = yes ]; then
    die 5 "$LANE: shots: yes is not supported by req-run v1; handle this request by hand"
fi
MODE=$(val "$WORK/parsed" mode serial)
case "$MODE" in serial|net) ;; *) die 5 "$LANE: unsupported mode '$MODE' (serial|net)" ;; esac
if [ -f "$WORK/parsed/probes" ]; then
    _n=0
    while IFS= read -r _p; do
        _n=$((_n + 1))
        case "$_p" in *" => "*) ;; *) die 5 "$LANE: probe $_n has no ' => ' separator: $_p" ;; esac
    done < "$WORK/parsed/probes"
fi

if [ "$DRY" = 1 ]; then
    CLAIMS="$WORK/claims"
    mkdir -p "$CLAIMS"
    rm -rf "$CLAIMS/$LANE-$_mt"
    mkdir "$CLAIMS/$LANE-$_mt"
    OUT="$OUTBASE/req-$LANE-dry"
else
    _claim=$(claim_dir "$LANE" "$_mt" "$FLEET/claims" "$FORCE") || \
        die 3 "$LANE request (mtime $_mt) already claimed: $FLEET/claims/$LANE-$_mt"
    OUT="$OUTBASE/req-$LANE"
fi
CLONE="$OUT/root"
mkdir -p "$OUT"
note "lane=$LANE round=$ROUND tester=$TESTER req=$_req mtime=$_mt out=$OUT claim=${_claim:-$CLAIMS/$LANE-$_mt}"

T0=$(date +%s)
[ -d "$BASE" ] || die 1 "baseline sysroot missing: $BASE"
: > "$WORK/art.list"
T1=$(date +%s)

NART=0
if [ -f "$WORK/parsed/artifacts" ]; then
    while IFS= read -r _a; do
        NART=$((NART + 1))
        _path=$(printf '%s' "$_a" | awk '{print $1}')
        _sha=$(printf '%s' "$_a" | awk '{print $2}')
        _src=$(printf '%s' "$_a" | awk '{print $3}')
        [ -n "$_path" ] && [ -n "$_sha" ] || die 5 "$LANE: bad artifact line: $_a"
        _sha=$(printf '%s' "$_sha" | tr 'A-F' 'a-f')
        if [ -z "$_src" ]; then
            _src="$SYS/$_path"
        else
            case "$_src" in /*) ;; *) _src="$LROOT/$_src" ;; esac
        fi
        [ -e "$_src" ] || [ -L "$_src" ] || die 1 "$LANE: artifact source missing: $_src ($_path)"
        _got=$(sha256_file "$_src")
        case "$_got" in
            "$_sha"*) ;;
            *) die 1 "$LANE: artifact sha mismatch $_path want=$_sha got=$_got src=$_src" ;;
        esac
        printf '%s\t%s\n' "$_path" "$_src" >> "$WORK/art.list"
        note "artifact ok ${_got%"${_got#????????????????}"} $_path"
    done < "$WORK/parsed/artifacts"
fi
if [ -f "$WORK/parsed/probes" ]; then
    _gs="$WORK/gate-cmds.sh"
    {
        echo '#!/bin/sh'
        echo 'exec 2>&1'
        _n=0
        while IFS= read -r _p; do
            _n=$((_n + 1))
            _cmd=${_p%%" => "*}
            echo "echo REQ-BEGIN-$_n"
            echo "$_cmd"
            echo "echo REQ-END-$_n rc=\$?"
        done < "$WORK/parsed/probes"
        echo 'echo GATE-OK'
    } > "$_gs"
    chmod 755 "$_gs"
fi

cold_prep() {
    rm -rf "$CLONE"
    cp -cR "$BASE" "$CLONE" 2>/dev/null || cp --reflink=auto -a "$BASE" "$CLONE" 2>/dev/null || cp -R "$BASE" "$CLONE" || die 1 "clone failed: $BASE -> $CLONE"
    while IFS="$(printf '\t')" read -r _path _src; do
        [ -n "$_path" ] || continue
        _dst="$CLONE/$_path"
        mkdir -p "$(dirname "$_dst")"
        rm -f "$_dst"
        if [ -L "$_src" ]; then
            ln -s "$(readlink "$_src")" "$_dst"
        else
            cp -c "$_src" "$_dst" 2>/dev/null || cp --reflink=auto -p "$_src" "$_dst" 2>/dev/null || cp -p "$_src" "$_dst" || die 1 "$LANE: overlay copy failed: $_path"
        fi
    done < "$WORK/art.list"
    if [ -f "$WORK/parsed/remove" ]; then
        while IFS= read -r _r; do
            [ -n "$_r" ] || continue
            rm -rf "$CLONE/$_r"
            note "removed $_r"
        done < "$WORK/parsed/remove"
    fi
    if [ -f "$WORK/gate-cmds.sh" ]; then
        mkdir -p "$CLONE/usr/local/share"
        cp "$WORK/gate-cmds.sh" "$CLONE/usr/local/share/gate-cmds.sh"
    fi
}

WLOCK="$COORD/warmlock"
WRUN() { WARMVM_STATE="$WARM_STATE" WARMVM_SYSROOT="$BASE" python3 -I "$ROOT/tools/warmvm/run" "$@"; }
warm_lock() {
    _dl=$(( $(date +%s) + ${1:-1800} ))
    mkdir -p "$COORD"
    until mkdir "$WLOCK" 2>/dev/null; do
        _o=$(awk '{print $2; exit}' "$WLOCK/owner" 2>/dev/null)
        if [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null; then rm -rf "$WLOCK"; continue; fi
        [ "$(date +%s)" -lt "$_dl" ] || return 1
        sleep 3
    done
    printf '%s %s %s\n' "$TESTER" "$$" "$LANE" > "$WLOCK/owner"
}
warm_unlock() { rm -rf "$WLOCK"; }
warm_idle_stop() {
    [ -f "$WARM_STATE/state.json" ] || return 0
    _lu=$(file_mtime "$WARM_STATE/last-use")
    [ $(( $(date +%s) - _lu )) -ge "$WARM_IDLE_S" ] || return 0
    WRUN status 2>/dev/null | grep -q 'alive=True' || return 0
    warm_lock 5 || return 0
    note "warm: VM idle >${WARM_IDLE_S}s, stopping"
    WRUN stop >/dev/null 2>&1
    warm_unlock
}
warm_ineligible() {
    [ "$REQ_WARM" = 1 ] || { echo "REQ_WARM=0"; return; }
    [ "$(val "$WORK/parsed" warm auto)" != no ] || { echo "request says warm: no"; return; }
    [ "$MODE" = serial ] || { echo "mode $MODE"; return; }
    [ -f "$WORK/gate-cmds.sh" ] || { echo "no probes"; return; }
    [ -z "$BA" ] || { echo "boot_args set"; return; }
    [ -z "$EQ" ] || { echo "extra_qemu set"; return; }
    [ -z "$QMP" ] || { echo "qmp set"; return; }
    [ -z "$HF" ] || { echo "hfs_free_mb set"; return; }
    [ "$SMP" -le 1 ] || { echo "smp $SMP"; return; }
    [ ! -f "$WORK/parsed/remove" ] || { echo "remove: set"; return; }
    while IFS="$(printf '\t')" read -r _path _src; do
        [ -n "$_path" ] || continue
        case "/${_path#/}" in
            /System/Library/Kernels/*|/System/Library/Extensions/*|*.kext|*.kext/*|\
            /sbin/launchd|/sbin/init|/sbin/mount*|/usr/libexec/warmvm-agent|\
            /System/Library/LaunchDaemons/*|/System/Library/LaunchAgents/*|/System/Library/CoreServices/*|\
            /usr/lib/dyld|/usr/standalone/*|/boot/*|/EFI/*|/etc/*|/private/etc/*)
                echo "boot-time artifact $_path"; return ;;
        esac
    done < "$WORK/art.list"
}
q1() { printf "'%s'" "$(printf '%s' "$1" | sed "s/'/'\\\\''/g")"; }
run_warm() {
    _wl="$OUT/warm.log"; : > "$_wl"
    warm_lock 1800 || { WARM_WHY="warm lock busy"; return 1; }
    _want=$( {
        for _bf in "$BASE/System/Library/Kernels/kernel" "$BASE/System/Library/Kernels/kernelcache" "$BASE/usr/libexec/warmvm-agent"; do
            [ -f "$_bf" ] && sha256_file "$_bf"
        done
        cat "$ROOT/tools/warmvm/agent/com.ravyn.warmvm.agent.plist" "$ROOT/tools/warmvm/boot.sh"
    } | sha256_stdin16 )
    _have=$(cat "$WARM_STATE/image/.reqstamp" 2>/dev/null || echo none)
    if [ "$_want" != "$_have" ]; then
        note "warm: building image from baseline (stamp $_want, had $_have)"
        WRUN stop >> "$_wl" 2>&1
        rm -rf "$WARM_STATE/image"
        WARMVM_STATE="$WARM_STATE" WARMVM_SYSROOT="$BASE" sh "$ROOT/tools/warmvm/boot.sh" >> "$_wl" 2>&1 || \
            { warm_unlock; WARM_WHY="warm image build failed"; return 1; }
        printf '%s' "$_want" > "$WARM_STATE/image/.reqstamp"
    fi
    WRUN boot >> "$_wl" 2>&1 || { WRUN stop >> "$_wl" 2>&1; warm_unlock; WARM_WHY="warm boot failed"; return 1; }
    WRUN status 2>/dev/null | grep -q 'transport=virtio' || \
        { WRUN stop >> "$_wl" 2>&1; warm_unlock; WARM_WHY="warm transport not virtio"; return 1; }
    touch "$WARM_STATE/last-use"
    _g="/private/tmp/.warmvm/req-$LANE"
    _h="$WORK/warm"; rm -rf "$_h"; mkdir -p "$_h"
    printf '#!/bin/sh\nset -e\n' > "$_h/stage.sh"
    printf '#!/bin/sh\nset -e\n' > "$_h/swap.sh"
    printf '#!/bin/sh\nrc=0\n' > "$_h/restore.sh"
    _i=0
    while IFS="$(printf '\t')" read -r _path _src; do
        [ -n "$_path" ] || continue
        _i=$((_i + 1)); _p="/${_path#/}"; _q=$(q1 "$_p"); _qn=$(q1 "$_p.wmnew"); _qb=$(q1 "$_p.wmbak")
        echo "mkdir -p $(q1 "$(dirname "$_p")")" >> "$_h/stage.sh"
        if [ -L "$_src" ]; then
            echo "rm -f $_qn; ln -s $(q1 "$(readlink "$_src")") $_qn" >> "$_h/stage.sh"
        else
            WRUN put "$_src" "$_g/a$_i" >> "$_wl" 2>&1 || { WRUN stop >> "$_wl" 2>&1; warm_unlock; WARM_WHY="warm put failed ($_path)"; return 1; }
            echo "cp $_g/a$_i $_qn; chmod $(file_perm "$_src") $_qn" >> "$_h/stage.sh"
        fi
        echo "if [ -L $_q ]; then ln -s \"\$(readlink $_q)\" $_qb; elif [ -e $_q ]; then cp -p $_q $_qb; fi" >> "$_h/stage.sh"
        echo "mv -f $_qn $_q" >> "$_h/swap.sh"
        echo "if [ -e $_qb ] || [ -L $_qb ]; then mv -f $_qb $_q || rc=1; else rm -f $_q || rc=1; fi" >> "$_h/restore.sh"
    done < "$WORK/art.list"
    echo 'exit $rc' >> "$_h/restore.sh"
    for _f in stage.sh swap.sh restore.sh; do
        WRUN put "$_h/$_f" "$_g/$_f" >> "$_wl" 2>&1 || { WRUN stop >> "$_wl" 2>&1; warm_unlock; WARM_WHY="warm put failed ($_f)"; return 1; }
    done
    WRUN put "$WORK/gate-cmds.sh" "$_g/gate-cmds.sh" >> "$_wl" 2>&1 || { WRUN stop >> "$_wl" 2>&1; warm_unlock; WARM_WHY="warm put failed (gate-cmds)"; return 1; }
    _c0=$(file_size "$WARM_STATE/serial.log")
    if ! WRUN --timeout=300 guest:/bin/sh "$_g/stage.sh" >> "$_wl" 2>&1; then
        WRUN stop >> "$_wl" 2>&1; warm_unlock; WARM_WHY="warm staging failed (see warm.log)"; return 1
    fi
    if ! WRUN --timeout=120 guest:/bin/sh "$_g/swap.sh" >> "$_wl" 2>&1; then
        WRUN stop >> "$_wl" 2>&1; warm_unlock; WARM_WHY="warm swap failed (artifact breaks basic tools?)"; return 1
    fi
    note "warm: probes running (timeout ${TS}s)"
    WRUN --timeout="$TS" guest:/bin/sh "$_g/gate-cmds.sh" > "$OUT/serial.log" 2>> "$_wl"
    _prc=$?
    GATE_RC=0
    if ! WRUN status 2>/dev/null | grep -q 'alive=True'; then
        GATE_RC=1; note "warm: guest died during probes"
    elif ! WRUN --timeout=120 guest:/bin/sh "$_g/restore.sh" >> "$_wl" 2>&1; then
        note "warm: restore failed, stopping VM (snapshot disk discards the change)"
        WRUN stop >> "$_wl" 2>&1
    else
        WRUN --timeout=60 guest:/bin/rm -rf "$_g" >> "$_wl" 2>&1 || :
    fi
    {
        echo "=== warm console (probe rc=$_prc) ==="
        tail -c +$((_c0 + 1)) "$WARM_STATE/serial.log" 2>/dev/null
    } >> "$OUT/serial.log"
    [ "$GATE_RC" = 0 ] || WRUN stop >> "$_wl" 2>&1
    touch "$WARM_STATE/last-use"
    warm_unlock
    return 0
}
T2=$(date +%s)

BA=$(val "$WORK/parsed" boot_args "")
SMP=$(val "$WORK/parsed" smp 1)
TS=$(val "$WORK/parsed" timeout_s 900)
HF=$(val "$WORK/parsed" hfs_free_mb "")
EQ=$(val "$WORK/parsed" extra_qemu "")
EQ=$(printf '%s' "$EQ" | sed "s|@OUT@|$OUT|g")
QMP=$(val "$WORK/parsed" qmp "")
case "$QMP" in
    ''|/*) ;;
    *) QMP="$ROOT/$QMP" ;;
esac
case "$SMP" in ''|*[!0-9]*) SMP=1 ;; esac
case "$TS" in ''|*[!0-9]*) TS=900 ;; esac

export EDEN_HFS="${EDEN_HFS:-native}"
export EDEN_PE="${EDEN_PE:-python}" EDEN_FAT="${EDEN_FAT:-python}" EDEN_ELF="${EDEN_ELF:-python}" EDEN_DISK="${EDEN_DISK:-python}"
export EDEN_VERIFY="${EDEN_VERIFY:-python}" EDEN_KCGEN="${EDEN_KCGEN:-python}" EDEN_STAMP="${EDEN_STAMP:-python}"

if [ "$DRY" = 1 ]; then
    note "dry: mkimage only (no boot)"
    cold_prep
    ( cd "$ROOT" && sh tools/mkimage.sh --arch arm64 --format real --root "$CLONE" \
        --boot-args "${BA:-serial=3}" -o "$OUT/gate.img" --verify ) > "$OUT/mkimage.log" 2>&1
    _mk=$?
    T3=$(date +%s)
    [ "$_mk" = 0 ] || { tail -5 "$OUT/mkimage.log" >&2; die 1 "$LANE: dry mkimage failed (see $OUT/mkimage.log)"; }
    [ "$KEEP" = 1 ] || rm -rf "$CLONE"
    _w=$((T3 - T0))
    echo "REQ-RUN $LANE DRY-PASS wall=${_w}s clone=$((T1-T0))s overlay=$((T2-T1))s mkimage=$((T3-T2))s artifacts=$NART logs=$OUT"
    exit 0
fi

PATHMODE=cold
WARM_WHY=$(warm_ineligible)
rm -f "$OUT/qmp.exit"
if [ -z "$WARM_WHY" ]; then
    note "warm: userspace-only request, running in the warm baseline guest"
    if run_warm; then PATHMODE=warm; else note "warm: $WARM_WHY; falling back to a cold boot"; fi
else
    warm_idle_stop
fi
if [ "$PATHMODE" = cold ]; then
    cold_prep
    note "boot: GATE_MODE=$MODE smp=$SMP timeout=${TS}s boot_args=${BA:-<none>} extra_qemu=${EQ:-<none>} qmp=${QMP:-<none>}"
    ( cd "$ROOT" && GATE_OUT="$OUT" GATE_MODE="$MODE" GATE_SYSROOT="$CLONE" GATE_BOOT_ARGS="$BA" \
        GATE_SMP="$SMP" GATE_TIMEOUT_S="$TS" GATE_DRIVER_TIMEOUT_S="$TS" GATE_CMD_TIMEOUT_S="$TS" \
        GATE_HFS_FREE_MB="$HF" \
        GATE_EXTRA_QEMU="$EQ" GATE_QMP_SCRIPT="$QMP" \
        sh tools/tests/A64-gate-boot.sh ) > "$OUT/gate-boot.log" 2>&1
    GATE_RC=$?
fi
T3=$(date +%s)
if [ "$PATHMODE" = warm ]; then note "gate rc=$GATE_RC path=warm (log $OUT/warm.log)"; else note "gate rc=$GATE_RC (log $OUT/gate-boot.log)"; fi

VERDICT=PASS
WHY=
if [ "$GATE_RC" = 0 ]; then
    :
elif [ "$GATE_RC" = 2 ]; then
    VERDICT=FAIL
    WHY="serial driver session failed"
else
    if grep -aqE 'panic\(|Debugger called:|Kernel trap|Fatal trap|double fault|Triple fault' "$OUT/serial.log" 2>/dev/null; then
        VERDICT=FAIL
        WHY="boot fast-fail signature in serial.log"
    else
        VERDICT=BLOCKED
        WHY="boot/image/driver did not complete (gate rc=$GATE_RC)"
        [ "$PATHMODE" = warm ] && { VERDICT=FAIL; WHY="warm guest died during probes (console tail in serial.log)"; }
    fi
fi
if [ -f "$OUT/qmp.exit" ]; then
    _qrc=$(cat "$OUT/qmp.exit")
    note "qmp stimulus rc=$_qrc (log $OUT/qmp.log)"
    if [ "$VERDICT" = PASS ] && [ "$_qrc" != 0 ]; then
        VERDICT=FAIL
        WHY="qmp stimulus failed (rc=$_qrc)"
    fi
fi

NPROBES=0
NOK=0
PROBE_LINES=
if [ -f "$WORK/parsed/probes" ]; then
    tr -d '\r' < "$OUT/serial.log" > "$WORK/serial-clean.txt" 2>/dev/null || : > "$WORK/serial-clean.txt"
    _n=0
    while IFS= read -r _p; do
        _n=$((_n + 1))
        NPROBES=$((_n))
        _cmd=${_p%%" => "*}
        _re=${_p#*" => "}
        _slice="$WORK/probe-$_n.txt"
        awk -v b="REQ-BEGIN-$_n" -v e="REQ-END-$_n" '$0==b{f=1;next} index($0,e)==1{f=0} f' \
            "$WORK/serial-clean.txt" > "$_slice"
        if [ -s "$_slice" ] && grep -Eq -- "$_re" "$_slice"; then
            NOK=$((NOK + 1))
            _st=PASS
        else
            _st=FAIL
            VERDICT=FAIL
            [ -n "$WHY" ] || WHY="probe $_n marker missing"
        fi
        _ev=$(grep -v -e '^[[:space:]]*$' "$_slice" 2>/dev/null | head -1 | cut -c1-160)
        PROBE_LINES="$PROBE_LINES
- probe $_n $_st cmd=[$_cmd] expect=[$_re] first=[${_ev:-<no output>}]"
    done < "$WORK/parsed/probes"
fi

_w=$((T3 - T0))
_now=$(date '+%Y-%m-%d %H:%M:%S %Z')
mkdir -p "$FLEET/test-results"
_ksha=$(sha256_file "$BASE/System/Library/Kernels/kernel" | cut -c1-16)
{
    printf '\n## REQ-RUN %s r%s %s %s\n' "$LANE" "$ROUND" "$VERDICT" "$_now"
    printf -- '- req: ../fleet/test-requests/%s.md mtime=%s tester=%s\n' "$LANE" "$_mt" "$TESTER"
    printf -- '- baseline: ../build/sysroot-arm64-good kernel=%s\n' "$_ksha"
    printf -- '- path: %s%s\n' "$PATHMODE" "${WARM_WHY:+ (cold because: $WARM_WHY)}"
    printf -- '- artifacts overlaid: %s\n' "$NART"
    printf -- '- probes: %s/%s matched%s\n' "$NOK" "$NPROBES" "${WHY:+; why: $WHY}"
    printf -- '%s\n' "$PROBE_LINES" | grep -v '^$'
    printf -- '- logs: %s/{serial.log,driver.log,gate-boot.log,mkimage.log,warm.log}\n' "$OUT"
    printf -- '- timing: wall=%ss clone=%ss overlay=%ss boot=%ss\n' "$_w" "$((T1-T0))" "$((T2-T1))" "$((T3-T2))"
} >> "$FLEET/test-results/$LANE.md"

printf '| REQ-%s-r%s (%s) | %s | baseline clone + %s artifacts | not run | not run | not run | req-run %s: %s/%s probes%s | R9 |\n' \
    "$LANE" "$ROUND" "$TESTER" "$(date '+%Y-%m-%d %H:%M')" "$NART" "$VERDICT" "$NOK" "$NPROBES" "${WHY:+ ($WHY)}" \
    >> "$FLEET/test-results/SUMMARY.md"

if [ "$DRY" != 1 ] && [ -n "${_claim:-}" ] && [ -d "$_claim" ]; then
    printf '%s %s\n' "$VERDICT" "$_now" > "$_claim/done" 2>/dev/null || true
fi

[ "$KEEP" = 1 ] || rm -rf "$CLONE"

case "$VERDICT" in
    PASS) _rc=0 ;;
    FAIL) _rc=1 ;;
    *) _rc=2 ;;
esac
echo "REQ-RUN $LANE r$ROUND $VERDICT wall=${_w}s probes=$NOK/$NPROBES logs=$OUT"
exit "$_rc"
