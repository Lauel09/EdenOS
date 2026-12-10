#!/bin/bash
# C10 gate: host-vs-guest byte-identical CommonCrypto probe (random, HMAC,
# PBKDF2, AES ECB/CBC/CTR + PKCS#7 + error codes).  All boots foreground.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
BUILD=$ROOT/../build
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYS=$BUILD/sysroot
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
OUT=${1:-out/C10-probe}
cd "$ROOT" || exit 2

# host ground truth
clang -w "$HERE/C10-probe.c" -o "$OUT-hostprobe" || exit 1
"$OUT-hostprobe" > "$OUT-host-raw.txt" || exit 1
grep -aE '^(RAND|HMAC|PBKDF2|CAL|AES|CRYPTOR)/' "$OUT-host-raw.txt" > "$OUT-host.txt" || exit 1
# guest probe
"$TOOLS/clang" -w "$HERE/C10-probe.c" -o "$SYS/usr/local/bin/C10probe" \
    --sysroot="$SDK" -mmacos-version-min=10.15 -L"$SDK/usr/lib" -lSystem || exit 1

# disk check before boot
free=$(df -g "$ROOT/../../" | awk 'NR==2{print $4}')
[ "${free:-0}" -ge 10 ] || { echo "C10-gate: FAIL disk $free GB (<10)"; exit 1; }

SLOT=""
cleanup() {
    [ -z "$SLOT" ] || { rm -f "$COORD/$SLOT/owner"; rmdir "$COORD/$SLOT" 2>/dev/null || true; }
}
trap cleanup EXIT HUP INT TERM
until mkdir "$COORD/bootslot.1" 2>/dev/null || mkdir "$COORD/bootslot.2" 2>/dev/null || mkdir "$COORD/bootslot.3" 2>/dev/null; do sleep 20; done
SLOT=""
for n in 1 2 3; do [ -f "$COORD/bootslot.$n/owner" ] || { SLOT=bootslot.$n; break; }; done
[ -n "$SLOT" ] || { echo "C10-gate: FAIL no free bootslot"; exit 1; }
echo "C10 $(date +%s)" > "$COORD/$SLOT/owner"
rm -rf "$OUT"
tools/xnu-boot.sh --boot-args -s --fast \
    --serial-input "$HERE/C10-probe-serial.txt" \
    --stop-on '^C10PROBE-42-DONE' \
    --secs 600 --out "$OUT" > "$OUT-run.log" 2>&1
rc=$?
cleanup; SLOT=""
echo "C10-gate: boot rc=$rc"
[ "$rc" -eq 0 ] || { echo "C10-gate: FAIL boot (see $OUT-run.log)"; exit 1; }
tr -d '\r' < "$OUT/serial.log" | grep -aE '^(RAND|HMAC|PBKDF2|CAL|AES|CRYPTOR)/' > "$OUT-guest.txt" || {
    echo "C10-gate: FAIL no probe lines in serial log"; exit 1; }
grep -a '^C10PROBE-42-DONE' "$OUT/serial.log" >/dev/null || {
    echo "C10-gate: FAIL no completion marker"; exit 1; }
if diff -u "$OUT-host.txt" "$OUT-guest.txt" > "$OUT-diff.txt"; then
    echo "C10-gate: PASS ($(wc -l < "$OUT-guest.txt" | tr -d ' ') host/guest lines byte-identical; $OUT)"
else
    echo "C10-gate: FAIL host/guest mismatch:"; head -60 "$OUT-diff.txt"; exit 1
fi
