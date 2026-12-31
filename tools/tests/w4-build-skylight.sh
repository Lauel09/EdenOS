#!/bin/sh
# W4: build SkyLight.framework in the PRIVATE build dir and relink CoreGraphics
# so it re-exports SkyLight with LC_LOAD_UPWARD_DYLIB, the way Apple's
# CoreGraphics does.  Never touches $RT/build (the shared build dir).
#
# Objdirs in the cloned build are keyed by the ORIGINAL source path, matching
# tools/tests/w1-build-appkit.sh.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
# Z8: no bmake here, so carry world's strictness lever explicitly.
. "$ROOT/tools/tests/Z8-worldflags.sh"
BUILD=${BUILD:-$ROOT/../build}
SRCKEY=$ROOT
TOOLS=$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS.sdk
SYSROOT=$BUILD/sysroot
MIN=10.15
# Z8: each component's Makefile sets MK_WERROR=no, so world builds these with
# no -Werror; the helper must not be stricter than world.
SKY_WARN=$(z8_world_warn_flags "$ROOT/Frameworks/SkyLight")
CG_WARN=$(z8_world_warn_flags "$ROOT/Frameworks/CoreGraphics")

SKY_SRC=$ROOT/Frameworks/SkyLight
SKY_OBJ=$BUILD$SRCKEY/Frameworks/SkyLight
CG_OBJ=$BUILD$SRCKEY/Frameworks/CoreGraphics
CG_FW=$SYSROOT/System/Library/Frameworks/CoreGraphics.framework
SL_FW=$SYSROOT/System/Library/PrivateFrameworks/SkyLight.framework
SL_INSTALL=/System/Library/PrivateFrameworks/SkyLight.framework/Versions/A/SkyLight

mkdir -p "$SKY_OBJ" "$SYSROOT/System/Library/PrivateFrameworks"

echo "W4: compiling SkyLight.c"
"$TOOLS/clang" -c $SKY_WARN -g -D__edenos__ -D__ravynos__ -pthread -mmacos-version-min=$MIN --sysroot=$SDK \
  -I"$SKY_SRC" -I"$ROOT/Frameworks" -I"$ROOT/CoreServices" \
  -o "$SKY_OBJ/SkyLight.o" "$SKY_SRC/SkyLight.c"

echo "W4: assembling SkyLight.framework bundle"
FW=$SKY_OBJ/SkyLight.framework
mkdir -p "$FW/Versions/A/Headers" "$FW/Versions/A/Resources" "$FW/Versions/A/Modules"
cp -f "$SKY_SRC/SkyLight.h" "$FW/Versions/A/Headers/SkyLight.h"
cp -f "$SKY_SRC/Info.plist" "$FW/Versions/A/Resources/Info.plist"
(cd "$FW" && ln -sf Versions/A/SkyLight SkyLight && ln -sf Versions/A/Headers Headers \
   && ln -sf Versions/A/Resources Resources && ln -sf Versions/A/Modules Modules)
(cd "$FW/Versions" && ln -sf A Current)
(echo 'framework module SkyLight {'; echo '    umbrella header "SkyLight.h"'; \
 echo '    export *'; echo '    module * { export * }'; echo '}') \
 > "$FW/Versions/A/Modules/module.modulemap"

echo "W4: linking SkyLight dylib (install name $SL_INSTALL)"
"$TOOLS/clang" -shared -dylib -mmacos-version-min=$MIN --sysroot=$SDK \
  -Wl,-install_name,$SL_INSTALL \
  -o "$FW/Versions/A/SkyLight" -Wl,-force_load,"$SKY_OBJ/SkyLight.o" \
  -F$SYSROOT/System/Library/Frameworks -framework CoreFoundation -lSystem

echo "W4: installing SkyLight into sysroot + build SDK"
for dest in "$SYSROOT/System/Library/PrivateFrameworks" "$SDK/System/Library/PrivateFrameworks"; do
    mkdir -p "$dest"
    rm -rf "$dest/SkyLight.framework"
    cp -cR "$FW" "$dest/SkyLight.framework" 2>/dev/null || cp -R "$FW" "$dest/SkyLight.framework"
