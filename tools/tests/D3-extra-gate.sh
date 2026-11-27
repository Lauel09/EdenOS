#!/bin/bash
# D3 sprint-10 item 2 gate: CCRandomUniform, DES key utilities,
# CCCryptorReset_binary_compatibility and the CCKDFParameters/CCDeriveKey
# family.  One foreground boot proves every vector (407 host lines).
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
BUILD=$ROOT/../build
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYS=$BUILD/sysroot
OUT=${1:-out/D3-extra}
cd "$ROOT" || exit 1

free=$(df -g "$ROOT" | awk 'NR==2{print $4}')
[ "${free:-0}" -ge 10 ] || { echo "D3-extra: FAIL disk $free GB (<10)"; exit 1; }

clang -w -O1 "$HERE/D3-extra-probe.c" -o "$OUT-hostprobe" || {
    echo "D3-extra: FAIL host probe compile"; exit 1; }
"$OUT-hostprobe" > "$OUT-host-live.txt" || {
    echo "D3-extra: FAIL host probe run"; exit 1; }
if ! diff -u "$HERE/D3-extra-probe.host.txt" "$OUT-host-live.txt" > "$OUT-hostdiff.txt"; then
    echo "D3-extra: FAIL committed host output drift:"; head -40 "$OUT-hostdiff.txt"; exit 1
fi
cp "$OUT-host-live.txt" "$OUT-host.txt"

sh "$HERE/X4-build-commoncrypto.sh" > "$OUT-build.log" 2>&1 || {
    echo "D3-extra: FAIL CommonCrypto build (see $OUT-build.log)"; tail -30 "$OUT-build.log"; exit 1; }

"$TOOLS/clang" -w -O1 "$HERE/D3-extra-probe.c" -o "$SYS/usr/local/bin/D3extraprobe" \
    --sysroot="$SDK" -mmacos-version-min=10.15 -L"$SDK/usr/lib" -lSystem || {
    echo "D3-extra: FAIL guest probe compile"; exit 1; }

SLOT=""
cleanup() {
    rm -f "$SYS/usr/local/bin/D3extraprobe"
    [ -z "$SLOT" ] || { rm -f "$COORD/$SLOT/owner"; rmdir "$COORD/$SLOT" 2>/dev/null || true; }
}
trap cleanup EXIT HUP INT TERM
while :; do
    for n in 1 2 3; do
        if mkdir "$COORD/bootslot.$n" 2>/dev/null; then SLOT=bootslot.$n; break 2; fi
    done
    sleep 20
done
printf 'D3 %s %s extra\n' "$$" "$(date +%s)" > "$COORD/$SLOT/owner"
echo "D3-extra: took $SLOT, booting"
rm -rf "$OUT"
sh tools/xnu-boot.sh --boot-args -s --fast \
    --serial-input "$HERE/D3-extra-serial.txt" \
    --stop-on '^D3EXTRA42-DONE' --secs 900 --out "$OUT" > "$OUT-run.log" 2>&1
rc=$?
cleanup; SLOT=""
trap - EXIT HUP INT TERM
[ "$rc" -eq 0 ] || { echo "D3-extra: FAIL boot rc=$rc (see $OUT-run.log)"; exit 1; }
grep -a '^D3EXTRA42-DONE' "$OUT/serial.log" >/dev/null || {
    echo "D3-extra: FAIL no completion marker"; exit 1; }
tr -d '\r' < "$OUT/serial.log" > "$OUT-guest-raw.txt"
grep -aE '^(UNIF|WEAK|PARITY|RESETBC|PBKDF2|DERIVERR|CTR|CTRFIX|HKDF|X963|KDFH|KDFFUZZ|KDFFAIL)' \
    "$OUT-guest-raw.txt" > "$OUT-guest.txt" || {
    echo "D3-extra: FAIL no guest vectors"; exit 1; }
if ! diff -u "$OUT-host.txt" "$OUT-guest.txt" > "$OUT-diff.txt"; then
    echo "D3-EXTRA-GATE: FAIL host/guest mismatch:"; head -80 "$OUT-diff.txt"
    rm -rf "$OUT/root.img" "$OUT/vars.fd" "$OUT/fat" "$OUT/root"; exit 1
fi
echo "D3-EXTRA-GATE: PASS ($(wc -l < "$OUT-guest.txt" | tr -d ' ') host/guest lines byte-identical; $OUT)"
rm -rf "$OUT/root.img" "$OUT/vars.fd" "$OUT/fat" "$OUT/root"
