#!/bin/bash
# Z7 helper: rebuild only the libSystem sublibs whose sources Z7 changed.
# Objdirs are keyed by the ORIGINAL source path; the private build's
# build/Users/.../wt/Z7/ravynos symlink resolves them onto the cloned objdir
# tree (see STARTED setup).  Use ravyn's BSD/share/mk as Y7's helper did.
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
export CC="$TOOLS/clang" CXX="$TOOLS/clang++" LD="$TOOLS/ld64" HOST_LD="$TOOLS/ld64"
export SHLIB_FULLVERSION=

# Restore the seeded libSystem TBD stubs deleted by the original full build.
SDK_LIB="$RAVYN_SDKROOT/usr/lib"
BTD=$(CDPATH= cd -- "$ROOT/../build/tbd-backup" && pwd)
for t in libSystem.tbd libSystem.B.tbd; do
    [ -f "$SDK_LIB/$t" ] || cp -f "$BTD/$t" "$SDK_LIB/$t"
done

MK="-m $ROOT/BSD/share/mk"
for sub in ${1:-libsystem_kernel}; do
    echo "Z7: building Libraries/Libsystem/$sub"
    cd "$ROOT/Libraries/Libsystem/$sub"
    env -u SUBDIR bmake $MK -j2 all
done
echo "Z7: rebuilt $1 OK"
