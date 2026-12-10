#!/bin/bash
# D4 step 2 gate: EC P-256 import/export, ECDSA (DER signatures) and ECDH.
# Host output from Apple's libcommonCrypto is committed beside the probe.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
BUILD=$ROOT/../build
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYS=$BUILD/sysroot
OUT=${1:-out/D4-ec}
cd "$ROOT" || exit 1
free=$(df -g "$ROOT" | awk 'NR==2{print $4}')
[ "${free:-0}" -ge 10 ] || { echo "D4-ec: FAIL disk $free GB (<10)"; exit 1; }

clang -w -O1 -I "$HERE" "$HERE/D4-ec-probe.c" -o "$OUT-hostprobe" || {
    echo "D4-ec: FAIL host probe compile"; exit 1; }
timeout 300 "$OUT-hostprobe" > "$OUT-host-live-raw.txt" || {
    echo "D4-ec: FAIL host probe run"; exit 1; }
# XGUEST* lines carry randomly generated material for the reverse-direction
# check and are deliberately excluded from the committed host output.
grep -av '^XGUEST' "$OUT-host-live-raw.txt" > "$OUT-host-live.txt"
if ! diff -u "$HERE/D4-ec-probe.host.txt" "$OUT-host-live.txt" > "$OUT-hostdiff.txt"; then
    echo "D4-ec: FAIL committed host output drift:"; head -40 "$OUT-hostdiff.txt"; exit 1
fi
cp "$OUT-host-live.txt" "$OUT-host.txt"

sh "$HERE/X4-build-commoncrypto.sh" > "$OUT-build.log" 2>&1 || {
    echo "D4-ec: FAIL CommonCrypto build (see $OUT-build.log)"; tail -30 "$OUT-build.log"; exit 1; }
"$TOOLS/clang" -w -O1 -I "$HERE" "$HERE/D4-ec-probe.c" -o "$SYS/usr/local/bin/D4ecprobe" \
    --sysroot="$SDK" -mmacos-version-min=10.15 -L"$SDK/usr/lib" -lSystem || {
    echo "D4-ec: FAIL guest probe compile"; exit 1; }

SLOT=""
cleanup() {
    rm -f "$SYS/usr/local/bin/D4ecprobe"
    [ -z "$SLOT" ] || { rm -f "$COORD/$SLOT/owner"; rmdir "$COORD/$SLOT" 2>/dev/null || true; }
}
trap cleanup EXIT HUP INT TERM
while :; do
    for n in 1 2 3; do
        if mkdir "$COORD/bootslot.$n" 2>/dev/null; then SLOT=bootslot.$n; break 2; fi
    done
    sleep 20
done
printf 'D4 %s %s ec\n' "$$" "$(date +%s)" > "$COORD/$SLOT/owner"
echo "D4-ec: took $SLOT, booting"
rm -rf "$OUT"
sh tools/xnu-boot.sh --boot-args -s --fast \
    --serial-input "$HERE/D4-ec-serial.txt" \
    --stop-on '^D4EC42-DONE' --secs 900 --out "$OUT" > "$OUT-run.log" 2>&1
rc=$?
cleanup; SLOT=""
trap - EXIT HUP INT TERM
[ "$rc" -eq 0 ] || { echo "D4-ec: FAIL boot rc=$rc (see $OUT-run.log)"; exit 1; }
grep -a '^D4EC42-DONE' "$OUT/serial.log" >/dev/null || {
    echo "D4-ec: FAIL no completion marker"; exit 1; }
tr -d '\r' < "$OUT/serial.log" > "$OUT-guest-raw.txt"
grep -aE '^(IMPORT_A|EXPORT_A|VERIFY_HOST|IMPORT_B|GENPAIR|SIGN_SELF|ECDH_AGREE|PUBFROM|COMPONENTS|CREATE_FROM_DATA|VERIFYFUZZ|IMPORT_PRIV|ECDH|GEN_SIGNVERIFY)([0-9]+)? ' \
    "$OUT-guest-raw.txt" > "$OUT-guest.txt" || {
    echo "D4-ec: FAIL no guest vectors"; exit 1; }
if ! diff -u "$OUT-host.txt" "$OUT-guest.txt" > "$OUT-diff.txt"; then
    echo "D4-EC-GATE: FAIL host/guest mismatch:"; head -60 "$OUT-diff.txt"
    rm -rf "$OUT/root.img" "$OUT/vars.fd" "$OUT/fat" "$OUT/root"; exit 1
fi
# Other direction: Apple CommonCrypto must verify signatures made by the guest.
clang -w -O1 "$HERE/D4-ec-big-verify.c" -o "$OUT-hostverify" || {
    echo "D4-ec: FAIL host verifier compile"; exit 1; }
python3 - "$OUT-guest-raw.txt" "$OUT" <<'PY' || { echo "D4-ec: FAIL guest material extraction"; exit 1; }
import sys
raw = open(sys.argv[1], 'rb').read().decode('latin1').replace('\r', '')
out = sys.argv[2]
for bits in (384, 521):
    for kind in ('PUB', 'SIG'):
        for line in raw.splitlines():
            if line.startswith('XGUEST%s%d ' % (kind, bits)):
                open('%s-guest%s%d.bin' % (out, kind, bits), 'wb').write(
                    bytes.fromhex(line.split()[1]))
                break
        else:
            sys.exit('missing XGUEST%s%d' % (kind, bits))
PY
for bits in 384 521; do
    "$OUT-hostverify" "$bits" "$OUT-guestPUB$bits.bin" "$OUT-guestSIG$bits.bin" \
        >> "$OUT-hostverify.txt" || { echo "D4-ec: FAIL host verify run $bits"; exit 1; }
    grep -aE "^HOSTVERIFY$bits 0 1$" "$OUT-hostverify.txt" >/dev/null || {
        echo "D4-EC-GATE: FAIL Apple did not verify guest P-$bits signature:"; tail -4 "$OUT-hostverify.txt"
        exit 1; }
done
echo "D4-EC-GATE: PASS ($(wc -l < "$OUT-guest.txt" | tr -d ' ') host/guest lines byte-identical; P-256/384/521 cross-verified both ways and ECDH; 500 verify fuzz cases; $OUT)"
rm -rf "$OUT/root.img" "$OUT/vars.fd" "$OUT/fat" "$OUT/root"
