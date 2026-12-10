#!/bin/sh
# Z2: rebuild the CoreGraphics objects whose public ABI changed in sprint 5
# (CGContext/CGShading: float -> CGFloat on LP64), refresh libCoreGraphics.a,
# then relink CoreGraphics + SkyLight with the shared W4 helper.
#
# Objdirs in the cloned build are keyed by the ORIGINAL source path, matching
# tools/tests/w4-build-skylight.sh.  Never touches $RT/build.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
BUILD=${BUILD:-$ROOT/../build}
SRCKEY=/Users/ariya/Documents/ravyn-os-test/ravynos
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
MIN=10.15

CG_SRC=$ROOT/Frameworks/CoreGraphics
CG_OBJ=$BUILD$SRCKEY/Frameworks/CoreGraphics

echo "Z2: refreshing CoreGraphics public headers in sysroot + build SDK"
SYSROOT=$BUILD/sysroot
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
for dest in \
    "$SYSROOT/System/Library/Frameworks/CoreGraphics.framework/Headers" \
    "$SDK/System/Library/Frameworks/CoreGraphics.framework/Headers"; do
    [ -d "$dest" ] || continue
    cp -f "$CG_SRC"/*.h "$dest/" 2>/dev/null || true
done

echo "Z2: recompiling CGContext.m / CGShading.m with CGFloat ABI"
for src in CGContext CGShading; do
    "$TOOLS/clang" -c -g -D__ravynos__ -fblocks -pthread -mmacos-version-min=$MIN --sysroot=$SDK \
      -I"$ROOT/Frameworks" -I"$ROOT/Frameworks/OpenGL/include" \
      -I"$CG_SRC" -I"$ROOT/Frameworks/Onyx2D" \
      -I"$ROOT/CoreServices" -I"$CG_OBJ" -Wno-implicit-function-declaration \
      -o "$CG_OBJ/$src.o" "$CG_SRC/$src.m"
    "$TOOLS/ar" r "$CG_OBJ/libCoreGraphics.a" "$CG_OBJ/$src.o"
done

echo "Z2: relinking CoreGraphics + SkyLight"
sh "$ROOT/tools/tests/w4-build-skylight.sh"
echo "Z2: CoreGraphics CGFloat ABI rebuild OK"
