#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
BUILD=$ROOT/../build
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYSROOT=$BUILD/sysroot
EV=$ROOT/CoreServices/WindowServer/libevdev
SRCKEY=/Users/ariya/Documents/ravyn-os-test/ravynos
EVOBJ=$BUILD$SRCKEY/CoreServices/WindowServer/libevdev

"$TOOLS/clang" -mmacos-version-min=10.15 --sysroot=$SDK \
  -I$EV/include/linux -I$EV/libevdev \
  -o "$SYSROOT/usr/local/bin/X3-ioctlprobe" \
  "$ROOT/tools/tests/X3-ioctlprobe.c" \
  "$EVOBJ/libevdev.a" -lSystem
echo "X3: built X3-ioctlprobe"
