#!/bin/bash
# Z7 gate: xpc_dictionary_{get,set}_data host/guest parity.  Same probe source
# built with Apple's toolchain and the ravyn cross toolchain; one foreground
# boot under a shared bootslot.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
BUILD=$ROOT/../build
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYS=$BUILD/sysroot
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
OUT=${1:-out/Z7-xpc}
cd "$ROOT" || exit 2
mkdir -p "$OUT"
fail() { echo "Z7-xpc: FAIL $*"; exit 1; }

clang -arch x86_64 -w "$HERE/Z7-xpcprobe.c" -o "$OUT/xpc-host" || fail "host build"
"$OUT/xpc-host" > "$OUT/host.txt" || fail "host run"
"$TOOLS/clang" -w "$HERE/Z7-xpcprobe.c" -o "$SYS/usr/local/bin/Z7xpcprobe" \
    --sysroot="$SDK" -mmacos-version-min=10.15 -L"$SDK/usr/lib" -lSystem || fail "guest build"
printf '/usr/local/bin/Z7xpcprobe\n' > "$OUT/serial.txt"

SLOT=""
cleanup() { [ -z "$SLOT" ] || { rm -f "$COORD/$SLOT/owner"; rmdir "$COORD/$SLOT" 2>/dev/null || true; }; }
trap cleanup EXIT HUP INT TERM
until mkdir "$COORD/bootslot.1" 2>/dev/null || mkdir "$COORD/bootslot.2" 2>/dev/null \
      || mkdir "$COORD/bootslot.3" 2>/dev/null; do sleep 20; done
for n in 1 2 3; do [ -f "$COORD/bootslot.$n/owner" ] || { SLOT=bootslot.$n; break; }; done
[ -n "$SLOT" ] || fail "no free bootslot"
echo "Z7 $(date +%s) xpc" > "$COORD/$SLOT/owner"
tools/xnu-boot.sh --boot-args -s --fast --serial-input "$OUT/serial.txt" \
    --stop-on '^Z7XPC-DONE' --secs 700 --out "$OUT/boot" > "$OUT/run.log" 2>&1
rc=$?
cleanup; SLOT=""
[ "$rc" -eq 0 ] || fail "boot rc=$rc"
tr -d '\r' < "$OUT/boot/serial.log" | grep -aE '^Z7XPC' > "$OUT/guest.txt" || fail "no Z7XPC lines"
if diff -u "$OUT/host.txt" "$OUT/guest.txt" > "$OUT/diff.txt"; then
    echo "Z7-xpc: PASS ($(wc -l < "$OUT/host.txt" | tr -d ' ') lines identical host vs guest, $OUT)"
else
    echo "Z7-xpc: DIFF:"; cat "$OUT/diff.txt"; exit 1
fi
