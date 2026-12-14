#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
EDEN=/Users/ariya/Documents/eden-os
WT=$EDEN/wt/F35
SDK=$EDEN/build/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$EDEN/build/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
SYSROOT=$EDEN/build/sysroot-F35
mkdir -p $SYSROOT/usr/local/bin $SYSROOT/usr/local/share/f35 out/F35
clang -arch arm64 -O1 -Wno-deprecated-declarations -o out/F35/F35-cf-dates-host $WT/tools/tests/F35-cf-dates.c -framework CoreFoundation 2>out/F35/host-build.log
out/F35/F35-cf-dates-host > $SYSROOT/usr/local/share/f35/F35-cf-dates.host.txt 2>&1
out/F35/F35-cf-dates-host > out/F35/host2.txt 2>&1
diff $SYSROOT/usr/local/share/f35/F35-cf-dates.host.txt out/F35/host2.txt
diff $SYSROOT/usr/local/share/f35/F35-cf-dates.host.txt $WT/tools/tests/F35-cf-dates.host.txt
echo "HOSTOK F35-cf-dates x2"
$TC/usr/bin/clang --target=aarch64-apple-darwin --sysroot=$SDK -O1 -Wno-deprecated-declarations -o $SYSROOT/usr/local/bin/F35-cf-dates $WT/tools/tests/F35-cf-dates.c -framework CoreFoundation 2>out/F35/guest-build.log
echo "GUESTOK F35-cf-dates"
cp $WT/tools/tests/F35-gate.sh $SYSROOT/usr/local/bin/F35-gate
chmod +x $SYSROOT/usr/local/bin/F35-gate $SYSROOT/usr/local/bin/F35-cf-dates
echo "STAGED into $SYSROOT"
