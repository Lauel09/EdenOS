#!/bin/bash
# W5 helper: rebuild the two plist reader objects and relink libFoundation in
# the private build.  Uses the original-path objdirs symlinked in the clone.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT"
# Z8: bmake on the component Makefile inherits world's warning flags; the
# direct clang relink below is a link step, not a compile, so no override.

VARS="ROOT_SOURCE_DIR ROOT_BINARY_DIR TARGET_ARCH ARCH_CONFIGS KERNEL_CONFIGS \
PROD_VERSION PROD_FAMILY DEVEL DARWIN_VERSION LLVM_VERSION_MAJOR \
LLVM_VERSION_MINOR LLVM_VERSION_PATCH LLVM_VERSION PROD_MAJOR PROD_MINOR \
PROD_PATCH DARWIN_MAJOR DARWIN_MINOR DARWIN_PATCH MACOS_VERSION_MIN \
MACOSX_DEPLOYMENT_TARGET RUNTIME_SPEC_PATH OPSYS MACHINE BuildArch CpuArch \
XNU_SOURCE_DIR KEXT_SOURCE_DIR SDK_SOURCE_DIR PLATFORM_SOURCE_DIR \
RAVYN_SDKROOT RAVYN_SDKROOT_MACOSX SYSROOT_DIR TARGET_TRIPLE \
MAKEOBJDIRPREFIX TOOLCHAIN TOOLS SRCTOP OBJTOP SRCROOT OBJROOT \
MK_AUTO_OBJ MK_UNIFIED_OBJDIR HOST_CC HOST_CXX HOST_LD"
export SUBDIR=""
for v in $VARS; do
    val=$(env -u SUBDIR bmake -V "$v" 2>/dev/null || true)
    [ -n "$val" ] && export "$v=$val"
done
export CC="$TOOLS/clang"
export CXX="$TOOLS/clang++"
export LD="$TOOLS/ld64"
export HOST_LD="$TOOLS/ld64"

echo "W5: compiling plist reader objects"
cd "$ROOT/Frameworks/Foundation"
env -u SUBDIR bmake -m "$ROOT/BSD/share/mk" -j3 \
    NSPropertyList/NSPropertyList.o NSPropertyList/NSPropertyListReader.o

OBJ="$ROOT/../build/Users/ariya/Documents/ravyn-os-test/ravynos/Frameworks/Foundation"
# bmake in this subdir context writes .o files next to the sources (MAKEOBJDIR
# is not inherited), so copy the freshly compiled objects into the real objdir
# before archiving -- the objdir copies are stale and would be silently reused.
mkdir -p "$OBJ/NSPropertyList"
for f in NSPropertyList NSPropertyListReader; do
    cp -f "$ROOT/Frameworks/Foundation/NSPropertyList/$f.o" \
          "$OBJ/NSPropertyList/$f.o"
    rm -f "$ROOT/Frameworks/Foundation/NSPropertyList/$f.o" \
          "$ROOT/Frameworks/Foundation/NSPropertyList/$f.d"
done
echo "W5: updating libFoundation.a"
"$TOOLS/ar" r "$OBJ/libFoundation.a" \
    "$OBJ/NSPropertyList/NSPropertyList.o" \
    "$OBJ/NSPropertyList/NSPropertyListReader.o"

echo "W5: relinking Foundation dylib"
FW="$OBJ/Foundation.framework/Versions/C/Foundation"
"$TOOLS/clang" -shared -dylib -o "$FW" \
  -Wl,-force_load,"$OBJ/libFoundation.a" \
  --sysroot="$RAVYN_SDKROOT" \
  -Wl,-current_version,1677.104.0 -Wl,-compatibility_version,300.0.0 \
  -Xlinker -reexport-lobjc \
  -F"$RAVYN_SDKROOT/System/Library/Frameworks" \
  -Wl,-reexport_framework,CoreFoundation -lSystem \
  -mmacos-version-min="$MACOS_VERSION_MIN" \
  -Wl,-install_name,/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation

echo "W5: installing Foundation dylib"
cp -f "$FW" "$RAVYN_SDKROOT/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation"
cp -f "$FW" "$SYSROOT_DIR/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation"
echo "W5: Foundation rebuilt"
