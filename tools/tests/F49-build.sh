#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
EDEN=/Users/ariya/Documents/eden-os
WT=$EDEN/wt/F49
SDK=$EDEN/build/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$EDEN/build/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
SYSROOT=${SYSROOT_DIR:-$EDEN/build/sysroot-F49}
OUT=$WT/out/F49
T=$WT/tools/tests
mkdir -p "$OUT" "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/F49"
grep -v '^#' "$WT/Frameworks/CoreFoundation/A8ObjCClassReexports" | grep -v '^$' > "$OUT/reexports.txt"
if [ "${1:-all}" = host ] || [ "${1:-all}" = all ]; then
    clang -O1 -w -o "$OUT/F49-cf-reexports-host" "$T/F49-cf-reexports.c" -framework CoreFoundation
    "$OUT/F49-cf-reexports-host" "$OUT/reexports.txt" > "$OUT/run1.txt"
    "$OUT/F49-cf-reexports-host" "$OUT/reexports.txt" > "$OUT/run2.txt"
    cmp "$OUT/run1.txt" "$OUT/run2.txt"
    cp "$OUT/run1.txt" "$T/F49-cf-reexports.host.txt"
    clang -O1 -w -o "$OUT/F49-cf-private-keys-host" "$T/F49-cf-private-keys.c" -framework CoreFoundation
    "$OUT/F49-cf-private-keys-host" > "$OUT/run1.txt"
    "$OUT/F49-cf-private-keys-host" > "$OUT/run2.txt"
    cmp "$OUT/run1.txt" "$OUT/run2.txt"
    cp "$OUT/run1.txt" "$T/F49-cf-private-keys.host.txt"
    echo "HOSTOK reexports=$(wc -l < "$T/F49-cf-reexports.host.txt") keys=$(wc -l < "$T/F49-cf-private-keys.host.txt")"
fi
if [ "${1:-all}" = load ]; then
    DYLD_FRAMEWORK_PATH=$SYSROOT/System/Library/Frameworks "$SYSROOT/usr/local/bin/F49-cf-reexports" "$SYSROOT/usr/local/share/F49/reexports.txt" > "$OUT/load1.txt"
    diff -u "$T/F49-cf-reexports.host.txt" "$OUT/load1.txt"
    DYLD_FRAMEWORK_PATH=$SYSROOT/System/Library/Frameworks "$SYSROOT/usr/local/bin/F49-cf-private-keys" > "$OUT/load2.txt"
    diff -u "$T/F49-cf-private-keys.host.txt" "$OUT/load2.txt"
    echo "LOADOK staged CoreFoundation matches host goldens"
fi
if [ "${1:-all}" = eden ] || [ "${1:-all}" = all ]; then
    "$TC/usr/bin/clang" --target=aarch64-apple-darwin --sysroot="$SDK" -O1 -w \
        -o "$SYSROOT/usr/local/bin/F49-cf-reexports" "$T/F49-cf-reexports.c" -framework CoreFoundation
    "$TC/usr/bin/clang" --target=aarch64-apple-darwin --sysroot="$SDK" -O1 -w \
        -o "$SYSROOT/usr/local/bin/F49-cf-private-keys" "$T/F49-cf-private-keys.c" -framework CoreFoundation
    cp -f "$T/F49-gate.sh" "$SYSROOT/usr/local/bin/F49-gate"
    cp -f "$T/F49-cf-reexports.host.txt" "$T/F49-cf-private-keys.host.txt" "$SYSROOT/usr/local/share/F49/"
    cp -f "$OUT/reexports.txt" "$SYSROOT/usr/local/share/F49/reexports.txt"
    chmod +x "$SYSROOT/usr/local/bin/F49-gate" "$SYSROOT/usr/local/bin/F49-cf-reexports" "$SYSROOT/usr/local/bin/F49-cf-private-keys"
    echo "GUESTOK staged $SYSROOT"
    shasum -a 256 "$SYSROOT/usr/local/bin/F49-cf-reexports" "$SYSROOT/usr/local/bin/F49-cf-private-keys" "$SYSROOT/usr/local/bin/F49-gate" "$SYSROOT/usr/local/share/F49/F49-cf-reexports.host.txt" "$SYSROOT/usr/local/share/F49/F49-cf-private-keys.host.txt" "$SYSROOT/usr/local/share/F49/reexports.txt"
fi
