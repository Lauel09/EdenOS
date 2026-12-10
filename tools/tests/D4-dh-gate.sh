#!/bin/bash
# D4 step 3b gate: RFC 3526 group 5 DH shared secret matches the host-derived
# vector (Apple's host tbd does not export the group constants, so the expected
# value was computed on the host Mac from the public RFC 3526 prime with
# independent big-integer arithmetic).
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
BUILD=$ROOT/../build
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYS=$BUILD/sysroot
OUT=${1:-out/D4-dh}
cd "$ROOT" || exit 1
cp "$HERE/D4-dh-probe.host.txt" "$OUT-host.txt"
sh "$HERE/X4-build-commoncrypto.sh" > "$OUT-build.log" 2>&1 || {
    echo "D4-dh: FAIL build (see $OUT-build.log)"; tail -30 "$OUT-build.log"; exit 1; }
"$TOOLS/clang" -w -O1 -I "$HERE" "$HERE/D4-dh-probe.c" -o "$SYS/usr/local/bin/D4dhprobe" \
    --sysroot="$SDK" -mmacos-version-min=10.15 -L"$SDK/usr/lib" -lSystem || {
    echo "D4-dh: FAIL guest probe compile"; exit 1; }
SLOT=""
cleanup() {
    rm -f "$SYS/usr/local/bin/D4dhprobe"
    [ -z "$SLOT" ] || { rm -f "$COORD/$SLOT/owner"; rmdir "$COORD/$SLOT" 2>/dev/null || true; }
}
trap cleanup EXIT HUP INT TERM
while :; do
    for n in 1 2 3; do
        if mkdir "$COORD/bootslot.$n" 2>/dev/null; then SLOT=bootslot.$n; break 2; fi
    done
    sleep 20
done
printf 'D4 %s %s dh\n' "$$" "$(date +%s)" > "$COORD/$SLOT/owner"
echo "D4-dh: took $SLOT, booting"
rm -rf "$OUT"
sh tools/xnu-boot.sh --boot-args -s --fast \
    --serial-input "$HERE/D4-dh-serial.txt" \
    --stop-on '^D4DH42-DONE' --secs 900 --out "$OUT" > "$OUT-run.log" 2>&1
rc=$?
cleanup; SLOT=""; trap - EXIT HUP INT TERM
[ "$rc" -eq 0 ] || { echo "D4-dh: FAIL boot rc=$rc (see $OUT-run.log)"; exit 1; }
grep -a '^D4DH42-DONE' "$OUT/serial.log" >/dev/null || {
    echo "D4-dh: FAIL no completion marker"; exit 1; }
tr -d '\r' < "$OUT/serial.log" > "$OUT-guest-raw.txt"
grep -aE '^(CREATE|SHARED)' "$OUT-guest-raw.txt" > "$OUT-guest.txt" || {
    echo "D4-dh: FAIL no guest vectors"; exit 1; }
if ! diff -u "$OUT-host.txt" "$OUT-guest.txt" > "$OUT-diff.txt"; then
    echo "D4-DH-GATE: FAIL host/guest mismatch:"; head -30 "$OUT-diff.txt"
    rm -rf "$OUT/root.img" "$OUT/vars.fd" "$OUT/fat" "$OUT/root"; exit 1
fi
echo "D4-DH-GATE: PASS ($(wc -l < "$OUT-guest.txt" | tr -d ' ') lines, RFC 3526 group 5; $OUT)"
rm -rf "$OUT/root.img" "$OUT/vars.fd" "$OUT/fat" "$OUT/root"
