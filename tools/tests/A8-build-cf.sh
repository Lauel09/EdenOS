#!/bin/bash
# A8-build-cf.sh -- relink the private-build CoreFoundation dylib so it
# re-exports the ObjC class symbols Apple's CoreFoundation.tbd declares.
#
# Apple: MacOSX.sdk/System/Library/Frameworks/CoreFoundation.framework/
#   CoreFoundation.tbd -> objc-classes: [ NSArray, ..., NSDictionary, ... ].
# Host binaries linked with `-framework Foundation -framework CoreFoundation`
# bind _OBJC_CLASS_$_NSArray / _OBJC_CLASS_$_NSDictionary to CoreFoundation's
# dylib ordinal; ravyn defines the classes in Foundation, so CF re-exports
# them from Foundation.  This is a post-link step: Frameworks/Makefile builds
# CoreFoundation before Foundation, so a Makefile LDFLAGS -framework Foundation
# would break `world`.  The merger must run this script after `world`.
set -eu
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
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
export LD="$TOOLS/ld64"
export HOST_LD="$TOOLS/ld64"

# The objdirs are keyed by the original source path (captured in the
# private build clone), not by this worktree's path.
CFOBJ="${A8_CF_OBJDIR:-$ROOT/../build$ROOT/Frameworks/CoreFoundation}"
SRC="$ROOT/Frameworks/CoreFoundation"
CRT="$ROOT/../build$ROOT/Libraries/llvm_target/compiler-rt/lib/ravynos/libclang_rt.osx.a"
VERSION=$(sed -n 's/^VERSION=//p' "$SRC/MakefileVersion")
FW="$CFOBJ/CoreFoundation.framework/Versions/A/CoreFoundation"
echo "A8-CF: target=$TARGET_ARCH sysroot=$SYSROOT_DIR sdk=$RAVYN_SDKROOT"

# ravyn's ld64 ignores -Wl,-init, so add __CFInitialize through a normal
# constructor as well (A8CFInit.c).  __CFInitialize itself is idempotent.
echo "A8-CF: compiling CF init shim"
"$TOOLS/clang" -arch "$TARGET_ARCH" -ObjC -DCF_BUILDING_CF -DDEPLOYMENT_TARGET_MACOSX \
  -DVERSION="$VERSION" --sysroot="$RAVYN_SDKROOT" \
  -mmacos-version-min="$MACOS_VERSION_MIN" \
  -c "$SRC/A8CFInit.c" -o "$CFOBJ/A8CFInit.o"
"$TOOLS/ar" r "$CFOBJ/libCoreFoundation.a" "$CFOBJ/A8CFInit.o"
"$TOOLS/ranlib" "$CFOBJ/libCoreFoundation.a" 2>/dev/null || true

echo "A8-CF: relinking CoreFoundation with Foundation ObjC class re-exports"
"$TOOLS/clang" -arch "$TARGET_ARCH" -shared -dylib -o "$FW" \
  -Wl,-force_load,"$CFOBJ/libCoreFoundation.a" \
  -fexceptions -Wl,-init,___CFInitialize \
  -Wl,-compatibility_version,150 -Wl,-current_version,"$VERSION" \
  -Wl,-alias_list,"$SRC/SymbolAliases" \
  -Wl,-sectcreate,__UNICODE,__csbitmaps,"$SRC/CFCharacterSetBitmaps.bitmap" \
  -Wl,-sectcreate,__UNICODE,__properties,"$SRC/CFUniCharPropertyDatabase.data" \
  -Wl,-sectcreate,__UNICODE,__data,"$SRC/CFUnicodeData-L.mapping" \
  -Wl,-segprot,__UNICODE,r,r \
  --sysroot="$RAVYN_SDKROOT" \
  -F"$RAVYN_SDKROOT/System/Library/Frameworks" -framework System \
  -L"$RAVYN_SDKROOT/usr/lib" -licucore -Xlinker -reexport-lobjc \
  -Wl,-reexported_symbols_list,"$SRC/A8ObjCClassReexports" \
  -framework Foundation "$CRT" \
  -mmacos-version-min="$MACOS_VERSION_MIN" \
  -Wl,-install_name,/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation

echo "A8-CF: verifying exported class symbols"
"$TOOLS/nm" -m "$FW" | grep -E 'indirect\) external _OBJC_CLASS_\$_(NSArray|NSDictionary)' || {
    echo "A8-CF: FAIL: class re-exports missing"; exit 1; }

echo "A8-CF: verifying CF initializer is registered"
"$TOOLS/otool" -l "$FW" | grep -q '__mod_init_func' || {
    echo "A8-CF: FAIL: __CFInitialize constructor missing"; exit 1; }

echo "A8-CF: installing CoreFoundation into SDK and sysroot"
cp -f "$FW" "$RAVYN_SDKROOT/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation"
cp -f "$FW" "$SYSROOT_DIR/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation"
echo "A8-CF: CoreFoundation rebuilt with ObjC class re-exports"
