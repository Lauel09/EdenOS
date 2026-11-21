#!/bin/sh
# Y1: rebuild CGEvent.m into the PRIVATE build dir and relink CoreGraphics,
# preserving W4's SkyLight upward re-export.  Never touches $RT/build.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
BUILD=${BUILD:-$ROOT/../build}
SRCKEY=/Users/ariya/Documents/ravyn-os-test/ravynos
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYSROOT=$BUILD/sysroot
CG_SRC=$ROOT/Frameworks/CoreGraphics
CG_OBJ=$BUILD$SRCKEY/Frameworks/CoreGraphics
CG_FW=$SYSROOT/System/Library/Frameworks/CoreGraphics.framework
SL_FW=$SYSROOT/System/Library/PrivateFrameworks/SkyLight.framework
MIN=10.15

echo "Y1: compiling CGEvent.m"
"$TOOLS/clang" -c -g -D__ravynos__ -DTARGET_OS_MAC=1 -pthread -mmacos-version-min=$MIN --sysroot=$SDK \
  -fblocks -I"$CG_SRC" -I"$CG_OBJ" \
  -Wno-implicit-function-declaration \
  -o "$CG_OBJ/CGEvent.o" "$CG_SRC/CGEvent.m"
"$TOOLS/ar" r "$CG_OBJ/libCoreGraphics.a" "$CG_OBJ/CGEvent.o"

echo "Y1: relinking CoreGraphics (with SkyLight upward re-export)"
if [ ! -f "$CG_FW/Versions/A/CoreGraphics.y1bak" ]; then
    cp -p "$CG_FW/Versions/A/CoreGraphics" "$CG_FW/Versions/A/CoreGraphics.y1bak"
fi
UNDEF="-Wl,-U,_CGLBindBuffer -Wl,-U,_CGLBufferData -Wl,-U,_CGLDeleteBuffers \
       -Wl,-U,_glGetError -Wl,-U,_glReadPixels"
"$TOOLS/clang" -shared -dylib -mmacos-version-min=$MIN --sysroot=$SDK \
  -Wl,-not_for_dyld_shared_cache \
  -Wl,-install_name,/System/Library/Frameworks/CoreGraphics.framework/Versions/A/CoreGraphics \
  -o "$CG_FW/Versions/A/CoreGraphics" \
  -Wl,-force_load,"$CG_OBJ/libCoreGraphics.a" \
  -Wl,-upward_library,"$SL_FW/Versions/A/SkyLight" \
  -pthread -F"$SYSROOT/System/Library/Frameworks" \
  -framework Onyx2D -framework Foundation -framework CoreFoundation \
  -lobjc -lSystem $UNDEF

echo "Y1: CGEvent rebuild OK"
