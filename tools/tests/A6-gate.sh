#!/bin/sh
# A6 combined gate: FIFO on the merged tree (item 1), syscalls 538/539
# (item 2) and extended kqueue flags (item 3).  One boot proves all three.
# Usage: A6-gate.sh [out-dir]
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT" || exit 1
BUILD=${BUILD:-$ROOT/../build}
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYSROOT=$BUILD/sysroot
OUT=${1:-out/A6-final}
HOSTDIR=$OUT.host
mkdir -p "$OUT" "$HOSTDIR"

echo "A6-gate: compiling host probes"
clang -O0 -o "$HOSTDIR/a6fifo" tools/tests/Z6-fifo.c
clang -O0 -o "$HOSTDIR/a6kqueue" tools/tests/A6-kqueue.c
clang -O0 -o "$HOSTDIR/a6taskport" tools/tests/A6-taskport.c
"$HOSTDIR/a6fifo" > "$HOSTDIR/fifo.txt"
"$HOSTDIR/a6kqueue" > "$HOSTDIR/kqueue.txt"

echo "A6-gate: staging guest probes"
for p in fifo:A6-fifo kqueue:A6-kqueue taskport:A6-taskport; do
    name=${p%%:*}; src=${p#*:}
    "$TOOLS/clang" -O0 -mmacos-version-min=10.15 --sysroot="$SDK" \
        -o "$SYSROOT/usr/local/bin/a6$name" "tools/tests/$src.c"
    chmod 755 "$SYSROOT/usr/local/bin/a6$name"
done

echo "A6-gate: clean hfs objdir rebuild (stale-object pitfall check)"
OBJROOT=$BUILD$ROOT/Kernel/Extensions/hfs
if [ -d "$OBJROOT" ]; then
    find "$OBJROOT" -name '*.o' -delete
    echo "A6-gate: deleted stale *.o under $OBJROOT"
else
    echo "A6-gate: no prior hfs objdir at $OBJROOT (clean)"
fi
sh tools/tests/Z6-build-hfs.sh > "$OUT/hfs-build.log" 2>&1 || {
    echo "A6-gate: hfs rebuild FAILED (see $OUT/hfs-build.log)" >&2; exit 1; }
KEXT=$ROOT/Kernel/Extensions/hfs/hfs.kext/Contents/MacOS/hfs
if nm -gU "$KEXT" | grep -q '_hfs_fifoop_opv_desc'; then
    echo "A6-gate: FIFO-in-hfs.kext PASS ($(nm -gU "$KEXT" | grep -c fifo) fifo symbols)"
else
    echo "A6-gate: FIFO-in-hfs.kext FAIL (no fifo symbols in $KEXT)" >&2; exit 1
fi

echo "A6-gate: booting guest"
sh tools/tests/A6-boot.sh "$OUT"

python3 tools/tests/A6-gate.py "$OUT/serial.log" \
    "$HOSTDIR/fifo.txt" "$HOSTDIR/kqueue.txt"
