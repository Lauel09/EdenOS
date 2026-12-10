#!/bin/bash
# X4 gate 1: CommonCrypto.  PASS when symaudit loses the CC_SHA256_* gaps
# AND a host-vs-guest X4-ccprobe prints identical digests.
# Run every boot in the FOREGROUND under a shared bootslot lock.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
BUILD=$ROOT/../build
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYS=$BUILD/sysroot
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
OUT=${1:-out/X4-ccprobe}
cd "$ROOT" || exit 2

# --- (a) symaudit: no CC_SHA / CC_MD5 gaps, no cc_* corecrypto gaps ----------
bash tools/tests/w5-symaudit.sh "$SYS" > "$OUT-symaudit.txt" 2>/dev/null || exit 1
if grep -Ei 'CC_SHA|CC_MD5|_cc_clear|_ccdigest_|_ccsha' "$OUT-symaudit.txt"; then
    echo "X4-ccgate: FAIL symaudit still reports CommonCrypto/corecrypto gaps"; exit 1
fi
echo "X4-ccgate: symaudit PASS"

# --- (b) build host probe and guest probe -----------------------------------
clang -w "$HERE/X4-ccprobe.c" -o "$OUT-hostprobe" || exit 1
"$OUT-hostprobe" > "$OUT-host.txt" || exit 1
"$TOOLS/clang" -w "$HERE/X4-ccprobe.c" -o "$SYS/usr/local/bin/X4ccprobe" \
    --sysroot="$SDK" -mmacos-version-min=10.15 -L"$SDK/usr/lib" -lSystem || exit 1

# --- (c) guest boot under a bootslot lock (foreground) ----------------------
SLOT=""
cleanup() {
    [ -z "$SLOT" ] || { rm -f "$COORD/$SLOT/owner"; rmdir "$COORD/$SLOT" 2>/dev/null || true; }
}
trap cleanup EXIT HUP INT TERM
until mkdir "$COORD/bootslot.1" 2>/dev/null || mkdir "$COORD/bootslot.2" 2>/dev/null; do
    sleep 20
done
if [ -f "$COORD/bootslot.1/owner" ] 2>/dev/null; then SLOT=bootslot.2; else SLOT=bootslot.1; fi
echo "X4 $(date +%s)" > "$COORD/$SLOT/owner"

rm -rf "$OUT"
tools/xnu-boot.sh --boot-args -s --fast \
    --serial-input "$HERE/X4-ccprobe-serial.txt" \
    --stop-on '^X4CCPROBE-42-DONE' \
    --secs 600 --out "$OUT" > "$OUT-run.log" 2>&1
boot_rc=$?
cleanup; SLOT=""
echo "X4-ccgate: boot rc=$boot_rc"
[ "$boot_rc" -eq 0 ] || { echo "X4-ccgate: FAIL boot (see $OUT-run.log)"; exit 1; }
grep -a '^X4CCPROBE-42-DONE' "$OUT/serial.log" >/dev/null || {
    echo "X4-ccgate: FAIL no completion marker"; exit 1; }

# --- (d) compare host vs guest digests --------------------------------------
tr -d '\r' < "$OUT/serial.log" \
    | grep -aE '^(MD5|SHA1|SHA224|SHA256|SHA384|SHA512)/(0|3|1m)=' \
    > "$OUT-guest.txt" || exit 1
if diff -u "$OUT-host.txt" "$OUT-guest.txt" > "$OUT-diff.txt"; then
    echo "X4-ccgate: PASS (18 digests identical host vs guest; symaudit clean)"
else
    echo "X4-ccgate: FAIL host/guest digest mismatch:"; cat "$OUT-diff.txt"; exit 1
fi
