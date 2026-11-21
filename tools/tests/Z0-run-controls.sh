#!/bin/sh
# Z0: boot -s with WindowServer, run Z0-controls, screendump the control window.
# Usage: sh tools/tests/Z0-run-controls.sh [N]
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
N=${1:-1}
OUT=Z0-controls-$N
REL=out/$OUT
cd "$ROOT"

sh tools/tests/w1-runboot.sh "$OUT" \
    --boot-args -s \
    --serial-input "$ROOT/tools/tests/Z0-controls-serial.txt" \
    --test-job "$ROOT/tools/tests/org.ravyn.d16ws.plist" \
    --stop-on '^Z0CT-DONE' \
    --screendump "$REL/win.ppm@Z0-CTL-WIN-OK" \
    --secs "${Z0_SECS:-600}" --out "$REL" > "$REL-run.log" 2>&1 || true

echo "===== verdict from $REL/serial.log ====="
grep -a -E 'Z0-CTL-|Z0CT-|signal 10|SIGSEGV|SIGBUS|crashed:' \
    "$REL/serial.log" 2>/dev/null | tail -40 || true
echo "===== gate check ====="
sh tools/tests/Z0-check-controls.sh "$REL"
