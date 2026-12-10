#!/bin/sh
# X2 recheck: one shared boot slot for the two gates fixed after the first
# batch (item 2 CGS probe, item 3 display probe).
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT" || exit 1
COORD=$ROOT/../coord
[ -d "$COORD" ] || COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
slot=""
until { if mkdir "$COORD/bootslot.1" 2>/dev/null; then slot=1;
       elif mkdir "$COORD/bootslot.2" 2>/dev/null; then slot=2; fi
       [ -n "$slot" ]; } do sleep 20; done
echo X2 > "$COORD/bootslot.$slot/owner"
cleanup() { rm -f "$COORD/bootslot.$slot/owner"; rmdir "$COORD/bootslot.$slot" 2>/dev/null || true; }
trap cleanup EXIT INT TERM
echo "X2 recheck: holding boot slot $slot"

FAIL=0
gate() { label=$1; shift; echo "x2-recheck: START $label";
         if "$@"; then echo "x2-recheck: PASS $label"; else echo "x2-recheck: FAIL $label"; FAIL=1; fi; }

W4_NO_SLOT=1; export W4_NO_SLOT
X2_NO_SLOT=1; export X2_NO_SLOT
gate cgs-probe sh tools/tests/w4-cgs-probe.sh out/X2-probe
gate display-probe sh tools/tests/X2-display-probe.sh
unset W4_NO_SLOT X2_NO_SLOT

for d in out/X2-probe out/X2-display; do
    rm -rf "$d/root.img" "$d/vars.fd" "$d/fat" "$d/root" 2>/dev/null || true
done
[ "$FAIL" -eq 0 ] || { echo "x2-recheck: FAILED"; exit 1; }
echo "x2-recheck: BOTH GATES PASSED"
