#!/bin/sh
# D1: rebuild AppKit's nib.subproj sources (including the NIBArchive decoder)
# into the PRIVATE build objdir and relink AppKit there.  w1-build-appkit.sh
# does not compile nib.subproj, so a lane-owned helper is required.  Objdirs are
# keyed by the original (main-tree) source path; never run bmake world here.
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
  -I$ROOT/Frameworks/AppKit -I$ROOT/Frameworks/AppKit/nib.subproj -I$OBJ \
  -I$ROOT/CoreServices -I$ROOT/Frameworks/Onyx2D/freetype/include \
  -I$ROOT/Frameworks/CoreText/fontconfig/include \
  -I$ROOT/Frameworks/CoreText/fontconfig/fontconfig -I$OBJ/hdr"

WORLD_WARN_FLAGS=$(z8_world_warn_flags "$ROOT/Frameworks/AppKit")
mkdir -p "$OBJ/nib.subproj"
OBJECTS=""
for src in NSButtonImageSource NSClassSwapper NSCustomObject NSCustomResource \
           NSCustomView NSIBObjectData NSNib NSNibAXRelationshipConnector \
           NSNibArchiveDecoder NSNibBindingConnector NSNibConnector \
           NSNibControlConnector NSNibHelpConnector NSNibLoading \
           NSNibOutletConnector NSWindowTemplate; do
  echo "D1: compiling nib.subproj/$src.m into private objdir"
  "$TOOLS/clang" -c $WORLD_WARN_FLAGS -fobjc-exceptions -g -D__ravynos__ -D_BuildingFramework \
    -DFREETYPE_PRESENT -pthread -mmacos-version-min=10.15 --sysroot=$SDK \
    $IFLAGS -o "$OBJ/nib.subproj/$src.o" "$ROOT/Frameworks/AppKit/nib.subproj/$src.m"
  OBJECTS="$OBJECTS $OBJ/nib.subproj/$src.o"
done

echo "D1: updating libAppKit.a"
# shellcheck disable=SC2086
"$TOOLS/ar" r "$OBJ/libAppKit.a" $OBJECTS

if [ ! -f "$FWDIR/Versions/A/AppKit.w1bak" ]; then
    cp -p "$FWDIR/Versions/A/AppKit" "$FWDIR/Versions/A/AppKit.w1bak"
fi

UNDEF=""
for s in CGLChoosePixelFormat CGLCreateContext CGLDescribePixelFormat CGLFlushDrawable \
         CGLGetParameter CGLLockContext CGLReleaseContext CGLReleasePixelFormat \
         CGLSetCurrentContext CGLSetParameter CGLUnlockContext CGSOrderedWindowNumbers; do
    UNDEF="$UNDEF -Wl,-U,_$s"
done

echo "D1: relinking AppKit dylib"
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

echo "D1: AppKit framework rebuilt (nib.subproj)"
