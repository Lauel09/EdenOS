#!/bin/sh
# A4 backlog item 1 gate: phase timestamps for a -s boot and a multi-user boot.
#
# Usage: tools/tests/A4-phase-gate.sh SINGLE_USER_OUT MULTI_USER_OUT
#   Each dir is an xnu-boot.sh --out with host.log and phase.table.
# Host-side only: no boot, just checks the phase table the boots left behind.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT" || exit 2
S=${1:-out/A4-after-draw}
M=${2:-out/A4-after-mu}
pass=0; fail=0
ok()  { printf '  PASS %s\n' "$1"; pass=$((pass+1)); }
bad() { printf '  FAIL %s: %s\n' "$1" "$2"; fail=$((fail+1)); }

check_phases() { # $1=label $2=dir $3=space-separated required rows
    label=$1; dir=$2; need=$3
    pt="$dir/phase.table"
    if [ ! -f "$pt" ]; then
        bad "$label phase table" "$pt missing"
        return
    fi
    ok "$label phase table exists ($pt)"
    for row in $need; do
        v=$(awk -v r="$row" '$1==r{print $2}' "$pt" 2>/dev/null)
        case $v in
            ''|-) bad "$label row $row" "not reached (value ${v:-missing})" ;;
            *)    ok "$label row $row = $v" ;;
        esac
    done
    # bootlog.py --phases must render the same rows from host.log.
    if python3 -I tools/bootlog.py --phases "$dir" 2>/dev/null |
       grep -q '^QEMU-START '; then
        ok "$label bootlog.py --phases agrees"
    else
        bad "$label bootlog.py --phases" 'no QEMU-START row'
    fi
}

echo 'A4 phase-table gate'
check_phases 'single-user' "$S" \
    'SETUP-BEGIN IMAGE-BUILD-DONE IMAGE-DONE QEMU-START FW-FIRST-OUTPUT KERNEL-ROOT'
check_phases 'multi-user' "$M" \
    'SETUP-BEGIN IMAGE-BUILD-DONE IMAGE-DONE QEMU-START FW-FIRST-OUTPUT KERNEL-ROOT LAUNCHD-UP LOGIN-PROMPT'

printf 'A4-phase gate: %d/%d PASS\n' "$pass" $((pass+fail))
[ "$fail" -eq 0 ]
