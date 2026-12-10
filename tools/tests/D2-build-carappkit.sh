#!/bin/sh
# D2 (sprint 11): rebuild AppKit in the PRIVATE build clone with the Assets.car
# reader and the named-image lookup path.  Derived from w1-build-appkit.sh;
# objdirs stay keyed by the main-tree source path so bmake's world objdirs are
# untouched (AGENTS.md build rules).  Never run bmake world in a worktree.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
. "$ROOT/tools/tests/Z8-worldflags.sh"
BUILD=$ROOT/../build
SRCKEY=/Users/ariya/Documents/ravyn-os-test/ravynos
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYSROOT=$BUILD/sysroot
OBJ=$BUILD$SRCKEY/Frameworks/AppKit
FWDIR=$SYSROOT/System/Library/Frameworks/AppKit.framework
IFLAGS="-I$ROOT/Frameworks -I$ROOT/Frameworks/AppKit/Headers -I$ROOT/Frameworks/Foundation/Headers \
 -I$ROOT/Frameworks/Foundation/platform_posix -I$ROOT/Frameworks/AppKit -I$OBJ \
 -I$ROOT/CoreServices -I$ROOT/Frameworks/Onyx2D/freetype/include \
 -I$ROOT/Frameworks/CoreText/fontconfig/include \
 -I$ROOT/Frameworks/CoreText/fontconfig/fontconfig -I$OBJ/hdr \
 -I$ROOT/Libraries/zlib"

WORLD_WARN_FLAGS=$(z8_world_warn_flags "$ROOT/Frameworks/AppKit")
for src in NSImage NSAssetCatalog NSAssetCatalogICNS; do
  echo "D2: compiling $src.m into private objdir"
  "$TOOLS/clang" -c $WORLD_WARN_FLAGS -fobjc-exceptions -g -D__ravynos__ -D_BuildingFramework \
    -DFREETYPE_PRESENT -pthread -mmacos-version-min=10.15 --sysroot=$SDK \
    $IFLAGS -o "$OBJ/$src.o" "$ROOT/Frameworks/AppKit/$src.m"
done

echo "D2: updating libAppKit.a"
"$TOOLS/ar" r "$OBJ/libAppKit.a" "$OBJ/NSImage.o" "$OBJ/NSAssetCatalog.o" "$OBJ/NSAssetCatalogICNS.o"

if [ ! -f "$FWDIR/Versions/A/AppKit.w1bak" ]; then
    cp -p "$FWDIR/Versions/A/AppKit" "$FWDIR/Versions/A/AppKit.w1bak"
fi

UNDEF=""
for s in CGLChoosePixelFormat CGLCreateContext CGLDescribePixelFormat CGLFlushDrawable \
         CGLGetParameter CGLLockContext CGLReleaseContext CGLReleasePixelFormat \
         CGLSetCurrentContext CGLSetParameter CGLUnlockContext CGSOrderedWindowNumbers; do
    UNDEF="$UNDEF -Wl,-U,_$s"
done

echo "D2: relinking AppKit dylib"
"$TOOLS/clang" -shared -dylib -mmacos-version-min=10.15 --sysroot=$SDK \
  -Wl,-not_for_dyld_shared_cache \
  -Wl,-install_name,/System/Library/Frameworks/AppKit.framework/Versions/A/AppKit \
  -o "$FWDIR/Versions/A/AppKit" \
  -Wl,-force_load,"$OBJ/libAppKit.a" \
  -pthread -F$SYSROOT/System/Library/Frameworks \
  -framework Foundation -framework CoreFoundation -framework CoreGraphics \
  -framework CoreText -framework CoreData -framework QuartzCore -framework OpenGL \
  -framework Onyx2D -lfontconfig -lxml2 \
  $SYSROOT/usr/lib/libiconv.2.dylib $SYSROOT/usr/lib/liblzma.5.dylib \
  -lz -lobjc -lSystem $UNDEF

echo "D2: AppKit rebuilt with Assets.car reader"
