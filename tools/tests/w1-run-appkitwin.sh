#!/bin/sh
# W1 gate 1 runner: boot -s with WindowServer loaded, launch w1-appkitwin,
# screendump the green window, then run the gate checker.  Takes the shared
# boot slot via w1-runboot.sh.  Usage: sh tools/tests/w1-run-appkitwin.sh [N]
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
N=${1:-1}
OUT=W1-appkitwin-$N
REL=out/$OUT
cd "$ROOT"

sh tools/tests/w1-runboot.sh "$OUT" \
    --boot-args -s \
    --serial-input "$ROOT/tools/tests/w1-gate5-serial.txt" \
    --test-job "$ROOT/tools/tests/org.ravyn.d16ws.plist" \
    --stop-on '^W1AK-DONE' \
    --screendump "$REL/win.ppm@W1-APPKIT-WIN-OK" \
    --secs "${W1_SECS:-600}" --out "$REL" > "$REL-run.log" 2>&1 || true

echo "===== verdict from $REL/serial.log ====="
grep -a -E 'W1-STEP-|W1DBG|W1-APPKIT-WIN-(OK|FAIL|DONE)|W1AK-EXIT|W1AK-DONE|windowCreate|rpcWindowCreate|No matching app|Port registration|signal 10|SIGABRT|SIGBUS|killed by signal|crashed:|Failed to check-in|shm|Cannot ' "$REL/serial.log" 2>/dev/null | tail -80 || true

echo "===== gate check ====="
sh tools/tests/w1-check-appkitwin.sh "$REL"
