#!/bin/bash
# Y7 helper: rebuild ONLY the libSystem sublibs whose sources Y7 changed:
#   libsystem_c (strtonum), libsystem_malloc (malloc_type_*),
#   libsystem_trace (os_log/os_signpost ABI), CommonCrypto (cc_cmp_safe).
# libSystem.B already re-exports all four, so no umbrella relink is needed.
#
# Objdirs are keyed by the ORIGINAL source path; the private build's
# build/Users/.../wt/Y7/ravynos symlink resolves them onto the cloned objdir
# tree.  Use ravyn's own BSD/share/mk (as X4 did) to avoid the host bmake
# bsd.lib.mk versioned-dylib and lint traps.  Never touches $RT/build.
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

# Restore the seeded libSystem TBD stubs deleted by the original full build.
SDK_LIB="$RAVYN_SDKROOT/usr/lib"
BTD=$(CDPATH= cd -- "$ROOT/../build/tbd-backup" && pwd)
for t in libSystem.tbd libSystem.B.tbd; do
    [ -f "$SDK_LIB/$t" ] || cp -f "$BTD/$t" "$SDK_LIB/$t"
done

MK="-m $ROOT/BSD/share/mk"
for sub in libsystem_c libsystem_malloc libsystem_trace CommonCrypto; do
    echo "Y7: building Libraries/Libsystem/$sub"
    cd "$ROOT/Libraries/Libsystem/$sub"
    env -u SUBDIR bmake $MK -j2 all
done
echo "Y7: rebuilt strtonum, malloc_type_*, os_log ABI, cc_cmp_safe OK"
