#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
EDEN=/Users/ariya/Documents/eden-os
WT=$EDEN/wt/F37
SDK=$EDEN/build/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$EDEN/build/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
SYSROOT=$EDEN/build/sysroot-F37
mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/f37" "$EDEN/out/F37"
clang -O1 -fobjc-arc -framework Foundation -o "$EDEN/out/F37/F37-units-host" "$WT/tools/tests/F37-probe/units.m" 2>"$EDEN/out/F37/host-units.log"
"$EDEN/out/F37/F37-units-host" > "$EDEN/out/F37/F37-units.host.txt" 2>&1
diff -u "$WT/tools/tests/F37-probe/units.host.txt" "$EDEN/out/F37/F37-units.host.txt" > "$EDEN/out/F37/host-diff.txt" || {
    echo "HOST GOLDEN MISMATCH"; head -n 30 "$EDEN/out/F37/host-diff.txt"; exit 1; }
echo "HOSTOK F37-units"
"$TC/usr/bin/clang" --target=aarch64-apple-darwin --sysroot="$SDK" \
    -I"$WT/Frameworks/Foundation/Headers" -I"$WT/Frameworks" -O1 -fobjc-arc \
    -o "$SYSROOT/usr/local/bin/F37-units" "$WT/tools/tests/F37-probe/units.m" \
    -F"$SYSROOT/System/Library/Frameworks" -framework Foundation \
    2>"$EDEN/out/F37/guest-units.log"
echo "GUESTOK F37-units"
cp "$WT/tools/tests/F37-probe/units.host.txt" "$SYSROOT/usr/local/share/f37/F37-units.host.txt"
cp "$WT/tools/tests/F37-probe/F37-gate.sh" "$SYSROOT/usr/local/bin/F37-gate"
chmod +x "$SYSROOT/usr/local/bin/F37-gate" "$SYSROOT/usr/local/bin/F37-units"
echo "STAGED into $SYSROOT"
