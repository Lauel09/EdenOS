#!/bin/sh
# Z0: boot with a QMP mouse drag on the window's bottom-right grip.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
N=${1:-1}
OUT=Z0-resize-$N
REL=out/$OUT
cd "$ROOT"

BOOT_SCRIPT=tools/tests/w2-xnu-boot.sh sh tools/tests/w1-runboot.sh "$OUT" \
    --no-build --fast \
    --boot-args -s \
    --serial-input "$ROOT/tools/tests/Z0-resize-serial.txt" \
    --input-script "$ROOT/tools/tests/Z0-resize.qmp" \
    --test-job "$ROOT/tools/tests/org.ravyn.d16ws.plist" \
    --stop-on '^Z0-RESIZE-DONE' \
    --screendump "$REL/win.ppm@Z0-RESIZE-FRAME=" \
    --secs "${Z0_SECS:-150}" --out "$REL" > "$REL-run.log" 2>&1 || true

echo "===== verdict from $REL/serial.log ====="
grep -a -E 'Z0-RESIZE-|Z0RZ-|Input event: type=(BUTTON|MOTION)|signal|crashed' \
    "$REL/serial.log" 2>/dev/null | tail -40 || true
echo "===== gate check ====="
sh tools/tests/Z0-check-resize.sh "$REL"
