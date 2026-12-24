#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# eden-regress.sh -- Permanent dual-arch (arm64 + amd64) regression suite runner.
#
# Runs registered gates from tools/tests/regress-manifest.txt against an isolated
# APFS copy-on-write sysroot snapshot (tools/fleet/slot-sysroot.sh), enforces
# per-gate hard timeouts and between-gate /tmp hygiene, scans logs for kernel
# panics / SIGSEGV / corpses, and reports a clean summary table.
#
# Usage:
#   sh tools/tests/eden-regress.sh --tier tier1 --arch both
#   sh tools/tests/eden-regress.sh --tier all --arch arm64 --filter P8-FND
#   sh tools/tests/eden-regress.sh --list
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
REPO=$(CDPATH= cd -- "$SCRIPT_DIR/../.." && pwd -P)
MANIFEST="${EDEN_REGRESS_MANIFEST:-$SCRIPT_DIR/regress-manifest.txt}"
SLOT_SYSROOT_SCRIPT="$REPO/tools/fleet/slot-sysroot.sh"
ORACLE_WARMUP_SCRIPT="$SCRIPT_DIR/oracle-cache-warmup.sh"
GATE_COMMON_LIB="$SCRIPT_DIR/lib/gate-common.sh"
TMP_ROOT="${EDEN_REGRESS_TMP_ROOT:-/tmp}"
STALE_MIN="${EDEN_REGRESS_STALE_MIN:-60}"

[ -f "$GATE_COMMON_LIB" ] || { echo "eden-regress: gate-common.sh not found: $GATE_COMMON_LIB" >&2; exit 2; }
# shellcheck source=tools/tests/lib/gate-common.sh
. "$GATE_COMMON_LIB"
GATE_ROOT="$REPO"

_BREW_PREFIX="${HOMEBREW_PREFIX:-}"
if [ -z "$_BREW_PREFIX" ] && command -v brew >/dev/null 2>&1; then
    _BREW_PREFIX=$(brew --prefix 2>/dev/null || true)
fi
export PATH="${_BREW_PREFIX:+$_BREW_PREFIX/bin:}/usr/local/bin:$PATH"

TIER="tier1"
ARCH_SEL="both"
FILTER=""
ONLY=""
TIMEOUT_S=600
LOG_DIR="$TMP_ROOT/eden-regress-logs"
LIST_ONLY=0
DRY_RUN=0

usage() {
    cat <<'EOF'
Usage: sh tools/tests/eden-regress.sh [OPTIONS]

Options:
  --tier tier0|tier1|tier2|all   Which regression tier to run (default: tier1)
  --arch arm64|amd64|both  Target architecture(s) (default: both)
  --filter SUBSTR          Only run entries whose ID contains SUBSTR
  --only ID[,ID...]        Only run entries whose exact ID is in comma-separated list
  --timeout SEC            Per-gate hard timeout in seconds (default: 600)
  --log-dir DIR            Directory for per-gate logs (default: /tmp/eden-regress-logs)
  --list                   List matching manifest entries and exit
  --dry-run                Print resolved commands without executing
  -h, --help               Show this help
EOF
}

while [ $# -gt 0 ]; do
    case "$1" in
        --tier)    TIER="$2"; shift 2 ;;
        --arch)    ARCH_SEL="$2"; shift 2 ;;
        --filter)  FILTER="$2"; shift 2 ;;
        --only)    ONLY="$2"; shift 2 ;;
        --timeout) TIMEOUT_S="$2"; shift 2 ;;
        --log-dir) LOG_DIR="$2"; shift 2 ;;
        --list)    LIST_ONLY=1; shift ;;
        --dry-run) DRY_RUN=1; shift ;;
        -h|--help) usage; exit 0 ;;
        *) echo "eden-regress: unknown option '$1'" >&2; usage >&2; exit 2 ;;
    esac
done

case "$ARCH_SEL" in
    both)  ARCHES="arm64 amd64" ;;
    arm64) ARCHES="arm64" ;;
    amd64) ARCHES="amd64" ;;
    *) echo "eden-regress: --arch must be arm64, amd64, or both" >&2; exit 2 ;;
esac

