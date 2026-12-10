#!/bin/bash
# Z3-build-foundation.sh -- recompile the Foundation objects Z3 changed and
# relink libFoundation in the private build clone.  Mirrors w5-build-foundation
# but takes Z3's object list.  Run from anywhere; uses only the private build.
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
unset SUBDIR
export CC="$TOOLS/clang"
export CXX="$TOOLS/clang++"
export LD="$TOOLS/ld64"
export HOST_LD="$TOOLS/ld64"

# Object paths are relative to Frameworks/Foundation.
OBJS="NSString/NSStringFormatter NSString/NSUnicodeCaseMapping NSString/NSString NSDate/NSDateFormatter NSPropertyList/NSPropertyList NSDictionary/NSMutableDictionary_mapTable NSKeyedArchiving/NSKeyedArchiver NSUserDefaults/NSUserDefaults platform_posix/NSPersistantDomain_posix"

OBJ="$ROOT/../build/Users/ariya/Documents/ravyn-os-test/ravynos/Frameworks/Foundation"

echo "Z3: compiling changed Foundation objects"
cd "$ROOT/Frameworks/Foundation"
for o in $OBJS; do rm -f "$o.o" "$o.d"; done
env -u SUBDIR bmake -m "$ROOT/BSD/share/mk" -j3 $(for o in $OBJS; do echo "$o.o"; done)

echo "Z3: installing objects into objdir and updating libFoundation.a"
ARGS=""
for o in $OBJS; do
    base=$(basename "$o")
    dir=$(dirname "$o")
    cp -f "$ROOT/Frameworks/Foundation/$o.o" "$OBJ/$dir/$base.o"
    rm -f "$ROOT/Frameworks/Foundation/$o.o" "$ROOT/Frameworks/Foundation/$o.d"
    ARGS="$ARGS $OBJ/$dir/$base.o"
done
"$TOOLS/ar" r "$OBJ/libFoundation.a" $ARGS
"$TOOLS/ranlib" "$OBJ/libFoundation.a" 2>/dev/null || true

echo "Z3: relinking Foundation dylib"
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

echo "Z3: installing Foundation dylib into SDK and sysroot"
cp -f "$FW" "$RAVYN_SDKROOT/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation"
cp -f "$FW" "$SYSROOT_DIR/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation"
echo "Z3: Foundation rebuilt"
