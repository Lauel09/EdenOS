#!/bin/sh
# Y6 helper: take a shared QEMU bootslot, boot the probes, always release it.
# Usage: Y6-boot.sh <out-dir>   (writes <out-dir>/serial.log and boot.log)
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT" || exit 1
OUT=${1:-out/Y6-base}
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord

slot=""
until { if mkdir "$COORD/bootslot.1" 2>/dev/null; then slot=1;
        elif mkdir "$COORD/bootslot.2" 2>/dev/null; then slot=2;
        elif mkdir "$COORD/bootslot.3" 2>/dev/null; then slot=3; fi
        [ -n "$slot" ]; } do sleep 20; done
echo "Y6 $(date +%s)" > "$COORD/bootslot.$slot/owner"
cleanup() { rm -f "$COORD/bootslot.$slot/owner"; rmdir "$COORD/bootslot.$slot" 2>/dev/null || true; }
trap cleanup EXIT INT TERM
echo "Y6 boot: slot $slot, out $OUT"

df -g "$(sh "$ROOT/tools/find-rt.sh" "$ROOT")" | awk 'NR==2{print "free="$4" GB"}'

mkdir -p "$OUT"
sh tools/xnu-boot.sh --boot-args -s \
    --serial-input tools/tests/Y6-kparity-serial.txt \
    --stop-on 'Y6-KPARITY-DONE=42' \
    --secs 600 --out "$OUT" > "$OUT/boot.log" 2>&1
rc=$?
if [ "$rc" -ne 0 ]; then
    echo "Y6 boot: boot failed rc=$rc (see $OUT/boot.log)"
    # Retry once on a flake that never reached BSD root:
    if ! grep -a -q 'BSD root:' "$OUT/serial.log" 2>/dev/null; then
        echo "Y6 boot: flake (no BSD root:), retrying once"
        rm -f "$OUT/serial.log" "$OUT/boot.log"
        sh tools/xnu-boot.sh --boot-args -s \
            --serial-input tools/tests/Y6-kparity-serial.txt \
            --stop-on 'Y6-KPARITY-DONE=42' \
            --secs 600 --out "$OUT" > "$OUT/boot.log" 2>&1
        rc=$?
    fi
fi
echo "Y6 boot: rc=$rc"
exit "$rc"
