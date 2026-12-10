#!/bin/bash
# X4 gate 3: swap.  PASS when the clean-boot gate sees no swap ERROR lines,
# the swap allowlist entries are gone, and w5-cleanboot.sh still passes.
# w5-cleanboot.sh boots multi-user; run it in the FOREGROUND under a lock.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
OUT=${1:-out/X4-cleanboot}
cd "$ROOT" || exit 2

# The allowlist must not contain swap-error exemptions any more.
if grep -vi '^[[:space:]]*#' "$HERE/w5-cleanboot.allow" | grep -qi 'swap'; then
    echo "X4-swapgate: FAIL swap allowlist entries still present"; exit 1
fi

SLOT=""
cleanup() {
    [ -z "$SLOT" ] || { rm -f "$COORD/$SLOT/owner"; rmdir "$COORD/$SLOT" 2>/dev/null || true; }
}
trap cleanup EXIT HUP INT TERM
until mkdir "$COORD/bootslot.1" 2>/dev/null || mkdir "$COORD/bootslot.2" 2>/dev/null; do
    sleep 20
done
if [ -f "$COORD/bootslot.1/owner" ] 2>/dev/null; then SLOT=bootslot.2; else SLOT=bootslot.1; fi
echo "X4 $(date +%s)" > "$COORD/$SLOT/owner"

sh tools/tests/w5-cleanboot.sh "$OUT" > "$OUT-run.log" 2>&1
rc=$?
cleanup; SLOT=""
echo "X4-swapgate: w5-cleanboot rc=$rc"
tail -5 "$OUT-run.log"
[ "$rc" -eq 0 ] || { echo "X4-swapgate: FAIL clean-boot gate"; exit 1; }

if grep -qi 'swap' "$OUT/errors.txt" 2>/dev/null; then
    echo "X4-swapgate: FAIL swap ERROR lines remain:"; cat "$OUT/errors.txt"; exit 1
fi
if grep -aq 'Failed to open swap file\|vm_swap_create_file failed' "$OUT/serial.log"; then
    echo "X4-swapgate: FAIL swap error text in serial.log"; exit 1
fi
echo "X4-swapgate: PASS (no swap ERRORS, allowlist clean, clean-boot gate green)"
