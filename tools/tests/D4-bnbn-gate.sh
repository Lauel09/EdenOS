#!/bin/bash
# D4 step 3 gate (BigNum half): host-vs-guest CCBigNum* vectors.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
BUILD=$ROOT/../build
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYS=$BUILD/sysroot
OUT=${1:-out/D4-bnbn}
cd "$ROOT" || exit 1
free=$(df -g "$ROOT" | awk 'NR==2{print $4}')
[ "${free:-0}" -ge 10 ] || { echo "D4-bnbn: FAIL disk $free GB (<10)"; exit 1; }
clang -w -O1 -I "$HERE" "$HERE/D4-bnbn-probe.c" -o "$OUT-hostprobe" || {
    echo "D4-bnbn: FAIL host probe compile"; exit 1; }
timeout 300 "$OUT-hostprobe" > "$OUT-host-live.txt" || {
    echo "D4-bnbn: FAIL host probe run"; exit 1; }
if ! diff -u "$HERE/D4-bnbn-probe.host.txt" "$OUT-host-live.txt" > "$OUT-hostdiff.txt"; then
    echo "D4-bnbn: FAIL committed host output drift:"; head -30 "$OUT-hostdiff.txt"; exit 1
fi
cp "$OUT-host-live.txt" "$OUT-host.txt"
sh "$HERE/X4-build-commoncrypto.sh" > "$OUT-build.log" 2>&1 || {
    echo "D4-bnbn: FAIL build (see $OUT-build.log)"; tail -30 "$OUT-build.log"; exit 1; }
"$TOOLS/clang" -w -O1 -I "$HERE" "$HERE/D4-bnbn-probe.c" -o "$SYS/usr/local/bin/D4bnbnprobe" \
    --sysroot="$SDK" -mmacos-version-min=10.15 -L"$SDK/usr/lib" -lSystem || {
    echo "D4-bnbn: FAIL guest probe compile"; exit 1; }
SLOT=""
cleanup() {
    rm -f "$SYS/usr/local/bin/D4bnbnprobe"
    [ -z "$SLOT" ] || { rm -f "$COORD/$SLOT/owner"; rmdir "$COORD/$SLOT" 2>/dev/null || true; }
}
trap cleanup EXIT HUP INT TERM
while :; do
    for n in 1 2 3; do
        if mkdir "$COORD/bootslot.$n" 2>/dev/null; then SLOT=bootslot.$n; break 2; fi
    done
    sleep 20
done
printf 'D4 %s %s bnbn\n' "$$" "$(date +%s)" > "$COORD/$SLOT/owner"
echo "D4-bnbn: took $SLOT, booting"
rm -rf "$OUT"
sh tools/xnu-boot.sh --boot-args -s --fast \
    --serial-input "$HERE/D4-bnbn-serial.txt" \
    --stop-on '^D4BN42-DONE' --secs 900 --out "$OUT" > "$OUT-run.log" 2>&1
rc=$?
cleanup; SLOT=""; trap - EXIT HUP INT TERM
[ "$rc" -eq 0 ] || { echo "D4-bnbn: FAIL boot rc=$rc (see $OUT-run.log)"; exit 1; }
grep -a '^D4BN42-DONE' "$OUT/serial.log" >/dev/null || {
    echo "D4-bnbn: FAIL no completion marker"; exit 1; }
tr -d '\r' < "$OUT/serial.log" > "$OUT-guest-raw.txt"
grep -aE '^(FROMHEX|COUNTS|DEC|ZERO|SETI|ADD|SUB|MUL|DIVQ|DIVR|MOD|MODEXP|PRIME)' \
    "$OUT-guest-raw.txt" > "$OUT-guest.txt" || {
    echo "D4-bnbn: FAIL no guest vectors"; exit 1; }
if ! diff -u "$OUT-host.txt" "$OUT-guest.txt" > "$OUT-diff.txt"; then
    echo "D4-BNBN-GATE: FAIL host/guest mismatch:"; head -40 "$OUT-diff.txt"
    rm -rf "$OUT/root.img" "$OUT/vars.fd" "$OUT/fat" "$OUT/root"; exit 1
fi
echo "D4-BNBN-GATE: PASS ($(wc -l < "$OUT-guest.txt" | tr -d ' ') host/guest lines byte-identical; $OUT)"
rm -rf "$OUT/root.img" "$OUT/vars.fd" "$OUT/fat" "$OUT/root"
