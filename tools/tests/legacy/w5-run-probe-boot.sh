#!/bin/sh
# W5 helper: wait for a QEMU boot slot, run the guest plist probe boot, then
# release the slot.  Usage: w5-run-probe-boot.sh [OUTDIR]
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
OUT=${1:-out/W5-plistprobe}
cd "$ROOT" || exit 2

SLOT=""
cleanup() {
    [ -z "$SLOT" ] || { rm -f "$COORD/$SLOT/owner"; rmdir "$COORD/$SLOT" 2>/dev/null || true; }
}
trap cleanup EXIT HUP INT TERM

until mkdir "$COORD/bootslot.1" 2>/dev/null || mkdir "$COORD/bootslot.2" 2>/dev/null; do
    sleep 3
done
if [ -f "$COORD/bootslot.1/owner" ] 2>/dev/null; then SLOT=bootslot.2; else SLOT=bootslot.1; fi
echo W5 > "$COORD/$SLOT/owner"

sh tools/xnu-boot.sh --boot-args -s --fast \
    --serial-input "$HERE/w5-plist-serial.txt" \
    --stop-on '^W5PLIST-42-DONE' \
    --secs 600 --out "$OUT" > "$OUT-run.log" 2>&1
rc=$?
echo "boot rc=$rc"
grep -a 'PLISTPROBE' "$OUT/serial.log" 2>/dev/null
