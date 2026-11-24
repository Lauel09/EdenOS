#!/bin/sh
# C1: rebuild the NSColor family into the PRIVATE build objdir and relink
# AppKit there.  w1-build-appkit.sh recompiles NSApplication/NSDisplay/etc.
# but not the NSColor.subproj sources, so a change to NSColor.m needs this
# lane-owned helper.  Objdirs are keyed by the original (main-tree) source
# path; never run bmake world/Libraries in a worktree.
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
IFLAGS="-I$ROOT/Frameworks -I$ROOT/Frameworks/AppKit/Headers \
 -I$ROOT/Frameworks/Foundation/Headers -I$ROOT/Frameworks/Foundation/platform_posix \
 -I$ROOT/Frameworks/AppKit -I$ROOT/Frameworks/AppKit/NSColor.subproj -I$OBJ \
 -I$ROOT/CoreServices -I$ROOT/Frameworks/Onyx2D/freetype/include \
 -I$ROOT/Frameworks/CoreText/fontconfig/include \
 -I$ROOT/Frameworks/CoreText/fontconfig/fontconfig -I$OBJ/hdr"

# Z8: AppKit's Makefile sets MK_WERROR=no; match world's warning strictness.
WORLD_WARN_FLAGS=$(z8_world_warn_flags "$ROOT/Frameworks/AppKit")
for src in NSColor NSColor_CGColor NSColor_catalog; do
  echo "C1: compiling NSColor.subproj/$src.m into private objdir"
  "$TOOLS/clang" -c $WORLD_WARN_FLAGS -fobjc-exceptions -g -D__ravynos__ -D_BuildingFramework \
    -DFREETYPE_PRESENT -pthread -mmacos-version-min=10.15 --sysroot=$SDK \
    $IFLAGS -o "$OBJ/NSColor.subproj/$src.o" "$ROOT/Frameworks/AppKit/NSColor.subproj/$src.m"
done
for src in NSColorList NSColorSpace; do
  echo "C1: compiling $src.m into private objdir"
  "$TOOLS/clang" -c $WORLD_WARN_FLAGS -fobjc-exceptions -g -D__ravynos__ -D_BuildingFramework \
    -DFREETYPE_PRESENT -pthread -mmacos-version-min=10.15 --sysroot=$SDK \
    $IFLAGS -o "$OBJ/$src.o" "$ROOT/Frameworks/AppKit/$src.m"
done

echo "C1: updating libAppKit.a"
"$TOOLS/ar" r "$OBJ/libAppKit.a" \
  "$OBJ/NSColor.subproj/NSColor.o" "$OBJ/NSColor.subproj/NSColor_CGColor.o" \
  "$OBJ/NSColor.subproj/NSColor_catalog.o" "$OBJ/NSColorList.o" "$OBJ/NSColorSpace.o"

if [ ! -f "$FWDIR/Versions/A/AppKit.w1bak" ]; then
    cp -p "$FWDIR/Versions/A/AppKit" "$FWDIR/Versions/A/AppKit.w1bak"
fi

UNDEF=""
for s in CGLChoosePixelFormat CGLCreateContext CGLDescribePixelFormat CGLFlushDrawable \
         CGLGetParameter CGLLockContext CGLReleaseContext CGLReleasePixelFormat \
         CGLSetCurrentContext CGLSetParameter CGLUnlockContext CGSOrderedWindowNumbers; do
    UNDEF="$UNDEF -Wl,-U,_$s"
done

echo "C1: relinking AppKit dylib"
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

echo "C1: AppKit framework rebuilt (NSColor from catalogs)"
