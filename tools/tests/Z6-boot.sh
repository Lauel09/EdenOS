#!/bin/sh
# Z6 helper: take a shared QEMU bootslot, boot the Z6+Y6 probes, always release.
# Usage: Z6-boot.sh <out-dir> [--boot-args ARGS] [--serial-input FILE]
#                    [--stop-on RE] [--serial-expect RE] [--screendump SPEC]
# Writes <out-dir>/serial.log and boot.log.
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT" || exit 1
OUT=${1:-out/Z6-base}; shift || true
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord

slot=""
until { if mkdir "$COORD/bootslot.1" 2>/dev/null; then slot=1;
        elif mkdir "$COORD/bootslot.2" 2>/dev/null; then slot=2;
        elif mkdir "$COORD/bootslot.3" 2>/dev/null; then slot=3; fi
        [ -n "$slot" ]; } do sleep 20; done
echo "Z6 $(date +%s)" > "$COORD/bootslot.$slot/owner"
cleanup() { rm -f "$COORD/bootslot.$slot/owner"; rmdir "$COORD/bootslot.$slot" 2>/dev/null || true; }
trap cleanup EXIT INT TERM
echo "Z6 boot: slot $slot, out $OUT"

df -g "$(sh "$ROOT/tools/find-rt.sh" "$ROOT")" | awk 'NR==2{print "free="$4" GB"}'
mkdir -p "$OUT"
sh tools/xnu-boot.sh --boot-args -s \
    --serial-input tools/tests/Z6-probe-serial.txt \
    --stop-on 'Z6-PROBE-DONE=42' \
    --secs 600 --out "$OUT" "$@" > "$OUT/boot.log" 2>&1
rc=$?
if [ "$rc" -ne 0 ] && ! grep -a -q 'BSD root:' "$OUT/serial.log" 2>/dev/null; then
    echo "Z6 boot: flake (no BSD root:), retrying once"
    rm -f "$OUT/serial.log" "$OUT/boot.log"
    sh tools/xnu-boot.sh --boot-args -s \
        --serial-input tools/tests/Z6-probe-serial.txt \
        --stop-on 'Z6-PROBE-DONE=42' \
        --secs 600 --out "$OUT" "$@" > "$OUT/boot.log" 2>&1
    rc=$?
fi
echo "Z6 boot: rc=$rc"
exit "$rc"
