#!/bin/sh
# B2: rebuild AppKit in the PRIVATE build dir, including NSEvent scroll API.
# Same as w1-build-appkit.sh plus NSEvent.m / NSEvent_mouse.m (the default W1
# source list omits them, so scrollingDeltaX/Y and phase would never link).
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
 -I$ROOT/Frameworks/CoreText/fontconfig/fontconfig -I$OBJ/hdr"

# The objdir's generated AppKit/NSEvent.h is a world-time copy of the source
# NSEvent.subproj/NSEvent.h; refresh it so the new scroll API declarations are
# visible when compiling NSEvent.m / NSEvent_mouse.m / NSApplication.m.  This is
# a private build artifact, not the built SDK.
mkdir -p "$OBJ/hdr/AppKit"
cp -f "$ROOT/Frameworks/AppKit/NSEvent.subproj/NSEvent.h" "$OBJ/hdr/AppKit/NSEvent.h"

WORLD_WARN_FLAGS=$(z8_world_warn_flags "$ROOT/Frameworks/AppKit")
# B2 adds NSEvent + NSEvent_mouse at the end (NSScrollWheel routing + scroll API).
for src in NSApplication NSDisplay NSWindow NSThemeFrame NSBitmapImageRep NSView NSFont KTFont_FT \
           NSMenuItem NSDraggingManager NSEvent NSEvent_mouse; do
  if [ "$src" = NSMenuItem ] || [ "$src" = NSDraggingManager ]; then
    srcdir="$ROOT/Frameworks/AppKit/NSMenu.subproj"
    [ "$src" = NSDraggingManager ] && srcdir="$ROOT/Frameworks/AppKit"
    srcpath="$srcdir/$src.m"
  else
    srcpath="$ROOT/Frameworks/AppKit/NSEvent.subproj/$src.m"
    case "$src" in
      NSApplication|NSDisplay|NSWindow|NSThemeFrame|NSBitmapImageRep|NSView|NSFont|KTFont_FT)
        srcpath="$ROOT/Frameworks/AppKit/$src.m" ;;
    esac
  fi
  echo "B2: compiling $src.m into private objdir"
  "$TOOLS/clang" -c $WORLD_WARN_FLAGS -fobjc-exceptions -g -D__ravynos__ -D_BuildingFramework \
    -DFREETYPE_PRESENT -pthread -mmacos-version-min=10.15 --sysroot=$SDK \
    $IFLAGS -o "$OBJ/$src.o" "$srcpath"
done

echo "B2: updating libAppKit.a"
"$TOOLS/ar" r "$OBJ/libAppKit.a" "$OBJ/NSApplication.o" "$OBJ/NSDisplay.o" "$OBJ/NSWindow.o" \
  "$OBJ/NSThemeFrame.o" "$OBJ/NSBitmapImageRep.o" "$OBJ/NSView.o" "$OBJ/NSFont.o" \
  "$OBJ/KTFont_FT.o" "$OBJ/NSMenuItem.o" "$OBJ/NSDraggingManager.o" \
  "$OBJ/NSEvent.o" "$OBJ/NSEvent_mouse.o"

if [ ! -f "$FWDIR/Versions/A/AppKit.w1bak" ]; then
    cp -p "$FWDIR/Versions/A/AppKit" "$FWDIR/Versions/A/AppKit.w1bak"
fi

UNDEF=""
for s in CGLChoosePixelFormat CGLCreateContext CGLDescribePixelFormat CGLFlushDrawable \
         CGLGetParameter CGLLockContext CGLReleaseContext CGLReleasePixelFormat \
         CGLSetCurrentContext CGLSetParameter CGLUnlockContext CGSOrderedWindowNumbers; do
    UNDEF="$UNDEF -Wl,-U,_$s"
done

echo "B2: relinking AppKit dylib"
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

echo "B2: AppKit framework rebuilt"
