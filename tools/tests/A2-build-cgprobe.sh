#!/bin/sh
# A2: cross-build the CoreGraphics scroll-event ABI probe into the private sysroot.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
BUILD=$ROOT/../build
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYSROOT=$BUILD/sysroot
"$TOOLS/clang" -mmacos-version-min=10.15 --sysroot=$SDK \
    -F$SYSROOT/System/Library/Frameworks \
    -o "$SYSROOT/usr/local/bin/A2-cgprobe" "$ROOT/tools/tests/A2-cgprobe.c" \
    -framework CoreGraphics -framework CoreFoundation -lSystem
echo "A2: A2-cgprobe built"
