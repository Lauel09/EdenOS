#!/bin/sh
# B2: build the SLS cursor probe for guest and host.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
BUILD=$ROOT/../build
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYSROOT=$BUILD/sysroot
mkdir -p out/B2-sls

echo "B2: building guest SLS probe"
"$TOOLS/clang" -O0 -x objective-c -D__ravynos__ -mmacos-version-min=10.15 --sysroot=$SDK \
  -F$SYSROOT/System/Library/Frameworks -F$SYSROOT/System/Library/PrivateFrameworks \
  -o "$SYSROOT/usr/local/bin/B2-slsprobe" "$ROOT/tools/tests/B2-sls-probe.c" \
  -framework CoreGraphics -framework SkyLight -framework CoreFoundation -lobjc -lSystem

echo "B2: building host SLS probe"
clang -O0 -o out/B2-sls/B2-sls-host "$ROOT/tools/tests/B2-sls-probe.c" \
  -framework CoreGraphics -framework CoreFoundation

echo "B2: SLS probes built"
