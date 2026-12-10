#!/bin/sh
# Z0: boot -s with WindowServer, run Z0-menubar, screendump the global menu bar.
# Usage: sh tools/tests/Z0-run-menubar.sh [N]
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
N=${1:-1}
OUT=Z0-menubar-$N
REL=out/$OUT
cd "$ROOT"

sh tools/tests/w1-runboot.sh "$OUT" \
    --boot-args -s \
    --serial-input "$ROOT/tools/tests/Z0-menubar-serial.txt" \
    --test-job "$ROOT/tools/tests/org.ravyn.d16ws.plist" \
    --stop-on '^Z0MB-DONE' \
    --screendump "$REL/win.ppm@Z0-MENU-SET" \
    --secs "${Z0_SECS:-600}" --out "$REL" > "$REL-run.log" 2>&1 || true

echo "===== verdict from $REL/serial.log ====="
grep -a -E 'Z0-MENU-|Z0MB-|Z0-MENUBAR|signal 10|SIGSEGV|SIGBUS|crashed:|Cannot install' \
    "$REL/serial.log" 2>/dev/null | tail -60 || true
echo "===== gate check ====="
sh tools/tests/Z0-check-menubar.sh "$REL"
