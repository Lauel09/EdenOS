#!/bin/sh
# A3: rebuild the CoreGraphics + Onyx2D objects whose CGFloat<->O2Float
# boundary changed in sprint 6, refresh public headers, relink Onyx2D and then
# CoreGraphics/SkyLight with the shared W4 helper.  Never touches $RT/build.
# Objdirs in the cloned build are keyed by the ORIGINAL source path.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
. "$ROOT/tools/tests/Z8-worldflags.sh"
BUILD=${BUILD:-$ROOT/../build}
SRCKEY=/Users/ariya/Documents/ravyn-os-test/ravynos
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYSROOT=$BUILD/sysroot
MIN=10.15

CG_SRC=$ROOT/Frameworks/CoreGraphics
CG_OBJ=$BUILD$SRCKEY/Frameworks/CoreGraphics
O2_SRC=$ROOT/Frameworks/Onyx2D
O2_OBJ=$BUILD$SRCKEY/Frameworks/Onyx2D

echo "A3: refreshing CoreGraphics + Onyx2D public headers in sysroot + SDK"
for fw in CoreGraphics Onyx2D; do
    for dest in \
        "$SYSROOT/System/Library/Frameworks/$fw.framework/Headers" \
        "$SDK/System/Library/Frameworks/$fw.framework/Headers"; do
        [ -d "$dest" ] || continue
        cp -f "$ROOT/Frameworks/$fw"/*.h "$dest/" 2>/dev/null || true
    done
done

O2_INC="-I$O2_SRC -I$ROOT/Frameworks -I$ROOT/Frameworks/Foundation/Headers \
 -I$ROOT/BSD/lib/libjpeg -I$ROOT/BSD/lib/libpng -I$ROOT/BSD/lib/libtiff/libtiff \
 -I$ROOT/Libraries/zlib -I$O2_OBJ/jpeg -I$O2_OBJ/png -I$O2_OBJ/tiff/libtiff \
 -I$O2_SRC/freetype/include -include $SDK/usr/include/sys/param.h"

echo "A3: recompiling changed CoreGraphics objects"
for src in CGColor CGContext CGPath CGGradient CGImage CGFunction; do
    "$TOOLS/clang" -c -g -D__ravynos__ -fno-common -fblocks -pthread -std=gnu17 \
      -mmacos-version-min=$MIN --sysroot=$SDK -Wno-incompatible-sysroot \
      -I"$ROOT/Frameworks" -I"$ROOT/Frameworks/OpenGL/include" \
      -I"$CG_SRC" -I"$ROOT/Frameworks/Onyx2D" -I"$O2_SRC/freetype/include" \
      -I"$ROOT/CoreServices" -I"$CG_OBJ" -Wno-implicit-function-declaration \
      -o "$CG_OBJ/$src.o" "$CG_SRC/$src.m"
    "$TOOLS/ar" r "$CG_OBJ/libCoreGraphics.a" "$CG_OBJ/$src.o"
done

echo "A3: recompiling changed Onyx2D objects"
for src in O2Color O2Image O2Encoder_JPG O2ImageSource_PNG O2ImageDestination O2ImageSource_JPEG O2ImageDecoder_JPEG_libjpeg O2ImageDecoder_JPEG_stb; do
    "$TOOLS/clang" -c -g -D__ravynos__ -fno-common -std=gnu17 -pthread \
      -mmacos-version-min=$MIN --sysroot=$SDK -Wno-incompatible-sysroot \
      $O2_INC -Wno-implicit-function-declaration -Wno-missing-prototypes \
      -o "$O2_OBJ/$src.o" "$O2_SRC/$src.m"
    "$TOOLS/ar" r "$O2_OBJ/libOnyx2D.a" "$O2_OBJ/$src.o"
done

echo "A3: relinking Onyx2D.framework dylib"
O2_FW=$SYSROOT/System/Library/Frameworks/Onyx2D.framework/Versions/A/Onyx2D
if [ ! -f "$O2_FW.A3bak" ]; then cp -p "$O2_FW" "$O2_FW.A3bak"; fi
"$TOOLS/clang" -shared -dylib -mmacos-version-min=$MIN --sysroot=$SDK \
  -o "$O2_FW" -Wl,-force_load,"$O2_OBJ/libOnyx2D.a" \
  "$O2_OBJ/jpeg/libjpeg.a" "$O2_OBJ/png/libpng.a" \
  "$O2_OBJ/tiff/libtiff/libtiff.a" "$O2_OBJ/freetype/libfreetype.a" \
  -F$SYSROOT/System/Library/Frameworks \
  -framework CoreFoundation -framework Foundation -lz -lobjc \
  -Wl,-install_name,/System/Library/Frameworks/Onyx2D.framework/Versions/A/Onyx2D

echo "A3: relinking CoreGraphics + SkyLight"
sh "$ROOT/tools/tests/w4-build-skylight.sh"
echo "A3: CoreGraphics/Onyx2D rebuild OK"
