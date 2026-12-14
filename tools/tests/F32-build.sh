#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
EDEN=/Users/ariya/Documents/eden-os
WT=$EDEN/wt/F32
SDK=$EDEN/build/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$EDEN/build/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
SYSROOT=$EDEN/build/sysroot-F32
mkdir -p $SYSROOT/usr/local/bin $SYSROOT/usr/local/share/f32 out/F32
for p in url bundle; do
    clang -arch arm64 -O1 -o out/F32/F32-cf-$p-host $WT/tools/tests/F32-cf-$p.m -framework CoreFoundation 2>out/F32/host-$p.log
    out/F32/F32-cf-$p-host > $SYSROOT/usr/local/share/f32/F32-cf-$p.host.txt 2>&1
    echo "HOSTOK F32-cf-$p"
    $TC/usr/bin/clang --target=aarch64-apple-darwin --sysroot=$SDK -O1 -o $SYSROOT/usr/local/bin/F32-cf-$p $WT/tools/tests/F32-cf-$p.m -framework CoreFoundation 2>out/F32/guest-$p.log
    echo "GUESTOK F32-cf-$p"
done
cp $WT/tools/tests/F32-gate.sh $SYSROOT/usr/local/bin/F32-gate
chmod +x $SYSROOT/usr/local/bin/F32-gate $SYSROOT/usr/local/bin/F32-cf-url $SYSROOT/usr/local/bin/F32-cf-bundle
echo "STAGED into $SYSROOT"
