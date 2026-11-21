#!/bin/bash
# X5 helper: rebuild one or more Foundation object files in the private build
# and relink/reinstall libFoundation + the Foundation dylib into the clone's
# SDK and sysroot.  Usage: X5-build-foundation.sh NSFoo/NSFoo.m ...
# (Object paths are relative to Frameworks/Foundation.)
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT"
[ $# -gt 0 ] || { echo "usage: $0 OBJ.m ..." >&2; exit 2; }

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
unset SUBDIR
export CC="$TOOLS/clang"
export CXX="$TOOLS/clang++"
export LD="$TOOLS/ld64"
export HOST_LD="$TOOLS/ld64"

echo "X5: compiling objects: $*"
cd "$ROOT/Frameworks/Foundation"
OBJS=""
for src in "$@"; do
    obj=${src%.m}.o
    env -u SUBDIR bmake -m "$ROOT/BSD/share/mk" -j3 "$obj"
    OBJS="$OBJS $obj"
done

OBJ="$ROOT/../build/Users/ariya/Documents/ravyn-os-test/ravynos/Frameworks/Foundation"
ABS_OBJS=""
for src in "$@"; do
    obj=${src%.m}.o
    mkdir -p "$OBJ/$(dirname "$obj")"
    cp -f "$ROOT/Frameworks/Foundation/$obj" "$OBJ/$obj"
    rm -f "$ROOT/Frameworks/Foundation/$obj" "$ROOT/Frameworks/Foundation/${obj%.o}.d"
    ABS_OBJS="$ABS_OBJS $OBJ/$obj"
done

echo "X5: updating libFoundation.a with:$OBJS"
# shellcheck disable=SC2086
"$TOOLS/ar" r "$OBJ/libFoundation.a" $ABS_OBJS

echo "X5: relinking Foundation dylib"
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

echo "X5: installing Foundation dylib"
cp -f "$FW" "$RAVYN_SDKROOT/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation"
cp -f "$FW" "$SYSROOT_DIR/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation"
echo "X5: Foundation rebuilt"
