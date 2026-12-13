#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd)
BUILD=${BUILD:-$ROOT/../build}
SYSROOT=${SYSROOT:-$BUILD/sysroot-arm64}
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=${SDK:-$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk}
[ -d "$SDK" ] || SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
MIN=10.15
ARCH=${ARCH:-arm64}
mkdir -p "$SYSROOT/usr/local/bin"
"$TOOLS/clang" -arch $ARCH -O0 -g -x objective-c -mmacos-version-min=$MIN --sysroot=$SDK \
    -F"$SYSROOT/System/Library/Frameworks" \
    -o "$SYSROOT/usr/local/bin/cgprobe" "$ROOT/tools/tests/diff-cg/cgprobe.c" \
    -framework CoreGraphics -framework CoreText -framework ImageIO \
    -framework Foundation -framework CoreFoundation -lobjc -lSystem || {
    echo "F3 FAIL: cgprobe guest build"; exit 1; }
"$TOOLS/clang" -arch $ARCH -O0 -g -x objective-c -mmacos-version-min=$MIN --sysroot=$SDK \
    -F"$SYSROOT/System/Library/Frameworks" \
    -o "$SYSROOT/usr/local/bin/iosurfprobe" "$ROOT/tools/tests/diff-cg/iosurfprobe.c" \
    -framework IOSurface -framework Foundation -framework CoreFoundation -lobjc -lSystem || {
    echo "F3 FAIL: iosurfprobe guest build"; exit 1; }
chmod 755 "$SYSROOT/usr/local/bin/cgprobe" "$SYSROOT/usr/local/bin/iosurfprobe"
echo "F3 probes built into $SYSROOT/usr/local/bin"
