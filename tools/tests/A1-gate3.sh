#!/bin/sh
# A1 backlog item 3 gate: boot the unmodified host-built Cocoa app, score
# M5-3 with Y9-app-gate.sh and print the full Z9 scoreboard.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
N=${1:-1}
OUT=Y9-m5-app-A1-$N
REL=out/$OUT
cd "$ROOT"

XNU_BOOT_FAST=1 sh tools/tests/A1-runboot.sh "$OUT" \
    --boot-args -s \
    --serial-input "$ROOT/tools/tests/Y9-app-serial.txt" \
    --test-job "$ROOT/tools/tests/org.ravyn.d16ws.plist" \
    --stop-on 'Y9APP-ALL-DONE-45' \
    --screendump "$REL/app.ppm@Y9APP-WINDOW-OK" \
    --secs "${A1_SECS:-600}" --out "$REL" > "$REL-run.log" 2>&1 || true

echo "===== exact guest diagnostics ====="
grep -a -iE 'Y9APP|Unknown color|draggingManager|SIG[A-Z]+|killed by signal|crashed|Library not loaded|symbol not found|unrecognized selector|NSInvalidArgument|NSUnknownColor' \
    "$REL/serial.log" 2>/dev/null | tail -40 || true

echo "===== Y9 M5-3 gate ====="
sh tools/tests/Y9-app-gate.sh "$REL" || true

echo "===== Z9 scoreboard ====="
sh tools/tests/Z9-scoreboard.sh --app "$REL"
