#!/bin/sh
# Z6 items 2-4 gate: compile probes for host and guest, boot once, compare.
# Usage: Z6-gate.sh [out-dir]
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT" || exit 1
BUILD=${BUILD:-$ROOT/../build}
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYSROOT=$BUILD/sysroot
OUT=${1:-out/Z6-gate}
HOSTDIR=$OUT.host
mkdir -p "$OUT" "$HOSTDIR"

echo "Z6-gate: compiling host probes"
for p in fifo kqueue signal sysctl2; do
    clang -O0 -o "$HOSTDIR/z6$p" "tools/tests/Z6-$p.c"
    "$HOSTDIR/z6$p" > "$HOSTDIR/$p.txt"
done

echo "Z6-gate: compiling guest probes into sysroot"
for p in fifo kqueue signal sysctl2; do
    "$TOOLS/clang" -O0 -mmacos-version-min=10.15 --sysroot="$SDK" \
        -o "$SYSROOT/usr/local/bin/z6$p" "tools/tests/Z6-$p.c"
    chmod 755 "$SYSROOT/usr/local/bin/z6$p"
done

echo "Z6-gate: booting guest"
sh tools/tests/Z6-boot.sh "$OUT"

python3 tools/tests/Z6-gate.py "$OUT/serial.log" \
    "$HOSTDIR/fifo.txt" "$HOSTDIR/kqueue.txt" "$HOSTDIR/signal.txt" || exit 1
python3 tools/tests/Z6-sysctl2-gate.py "$OUT/serial.log" "$HOSTDIR/sysctl2.txt"
