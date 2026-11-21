#!/bin/sh
# Z0: rebuild AppKit objects (including NSColor) into the PRIVATE build dir
# and relink the framework dylib.  Like w1-build-appkit.sh but also compiles
# NSColor/NSColor_CGColor so the CGFloat->O2Float color fix is picked up.
# Objdirs are keyed by the original source path; never touches $RT/build.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
BUILD=$ROOT/../build
SRCKEY=/Users/ariya/Documents/ravyn-os-test/ravynos
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYSROOT=$BUILD/sysroot
OBJ=$BUILD$SRCKEY/Frameworks/AppKit
FWDIR=$SYSROOT/System/Library/Frameworks/AppKit.framework
IFLAGS="-I$ROOT/Frameworks -I$ROOT/Frameworks/AppKit/Headers -I$ROOT/Frameworks/Foundation/Headers \
 -I$ROOT/Frameworks/Foundation/platform_posix -I$ROOT/Frameworks/AppKit/NSColor.subproj \
 -I$ROOT/Frameworks/AppKit -I$OBJ -I$ROOT/CoreServices \
 -I$ROOT/Frameworks/Onyx2D/freetype/include -I$ROOT/Frameworks/CoreText/fontconfig/include \
 -I$ROOT/Frameworks/CoreText/fontconfig/fontconfig -I$OBJ/hdr"

OBJS=""
for src in NSApplication NSDisplay NSWindow NSThemeFrame NSBitmapImageRep NSView NSFont KTFont_FT \
           NSColor.subproj/NSColor NSColor.subproj/NSColor_CGColor NSGraphics NSGraphicsContext \
           NSButton NSButtonCell NSTextField NSTextFieldCell NSSlider NSProgressIndicator NSMenu.subproj/NSMenu NSMenu.subproj/NSMenuItem; do
  echo "Z0: compiling $src.m"
  base=$(basename "$src")
  "$TOOLS/clang" -c -fobjc-exceptions -g -D__ravynos__ -D_BuildingFramework \
    -DFREETYPE_PRESENT -pthread -mmacos-version-min=10.15 --sysroot=$SDK \
    $IFLAGS -o "$OBJ/$base.o" "$ROOT/Frameworks/AppKit/$src.m"
  OBJS="$OBJS $OBJ/$base.o"
done

echo "Z0: updating libAppKit.a"
"$TOOLS/ar" r "$OBJ/libAppKit.a" $OBJS

if [ ! -f "$FWDIR/Versions/A/AppKit.z0bak" ]; then
    cp -p "$FWDIR/Versions/A/AppKit" "$FWDIR/Versions/A/AppKit.z0bak"
fi

UNDEF=""
for s in CGLChoosePixelFormat CGLCreateContext CGLDescribePixelFormat CGLFlushDrawable \
         CGLGetParameter CGLLockContext CGLReleaseContext CGLReleasePixelFormat \
         CGLSetCurrentContext CGLSetParameter CGLUnlockContext CGSOrderedWindowNumbers; do
    UNDEF="$UNDEF -Wl,-U,_$s"
done

echo "Z0: relinking AppKit dylib"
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

echo "Z0: AppKit framework rebuilt"
