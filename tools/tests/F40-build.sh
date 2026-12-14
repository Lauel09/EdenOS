#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
EDEN=/Users/ariya/Documents/eden-os
WT=$EDEN/wt/F40
SDK=$EDEN/build/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$EDEN/build/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
SYSROOT=${SYSROOT_DIR:-$EDEN/build/sysroot-F40}
OUT=$EDEN/out/F40
T=$WT/tools/tests
mkdir -p "$OUT" "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/F40"
if [ "${1:-all}" = host ] || [ "${1:-all}" = all ]; then
    clang -O1 -w -o "$OUT/F40-cf-constants-host" "$T/F40-cf-constants.c" -framework CoreFoundation
    "$OUT/F40-cf-constants-host" > "$T/F40-cf-constants.host.txt"
    clang -O1 -w -o "$OUT/F40-cf-bools-host" "$T/F40-cf-bools.c" -framework CoreFoundation
    "$OUT/F40-cf-bools-host" > "$T/F40-cf-bools.host.txt"
    clang -O1 -w -o "$OUT/F40-cf-containers-host" "$T/F40-cf-containers.c" -framework CoreFoundation
    "$OUT/F40-cf-containers-host" > "$T/F40-cf-containers.host.txt"
    echo "HOSTOK constants=$(wc -l < "$T/F40-cf-constants.host.txt") bools=$(wc -l < "$T/F40-cf-bools.host.txt") containers=$(wc -l < "$T/F40-cf-containers.host.txt")"
fi
if [ "${1:-all}" = eden ] || [ "${1:-all}" = all ]; then
    "$TC/usr/bin/clang" --target=aarch64-apple-darwin --sysroot="$SDK" -O1 -w \
        -o "$SYSROOT/usr/local/bin/F40-cf-constants" "$T/F40-cf-constants.c" -framework CoreFoundation
    "$TC/usr/bin/clang" --target=aarch64-apple-darwin --sysroot="$SDK" -O1 -w \
        -o "$SYSROOT/usr/local/bin/F40-cf-bools" "$T/F40-cf-bools.c" -framework CoreFoundation
    "$TC/usr/bin/clang" --target=aarch64-apple-darwin --sysroot="$SDK" -O1 -w \
        -o "$SYSROOT/usr/local/bin/F40-cf-containers" "$T/F40-cf-containers.c" -framework CoreFoundation
    cp -f "$T/F40-gate.sh" "$SYSROOT/usr/local/bin/F40-gate"
    cp -f "$T/F40-cf-constants.host.txt" "$T/F40-cf-bools.host.txt" "$T/F40-cf-containers.host.txt" "$SYSROOT/usr/local/share/F40/"
    chmod +x "$SYSROOT/usr/local/bin/F40-gate" "$SYSROOT/usr/local/bin/F40-cf-constants" "$SYSROOT/usr/local/bin/F40-cf-bools" "$SYSROOT/usr/local/bin/F40-cf-containers"
    echo "GUESTOK staged $SYSROOT"
    shasum -a 256 "$SYSROOT/usr/local/bin/F40-cf-constants" "$SYSROOT/usr/local/bin/F40-cf-bools" "$SYSROOT/usr/local/bin/F40-cf-containers" "$SYSROOT/usr/local/bin/F40-gate" "$SYSROOT/usr/local/share/F40/F40-cf-constants.host.txt" "$SYSROOT/usr/local/share/F40/F40-cf-bools.host.txt" "$SYSROOT/usr/local/share/F40/F40-cf-containers.host.txt"
fi
