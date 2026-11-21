#!/bin/sh
# W1 helper: rebuild the ravynOS WindowServer + AppKit objlibs in the PRIVATE
# build dir only (never $RT/build).  Replicates the bmake windowserver rules
# without dragging in the Developer/Frameworks rebuild.  Run from the worktree.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
# Z8: WS has no bmake here; derive its strictness from its own Makefile.
. "$ROOT/tools/tests/Z8-worldflags.sh"
BUILD=${BUILD:-$ROOT/../build}
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYSROOT=$BUILD/sysroot
WS_SRC=$ROOT/CoreServices/WindowServer
# WindowServer/Makefile sets MK_WERROR=no, so world builds without -Werror.
WORLD_WARN_FLAGS=$(z8_world_warn_flags "$WS_SRC")
WS_OBJ=$BUILD$ROOT/CoreServices/WindowServer/ws.obj
# Objdirs in the cloned build are keyed by the ORIGINAL source path.
SRCKEY=/Users/ariya/Documents/ravyn-os-test/ravynos
WS_LIBS=$BUILD$SRCKEY/CoreServices/WindowServer
WS_MISC=$BUILD$SRCKEY/Libraries/MiscLibs
MIN=10.15

CFLAGS="-fobjc-arc -fobjc-exceptions -g -D__WSRPC -D__ravynos__ -pthread \
 -mmacos-version-min=$MIN --sysroot=$SDK \
 -I$WS_SRC -I$WS_SRC/libinput/src -I$WS_SRC/libinput/include \
 -I$ROOT/Frameworks -I$WS_SRC/libxkbcommon/include \
 -I$ROOT/CoreServices -I$ROOT/Frameworks/Foundation/Headers \
 -I$BUILD$ROOT/Frameworks/AppKit/hdr -Wno-nullability-completeness \
 $WORLD_WARN_FLAGS"

mkdir -p "$WS_OBJ"
for f in main WindowServer WSInput WSDisplay BSDFramebuffer WSAppRecord WSWindowRecord; do
    echo "W1: compiling $f.m"
    "$TOOLS/clang" -c $CFLAGS -o "$WS_OBJ/$f.o" "$WS_SRC/$f.m"
done

echo "W1: linking WindowServer"
"$TOOLS/clang" -mmacos-version-min=$MIN --sysroot=$SDK --ld-path=$TOOLS/ld64 \
  -pthread -F$SYSROOT/System/Library/Frameworks -o "$SYSROOT/usr/local/bin/WindowServer" \
  "$WS_OBJ/main.o" "$WS_OBJ/WindowServer.o" "$WS_OBJ/WSInput.o" "$WS_OBJ/WSDisplay.o" \
  "$WS_OBJ/BSDFramebuffer.o" "$WS_OBJ/WSAppRecord.o" "$WS_OBJ/WSWindowRecord.o" \
  "$WS_LIBS/libinput/libinput.a" \
  "$WS_LIBS/libinput/libquirks.a" \
  "$WS_LIBS/libinput/libinput-util.a" \
  "$WS_LIBS/libinput/libfilter.a" \
  "$WS_LIBS/libevdev/libevdev.a" \
  "$WS_LIBS/mtdev/libmtdev.a" \
  "$WS_MISC/libepoll.a" "$WS_MISC/libudev.a" "$WS_MISC/libxkbcommon-stub.a" \
  -framework AppKit -framework Foundation -framework CoreGraphics \
  -framework Onyx2D -framework CoreFoundation -lobjc -lSystem -lm

echo "W1: WindowServer build OK"
