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
    -o "$SYSROOT/usr/local/bin/objcinitprobe" "$ROOT/tools/tests/objc-initialize/objcinitprobe.m" \
    -framework Foundation -framework CoreFoundation -lobjc -lSystem || {
    echo "F5 FAIL: objcinitprobe guest build"; exit 1; }
chmod 755 "$SYSROOT/usr/local/bin/objcinitprobe"
shasum -a 256 "$SYSROOT/usr/local/bin/objcinitprobe"
echo "F5 objcinitprobe built into $SYSROOT/usr/local/bin"
