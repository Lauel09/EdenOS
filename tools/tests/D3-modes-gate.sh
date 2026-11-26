#!/bin/bash
# D3 item 2 gate: host-vs-guest byte-identical CommonCryptor probe for the
# clean-room CFB/CFB8/OFB/CTR-big-endian modes, DES/3DES, RC4, and parameter
# error codes.  All boots foreground; one boot proves every vector.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
BUILD=$ROOT/../build
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYS=$BUILD/sysroot
OUT=${1:-out/D3-modes}
cd "$ROOT" || exit 1

# Disk guard (COMMON section 2).
free=$(df -g "$ROOT" | awk 'NR==2{print $4}')
[ "${free:-0}" -ge 10 ] || { echo "D3-modes: FAIL disk $free GB (<10)"; exit 1; }

# 1. Host ground truth (Apple libSystem CommonCrypto).
clang -w "$HERE/D3-probe.c" -o "$OUT-hostprobe" || {
    echo "D3-modes: FAIL host probe compile"; exit 1; }
"$OUT-hostprobe" > "$OUT-host-raw.txt" || {
    echo "D3-modes: FAIL host probe run"; exit 1; }
grep -aE '^(CFB|OFB|CTR|DES|3DES|RC4|CAST|BF|GCM|ERR)[^/]*/' "$OUT-host-raw.txt" > "$OUT-host.txt" || {
    echo "D3-modes: FAIL no host vectors"; exit 1; }

# 2. Same source against the clean-room dylib in the guest.
"$TOOLS/clang" -w "$HERE/D3-probe.c" -o "$SYS/usr/local/bin/D3probe" \
    --sysroot="$SDK" -mmacos-version-min=10.15 -L"$SDK/usr/lib" -lSystem || {
    echo "D3-modes: FAIL guest probe compile"; exit 1; }
cat > "$HERE/D3-modes-serial.txt" <<'EOF'
/usr/local/bin/D3probe
echo D3PROBE$((6*7))-DONE
EOF

SLOT=""
cleanup() {
    rm -f "$SYS/usr/local/bin/D3probe"
    [ -z "$SLOT" ] || { rm -f "$COORD/$SLOT/owner"; rmdir "$COORD/$SLOT" 2>/dev/null || true; }
}
trap cleanup EXIT HUP INT TERM
while :; do
    for n in 1 2 3; do
        if mkdir "$COORD/bootslot.$n" 2>/dev/null; then SLOT=bootslot.$n; break 2; fi
    done
    sleep 20
done
printf 'D3 %s %s modes\n' "$$" "$(date +%s)" > "$COORD/$SLOT/owner"
echo "D3-modes: took $SLOT, booting"
rm -rf "$OUT"
sh tools/xnu-boot.sh --boot-args -s --fast \
    --serial-input "$HERE/D3-modes-serial.txt" \
    --stop-on '^D3PROBE42-DONE' --secs 900 --out "$OUT" > "$OUT-run.log" 2>&1
rc=$?
cleanup; SLOT=""
trap - EXIT HUP INT TERM
[ "$rc" -eq 0 ] || { echo "D3-modes: FAIL boot rc=$rc (see $OUT-run.log)"; exit 1; }
grep -a '^D3PROBE42-DONE' "$OUT/serial.log" >/dev/null || {
    echo "D3-modes: FAIL no completion marker"; exit 1; }
tr -d '\r' < "$OUT/serial.log" | grep -aE '^(CFB|OFB|CTR|DES|3DES|RC4|CAST|BF|GCM|ERR)[^/]*/' > "$OUT-guest.txt" || {
    echo "D3-modes: FAIL no guest vectors"; exit 1; }
if diff -u "$OUT-host.txt" "$OUT-guest.txt" > "$OUT-diff.txt"; then
    echo "D3-MODES-GATE: PASS ($(wc -l < "$OUT-guest.txt" | tr -d ' ') host/guest lines byte-identical; $OUT)"
else
    echo "D3-MODES-GATE: FAIL host/guest mismatch:"; head -60 "$OUT-diff.txt"
    rm -rf "$OUT/root.img" "$OUT/vars.fd" "$OUT/fat" "$OUT/root"
    exit 1
fi
rm -rf "$OUT/root.img" "$OUT/vars.fd" "$OUT/fat" "$OUT/root"
