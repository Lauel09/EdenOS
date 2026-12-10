#!/bin/bash
# X4 item 5: reproduce the intermittent ACPICPU::start hang with 3 boots
# WITHOUT --fast.  Record for each run whether the console reached DRAW-EXIT
# and whether ACPICPU::start is the last CPU-start line.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
cd "$ROOT" || exit 2
unset XNU_BOOT_FAST   # deliberately do NOT dodge the stall
for n in 1 2 3; do
    SLOT=""
    cleanup() { [ -z "$SLOT" ] || { rm -f "$COORD/$SLOT/owner"; rmdir "$COORD/$SLOT" 2>/dev/null || true; }; }
    trap cleanup EXIT HUP INT TERM
    until mkdir "$COORD/bootslot.1" 2>/dev/null || mkdir "$COORD/bootslot.2" 2>/dev/null; do sleep 20; done
    if [ -f "$COORD/bootslot.1/owner" ] 2>/dev/null; then SLOT=bootslot.2; else SLOT=bootslot.1; fi
    echo "X4 $(date +%s) acpicpu" > "$COORD/$SLOT/owner"
    OUT="out/X4-acpicpu$n"
    tools/xnu-boot.sh --boot-args -s \
        --serial-input tools/tests/drawshot-serial.txt \
        --stop-on '^DRAW-EXIT' --secs 150 --out "$OUT" > "$OUT-run.log" 2>&1
    rc=$?
    cleanup; SLOT=""
    reached=$(grep -a -c '^DRAW-EXIT' "$OUT/serial.log" 2>/dev/null || echo 0)
    lastcpu=$(tr -d '\r' < "$OUT/serial.log" 2>/dev/null | grep -a 'ACPICPU::start' | tail -1)
    echo "run$n: rc=$rc DRAW-EXIT=$reached lastcpu='$lastcpu' (out=$OUT)"
done
