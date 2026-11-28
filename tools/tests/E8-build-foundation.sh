#!/bin/bash
# E8 helper: rebuild NSJSONSerialization.o and relink libFoundation in the
# PRIVATE build dir only (never $RT/build outside this worktree).  w5's helper
# only recompiles the two plist-reader objects, so E8 owns this one object.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT"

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

echo "E8: compiling NSJSONSerialization.o and NSData/NSData.o"
cd "$ROOT/Frameworks/Foundation"
env -u SUBDIR bmake -m "$ROOT/BSD/share/mk" \
    NSJSONSerialization.o NSData/NSData.o

OBJ="$ROOT/../build/Users/ariya/Documents/ravyn-os-test/ravynos/Frameworks/Foundation"
for o in NSJSONSerialization NSData/NSData; do
    base=$(basename "$o")
    cp -f "$ROOT/Frameworks/Foundation/$o.o" "$OBJ/$o.o"
    rm -f "$ROOT/Frameworks/Foundation/$o.o" \
          "$ROOT/Frameworks/Foundation/$o.d"
done

echo "E8: updating libFoundation.a"
"$TOOLS/ar" r "$OBJ/libFoundation.a" "$OBJ/NSJSONSerialization.o" \
    "$OBJ/NSData/NSData.o"

echo "E8: relinking Foundation dylib"
FW="$OBJ/Foundation.framework/Versions/C/Foundation"
"$TOOLS/clang" -shared -dylib -o "$FW" \
  -Wl,-force_load,"$OBJ/libFoundation.a" \
  --sysroot="$RAVYN_SDKROOT" \
  -Wl,-current_version,1677.104.0 -Wl,-compatibility_version,300.0.0 \
  -Xlinker -reexport-lobjc \
  -F"$RAVYN_SDKROOT/System/Library/Frameworks" \
  -Wl,-reexport_framework,CoreFoundation -lSystem -licucore \
  -mmacos-version-min="$MACOS_VERSION_MIN" \
  -Wl,-install_name,/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation

echo "E8: installing Foundation dylib"
cp -f "$FW" "$RAVYN_SDKROOT/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation"
cp -f "$FW" "$SYSROOT_DIR/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation"
echo "E8: Foundation rebuilt"
