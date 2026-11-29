#!/bin/bash
# E3 milestone gate, host side: the s11 export gates plus the new census.
# Every check prints its own PASS or a specific failure line; no bootslot.
# The boot-side floor is tools/tests/E3-regfloor.sh (drawshot, wsdrawshot,
# multi-user login); the in-guest kextstat gate is E3-kextstat (step 4).
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
cd "$ROOT" || exit 1
LOG=${E3_GATE_LOG:-out/E3-kpi-gate}
mkdir -p "$LOG"

fail=0
run() {
  name=$1; shift
  if "$@" > "$LOG/$name.log" 2>&1; then
    echo "E3-kpi-gate: $name PASS ($(grep -c . "$LOG/$name.log") lines, $LOG/$name.log)"
  else
    rc=$?
    echo "E3-kpi-gate: $name FAIL rc=$rc (see $LOG/$name.log)" >&2
    grep -a -E 'FAIL|GAP |DIFF ' "$LOG/$name.log" | head -10 >&2
    fail=1
  fi
}

run d2-kpi-exports bash tools/tests/D2-kpi-exports.sh
run d2-kpi-kexts  bash tools/tests/D2-kpi-kexts.sh
run e3-census     bash tools/tests/E3-kpi-census.sh --check

[ "$fail" -eq 0 ] || { echo 'E3-kpi-gate: FAILED' >&2; exit 1; }
echo 'E3-kpi-gate: PASS (all three host-side KPI checks; floor is E3-regfloor.sh)'
