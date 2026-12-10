#!/bin/bash
# D4 step 1 gate: RSA private + public against Apple CommonCrypto.  The host
# probe output is committed beside this script; the guest output must match it
# line for line.  2000 public Crypt cases and 2000 deterministic PKCS1v15
# signature cases are fuzzed with a fixed PRNG; host-signed data is verified in
# the guest, and guest signatures are byte-identical to the host's.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
BUILD=$ROOT/../build
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYS=$BUILD/sysroot
OUT=${1:-out/D4-rsa}
cd "$ROOT" || exit 1

free=$(df -g "$ROOT" | awk 'NR==2{print $4}')
[ "${free:-0}" -ge 10 ] || { echo "D4-rsa: FAIL disk $free GB (<10)"; exit 1; }

# Host side: ground truth is Apple's libcommonCrypto on this Mac.
clang -w -O1 -I "$HERE" "$HERE/D4-rsa-probe.c" -o "$OUT-hostprobe" || {
    echo "D4-rsa: FAIL host probe compile"; exit 1; }
timeout 600 "$OUT-hostprobe" > "$OUT-host-live.txt" || {
    echo "D4-rsa: FAIL host probe run"; exit 1; }
if ! diff -u "$HERE/D4-rsa-probe.host.txt" "$OUT-host-live.txt" > "$OUT-hostdiff.txt"; then
    echo "D4-rsa: FAIL committed host output drift:"; head -40 "$OUT-hostdiff.txt"; exit 1
fi
cp "$OUT-host-live.txt" "$OUT-host.txt"

sh "$HERE/X4-build-commoncrypto.sh" > "$OUT-build.log" 2>&1 || {
    echo "D4-rsa: FAIL CommonCrypto build (see $OUT-build.log)"; tail -30 "$OUT-build.log"; exit 1; }

"$TOOLS/clang" -w -O1 -I "$HERE" "$HERE/D4-rsa-probe.c" -o "$SYS/usr/local/bin/D4rsaprobe" \
    --sysroot="$SDK" -mmacos-version-min=10.15 -L"$SDK/usr/lib" -lSystem || {
    echo "D4-rsa: FAIL guest probe compile"; exit 1; }

SLOT=""
cleanup() {
    rm -f "$SYS/usr/local/bin/D4rsaprobe"
    [ -z "$SLOT" ] || { rm -f "$COORD/$SLOT/owner"; rmdir "$COORD/$SLOT" 2>/dev/null || true; }
}
trap cleanup EXIT HUP INT TERM
while :; do
    for n in 1 2 3; do
        if mkdir "$COORD/bootslot.$n" 2>/dev/null; then SLOT=bootslot.$n; break 2; fi
    done
    sleep 20
done
printf 'D4 %s %s rsa\n' "$$" "$(date +%s)" > "$COORD/$SLOT/owner"
echo "D4-rsa: took $SLOT, booting"
rm -rf "$OUT"
sh tools/xnu-boot.sh --boot-args -s --fast \
    --serial-input "$HERE/D4-rsa-serial.txt" \
    --stop-on '^D4RSA42-DONE' --secs 1500 --out "$OUT" > "$OUT-run.log" 2>&1
rc=$?
cleanup; SLOT=""
trap - EXIT HUP INT TERM
[ "$rc" -eq 0 ] || { echo "D4-rsa: FAIL boot rc=$rc (see $OUT-run.log)"; exit 1; }
grep -a '^D4RSA42-DONE' "$OUT/serial.log" >/dev/null || {
    echo "D4-rsa: FAIL no completion marker"; exit 1; }
tr -d '\r' < "$OUT/serial.log" > "$OUT-guest-raw.txt"
grep -aE '^(IMPORT_PRIV|COMPS|EXPORT_PRIV|PUBFROM|EXPORT_PUB|SIGN_PKCS1|VERIFY_HOST_PKCS1|VERIFY_SELF_PKCS1|SIGN_PSS|VERIFY_HOST_PSS|DECRYPT_PKCS1|DECRYPT_OAEP|ENCRYPT_LONG|CREATE_PRIV|SIGN_CFD|GENPAIR|GEN_SIGNVERIFY|CRYPTF|SIGNF)' \
    "$OUT-guest-raw.txt" > "$OUT-guest.txt" || {
    echo "D4-rsa: FAIL no guest vectors"; exit 1; }
if ! diff -u "$OUT-host.txt" "$OUT-guest.txt" > "$OUT-diff.txt"; then
    echo "D4-RSA-GATE: FAIL host/guest mismatch:"; head -60 "$OUT-diff.txt"
    rm -rf "$OUT/root.img" "$OUT/vars.fd" "$OUT/fat" "$OUT/root"; exit 1
fi
echo "D4-RSA-GATE: PASS ($(wc -l < "$OUT-guest.txt" | tr -d ' ') host/guest lines byte-identical; 2500 fuzz cases; $OUT)"
rm -rf "$OUT/root.img" "$OUT/vars.fd" "$OUT/fat" "$OUT/root"
