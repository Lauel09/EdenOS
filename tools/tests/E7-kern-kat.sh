#!/bin/bash
# E7 kernel-side KAT: the kext calls MD5Init/SHA*Init (the kernel libkern/crypto
# KPI, which dispatches through g_crypto_funcs back to this kext) and prints
# known answers at kext load.  Boot in the foreground under a shared slot.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
OUT=${1:-out/E7-kern-kat}
mkdir -p "$OUT"

SLOT=""
cleanup() {
    [ -z "$SLOT" ] || { rm -f "$COORD/$SLOT/owner"; rmdir "$COORD/$SLOT" 2>/dev/null || true; }
}
trap cleanup EXIT HUP INT TERM
until mkdir "$COORD/bootslot.1" 2>/dev/null || mkdir "$COORD/bootslot.2" 2>/dev/null || mkdir "$COORD/bootslot.3" 2>/dev/null; do sleep 20; done
for n in 1 2 3; do [ -e "$COORD/bootslot.$n/owner" ] || { SLOT=bootslot.$n; break; }; done
echo "E7 $(date +%s)" > "$COORD/$SLOT/owner"

cd "$ROOT" || exit 2
tools/xnu-boot.sh --boot-args '-s -e7selftest' --fast --stop-on 'E7KERN-DONE' \
    --secs 600 --out "$OUT/boot" > "$OUT/boot.log" 2>&1
rc=$?
cleanup; SLOT=""
[ "$rc" -eq 0 ] || { echo "E7-kern-kat: FAIL boot rc=$rc (see $OUT/boot.log)"; exit 1; }

tr -d '\r' < "$OUT/boot/serial.log" | grep -aE '^E7KERN' > "$OUT/guest.txt" || {
    echo "E7-kern-kat: FAIL no in-kernel KAT output (see $OUT/boot/serial.log)"; exit 1; }
if diff -u "$HERE/E7-kern.host.txt" "$OUT/guest.txt" > "$OUT/diff.txt"; then
    echo "E7-kern-kat: PASS ($(wc -l < "$HERE/E7-kern.host.txt" | tr -d ' ') KPI checks via g_crypto_funcs)"
    exit 0
fi
echo "E7-kern-kat: FAIL host vs in-kernel KPI:"
grep -E '^[-+][^-+]' "$OUT/diff.txt" | head -20
exit 1
