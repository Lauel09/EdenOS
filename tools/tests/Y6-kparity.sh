#!/bin/sh
# Y6 item 5: one-boot kernel-parity gate.
#
# Builds tools/tests/Y6-{sysctl,libproc,limits,time}.c for the macOS host and
# the ravynOS guest, boots once, and prints one table comparing host vs guest.
# Arch/RAM/CPU/launchd-dependent values are recorded as INFO, not compared:
# the host is arm64/16 GB/10 CPU+launchd, the guest is x86_64/2 GB/1 CPU.
#
# Gates (Y6.md): sysctl exist+type parity; libproc sizes+sanity; Apple-fixed
# limits/defaults; mach_absolute_time vs CLOCK_MONOTONIC agreement.
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT" || exit 1
BUILD=${BUILD:-$ROOT/../build}
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYSROOT=$BUILD/sysroot
OUT=${1:-out/Y6-kparity}
HOSTDIR=$OUT.host
mkdir -p "$OUT" "$HOSTDIR"

echo "Y6-kparity: compiling host probes"
for p in sysctl libproc limits time; do
    clang -O0 -o "$HOSTDIR/y6$p" "tools/tests/Y6-$p.c" || {
        echo "Y6-kparity FAIL: host build of $p"; exit 1; }
    "$HOSTDIR/y6$p" > "$HOSTDIR/$p.txt"
done
cat "$HOSTDIR/sysctl.txt" "$HOSTDIR/libproc.txt" "$HOSTDIR/limits.txt" "$HOSTDIR/time.txt" > "$HOSTDIR/all.txt"

echo "Y6-kparity: compiling guest probes into sysroot"
for p in sysctl libproc limits time; do
    "$TOOLS/clang" -O0 -mmacos-version-min=10.15 --sysroot="$SDK" \
        -o "$SYSROOT/usr/local/bin/y6$p" "tools/tests/Y6-$p.c" || {
        echo "Y6-kparity FAIL: guest build of $p"; exit 1; }
    chmod 755 "$SYSROOT/usr/local/bin/y6$p"
done

echo "Y6-kparity: booting guest"
sh tools/tests/Y6-boot.sh "$OUT" || {
    echo "Y6-kparity FAIL: guest boot"; exit 1; }

python3 tools/tests/Y6-kparity.py "$OUT/serial.log" "$HOSTDIR/all.txt"
