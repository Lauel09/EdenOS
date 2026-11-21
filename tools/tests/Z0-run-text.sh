#!/bin/sh
# Z0: boot with QMP key injection, type into the NSTextField, screendump it.
# Usage: sh tools/tests/Z0-run-text.sh [N]
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
N=${1:-1}
OUT=Z0-text-$N
REL=out/$OUT
cd "$ROOT"

# w2-xnu-boot.sh (unlike tools/xnu-boot.sh) passes the serial log to
# qmp-input.py, which wait-serial in the QMP script requires.
BOOT_SCRIPT=tools/tests/w2-xnu-boot.sh sh tools/tests/w1-runboot.sh "$OUT" \
    --no-build --fast \
    --boot-args -s \
    --serial-input "$ROOT/tools/tests/Z0-text-serial.txt" \
    --input-script "$ROOT/tools/tests/Z0-text.qmp" \
    --test-job "$ROOT/tools/tests/org.ravyn.d16ws.plist" \
    --stop-on '^Z0-TEXT-VALUE=' \
    --screendump "$REL/win.ppm@Z0-TEXT-VALUE=" \
    --secs "${Z0_SECS:-150}" --out "$REL" > "$REL-run.log" 2>&1 || true

echo "===== verdict from $REL/serial.log ====="
grep -a -E 'Z0-TEXT-|Z0TX-|KEY code=|PUMP |signal|crashed' \
    "$REL/serial.log" 2>/dev/null | tail -50 || true
echo "===== gate check ====="
sh tools/tests/Z0-check-text.sh "$REL"
