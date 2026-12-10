#!/bin/bash
# D3 sprint-10 item 1 gate: CCHmac SPI (Create/Clone/Destroy/OneShot/OutputSize)
# and legacy CC_RC4/CC_RC4_set_key.  Host ground truth for the HMAC side is this
# Mac's Apple libcommonCrypto; RC4 is absent from this host's exports, so its
# vectors/chunked fuzz are checked against the reference RC4 in the same probe
# (REF/RCREF lines) on both sides.  One foreground boot proves every check.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
BUILD=$ROOT/../build
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYS=$BUILD/sysroot
OUT=${1:-out/D3-hmac}
cd "$ROOT" || exit 1

free=$(df -g "$ROOT" | awk 'NR==2{print $4}')
[ "${free:-0}" -ge 10 ] || { echo "D3-hmac: FAIL disk $free GB (<10)"; exit 1; }

# 1. Host probe (must match the committed host output before we trust it).
clang -w -O1 "$HERE/D3-hmac-probe.c" -o "$OUT-hostprobe" || {
    echo "D3-hmac: FAIL host probe compile"; exit 1; }
"$OUT-hostprobe" > "$OUT-host-live.txt" || {
    echo "D3-hmac: FAIL host probe run"; exit 1; }
if ! diff -u "$HERE/D3-hmac-probe.host.txt" "$OUT-host-live.txt" > "$OUT-hostdiff.txt"; then
    echo "D3-hmac: FAIL committed host output drift:"; head -40 "$OUT-hostdiff.txt"; exit 1
fi
# Lines compared host-vs-guest: everything except the host-only marker and the
# guest-only RC4 implementation lines.
FILTER='^(OUT|ONE|EMPTY|LONGKEY|OUTREF|CLONE|CLONEMATCH|FUZZ|FUZZBAD|REF|RCREF) '
grep -aE "$FILTER" "$OUT-host-live.txt" > "$OUT-host.txt" || {
    echo "D3-hmac: FAIL no host vectors"; exit 1; }

# 2. Build the clean-room dylib + relink libSystem.B in the PRIVATE build dir.
sh "$HERE/X4-build-commoncrypto.sh" > "$OUT-build.log" 2>&1 || {
    echo "D3-hmac: FAIL CommonCrypto build (see $OUT-build.log)"; tail -30 "$OUT-build.log"; exit 1; }

# 3. Compile the same probe for the guest.
"$TOOLS/clang" -w -O1 "$HERE/D3-hmac-probe.c" -o "$SYS/usr/local/bin/D3hmacprobe" \
    --sysroot="$SDK" -mmacos-version-min=10.15 -L"$SDK/usr/lib" -lSystem || {
    echo "D3-hmac: FAIL guest probe compile"; exit 1; }

SLOT=""
cleanup() {
    rm -f "$SYS/usr/local/bin/D3hmacprobe"
    [ -z "$SLOT" ] || { rm -f "$COORD/$SLOT/owner"; rmdir "$COORD/$SLOT" 2>/dev/null || true; }
}
trap cleanup EXIT HUP INT TERM
while :; do
    for n in 1 2 3; do
        if mkdir "$COORD/bootslot.$n" 2>/dev/null; then SLOT=bootslot.$n; break 2; fi
    done
    sleep 20
done
printf 'D3 %s %s hmac\n' "$$" "$(date +%s)" > "$COORD/$SLOT/owner"
echo "D3-hmac: took $SLOT, booting"
rm -rf "$OUT"
sh tools/xnu-boot.sh --boot-args -s --fast \
    --serial-input "$HERE/D3-hmac-serial.txt" \
    --stop-on '^D3HMAC42-DONE' --secs 900 --out "$OUT" > "$OUT-run.log" 2>&1
rc=$?
cleanup; SLOT=""
trap - EXIT HUP INT TERM
[ "$rc" -eq 0 ] || { echo "D3-hmac: FAIL boot rc=$rc (see $OUT-run.log)"; exit 1; }
grep -a '^D3HMAC42-DONE' "$OUT/serial.log" >/dev/null || {
    echo "D3-hmac: FAIL no completion marker"; exit 1; }
tr -d '\r' < "$OUT/serial.log" > "$OUT-guest-raw.txt"
grep -aE "$FILTER" "$OUT-guest-raw.txt" > "$OUT-guest.txt" || {
    echo "D3-hmac: FAIL no guest vectors"; exit 1; }

# 4. Per-check host/guest parity (never compare totals).
if ! diff -u "$OUT-host.txt" "$OUT-guest.txt" > "$OUT-diff.txt"; then
    echo "D3-HMAC-GATE: FAIL host/guest mismatch:"; head -60 "$OUT-diff.txt"
    rm -rf "$OUT/root.img" "$OUT/vars.fd" "$OUT/fat" "$OUT/root"; exit 1
fi

# 5. RC4 guest results must equal the reference RC4 (KATs and chunked fuzz).
awk '/^REF /{ref[$2]=$3} /^RC4 /{if(ref[$2]!=$3){print "MISMATCH KAT " $2; bad=1}}
     /^RCREF /{ref[$2]=$4} /^RC4F /{if(ref[$2]!=$4){print "MISMATCH FUZZ " $2; bad=1}}
     END{if(!bad) print "RC4-REF-OK"}' "$OUT-guest-raw.txt" > "$OUT-rc4.txt"
grep -q '^RC4-REF-OK$' "$OUT-rc4.txt" || {
    echo "D3-HMAC-GATE: FAIL RC4 reference mismatch:"; cat "$OUT-rc4.txt"
    rm -rf "$OUT/root.img" "$OUT/vars.fd" "$OUT/fat" "$OUT/root"; exit 1
}
grep -aE '^(KAT1|KAT2|KAT3|RC4F)' "$OUT-guest-raw.txt" >/dev/null || {
    echo "D3-HMAC-GATE: FAIL guest RC4 lines missing"; exit 1; }
nref=$(grep -ac '^REF ' "$OUT-guest-raw.txt")
nrc4=$(grep -ac '^RC4 ' "$OUT-guest-raw.txt")
printf 'RC4 lines: %s KATs + %s fuzz\n' "$nrc4" "$(grep -ac '^RC4F ' "$OUT-guest-raw.txt")"
[ "$nref" -eq "$nrc4" ] || { echo "D3-HMAC-GATE: FAIL RC4 line count"; exit 1; }

echo "D3-HMAC-GATE: PASS ($(wc -l < "$OUT-guest.txt" | tr -d ' ') host/guest lines byte-identical; $OUT)"
rm -rf "$OUT/root.img" "$OUT/vars.fd" "$OUT/fat" "$OUT/root"
