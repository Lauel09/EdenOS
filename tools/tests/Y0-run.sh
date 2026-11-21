#!/bin/sh
# Y0: boot -s with WindowServer loaded, run Y0-win, screendump the titled
# window, and print the verdict lines from the serial log.  Takes a shared
# boot slot via w1-runboot.sh.  Usage: sh tools/tests/Y0-run.sh [N]
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
N=${1:-1}
OUT=${Y0_OUT:-Y0-win-$N}
REL=out/$OUT
SERIAL=${Y0_SERIAL:-$ROOT/tools/tests/Y0-serial.txt}
STOP=${Y0_STOP:-'^Y0-DONE'}
cd "$ROOT"

sh tools/tests/w1-runboot.sh "$OUT" \
    --boot-args -s \
    --serial-input "$SERIAL" \
    --test-job "$ROOT/tools/tests/org.ravyn.d16ws.plist" \
    --stop-on "$STOP" \
    --screendump "$REL/win.ppm@Y0-APPKIT-WIN-OK" \
    --secs "${Y0_SECS:-600}" --out "$REL" > "$REL-run.log" 2>&1 || true

echo "===== verdict from $REL/serial.log ====="
grep -a -E 'Y0-(MAIN-DISPLAY|DISPLAY-LIST|TITLE-SET|APPKIT-WIN|EXIT|DONE|WIN-FAIL)|window(Create|Modify)|rpcWindow|signal 10|SIGSEGV|SIGABRT|SIGBUS|crashed:|killed by signal|Activation' "$REL/serial.log" 2>/dev/null | tail -100 || true
echo "===== end verdict ====="
