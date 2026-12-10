#!/bin/sh
# W1 gate 2 runner: boot -s, launch both stacking apps, take 3 screendumps.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
N=${1:-1}
OUT=W1-stack-$N
REL=out/$OUT
cd "$ROOT"
sh tools/tests/w1-runboot.sh "$OUT" \
    --boot-args -s \
    --serial-input "$ROOT/tools/tests/w1-gate2-serial.txt" \
    --test-job "$ROOT/tools/tests/org.ravyn.d16ws.plist" \
    --stop-on '^W1S-DONE' \
    --screendump "$REL/dump1.ppm@W1S2-READY" \
    --screendump "$REL/dump2.ppm@W1S1-FRONT" \
    --screendump "$REL/dump3.ppm@W1S2-MOVED" \
    --secs "${W1_SECS:-900}" --out "$REL" > "$REL-run.log" 2>&1 || true
echo "===== markers ====="
grep -a -E 'W1S[12]-|signal|RPC.*code 800|shmfd' "$REL/serial.log" 2>/dev/null | tail -40 || true
echo "===== gate check ====="
sh tools/tests/w1-check-stack.sh "$REL"
