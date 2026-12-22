#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# eden-regress.sh -- Permanent dual-arch (arm64 + amd64) regression suite runner.
#
# Runs registered gates from tools/tests/regress-manifest.txt, enforces per-gate
# hard timeouts, scans logs for kernel panics / SIGSEGV / corpses, and reports
# a clean summary table.
#
# Usage:
#   sh tools/tests/eden-regress.sh --tier tier1 --arch both
#   sh tools/tests/eden-regress.sh --tier all --arch arm64 --filter P8-FND
#   sh tools/tests/eden-regress.sh --list
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
REPO=$(CDPATH= cd -- "$SCRIPT_DIR/../.." && pwd -P)
MANIFEST="$SCRIPT_DIR/regress-manifest.txt"
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"

TIER="tier1"
ARCH_SEL="both"
FILTER=""
ONLY=""
TIMEOUT_S=600
LOG_DIR="/tmp/eden-regress-logs"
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
mkdir -p "$LOG_DIR"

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

        LOG_FILE="$LOG_DIR/${E_ID}_${A}.log"
        START_TS=$(date +%s)
        printf 'RUN  [%s] %-22s (%s) ... ' "$E_TIER" "$E_ID" "$A"
        set +e
        (cd "$REPO" && run_with_timeout "$TIMEOUT_S" sh -c "$CMD") >"$LOG_FILE" 2>&1
        RC=$?
        set -e
        ELAPSED=$(( $(date +%s) - START_TS ))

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
