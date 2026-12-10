#!/bin/sh
# Y0: boot with Y0-ops and take four screendumps (baseline, moved, resized,
# closed).  Takes a shared boot slot via w1-runboot.sh.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
N=${1:-1}
OUT=Y0-ops-$N
REL=out/$OUT
cd "$ROOT"

sh tools/tests/w1-runboot.sh "$OUT" \
    --boot-args -s \
    --serial-input "$ROOT/tools/tests/Y0-ops-serial.txt" \
    --test-job "$ROOT/tools/tests/org.ravyn.d16ws.plist" \
    --stop-on '^Y0-DONE' \
    --screendump "$REL/base.ppm@Y0-OPS-BASE" \
    --screendump "$REL/moved.ppm@Y0-OPS-MOVED" \
    --screendump "$REL/resized.ppm@Y0-OPS-RESIZED" \
    --screendump "$REL/closed.ppm@Y0-OPS-CLOSED" \
    --secs "${Y0_SECS:-900}" --out "$REL" > "$REL-run.log" 2>&1 || true

echo "===== markers from $REL/serial.log ====="
grep -a -E 'Y0-OPS-|Y0-EXIT|signal 1[01]|SIGSEGV|crashed:|windowCreate|windowModify|shmfd' \
    "$REL/serial.log" 2>/dev/null | tail -80 || true
echo "===== gate check ====="
sh tools/tests/Y0-check-ops.sh "$REL"
