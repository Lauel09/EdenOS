#!/bin/bash
# C4: rebuild only libsystem_malloc in the private build tree, using the
# w5-build-libsystem.sh variable export pattern and the seeded objdir (the
# private build maps this worktree's objdir path to the main-tree objdir).
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
RT=$(CDPATH= cd -- "$ROOT/../../.." && pwd)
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
# ACFLAGS' -mmacos-version-min plus this env var duplicate the deployment
# target for assembler sources (clang rejects the duplicate, even if equal).
unset MACOSX_DEPLOYMENT_TARGET

# bmake does not rebuild on source changes in this seeded setup; force just
# the object we changed (the rest of libmalloc is untouched).
SEEDOBJ=$RT/build/${ROOT#$RT/}/Libraries/Libsystem/libsystem_malloc
rm -f "$SEEDOBJ/Y7mallocType.o" "$SEEDOBJ/Y7mallocType.d" \
      "$SEEDOBJ/Y7mallocType.pico.o" "$SEEDOBJ/Y7mallocType.po"

cd "$ROOT/Libraries/Libsystem/libsystem_malloc"
exec env -u SUBDIR bmake -j2 all
