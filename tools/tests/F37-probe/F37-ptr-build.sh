#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
EDEN=/Users/ariya/Documents/eden-os
WT=$EDEN/wt/F37
SDK=$EDEN/build/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$EDEN/build/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
SYSROOT=$EDEN/build/sysroot-F37
mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/f37" "$EDEN/out/F37"
clang -O1 -fobjc-arc -framework Foundation -o "$EDEN/out/F37/F37-ptr-host" "$WT/tools/tests/F37-probe/ptr.m" 2>"$EDEN/out/F37/host-ptr.log"
"$EDEN/out/F37/F37-ptr-host" > "$EDEN/out/F37/F37-ptr.host.txt" 2>&1
diff -u "$WT/tools/tests/F37-probe/ptr.host.txt" "$EDEN/out/F37/F37-ptr.host.txt" > "$EDEN/out/F37/host-ptr-diff.txt" || {
    echo "HOST GOLDEN MISMATCH"; head -n 30 "$EDEN/out/F37/host-ptr-diff.txt"; exit 1; }
echo "HOSTOK F37-ptr"
"$TC/usr/bin/clang" --target=aarch64-apple-darwin --sysroot="$SDK" \
    -I"$WT/Frameworks/Foundation/Headers" -I"$WT/Frameworks" -O1 -fobjc-arc \
    -o "$SYSROOT/usr/local/bin/F37-ptr" "$WT/tools/tests/F37-probe/ptr.m" \
    -F"$SYSROOT/System/Library/Frameworks" -framework Foundation \
    2>"$EDEN/out/F37/guest-ptr.log"
echo "GUESTOK F37-ptr"
cp "$WT/tools/tests/F37-probe/ptr.host.txt" "$SYSROOT/usr/local/share/f37/F37-ptr.host.txt"
cp "$WT/tools/tests/F37-probe/F37-ptr-gate.sh" "$SYSROOT/usr/local/bin/F37-ptr-gate"
chmod +x "$SYSROOT/usr/local/bin/F37-ptr-gate" "$SYSROOT/usr/local/bin/F37-ptr"
echo "STAGED into $SYSROOT"