done
# xnu-boot.sh stages System/Library/Frameworks but not PrivateFrameworks.
# dyld's default framework fallback path includes /System/Library/Frameworks,
# so seed a fallback copy there: the LC_ID_DYLIB stays the Apple path above,
# and a guest boot loads this copy.  Cross-lane request: teach xnu-boot.sh to
# stage PrivateFrameworks, then drop this fallback copy.
mkdir -p "$SYSROOT/System/Library/Frameworks"
rm -rf "$SYSROOT/System/Library/Frameworks/SkyLight.framework"
cp -cR "$FW" "$SYSROOT/System/Library/Frameworks/SkyLight.framework" 2>/dev/null \
  || cp -R "$FW" "$SYSROOT/System/Library/Frameworks/SkyLight.framework"

echo "W4: recompiling CGDirectDisplay.m (Apple-host level table fix)"
"$TOOLS/clang" -c $CG_WARN -g -D__edenos__ -D__ravynos__ -fblocks -pthread -mmacos-version-min=$MIN --sysroot=$SDK \
  -I"$ROOT/Frameworks" -I"$ROOT/Frameworks/OpenGL/include" \
  -I"$ROOT/Frameworks/CoreGraphics" -I"$ROOT/Frameworks/Onyx2D" \
  -I"$ROOT/CoreServices" -I"$CG_OBJ" -Wno-implicit-function-declaration \
  -o "$CG_OBJ/CGDirectDisplay.o" "$ROOT/Frameworks/CoreGraphics/CGDirectDisplay.m"
"$TOOLS/ar" r "$CG_OBJ/libCoreGraphics.a" "$CG_OBJ/CGDirectDisplay.o"

echo "W4: compiling CoreGraphics CGS aliases"
"$TOOLS/clang" -c $CG_WARN -g -D__edenos__ -D__ravynos__ -pthread -mmacos-version-min=$MIN --sysroot=$SDK \
  -I"$ROOT/Frameworks" -I"$ROOT/Frameworks/CoreGraphics" \
  -I"$ROOT/Frameworks/CoreFoundation" -I"$CG_OBJ" \
  -o "$CG_OBJ/CGSSymbols.o" "$ROOT/Frameworks/CoreGraphics/CGSSymbols.c"
"$TOOLS/ar" r "$CG_OBJ/libCoreGraphics.a" "$CG_OBJ/CGSSymbols.o"

echo "W4: compiling CoreGraphics CGWindow public API"
"$TOOLS/clang" -c $CG_WARN -g -D__edenos__ -D__ravynos__ -pthread -mmacos-version-min=$MIN --sysroot=$SDK \
  -I"$ROOT/Frameworks" -I"$ROOT/Frameworks/CoreGraphics" \
  -I"$ROOT/Frameworks/CoreFoundation" -I"$CG_OBJ" \
  -o "$CG_OBJ/CGWindowInfo.o" "$ROOT/Frameworks/CoreGraphics/CGWindowInfo.m"
"$TOOLS/ar" r "$CG_OBJ/libCoreGraphics.a" "$CG_OBJ/CGWindowInfo.o"

echo "W4: relinking CoreGraphics with the SkyLight upward re-export"
if [ ! -f "$CG_FW/Versions/A/CoreGraphics.w4bak" ]; then
    cp -p "$CG_FW/Versions/A/CoreGraphics" "$CG_FW/Versions/A/CoreGraphics.w4bak"
fi
UNDEF="-Wl,-U,_CGLBindBuffer -Wl,-U,_CGLBufferData -Wl,-U,_CGLDeleteBuffers \
       -Wl,-U,_glGetError -Wl,-U,_glReadPixels"
"$TOOLS/clang" -shared -dylib -mmacos-version-min=$MIN --sysroot=$SDK \
  -Wl,-not_for_dyld_shared_cache \
  -Wl,-install_name,/System/Library/Frameworks/CoreGraphics.framework/Versions/A/CoreGraphics \
  -o "$CG_FW/Versions/A/CoreGraphics" \
  -Wl,-force_load,"$CG_OBJ/libCoreGraphics.a" \
  -Wl,-upward_library,"$SL_FW/Versions/A/SkyLight" \
  -pthread -F$SYSROOT/System/Library/Frameworks \
  -framework Onyx2D -framework Foundation -framework CoreFoundation \
  -lobjc -lSystem $UNDEF

echo "W4: SkyLight build + CoreGraphics relink OK"
