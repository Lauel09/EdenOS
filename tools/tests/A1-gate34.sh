#!/bin/sh
# A1 backlog items 3+4 in one boot: an unmodified host-built Cocoa app must get
# past NSWindow creation, and the guest NSEvent.doubleClickInterval must match
# the host probe (0.500000).  Then print the Z9 scoreboard.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
N=${1:-1}
OUT=Y9-m5-app-A1-$N
REL=out/$OUT
cd "$ROOT"

echo "A1: rebuild AppKit and the double-click probe"
sh tools/tests/A1-build-cocoa.sh > "$REL-build.log" 2>&1 || {
    tail -30 "$REL-build.log" >&2; exit 1; }
sh tools/tests/A1-build-dbl.sh >> "$REL-build.log" 2>&1 || {
    tail -30 "$REL-build.log" >&2; exit 1; }

XNU_BOOT_FAST=1 sh tools/tests/A1-runboot.sh "$OUT" \
    --boot-args -s \
    --serial-input "$ROOT/tools/tests/A1-combo-serial.txt" \
    --test-job "$ROOT/tools/tests/org.ravyn.d16ws.plist" \
    --stop-on 'Y9APP-ALL-DONE-45' \
    --screendump "$REL/app.ppm@Y9APP-WINDOW-OK" \
    --secs "${A1_SECS:-600}" --out "$REL" > "$REL-run.log" 2>&1 || true

echo "===== exact guest diagnostics ====="
grep -a -iE 'A1DBL|A1C-DBL|Y9APP|Unknown color|draggingManager|SIG[A-Z]+|killed by signal|crashed|Library not loaded|symbol not found|unrecognized selector|NSInvalidArgument|NSUnknownColor' \
    "$REL/serial.log" 2>/dev/null | tail -50 || true

echo "===== item 4: double-click interval ====="
if grep -a -q '^A1DBL-NSEVENT=0.500000' "$REL/serial.log" 2>/dev/null; then
    echo "A1-gate34: item 4 PASS (guest NSEvent.doubleClickInterval = host 0.500000)"
else
    echo "A1-gate34: item 4 FAIL: guest did not print A1DBL-NSEVENT=0.500000" >&2
fi

echo "===== item 3: Y9 M5-3 gate ====="
sh tools/tests/Y9-app-gate.sh "$REL" || true

echo "===== Z9 scoreboard ====="
sh tools/tests/Z9-scoreboard.sh --app "$REL"
