#!/bin/bash
# Z7 gate for Y7 leftover 2 (corecrypto HKDF + AES-GCM).  Same probe source
# runs on the host (Apple toolchain) and in the guest (ravyn cross toolchain);
# the Z7CRY lines must match.  One foreground boot under a shared bootslot.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
BUILD=$ROOT/../build
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYS=$BUILD/sysroot
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
OUT=${1:-out/Z7-crypto}
cd "$ROOT" || exit 2
mkdir -p "$OUT"

fail() { echo "Z7-crypto: FAIL $*"; exit 1; }

clang -arch x86_64 -w "$HERE/Z7-cryptoprobe.c" -o "$OUT/crypto-host" || fail "host build"
"$OUT/crypto-host" > "$OUT/host.txt" || fail "host run"

"$TOOLS/clang" -w "$HERE/Z7-cryptoprobe.c" -o "$SYS/usr/local/bin/Z7cryptoprobe" \
    --sysroot="$SDK" -mmacos-version-min=10.15 -L"$SDK/usr/lib" -lSystem || fail "guest build"

# The probe prints Z7CRY-DONE itself; use that as the stop marker so the
# echoed command line cannot match the regex (COMMON 4).
printf '/usr/local/bin/Z7cryptoprobe\n' > "$OUT/serial.txt"

SLOT=""
cleanup() { [ -z "$SLOT" ] || { rm -f "$COORD/$SLOT/owner"; rmdir "$COORD/$SLOT" 2>/dev/null || true; }; }
trap cleanup EXIT HUP INT TERM
until mkdir "$COORD/bootslot.1" 2>/dev/null || mkdir "$COORD/bootslot.2" 2>/dev/null \
      || mkdir "$COORD/bootslot.3" 2>/dev/null; do sleep 20; done
for n in 1 2 3; do [ -f "$COORD/bootslot.$n/owner" ] || { SLOT=bootslot.$n; break; }; done
[ -n "$SLOT" ] || fail "no free bootslot"
echo "Z7 $(date +%s) crypto" > "$COORD/$SLOT/owner"
echo "Z7-crypto: using $SLOT"

tools/xnu-boot.sh --boot-args -s --fast --serial-input "$OUT/serial.txt" \
    --stop-on '^Z7CRY-DONE' --secs 700 --out "$OUT/boot" > "$OUT/run.log" 2>&1
rc=$?
cleanup; SLOT=""
[ "$rc" -eq 0 ] || fail "boot rc=$rc (see $OUT/run.log)"

tr -d '\r' < "$OUT/boot/serial.log" | grep -aE '^Z7CRY' > "$OUT/guest.txt" || fail "no Z7CRY lines"
if diff -u "$OUT/host.txt" "$OUT/guest.txt" > "$OUT/diff.txt"; then
    echo "Z7-crypto: PASS ($(wc -l < "$OUT/host.txt" | tr -d ' ') lines identical host vs guest, $OUT)"
else
    echo "Z7-crypto: DIFF (host vs guest):"; cat "$OUT/diff.txt"; exit 1
fi