[ -f "$MANIFEST" ] || { echo "eden-regress: manifest not found: $MANIFEST" >&2; exit 2; }

RUN_ID="$(date -u +%Y%m%dT%H%M%SZ)-$$"
SNAPSHOT_ID="nightly-$RUN_ID"
SNAPSHOT_CREATED=0
SNAP_ARM64=""
SNAP_AMD64=""
RUN_GATE_BASE=""
LOG_PID_FILE=""

dir_has_live_pid() {
    _d="$1"
    for _pf in "$_d/.eden-regress.pid" "$_d/owner"; do
        [ -f "$_pf" ] || continue
        _pid=$(awk '{for (i=1; i<=NF; i++) if ($i ~ /^[0-9]+$/) {print $i; exit}}' "$_pf" 2>/dev/null || true)
        if [ -n "$_pid" ] && kill -0 "$_pid" 2>/dev/null; then
            return 0
        fi
    done
    return 1
}

clean_stale_tmp() {
    _done_gate_out="${1:-}"
    if [ -n "$_done_gate_out" ] && [ -d "$_done_gate_out" ]; then
        rm -rf "$_done_gate_out" 2>/dev/null || true
    fi

    _log_canon=$(CDPATH= cd -- "$LOG_DIR" 2>/dev/null && pwd -P || printf '%s' "$LOG_DIR")
    _gate_base_canon=$(CDPATH= cd -- "$RUN_GATE_BASE" 2>/dev/null && pwd -P || printf '%s' "$RUN_GATE_BASE")

    for _cand in "$TMP_ROOT"/eden-gate-* "$TMP_ROOT"/eden-regress-logs "$TMP_ROOT"/eden-regress-logs-*; do
        [ -d "$_cand" ] || continue
        _cand_canon=$(CDPATH= cd -- "$_cand" 2>/dev/null && pwd -P || printf '%s' "$_cand")
        [ "$_cand_canon" = "$_log_canon" ] && continue
        [ -n "$_gate_base_canon" ] && [ "$_cand_canon" = "$_gate_base_canon" ] && continue
        if dir_has_live_pid "$_cand"; then
            continue
        fi
        # Only remove directories strictly older than STALE_MIN minutes (never active slots).
        if [ -n "$(find "$_cand" -maxdepth 0 -mmin "+$STALE_MIN" 2>/dev/null || true)" ]; then
            if [ -z "$(find "$_cand" -mmin "-$STALE_MIN" 2>/dev/null | head -n 1 || true)" ]; then
                rm -rf "$_cand" 2>/dev/null || true
            fi
        fi
    done

    # Inside the default log dir, prune only stale log files older than STALE_MIN minutes.
    if [ -d "$TMP_ROOT/eden-regress-logs" ] && ! dir_has_live_pid "$TMP_ROOT/eden-regress-logs"; then
        find "$TMP_ROOT/eden-regress-logs" -maxdepth 1 -type f -name '*.log' -mmin "+$STALE_MIN" -delete 2>/dev/null || true
    fi
}

cleanup_regress() {
    _rc=$?
    if [ "$SNAPSHOT_CREATED" -eq 1 ]; then
        sh "$SLOT_SYSROOT_SCRIPT" clean "$SNAPSHOT_ID" "$ARCH_SEL" >/dev/null 2>&1 || true
    fi
    if [ -n "$RUN_GATE_BASE" ] && [ -d "$RUN_GATE_BASE" ]; then
        rm -rf "$RUN_GATE_BASE" 2>/dev/null || true
    fi
    if [ -n "$LOG_PID_FILE" ] && [ -f "$LOG_PID_FILE" ]; then
        rm -f "$LOG_PID_FILE" 2>/dev/null || true
    fi
    exit "$_rc"
}

