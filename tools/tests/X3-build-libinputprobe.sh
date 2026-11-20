#!/bin/sh
# X3: build the debug libinput probe into the private sysroot.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
BUILD=$ROOT/../build
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYSROOT=$BUILD/sysroot
SRCKEY=/Users/ariya/Documents/ravyn-os-test/ravynos
WS=$BUILD$SRCKEY/CoreServices/WindowServer
MISC=$BUILD$SRCKEY/Libraries/MiscLibs

"$TOOLS/clang" -mmacos-version-min=10.15 --sysroot=$SDK \
  -I$ROOT/CoreServices/WindowServer/libinput/include \
  -I$ROOT/CoreServices/WindowServer/libinput/src \
  -I$ROOT/Libraries/MiscLibs \
  -o "$SYSROOT/usr/local/bin/X3-libinputprobe" \
  "$ROOT/tools/tests/X3-libinputprobe.c" \
  "$WS/libinput/libinput.a" "$WS/libinput/libquirks.a" \
  "$WS/libinput/libinput-util.a" "$WS/libinput/libfilter.a" \
  "$WS/libevdev/libevdev.a" \
  "$WS/mtdev/libmtdev.a" "$MISC/libepoll.a" "$MISC/libudev.a" \
  -lSystem
echo "X3: built X3-libinputprobe"
