#!/bin/bash
# X4 gate 2: loopback networking.  PASS when a host-vs-guest X4-netprobe
# prints identical HOSTNAME/LO0/GETADDRINFO/TCPECHO/UDPROUNDTRIP lines.
# Run every boot in the FOREGROUND under a shared bootslot lock.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
BUILD=$ROOT/../build
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYS=$BUILD/sysroot
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
OUT=${1:-out/X4-netprobe}
cd "$ROOT" || exit 2

clang -w "$HERE/X4-netprobe.c" -o "$OUT-hostprobe" || exit 1
"$OUT-hostprobe" > "$OUT-host.txt" || exit 1
"$TOOLS/clang" -w "$HERE/X4-netprobe.c" -o "$SYS/usr/local/bin/X4netprobe" \
    --sysroot="$SDK" -mmacos-version-min=10.15 -L"$SDK/usr/lib" -lSystem || exit 1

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
    --serial-input "$HERE/X4-netprobe-serial.txt" \
    --stop-on '^X4NETPROBE-42-DONE' \
    --secs 600 --out "$OUT" > "$OUT-run.log" 2>&1
boot_rc=$?
cleanup; SLOT=""
echo "X4-netgate: boot rc=$boot_rc"
[ "$boot_rc" -eq 0 ] || { echo "X4-netgate: FAIL boot (see $OUT-run.log)"; exit 1; }
grep -a '^X4NETPROBE-42-DONE' "$OUT/serial.log" >/dev/null || {
    echo "X4-netgate: FAIL no completion marker"; exit 1; }

tr -d '\r' < "$OUT/serial.log" \
    | grep -aE '^(HOSTNAME|LO0|GETADDRINFO|TCPECHO|UDPROUNDTRIP)=' \
    > "$OUT-guest.txt" || exit 1
if diff -u "$OUT-host.txt" "$OUT-guest.txt" > "$OUT-diff.txt"; then
    echo "X4-netgate: PASS (loopback TCP/UDP + getaddrinfo + gethostname identical)"
else
    echo "X4-netgate: FAIL host/guest mismatch:"; cat "$OUT-diff.txt"; exit 1
fi