if [ "$LIST_ONLY" -eq 0 ] && [ "$DRY_RUN" -eq 0 ]; then
    mkdir -p "$LOG_DIR"
    LOG_PID_FILE="$LOG_DIR/.eden-regress.pid"
    printf '%s\n' "$$" > "$LOG_PID_FILE"

    RUN_GATE_BASE="$TMP_ROOT/eden-gate-regress-$RUN_ID"
    mkdir -p "$RUN_GATE_BASE"
    printf '%s\n' "$$" > "$RUN_GATE_BASE/.eden-regress.pid"

    trap cleanup_regress EXIT INT TERM

    [ -f "$SLOT_SYSROOT_SCRIPT" ] || { echo "eden-regress: slot-sysroot.sh not found: $SLOT_SYSROOT_SCRIPT" >&2; exit 2; }
    sh "$SLOT_SYSROOT_SCRIPT" create "$SNAPSHOT_ID" "$ARCH_SEL"
    SNAPSHOT_CREATED=1

    unset GATE_SYSROOT_ARM64 GATE_SYSROOT_AMD64 EDEN_REGRESS_SYSROOT
    for _sa in $ARCHES; do
        _spath=$(sh "$SLOT_SYSROOT_SCRIPT" path "$SNAPSHOT_ID" "$_sa")
        case "$_sa" in
            arm64)
                SNAP_ARM64="$_spath"
                export GATE_SYSROOT_ARM64="$SNAP_ARM64"
                ;;
            amd64)
                SNAP_AMD64="$_spath"
                export GATE_SYSROOT_AMD64="$SNAP_AMD64"
                ;;
        esac
    done
    export EDEN_REGRESS_SNAPSHOT_ID="$SNAPSHOT_ID"
    export EDEN_REGRESS_RUN_ID="$RUN_ID"
fi

TOTAL=0
PASSED=0
FAILED=0
FAILED_LIST=""

run_with_timeout() {
    T_SEC="$1"
    shift
    if command -v timeout >/dev/null 2>&1; then
        timeout "$T_SEC" "$@"
    else
        "$@"
    fi
}

echo "=== EdenOS Regression Suite (tier=$TIER, arch=$ARCH_SEL, timeout=${TIMEOUT_S}s) ==="
if [ "$SNAPSHOT_CREATED" -eq 1 ]; then
    echo "=== Sysroot Snapshot: id=$SNAPSHOT_ID arm64=${SNAP_ARM64:-none} amd64=${SNAP_AMD64:-none} ==="
fi

if [ "$LIST_ONLY" -eq 0 ] && [ "$DRY_RUN" -eq 0 ]; then
    if gate_is_aqua_session; then
        [ -f "$ORACLE_WARMUP_SCRIPT" ] || { echo "eden-regress: oracle-cache-warmup.sh not found: $ORACLE_WARMUP_SCRIPT" >&2; exit 2; }
        _WARM_LOG="$LOG_DIR/oracle-cache-warmup.log"
        echo "=== Host Oracle Cache Warm-up (Aqua) ==="
        if sh "$ORACLE_WARMUP_SCRIPT" >"$_WARM_LOG" 2>&1; then
            _WARM_SUM=$(grep '^WARMUP-SUMMARY:' "$_WARM_LOG" | tail -n 1 || true)
            echo "WARM: OK (${_WARM_SUM:-completed}) -> $_WARM_LOG"
        else
            echo "WARM: FAIL -> $_WARM_LOG" >&2
            cat "$_WARM_LOG" >&2
            exit 1
        fi
    else
        echo "WARM: SKIP (headless)"
    fi
fi

