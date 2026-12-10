#!/bin/sh
# W1: rebuild AppKit's NSApplication.o and relink the framework dylib in the
# PRIVATE build dir.  Objdirs are keyed by the original source path.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
# Z8: no bmake here, so carry world's strictness lever explicitly.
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
 -I$ROOT/Frameworks/CoreText/fontconfig/fontconfig -I$OBJ/hdr"

# Z8: AppKit's Makefile sets MK_WERROR=no, so world compiles these without
# -Werror; match it instead of being uniformly (and wrongly) strict.
WORLD_WARN_FLAGS=$(z8_world_warn_flags "$ROOT/Frameworks/AppKit")
for src in NSApplication NSDisplay NSWindow NSThemeFrame NSBitmapImageRep NSView NSFont KTFont_FT; do
  echo "W1: compiling $src.m into private objdir"
  "$TOOLS/clang" -c $WORLD_WARN_FLAGS -fobjc-exceptions -g -D__ravynos__ -D_BuildingFramework \
    -DFREETYPE_PRESENT -pthread -mmacos-version-min=10.15 --sysroot=$SDK \
    $IFLAGS -o "$OBJ/$src.o" "$ROOT/Frameworks/AppKit/$src.m"
done

# A1: menu-item key equivalents live in the NSMenu.subproj subdir.
echo "W1: compiling NSMenu.subproj/NSMenuItem.m into private objdir"
"$TOOLS/clang" -c $WORLD_WARN_FLAGS -fobjc-exceptions -g -D__ravynos__ -D_BuildingFramework \
    -DFREETYPE_PRESENT -pthread -mmacos-version-min=10.15 --sysroot=$SDK \
    $IFLAGS -o "$OBJ/NSMenuItem.o" "$ROOT/Frameworks/AppKit/NSMenu.subproj/NSMenuItem.m"

# A1: dragging manager is also owned by this lane and must be recompiled.
echo "W1: compiling NSDraggingManager.m into private objdir"
"$TOOLS/clang" -c $WORLD_WARN_FLAGS -fobjc-exceptions -g -D__ravynos__ -D_BuildingFramework \
    -DFREETYPE_PRESENT -pthread -mmacos-version-min=10.15 --sysroot=$SDK \
    $IFLAGS -o "$OBJ/NSDraggingManager.o" "$ROOT/Frameworks/AppKit/NSDraggingManager.m"

echo "W1: updating libAppKit.a"
"$TOOLS/ar" r "$OBJ/libAppKit.a" "$OBJ/NSApplication.o" "$OBJ/NSDisplay.o" "$OBJ/NSWindow.o" "$OBJ/NSThemeFrame.o" "$OBJ/NSBitmapImageRep.o" "$OBJ/NSView.o" "$OBJ/NSFont.o" "$OBJ/KTFont_FT.o" "$OBJ/NSMenuItem.o" "$OBJ/NSDraggingManager.o"

if [ ! -f "$FWDIR/Versions/A/AppKit.w1bak" ]; then
    cp -p "$FWDIR/Versions/A/AppKit" "$FWDIR/Versions/A/AppKit.w1bak"
fi

UNDEF=""
for s in CGLChoosePixelFormat CGLCreateContext CGLDescribePixelFormat CGLFlushDrawable \
         CGLGetParameter CGLLockContext CGLReleaseContext CGLReleasePixelFormat \
         CGLSetCurrentContext CGLSetParameter CGLUnlockContext CGSOrderedWindowNumbers; do
    UNDEF="$UNDEF -Wl,-U,_$s"
done

echo "W1: relinking AppKit dylib"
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

echo "W1: AppKit framework rebuilt"
