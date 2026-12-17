#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
BUILD=$ROOT/../build
TOOLS=$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS.sdk
SYSROOT=$BUILD/sysroot
EV=$ROOT/CoreServices/WindowServer/libevdev
SRCKEY=$ROOT
EVOBJ=$BUILD$SRCKEY/CoreServices/WindowServer/libevdev

"$TOOLS/clang" -mmacos-version-min=10.15 --sysroot=$SDK \
  -I$EV/include/linux -I$EV/libevdev \
  -o "$SYSROOT/usr/local/bin/X3-ioctlprobe" \
  "$ROOT/tools/tests/X3-ioctlprobe.c" \
  "$EVOBJ/libevdev.a" -lSystem
echo "X3: built X3-ioctlprobe"