while IFS= read -r RAW || [ -n "$RAW" ]; do
    LINE=$(printf '%s' "$RAW" | sed 's/^[[:space:]]*//;s/[[:space:]]*$//')
    [ -z "$LINE" ] && continue
    case "$LINE" in \#*) continue ;; esac

    E_TIER=$(printf '%s' "$LINE" | awk -F'|' '{gsub(/^[[:space:]]+|[[:space:]]+$/,"",$1); print $1}')
    E_ID=$(printf '%s' "$LINE" | awk -F'|' '{gsub(/^[[:space:]]+|[[:space:]]+$/,"",$2); print $2}')
    E_SCOPE=$(printf '%s' "$LINE" | awk -F'|' '{gsub(/^[[:space:]]+|[[:space:]]+$/,"",$3); print $3}')
    E_CMD=$(printf '%s' "$LINE" | awk -F'|' '{gsub(/^[[:space:]]+|[[:space:]]+$/,"",$4); print $4}')

    if [ "$TIER" != "all" ] && [ "$E_TIER" != "$TIER" ]; then
        continue
    fi
    if [ -n "$FILTER" ]; then
        case "$E_ID" in
            *"$FILTER"*) ;;
            *) continue ;;
        esac
    fi
    if [ -n "$ONLY" ]; then
        case ",$ONLY," in
            *",$E_ID,"*) ;;
            *) continue ;;
        esac
    fi

    if [ "$E_SCOPE" = "host" ]; then
        RUN_ARCHES="host"
    else
        RUN_ARCHES="$ARCHES"
    fi

    for A in $RUN_ARCHES; do
        if [ "$E_SCOPE" != "both" ] && [ "$E_SCOPE" != "host" ] && [ "$E_SCOPE" != "$A" ]; then
            continue
        fi
        CMD=$(printf '%s' "$E_CMD" | sed "s/{ARCH}/$A/g")
        if [ "$LIST_ONLY" -eq 1 ]; then
            printf '  [%s] %-22s %-5s  %s\n' "$E_TIER" "$E_ID" "$A" "$CMD"
            continue
        fi
        TOTAL=$((TOTAL + 1))
        if [ "$DRY_RUN" -eq 1 ]; then
            printf '[DRY-RUN] (%s/%s) %s\n' "$E_ID" "$A" "$CMD"
            PASSED=$((PASSED + 1))
            continue
        fi

        case "$A" in
            arm64) GATE_SYSROOT_CURR="$SNAP_ARM64" ;;
            amd64) GATE_SYSROOT_CURR="$SNAP_AMD64" ;;
            host)  GATE_SYSROOT_CURR="${SNAP_ARM64:-$SNAP_AMD64}" ;;
            *)     GATE_SYSROOT_CURR="" ;;
        esac
        GATE_OUT_CURR="$RUN_GATE_BASE/${E_ID}_${A}"
        mkdir -p "$GATE_OUT_CURR"

        LOG_FILE="$LOG_DIR/${E_ID}_${A}.log"
        START_TS=$(date +%s)
        printf 'RUN  [%s] %-22s (%s) ... ' "$E_TIER" "$E_ID" "$A"
        set +e
        (
            cd "$REPO"
            export EDEN_REGRESS_SYSROOT="$GATE_SYSROOT_CURR"
            export GATE_OUT="$GATE_OUT_CURR"
            run_with_timeout "$TIMEOUT_S" sh -c "$CMD"
        ) >"$LOG_FILE" 2>&1
        RC=$?
        set -e
        ELAPSED=$(( $(date +%s) - START_TS ))

        clean_stale_tmp "$GATE_OUT_CURR"

        PANIC_HIT=$(grep -vE '^[[:space:]]*(\[[A-Za-z0-9_.-]+\][[:space:]]+)?(PY_)?PASS([[:space:]]+ZERO_(SIGSEGV|PANICS)[[:space:]]*$|:[[:space:]].*0[[:space:]]+panics[[:space:]]*/[[:space:]]*SIGSEGV)' "$LOG_FILE" | grep -E "panic\(cpu|Kernel instruction fetch abort|Kernel data abort|EXC_BAD_ACCESS|SIGSEGV" | head -n 1 || true)

        if [ "$RC" -eq 0 ] && [ -z "$PANIC_HIT" ]; then
            printf 'PASS (%ss)\n' "$ELAPSED"
            PASSED=$((PASSED + 1))
        else
            printf 'FAIL (rc=%s, %ss) -> %s\n' "$RC" "$ELAPSED" "$LOG_FILE"
            [ -n "$PANIC_HIT" ] && printf '     crash/panic marker: %s\n' "$PANIC_HIT"
            FAILED=$((FAILED + 1))
            FAILED_LIST="$FAILED_LIST ${E_ID}:${A}"
        fi
    done
done < "$MANIFEST"

if [ "$LIST_ONLY" -eq 1 ]; then
    exit 0
fi

echo "=== SUMMARY: passed=$PASSED/$TOTAL failed=$FAILED ==="
if [ "$FAILED" -gt 0 ]; then
    echo "FAILED GATES:$FAILED_LIST" >&2
    exit 1
fi
echo "EDEN-REGRESS: ALL PASS"
